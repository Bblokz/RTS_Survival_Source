"""Three tiling ground textures of the Paris landscape: old asphalt, the dried river mud and the setts of the squares.

    python Source/Tools/ParisMap/terrain/paris_ground_textures.py   ->  Saved/Paris/terrain/texsrc/T_Paris_<name>_{D,N}.png
D: sRGB albedo, alpha = linear roughness (same packing as T_Berlin_*). N: DirectX normal.
"""
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage
from scipy.spatial import cKDTree

SIZE = 2048
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/texsrc/"
rng = np.random.default_rng(1910)


def fbm(cells, octaves=5, fall=0.55):
    out, amp = np.zeros((SIZE, SIZE)), 1.0
    for o in range(octaves):
        n = cells * 2 ** o
        if n > SIZE:
            break
        grid = rng.standard_normal((n, n))
        out += amp * ndimage.zoom(np.pad(grid, 3, mode="wrap"), SIZE / n, order=3, mode="wrap", grid_mode=True)[
            int(3 * SIZE / n):int(3 * SIZE / n) + SIZE, int(3 * SIZE / n):int(3 * SIZE / n) + SIZE]
        amp *= fall
    return (out - out.mean()) / out.std()


def cells(count, warp, jitter_seed):
    """Tiling voronoi: distance to the border of the cell in pixels, cell id, id of the neighbour across the border."""
    r = np.random.default_rng(jitter_seed)
    side = int(round(count ** 0.5))
    gx, gy = np.meshgrid(np.arange(side), np.arange(side))
    pts = (np.stack([gx.ravel(), gy.ravel()], 1) + 0.5 + r.uniform(-0.42, 0.42, (side * side, 2))) * SIZE / side
    allp = np.concatenate([pts + np.array([i, j]) * SIZE for i in (-1, 0, 1) for j in (-1, 0, 1)])
    ids = np.tile(np.arange(len(pts)), 9)
    y, x = np.mgrid[0:SIZE, 0:SIZE].astype(float)
    q = np.stack([x + warp * fbm(24, 4), y + warp * fbm(24, 4)], -1).reshape(-1, 2)
    d, k = cKDTree(allp).query(q, k=2, workers=8)
    a, b = allp[k[:, 0]], allp[k[:, 1]]
    edge = (d[:, 1] ** 2 - d[:, 0] ** 2) / (2.0 * np.linalg.norm(a - b, axis=1))
    return edge.reshape(SIZE, SIZE), ids[k[:, 0]].reshape(SIZE, SIZE), ids[k[:, 1]].reshape(SIZE, SIZE)


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def save(name, linear, rough, height, strength):
    srgb = np.where(linear <= 0.0031308, linear * 12.92, 1.055 * np.clip(linear, 0, 1) ** (1 / 2.4) - 0.055)
    Image.fromarray((np.clip(np.dstack([srgb, rough]), 0, 1) * 255 + 0.5).astype(np.uint8)).save(OUT + "T_Paris_%s_D.png" % name)
    h = ndimage.gaussian_filter(height, 1.0, mode="wrap")
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    n = np.dstack([-dx, -dy, np.ones_like(h)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    Image.fromarray(((n * 0.5 + 0.5) * 255 + 0.5).astype(np.uint8)).save(OUT + "T_Paris_%s_N.png" % name)
    luma = linear @ np.array([0.299, 0.587, 0.114])
    print(name, "median linear luma %.4f, deviation %.4f" % (np.median(luma), luma.std()))


def asphalt():
    """10 m per tile: grey-brown worn tar, darker mended squares, long cracks with dust in them, setts showing in a few holes."""
    big, mid, fine = fbm(4, 4), fbm(20, 4), fbm(256, 3)
    tone = 0.052 * (1 + 0.16 * big + 0.12 * mid + 0.16 * fine)
    height = 0.25 * fine + 0.5 * mid
    y, x = np.mgrid[0:SIZE, 0:SIZE]
    for cx, cy, w, h, t in ((420, 520, 210, 340, 0.68), (1500, 1180, 330, 190, 0.75), (980, 1720, 170, 260, 1.22), (1640, 330, 240, 150, 0.8)):
        dx, dy = np.abs((x - cx + SIZE / 2) % SIZE - SIZE / 2) + 5 * mid, np.abs((y - cy + SIZE / 2) % SIZE - SIZE / 2) + 5 * mid
        inside = step(4, -4, np.maximum(dx - w, dy - h))
        seam = step(9, 2, np.abs(np.maximum(dx - w, dy - h)))
        tone = tone * (1 - inside + inside * t) * (1 - 0.45 * seam)
        height = height - 0.8 * seam
    edge, i, j = cells(36, 55.0, 5)
    keep = ((np.minimum(i, j) * 7919 + np.maximum(i, j) * 104729) % 100) < 52           # about half of the cell borders crack
    crack = keep * step(9.0, 3.0, edge + 1.5 * fine)
    halo = keep * step(46.0, 8.0, edge + 8 * mid)
    tone = tone * (1 + 0.40 * halo) * (1 - 0.80 * crack)
    net, _, _ = cells(900, 14.0, 8)                                                     # crazed areas
    craze = step(0.75, 1.35, fbm(6, 3)) * step(5.0, 1.5, net)
    tone *= 1 - 0.55 * craze
    dust = step(0.6, 1.8, fbm(8, 5))
    rgb = tone[..., None] * np.array([1.02, 1.0, 0.97]) * (1 - 0.6 * dust[..., None]) + 0.6 * dust[..., None] * np.array([0.110, 0.100, 0.086]) * (1 + 0.1 * fine[..., None])
    save("Asphalt", rgb, np.clip(0.82 + 0.05 * mid + 0.08 * dust, 0.6, 1), height - 5.0 * crack - 2.0 * craze, 0.35)


def dry_mud():
    """8 m per tile: the bed after thirty dry years: plates of brown-grey silt with curled pale rims, dark cracks, a few damp hollows."""
    big, mid, fine = fbm(4, 4), fbm(24, 4), fbm(200, 3)
    e1, id1, _ = cells(100, 26.0, 21)
    e2, _, _ = cells(484, 12.0, 22)
    ids = np.random.default_rng(3).uniform(-1, 1, id1.max() + 1)[id1]
    open_ = step(-0.9, 0.5, big)
    crack = step(15.0, 5.0, e1 + 2.5 * fine) * (0.35 + 0.65 * open_)
    small = step(5.5, 2.0, e2 + fine) * step(-0.2, 0.9, mid + 0.6 * ids) * 0.8
    rim = step(40.0, 14.0, e1) * (1 - crack)
    tone = 0.088 * (1 + 0.20 * ids + 0.12 * mid + 0.08 * fine + 0.22 * rim)
    damp = step(0.7, 1.5, -big + 0.35 * mid)
    tone = tone * (1 - 0.45 * damp) * (1 - 0.82 * np.maximum(crack, small))
    tint = np.stack([1.10 + 0.05 * mid, 1.0 + 0 * mid, 0.84 - 0.04 * mid], -1)
    save("DryMud", tone[..., None] * tint, np.clip(0.90 - 0.22 * damp + 0.03 * fine, 0.5, 1),
         2.4 * rim + 0.4 * mid + 0.2 * fine - 7.0 * crack - 3.0 * small, 0.40)


def setts():
    """8 m per tile: rows of worn setts, as large and as mixed in colour as those of the avenue meshes. The joints stay shallow in tone:
    dark thin joints read as woven cloth from the game camera, single light and dark stones read as paving."""
    mid, fine = fbm(24, 4), fbm(256, 2)
    r = np.random.default_rng(77)
    rows = 40                                                                          # 20 cm
    y, x = np.mgrid[0:SIZE, 0:SIZE].astype(float)
    y = (y + 2.2 * mid) % SIZE
    x = (x + 2.2 * np.roll(mid, 700, 0)) % SIZE
    row = np.minimum((y * rows / SIZE).astype(int), rows - 1)
    across = np.abs((y * rows / SIZE) % 1.0 - 0.5) * SIZE / rows                       # 0 in the middle of a row
    edge, shade, hue = np.zeros((SIZE, SIZE)), np.zeros((SIZE, SIZE)), np.zeros((SIZE, SIZE))
    for k in range(rows):
        cut = np.cumsum(r.uniform(0.75, 1.35, 27))                                     # about 30 cm
        cut = cut / cut[-1] * SIZE
        at = row == k
        px = (x[at] + r.uniform(0, SIZE)) % SIZE
        i = np.minimum(np.searchsorted(cut, px, side="right"), len(cut) - 1)
        low = np.concatenate([[0.0], cut[:-1]])[i]
        edge[at] = np.minimum(np.minimum(px - low, cut[i] - px), SIZE / rows / 2.0 - across[at])
        shade[at], hue[at] = r.normal(0, 1, len(cut))[i], r.uniform(-1, 1, len(cut))[i]
    joint = step(4.5, 1.0, edge + 0.6 * fine)
    crown = step(0.0, 17.0, edge)
    tone = 0.162 * np.clip(1 + 0.15 * shade, 0.6, 1.5) * (1 + 0.06 * fine + 0.03 * mid)
    tone = tone * (1 - 0.40 * joint)                              # no stains here: they repeat every 8 m; the soot patches come from the film mix
    tint = np.stack([1.0 + 0.05 * hue, 1.0 + 0.01 * hue, 0.96 - 0.05 * hue], -1)
    save("Setts", tone[..., None] * tint, np.clip(0.80 + 0.04 * shade + 0.10 * joint, 0.5, 1), 5.0 * crown + 0.3 * fine + 0.7 * shade, 0.16)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    if "setts" in sys.argv:
        setts()
        sys.exit()
    setts()
    asphalt()
    dry_mud()
