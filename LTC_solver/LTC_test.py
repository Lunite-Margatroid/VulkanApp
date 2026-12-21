'''
拟合指定 alpha / theta 下的 LTC 矩阵，并输出：
    1. 拟合得到的 3x3 LTC 矩阵 M_inv
    2. 拟合损失的最终值 L3
    3. 两张等距柱状投影（equirectangular）图：
       一张是 BRDF 在球面上的分布（与拟合时的目标分布一致，即 f_r * (n·l) 按方向反照率归一化），
       一张是拟合出的 LTC 在球面上的分布。

用法：
    python LTC_test.py <brdf> <alpha> <cos_theta> [n_samples] [n_steps] [lr] [options]

    brdf       : ggx / phong
    alpha      : BRDF 参数（phong 下作为 roughness 换算指数：n = 2 / alpha^2 - 2）
    cos_theta  : 视方向与法线夹角的余弦值（0 < cos_theta <= 1）
    n_samples  : 拟合时球面采样数量（默认 2048）
    n_steps    : 优化步数（默认 10000）
    lr         : 学习率（默认 0.01）

示例：
    python LTC_test.py ggx 0.5 0.7071
    python LTC_test.py phong 0.3 0.866 4096 20000 0.005 --log
    python LTC_test.py ggx 0.5 0.7071 --loss uniform

损失函数（--loss，两者都估计球面误差积分 ∫_sphere |t - p|^3 dω）：
    importance  目标 BRDF 重要性采样与球面均匀采样的混合提议（默认）
    uniform     整个球面（含下半球）均匀采样

收敛早停（可选，默认关闭，不指定 --early-stop-tol 时跑满 n_steps）：
    每 --early-stop-interval 步记录一次平均 loss，取最近 --early-stop-patience + 1 个
    检查点作为窗口；窗口内净相对下降与波动幅度（(max - min) / mean）都小于
    --early-stop-tol 时判定收敛并提前结束。
    示例：python LTC_test.py ggx 0.5 0.7071 --early-stop-tol 1e-4
'''

import argparse
import math
import os

import numpy as np
import torch

import matplotlib
matplotlib.use("Agg")  # 无窗口后端，直接保存图片
import matplotlib.pyplot as plt
from matplotlib import colormaps

from BRDF import ggx_pdf, phong_pdf, ltc_pdf, directional_albedo
from LTC_solver import (fit_ltc_matrix_ggx, fit_ltc_matrix_phong, LOSS_TYPES,
                        EARLY_STOP_INTERVAL_DEFAULT, EARLY_STOP_PATIENCE_DEFAULT)

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))


def parse_args():
    parser = argparse.ArgumentParser(
        description = "拟合给定 alpha 和 theta 的 LTC 矩阵，并输出 BRDF / LTC 的等距柱状投影分布图。"
    )
    parser.add_argument("brdf", type = str.lower, choices = ["ggx", "phong"], help = "BRDF 类型")
    parser.add_argument("alpha", type = float, help = "BRDF 参数 alpha（phong 下按 roughness 换算指数：n = 2 / alpha^2 - 2）")
    parser.add_argument("cos_theta", type = float, help = "视方向与法线夹角的余弦值（0 < cos_theta <= 1）")
    parser.add_argument("n_samples", type = int, nargs = "?", default = 2048, help = "拟合时球面采样数量（默认 2048）")
    parser.add_argument("n_steps", type = int, nargs = "?", default = 10000, help = "优化步数（默认 10000）")
    parser.add_argument("lr", type = float, nargs = "?", default = 0.01, help = "学习率（默认 0.01）")
    parser.add_argument("--res", type = int, default = 512, help = "投影图宽度，高度为一半（默认 512）")
    parser.add_argument("--loss", type = str.lower, choices = LOSS_TYPES, default = "importance",
                        help = "损失函数：importance=混合提议采样（默认），uniform=全球面均匀采样")
    parser.add_argument("--log", action = "store_true", help = "使用 log(1 + pdf) 显示，便于观察分布尾部")
    parser.add_argument("--out-dir", default = None, help = "输出目录（默认 <脚本目录>/ltc_output）")
    parser.add_argument("--device", default = None, help = "torch 设备，如 cuda / cpu（默认自动选择）")
    parser.add_argument("--seed", type = int, default = None, help = "随机种子（可选，便于复现）")
    parser.add_argument("--early-stop-tol", type = float, default = None,
                        help = "收敛早停阈值：窗口内平均 loss 的净相对下降与波动幅度都小于该值时判定收敛"
                               "（默认不启用，建议 1e-4）")
    parser.add_argument("--early-stop-patience", type = int, default = EARLY_STOP_PATIENCE_DEFAULT,
                        help = f"收敛判定窗口包含的检查间隔数，窗口长 patience+1 个检查点"
                               f"（默认 {EARLY_STOP_PATIENCE_DEFAULT}，需配合 --early-stop-tol）")
    parser.add_argument("--early-stop-interval", type = int, default = EARLY_STOP_INTERVAL_DEFAULT,
                        help = f"每多少步检查一次收敛（默认 {EARLY_STOP_INTERVAL_DEFAULT}，需配合 --early-stop-tol）")
    args = parser.parse_args()

    if args.alpha <= 0:
        parser.error("alpha 必须大于 0")
    if not 0.0 < args.cos_theta <= 1.0:
        parser.error("cos_theta 必须在 (0, 1] 之间")
    if args.n_samples <= 0:
        parser.error("采样数量必须大于 0")
    if args.n_steps < 0:
        parser.error("步数必须非负")
    if args.lr <= 0:
        parser.error("学习率必须大于 0")
    if args.res < 16:
        parser.error("--res 至少为 16")
    if args.early_stop_tol is not None and args.early_stop_tol <= 0:
        parser.error("--early-stop-tol 必须大于 0")
    if args.early_stop_patience <= 0:
        parser.error("--early-stop-patience 必须大于 0")
    if args.early_stop_interval <= 0:
        parser.error("--early-stop-interval 必须大于 0")
    return args


