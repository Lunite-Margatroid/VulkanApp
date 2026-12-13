import torch
import torch.optim as optim

from BRDF import phong_pdf, ggx_pdf, ltc_pdf, ggx_importance_sample, phong_importance_sample

def get_device():
    # 有 CUDA 就用 GPU，否则回退到 CPU
    return torch.device("cuda" if torch.cuda.is_available() else "cpu")


# LTC 拟合矩阵的结构约束（[1,1] = 1 只用于固定整体缩放，整体缩放不改变 LTC 分布）：
#     M_inv = [[a, 0, b],
#              [0, 1, 0],
#              [c, 0, d]]
# 自由参数为 a = M[0,0]、b = M[0,2]、c = M[2,0]、d = M[2,2]；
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


# 批量拟合：一次优化 P 个 (theta, alpha) 组合，充分利用 GPU
# brdf: "ggx" | "phong"
# thetas: [P] 弧度；alphas: [P]（phong 下作为 roughness，语义与单格拟合一致）
# verbose / progress：每 log_every 步输出一次当前批次的平均 loss
#   progress(step, total_steps, mean_loss) 供外部刷新进度与剩余时间估算
# 返回 (M_inv [P, 3, 3] CPU, losses [P] CPU)
def fit_ltc_batch(brdf, thetas, alphas, n_steps = 10000, n_samples = 2048, lr = 0.01, device = None,
                  verbose = False, log_every = 1000, progress = None):
    if brdf not in ("ggx", "phong"):
        raise ValueError(f"未知 BRDF 类型: {brdf}")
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

    # 重要性采样只做一次：逐格采样后堆叠成 [P, n_samples, 3]
    sampler = ggx_importance_sample if brdf == "ggx" else phong_importance_sample
    target_pdf = ggx_pdf if brdf == "ggx" else phong_pdf
    alpha_list = alphas.detach().cpu().tolist()
    lights = torch.stack(
        [sampler(n_samples, view_dirs[p], alpha_list[p], device) for p in range(batch)],
        dim = 0,
    )

    # 目标分布 [P, n_samples]（每个格子使用自己的样本，pdf 函数在 [P] 维广播）
    target_distribution = target_pdf(view_dirs[:, None, :], alphas[:, None], lights)

    # 初始矩阵：绕 y 轴负向旋转 theta，即把 LTC 波瓣初始朝向镜面反射方向
    # （目标 BRDF 波瓣位于 -theta 一侧；拟合结果的旋转角也普遍为负向）
    #     R_y(-theta) = [[  cos, 0, -sin],
    #                    [    0, 1,    0],
    #                    [  sin, 0,  cos]]
    # 对应自由参数 (a, b, c, d) = (cos(theta), -sin(theta), sin(theta), cos(theta))
    cos_t = torch.cos(thetas)
    sin_t = torch.sin(thetas)
    params = torch.stack([cos_t, -sin_t, sin_t, cos_t], dim = -1).requires_grad_(True)
    optimizer = optim.SGD([params], lr = lr)

    losses = torch.zeros(batch, device = device)
    for step in range(n_steps):
        optimizer.zero_grad()

        # 结构 [[a, 0, b], [0, 1, 0], [c, 0, d]] 由参数直接组装
        M_inv = compose_ltc_m_inv(params)
        M_inv_det = torch.linalg.det(M_inv)
        # lights [P, n_samples, 3] @ M_inv [P, 3, 3]：按 P 配对做批量矩阵乘，结果 [P, n_samples, 3]
        # det 扩成 [P, 1] 以便和 [P, n_samples] 的 cos_theta 广播
        ltc_samples = ltc_pdf(M_inv, M_inv_det.unsqueeze(-1), lights)

        # 每格独立的 L3 损失，求和后一次反向传播（各格梯度互不影响）
        per_cell_loss = torch.norm(target_distribution - ltc_samples, p = 3, dim = -1)
        loss = per_cell_loss.sum()

        loss.backward()
        optimizer.step()

        if step == n_steps - 1:
            losses = per_cell_loss.detach().clone()

        if (verbose or progress is not None) and ((step + 1) % log_every == 0 or step == n_steps - 1):
            mean_loss = per_cell_loss.mean().item()
            if verbose:
                print(f"Step {step + 1}/{n_steps}, mean loss = {mean_loss:.6e}")
            if progress is not None:
                progress(step, n_steps, mean_loss)

    # 返回 CPU 上的 M_inv / loss 方便下游使用
    return compose_ltc_m_inv(params).detach().cpu(), losses.cpu()


def fit_ltc_matrix_ggx(theta, alpha, n_steps = 10000, n_samples = 2048, lr = 0.01, device = None):
    '''
    拟合一个LTC（直接优化其 3x3 矩阵 M_inv）
    一个LTC(线性变换的余弦分布)由 M_inv 定义，M_inv 固定为结构
        [[a, 0, b],
         [0, 1, 0],
         [c, 0, d]]
    返回优化后的 M_inv
    采样在 GGX BRDF 波瓣内做重要性采样（批大小为 1 复用批量优化）
    '''

    M_inv, losses = fit_ltc_batch(
        "ggx", [theta], [alpha],
        n_steps = n_steps, n_samples = n_samples, lr = lr, device = device,
        verbose = True, log_every = 1000,
    )

    # 返回 CPU 上的 M_inv，方便下游（如 numpy / matplotlib）直接使用
    return M_inv[0], float(losses[0])


def fit_ltc_matrix_phong(theta, alpha, n_steps = 10000, n_samples = 2048, lr = 0.01, device = None):
    '''
    拟合一个LTC（直接优化其 3x3 矩阵 M_inv）
    一个LTC(线性变换的余弦分布)由 M_inv 定义，M_inv 固定为结构
        [[a, 0, b],
         [0, 1, 0],
         [c, 0, d]]
    返回优化后的 M_inv
    采样在 Phong BRDF 波瓣内做重要性采样（批大小为 1 复用批量优化）
    '''

    M_inv, losses = fit_ltc_batch(
        "phong", [theta], [alpha],
        n_steps = n_steps, n_samples = n_samples, lr = lr, device = device,
        verbose = True, log_every = 1000,
    )

    # 返回 CPU 上的 M_inv，方便下游（如 numpy / matplotlib）直接使用
    return M_inv[0], float(losses[0])
