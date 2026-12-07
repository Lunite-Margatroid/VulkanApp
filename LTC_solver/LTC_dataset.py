'''
把 (alpha, cos_theta) 网格上拟合出的 LTC 矩阵 M_inv 写入数据块。

数据块格式（无文件头，行优先，小端）:
    shape = (h, w, 4), dtype = float16（IEEE 754 binary16，有符号）
    元素 (i, j) 的字节偏移 = (i * w + j) * 4 * 2 字节
        alpha     = 1.0 - i / (h - 1)     0 <= i < h
        cos_theta = 1.0 - j / (w - 1)     0 <= j < w

每个元素的四元组直接取求解器结构（M22 = 1）的四个自由分量:
    d0 = M_inv[0,0]    d1 = M_inv[0,2]
    d2 = M_inv[1,1]    d3 = M_inv[2,0]
    写入顺序 d0, d1, d2, d3，重建方式:
        M_inv = [[d0, 0, d1],
                 [0, d2, 0],
                 [d3, 0, 1]]

注意:
    - 网格端点的 alpha = 0 / cos_theta = 0 对应退化分布（目标为零 / 视线与表面平行），
      拟合时分别钳到 --alpha-min / --cos-min，仅影响拟合，索引含义不变
    - 非有限或超出 half 范围的格子回退为单位矩阵并告警（汇总在结尾打印）

用法:
    python LTC_dataset.py <brdf> <h> <w> [n_samples] [n_steps] [lr] [options]

示例:
    python LTC_dataset.py ggx 16 16
    python LTC_dataset.py ggx 128 128 2048 10000 0.01
'''

import argparse
import contextlib
import io
import math
import os
import time

import numpy as np
import torch

from LTC_solver import fit_ltc_matrix_ggx, fit_ltc_matrix_phong, get_device

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
HALF_MAX = float(np.finfo(np.float16).max)

# 单位矩阵的编码: M_inv = [[1,0,0],[0,1,0],[0,0,1]]
IDENTITY_ENCODING = (1.0, 0.0, 1.0, 0.0)


def parse_args():
    parser = argparse.ArgumentParser(
        description = "在 alpha / cos_theta 网格上拟合 LTC，并把 M_inv 的四元组以 float16 写入数据块。"
    )
    parser.add_argument("brdf", type = str.lower, choices = ["ggx", "phong"], help = "BRDF 类型")
    parser.add_argument("h", type = int, help = "行数（alpha 方向），alpha = 1.0 - i / (h - 1)")
    parser.add_argument("w", type = int, help = "列数（cos_theta 方向），cos_theta = 1.0 - j / (w - 1)")
    parser.add_argument("n_samples", type = int, nargs = "?", default = 2048, help = "每次拟合的球面采样数量（默认 2048）")
    parser.add_argument("n_steps", type = int, nargs = "?", default = 10000, help = "每次拟合的优化步数（默认 10000）")
    parser.add_argument("lr", type = float, nargs = "?", default = 0.01, help = "学习率（默认 0.01）")
    parser.add_argument("--out", default = None, help = "输出 .dat 路径（默认 <脚本目录>/ltc_output/<brdf>_ltc_<h>x<w>.dat）")
    parser.add_argument("--alpha-min", type = float, default = 1e-3, help = "拟合 alpha 的下限，避免端点 alpha=0 的退化分布（默认 1e-3）")
    parser.add_argument("--cos-min", type = float, default = 1e-3, help = "拟合 cos_theta 的下限，避免视线与表面平行（默认 1e-3）")
    parser.add_argument("--device", default = None, help = "torch 设备，如 cuda / cpu（默认自动选择）")
    parser.add_argument("--seed", type = int, default = None, help = "随机种子（可选；每个格子使用 seed + i*w + j）")
    parser.add_argument("--no-raw", action = "store_true", help = "不保存原始 M_inv / loss 的 npz 附带文件")
    args = parser.parse_args()

    if args.h < 2 or args.w < 2:
        parser.error("h 和 w 必须 >= 2")
    if args.n_samples <= 0:
        parser.error("采样数量必须大于 0")
    if args.n_steps < 0:
        parser.error("步数必须非负")
    if args.lr <= 0:
        parser.error("学习率必须大于 0")
    if args.alpha_min <= 0:
        parser.error("--alpha-min 必须大于 0")
    if not 0.0 < args.cos_min <= 1.0:
        parser.error("--cos-min 必须在 (0, 1] 之间")
    return args


# 把求解器坐标下的 M_inv 编码为四元组 (M00, M02, M11, M20)
# 非有限或超出 float16 表示范围时返回 None
def encode_m_inv(M_inv):
    values = (
        float(M_inv[0, 0]),
        float(M_inv[0, 2]),
        float(M_inv[1, 1]),
        float(M_inv[2, 0]),
    )
    if not all(math.isfinite(value) and abs(value) <= HALF_MAX for value in values):
        return None
    return values


def format_duration(seconds):
    seconds = int(max(0.0, seconds))
    hours, remainder = divmod(seconds, 3600)
    minutes, secs = divmod(remainder, 60)
    if hours > 0:
        return f"{hours}h{minutes:02d}m"
    return f"{minutes}m{secs:02d}s"


