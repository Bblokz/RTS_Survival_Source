"""Four extra landscape ground textures for SK_Greenhouse (the six Berlin layers stay as they are).

  GHMoss    damp moss cushions over dark wet soil: wall feet, shade, the pool and the ravine
  GHLeaf    dense dead-leaf litter, ochre to rust to dark brown: under the plant mass and blown into corners
  GHGravel  rounded pea gravel with grit between: aisles, yards and the work floors' edges
  GHPeat    near-black potting peat with fibres, perlite specks and terracotta shards: planted rooms

Built with the Berlin toolkit (Tools/BerlinMap/berlin_textures_gen.py, imported, never changed): the same 2048 px,
5 m tileable maps, the same packing (D = sRGB albedo + roughness in alpha, N = DirectX normal).
Output: Saved/SkirmishMaps/Greenhouse/ground_textures/T_GH_<Layer>_{D,N}.png and preview sheets.

    python gh_ground_textures_gen.py            # all four + previews
    python gh_ground_textures_gen.py --layers GHMoss
"""
import argparse
import os
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "BerlinMap"))
import berlin_textures_gen as BT  # noqa: E402

F32 = BT.F32
N = BT.N
fnoise, smoothstep, blur, cavity, seg_dist = BT.fnoise, BT.smoothstep, BT.blur, BT.cavity, BT.seg_dist
OUT_DIR = Path(__file__).resolve().parents[3] / "Saved" / "SkirmishMaps" / "Greenhouse" / "ground_textures"

LAYERS = ["GHMoss", "GHLeaf", "GHGravel", "GHPeat"]
SEEDS = {"GHMoss": 7707, "GHLeaf": 8808, "GHGravel": 9909, "GHPeat": 1212}

SOIL = BT.SOIL
PEAT = np.array([0.16, 0.125, 0.10], F32)
TERRACOTTA = np.array([0.44, 0.29, 0.21], F32)


def lay_up(H, A, R, h, alb, rough):
    up = h > H
    H = np.where(up, h, H)
    A = np.where(up[..., None], alb, A)
    R = np.where(up, rough, R)
    return H, A, R


def ellipse_stamps(H, A, R, rng, count, where, size, aspect, cols, rough, lift, curl_k=0.12, rib=True):
    """Leaf-like ellipses (curled, with a darker midrib), z-buffered on top of the current surface."""
    xs = rng.uniform(0, N, count)
    ys = rng.uniform(0, N, count)
    keep = rng.random(count) < where[ys.astype(int) % N, xs.astype(int) % N]
    for x, y in zip(xs[keep], ys[keep]):
        ln = rng.uniform(*size)
        wd = ln * rng.uniform(*aspect)
        ang = rng.uniform(0, np.pi)
        s = int(ln) + 2
        x0, y0 = int(x) - s, int(y) - s
        yy, xx = np.mgrid[0:2 * s + 1, 0:2 * s + 1].astype(F32)
        dx, dy = xx + x0 + 0.5 - x, yy + y0 + 0.5 - y
        a = np.cos(ang) * dx + np.sin(ang) * dy
        b = -np.sin(ang) * dx + np.cos(ang) * dy
        bb = b + curl_k * a * a / ln * rng.uniform(-1, 1)
        e = (a / (ln / 2)) ** 2 + (bb / (wd / 2)) ** 2 * (1 + 0.6 * np.clip(a / (ln / 2), 0, 1))
        m = e < 1
        curl = rng.uniform(0.2, 1.0)
        ph = (H[int(y) % N, int(x) % N] + lift + 0.002 * curl * (np.abs(bb) / (wd / 2)) ** 2
              + 0.0012 * (1 - e)).astype(F32)
        c = cols[rng.integers(0, len(cols))] * rng.uniform(0.82, 1.12) * (1 + rng.uniform(-0.04, 0.04, 3))
        vein = (np.abs(bb) < 0.8)[..., None] if rib else np.zeros(m.shape + (1,), bool)
        pa = np.where(vein, c * 0.78, c) * (0.84 + 0.16 * (1 - e))[..., None]
        BT.zstamp(H, A, R, x0, y0, ph, pa.astype(F32), np.full(ph.shape, rough * rng.uniform(0.92, 1.05), F32), m)


