import math

import torch
import torch.optim as optim
import torch.nn.functional as F

# 法线空间
# Z轴朝上
# 右手系

def phong_pdf(view_dir, roughness, light_dir):
    # roughness 可以是标量或逐样本张量（批量拟合时每个格子有各自的 roughness）
    roughness = torch.clamp(
        torch.as_tensor(roughness, dtype = light_dir.dtype, device = light_dir.device),
        min = 1e-5,
    )
    # Phong 指数不能为负（roughness > 1 时）
    alpha = torch.clamp(2 / (roughness * roughness) - 2, min = 0.0)
    # 半程向量（显式指定 dim=-1，兼容 [P, N, 3] 的批量广播）
    half_dir = F.normalize(view_dir + light_dir, dim = -1)
    z_dir = light_dir.new_tensor([0.0,0.0,1.0])
    # 显式乘加，兼容 [P, N, 3] 的批量广播
    VdotN = torch.sum(view_dir * z_dir, dim = -1)
    LdotN = torch.sum(light_dir * z_dir, dim = -1)
    HdotV = torch.sum(half_dir * view_dir, dim = -1)
    HdotN = torch.clamp(torch.sum(half_dir * z_dir, dim = -1), min = 0.0)
    NDF = (alpha + 2) / (2 * torch.pi) * (HdotN ** alpha)
    G = torch.min(torch.ones_like(LdotN), torch.min(2 * HdotN * VdotN / HdotV, 2 * HdotN * LdotN / HdotV))
    # 与 ggx_pdf 同量纲：返回 f_r * (n·l)
    return NDF * G / (4 * VdotN)
    

# view_dir总是在z-x平面 x > 0
def ggx_pdf(view_dir, alpha, light_dir):
    alpha_2 = alpha * alpha
    # 半程向量（显式指定 dim=-1，兼容 [P, N, 3] 的批量广播）
    half_dir = F.normalize(view_dir + light_dir, dim = -1)
    z_dir = light_dir.new_tensor([0.0,0.0,1.0])
    # 显式乘加，兼容 [P, N, 3] 的批量广播
    HdotV = torch.sum(view_dir * half_dir, dim = -1)
    HdotN = torch.sum(z_dir * half_dir, dim = -1)
    LdotN = torch.sum(light_dir * z_dir, dim = -1)
    VdotN = torch.sum(view_dir * z_dir, dim = -1)
    NDF = alpha_2 / (torch.pi * ( HdotN ** 2 * (alpha_2 - 1) + 1)**2)
    G = torch.min(torch.ones_like(LdotN), torch.min(2 * HdotN * VdotN / HdotV, 2 * HdotN * LdotN / HdotV))
    #return NDF * G / (4 * LdotN * VdotN)
    return NDF * G / (4 * VdotN)
    
# omega相当于light_dir
def ltc_pdf(M_inv, M_inv_det, omega):
    omega_0 = torch.matmul(omega, M_inv)
    # omega_0 的 z 分量即 (omega M^-1)·z，兼容批量形状
    cos_theta = omega_0[..., 2]
    # LTC 是 clamped cosine 经线性变换推前得到的分布，换元带球面雅可比 |det(M_inv)| / ||omega_0||^3，
    # 再乘源方向余弦 cosθ_0 = omega_0.z / ||omega_0||，合起来分母为 ||omega_0||^4；
    # 该密度在整个球面上的积分恒为 1，且对 M_inv 的整体缩放不变
    # omega_0.z <= 0 的方向不在 LTC 的支撑集内，密度为 0（不能为负）
    return torch.clamp(torch.abs(M_inv_det) * cos_theta / (torch.pi * torch.linalg.norm(omega_0, dim=-1) ** 4), min = 0.0)
    
def get_device():
    # 有 CUDA 就用 GPU，否则回退到 CPU
    # （LTC_solver.py 里有同名函数，但这里不能反向 import，避免循环依赖）
    return torch.device("cuda" if torch.cuda.is_available() else "cpu")


