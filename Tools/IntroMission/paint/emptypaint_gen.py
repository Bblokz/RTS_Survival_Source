"""Ger_IntroMission: blend more ground into the parts of the landscape that are still bare Sand (2026-12-22).

User: "the landscape on the intro map needs better shading at some places it still uses almost only the default sand".

Offline planner (numpy, no Unreal). Reads a fresh full-grid export (ExportLandscapeRegion 105,75,825,585) and
actors.json (class, label, x, y, z, ox, oy, ex, ey, folder) from IN; writes strokes.json + plan_before/after.png there.
    python emptypaint_gen.py <IN folder>
Strokes are 1 m scan-line runs for ALandscapeProxy::EditorApplySpline (applied by emptypaint_apply.py); raw weight
imports broke this landscape on 2026-11-19. Only cells that are pure Sand change. The patch threshold follows the
local share of non-sand, so already varied ground gets nothing and bare fields get about TARGET. Patches gather at
craters, dead trees, wrecks, slopes and hollows.
"""
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paint_gen import ALBEDO, LAYERS, box_mean, dilate, fbm  # noqa: E402

I0, J0, SX, SY = 105, 75, 721, 511
OX, OY = -51600.0, -32701.0
TARGET = 0.45               # wanted share of non-sand per game-camera window
WINDOW = 20                 # half size in metres
RIM = 7
ORDER = ['DesertGravel', 'DesertRockDark']        # Weedy (grey mud) read as blotches on the red sand: not used


def erode(mask, r):
    return ~dilate(~mask, r)


def cell(x, y):
    return (x - OX) / 100.0 - I0, (y - OY) / 100.0 - J0


def drop_small(mask, cells):
    """Removes 4-connected islands smaller than `cells`."""
    from scipy.ndimage import label
    ids, _ = label(mask)
    return mask & (np.bincount(ids.ravel())[ids] >= cells)


def blob(points, sigma):
    """Sum of soft bumps (peak 1) at world points."""
    out = np.zeros((SY, SX))
    yy, xx = np.mgrid[0:SY, 0:SX]
    for x, y in points:
        i, j = cell(x, y)
        if -20 < i < SX + 20 and -20 < j < SY + 20:
            out = np.maximum(out, np.exp(-((xx - i) ** 2 + (yy - j) ** 2) / (2.0 * sigma ** 2)))
    return out


def load(folder):
    w = {n: np.fromfile(folder + 'now_%s.r8' % n, np.uint8).reshape(SY, SX) for n in LAYERS}
    z = (np.fromfile(folder + 'now_height.r16', '<u2').reshape(SY, SX).astype(float) - 32768.0) * 100.0 / 128.0
    return w, z, json.load(open(folder + 'actors.json'))


def allowed_cells(w, actors):
    has_ground = sum(w[n].astype(int) for n in LAYERS) > 100
    has_ground = np.pad(has_ground, 1)[1:-1, 1:-1]
    inner = erode(has_ground, RIM)
    inner[:RIM] = inner[-RIM:] = False
    inner[:, :RIM] = inner[:, -RIM:] = False
    pure = w['Sand'] >= 230
    for n in LAYERS[1:]:
        pure &= w[n] <= 25
    scorch = (w['ScorchConcrete'] > 25) | (w['ScorchSandyStone'] > 25)
    ok = pure & inner & ~dilate(scorch, 3)
    for a in actors:                                    # concrete slabs, houses, water
        cls, label = a[0], a[1]
        pad = 200.0 if ('Airport_Ground' in cls or 'SandedHouse' in cls or 'Pond' in label or 'Water' in label) else None
        if pad is not None and a[7] < 6000 and a[8] < 6000:
            i0, j0 = cell(a[5] - a[7] - pad, a[6] - a[8] - pad)
            i1, j1 = cell(a[5] + a[7] + pad, a[6] + a[8] + pad)
            ok[max(0, int(j0)):max(0, int(j1) + 1), max(0, int(i0)):max(0, int(i1) + 1)] = False
    i0, j0 = cell(-21390, 4880)                         # component that draws wrong textures (11-14 note)
    ok[int(j0) - 1:int(j0) + 17, int(i0) - 1:int(i0) + 17] = False
    return ok, pure, inner