def strands(H, A, R, rng, count, where, length, width, cols, rough, lift):
    """Bent fibres / rootlets / twigs: two-segment strokes."""
    for _ in range(count):
        x, y = rng.uniform(0, N), rng.uniform(0, N)
        if rng.random() > where[int(y) % N, int(x) % N]:
            continue
        ln = rng.uniform(*length)
        ang = rng.uniform(0, 2 * np.pi)
        bend = rng.uniform(-0.6, 0.6)
        wid = rng.uniform(*width)
        mx, my = x + np.cos(ang) * ln / 2, y + np.sin(ang) * ln / 2
        ex, ey = mx + np.cos(ang + bend) * ln / 2, my + np.sin(ang + bend) * ln / 2
        s = int(ln) + 4
        x0, y0 = int(x) - s, int(y) - s
        yy, xx = np.mgrid[0:2 * s + 1, 0:2 * s + 1].astype(F32)
        gx, gy = xx + x0 + 0.5, yy + y0 + 0.5
        d = np.minimum(seg_dist(gx, gy, x, y, mx, my)[0], seg_dist(gx, gy, mx, my, ex, ey)[0])
        m = d < wid
        ph = (H[int(y) % N, int(x) % N] + lift + 0.6 * lift * np.sqrt(np.clip(1 - (d / wid) ** 2, 0, 1))).astype(F32)
        c = cols[rng.integers(0, len(cols))] * rng.uniform(0.75, 1.2)
        pa = np.broadcast_to(c, ph.shape + (3,)) * (0.8 + 0.2 * np.clip(1 - d / wid, 0, 1))[..., None]
        BT.zstamp(H, A, R, x0, y0, ph, pa.astype(F32), np.full(ph.shape, rough, F32), m)


# ----------------------------------------------------------------------------------------------------------------- layers

def layer_moss(rng):
    # wet dark soil base
    H = (fnoise(rng, 4, 40, 1.1) * 0.008 + fnoise(rng, 60, 600, 0.8) * 0.0006).astype(F32)
    A = np.empty((N, N, 3), F32)
    A[:] = SOIL * 0.72
    A *= (1 + 0.10 * fnoise(rng, 6, 60, 0.9))[..., None]
    R = np.full((N, N), 0.62, F32)

    # cushion field: where moss grows (most of the tile, open soil seams between)
    cover = smoothstep(-0.9, 0.6, fnoise(rng, 5, 22, 0.8) + 0.5 * fnoise(rng, 22, 80, 0.8))
    # moss cushions: rounded Voronoi domes at two sizes
    greens = [np.array(c, F32) for c in ([0.24, 0.30, 0.13], [0.30, 0.35, 0.15], [0.20, 0.26, 0.12],
                                          [0.36, 0.38, 0.17], [0.27, 0.29, 0.14])]
    wx, wy = fnoise(rng, 8, 60) * 9, fnoise(rng, 8, 60) * 9
    for g, dsc, hm, gap, bev in [(28, 1.0, 0.022, 3.5, 40), (64, 0.9, 0.012, 2.0, 18)]:
        h, alb, m, mat = BT.fragment_layer(rng, g, np.clip(cover * dsc, 0.0, 0.97), hm, gap, bev, greens,
                                           [0.3, 0.25, 0.2, 0.1, 0.15], tilt=0.15, lum=0.14,
                                           warp=(wx, wy))
        h = h - hm * 0.25
        H, A, R = lay_up(H, A, R, h, alb, 0.86)
    # fine moss texture: high frequency bumps and tip colour on the cushions
    on = (A[..., 1] > A[..., 0] * 1.05).astype(F32)
    fine = fnoise(rng, 250, 1000, 0.6)
    H = H + on * fine * 0.0012
    tips = smoothstep(0.6, 1.8, fine) * on
    A = A * (1 - 0.35 * tips[..., None]) + np.array([0.46, 0.44, 0.20], F32) * (0.35 * tips[..., None])
    # dried brown patches on the cushions (mid-scale)
    dry = smoothstep(0.7, 1.8, fnoise(rng, 8, 40, 0.8)) * on
    A = A * (1 - 0.45 * dry[..., None]) + np.array([0.36, 0.30, 0.18], F32) * (0.45 * dry[..., None])
    # small stones and glass grit in the seams
    h, alb, m, mat = BT.fragment_layer(rng, 180, 0.08, 0.005, 1.5, 3, [BT.CONCRETE, BT.CHAR, SOIL * 1.4],
                                       [0.5, 0.2, 0.3], tilt=0.3)
    H, A, R = lay_up(H, A, R, h - 0.0025, alb * 0.85, 0.7)
    A *= (1.0 - 0.28 * cavity(H, 4, 90))[..., None]
    R = np.clip(R - 0.12 * cavity(H, 4, 90), 0.3, 1)      # damp in the hollows
    return BT.finish(H, A, R)


