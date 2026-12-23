import math

import torch

from BRDF import (phong_pdf, ggx_pdf, ltc_pdf, ggx_importance_sample, phong_importance_sample,
                  ggx_importance_density, phong_importance_density, sphere_uniform_sample,
                  directional_albedo)

# 损失函数类型（两者估计同一个球面误差积分 ∫_sphere |t - p|^3 dω，区别只在采样与加权方式）：
#   "importance": 防守式混合提议分布（balance heuristic）：一半样本来自目标 BRDF 波瓣内的
#                 提议分布 q_s（GGX VNDF / Phong），一半来自整个球面的均匀分布；按
#                 w = 1 / (q_mix·N) 加权，q_mix = 0.5·q_s + 0.5/(4π) >= 1/(8π) 使权重有上界。
#                 波瓣内分辨率高（小 alpha 也能拟合），同时覆盖下半球（能看见泄漏/伪解）
#   "uniform":    整个球面（含下半球）均匀采样，按 w = 4π / N 加权
# 注意：uniform 采样在小 alpha 时波瓣内几乎采不到样本（期望样本数 ~ N·alpha²），目标在样本上
# 恒为 0，拟合结果没有意义；小粗糙度请使用 importance（默认）
LOSS_TYPES = ("importance", "uniform")

# 收敛早停：默认每多少步检查一次、判定窗口包含多少个检查间隔（窗口长度 = patience + 1）
EARLY_STOP_INTERVAL_DEFAULT = 200
EARLY_STOP_PATIENCE_DEFAULT = 3

# 几何参数化（见 compose_ltc_m_inv_geo）下角度偏离的上限（弧度）：
#   m = (χ + ψ) / 2 相对镜面方向 θ 的偏离上限 ANGLE_MAIN_LIMIT
#   d = (χ - ψ) / 2 的绝对值上限 ANGLE_HALF_DIFF_LIMIT
# 由此结构性地保证（优化全程成立，且 tanh 有界不会越过）：
#   1) |ψ - θ| <= ANGLE_MAIN_LIMIT + ANGLE_HALF_DIFF_LIMIT = 80° < 90°
#      => 镜面反射方向 r 始终严格位于支撑半空间内：(b, d)·r = λ cos(ψ - θ) >= λ cos80° > 0，
#         不会出现支撑集翻到目标波瓣另一侧、clamp 后梯度恒为 0 的死区；
#   2) |χ - ψ| = 2|d| <= 50°
#      => det = W λ cos(χ - ψ) >= W λ cos50° > 0，行列式与 0 保持距离，不会退化到 det = 0
#         （det = 0 处 LTC 密度恒为 0 且 |det| 不可导，同样是梯度为 0 的死点）；
#   3) W = e^w > 0、λ = e^l > 0，缩放量为正，不会穿过 0 变号。
# 上下限之外仍有充足余量（大 alpha 格子的最优角度偏离 χ: ~-44°、ψ: ~-76° 均在界内）
ANGLE_MAIN_LIMIT = math.radians(55.0)
ANGLE_HALF_DIFF_LIMIT = math.radians(25.0)

# 支撑边界下界（掠射角伪解约束）：
# LTC 的支撑半空间 {b ω_x + d_ ω_z > 0} 的中心方向为 (-sinψ, 0, cosψ)，在视线同侧的边界位于
# 地平线上方 ψ 处。大入射角（θ 大）时若不约束，拟合会把 ψ 压得很低（支撑边界逼近目标波瓣），
# 在法线对称方向上产生异常的伪贡献（例如 alpha=0.4, cosθ=0.125 时 ψ 被压到 ~9°）。
# 要求 ψ >= ψ_min(θ) = clamp(θ - 55°, 0, 35°)：支撑边界至少不低于视线同侧地平线上方 ψ_min，
# 在 (m, d) 几何参数空间里是线性约束 m - d >= ψ_min，由 project_psi_min_ 投影保证。
ANGLE_PSI_MIN_OFFSET = math.radians(55.0)
ANGLE_PSI_MIN_MAX = math.radians(35.0)

