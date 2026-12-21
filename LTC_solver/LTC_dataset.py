'''
把 (alpha, cos_theta) 网格上拟合出的 LTC 矩阵 M_inv 写入数据块。
拟合按批进行：一次并行优化多个格子（--batch-size），充分利用 GPU。

数据块格式（无文件头，行优先，小端）:
    shape = (h, w, 4), dtype = float16（IEEE 754 binary16，有符号）
    元素 (i, j) 的字节偏移 = (i * w + j) * 4 * 2 字节
        alpha     = 1.0 - i / (h - 1)     0 <= i < h
        cos_theta = 1.0 - j / (w - 1)     0 <= j < w

每个元素的四元组直接取求解器结构（M11 = 1）的四个自由分量:
    d0 = M_inv[0,0]    d1 = M_inv[0,2]
    d2 = M_inv[2,0]    d3 = M_inv[2,2]
    写入顺序 d0, d1, d2, d3，重建方式:
        M_inv = [[d0, 0, d1],
                 [0, 1, 0],
                 [d2, 0, d3]]

注意:
    - 网格端点的 alpha = 0 / cos_theta = 0 对应退化分布（目标为零 / 视线与表面平行），
      拟合时分别钳到 --alpha-min / --cos-min，仅影响拟合，索引含义不变
    - 非有限或超出 half 范围的格子回退为单位矩阵并告警（汇总在结尾打印）

用法:
    python LTC_dataset.py <brdf> <h> <w> [n_samples] [n_steps] [lr] [options]

示例:
    python LTC_dataset.py ggx 16 16
    python LTC_dataset.py ggx 128 128 2048 10000 0.01 --batch-size 256
    python LTC_dataset.py ggx 128 128 --loss uniform --out ltc_output/ggx_ltc_128x128_uniform.dat

损失函数（--loss，两者都估计球面误差积分 ∫_sphere |t - p|^3 dω）:
    importance  目标 BRDF 重要性采样与球面均匀采样的混合提议（默认）
    uniform     整个球面（含下半球）均匀采样

收敛早停（可选，默认关闭，不指定 --early-stop-tol 时跑满 n_steps）:
    每 --early-stop-interval 步记录一次批平均 loss，取最近 --early-stop-patience + 1 个
    检查点作为窗口；窗口内净相对下降与波动幅度（(max - min) / mean）都小于
    --early-stop-tol 时判定该批已收敛并提前结束。示例：--early-stop-tol 1e-4
'''

import argparse
import math
import os
import time

import numpy as np
import torch

from LTC_solver import (fit_ltc_batch, get_device, LOSS_TYPES,
                        EARLY_STOP_INTERVAL_DEFAULT, EARLY_STOP_PATIENCE_DEFAULT)

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
HALF_MAX = float(np.finfo(np.float16).max)

# 单位矩阵的编码: M_inv = [[1,0,0],[0,1,0],[0,0,1]]
IDENTITY_ENCODING = (1.0, 0.0, 0.0, 1.0)