def layer_leaf(rng):
    H = (fnoise(rng, 4, 40, 1.1) * 0.006 + fnoise(rng, 120, 800, 0.8) * 0.0006).astype(F32)
    A = np.empty((N, N, 3), F32)
    A[:] = SOIL * 0.85
    A *= (1 + 0.08 * fnoise(rng, 6, 60, 0.9))[..., None]
    R = np.full((N, N), 0.88, F32)
    dens = smoothstep(-1.2, 0.8, fnoise(rng, 5, 24, 0.8) + 0.5 * fnoise(rng, 24, 90, 0.8))
    old = [np.array(c, F32) for c in ([0.30, 0.22, 0.14], [0.25, 0.19, 0.13], [0.34, 0.27, 0.18],
                                       [0.22, 0.17, 0.12])]
    fresh = [np.array(c, F32) for c in ([0.52, 0.36, 0.16], [0.47, 0.27, 0.13], [0.58, 0.45, 0.20],
                                         [0.42, 0.30, 0.15], [0.40, 0.38, 0.17], [0.55, 0.30, 0.12])]
    # bottom: rotted dark leaves, then the fresher layer on top (z-buffer keeps the newest on top)
    ellipse_stamps(H, A, R, rng, 9000, 0.35 + 0.65 * dens, (18, 40), (0.35, 0.6), old, 0.86, 0.002)
    ellipse_stamps(H, A, R, rng, 7000, 0.15 + 0.85 * dens, (22, 56), (0.32, 0.62), fresh, 0.8, 0.004)
    ellipse_stamps(H, A, R, rng, 900, dens, (60, 110), (0.3, 0.5), fresh + old, 0.78, 0.006)   # a few large ones
    strands(H, A, R, rng, 500, 0.4 + 0.6 * dens, (25, 110), (0.8, 2.2), [np.array([0.27, 0.22, 0.17], F32)],
            0.8, 0.006)
    A *= (1.0 - 0.3 * cavity(H, 3, 80))[..., None]
    A *= (1.0 - 0.12 * cavity(H, 14, 40))[..., None]
    return BT.finish(H, A, R)


