import math

import torch
import torch.optim as optim

from BRDF import (phong_pdf, ggx_pdf, ltc_pdf, ggx_importance_sample, phong_importance_sample,
                  hemisphere_uniform_sample, directional_albedo)

# 损失函数类型：
#   "importance": 在目标 BRDF 波瓣内做重要性采样（GGX VNDF / Phong），在样本方向上比较 pdf
#   "uniform":    在法线半球上均匀采样，在均匀分布的方向上比较 pdf
# 注意：uniform 采样在小 alpha 时波瓣内几乎采不到样本（期望样本数 ~ N·alpha²），目标在样本上
# 恒为 0，拟合结果没有意义；小粗糙度请使用 importance（默认）
LOSS_TYPES = ("importance", "uniform")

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


# 批量拟合：一次优化 P 个 (theta, alpha) 组合，充分利用 GPU
# brdf: "ggx" | "phong"
# loss_type: "importance" | "uniform"，见 LOSS_TYPES
# thetas: [P] 弧度；alphas: [P]（phong 下作为 roughness，语义与单格拟合一致）
# verbose / progress：每 log_every 步输出一次当前批次的平均 loss
#   progress(step, total_steps, mean_loss) 供外部刷新进度与剩余时间估算
# 返回 (M_inv [P, 3, 3] CPU, losses [P] CPU)
def fit_ltc_batch(brdf, thetas, alphas, n_steps = 10000, n_samples = 2048, lr = 0.01, device = None,
                  verbose = False, log_every = 1000, progress = None, loss_type = "importance"):
    if brdf not in ("ggx", "phong"):
        raise ValueError(f"未知 BRDF 类型: {brdf}")
    if loss_type not in LOSS_TYPES:
        raise ValueError(f"未知损失函数类型: {loss_type}")
    if device is None:
        device = get_device()
    device = torch.device(device)
    log_every = max(1, int(log_every))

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

    # 采样只做一次，所有优化步复用同一组方向
    target_pdf = ggx_pdf if brdf == "ggx" else phong_pdf
    if loss_type == "importance":
        # 重要性采样：逐格在目标 BRDF 波瓣内采样后堆叠成 [P, n_samples, 3]
        sampler = ggx_importance_sample if brdf == "ggx" else phong_importance_sample
        alpha_list = alphas.detach().cpu().tolist()
        lights = torch.stack(
            [sampler(n_samples, view_dirs[p], alpha_list[p], device) for p in range(batch)],
            dim = 0,
        )
    else:
        # 半球均匀采样：方向与 BRDF 无关，整批共用同一组方向并广播成 [P, n_samples, 3]
        lights = hemisphere_uniform_sample(n_samples, device).unsqueeze(0).expand(batch, -1, -1)

    # 目标分布 [P, n_samples]（每个格子使用自己的样本，pdf 函数在 [P] 维广播）
    target_distribution = target_pdf(view_dirs[:, None, :], alphas[:, None], lights)

    # LTC 密度在球面上积分恒为 1，而 f_r·(n·l) 的积分是方向反照率 E ≤ 1，
    # 要把目标除以 E 归一化成概率密度后再与 LTC 比较（f_r·(n·l) / E ~= LTC 密度），
    # 否则两者量级天然差 1/E 倍，逼近时 LTC 会被迫摊平变形
    albedo = torch.clamp(directional_albedo(view_dirs, alphas, brdf, device = device), min = 1e-6)  # [P]
    target_distribution = target_distribution / albedo.unsqueeze(-1)

    # 下半球也纳入损失：目标分布在下半球恒为 0，只在上半球比较时 LTC 可以把大部分质量
    # 埋到地平线以下（掠射/大粗糙度下的伪解），因此追加一组下半球均匀方向并令目标为 0
    lower = hemisphere_uniform_sample(n_samples, device)
    lower = torch.stack([lower[..., 0], lower[..., 1], -lower[..., 2]], dim = -1)
    lights = torch.cat([lights, lower.unsqueeze(0).expand(batch, -1, -1)], dim = 1)
    target_distribution = torch.cat(
        [target_distribution, torch.zeros_like(target_distribution)],
        dim = 1,
    )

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

    # 用 Adam 而非 SGD：每个 (格子, 参数) 有独立的步长自适应，各格梯度量级随 alpha
    # 差几个数量级（目标峰值 ~ 1/alpha²）时仍可用同一学习率；配合对数缩放 (w, l)，
    # W、λ 的更新是乘性的，跨 alpha 尺度一致。固定学习率的 SGD 在小 alpha 上会震荡/发散，
    # 或为了避免发散把学习率调小后大 alpha 几乎不动。
    optimizer = optim.Adam([params], lr = lr)
    # 末段（60% 步数之后）把学习率降到 0.1 倍做精细收敛：小 alpha 格的相对误差可从
    # 几个百分点降到 1% 左右（收敛到重要性采样目标本身 ~ 1/sqrt(N) 的采样噪声水平）
    lr_decay_step = int(n_steps * 0.6)

    for step in range(n_steps):
        if step == lr_decay_step:
            for group in optimizer.param_groups:
                group["lr"] = lr * 0.1
        optimizer.zero_grad()

        # 几何参数化组装 M_inv（结构 [[a, 0, b], [0, 1, 0], [c, 0, d]] 与角度/正性约束均由参数化保证）
        M_inv = compose_ltc_m_inv_geo(params, thetas)
        M_inv_det = torch.linalg.det(M_inv)
        # lights [P, n_samples, 3] @ M_inv [P, 3, 3]：按 P 配对做批量矩阵乘，结果 [P, n_samples, 3]
        # det 扩成 [P, 1] 以便和 [P, n_samples] 的 cos_theta 广播
        ltc_samples = ltc_pdf(M_inv, M_inv_det.unsqueeze(-1), lights)

        # 每格独立的 L3 损失，求和后一次反向传播（各格梯度互不影响）
        per_cell_loss = torch.norm(target_distribution - ltc_samples, p = 3, dim = -1)
        loss = per_cell_loss.sum()

        loss.backward()
        optimizer.step()

        # 防止 raw 参数漂移到 exp 溢出 / tanh 深度饱和（正常收敛远达不到这些界）
        with torch.no_grad():
            params[:, 0].clamp_(-12.0, 12.0)
            params[:, 1].clamp_(-25.0, 6.0)
            params[:, 2].clamp_(-12.0, 12.0)
            params[:, 3].clamp_(-12.0, 12.0)

        if (verbose or progress is not None) and ((step + 1) % log_every == 0 or step == n_steps - 1):
            mean_loss = per_cell_loss.mean().item()
            if verbose:
                print(f"Step {step + 1}/{n_steps}, mean loss = {mean_loss:.6e}")
            if progress is not None:
                progress(step, n_steps, mean_loss)

    # 用收敛后的参数重算最终 M_inv 与每格 L3 损失，返回 CPU 上的结果方便下游使用
    with torch.no_grad():
        M_inv_final = compose_ltc_m_inv_geo(params, thetas)
        M_inv_det_final = torch.linalg.det(M_inv_final)
        ltc_final = ltc_pdf(M_inv_final, M_inv_det_final.unsqueeze(-1), lights)
        losses = torch.norm(target_distribution - ltc_final, p = 3, dim = -1)
    return M_inv_final.detach().cpu(), losses.cpu()