# 方向反照率 E = ∫_上半球 f_r(omega, omega_v) (n·omega) d_omega
# 即拟合目标（ggx_pdf / phong_pdf）在整个球面上的积分（下半球目标恒为 0）
# LTC 密度积分恒为 1，拟合时先要把目标除以 E 归一化成概率密度：f_r·(n·l) / E ~= LTC 密度
# 用半程向量空间做 NDF 重要性采样，alpha 很小（波瓣很窄）时也稳定，避免均匀采样的高方差：
#   换元 omega = 2(v·h)h - v，d_omega = 4 (v·h) d_h
#   E = ∫ D(h) G(h) (v·h) / (n·v) d_h = E_{h ~ D(h)(n·h)}[ G(h) (v·h) / ((n·v)(n·h)) ]
# 只计入反射方向落在上半球的 h（其余 h 对应的目标为 0）
# view_dir: [..., 3]，alpha: [...]（ggx 为 alpha，phong 为 roughness），返回 [...] 与 view_dir 前导维一致
def directional_albedo(view_dir, alpha, brdf = "ggx", n_samples = 16384, device = None):
    if device is None:
        device = get_device()
    view_dir = torch.as_tensor(view_dir, dtype = torch.float32, device = device)
    batch_shape = view_dir.shape[:-1]
    v = F.normalize(view_dir.reshape(-1, 3), dim = -1)                  # [P, 3]
    P = v.shape[0]
    alpha = torch.broadcast_to(
        torch.as_tensor(alpha, dtype = torch.float32, device = device).reshape(-1),
        (P,),
    )                                                                   # [P]
    a = torch.clamp(alpha, min = 1e-5).unsqueeze(-1)                    # [P, 1]

    u1 = torch.rand(P, n_samples, device = device)
    u2 = torch.rand(P, n_samples, device = device)
    phi = 2.0 * math.pi * u2
    if brdf == "ggx":
        # GGX NDF 采样：h ~ D(h)(n·h)，cos²θ_h = (1 - u) / (u (alpha² - 1) + 1)
        a2 = a * a
        cos_h = torch.sqrt((1.0 - u1) / torch.clamp(u1 * (a2 - 1.0) + 1.0, min = 1e-20))
    elif brdf == "phong":
        # Phong NDF 采样：h ~ (n·h)^(exponent+1)，cosθ_h = u^(1/(exponent+2))
        exponent = torch.clamp(2.0 / (a * a) - 2.0, min = 0.0)
        cos_h = torch.pow(torch.clamp(u1, min = 1e-38), 1.0 / (exponent + 2.0))
    else:
        raise ValueError(f"未知 BRDF 类型: {brdf}")
    cos_h = torch.clamp(cos_h, max = 1.0)
    sin_h = torch.sqrt(torch.clamp(1.0 - cos_h * cos_h, min = 0.0))
    h = torch.stack([sin_h * torch.cos(phi), sin_h * torch.sin(phi), cos_h], dim = -1)  # [P, N, 3]

    v_exp = v.unsqueeze(1)                                              # [P, 1, 3]
    v_dot_h = torch.clamp(torch.sum(v_exp * h, dim = -1), min = 1e-6)   # [P, N]
    l = 2.0 * v_dot_h.unsqueeze(-1) * h - v_exp                         # 反射方向 l = 2(v·h)h - v
    cos_l = l[..., 2]
    cos_v = torch.clamp(v[..., 2], min = 1e-6).unsqueeze(-1)            # [P, 1]
    # 与 ggx_pdf / phong_pdf 相同的 G 公式
    G = torch.min(torch.ones_like(cos_l), torch.min(
        2.0 * cos_h * cos_v / v_dot_h,
        2.0 * cos_h * torch.clamp(cos_l, min = 0.0) / v_dot_h,
    ))
    # 权重 G(h) (v·h) / ((n·v)(n·h))；反射方向在下半球的 h 对目标积分贡献为 0
    weight = torch.where(cos_l > 0.0, G * v_dot_h / (cos_v * cos_h), torch.zeros_like(G))
    return weight.mean(dim = -1).reshape(batch_shape)

# 在球面采样
# 根据与z轴的cos值权重采样
# 采样后沿y轴旋转rotate_rad
def cos_distrubution_sample(n_samples, rotate_rad, device = None):
    if device is None:
        device = get_device()
    eps = torch.rand(n_samples, device = device)          # cos^2(theta) ~ U[0,1)
    cos_theta = torch.sqrt(eps)
    sin_theta = torch.sqrt(1.0 - eps)
    phi = 2.0 * math.pi * torch.rand(n_samples, device = device)
    x = torch.cos(phi) * sin_theta
    y = torch.sin(phi) * sin_theta
    z = cos_theta
    
    samples = torch.stack([x, y, z], dim = -1)
    
    cos_theta = math.cos(rotate_rad)
    sin_theta = math.sin(rotate_rad)
    rot = torch.tensor([[cos_theta,0,sin_theta],[0,1,0],[-sin_theta, 0, cos_theta]], device = device)
    return torch.matmul(samples, rot)


# 半球均匀采样：在 +z 半球上按立体角均匀分布采样（概率密度恒为 1 / (2π)）
# 返回上半球的入射方向 [n_samples, 3]
def hemisphere_uniform_sample(n_samples, device = None):
    if device is None:
        device = get_device()
    cos_theta = torch.rand(n_samples, device = device)          # 立体角均匀 => cos 在 [0, 1) 均匀
    sin_theta = torch.sqrt(torch.clamp(1.0 - cos_theta * cos_theta, min = 0.0))
    phi = 2.0 * math.pi * torch.rand(n_samples, device = device)
    x = torch.cos(phi) * sin_theta
    y = torch.sin(phi) * sin_theta
    z = cos_theta
    return torch.stack([x, y, z], dim = -1)