def layer_gravel(rng):
    H = (fnoise(rng, 4, 40, 1.1) * 0.004 + fnoise(rng, 300, 1000, 0.5) * 0.0004).astype(F32)
    A = np.empty((N, N, 3), F32)
    A[:] = np.array([0.36, 0.34, 0.31], F32)
    A *= (1 + 0.06 * fnoise(rng, 6, 60, 0.9))[..., None]
    R = np.full((N, N), 0.9, F32)
    pal = [np.array(c, F32) for c in ([0.58, 0.55, 0.50], [0.50, 0.47, 0.43], [0.62, 0.56, 0.46],
                                       [0.44, 0.43, 0.42], [0.56, 0.48, 0.40], [0.35, 0.34, 0.33],
                                       [0.66, 0.63, 0.58])]
    wts = [0.22, 0.2, 0.14, 0.14, 0.12, 0.08, 0.1]
    dens = smoothstep(-1.4, 0.6, fnoise(rng, 5, 24, 0.8) + 0.4 * fnoise(rng, 24, 80, 0.8))
    # rounded pebbles: big bevel relative to the cell makes domes; three sizes, densest small
    for g, dsc, hm, gap, bev in [(70, 0.75, 0.012, 4, 14), (120, 0.85, 0.008, 3, 9), (220, 0.9, 0.004, 1.6, 5)]:
        h, alb, m, mat = BT.fragment_layer(rng, g, np.clip(dens * dsc + 0.1, 0, 0.97), hm, gap, bev, pal, wts,
                                           tilt=0.2, lum=0.16)
        h = h - hm * 0.3
        H, A, R = lay_up(H, A, R, h, alb, 0.72)
    # a little moss and soil in the deepest gaps; dust on the tops
    cav = cavity(H, 5, 120)
    A = A * (1 - 0.35 * cav[..., None]) + (SOIL * 0.7) * (0.35 * cav[..., None])
    A *= (1.0 - 0.3 * cavity(H, 2, 200))[..., None]
    top = smoothstep(0.0, 0.01, H - blur(H, 6))
    A = A * (1 + 0.1 * top[..., None])
    return BT.finish(H, A, R)


def layer_peat(rng):
    clod = fnoise(rng, 10, 140, 1.0)
    H = (fnoise(rng, 4, 40, 1.1) * 0.010 + clod * 0.005 + fnoise(rng, 150, 900, 0.8) * 0.0009).astype(F32)
    A = np.empty((N, N, 3), F32)
    A[:] = PEAT
    A *= (1 + 0.12 * fnoise(rng, 6, 60, 0.9) + 0.06 * clod)[..., None]
    R = np.full((N, N), 0.8, F32)
    # crumbly clods lit lighter on top
    tops = smoothstep(0.0, 0.006, H - blur(H, 8))
    A = A * (1 + 0.25 * tops[..., None])
    # fibres and fine rootlets
    strands(H, A, R, rng, 2600, np.full((N, N), 1.0, F32), (10, 40), (0.6, 1.4),
            [np.array([0.30, 0.22, 0.15], F32), np.array([0.24, 0.18, 0.13], F32),
             np.array([0.38, 0.30, 0.20], F32)], 0.82, 0.002)
    # perlite specks (white, small, scattered in drifts)
    pdens = 0.03 + 0.16 * smoothstep(0.2, 1.6, fnoise(rng, 6, 40, 0.8))
    h, alb, m, mat = BT.fragment_layer(rng, 380, pdens, 0.003, 0.8, 1.6,
                                       [np.array([0.78, 0.77, 0.72], F32), np.array([0.66, 0.65, 0.61], F32)],
                                       [0.6, 0.4], tilt=0.2, lum=0.06)
    H, A, R = lay_up(H, A, R, h - 0.001, alb, 0.9)
    # terracotta shards from broken pots, sparse, in clusters
    BT._SURF = fnoise(rng, 60, 500, 0.8)
    sd = np.clip(smoothstep(0.6, 1.8, fnoise(rng, 4, 18, 0.7)), 0.02, 1)
    BT.stamp_chunks(H, A, R, rng, 36, sd, (26, 70), 0.012, [TERRACOTTA, TERRACOTTA * 0.85, TERRACOTTA * 1.1],
                    [0.5, 0.3, 0.2], 0.78, aspect=(0.4, 0.8), sink=0.5, bevel=2.0)
    A *= (1.0 - 0.3 * cavity(H, 3, 120))[..., None]
    R = np.clip(R - 0.1 * cavity(H, 3, 120), 0.4, 1)
    return BT.finish(H, A, R)


