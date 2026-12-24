"""Procedural 4x4 atlas of HEAVY craters: the B-4 203 mm howitzer and bombs of 1000 kg and more, 4 bands x 4 variants.

Run:  python gen_heavy_atlas.py --out D:/UE5Projects/RTS_Survival/Saved/ImpactDecals/heavy_r2

Writes T_HeavyImpact_BCO.png / T_HeavyImpact_NRS.png (4096, 1024 px per cell: the largest box is 48 m, 4.7 cm/px),
atlas_meta.json and height_cells.npy. Same packing and master material as the bomb atlas; MI_HeavyImpactDecal swaps
the two textures. Import with ue_import_heavy.py.

The bowl, rim and blanket come from gen_bomb_atlas.make_cell (rows = bands H0..H3, columns = its four variants). On top
of that, what only a very heavy charge does:
  rays    long tapering streaks of thrown soil, far past the blanket
  cracks  broken ring cracks in the ground just outside the crest, where the rim is slumping inward
  slabs   metre-sized plates of turned-up ground on and outside the crest
  soot    scorched wedges running out of the bowl along the rays
Alpha is hard zero beyond r = 0.475 D, so cells never bleed into each other in the lower mips.
"""
import argparse
import json
import math
import os
from concurrent.futures import ProcessPoolExecutor

import cv2
import numpy as np

import gen_bomb_atlas as bomb
from gen_atlas import GRID, NEUTRAL, fbm, height_to_normal, smoothstep

CELL = 1024
R_MAX = 0.475
RAY = np.array([0.215, 0.168, 0.125])
CRACK = np.array([0.085, 0.068, 0.054])
SLAB = np.array([0.225, 0.180, 0.138])
SLAB_TOP = np.array([0.345, 0.285, 0.222])

# Rc = rim crest radius (cm); the other keys as in gen_bomb_atlas.BANDS. rays / slabs = counts, slab_cm = size range.
BANDS = [
    dict(name='H0', what='B-4 203 mm', design=203, D=1600, depth_box=350, Rc=322.0, depth=205.0, rimH=84.0,
         clods=620, blocks=34, lobes=(7, 9), terrace=0.10, double=(0.50, 0.4), slumps=1, scorch=0.46,
         rays=30, slabs=9, slab_cm=(70, 130)),
    dict(name='H1', what='1000 kg', design=1000, D=3000, depth_box=500, Rc=600.0, depth=370.0, rimH=145.0,
         clods=1300, blocks=60, lobes=(7, 10), terrace=0.18, double=(0.50, 0.9), slumps=1, scorch=0.42,
         rays=36, slabs=16, slab_cm=(100, 210)),
    dict(name='H2', what='1500-2500 kg', design=2000, D=3800, depth_box=600, Rc=765.0, depth=470.0, rimH=180.0,
         clods=1800, blocks=80, lobes=(8, 11), terrace=0.20, double=(0.56, -0.7), slumps=2, scorch=0.40,
         rays=42, slabs=22, slab_cm=(110, 250)),
    dict(name='H3', what='3000 kg and more', design=4000, D=4800, depth_box=700, Rc=975.0, depth=590.0, rimH=220.0,
         clods=2500, blocks=100, lobes=(9, 12), terrace=0.22, double=(0.60, -1.2), slumps=2, scorch=0.38,
         rays=48, slabs=30, slab_cm=(120, 300)),
]


def crest_radius(height, th, r, Rc, bins=360):
    """Radius of the crest per direction, measured on the finished height field (lopsided and double are not round)."""
    b = ((th + math.pi) / (2 * math.pi) * bins).astype(int) % bins
    radii = np.linspace(Rc * 0.5, Rc * 1.9, 90)
    c = CELL * 0.5
    s = r.max() / (math.sqrt(2) * c)
    smooth = cv2.GaussianBlur(height, (0, 0), max(Rc * 0.05 / s, 1.0))
    ang = (np.arange(bins) + 0.5) / bins * 2 * math.pi - math.pi
    px = np.clip(c + np.outer(np.cos(ang), radii) / s, 0, CELL - 1).astype(int)
    py = np.clip(c + np.outer(np.sin(ang), radii) / s, 0, CELL - 1).astype(int)
    crest = radii[np.argmax(smooth[py, px], axis=1)]
    k = 21
    pad = np.concatenate([crest[-k:], crest, crest[:k]])
    crest = np.convolve(pad, np.ones(k) / k, 'same')[k:-k]
    return crest[b]