# GGX 重要性采样（可见法线分布 VNDF，Heitz 2018）
# 采样落在 GGX 波瓣内，返回上半球的入射方向 [n_samples, 3]
# 反射到表面以下的方向会被拒绝并重新采样；极端情况下用余弦采样补齐数量
def ggx_importance_sample(n_samples, view_dir, alpha, device = None):
    if device is None:
        device = get_device()
    alpha = max(float(alpha), 1e-5)
    view_dir = torch.as_tensor(view_dir, dtype = torch.float32, device = device).reshape(3)
    Ve = F.normalize(view_dir, dim = -1)

    # 拉伸空间下的视线方向
    Vh = F.normalize(torch.stack([alpha * Ve[0], alpha * Ve[1], Ve[2]]), dim = -1)

    # 与 Vh 正交的切向基
    lensq = Vh[0] * Vh[0] + Vh[1] * Vh[1]
    if float(lensq) > 1e-20:
        T1 = torch.stack([-Vh[1], Vh[0], torch.zeros_like(Vh[0])]) / torch.sqrt(lensq)
    else:
        T1 = torch.tensor([1.0, 0.0, 0.0], device = device)
    T2 = torch.cross(Vh, T1, dim = -1)

    collected = []
    count = 0
    for _ in range(32):
        batch = int((n_samples - count) * 2) + 64
        u1 = torch.rand(batch, device = device)
        u2 = torch.rand(batch, device = device)

        # 单位圆盘采样（Heitz 2018 VNDF 的扭曲）
        r = torch.sqrt(u1)
        phi = 2.0 * math.pi * u2
        t1 = r * torch.cos(phi)
        t2 = r * torch.sin(phi)
        s = 0.5 * (1.0 + Vh[2])
        t2 = (1.0 - s) * torch.sqrt(torch.clamp(1.0 - t1 * t1, min = 0.0)) + s * t2
        Nh = (
            t1.unsqueeze(-1) * T1
            + t2.unsqueeze(-1) * T2
            + torch.sqrt(torch.clamp(1.0 - t1 * t1 - t2 * t2, min = 0.0)).unsqueeze(-1) * Vh
        )

        # 还原回原空间，得到可见法线
        Ne = torch.stack(
            [alpha * Nh[:, 0], alpha * Nh[:, 1], torch.clamp(Nh[:, 2], min = 0.0)],
            dim = -1,
        )
        Ne = F.normalize(Ne, dim = -1)

        # 反射得到入射方向 L = 2(V·h)h - V
        L = 2.0 * torch.sum(Ne * Ve, dim = -1, keepdim = True) * Ne - Ve
        L = F.normalize(L, dim = -1)

        keep = L[:, 2] > 1e-6
        if keep.any():
            collected.append(L[keep])
            count += int(keep.sum().item())
        if count >= n_samples:
            break

    if collected:
        samples = torch.cat(collected, dim = 0)
    else:
        samples = torch.empty(0, 3, device = device)
    if samples.shape[0] < n_samples:
        # 极端情况（视线几乎平行表面）下用余弦采样补齐
        samples = torch.cat(
            [samples, cos_distrubution_sample(n_samples - samples.shape[0], 0, device)],
            dim = 0,
        )
    return samples[:n_samples]


# Phong 重要性采样（NDF ∝ cos^n）
# 采样落在 Phong 波瓣内，返回上半球的入射方向 [n_samples, 3]
def phong_importance_sample(n_samples, view_dir, roughness, device = None):
    if device is None:
        device = get_device()
    roughness = max(float(roughness), 1e-5)
    exponent = max(2.0 / (roughness * roughness) - 2.0, 0.0)
    view_dir = torch.as_tensor(view_dir, dtype = torch.float32, device = device).reshape(3)
    Ve = F.normalize(view_dir, dim = -1)

    collected = []
    count = 0
    for _ in range(32):
        batch = int((n_samples - count) * 2) + 64
        u1 = torch.rand(batch, device = device)
        u2 = torch.rand(batch, device = device)

        # cos^n 分布的逆变换采样
        # sin^2 = 1 - u^(2/(n+1))，用 expm1 避免小角度下的精度损失
        log_term = 2.0 * torch.log(torch.clamp(u1, min = 1e-38)) / (exponent + 1.0)
        sin_sq = torch.clamp(-torch.expm1(log_term), min = 0.0, max = 1.0)
        sin_theta = torch.sqrt(sin_sq)
        cos_theta = torch.sqrt(torch.clamp(1.0 - sin_sq, min = 0.0))
        phi = 2.0 * math.pi * u2
        half_dir = torch.stack(
            [sin_theta * torch.cos(phi), sin_theta * torch.sin(phi), cos_theta],
            dim = -1,
        )

        # 反射得到入射方向 L = 2(V·h)h - V
        L = 2.0 * torch.sum(half_dir * Ve, dim = -1, keepdim = True) * half_dir - Ve
        L = F.normalize(L, dim = -1)

        keep = L[:, 2] > 1e-6
        if keep.any():
            collected.append(L[keep])
            count += int(keep.sum().item())
        if count >= n_samples:
            break

    if collected:
        samples = torch.cat(collected, dim = 0)
    else:
        samples = torch.empty(0, 3, device = device)
    if samples.shape[0] < n_samples:
        # 极端情况（视线几乎平行表面）下用余弦采样补齐
        samples = torch.cat(
            [samples, cos_distrubution_sample(n_samples - samples.shape[0], 0, device)],
            dim = 0,
        )
    return samples[:n_samples]