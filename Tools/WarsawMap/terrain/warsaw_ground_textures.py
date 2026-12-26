"""Four tiling ground textures of the Warsaw landscape: old asphalt, the cracked river mud, the river sand and the setts.

    python Source/Tools/WarsawMap/terrain/warsaw_ground_textures.py   ->  Saved/Warsaw/terrain/texsrc/T_WAR_<name>_{D,N}.png
D: sRGB albedo, alpha = linear roughness (same packing as T_Berlin_*). N: DirectX normal.
"""
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage
from scipy.spatial import cKDTree

SIZE = 2048
OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/terrain/texsrc/"
rng = np.random.default_rng(1944)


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
    q = np.stack([x + warp * fbm(24, 4), y + warp * fbm(24, 4)], -1).astype(np.float32)
    tree, edge = cKDTree(allp), np.zeros((SIZE, SIZE), np.float32)
    one, two = np.zeros((SIZE, SIZE), np.int32), np.zeros((SIZE, SIZE), np.int32)
    for i in range(0, SIZE, 256):                                                       # in slices: little memory
        d, k = tree.query(q[i:i + 256].reshape(-1, 2), k=2, workers=2)
        gap = np.linalg.norm(allp[k[:, 0]] - allp[k[:, 1]], axis=1)
        edge[i:i + 256] = ((d[:, 1] ** 2 - d[:, 0] ** 2) / (2.0 * gap)).reshape(-1, SIZE)
        one[i:i + 256], two[i:i + 256] = ids[k[:, 0]].reshape(-1, SIZE), ids[k[:, 1]].reshape(-1, SIZE)
    return edge, one, two


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def save(name, linear, rough, height, strength):
    srgb = np.where(linear <= 0.0031308, linear * 12.92, 1.055 * np.clip(linear, 0, 1) ** (1 / 2.4) - 0.055)
    Image.fromarray((np.clip(np.dstack([srgb, rough]), 0, 1) * 255 + 0.5).astype(np.uint8)).save(OUT + "T_WAR_%s_D.png" % name)
    h = ndimage.gaussian_filter(height, 1.0, mode="wrap")
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    n = np.dstack([-dx, -dy, np.ones_like(h)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    Image.fromarray(((n * 0.5 + 0.5) * 255 + 0.5).astype(np.uint8)).save(OUT + "T_WAR_%s_N.png" % name)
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


def river_silt():
    """8 m per tile: river silt after thirty dry years. Plates of 15 to 40 cm in ragged fields, about half of the tile smooth silt with
    faint ripples. Both halves have the same mean tone: a lighter half would show the 8 m tile from far. The large plates of the old pools
    and the wet shore are made in the material (warsaw_ground_material.py), where they do not repeat."""
    big, mid, fine = fbm(5, 4), fbm(24, 4), fbm(200, 3)
    e1, id1, _ = cells(841, 13.0, 21)
    e2, _, _ = cells(3136, 7.0, 22)
    ids = np.random.default_rng(3).uniform(-1, 1, id1.max() + 1)[id1]
    field = step(-0.22, 0.42, big + 0.40 * mid + 0.22 * ids)                             # 1 = cracked, 0 = smooth silt; plates end one by one
    wide = 2.6 + 1.5 * np.clip(big, -1, 1.5)                                             # half width of a crack in pixels (1 px = 4 mm)
    crack = step(wide + 2.2, wide - 0.8, e1 + 1.0 * fine) * field
    small = step(3.0, 0.8, e2 + 0.7 * fine) * field * step(0.1, 0.9, mid + 0.8 * ids) * 0.55
    rim = step(16.0, 6.0, e1) * (1 - crack) * field
    y, x = np.mgrid[0:SIZE, 0:SIZE].astype(float)
    ripple = np.sin(2 * np.pi * (34 * y / SIZE + 9 * x / SIZE) + 2.4 * mid + 2.0 * big) * (1 - field)
    tone = 0.088 * (1 + field * (0.13 * ids + 0.12 * rim) + 0.07 * mid + 0.07 * fine + 0.045 * ripple)
    tone = tone * (1 - 0.72 * np.maximum(crack, small))
    f = field > 0.5
    tone = tone * (1 + field * (tone[~f].mean() / tone[f].mean() - 1))
    tint = np.stack([1.07 + 0.04 * mid, 1.0 + 0 * mid, 0.90 - 0.03 * mid], -1)          # the grey-brown of Vistula silt
    print("dry mud: cracked share %.2f, mean tone cracked %.4f smooth %.4f" % (f.mean(), tone[f].mean(), tone[~f].mean()))
    save("RiverSilt", tone[..., None] * tint, np.clip(0.90 + 0.03 * fine, 0.5, 1),
         1.0 * rim + 0.4 * mid + 0.2 * fine + 0.35 * ripple - 3.4 * crack - 1.4 * small, 0.40)


def sand():
    """9 m per tile: pale river sand: wind ripples that fork and die out, coarse gravel in the hollows, a few shells and dark twigs."""
    big, mid, fine, grain = fbm(4, 4), fbm(18, 4), fbm(220, 3), rng.standard_normal((SIZE, SIZE))
    y, x = np.mgrid[0:SIZE, 0:SIZE].astype(float)
    phase = 2 * np.pi * (46 * y / SIZE + 6 * x / SIZE) + 2.6 * mid + 1.8 * big
    ripple = (0.5 + 0.5 * np.sin(phase)) ** 1.6 * step(-0.6, 0.7, -big + 0.4 * mid)
    gravel = step(0.55, 1.4, big + 0.35 * fine)
    stones = step(2.0, 2.6, ndimage.gaussian_filter(grain, 2.2, mode="wrap") * 7.8)
    tone = 0.225 * (1 + 0.07 * mid + 0.05 * fine + 0.05 * np.clip(grain, -2, 2) + 0.10 * (ripple - 0.3)) * (1 - 0.18 * gravel)
    tone = tone * (1 - 0.45 * stones * (0.25 + 0.75 * gravel))
    tint = np.stack([1.06 + 0.02 * big, 1.0 + 0 * big, 0.86 - 0.02 * big], -1)
    save("Sand", tone[..., None] * tint, np.clip(0.92 + 0.02 * fine, 0.6, 1), 1.5 * ripple + 0.4 * fine + 2.0 * stones + 0.8 * mid, 0.30)


def setts():
    """8 m per tile: worn setts laid in shallow arcs 2 m wide, as on Warsaw's old squares, as large and as mixed in colour as those of the avenue
    meshes. Straight rows of 20 cm along the map axis gave fine horizontal stripes: the camera looks along that axis and a row was 3 to 4 pixels high.
    The joints stay shallow in tone: dark thin joints read as woven cloth from the game camera, single light and dark stones read as paving."""
    mid, fine = fbm(24, 4), fbm(256, 2)
    r = np.random.default_rng(77)
    rows = 27                                                                          # 30 cm
    y, x = np.mgrid[0:SIZE, 0:SIZE].astype(float)
    y = (y + 2.2 * mid) % SIZE
    x = (x + 2.2 * np.roll(mid, 700, 0)) % SIZE
    y = (y + 0.45 * SIZE / 8.0 * (1.0 - (2.0 * (x * 4.0 / SIZE % 1.0) - 1.0) ** 2)) % SIZE        # arcs: 2 m wide, 45 cm high
    row = np.minimum((y * rows / SIZE).astype(int), rows - 1)
    across = np.abs((y * rows / SIZE) % 1.0 - 0.5) * SIZE / rows                       # 0 in the middle of a row
    edge, shade, hue = np.zeros((SIZE, SIZE)), np.zeros((SIZE, SIZE)), np.zeros((SIZE, SIZE))
    for k in range(rows):
        cut = np.cumsum(r.uniform(0.75, 1.35, 25))                                     # about 32 cm
        cut = cut / cut[-1] * SIZE
        at = row == k
        px = (x[at] + r.uniform(0, SIZE)) % SIZE
        i = np.minimum(np.searchsorted(cut, px, side="right"), len(cut) - 1)
        low = np.concatenate([[0.0], cut[:-1]])[i]
        edge[at] = np.minimum(np.minimum(px - low, cut[i] - px), SIZE / rows / 2.0 - across[at])
        shade[at], hue[at] = r.normal(0, 1, len(cut))[i], r.uniform(-1, 1, len(cut))[i]
    joint = step(4.5, 1.0, edge + 0.6 * fine)
    crown = step(0.0, 17.0, edge)
    tone = 0.162 * np.clip(1 + 0.165 * shade, 0.6, 1.5) * (1 + 0.06 * fine + 0.03 * mid)
    tone = tone * (1 - 0.40 * joint)                              # no stains here: they repeat every 8 m; the soot patches come from the film mix
    tint = np.stack([1.0 + 0.05 * hue, 1.0 + 0.01 * hue, 0.96 - 0.05 * hue], -1)
    save("SettsArc", tone[..., None] * tint, np.clip(0.80 + 0.04 * shade + 0.10 * joint, 0.5, 1), 5.0 * crown + 0.3 * fine + 0.7 * shade, 0.16)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    if len(sys.argv) > 1:                                                              # one of them: setts, asphalt, river_silt, sand
        globals()[sys.argv[1]]()
        sys.exit()
    setts()
    asphalt()
    river_silt()
    sand()