def get_device():
    # 有 CUDA 就用 GPU，否则回退到 CPU
    return torch.device("cuda" if torch.cuda.is_available() else "cpu")


# LTC 拟合矩阵的结构约束（[1,1] = 1 只用于固定整体缩放，整体缩放不改变 LTC 分布）：
#     M_inv = [[a, 0, b],
#              [0, 1, 0],
#              [c, 0, d]]
# 自由分量为 a = M[0,0]、b = M[0,2]、c = M[2,0]、d = M[2,2]；
# 结构由参数化直接保证，优化过程中不需要再投影回约束
# params: [..., 4] -> M_inv: [..., 3, 3]
def compose_ltc_m_inv(params):
    a, b, c, d = params[..., 0], params[..., 1], params[..., 2], params[..., 3]
    zero = torch.zeros_like(a)
    one = torch.ones_like(a)
    row0 = torch.stack([a, zero, b], dim = -1)
    row1 = torch.stack([zero, one, zero], dim = -1)
    row2 = torch.stack([c, zero, d], dim = -1)
    return torch.stack([row0, row1, row2], dim = -2)


# 几何（极坐标 + 对数缩放）参数化：无约束参数 -> M_inv
#   raw params: [..., 4] = (w, l, u, v)
#     W = e^w,  λ = e^l                                 （正缩放量，对数域更新）
#     m = θ + Δm tanh(u),  d = Δd tanh(v)               （有界角度，见 ANGLE_* 常量）
#     χ = m + d（波瓣轴），  ψ = m - d（支撑半空间中心）
#     a = W cosχ,  b = -λ sinψ,  c = W sinχ,  d_ = λ cosψ
#   即
#       M_inv = [[W cosχ, 0, -λ sinψ],
#                [0,       1,  0     ],
#                [W sinχ, 0,  λ cosψ ]]
#   χ = ψ = θ 时 M_inv = R_y(-θ) diag(W, 1, λ)：
#     - (a, c) 行决定横向压缩（波瓣宽度方向由 χ 控制）；
#     - (b, d_) 行决定支撑半空间 {b ω_x + d_ ω_z > 0}，其中心方向 (-sinψ, 0, cosψ) 由 ψ 控制；
#     - 镜面反射方向 r = (-sinθ, 0, cosθ) 与支撑中心夹角 ψ - θ，
#       行列式 det = W λ cos(χ - ψ)。
# thetas: [P]（与 params 首维对应），返回 [P, 3, 3]
def compose_ltc_m_inv_geo(params, thetas):
    w, l, u, v = params[..., 0], params[..., 1], params[..., 2], params[..., 3]
    W = torch.exp(w)
    lam = torch.exp(l)
    m = thetas + ANGLE_MAIN_LIMIT * torch.tanh(u)
    d = ANGLE_HALF_DIFF_LIMIT * torch.tanh(v)
    chi = m + d
    psi = m - d
    a = W * torch.cos(chi)
    b = -lam * torch.sin(psi)
    c = W * torch.sin(chi)
    d_ = lam * torch.cos(psi)
    return compose_ltc_m_inv(torch.stack([a, b, c, d_], dim = -1))


