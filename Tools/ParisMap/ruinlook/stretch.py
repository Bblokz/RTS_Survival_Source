"""Stretch of a mapped triangle, shared by the Blender and the Unreal measurement (numpy only).
P (n,3,3) corners in metres, T (n,3,2) texture metres (UV0 x 4): returns area m2, ratio (long / short direction), scale (texture m per wall m, geometric mean)."""
import numpy as np


def stretch(P, T):
    e1, e2 = P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]
    n = np.cross(e1, e2)
    ln = np.linalg.norm(n, axis=1)
    x = e1 / np.maximum(np.linalg.norm(e1, axis=1), 1e-12)[:, None]
    y = np.cross(n / np.maximum(ln, 1e-12)[:, None], x)
    E = np.stack([np.stack([(e1 * x).sum(1), (e1 * y).sum(1)], 1), np.stack([(e2 * x).sum(1), (e2 * y).sum(1)], 1)], 1)
    U = np.stack([T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]], 1)
    ok = ln > 1e-8
    J = np.zeros_like(U)
    J[ok] = np.linalg.solve(E[ok], U[ok])
    a, b, c, d = J[:, 0, 0], J[:, 0, 1], J[:, 1, 0], J[:, 1, 1]
    q, r = np.hypot((a + d) / 2, (b - c) / 2), np.hypot((a - d) / 2, (b + c) / 2)
    hi, lo = q + r, np.abs(q - r)
    ratio = np.where(ok, hi / np.maximum(lo, 1e-6), 1.0)
    return ln / 2, np.minimum(ratio, 999.0), np.sqrt(np.maximum(hi * lo, 0))


def table(area, ratio, groups):
    """rows (group, area m2, % of area over 1.5, over 3, area-weighted median, worst)"""
    out = []
    for g in np.unique(groups):
        m = groups == g
        A, R = area[m], ratio[m]
        o = np.argsort(R)
        med = R[o][min(np.searchsorted(np.cumsum(A[o]), A.sum() / 2), len(R) - 1)]
        out.append((str(g), float(A.sum()), float(100 * A[R > 1.5].sum() / A.sum()), float(100 * A[R > 3].sum() / A.sum()), float(med),
                    float(R[A > 1e-4].max()) if (A > 1e-4).any() else 1.0))
    return out