def parse_args():
    parser = argparse.ArgumentParser(
        description = "在 alpha / cos_theta 网格上批量拟合 LTC，并把 M_inv 的四元组以 float16 写入数据块。"
    )
    parser.add_argument("brdf", type = str.lower, choices = ["ggx", "phong"], help = "BRDF 类型")
    parser.add_argument("h", type = int, help = "行数（alpha 方向），alpha = 1.0 - i / (h - 1)")
    parser.add_argument("w", type = int, help = "列数（cos_theta 方向），cos_theta = 1.0 - j / (w - 1)")
    parser.add_argument("n_samples", type = int, nargs = "?", default = 2048, help = "每次拟合的球面采样数量（默认 2048）")
    parser.add_argument("n_steps", type = int, nargs = "?", default = 10000, help = "每次拟合的优化步数（默认 10000）")
    parser.add_argument("lr", type = float, nargs = "?", default = 0.01, help = "学习率（默认 0.01）")
    parser.add_argument("--batch-size", type = int, default = 256, help = "一次并行优化的格子数量（默认 256，按显存调整）")
    parser.add_argument("--loss", type = str.lower, choices = LOSS_TYPES, default = "importance",
                        help = "损失函数：importance=混合提议采样（默认），uniform=全球面均匀采样")
    parser.add_argument("--log-every", type = int, default = 1000, help = "每多少优化步刷新一次进度日志（默认 1000）")
    parser.add_argument("--out", default = None, help = "输出 .dat 路径（默认 <脚本目录>/ltc_output/<brdf>_ltc_<h>x<w>.dat）")
    parser.add_argument("--alpha-min", type = float, default = 1e-3, help = "拟合 alpha 的下限，避免端点 alpha=0 的退化分布（默认 1e-3）")
    parser.add_argument("--cos-min", type = float, default = 1e-3, help = "拟合 cos_theta 的下限，避免视线与表面平行（默认 1e-3）")
    parser.add_argument("--device", default = None, help = "torch 设备，如 cuda / cpu（默认自动选择）")
    parser.add_argument("--seed", type = int, default = None, help = "随机种子（可选；每批使用 seed + 批次首格索引）")
    parser.add_argument("--no-raw", action = "store_true", help = "不保存原始 M_inv / loss 的 npz 附带文件")
    parser.add_argument("--early-stop-tol", type = float, default = None,
                        help = "收敛早停阈值：窗口内批平均 loss 的净相对下降与波动幅度都小于该值时判定收敛"
                               "（默认不启用，建议 1e-4）")
    parser.add_argument("--early-stop-patience", type = int, default = EARLY_STOP_PATIENCE_DEFAULT,
                        help = f"收敛判定窗口包含的检查间隔数，窗口长 patience+1 个检查点"
                               f"（默认 {EARLY_STOP_PATIENCE_DEFAULT}，需配合 --early-stop-tol）")
    parser.add_argument("--early-stop-interval", type = int, default = EARLY_STOP_INTERVAL_DEFAULT,
                        help = f"每多少步检查一次收敛（默认 {EARLY_STOP_INTERVAL_DEFAULT}，需配合 --early-stop-tol）")
    args = parser.parse_args()

    if args.h < 2 or args.w < 2:
        parser.error("h 和 w 必须 >= 2")
    if args.n_samples <= 0:
        parser.error("采样数量必须大于 0")
    if args.n_steps < 0:
        parser.error("步数必须非负")
    if args.lr <= 0:
        parser.error("学习率必须大于 0")
    if args.batch_size <= 0:
        parser.error("--batch-size 必须大于 0")
    if args.log_every <= 0:
        parser.error("--log-every 必须大于 0")
    if args.alpha_min <= 0:
        parser.error("--alpha-min 必须大于 0")
    if not 0.0 < args.cos_min <= 1.0:
        parser.error("--cos-min 必须在 (0, 1] 之间")
    if args.early_stop_tol is not None and args.early_stop_tol <= 0:
        parser.error("--early-stop-tol 必须大于 0")
    if args.early_stop_patience <= 0:
        parser.error("--early-stop-patience 必须大于 0")
    if args.early_stop_interval <= 0:
        parser.error("--early-stop-interval 必须大于 0")
    return args