def fit_ltc_matrix_ggx(theta, alpha, n_steps = 10000, n_samples = 2048, lr = 0.01, device = None,
                       loss_type = "importance"):
    '''
    拟合一个LTC（直接优化其 3x3 矩阵 M_inv）
    一个LTC(线性变换的余弦分布)由 M_inv 定义，M_inv 固定为结构
        [[a, 0, b],
         [0, 1, 0],
         [c, 0, d]]
    返回优化后的 M_inv
    损失函数的采样方式由 loss_type 选择：
      "importance" 在 GGX BRDF 波瓣内做重要性采样
      "uniform"    在法线半球上均匀采样
    （批大小为 1 复用批量优化）
    '''

    M_inv, losses = fit_ltc_batch(
        "ggx", [theta], [alpha],
        n_steps = n_steps, n_samples = n_samples, lr = lr, device = device,
        verbose = True, log_every = 1000, loss_type = loss_type,
    )

    # 返回 CPU 上的 M_inv，方便下游（如 numpy / matplotlib）直接使用
    return M_inv[0], float(losses[0])


def fit_ltc_matrix_phong(theta, alpha, n_steps = 10000, n_samples = 2048, lr = 0.01, device = None,
                         loss_type = "importance"):
    '''
    拟合一个LTC（直接优化其 3x3 矩阵 M_inv）
    一个LTC(线性变换的余弦分布)由 M_inv 定义，M_inv 固定为结构
        [[a, 0, b],
         [0, 1, 0],
         [c, 0, d]]
    返回优化后的 M_inv
    损失函数的采样方式由 loss_type 选择：
      "importance" 在 Phong BRDF 波瓣内做重要性采样
      "uniform"    在法线半球上均匀采样
    （批大小为 1 复用批量优化）
    '''

    M_inv, losses = fit_ltc_batch(
        "phong", [theta], [alpha],
        n_steps = n_steps, n_samples = n_samples, lr = lr, device = device,
        verbose = True, log_every = 1000, loss_type = loss_type,
    )

    # 返回 CPU 上的 M_inv，方便下游（如 numpy / matplotlib）直接使用
    return M_inv[0], float(losses[0])