def main():
    args = parse_args()

    h, w = args.h, args.w
    device = torch.device(args.device) if args.device else get_device()
    fit_fn = fit_ltc_matrix_ggx if args.brdf == "ggx" else fit_ltc_matrix_phong

    alphas = 1.0 - np.arange(h, dtype = np.float64) / (h - 1)
    cos_thetas = 1.0 - np.arange(w, dtype = np.float64) / (w - 1)

    out_path = args.out if args.out else os.path.join(
        SCRIPT_DIR, "ltc_output", f"{args.brdf}_ltc_{h}x{w}.dat"
    )
    out_dir = os.path.dirname(os.path.abspath(out_path))
    os.makedirs(out_dir, exist_ok = True)
    raw_path = os.path.splitext(out_path)[0] + "_raw.npz"

    print("=== LTC data block generator ===")
    print(f"brdf: {args.brdf}   grid: {h} x {w}   (alpha 方向 x cos_theta 方向)")
    print("alpha: 1.0 -> 0.0      cos_theta: 1.0 -> 0.0")
    print(f"fit: n_samples={args.n_samples}, n_steps={args.n_steps}, lr={args.lr:g}, device={device}")
    print(f"clamp: alpha >= {args.alpha_min:g}, cos_theta >= {args.cos_min:g} (仅用于拟合)")
    print(f"total fits: {h * w}")
    print()

    # 数据块初始化为单位矩阵，保证未写入 / 拟合失败的格子仍是有效矩阵
    block = np.zeros((h, w, 4), dtype = np.float32)
    block[..., 0] = 1.0
    block[..., 2] = 1.0

    raw = np.zeros((h, w, 3, 3), dtype = np.float32)
    raw[...] = np.eye(3, dtype = np.float32)
    losses = np.full((h, w), np.nan, dtype = np.float32)

    failures = []
    total = h * w
    done = 0
    start_time = time.time()

    for i in range(h):
        alpha = float(alphas[i])
        alpha_fit = max(alpha, args.alpha_min)
        for j in range(w):
            cos_theta = float(cos_thetas[j])
            cos_fit = max(cos_theta, args.cos_min)
            theta_rad = math.acos(min(cos_fit, 1.0))

            if args.seed is not None:
                torch.manual_seed(args.seed + i * w + j)

            M_inv = None
            loss = float("nan")
            failure_reason = None
            try:
                # 屏蔽 solver 每 1000 步的日志，避免刷屏
                with contextlib.redirect_stdout(io.StringIO()):
                    M_inv, loss = fit_fn(theta_rad, alpha_fit, args.n_steps, args.n_samples, args.lr, device)
            except RuntimeError as exc:
                failure_reason = f"fit failed: {exc}"

            encoded = encode_m_inv(M_inv) if M_inv is not None else None
            if encoded is None:
                block[i, j] = IDENTITY_ENCODING
                if failure_reason is None:
                    failure_reason = "M_inv 非有限或超出 float16 范围"
                failures.append((i, j, failure_reason))
            else:
                block[i, j] = encoded

            if M_inv is not None:
                raw[i, j] = M_inv.numpy()
            losses[i, j] = loss

            done += 1
            elapsed = time.time() - start_time
            eta = elapsed / done * (total - done)
            loss_text = f"{loss:.3e}" if math.isfinite(loss) else "nan"
            status = "ok" if encoded is not None else "FALLBACK"
            print(
                f"\r[{done}/{total}] ({100.0 * done / total:5.1f}%) "
                f"i={i}/{h - 1} alpha={alpha:.4f}  j={j}/{w - 1} cos={cos_theta:.4f}  "
                f"loss={loss_text}  {status}  elapsed={format_duration(elapsed)}  eta={format_duration(eta)}",
                end = "",
                flush = True,
            )
        print()

    # 行优先 (i, j, 4)，有符号半精度（小端）
    block_half = block.astype("<f2")
    block_half.tofile(out_path)

    if not args.no_raw:
        np.savez_compressed(
            raw_path,
            M_inv = raw,
            loss = losses,
            alpha = alphas.astype(np.float32),
            cos_theta = cos_thetas.astype(np.float32),
            brdf = np.array(args.brdf),
        )

    elapsed_total = time.time() - start_time
    finite_losses = losses[np.isfinite(losses)]
    print(f"\nDone in {format_duration(elapsed_total)}.")
    print(f"Data block: {out_path}")
    print(f"  shape = ({h}, {w}, 4), dtype = float16 (little-endian), file size = {os.path.getsize(out_path)} bytes")
    if finite_losses.size > 0:
        print(f"  loss: min={finite_losses.min():.3e}, mean={finite_losses.mean():.3e}, max={finite_losses.max():.3e}")
    print(f"  invalid cells (fallback to identity): {len(failures)}/{total}")
    for (i, j, reason) in failures[:10]:
        print(f"    (i={i}, j={j}): {reason}")
    if len(failures) > 10:
        print(f"    ... 其余 {len(failures) - 10} 个已省略")
    if not args.no_raw:
        print(f"Raw data: {raw_path}")
        print("  M_inv: (h, w, 3, 3) float32（求解器坐标）, loss: (h, w) float32, 另有 alpha / cos_theta 轴")


if __name__ == "__main__":
    main()
