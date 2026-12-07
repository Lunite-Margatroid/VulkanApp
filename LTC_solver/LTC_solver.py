import torch
import torch.optim as optim
import torch.nn.functional as F

import math

from BRDF import phong_pdf, ggx_pdf, ltc_pdf, ggx_importance_sample, phong_importance_sample

def get_device():
    # 有 CUDA 就用 GPU，否则回退到 CPU
    return torch.device("cuda" if torch.cuda.is_available() else "cpu")

def fit_ltc_matrix_ggx(theta, alpha, n_steps = 10000, n_samples = 2048, lr = 0.01, device = None):
    '''
    拟合一个LTC（直接优化其 3x3 矩阵 M_inv）
    一个LTC(线性变换的余弦分布)由 M_inv 定义，返回优化后的 M_inv
    采样在 BRDF 波瓣内做重要性采样
    '''

    if device is None:
        device = get_device()
    device = torch.device(device)

    # 初始化变换矩阵 M_inv（直接作为优化变量）
    # 该矩阵定义了一个LTC；M_inv 整体缩放不改变 LTC 分布
    #M_inv = torch.tensor([[math.cos(theta),0,math.sin(theta)],[0,1,0],[-math.sin(theta),0,math.cos(theta)]], requires_grad = True)
    M_inv = torch.eye(3, requires_grad = True, device = device)
    
    # 使用SGD优化器
    optimizer = optim.SGD([M_inv], lr = lr)

    # 冻结分量的位置（行列均从 1 开始计数）：
    # 1行2列、2行1列、2行3列、3行2列恒为 0；3行3列恒为 1
    # 冻结后 M_inv 固定为各向同性 LTC 的结构（[2,2] = 1 只用于固定缩放尺度）：
    # [[*, 0, *],
    #  [0, *, 0],
    #  [*, 0, 1]]
    frozen_rows = torch.tensor([0, 1, 1, 2], device = device)
    frozen_cols = torch.tensor([1, 0, 2, 1], device = device)

    # n_samples x 3
    # 采样在视方向确定后于波瓣内进行重要性采样（见下方）

    # 视方向位于 xz 平面，与 +z 法线的夹角为 theta
    view_dir = torch.tensor([math.sin(theta), 0, math.cos(theta)], device = device)

    # GGX BRDF采样
    # 各向同性
    # 忽略Fresnel项
    #brdf = ggx_pdf(view_dir, alpha, vec_samples)

    # LTC 密度是积分为 1 的概率密度，目标取 f_r * (n·l)
    # 损失按采样分布加权：样本落在 BRDF 波瓣内，拟合重点在目标高密度区域
    #cos_l = vec_samples[:, 2]
    #target_distribution = brdf * cos_l / (torch.pi * brdf.mean())
    
    # 在 BRDF 波瓣内做重要性采样（GGX 可见法线分布 VNDF）
    # 避免小 alpha 时余弦采样几乎落不进波瓣
    vec_samples = ggx_importance_sample(n_samples, view_dir, alpha, device)

    target_distribution = ggx_pdf(view_dir, alpha, vec_samples)
    
    final_loss = 0.0
    for step in range(n_steps):
        optimizer.zero_grad()
        
        # 采样LTC（优化变量就是 M_inv）
        # 一个LTC(线性变换的余弦分布)由 M_inv 定义
        M_inv_det = torch.linalg.det(M_inv)
        ltc_samples = ltc_pdf(M_inv, M_inv_det, vec_samples)
        
        # 计算损失
        # 目标分布与 LTC 密度之间的 L3 距离（两者都积分为 1）
        loss = torch.norm(target_distribution - ltc_samples, p = 3)

        loss.backward()
        optimizer.step()

        # 投影回约束：被冻结的分量恒为 0，3行3列恒为 1
        with torch.no_grad():
            M_inv[frozen_rows, frozen_cols] = 0.0
            M_inv[2, 2] = 1.0

        # 只在记录日志时取标量，避免每一步都触发 GPU 同步
        if step % 1000 == 0 or step == n_steps - 1:
            final_loss = loss.item()
            print(f"Step {step}, Loss: {final_loss}")
            
    
    # 返回 CPU 上的 M_inv，方便下游（如 numpy / matplotlib）直接使用
    return M_inv.detach().cpu(), final_loss
    