def make_heavy_cell(args):
    k, v, seed = args
    band = BANDS[k]
    bomb.CELL = CELL
    c = bomb.make_cell(band, v, seed)
    rng = np.random.default_rng(seed + 17)
    D, Rc, s = band['D'], band['Rc'], c['s']
    x0 = -D * 0.5
    co = (np.arange(CELL) + 0.5) * s + x0
    X, Y = np.meshgrid(co, co)
    shape = (CELL, CELL)
    r, th = np.hypot(X, Y), np.arctan2(Y, X)
    h, alb, op, rough, soot = (c[n] for n in ('height', 'albedo', 'opacity', 'rough', 'scorch'))
    crest = crest_radius(h, th, r, Rc)
    rel = r / crest
    edge = smoothstep(D * R_MAX, D * (R_MAX - 0.03), r)

    # Thrown soil: tapering streaks, wide at the blanket, broken up towards the tip; clustered, never evenly spaced.
    ray = np.zeros(shape)
    centres = rng.uniform(-math.pi, math.pi, 7)
    brk = fbm(rng, shape, max(45.0 / s, 3.0), 3)
    wob = fbm(rng, shape, max(Rc * 0.35 / s, 4.0), 2)
    for _ in range(band['rays']):
        a = rng.choice(centres) + rng.normal(0, 0.30) if rng.uniform() < 0.7 else rng.uniform(-math.pi, math.pi)
        end = D * rng.uniform(0.34, R_MAX)
        width = Rc * rng.uniform(0.04, 0.13)
        d = bomb.wrap_arr(th - a)
        along = r * np.cos(d)
        across = np.abs(r * np.sin(d) + wob * width * 0.8)
        t = np.clip((along - crest) / np.maximum(end - crest, 1.0), 0, 1)
        body = smoothstep(1.0, 0.45, across / (width * (1.0 - 0.75 * t) + s)) * (along > 0)
        body *= smoothstep(1.5 * t - 1.15, 1.5 * t - 0.9, brk) * smoothstep(1.0, 0.9, t)
        ray = np.maximum(ray, body)
    ray *= smoothstep(1.05, 1.2, rel) * edge
    new = ray * (1 - op)
    w = np.clip(new / np.maximum(op + new, 1e-3), 0, 1)[..., None]
    alb = alb * (1 - w) + RAY * (1 + 0.10 * brk[..., None]) * w
    rough = rough * (1 - w[..., 0]) + 0.88 * w[..., 0]
    op = np.maximum(op, ray * 0.86)
    h = h + ray * smoothstep(1.9, 1.2, rel) * band['rimH'] * 0.07

    # Ring cracks: short arcs outside the crest, wandering and opening in the middle.
    crack = np.zeros(shape)
    cw = fbm(rng, shape, max(Rc * 0.12 / s, 3.0), 3)
    for _ in range(6 + 2 * k):
        a, half = rng.uniform(-math.pi, math.pi), rng.uniform(0.18, 0.5)
        ring = rng.uniform(1.14, 1.50)
        d = np.abs(bomb.wrap_arr(th - a)) / half
        gap = rng.uniform(9.0, 20.0) * (1 + 0.2 * k)
        dist = np.abs(r - crest * (ring + 0.045 * cw))
        crack = np.maximum(crack, smoothstep(1.0, 0.35, dist / (np.maximum(gap * (1 - d * d), 0.0) + 1e-3)) * (d < 1))
    crack *= smoothstep(0.35, 0.7, op) * edge

    # Slabs: turned-up plates, larger than any clod of the bomb set.
    slab_mask, slab_col, slab_w = np.zeros(shape), np.zeros(shape + (3,)), np.zeros(shape)
    items = []
    for _ in range(band['slabs']):
        a = rng.uniform(-math.pi, math.pi)
        px, py = (int(np.clip(CELL / 2 + math.cos(a) * Rc / s, 0, CELL - 1)),
                  int(np.clip(CELL / 2 + math.sin(a) * Rc / s, 0, CELL - 1)))
        rr = crest[py, px] * (1.05 + 0.55 * rng.uniform() ** 1.7)
        lo, hi = band['slab_cm']
        size = lo + (hi - lo) * rng.uniform() ** 2.0
        if rr + size < D * (R_MAX - 0.03):
            items.append((rr * math.cos(a), rr * math.sin(a), size, rng.uniform(0, math.pi), rng.uniform(1.0, 1.5)))
    bomb.stamp_lumps(h, slab_mask, slab_col, slab_w, items, x0, s, rng, 0.26, SLAB, SLAB_TOP, on_ground=False)
    m = np.clip(slab_w, 0, 1)[..., None]
    alb = alb * (1 - m) + slab_col * (1 + 0.06 * brk[..., None]) * m
    op = np.maximum(op, slab_mask * 0.97)

    ck = crack * (1 - slab_mask)
    h = h - ck * 26.0 * (1 + 0.3 * k)
    alb = alb * (1 - 0.85 * ck[..., None]) + CRACK * 0.85 * ck[..., None]

    # Soot wedges along the ray clusters.
    wedge = np.zeros(shape)
    for a in centres:
        wedge = np.maximum(wedge, rng.uniform(0.5, 1.0) * np.exp(-(bomb.wrap_arr(th - a) / rng.uniform(0.12, 0.3)) ** 2))
    fan = wedge * smoothstep(1.9, 0.9, rel) * smoothstep(0.35, 0.8, rel) * np.clip(0.75 + 0.45 * wob, 0, 1.2)
    soot = np.clip(np.maximum(soot, fan * band['scorch'] / 0.5) * (1 - 0.6 * m[..., 0]), 0, 1) * edge

    hard = (r < D * R_MAX).astype(np.float64)
    op = op * hard
    g = (edge * hard)[..., None]
    alb = np.clip(alb, 0.02, 0.9) * g + NEUTRAL * (1 - g)
    nx, ny, _ = height_to_normal(cv2.GaussianBlur(h, (0, 0), 0.8), s)
    bco = np.dstack([alb, op])
    nrs = np.dstack([nx * 0.5 + 0.5, ny * 0.5 + 0.5, np.clip(rough, 0.62, 0.97), soot])
    dither = rng.uniform(-0.5, 0.5, shape + (4,)) / 255.0
    to8 = lambda a: np.clip(np.round((a + dither) * 255), 0, 255).astype(np.uint8)
    bco8 = to8(bco)
    bco8[..., 3][hard == 0] = 0
    return k, v, bco8, to8(nrs), h.astype(np.float32), float(op[r > D * R_MAX].max())