BUILDERS = {"GHMoss": layer_moss, "GHLeaf": layer_leaf, "GHGravel": layer_gravel, "GHPeat": layer_peat}
NSTRENGTH = {"GHMoss": 1.0, "GHLeaf": 1.0, "GHGravel": 1.0, "GHPeat": 1.0}


def save_layer(name, H, A, R):
    n = BT.height_to_normal(H, NSTRENGTH[name])
    d_png = np.concatenate([BT.to_u8(A), np.clip(BT.to_u8(R), 1, 255)[..., None]], -1)
    n_png = BT.to_u8(n * 0.5 + 0.5)
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    Image.fromarray(d_png, "RGBA").save(OUT_DIR / f"T_GH_{name}_D.png")
    Image.fromarray(n_png, "RGB").save(OUT_DIR / f"T_GH_{name}_N.png")
    return d_png, n_png


def luma_stats(d_png):
    """Median and std of linear luminance: the material's HeightLumaMid and ~0.25/std contrast."""
    lin = BT.srgb_to_lin(d_png[..., :3].astype(np.float64) / 255.0)
    luma = lin @ np.array([0.299, 0.587, 0.114])
    return float(np.median(luma)), float(luma.std())


def run_layer(name):
    rng = np.random.default_rng(SEEDS[name])
    H, A, R = BUILDERS[name](rng)
    d_png, n_png = save_layer(name, H, A, R)
    BT.OUT_DIR = OUT_DIR
    BT.contact_sheet(name, d_png, n_png)
    avg, r01, _ = BT.stats(d_png)
    med, sd = luma_stats(d_png)
    seam = BT.seam_report(d_png)
    return ("%-9s albedo avg (%3.0f,%3.0f,%3.0f) rough %.2f luma median %.3f std %.3f -> contrast %.1f seam %.2f/%.2f"
            % (name, avg[0], avg[1], avg[2], r01, med, sd, 0.25 / max(sd, 1e-3), seam[0], seam[1]))


def preview_all():
    """Ten layers as from the RTS camera (8 x 8 tiles per panel): the six Berlin ones, then these four."""
    berlin = Path(__file__).resolve().parents[3] / "Saved" / "Berlin" / "textures"
    panels = []
    for name, folder, prefix in [(n, berlin, "T_Berlin_") for n in BT.LAYERS] + [(n, OUT_DIR, "T_GH_") for n in LAYERS]:
        d = np.asarray(Image.open(folder / f"{prefix}{name}_D.png"))
        nn = np.asarray(Image.open(folder / f"{prefix}{name}_N.png"))
        A, R, n = BT.decode(d, nn)
        A, R, n = BT.box_down(A, 16), BT.box_down(R, 16), BT.box_down(n, 16)
        panels.append(np.tile(BT.to_u8(BT.shade(A, n, R)), (4, 4, 1)))
    while len(panels) % 5:
        panels.append(np.zeros_like(panels[0]))
    rows = [np.concatenate(panels[i:i + 5], 1) for i in range(0, len(panels), 5)]
    Image.fromarray(np.concatenate(rows, 0)).save(OUT_DIR / "preview_all.png")


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--layers", nargs="*", default=LAYERS, choices=LAYERS)
    ap.add_argument("--jobs", type=int, default=4)
    args = ap.parse_args(argv)
    if args.jobs > 1 and len(args.layers) > 1:
        with ProcessPoolExecutor(max_workers=args.jobs) as ex:
            lines = list(ex.map(run_layer, args.layers))
    else:
        lines = [run_layer(n) for n in args.layers]
    for line in lines:
        print(line)
    preview_all()
    print("output:", OUT_DIR)


if __name__ == "__main__":
    main()