def fit_ltc_matrix_phong(theta, alpha, n_steps = 10000, n_samples = 2048, lr = 0.01, device = None):
    '''
    拟合一个LTC（直接优化其 3x3 矩阵 M_inv）
    一个LTC(线性变换的余弦分布)由 M_inv 定义，返回优化后的 M_inv
    采样在 BRDF 波瓣内做重要性采样
    '''

    if device is None:
        device = get_device()
    device = torch.device(device)

    # 初始化变换矩阵 M_inv（直接作为优化变量）
    # 该矩阵定义了一个LTC；M_inv 整体缩放不改变 LTC 分布
    #M_inv = torch.tensor([[math.cos(theta),0,math.sin(theta)],[0,1,0],[-math.sin(theta),0,math.cos(theta)]], requires_grad = True)
    M_inv = torch.eye(3, requires_grad = True, device = device)
    
    # 使用SGD优化器
    optimizer = optim.SGD([M_inv], lr = lr)

    # 冻结分量的位置（行列均从 1 开始计数）：
    # 1行2列、2行1列、2行3列、3行2列恒为 0；3行3列恒为 1
    # 冻结后 M_inv 固定为各向同性 LTC 的结构（[2,2] = 1 只用于固定缩放尺度）：
    # [[*, 0, *],
    #  [0, *, 0],
    #  [*, 0, 1]]
    frozen_rows = torch.tensor([0, 1, 1, 2], device = device)
    frozen_cols = torch.tensor([1, 0, 2, 1], device = device)

    # n_samples x 3
    # 采样在视方向确定后于波瓣内进行重要性采样（见下方）

    # 视方向位于 xz 平面，与 +z 法线的夹角为 theta
    view_dir = torch.tensor([math.sin(theta), 0, math.cos(theta)], device = device)

    # GGX BRDF采样
    # 各向同性
    # 忽略Fresnel项
    #brdf = ggx_pdf(view_dir, alpha, vec_samples)

    # LTC 密度是积分为 1 的概率密度，目标取 f_r * (n·l)
    # 损失按采样分布加权：样本落在 BRDF 波瓣内，拟合重点在目标高密度区域
    #cos_l = vec_samples[:, 2]
    #target_distribution = brdf * cos_l / (torch.pi * brdf.mean())
    
    # 在 BRDF 波瓣内做重要性采样（Phong NDF 采样）
    # 避免小 alpha 时余弦采样几乎落不进波瓣
    vec_samples = phong_importance_sample(n_samples, view_dir, alpha, device)

    target_distribution = phong_pdf(view_dir, alpha, vec_samples)
    
    final_loss = 0.0
    for step in range(n_steps):
        optimizer.zero_grad()
        
        # 采样LTC（优化变量就是 M_inv）
        # 一个LTC(线性变换的余弦分布)由 M_inv 定义
        M_inv_det = torch.linalg.det(M_inv)
        ltc_samples = ltc_pdf(M_inv, M_inv_det, vec_samples)
        
        # 计算损失
        # 目标分布与 LTC 密度之间的 L3 距离（两者都积分为 1）
        loss = torch.norm(target_distribution - ltc_samples, p = 3)

        loss.backward()
        optimizer.step()

        # 投影回约束：被冻结的分量恒为 0，3行3列恒为 1
        with torch.no_grad():
            M_inv[frozen_rows, frozen_cols] = 0.0
            M_inv[2, 2] = 1.0

        # 只在记录日志时取标量，避免每一步都触发 GPU 同步
        if step % 1000 == 0 or step == n_steps - 1:
            final_loss = loss.item()
            print(f"Step {step}, Loss: {final_loss}")
            
    
    # 返回 CPU 上的 M_inv，方便下游（如 numpy / matplotlib）直接使用
    return M_inv.detach().cpu(), final_loss