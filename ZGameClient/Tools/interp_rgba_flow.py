"""Bidirectional coarse-to-fine dense optical-flow RGBA in-betweening.

Uses only NumPy + Pillow (no SciPy / OpenCV required).
Produces crisp midpoint frames (t=0.5) between consecutive keyframes via
forward/backward flow warping with occlusion weighting — never a naive
crossfade that causes double-exposure ghosting.

CLI:
  python interp_rgba_flow.py <frame_a.png> <frame_b.png> <out.png> [t=0.5]
  python interp_rgba_flow.py --batch <jobs.json>
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image


def box_blur(arr: np.ndarray, r: int) -> np.ndarray:
    """Fast separable box blur using cumulative sums (edge-padded)."""
    if r <= 0:
        return arr
    k = 2 * r + 1
    # Horizontal
    p = np.pad(arr, ((0, 0), (r, r)), mode='edge')
    c = np.cumsum(p, axis=1, dtype=np.float64)
    c = np.concatenate([np.zeros((arr.shape[0], 1), dtype=np.float64), c], axis=1)
    h = (c[:, k:] - c[:, :-k]) / k
    # Vertical
    p = np.pad(h, ((r, r), (0, 0)), mode='edge')
    c = np.cumsum(p, axis=0, dtype=np.float64)
    c = np.concatenate([np.zeros((1, arr.shape[1]), dtype=np.float64), c], axis=0)
    return ((c[k:, :] - c[:-k, :]) / k).astype(np.float32)


def gaussian_smooth(arr: np.ndarray, r: int) -> np.ndarray:
    return box_blur(box_blur(arr, r), r)


def bilinear_sample(img: np.ndarray, gx: np.ndarray, gy: np.ndarray) -> np.ndarray:
    """Sample HxW or HxWxC float32 image at floating coords (gx, gy)."""
    h, w = img.shape[:2]
    x = np.clip(gx, 0.0, w - 1.001)
    y = np.clip(gy, 0.0, h - 1.001)
    x0 = np.floor(x).astype(np.int32)
    y0 = np.floor(y).astype(np.int32)
    x1 = np.minimum(x0 + 1, w - 1)
    y1 = np.minimum(y0 + 1, h - 1)
    fx = (x - x0).astype(np.float32)
    fy = (y - y0).astype(np.float32)
    w00 = (1.0 - fx) * (1.0 - fy)
    w10 = fx * (1.0 - fy)
    w01 = (1.0 - fx) * fy
    w11 = fx * fy
    if img.ndim == 3:
        w00 = w00[..., None]
        w10 = w10[..., None]
        w01 = w01[..., None]
        w11 = w11[..., None]
    return img[y0, x0] * w00 + img[y0, x1] * w10 + img[y1, x0] * w01 + img[y1, x1] * w11


def lucas_kanade_step(i0: np.ndarray, i1: np.ndarray, u: np.ndarray, v: np.ndarray,
                      win_r: int, reg: float = 1e-3, iters: int = 3):
    """Iterative Lucas-Kanade flow refinement warping i1 toward i0."""
    h, w = i0.shape
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    # Gradients of i0
    ix = np.zeros_like(i0)
    iy = np.zeros_like(i0)
    ix[:, 1:-1] = 0.5 * (i0[:, 2:] - i0[:, :-2])
    iy[1:-1, :] = 0.5 * (i0[2:, :] - i0[:-2, :])
    ixx = gaussian_smooth(ix * ix, win_r)
    iyy = gaussian_smooth(iy * iy, win_r)
    ixy = gaussian_smooth(ix * iy, win_r)
    det = (ixx + reg) * (iyy + reg) - ixy * ixy
    det_safe = np.where(np.abs(det) > 1e-7, det, 1.0)
    valid = (np.abs(det) > 1e-7).astype(np.float32)

    for _ in range(iters):
        warped = bilinear_sample(i1, xx + u, yy + v)
        it = warped - i0
        ixt = gaussian_smooth(ix * it, win_r)
        iyt = gaussian_smooth(iy * it, win_r)
        du = (-(iyy + reg) * ixt + ixy * iyt) / det_safe * valid
        dv = (ixy * ixt - (ixx + reg) * iyt) / det_safe * valid
        du = np.clip(du, -2.5, 2.5)
        dv = np.clip(dv, -2.5, 2.5)
        u = gaussian_smooth(u + du, max(1, win_r // 2))
        v = gaussian_smooth(v + dv, max(1, win_r // 2))
    return u, v


def compute_flow(i0: np.ndarray, i1: np.ndarray, levels: int = 5, win_r: int = 4) -> tuple[np.ndarray, np.ndarray]:
    """Coarse-to-fine pyramidal dense optical flow mapping i0 -> i1."""
    pyr0 = [i0.astype(np.float32)]
    pyr1 = [i1.astype(np.float32)]
    for _ in range(levels - 1):
        prev = pyr0[-1]
        if min(prev.shape) < 24:
            break
        nw = max(12, prev.shape[1] // 2)
        nh = max(12, prev.shape[0] // 2)
        p0 = np.asarray(Image.fromarray(np.clip(pyr0[-1] * 255.0, 0, 255).astype(np.uint8)).resize((nw, nh), Image.Resampling.BILINEAR), dtype=np.float32) / 255.0
        p1 = np.asarray(Image.fromarray(np.clip(pyr1[-1] * 255.0, 0, 255).astype(np.uint8)).resize((nw, nh), Image.Resampling.BILINEAR), dtype=np.float32) / 255.0
        pyr0.append(p0)
        pyr1.append(p1)

    u = np.zeros_like(pyr0[-1])
    v = np.zeros_like(pyr0[-1])
    for lvl in range(len(pyr0) - 1, -1, -1):
        g0, g1 = pyr0[lvl], pyr1[lvl]
        h, w = g0.shape
        if u.shape != (h, w):
            su = w / u.shape[1]
            sv = h / u.shape[0]
            u = np.asarray(Image.fromarray(u, mode='F').resize((w, h), Image.Resampling.BILINEAR), dtype=np.float32) * su
            v = np.asarray(Image.fromarray(v, mode='F').resize((w, h), Image.Resampling.BILINEAR), dtype=np.float32) * sv
        # Slightly smaller window at fine levels keeps sharp outlines crisp.
        wr = max(2, win_r - (0 if lvl > 1 else 1))
        iters = 4 if lvl > 0 else 3
        u, v = lucas_kanade_step(g0, g1, u, v, win_r=wr, reg=2e-3, iters=iters)
    # Clamp unreasonable flow magnitudes for subtle idle animations
    mag = np.hypot(u, v)
    max_mag = max(16.0, min(i0.shape) * 0.08)
    scale = np.where(mag > max_mag, max_mag / np.maximum(mag, 1e-6), 1.0)
    return u * scale, v * scale


def to_guide(rgba: np.ndarray) -> np.ndarray:
    """Premultiplied luma + alpha silhouette guide for sharp contour tracking."""
    a = rgba[..., 3] / 255.0
    rgb = rgba[..., :3] / 255.0
    luma = 0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2]
    # Include strong silhouette weight so outer outlines align accurately.
    return np.clip(0.65 * (luma * a) + 0.35 * a, 0.0, 1.0).astype(np.float32)


def interpolate_rgba(a_img: np.ndarray, b_img: np.ndarray, t: float = 0.5) -> np.ndarray:
    """Warp both frames symmetrically along bidirectional flow into midpoint t."""
    assert a_img.shape == b_img.shape and a_img.shape[2] == 4
    # Short-circuit identical frames
    if np.array_equal(a_img, b_img):
        return a_img.copy()

    h, w = a_img.shape[:2]
    g0 = to_guide(a_img)
    g1 = to_guide(b_img)

    # Downsample very large images only for flow computation? Actually keep native up to 1024.
    u01, v01 = compute_flow(g0, g1, levels=5, win_r=4)
    u10, v10 = compute_flow(g1, g0, levels=5, win_r=4)

    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    # Backward-warp frame A using -t * u10 (or forward average approximation)
    # Evaluate bidirectional consistency in midpoint space:
    u_mid_b = 0.5 * (u01 - u10)  # approximate flow A->B at same location
    # Refine pull coordinates via two fixed-point steps for crisp alignment
    xa = xx - t * u01
    ya = yy - t * v01
    for _ in range(2):
        fa_u = bilinear_sample(u01, xa, ya)
        fa_v = bilinear_sample(v01, xa, ya)
        xa = xx - t * fa_u
        ya = yy - t * fa_v

    xb = xx - (1.0 - t) * u10
    yb = yy - (1.0 - t) * v10
    for _ in range(2):
        fb_u = bilinear_sample(u10, xb, yb)
        fb_v = bilinear_sample(v10, xb, yb)
        xb = xx - (1.0 - t) * fb_u
        yb = yy - (1.0 - t) * fb_v

    # Premultiplied RGBA sampling prevents dark/white fringe bleeding.
    def premul(im):
        f = im.astype(np.float32) / 255.0
        out = np.empty_like(f)
        out[..., :3] = f[..., :3] * f[..., 3:4]
        out[..., 3] = f[..., 3]
        return out

    pa = bilinear_sample(premul(a_img), xa, ya)
    pb = bilinear_sample(premul(b_img), xb, yb)

    # Consistency check: if warped A and B disagree strongly (occlusion/new feature),
    # gently favor the closer keyframe or higher-alpha solid side.
    diff = np.mean(np.abs(pa - pb), axis=2)
    wa = np.full((h, w), 1.0 - t, dtype=np.float32)
    wb = np.full((h, w), t, dtype=np.float32)
    # Where one frame is solid and the other empty due to tiny flow residual, pull weight smoothly
    occ = np.clip((diff - 0.12) / 0.25, 0.0, 1.0)
    # Bias slightly toward whichever side matches the closer endpoint
    bias = (1.0 - t) - t  # 0 at t=0.5
    wa = wa * (1.0 + 0.5 * occ * bias)
    wb = wb * (1.0 - 0.5 * occ * bias)
    wsum = np.maximum(wa + wb, 1e-6)
    pm = (pa * wa[..., None] + pb * wb[..., None]) / wsum[..., None]

    # Snap subtle alpha edge bleed gently so outlines stay clean.
    alpha = np.clip(pm[..., 3], 0.0, 1.0)
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    nz = alpha > 1e-3
    rgb[nz] = np.clip(pm[..., :3][nz] / alpha[nz, None], 0.0, 1.0)
    alpha[alpha < (2.0 / 255.0)] = 0.0
    rgb[alpha == 0.0] = 0.0

    out = np.empty((h, w, 4), dtype=np.uint8)
    out[..., :3] = np.round(rgb * 255.0).astype(np.uint8)
    out[..., 3] = np.round(alpha * 255.0).astype(np.uint8)
    return out


def run_job(job: dict) -> None:
    a = np.asarray(Image.open(job['a']).convert('RGBA'))
    b = np.asarray(Image.open(job['b']).convert('RGBA'))
    t = float(job.get('t', 0.5))
    out = interpolate_rgba(a, b, t)
    dst = Path(job['out'])
    dst.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(out, mode='RGBA').save(dst, compress_level=9)


def main() -> None:
    if len(sys.argv) == 3 and sys.argv[1] == '--batch':
        jobs = json.loads(Path(sys.argv[2]).read_text(encoding='utf-8'))
        for i, job in enumerate(jobs):
            run_job(job)
            if (i + 1) % 6 == 0 or i + 1 == len(jobs):
                print(f'interpolated {i + 1}/{len(jobs)} frames', flush=True)
    elif len(sys.argv) in (4, 5):
        t = float(sys.argv[4]) if len(sys.argv) == 5 else 0.5
        run_job({'a': sys.argv[1], 'b': sys.argv[2], 'out': sys.argv[3], 't': t})
    else:
        raise SystemExit(__doc__)


if __name__ == '__main__':
    main()
