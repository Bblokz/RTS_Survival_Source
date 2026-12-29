"""Triangles in UV space to texel maps (numpy only; runs in Blender's python and in the system python)."""
import numpy as np


def rasterize(uv, size):
    """uv: (T, 3, 2) in 0..1, v up. Returns tri index map (-1 empty) and barycentrics (H, W, 3); row 0 is the top (v = 1)."""
    idx = np.full((size, size), -1, np.int32)
    bary = np.zeros((size, size, 3), np.float32)
    px = np.empty_like(uv, dtype=np.float64)
    px[..., 0] = uv[..., 0] * size - 0.5
    px[..., 1] = (1 - uv[..., 1]) * size - 0.5
    lo = np.clip(np.floor(px.min(1)).astype(int), 0, size - 1)
    hi = np.clip(np.ceil(px.max(1)).astype(int), 0, size - 1)
    a, b, c = px[:, 0], px[:, 1], px[:, 2]
    det = (b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (c[:, 0] - a[:, 0]) * (b[:, 1] - a[:, 1])
    for t in range(len(uv)):
        if abs(det[t]) < 1e-9:
            continue
        xs, ys = np.arange(lo[t, 0], hi[t, 0] + 1), np.arange(lo[t, 1], hi[t, 1] + 1)
        dx, dy = xs[None, :] - a[t, 0], ys[:, None] - a[t, 1]
        w1 = (dx * (c[t, 1] - a[t, 1]) - (c[t, 0] - a[t, 0]) * dy) / det[t]
        w2 = ((b[t, 0] - a[t, 0]) * dy - dx * (b[t, 1] - a[t, 1])) / det[t]
        w0 = 1 - w1 - w2
        inside = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
        if not inside.any():
            continue
        ys2, xs2 = np.nonzero(inside)
        yy, xx = ys2 + lo[t, 1], xs2 + lo[t, 0]
        idx[yy, xx] = t
        bary[yy, xx, 0], bary[yy, xx, 1], bary[yy, xx, 2] = w0[ys2, xs2], w1[ys2, xs2], w2[ys2, xs2]
    return idx, bary


def interp(values, idx, bary):
    """values: (T, 3, K) corner values to (N, K) at the covered texels, in the order of np.nonzero(idx >= 0)."""
    yy, xx = np.nonzero(idx >= 0)
    t = idx[yy, xx]
    w = bary[yy, xx]
    return (values[t] * w[..., None]).sum(1).astype(np.float32)