# 等距柱状投影的像素中心方向
# 经度 lon ∈ [-180, 180)，纬度 lat ∈ [-90, 90)
# 坐标约定与 BRDF.py 一致：+z 为法线方向，视方向位于 xz 平面且 x > 0
# 经度 0 对应 +z，纬度 0 为赤道；返回 [height, width, 3]，第 0 行对应纬度 -90
def equirect_directions(width, height):
    lon = (torch.arange(width, dtype = torch.float32) + 0.5) / width * (2 * math.pi) - math.pi
    lat = (torch.arange(height, dtype = torch.float32) + 0.5) / height * math.pi - math.pi / 2
    lat_grid, lon_grid = torch.meshgrid(lat, lon, indexing = "ij")
    x = torch.cos(lat_grid) * torch.sin(lon_grid)
    y = torch.sin(lat_grid)
    z = torch.cos(lat_grid) * torch.cos(lon_grid)
    return torch.stack([x, y, z], dim = -1)


# 在等距柱状投影的像素方向上求概率密度
# 法线半球（z <= 0）上的分布没有定义，置为 NaN，绘图时用灰色表示
def evaluate_equirect(pdf_fn, width, height):
    dirs = equirect_directions(width, height)
    with torch.no_grad():
        values = pdf_fn(dirs.reshape(-1, 3)).reshape(height, width)

    nan = torch.full_like(values, float("nan"))
    values = torch.where(dirs[..., 2] > 0.0, values, nan)
    values = torch.where(torch.isfinite(values), values, nan)
    values = torch.clamp(values, min = 0.0)
    return values.numpy()


# 把 [height, width] 的概率密度画成 2:1 的等距柱状投影热图
# vmax 由两张图共享，保证 BRDF 与 LTC 的幅值可以直接比较
def save_equirect_image(values, path, title, vmax, log_scale):
    data = np.log1p(values) if log_scale else values
    masked = np.ma.masked_invalid(data)

    cmap = colormaps["magma"].copy()
    cmap.set_bad(color = (0.3, 0.3, 0.3))  # 无定义区域

    vmax_display = float(np.log1p(vmax)) if log_scale else float(vmax)
    vmax_display = max(vmax_display, 1e-12)

    fig, ax = plt.subplots(figsize = (8.4, 4.0), constrained_layout = True)
    image = ax.imshow(
        masked,
        origin = "lower",
        extent = (-180.0, 180.0, -90.0, 90.0),
        aspect = "auto",
        cmap = cmap,
        vmin = 0.0,
        vmax = vmax_display,
        interpolation = "nearest",
    )
    ax.set_xticks([-180, -90, 0, 90, 180])
    ax.set_yticks([-90, -45, 0, 45, 90])
    ax.set_xlabel("longitude (deg)")
    ax.set_ylabel("latitude (deg)")
    ax.set_title(title, fontsize = 11)
    ax.tick_params(color = "0.4", labelcolor = "0.2", length = 3)
    for spine in ax.spines.values():
        spine.set_color("0.4")

    colorbar = fig.colorbar(image, ax = ax, shrink = 0.85, pad = 0.015)
    colorbar.set_label("log(1 + pdf) (shared)" if log_scale else "pdf (shared)")
    colorbar.ax.tick_params(color = "0.4", labelcolor = "0.2")

    fig.savefig(path, dpi = 160)
    plt.close(fig)