# 把求解器坐标下的 M_inv（结构 [[a,0,b],[0,1,0],[c,0,d]]）编码为四元组 (M00, M02, M20, M22)
# 非有限或超出 float16 表示范围时返回 None
def encode_m_inv(M_inv):
    values = (
        float(M_inv[0, 0]),
        float(M_inv[0, 2]),
        float(M_inv[2, 0]),
        float(M_inv[2, 2]),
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

    # 网格参数（行优先展开，全局索引 g = i * w + j）
    alphas_axis = 1.0 - np.arange(h, dtype = np.float64) / (h - 1)
    cos_axis = 1.0 - np.arange(w, dtype = np.float64) / (w - 1)
    grid_i = np.repeat(np.arange(h), w)
    grid_j = np.tile(np.arange(w), h)
    alpha_grid = alphas_axis[grid_i]
    cos_grid = cos_axis[grid_j]
    # 端点退化，只在拟合时钳制，表格索引含义不变
    alpha_fit = np.maximum(alpha_grid, args.alpha_min)
    cos_fit = np.maximum(cos_grid, args.cos_min)
    theta_fit = np.arccos(np.clip(cos_fit, -1.0, 1.0))

    out_path = args.out if args.out else os.path.join(
        SCRIPT_DIR, "ltc_output", f"{args.brdf}_ltc_{h}x{w}.dat"
    )
    out_dir = os.path.dirname(os.path.abspath(out_path))
    os.makedirs(out_dir, exist_ok = True)
    raw_path = os.path.splitext(out_path)[0] + "_raw.npz"

    total = h * w
    num_chunks = (total + args.batch_size - 1) // args.batch_size

    print("=== LTC data block generator (batched) ===")
    print(f"brdf: {args.brdf}   grid: {h} x {w}   (alpha 方向 x cos_theta 方向)")
    print("alpha: 1.0 -> 0.0      cos_theta: 1.0 -> 0.0")
    print(f"fit: n_samples={args.n_samples}, n_steps={args.n_steps}, lr={args.lr:g}, "
          f"batch_size={args.batch_size}, device={device}")
    print(f"loss: {args.loss}")
    if args.early_stop_tol is not None:
        print(f"early stop: tol={args.early_stop_tol:g}, patience={args.early_stop_patience}, "
              f"interval={args.early_stop_interval} steps")
    else:
        print("early stop: off")
    print(f"clamp: alpha >= {args.alpha_min:g}, cos_theta >= {args.cos_min:g} (仅用于拟合)")
    print(f"total cells: {total}   chunks: {num_chunks}")
    print()

    # 数据块初始化为单位矩阵，保证未写入 / 拟合失败的格子仍是有效矩阵
    # 编码顺序 (M00, M02, M20, M22)，单位矩阵对应 (1, 0, 0, 1)
    block = np.zeros((h, w, 4), dtype = np.float32)
    block[..., 0] = 1.0
    block[..., 3] = 1.0

    raw = np.zeros((h, w, 3, 3), dtype = np.float32)
    raw[...] = np.eye(3, dtype = np.float32)
    losses = np.full((h, w), np.nan, dtype = np.float32)

    failures = []
    done = 0
    start_time = time.time()

    for start in range(0, total, args.batch_size):
        end = min(start + args.batch_size, total)
        chunk_index = start // args.batch_size + 1
        if args.seed is not None:
            torch.manual_seed(args.seed + start)

        print(
            f"\r[chunk {chunk_index}/{num_chunks}] sampling {end - start} cells ...",
            end = "",
            flush = True,
        )

        # 批内进度：步数 / 平均 loss / 总体进度与剩余时间估算
        def progress_cb(step, total_steps, mean_loss):
            fraction = (step + 1) / max(total_steps, 1)
            cells_done = start + fraction * (end - start)
            overall = cells_done / total
            elapsed = time.time() - start_time
            eta = elapsed / max(overall, 1e-9) - elapsed
            print(
                f"\r[chunk {chunk_index}/{num_chunks} | step {step + 1}/{total_steps}] "
                f"cells~{cells_done:.0f}/{total} ({100.0 * overall:5.1f}%)  "
                f"loss={mean_loss:.3e}  elapsed={format_duration(elapsed)}  eta={format_duration(eta)}",
                end = "",
                flush = True,
            )

        M_inv_batch, loss_batch = fit_ltc_batch(
            args.brdf,
            theta_fit[start:end],
            alpha_fit[start:end],
            n_steps = args.n_steps,
            n_samples = args.n_samples,
            lr = args.lr,
            device = device,
            log_every = args.log_every,
            progress = progress_cb,
            loss_type = args.loss,
            early_stop_tol = args.early_stop_tol,
            early_stop_patience = args.early_stop_patience,
            early_stop_interval = args.early_stop_interval,
        )
        print()  # 结束本批的进度行
        loss_numpy = loss_batch.numpy()

        for local, g in enumerate(range(start, end)):
            i, j = divmod(g, w)
            M_inv = M_inv_batch[local]
            loss = float(loss_numpy[local])

            encoded = encode_m_inv(M_inv)
            if encoded is None:
                block[i, j] = IDENTITY_ENCODING
                failures.append((i, j, "M_inv 非有限或超出 float16 范围"))
            else:
                block[i, j] = encoded

            raw[i, j] = M_inv.numpy()
            losses[i, j] = loss

        done = end
        elapsed = time.time() - start_time
        eta = elapsed / done * (total - done)
        finite = loss_numpy[np.isfinite(loss_numpy)]
        mean_loss = float(finite.mean()) if finite.size > 0 else float("nan")
        print(
            f"[chunk {start // args.batch_size + 1}/{num_chunks}] cells {done}/{total} "
            f"({100.0 * done / total:5.1f}%)  mean loss={mean_loss:.3e}  "
            f"elapsed={format_duration(elapsed)}  eta={format_duration(eta)}",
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
            alpha = alphas_axis.astype(np.float32),
            cos_theta = cos_axis.astype(np.float32),
            brdf = np.array(args.brdf),
            loss_type = np.array(args.loss),
        )

    elapsed_total = time.time() - start_time
    finite_losses = losses[np.isfinite(losses)]
    print(f"Done in {format_duration(elapsed_total)}.")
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