# 支撑边界下界投影（in-place，需要在 torch.no_grad() 下调用，优化器 step 之后）：
# 保证 ψ = m - d >= ψ_min(θ) = clamp(θ - 55°, 0, 35°)（见 ANGLE_PSI_MIN_* 常量）。
# 在 (m, d) 空间做欧氏投影到可行域 {|m - θ| <= ANGLE_MAIN_LIMIT, |d| <= ANGLE_HALF_DIFF_LIMIT,
# m - d >= ψ_min}：违反约束时投影点必落在约束边 m - d = ψ_min 与框约束的交线段上，
# 用 d = m - ψ_min 参数化后该线段为 m ∈ [L, R]：
#     L = max(θ - A, ψ_min - D),  R = min(θ + A, ψ_min + D)
# 距离最小化即把约束边上的无约束投影点 m_p = (m + d + ψ_min)/2 截断到 [L, R]，d = m - ψ_min。
# 最后反解 tanh 写回 raw 参数（比例钳到 1 - 1e-6 避免 atanh(±1) = ±inf）。
# 初值 u = v = 0 给出 ψ = θ >= ψ_min(θ)（ψ_min <= θ 恒成立），因此初值必在可行域内。
def project_psi_min_(params, thetas):
    u, v = params[:, 2], params[:, 3]
    m = thetas + ANGLE_MAIN_LIMIT * torch.tanh(u)
    d = ANGLE_HALF_DIFF_LIMIT * torch.tanh(v)
    psi_min = torch.clamp(thetas - ANGLE_PSI_MIN_OFFSET, min = 0.0, max = ANGLE_PSI_MIN_MAX)
    violate = (m - d) < psi_min

    m_p = 0.5 * (m + d + psi_min)
    m_lo = torch.maximum(thetas - ANGLE_MAIN_LIMIT, psi_min - ANGLE_HALF_DIFF_LIMIT)
    m_hi = torch.minimum(thetas + ANGLE_MAIN_LIMIT, psi_min + ANGLE_HALF_DIFF_LIMIT)
    m_new = torch.clamp(m_p, m_lo, m_hi)
    d_new = m_new - psi_min

    # 反解 raw 参数（比例上限 1 - 1e-6：float32 下 atanh(1) = inf）
    ratio_limit = 1.0 - 1e-6
    u_new = torch.atanh(torch.clamp((m_new - thetas) / ANGLE_MAIN_LIMIT, -ratio_limit, ratio_limit))
    v_new = torch.atanh(torch.clamp(d_new / ANGLE_HALF_DIFF_LIMIT, -ratio_limit, ratio_limit))

    params[:, 2] = torch.where(violate, u_new, u)
    params[:, 3] = torch.where(violate, v_new, v)