def main():
    args = parse_args()

    # 输入是 cos(theta)，换算回弧度供 LTC_solver 使用
    theta_rad = math.acos(args.cos_theta)
    theta_deg = math.degrees(theta_rad)
    device = torch.device(args.device) if args.device else None

    if args.seed is not None:
        torch.manual_seed(args.seed)

    # 视方向位于 xz 平面，与 +z 法线的夹角为 theta（输入为 cos_theta，与 LTC_solver 内的约定一致）
    view_dir = torch.tensor([math.sin(theta_rad), 0.0, math.cos(theta_rad)], dtype = torch.float32)

    # 目标分布与拟合时保持一致：f_r * (n·l) 除以方向反照率（积分 1 的概率密度，与 LTC 密度同量级）
    if args.brdf == "ggx":
        fit_fn = fit_ltc_matrix_ggx
        brdf_pdf_raw = lambda light_dir: ggx_pdf(view_dir, args.alpha, light_dir)
    else:
        fit_fn = fit_ltc_matrix_phong
        brdf_pdf_raw = lambda light_dir: phong_pdf(view_dir, args.alpha, light_dir)
    albedo = directional_albedo(view_dir, args.alpha, args.brdf, device = device).cpu()
    brdf_pdf_fn = lambda light_dir: brdf_pdf_raw(light_dir) / albedo

    print(f"[fit] brdf={args.brdf}, alpha={args.alpha:g}, cos_theta={args.cos_theta:g} "
          f"(theta={theta_deg:.4g} deg), samples={args.n_samples}, steps={args.n_steps}, lr={args.lr:g}, "
          f"loss={args.loss}, "
          f"early_stop={f'tol={args.early_stop_tol:g}' if args.early_stop_tol is not None else 'off'}")

    try:
        M_inv, loss = fit_fn(theta_rad, args.alpha, args.n_steps, args.n_samples, args.lr, device,
                             loss_type = args.loss,
                             early_stop_tol = args.early_stop_tol,
                             early_stop_patience = args.early_stop_patience,
                             early_stop_interval = args.early_stop_interval)
    except RuntimeError as exc:
        raise SystemExit(f"[error] 拟合失败（可尝试减小学习率）：{exc}")

    M_inv = M_inv.float()

    print("\n=== LTC matrix M_inv (optimized) ===")
    for row in M_inv:
        print("  [ " + "  ".join(f"{value: .8f}" for value in row.tolist()) + " ]")
    print(f"loss = {loss:.8e}")
    print(f"directional albedo = {float(albedo):.8f}")

    # 拟合出的 LTC 分布（优化变量本身就是 M_inv）
    M_inv_det = torch.linalg.det(M_inv)
    ltc_pdf_fn = lambda light_dir: ltc_pdf(M_inv, M_inv_det, light_dir)

    width = args.res
    height = max(width // 2, 1)
    brdf_img = evaluate_equirect(brdf_pdf_fn, width, height)
    ltc_img = evaluate_equirect(ltc_pdf_fn, width, height)

    # 两张图共享同一个色标范围，幅值可直接比较
    finite_brdf = brdf_img[np.isfinite(brdf_img)]
    finite_ltc = ltc_img[np.isfinite(ltc_img)]
    finite = np.concatenate([finite_brdf, finite_ltc])
    vmax = float(finite.max()) if finite.size else 1.0
    vmax = max(vmax, 1e-12)

    out_dir = args.out_dir if args.out_dir else os.path.join(SCRIPT_DIR, "ltc_output")
    os.makedirs(out_dir, exist_ok = True)

    def fmt_num(value):
        # 文件名里避免出现 '.' 和 '-'
        return f"{value:g}".replace(".", "p").replace("-", "m")

    prefix = os.path.join(out_dir, f"ltc_{args.brdf}_a{fmt_num(args.alpha)}_c{fmt_num(args.cos_theta)}")
    brdf_path = prefix + "_brdf.png"
    ltc_path = prefix + "_ltc.png"
    result_path = prefix + "_result.txt"

    title_args = f"alpha={args.alpha:g}, cos_theta_v={args.cos_theta:g} ({theta_deg:.4g} deg)"
    save_equirect_image(
        brdf_img,
        brdf_path,
        f"{args.brdf.upper()} BRDF distribution (f_r * n.l)\n{title_args}",
        vmax,
        args.log,
    )
    save_equirect_image(
        ltc_img,
        ltc_path,
        f"Fitted LTC distribution\n{title_args}, L3 loss={loss:.3e}",
        vmax,
        args.log,
    )

    with open(result_path, "w", encoding = "utf-8") as f:
        f.write(f"brdf: {args.brdf}\n")
        f.write(f"loss_type: {args.loss}\n")
        f.write(f"alpha: {args.alpha:g}\n")
        f.write(f"cos_theta: {args.cos_theta:g}\n")
        f.write(f"theta_deg: {theta_deg:g}\n")
        f.write(f"n_samples: {args.n_samples}\n")
        f.write(f"n_steps: {args.n_steps}\n")
        f.write(f"lr: {args.lr:g}\n")
        if args.early_stop_tol is not None:
            f.write(f"early_stop_tol: {args.early_stop_tol:g}\n")
            f.write(f"early_stop_patience: {args.early_stop_patience}\n")
            f.write(f"early_stop_interval: {args.early_stop_interval}\n")
        f.write(f"loss: {loss:.10e}\n")
        f.write(f"albedo: {float(albedo):.10f}\n")
        f.write("M_inv:\n")
        for row in M_inv.tolist():
            f.write("  [ " + "  ".join(f"{value: .8f}" for value in row) + " ]\n")

    print(f"\nResult saved to:      {result_path}")
    print(f"BRDF image saved to:  {brdf_path}")
    print(f"LTC  image saved to:  {ltc_path}")
    print(f"Shared color scale: vmax={vmax:.6g}" + (" (log)" if args.log else ""))


if __name__ == "__main__":
    main()