def build(out_dir, seed, workers):
    os.makedirs(out_dir, exist_ok=True)
    W = CELL * GRID
    bco, nrs = np.zeros((W, W, 4), np.uint8), np.zeros((W, W, 4), np.uint8)
    heights = np.zeros((16, CELL // 2, CELL // 2), np.float32)
    meta = [None] * 16
    jobs = [(k, v, seed + (4 * k + v) * 7919) for k in range(4) for v in range(4)]
    with ProcessPoolExecutor(workers) as pool:
        for k, v, b, n, h, spill in pool.map(make_heavy_cell, jobs):
            i, band = 4 * k + v, BANDS[k]
            ys, xs = k * CELL, v * CELL
            bco[ys:ys + CELL, xs:xs + CELL], nrs[ys:ys + CELL, xs:xs + CELL] = b, n
            heights[i] = h[::2, ::2]
            meta[i] = dict(cell=i, band=band['name'], variant=bomb.VARIANTS[v], D=band['D'], what=band['what'],
                           design=band['design'], projection_depth=band['depth_box'])
            print('cell', i, band['name'], bomb.VARIANTS[v], 'h %.0f..%.0f' % (h.min(), h.max()), 'spill', spill)
    cv2.imwrite(os.path.join(out_dir, 'T_HeavyImpact_BCO.png'), cv2.cvtColor(bco, cv2.COLOR_RGBA2BGRA))
    cv2.imwrite(os.path.join(out_dir, 'T_HeavyImpact_NRS.png'), cv2.cvtColor(nrs, cv2.COLOR_RGBA2BGRA))
    np.save(os.path.join(out_dir, 'height_cells.npy'), heights)
    with open(os.path.join(out_dir, 'atlas_meta.json'), 'w') as f:
        json.dump(dict(set='heavy', cell_rule='band k = cells 4k..4k+3; DecalColor.R = (cell+0.5)/16',
                       variants=bomb.VARIANTS, cells=meta, bands=BANDS), f, indent=1)
    print('wrote', out_dir)


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', default='D:/UE5Projects/RTS_Survival/Saved/ImpactDecals/heavy_r2')
    ap.add_argument('--seed', type=int, default=9021)
    ap.add_argument('--workers', type=int, default=8)
    a = ap.parse_args()
    build(a.out, a.seed, a.workers)