# 批量拟合：一次优化 P 个 (theta, alpha) 组合，充分利用 GPU
# brdf: "ggx" | "phong"
# loss_type: "importance" | "uniform"，见 LOSS_TYPES；损失值为球面 L3 误差 (∫_sphere |t - p|^3 dω)^(1/3)
# 约束：几何参数化的角度/正性约束之外，还要求支撑边界 ψ >= clamp(θ - 55°, 0, 35°)（project_psi_min_）
# thetas: [P] 弧度；alphas: [P]（phong 下作为 roughness，语义与单格拟合一致）
# verbose / progress：每 log_every 步输出一次当前批次的平均 loss
#   progress(step, total_steps, mean_loss) 供外部刷新进度与剩余时间估算
# 收敛早停（可选）：early_stop_tol 为 None 时关闭，跑满 n_steps；
#   给定 early_stop_tol 时每 early_stop_interval 步记录一次批平均 loss，取最近
#   early_stop_patience + 1 个检查点（跨越 early_stop_patience 个间隔）作为窗口：
#     净相对下降 (first - last) / first < early_stop_tol
#     且窗口内相对波动 (max - min) / mean < early_stop_tol
#   时判定收敛并提前结束本批优化。
#   同时要求“不再下降”和“波动很小”：小 alpha 在较大学习率下 loss 会剧烈震荡，
#   只看不再下降容易把震荡误判为收敛，停在不该停的位置。
# 返回 (M_inv [P, 3, 3] CPU, losses [P] CPU)
def fit_ltc_batch(brdf, thetas, alphas, n_steps = 10000, n_samples = 2048, lr = 0.01, device = None,
                  verbose = False, log_every = 1000, progress = None, loss_type = "importance",
                  early_stop_tol = None, early_stop_patience = EARLY_STOP_PATIENCE_DEFAULT,
                  early_stop_interval = EARLY_STOP_INTERVAL_DEFAULT):
    if brdf not in ("ggx", "phong"):
        raise ValueError(f"未知 BRDF 类型: {brdf}")
    if loss_type not in LOSS_TYPES:
        raise ValueError(f"未知损失函数类型: {loss_type}")
    if early_stop_tol is not None and early_stop_tol <= 0:
        raise ValueError("early_stop_tol 必须大于 0（不启用请传 None）")
    if device is None:
        device = get_device()
    device = torch.device(device)
    log_every = max(1, int(log_every))
    early_stop_patience = max(1, int(early_stop_patience))
    early_stop_interval = max(1, int(early_stop_interval))

    thetas = torch.as_tensor(thetas, dtype = torch.float32, device = device).reshape(-1)
    alphas = torch.as_tensor(alphas, dtype = torch.float32, device = device).reshape(-1)
    if thetas.numel() != alphas.numel():
        raise ValueError("thetas 与 alphas 的数量必须一致")
    batch = thetas.numel()
    if batch == 0:
        return torch.zeros(0, 3, 3), torch.zeros(0)

    # 视方向 [P, 3]
    view_dirs = torch.stack(
        [torch.sin(thetas), torch.zeros_like(thetas), torch.cos(thetas)],
        dim = -1,
    )

    # 采样只做一次，所有优化步复用同一组方向与积分权重
    # 损失为球面 L3 误差 ||t - p||_3 = (∫_sphere |t - p|^3 dω)^(1/3)，t 为归一化目标密度、
    # p 为 LTC 密度；积分用加权样本和估计，权重 sample_weights 满足 ∫ f dω ~= sum(w_i f_i)
    target_pdf = ggx_pdf if brdf == "ggx" else phong_pdf
    n_total = 2 * n_samples
    if loss_type == "importance":
        # 防守式混合提议分布（balance heuristic）：
        #   一半样本来自目标 BRDF 波瓣内的提议分布 q_s，一半来自全球面均匀分布 1/(4π)，
        #   每个样本按 q_mix = 0.5·q_s + 0.5/(4π) 计权（w = 1/(q_mix·N)，两类样本同一公式）。
        #   q_mix >= 1/(8π) 给出权重上界，不会出现 1/q_s 在提议密度尾部发散的问题；
        #   估计量是 ∫ |t - p|^3 dω 的无偏估计（每格样本各自独立生成，[P, n_total, 3]）
        sampler = ggx_importance_sample if brdf == "ggx" else phong_importance_sample
        density_fn = ggx_importance_density if brdf == "ggx" else phong_importance_density
        alpha_list = alphas.detach().cpu().tolist()
        lights_importance = torch.stack(
            [sampler(n_samples, view_dirs[p], alpha_list[p], device) for p in range(batch)],
            dim = 0,
        )
        lights_uniform = sphere_uniform_sample(n_samples, device).unsqueeze(0).expand(batch, -1, -1)
        lights = torch.cat([lights_importance, lights_uniform], dim = 1)
        q_importance = density_fn(view_dirs[:, None, :], alphas[:, None], lights_importance)
        q_uniform = density_fn(view_dirs[:, None, :], alphas[:, None], lights_uniform)
        q_mix = 0.5 * torch.cat([q_importance, q_uniform], dim = 1) + 0.5 / (4.0 * math.pi)
        sample_weights = 1.0 / (q_mix * n_total)
    else:
        # 全球面均匀采样：方向与 BRDF 无关，整批共用同一组方向并广播成 [P, n_total, 3]
        lights = sphere_uniform_sample(n_total, device).unsqueeze(0).expand(batch, -1, -1)
        sample_weights = torch.full((batch, n_total), 4.0 * math.pi / n_total, device = device)

    # 目标分布 [P, n_total]（每个格子使用自己的样本，pdf 函数在 [P] 维广播）
    # 下半球目标恒为 0：ggx_pdf / phong_pdf 只在上半球有定义（下半球返回负值），需屏蔽
    target_distribution = target_pdf(view_dirs[:, None, :], alphas[:, None], lights)
    target_distribution = torch.where(
        lights[..., 2] > 0.0,
        target_distribution.clamp(min = 0.0),
        torch.zeros_like(target_distribution),
    )

    # LTC 密度在球面上积分恒为 1，而 f_r·(n·l) 的积分是方向反照率 E ≤ 1，
    # 要把目标除以 E 归一化成概率密度后再与 LTC 比较（f_r·(n·l) / E ~= LTC 密度），
    # 否则两者量级天然差 1/E 倍，逼近时 LTC 会被迫摊平变形
    albedo = torch.clamp(directional_albedo(view_dirs, alphas, brdf, device = device), min = 1e-6)  # [P]
    target_distribution = target_distribution / albedo.unsqueeze(-1)

    # 初始化（近镜面极限的解析初值，u = v = 0 即 χ = ψ = θ，M_inv = R_y(-θ) diag(W, 1, λ)）：
    # 小 alpha 时 GGX 波瓣在 slope 空间的半高宽分别为 2·0.6436α（面内 t 方向）与
    # 2cosθ·0.6436α（面外 y 方向）；LTC 在镜面方向附近匹配半高宽与峰值 W/(πλ²) 得到
    #     λ ≈ 2 cosθ · α,   W ≈ cosθ / E
    # （E 为方向反照率：目标已除以 E 归一化成密度，所以 W 带 1/E）。
    # alpha -> 0 时该初值就是极限解，直接把优化器放在全局最优附近，避免小 alpha 下从远处
    # 穿过 W/λ 小尺度区域时的病态梯度；alpha 较大时优化器再修正缩放与角度。
    cos_t = torch.cos(thetas)
    W0 = torch.clamp(cos_t / albedo, min = 1e-4)
    lam0 = torch.clamp(2.0 * cos_t * alphas, min = 1e-5)
    params = torch.stack(
        [torch.log(W0), torch.log(lam0), torch.zeros_like(thetas), torch.zeros_like(thetas)],
        dim = -1,
    ).requires_grad_(True)

    # Adam（手写，以支持逐格逐参数学习率；超参与 torch.optim.Adam 默认值一致）：
    # 每个 (格子, 参数) 有独立的步长自适应，各格梯度量级随 alpha 差几个数量级
    # （目标峰值 ~ 1/alpha²）时仍可用同一学习率；配合对数缩放 (w, l)，
    # W、λ 的更新是乘性的，跨 alpha 尺度一致。固定学习率的 SGD 在小 alpha 上会震荡/发散，
    # 或为了避免发散把学习率调小后大 alpha 几乎不动。
    # 角度参数 (u, v) 的学习率按波瓣尺度缩放 lr·min(1, alpha)：Adam 按梯度量级归一化后，
    # u/v 每步的角位移 ≈ lr·ANGLE_*（与 alpha 无关，lr=0.01 时约 0.01 rad），而目标波瓣的
    # 角宽 ~ 2·alpha。小 alpha 时单步角位移远超波瓣宽度，优化器第一步就会跳出最优盆地，
    # LTC 波瓣离开固定的采样支撑后目标/梯度在采样点上全为 0（死区），旋转角 χ/ψ 随机漂移
    # （可达几十·alpha，例如 alpha=0.001 偏 ~0.1 rad），loss 比解析初值差 5~100 倍。
    # 缩放后角位移与波瓣宽度同阶，小 alpha 也能停在解析极限（χ = ψ = θ）附近；
    # alpha >= 1 时缩放为 1，中/大 alpha 的优化行为不变。
    lr_vec = torch.full((batch, 4), lr, device = device)
    lr_angle = lr * torch.clamp(alphas, max = 1.0)
    lr_vec[:, 2] = lr_angle
    lr_vec[:, 3] = lr_angle
    adam_beta1, adam_beta2, adam_eps = 0.9, 0.999, 1e-8
    adam_m = torch.zeros_like(params)
    adam_v = torch.zeros_like(params)
    # 末段（60% 步数之后）把学习率降到 0.1 倍做精细收敛：小 alpha 格的相对误差可从
    # 几个百分点降到 1% 左右（收敛到重要性采样目标本身 ~ 1/sqrt(N) 的采样噪声水平）
    lr_decay_step = int(n_steps * 0.6)

    # 早停状态：记录最近 early_stop_patience + 1 个检查点的批平均 loss
    # （采样方向固定，loss 是确定值：既不再下降、波动又很小即说明已收敛）
    early_stop_enabled = early_stop_tol is not None
    loss_history = []
    history_size = early_stop_patience + 1

    for step in range(n_steps):
        if step == lr_decay_step:
            lr_vec = lr_vec * 0.1

        # 几何参数化组装 M_inv（结构 [[a, 0, b], [0, 1, 0], [c, 0, d]] 与角度/正性约束均由参数化保证）
        M_inv = compose_ltc_m_inv_geo(params, thetas)
        M_inv_det = torch.linalg.det(M_inv)
        # lights [P, n_samples, 3] @ M_inv [P, 3, 3]：按 P 配对做批量矩阵乘，结果 [P, n_samples, 3]
        # det 扩成 [P, 1] 以便和 [P, n_samples] 的 cos_theta 广播
        ltc_samples = ltc_pdf(M_inv, M_inv_det.unsqueeze(-1), lights)

        # 每格独立的球面 L3 损失 (∫_sphere |t - p|^3 dω)^(1/3)，求和后一次反向传播（各格梯度互不影响）
        # clamp_min 只防止全零时的 0^(1/3) 求导产生 NaN
        per_cell_loss = (sample_weights * (target_distribution - ltc_samples).abs().pow(3)).sum(
            dim = -1).clamp_min(1e-30).pow(1.0 / 3.0)
        loss = per_cell_loss.sum()

        # 手写 Adam 更新（逐格学习率向量 lr_vec，见上），等价于 torch.optim.Adam 的逐参数形式
        grads = torch.autograd.grad(loss, params)[0]
        with torch.no_grad():
            t_step = step + 1
            adam_m.mul_(adam_beta1).add_(grads, alpha = 1.0 - adam_beta1)
            adam_v.mul_(adam_beta2).addcmul_(grads, grads, value = 1.0 - adam_beta2)
            m_hat = adam_m / (1.0 - adam_beta1 ** t_step)
            v_hat = adam_v / (1.0 - adam_beta2 ** t_step)
            params -= lr_vec * (m_hat / (v_hat.sqrt() + adam_eps))

            # 防止 raw 参数漂移到 exp 溢出 / tanh 深度饱和（正常收敛远达不到这些界）
            params[:, 0].clamp_(-12.0, 12.0)
            params[:, 1].clamp_(-25.0, 6.0)
            params[:, 2].clamp_(-12.0, 12.0)
            params[:, 3].clamp_(-12.0, 12.0)
            # 支撑边界下界 ψ >= ψ_min(θ)：投影回可行域（见 ANGLE_PSI_MIN_* / project_psi_min_）
            project_psi_min_(params, thetas)

        log_now = (verbose or progress is not None) and ((step + 1) % log_every == 0 or step == n_steps - 1)
        check_now = early_stop_enabled and (step + 1) % early_stop_interval == 0
        if log_now or check_now:
            mean_loss = per_cell_loss.mean().item()
            if log_now:
                if verbose:
                    print(f"Step {step + 1}/{n_steps}, mean loss = {mean_loss:.6e}")
                if progress is not None:
                    progress(step, n_steps, mean_loss)
            if check_now:
                loss_history.append(mean_loss)
                if len(loss_history) > history_size:
                    loss_history.pop(0)
                if len(loss_history) == history_size:
                    first, last = loss_history[0], loss_history[-1]
                    scale = max(abs(sum(loss_history) / history_size), 1e-12)
                    rel_drop = (first - last) / max(abs(first), 1e-12)
                    rel_range = (max(loss_history) - min(loss_history)) / scale
                    # 净下降小且波动小才算收敛（震荡期的 loss 可能看似没有下降）
                    if rel_drop < early_stop_tol and rel_range < early_stop_tol:
                        if verbose:
                            print(f"Converged at step {step + 1}/{n_steps} "
                                  f"(mean loss = {mean_loss:.6e}), early stop.")
                        if progress is not None and not log_now:
                            progress(step, n_steps, mean_loss)
                        break

    # 用收敛后的参数重算最终 M_inv 与每格球面 L3 损失，返回 CPU 上的结果方便下游使用
    with torch.no_grad():
        M_inv_final = compose_ltc_m_inv_geo(params, thetas)
        M_inv_det_final = torch.linalg.det(M_inv_final)
        ltc_final = ltc_pdf(M_inv_final, M_inv_det_final.unsqueeze(-1), lights)
        losses = (sample_weights * (target_distribution - ltc_final).abs().pow(3)).sum(
            dim = -1).clamp_min(1e-30).pow(1.0 / 3.0)
    return M_inv_final.detach().cpu(), losses.cpu()