def plan(w, z, actors):
    ok, pure, inner = allowed_cells(w, actors)
    shape = z.shape
    gy, gx = np.gradient(z, 100.0)
    slope = np.degrees(np.arctan(np.hypot(gx, gy)))
    hollow = np.clip((box_mean(z, 10) - z) / 60.0, 0, 1)

    def pts(*keys):
        return [(a[2], a[3]) for a in actors if any(k.lower() in (a[0] + a[1]).lower() for k in keys)]
    crater = blob(pts('crater'), 5.0)
    trees = blob(pts('DeadTree', 'DeadWillow'), 5.0)
    junk = blob(pts('wreck', 'pole', 'DesertRock', 'barrel'), 3.5)

    score = (1.00 * fbm(shape, [40, 19, 9, 4], 911, warp=18)
             + 0.12 * fbm(shape, [5, 2], 912)
             + 0.16 * crater + 0.12 * trees + 0.10 * junk
             + 0.20 * np.clip(slope / 30.0, 0, 1) + 0.10 * hollow)
    # local threshold: lower it until the window around each cell holds TARGET non-sand
    varied = (1.0 - w['Sand'] / 255.0) * inner          # faint tints count for what they show
    area = np.maximum(box_mean(inner.astype(float), WINDOW), 0.05)
    thr = np.full(shape, np.quantile(score[ok], 0.6))
    for _ in range(40):
        m = ok & (score > thr)
        share = box_mean(np.maximum(m, varied), WINDOW) / area
        thr -= 0.05 * box_mean(np.clip(TARGET - share, -0.5, 0.5), 5)
    patch = ok & (score > thr)
    patch = drop_small(dilate(erode(patch, 1), 1) & ok, 30)     # drifts, not specks

    # which ground: gravel is the body; pebbles as cores, slope and rock feet
    n_peb = fbm(shape, [22, 9, 4], 921, warp=8) + 0.25 * np.clip(slope / 30.0, 0, 1) + 0.08 * junk
    core = erode(patch, 2)
    peb = core & (n_peb > np.quantile(n_peb[patch], 0.74))
    peb = drop_small(dilate(erode(peb, 1), 1) & patch, 14)
    return {'DesertGravel': patch & ~peb, 'DesertRockDark': peb}, pure, inner


def strokes_for(masks):
    out = []
    for name in ORDER:
        m = masks[name].astype(np.int8)
        for r in range(SY):
            d = np.diff(np.concatenate([[0], m[r], [0]]))
            for c0, c1 in zip(np.where(d == 1)[0], np.where(d == -1)[0] - 1):
                out.append([name, OY + (J0 + r) * 100.0, OX + (I0 + int(c0)) * 100.0 - 40.0,
                            OX + (I0 + int(c1)) * 100.0 + 40.0])
    return out


def picture(w, z, path):
    from PIL import Image
    img = sum(w[n][..., None].astype(float) / 255.0 * np.array(ALBEDO[n]) for n in LAYERS)
    gy, gx = np.gradient(z, 100.0)
    img = img * np.clip(1 - 0.8 * gx - 0.5 * gy, 0.5, 1.4)[..., None]
    Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).resize((SX * 2, SY * 2)).save(path)


def windows_below(nonsand, inner, limit):
    """Share of game-camera windows (56 x 32 m, fully on the inner ground) with less than `limit` non-sand."""
    n = bad = 0
    for r in range(0, SY - 32, 8):
        for c in range(0, SX - 56, 8):
            if inner[r:r + 32, c:c + 56].mean() > 0.95:
                n += 1
                bad += nonsand[r:r + 32, c:c + 56].mean() < limit
    return bad, n


def main():
    folder = sys.argv[1].rstrip('/\\') + '/'
    w, z, actors = load(folder)
    masks, pure, inner = plan(w, z, actors)
    after = {n: w[n].copy() for n in LAYERS}
    for name, m in masks.items():
        for n in LAYERS:
            after[n][m] = 255 if n == name else 0
    strokes = strokes_for(masks)
    json.dump({'strokes': strokes}, open(folder + 'strokes.json', 'w'))
    np.savez_compressed(folder + 'plan_masks.npz', **masks)
    picture(w, z, folder + 'plan_before.png')
    picture(after, z, folder + 'plan_after.png')
    for tag, x in (('before', w), ('after', after)):
        print(tag, 'windows under 20%% non-sand: %d of %d' % windows_below(x['Sand'] < 128, inner, 0.20))
    slabs = box_mean(allowed_cells(w, actors)[0].astype(float), 16) < 0.05
    print('  (windows centred on protected ground are included; protected share %.2f)' % slabs[inner].mean())
    print('strokes', len(strokes), {k: int(v.sum()) for k, v in masks.items()})


if __name__ == '__main__':
    main()