def fit_ltc_matrix_ggx(theta, alpha, n_steps = 10000, n_samples = 2048, lr = 0.01, device = None,
                       loss_type = "importance", early_stop_tol = None,
                       early_stop_patience = EARLY_STOP_PATIENCE_DEFAULT,
                       early_stop_interval = EARLY_STOP_INTERVAL_DEFAULT):
    '''
    拟合一个LTC（直接优化其 3x3 矩阵 M_inv）
    一个LTC(线性变换的余弦分布)由 M_inv 定义，M_inv 固定为结构
        [[a, 0, b],
         [0, 1, 0],
         [c, 0, d]]
    返回优化后的 M_inv
    损失函数（球面 L3 误差 (∫_sphere |t - p|^3 dω)^(1/3)）的采样方式由 loss_type 选择：
      "importance" 目标 BRDF 重要性采样与球面均匀采样的混合提议（balance heuristic）
      "uniform"    整个球面（含下半球）均匀采样
    收敛早停参数 early_stop_* 见 fit_ltc_batch（early_stop_tol 为 None 时关闭）
    （批大小为 1 复用批量优化）
    '''

    M_inv, losses = fit_ltc_batch(
        "ggx", [theta], [alpha],
        n_steps = n_steps, n_samples = n_samples, lr = lr, device = device,
        verbose = True, log_every = 1000, loss_type = loss_type,
        early_stop_tol = early_stop_tol, early_stop_patience = early_stop_patience,
        early_stop_interval = early_stop_interval,
    )

    # 返回 CPU 上的 M_inv，方便下游（如 numpy / matplotlib）直接使用
    return M_inv[0], float(losses[0])


def fit_ltc_matrix_phong(theta, alpha, n_steps = 10000, n_samples = 2048, lr = 0.01, device = None,
                         loss_type = "importance", early_stop_tol = None,
                         early_stop_patience = EARLY_STOP_PATIENCE_DEFAULT,
                         early_stop_interval = EARLY_STOP_INTERVAL_DEFAULT):
    '''
    拟合一个LTC（直接优化其 3x3 矩阵 M_inv）
    一个LTC(线性变换的余弦分布)由 M_inv 定义，M_inv 固定为结构
        [[a, 0, b],
         [0, 1, 0],
         [c, 0, d]]
    返回优化后的 M_inv
    损失函数（球面 L3 误差 (∫_sphere |t - p|^3 dω)^(1/3)）的采样方式由 loss_type 选择：
      "importance" 目标 BRDF 重要性采样与球面均匀采样的混合提议（balance heuristic）
      "uniform"    整个球面（含下半球）均匀采样
    收敛早停参数 early_stop_* 见 fit_ltc_batch（early_stop_tol 为 None 时关闭）
    （批大小为 1 复用批量优化）
    '''

    M_inv, losses = fit_ltc_batch(
        "phong", [theta], [alpha],
        n_steps = n_steps, n_samples = n_samples, lr = lr, device = device,
        verbose = True, log_every = 1000, loss_type = loss_type,
        early_stop_tol = early_stop_tol, early_stop_patience = early_stop_patience,
        early_stop_interval = early_stop_interval,
    )

    # 返回 CPU 上的 M_inv，方便下游（如 numpy / matplotlib）直接使用
    return M_inv[0], float(losses[0])
