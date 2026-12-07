"""Field_BerlinKanal round 5 (2026-12-07, owner goal): church + graveyard on the ring-block lot (owner picture 1),
a natural hill in the open ground west of the corner-tower block (owner picture 2), new small lanes on the layout's
unbuilt side streets, more decals. Offline part (numpy): terrain + paint patch and the placement data.

    python Source/Tools/FieldMaps/bku_r5_gen.py [round]      # round = critic round tag stored in the data (default 0)

Reads the ORIGINAL round-4 rasters from terrain/pre_r5/ (copied there on the first run), writes the patched rasters over
terrain/BKU_*.raw (the files the layout points at, so bku_map_build.step_reimport_terrain and ground_z see them) and
writes Saved/FieldMaps/BerlinKanal/r5/BKU_r5.json for bku_r5.py (in-editor). Always rebuilt from pre_r5, never stacked.

World cm, +X north, +Y east. File grid G[j, i]: i = (x + 44100) / 100, j = (y + 44100) / 100 (wismut_map_build.ground_z).
"""
import json
import math
import os
import shutil
import sys

import numpy as np
from PIL import Image

SAVED = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/BerlinKanal/"
TERRAIN = SAVED + "terrain/"
PRE = TERRAIN + "pre_r5/"
OUT = SAVED + "r5/"
V = 883
CORNER = -44100.0
Q = 100.0
LAYERS = ("BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud")

X = CORNER + Q * np.arange(V)[None, :] * np.ones((V, 1))      # G[j, i] -> x
Y = CORNER + Q * np.arange(V)[:, None] * np.ones((1, V))      # G[j, i] -> y

# ------------------------------------------------------------------------------------------------ church site
# blk_36 (rubble plateau, 2.2 m) + blk_37 (scrub lot ringed by half-houses) + the street between them.
SITE = (12080.0, 16920.0, -13570.0, -5350.0)          # x0, x1, y0, y1: everything inside is cleared
WALL = (12260.0, 16760.0, -13420.0, -5520.0)          # churchyard wall rectangle
PAD_Z = 35.0                                          # churchyard level (cm), a step above the streets
CHURCH_SCALE = 0.85
NAVE_AT = (15420.0, -9180.0)                          # nave pivot; yaw 0 = long axis along +Y, apse east
TOWER_AT = (NAVE_AT[0], NAVE_AT[1] - 3000.0 * CHURCH_SCALE)   # tower west, door north (kit convention)
# ------------------------------------------------------------------------------------------------ hill
GY_CRATERS = [(13050.0, -11500.0, 280.0), (13550.0, -7300.0, 330.0)]   # (x, y, radius cm)
HILL_C = (27050.0, -2550.0)
HILL_CREST = (26000.0, -3400.0)                      # scarp crest; the tail runs along HILL_DIR
HILL_DIR = (0.8, 0.6)
HILL_H = 1000.0                                       # 10 m: a 6.5 m mound vanished from the 50 m game camera
HILL_CRATERS = [(26600.0, -2650.0, 420.0, 145.0), (25300.0, -2900.0, 230.0, 110.0), (28300.0, -1100.0, 160.0, 95.0)]
HILL_KEEP = [  # protected rectangles (x0, x1, y0, y1): blocks and their plateaus, plus margin
    (29300.0, 34500.0, -9200.0, -5200.0),     # blk_52
    (30200.0, 33600.0, -4050.0, -750.0),      # blk_53 (rock: tall corner tower)
    (23700.0, 28500.0, 250.0, 4600.0),        # blk_44 (front corner tower, picture 2)
    (17500.0, 23050.0, -9500.0, -4900.0),     # blk_42
    (29200.0, 34600.0, 450.0, 4400.0),        # blk_54
]


def lp(*a):
    print(*a)
    sys.stdout.flush()


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def noise(seed, wl_cells):
    rng = np.random.default_rng(seed)
    n = max(2, int(math.ceil(V / wl_cells)) + 3)
    small = rng.random((n, n)).astype(np.float32)
    img = Image.fromarray(small, mode="F").resize((int(n * wl_cells), int(n * wl_cells)), Image.BICUBIC)
    big = np.asarray(img, dtype=np.float64)[:V, :V]
    big = (big - big.mean()) / (big.std() + 1e-9)
    return np.clip(big / 2.2, -1.0, 1.0)


def fbm(seed, wl, octaves=4):
    total, amp, norm = 0.0, 1.0, 0.0
    for k in range(octaves):
        total = total + amp * noise(seed + 17 * k, max(2.0, wl / (2 ** k)))
        norm += amp
        amp *= 0.5
    return total / norm


def box_blur(a, r):
    if r < 1:
        return a
    k = 2 * r + 1
    p = np.pad(a, r, mode="edge")
    c = p.cumsum(0)
    c = np.vstack([np.zeros((1, c.shape[1])), c])
    a1 = (c[k:] - c[:-k]) / k
    c = a1.cumsum(1)
    c = np.hstack([np.zeros((c.shape[0], 1)), c])
    return (c[:, k:] - c[:, :-k]) / k


def soft(m, r):
    return box_blur(box_blur(m.astype(np.float64), r), r)


def rect_mask(x0, x1, y0, y1):
    return (X >= x0) & (X <= x1) & (Y >= y0) & (Y <= y1)


def rect_dist(x0, x1, y0, y1):
    """distance (cm) outside the rectangle, 0 inside."""
    dx = np.maximum(np.maximum(x0 - X, X - x1), 0.0)
    dy = np.maximum(np.maximum(y0 - Y, Y - y1), 0.0)
    return np.hypot(dx, dy)


def slope_deg(Z):
    gy, gx = np.gradient(Z, Q)
    return np.degrees(np.arctan(np.hypot(gx, gy)))


def dist_polyline(pts):
    pts = np.asarray(pts, float)
    d = np.full((V, V), 1e9)
    for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
        dx, dy = bx - ax, by - ay
        l2 = dx * dx + dy * dy or 1.0
        t = np.clip(((X - ax) * dx + (Y - ay) * dy) / l2, 0.0, 1.0)
        d = np.minimum(d, np.hypot(X - (ax + t * dx), Y - (ay + t * dy)))
    return d


def load():
    os.makedirs(PRE, exist_ok=True)
    for name in ["BKU_height.raw"] + ["BKU_layer_%s.raw" % n for n in LAYERS]:
        if not os.path.exists(PRE + name):
            shutil.copy2(TERRAIN + name, PRE + name)
    Z = (np.fromfile(PRE + "BKU_height.raw", dtype="<u2").reshape(V, V).astype(np.float64) - 32768.0) * 100.0 / 128.0
    Wt = {n: np.fromfile(PRE + "BKU_layer_%s.raw" % n, dtype=np.uint8).reshape(V, V).astype(np.float64) for n in LAYERS}
    return Z, Wt


# ================================================================================================ lanes
# Small streets: the layout's side streets (designed, never built) plus the Kirchgasse to the church. kind: "sett"
# (dark basalt Kopfsteinpflaster lane, 7 m) or "track" (dark churned mud track, 5 m). Points are design polylines;
# bku_r5 resamples them evenly and rounds the corners. Every lane stops at the main road's edge (8 m off its centre).
LANES = [
    ("Kirchgasse", "sett", [(17300.0, -19100.0), (17340.0, -16000.0), (17340.0, -11000.0), (17340.0, -6400.0),
                            (17900.0, -4350.0), (21000.0, -4150.0), (23050.0, -3400.0)]),
    ("SideN", "sett", [(26000.0, -20500.0), (24000.0, -8000.0), (23050.0, -3400.0), (22000.0, 4000.0),
                       (19600.0, 8800.0), (15500.0, 9100.0), (12200.0, 9900.0), (9700.0, 10500.0),
                       (7400.0, 11300.0), (6600.0, 12600.0)]),
    # SideN2 meets the freight line where it runs on the 4 m embankment: it turns along the embankment foot as a
    # service track and crosses at grade past the ramp foot (critique f5: it stopped 10 m short of the track)
    ("SideN2", "track", [(17500.0, -19000.0), (13000.0, -25900.0), (12118.0, -25802.0), (10727.0, -25643.0),
                         (9237.0, -25472.0), (7746.0, -25302.0), (7250.0, -25245.0), (7171.0, -25940.0)]),
    ("QuayN", "track", [(10500.0, -17500.0), (5600.0, -23300.0), (5200.0, -24300.0)]),
    ("SideS", "sett", [(-33900.0, -9000.0), (-22000.0, -8500.0), (-13000.0, -6500.0), (-6500.0, -10000.0),
                       (-2500.0, -20000.0), (-4600.0, -23500.0)]),
    ("SideS2", "sett", [(-13000.0, -6500.0), (-9000.0, -1000.0), (-6600.0, 2600.0)]),
    ("SideS3", "track", [(-9000.0, -1000.0), (-12000.0, 6000.0), (-15500.0, 9000.0), (-15800.0, 14800.0),
                         (-16000.0, 21000.0)]),
]
WIDTH = {"sett": 700.0, "track": 500.0, "path": 300.0}


# ================================================================================================ terrain
def church_pad(Z, Wt, report):
    x0, x1, y0, y1 = SITE
    d = rect_dist(x0 - 150.0, x1 + 150.0, y0 - 150.0, y1 + 150.0)
    w = 1.0 - smoothstep(0.0, 700.0, d)               # 7 m blend out into the streets / neighbours
    micro = 6.0 * fbm(501, 30, 3)
    target = PAD_Z + micro
    before = Z.copy()
    Z[:] = Z * (1.0 - w) + target * w
    report["church_pad"] = {"cells": int((w > 0.01).sum()), "max_change_cm": round(float(np.abs(Z - before).max()), 1)}
    # shell craters in the graveyard rows (dents with a low rim)
    for (px, py, rad) in GY_CRATERS:
        dd = np.hypot(X - px, Y - py) / rad
        Z[:] += -80.0 * (1.0 - smoothstep(0.0, 1.0, dd)) + 18.0 * np.exp(-((dd - 1.1) / 0.25) ** 2)
    # paint: graveyard grass with ash drifted 2-4 m in along the walls, mud trodden 3-5 m out of every gate, a
    # flagstone/rubble nave floor, a rubble ring at the church walls and 2.8 m gravel walks
    inside = soft(rect_mask(*WALL), 2)
    n1 = fbm(511, 40, 4)
    n2 = fbm(512, 12, 3)
    n3 = fbm(513, 18, 3)
    wx0, wx1, wy0, wy1 = WALL
    d_wall = np.minimum(np.minimum(X - wx0, wx1 - X), np.minimum(Y - wy0, wy1 - Y))
    drift = (1.0 - smoothstep(150.0, 330.0 + 220.0 * n3, d_wall)) * inside     # 2-4 m ash drift on all four walls
    hx = 1080 * CHURCH_SCALE
    nave = rect_mask(NAVE_AT[0] - hx - 400, NAVE_AT[0] + hx + 400,
                     TOWER_AT[1] - 1155 * CHURCH_SCALE - 400, NAVE_AT[1] + 3604 * CHURCH_SCALE + 400)
    floor = soft(rect_mask(NAVE_AT[0] - hx + 100, NAVE_AT[0] + hx - 100,
                           TOWER_AT[1] - 1155 * CHURCH_SCALE + 100, NAVE_AT[1] + 3604 * CHURCH_SCALE - 100), 1)
    ring = soft(nave, 4) * (1.0 - floor)
    path_w = np.zeros((V, V))
    for pts, half in church_paths():
        path_w = np.maximum(path_w, 1.0 - smoothstep(half * 0.8, half * 1.08, dist_polyline(pts) + 25.0 * (n2 - 0.5)))
    path_w *= inside
    walk_x = NAVE_AT[0] - hx - 260.0
    gates = [(wx1, TOWER_AT[1]), (wx0, -9180.0), (walk_x, wy0), (walk_x, wy1)]
    spill = np.zeros((V, V))
    for gx, gy in gates:
        spill = np.maximum(spill, 1.0 - smoothstep(200.0, 520.0 + 160.0 * n3, np.hypot(X - gx, Y - gy)))
    new = {n: np.zeros((V, V)) for n in LAYERS}
    new["BerlinScrub"] = np.clip(0.45 + 0.5 * n1, 0, 1)
    new["BerlinMud"] = np.clip(0.2 - 0.3 * n1 + 0.35 * smoothstep(0.55, 0.8, n2), 0, 1)
    new["BerlinAsh"] = np.clip(0.15 + 0.2 * n2, 0, 1)
    tot = sum(new.values()) + 1e-6
    for n in LAYERS:
        new[n] = new[n] / tot

    def over(w, mix):
        for n in LAYERS:
            new[n] = new[n] * (1 - w) + mix.get(n, 0.0) * w

    over(drift * 0.85, {"BerlinAsh": 0.75, "BerlinRubble": 0.15, "BerlinScrub": 0.1})
    over(floor, {"BerlinCobble": 0.45, "BerlinRubble": 0.3, "BerlinAsh": 0.25})
    over(ring, {"BerlinRubble": 0.85, "BerlinAsh": 0.15})
    over(path_w, {"BerlinCobble": 0.8, "BerlinAsh": 0.2})
    for (px, py, rad) in GY_CRATERS:
        dd = np.hypot(X - px, Y - py) / rad
        over(np.clip(1.2 - dd, 0, 1), {"BerlinMud": 0.6, "BerlinRubble": 0.3, "BerlinAsh": 0.1})
        over(np.exp(-((dd - 1.15) / 0.22) ** 2) * 0.9, {"BerlinMud": 0.85, "BerlinRubble": 0.15})   # dark rim
    over(spill * inside * 0.75, {"BerlinMud": 0.7, "BerlinAsh": 0.3})             # trodden mud inside the gates
    # the yard paint leaks 1-3 m past the walls in noisy tongues (no pasted rectangle edge)
    leak = (1.0 - smoothstep(0.0, 80.0 + 220.0 * fbm(514, 9, 3), rect_dist(*WALL))) * (X <= wx1)   # not onto the street (north)
    blend(Wt, new, np.maximum(inside, leak * 0.7))
    # mud trodden out of the gates onto the street (outside the wall)
    out = {n: np.zeros((V, V)) for n in LAYERS}
    out["BerlinMud"][:] = 0.7
    out["BerlinAsh"][:] = 0.3
    blend(Wt, out, spill * (1.0 - inside) * 0.95)


def church_paths():
    """gravel/cobble walks inside the churchyard: west gate -> tower door, north gate -> tower door, a walk along the
    south side of the nave to the east gate, and the south gate up to it."""
    tx, ty = TOWER_AT
    door = (tx + 760.0 * CHURCH_SCALE + 250.0, ty)
    x0, x1, y0, y1 = WALL
    walk_x = NAVE_AT[0] - 1080.0 * CHURCH_SCALE - 260.0
    return [
        ([(x1, ty), door], 170.0),
        ([(walk_x, y0), (walk_x, y1)], 150.0),
        ([(x0, -9180.0), (walk_x, -9180.0)], 140.0),
    ]


def hill(Z, Wt, report):
    """A lopsided rubble hill (Truemmerberg-style): crest near the south-west end with a ~30 deg scarp facing the
    back road (side_n), a long 1:6 tail running north-east, a second 3 m knoll on the tail, a lobed outline,
    gullies on the scarp and three shell craters dug into it (1-1.5 m deep, 3-9 m across)."""
    cx, cy = HILL_CREST
    dx_, dy_ = HILL_DIR
    wx = 380.0 * fbm(601, 26, 3)
    wy = 380.0 * fbm(602, 26, 3)
    px, py = X + wx - cx, Y + wy - cy
    u = px * dx_ + py * dy_                     # along the hill: < 0 scarp side, > 0 tail
    v = -px * dy_ + py * dx_                    # across
    theta = np.arctan2(v, u)
    lobes = 1.0 + 0.16 * np.sin(3.0 * theta + 0.7) + 0.1 * np.sin(5.0 * theta + 2.1) + 0.12 * fbm(607, 30, 2)
    f_u = np.where(u < 0, 1.0 - smoothstep(0.0, 1750.0 * lobes, -u),
                   (1.0 - smoothstep(0.0, 4100.0 * lobes, u)) ** 1.15)
    rv = 2300.0 * lobes * (1.0 - 0.35 * np.clip(u / 4100.0, 0.0, 1.0))
    g_v = 1.0 - smoothstep(0.0, rv, np.abs(v))
    body = f_u * g_v
    # second knoll on the tail (3 m), slightly off-axis
    kx, ky = cx + dx_ * 2300.0 - dy_ * 700.0, cy + dy_ * 2300.0 + dx_ * 700.0
    kd = np.hypot(X + wx - kx, Y + wy - ky) / 1050.0
    knoll = 300.0 * (1.0 - smoothstep(0.0, 1.0, kd)) ** 1.3
    hgt = np.maximum(HILL_H * body, knoll * smoothstep(0.02, 0.25, body + 0.3 * (1.0 - kd)))
    # gullies cut into the scarp only
    gully_n = np.abs(np.sin(v / 260.0 + 2.0 * fbm(603, 18, 3)))
    gully = (1.0 - smoothstep(0.0, 0.25, gully_n)) * smoothstep(-300.0, -700.0, u) * smoothstep(0.15, 0.5, body)
    gully *= (1.0 - smoothstep(0.85, 1.0, body))
    hgt -= 55.0 * gully * (0.5 + 0.5 * fbm(604, 10, 2))
    # rubble micro-relief (lumps of buried masonry), stronger on the crown
    hgt += 30.0 * (fbm(606, 9, 4) - 0.5) * smoothstep(0.05, 0.4, body) + 18.0 * (fbm(608, 22, 3) - 0.5) * body
    craters = []
    for (qx, qy, rad, dep) in HILL_CRATERS:
        dd = np.hypot(X - qx, Y - qy) / rad
        hgt += -dep * (1.0 - smoothstep(0.0, 1.0, dd) ** 0.8) + 0.33 * dep * np.exp(-((dd - 1.12) / 0.26) ** 2)
        craters.append((qx, qy, rad))
    hgt = np.maximum(hgt, 0.0)
    # protected neighbours: fade to nothing 2 m before each block, and keep side_n flat
    keep = np.ones((V, V))
    for rr in HILL_KEEP:
        keep = np.minimum(keep, smoothstep(200.0, 900.0, rect_dist(*rr)))
    road = [(26000.0, -20500.0), (24000.0, -8000.0), (23050.0, -3400.0), (22000.0, 4000.0)]
    keep = np.minimum(keep, smoothstep(600.0, 1300.0, dist_polyline(road)))
    hgt *= keep
    # slope limit: soften cells steeper than 31 deg (a few passes of local smoothing where steep)
    for _ in range(6):
        s = slope_deg(hgt)
        steep = smoothstep(36.0, 41.0, s)          # rubble rests at 35-40 degrees: keep the scarp crisp
        hgt = hgt * (1 - steep) + box_blur(hgt, 2) * steep
    before = Z.copy()
    Z[:] = Z + hgt
    s = slope_deg(Z)
    m = hgt > 5.0
    report["hill"] = {"peak_cm": round(float(hgt.max()), 1), "cells": int(m.sum()),
                      "slope_p50": round(float(np.percentile(s[m], 50)), 1),
                      "slope_p95": round(float(np.percentile(s[m], 95)), 1),
                      "slope_max": round(float(s[m].max()), 1),
                      "peak_at": [float(X[np.unravel_index(hgt.argmax(), hgt.shape)]),
                                  float(Y[np.unravel_index(hgt.argmax(), hgt.shape)])]}
    # paint by slope and exposure, feathered edge with noise (no rings): dark earth + brick on the scarp, dry
    # scrub on the crown and knoll, ash and scrub patches on the lee tail, mud in gullies and crater floors
    n1 = fbm(611, 22, 4)
    n2 = fbm(612, 7, 3)
    n3 = fbm(613, 14, 3)
    # r5 critique 2: the dark earth traced the whole outline (every low rim is steep). Dark earth + brick now stay on
    # the road-facing scarp (u < 0, the ~12 m face); the flanks and the lee carry scrub and fade into ash, and the
    # paint feathers over a wider band so no edge line reads from the game camera
    infl = smoothstep(0.0, 1.0, (hgt - 4.0 + 60.0 * (n3 - 0.5)) / 160.0)
    sl = s
    scarp = smoothstep(150.0, -450.0, u) * smoothstep(0.12, 0.35, body)
    steep = smoothstep(14.0, 24.0, sl) * scarp
    crown = smoothstep(0.55, 0.8, hgt / HILL_H) * (1.0 - steep)
    lee = smoothstep(200.0, 1400.0, u) * (1.0 - steep)
    new = {n: np.zeros((V, V)) for n in LAYERS}
    new["BerlinMud"] = 0.6 * steep + 0.9 * gully + 0.1 * smoothstep(0.65, 0.85, n2)
    new["BerlinRubble"] = 0.5 * steep * (0.7 + 0.6 * n2) + 0.15 * smoothstep(0.66, 0.86, n1) * scarp
    # a Truemmerberg greens over with weeds within a few years: olive scrub + rubble patches set it apart from the
    # flat ash plain (the ash-coloured version vanished from the game camera)
    new["BerlinScrub"] = (0.6 + 0.6 * crown + 0.2 * lee) * (0.7 + 0.5 * n1) * (1.0 - 0.7 * steep)
    new["BerlinRubble"] += 0.25 * smoothstep(0.5, 0.75, n2)
    new["BerlinAsh"] = 0.1 + 0.25 * lee * (1.1 - n1) + 0.5 * (1.0 - infl)
    new["BerlinGlass"] = 0.08 * smoothstep(0.5, 0.8, n2)
    # baked hillshade against Ger_Berlin's sun (from yaw -120 / pitch -48: light towards (-0.335, -0.579, -0.743)).
    # The level's strong sky light flattens real shading from the 50 m game camera, so the paint carries it:
    # slopes facing away from the sun darken to mud/rubble, sun-facing slopes brighten to ash, the crown greens.
    gy_, gx_ = np.gradient(Z, Q)
    nz = 1.0 / np.sqrt(gx_ ** 2 + gy_ ** 2 + 1.0)
    ndl = (-gx_ * 0.335 - gy_ * 0.579 + 0.743) * nz
    rel = np.clip((ndl - 0.743) / 0.35, -1.0, 1.0) * smoothstep(5.0, 60.0, hgt)
    shade = np.clip(-rel, 0.0, 1.0)
    lit = np.clip(rel, 0.0, 1.0)
    new["BerlinMud"] += 1.3 * shade ** 1.1
    new["BerlinRubble"] += 0.6 * shade
    new["BerlinScrub"] += 0.35 * lit
    new["BerlinAsh"] += 0.3 * lit
    new["BerlinScrub"] *= (1.0 - 0.7 * shade)
    report["hill"]["shade_cells"] = int((shade > 0.3).sum())
    for (qx, qy, rad) in craters:
        dd = np.hypot(X - qx, Y - qy) / rad
        rim = np.exp(-((dd - 1.1) / 0.35) ** 2)
        floor_ = 1.0 - smoothstep(0.3, 0.95, dd)
        new["BerlinRubble"] += 0.8 * rim
        new["BerlinMud"] += 1.2 * floor_
        new["BerlinAsh"] += 0.5 * np.exp(-((dd - 1.6) / 0.5) ** 2)       # ejecta ash beyond the rim
    for n in LAYERS:
        new[n] = np.clip(new[n], 0.0, None)
    tot = sum(new.values()) + 1e-6
    for n in LAYERS:
        new[n] = new[n] / tot
    blend(Wt, new, infl)
    return hgt, craters


def blend(Wt, new, w):
    for n in LAYERS:
        Wt[n] = Wt[n] * (1.0 - w) + new[n] * 255.0 * w


def normalize(Wt):
    tot = sum(Wt.values())
    tot = np.where(tot <= 0, 1.0, tot)
    out = {n: np.round(Wt[n] / tot * 255.0) for n in LAYERS}
    # fix rounding so every vertex sums to exactly 255 (put the remainder on the largest layer)
    s = sum(out.values())
    big = np.argmax(np.stack([out[n] for n in LAYERS]), axis=0)
    for k, n in enumerate(LAYERS):
        out[n] = out[n] + (255 - s) * (big == k)
    return {n: np.clip(out[n], 0, 255).astype(np.uint8) for n in LAYERS}


def lane_beds(Z, Wt):
    """Under each lane: a 25 cm-smoothed bed (no ruts or crater lips across the carriageway), and ash/mud paint on
    the verge so the lanes' ragged edges dither into darker trodden ground instead of white ash."""
    infl_total = np.zeros((V, V))
    for name, kind, pts in LANES:
        half = WIDTH[kind] / 2.0
        d = dist_polyline(pts)
        bed = (1.0 - smoothstep(half + 50.0, half + 250.0, d)) * smoothstep(-60.0, -30.0, Z - box_blur(Z, 6))
        sm = box_blur(Z, 3)
        Z[:] = Z * (1 - bed * 0.6) + sm * bed * 0.6
        verge = (1.0 - smoothstep(half, half + 300.0, d)) * smoothstep(half * 0.5, half + 50.0, d)
        infl_total = np.maximum(infl_total, verge * (0.55 if kind != "path" else 0.35))
    n = fbm(701, 9, 3)
    new = {k: np.zeros((V, V)) for k in LAYERS}
    new["BerlinMud"] = np.clip(0.55 + 0.4 * n, 0, 1)
    new["BerlinAsh"] = np.clip(0.45 - 0.4 * n, 0, 1)
    tot = sum(new.values()) + 1e-6
    for k in LAYERS:
        new[k] = new[k] / tot
    blend(Wt, new, infl_total)


def write(Z, Wt):
    h = np.clip(np.round(32768.0 + Z * 128.0 / 100.0), 0, 65535).astype("<u2")
    h.tofile(TERRAIN + "BKU_height.raw")
    for n, a in normalize(Wt).items():
        a.tofile(TERRAIN + "BKU_layer_%s.raw" % n)


def preview(Z0, Z):
    d = Z - Z0
    i0, i1 = int((8000 - CORNER) / Q), int((36000 - CORNER) / Q)
    j0, j1 = int((-16000 - CORNER) / Q), int((6000 - CORNER) / Q)
    crop = Z[j0:j1, i0:i1]
    gy, gx = np.gradient(crop, Q)
    shade = np.clip(0.55 + 2.2 * (-gx * 0.6 - gy * 0.4), 0, 1)
    dd = d[j0:j1, i0:i1]
    rgb = np.dstack([shade, shade, shade])
    rgb[..., 0] += np.clip(dd / 400.0, 0, 0.5)
    rgb[..., 2] += np.clip(-dd / 400.0, 0, 0.5)
    img = Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)).transpose(Image.Transpose.ROTATE_90)
    img = img.resize((img.width * 2, img.height * 2))
    img.save(OUT + "terrain_preview.png")


# The freight-line embankment used to stop dead west of the SideN2 end: 4 m of crest dropping in 10 m, with rail
# piece 28 hanging over the cliff and 29 half buried in it (seen in critique r5-3). A fill wedge now carries the
# crest down at ~7.7 degrees over rail pieces 29-31 (bku_r5.rail_ramp pitches them onto it). Fill only, never cut.
RAMP_P0 = (12521.0, -27559.0)            # pivot (start) of rail piece 28, the last flat piece on the crest
RAMP_DIR = (-0.99352, 0.11363)           # piece 28 pivot -> piece 32 pivot
RAMP_S0 = 980.0                          # piece 28 stays flat: the old crest runs on to s~550 (round f4: a curve
RAMP_LEN = 4921.0                        # starting at s=0 buried its middle); smooth curve over pieces 29-32
RAMP_H = 398.0                           # crest height
RAMP_CREST = 470.0                       # crest half width: the track mesh's ballast reaches 375-400 cm off centre


# ground height at each rail piece pivot (the smoothstep sampled there). The pieces are rigid 9.8 m chords, so the
# ground under the track is piecewise linear between pivots: on a smooth curve the chords dipped 14 cm into the convex
# top (buried ties) and floated over the concave foot (critique f5).
RAMP_KNOTS = [(0.0, 398.0), (986.0, 398.0), (1971.0, 335.0), (2956.0, 198.0), (3941.0, 62.0), (4926.0, 1.0)]


def ramp_profile(s):
    return np.interp(s, [k[0] for k in RAMP_KNOTS], [k[1] for k in RAMP_KNOTS])


def rail_ramp(Z, report):
    """fill only: (1) the embankment end ramp along a smoothstep profile, (2) the whole freight-line crest widened to
    4.7 m each side of the track centre, so the track mesh's ballast shoulders sit on ground instead of overhanging
    the side slope as a raised strip with a shadow line (critique r5 final)."""
    before = Z.copy()
    px, py = X - RAMP_P0[0], Y - RAMP_P0[1]
    s = px * RAMP_DIR[0] + py * RAMP_DIR[1]
    d = np.abs(-px * RAMP_DIR[1] + py * RAMP_DIR[0])
    h = ramp_profile(s) - np.maximum(d - RAMP_CREST, 0.0) / 1.6
    h = np.where((s > -500.0) & (s < RAMP_LEN + 200.0), h, -1e9)
    Z[:] = np.maximum(Z, h)
    lay = json.load(open(TERRAIN + "BKU_layout.json"))
    rail = np.asarray(next(p for p in lay["paths"] if p["id"] == "freight_line")["points"], float)
    seg = np.hypot(*(rail[1:] - rail[:-1]).T)
    cs = np.concatenate([[0.0], np.cumsum(seg)])
    n = int(cs[-1] / 100.0) + 1
    sx = np.interp(np.linspace(0, cs[-1], n), cs, rail[:, 0])
    sy = np.interp(np.linspace(0, cs[-1], n), cs, rail[:, 1])
    fill = np.full((V, V), -1e9)
    dist = np.full((V, V), 1e9)                      # nearest rail sample wins: on the ramp a sample must not lift
    R = 12                                           # the ground over the lower track further along (round f3)
    for x, y in zip(sx, sy):
        i, j = int(round((x - CORNER) / Q)), int(round((y - CORNER) / Q))
        if not (R <= i < V - R and R <= j < V - R):
            continue
        zc = Z[j, i]
        raised = zc >= Z[j - R:j + R + 1, i - R:i + R + 1].min() + 80.0
        win = (slice(j - R, j + R + 1), slice(i - R, i + R + 1))
        sub = np.hypot(X[win] - x, Y[win] - y)
        near = sub < dist[win]
        dist[win] = np.where(near, sub, dist[win])
        val = (zc - np.maximum(sub - RAMP_CREST, 0.0) / 1.6 - 3.0) if raised else np.full_like(sub, -1e9)
        fill[win] = np.where(near, val, fill[win])
    Z[:] = np.maximum(Z, fill)
    report["rail_ramp"] = {"cells": int((Z > before + 1).sum()), "max_fill_cm": round(float((Z - before).max()), 1)}


def main():
    os.makedirs(OUT, exist_ok=True)
    Z, Wt = load()
    Z0 = Z.copy()
    report = {}
    church_pad(Z, Wt, report)
    hgt, craters = hill(Z, Wt, report)
    lane_beds(Z, Wt)
    rail_ramp(Z, report)
    write(Z, Wt)
    preview(Z0, Z)
    data = {
        "site": SITE, "wall": WALL, "pad_z": PAD_Z, "church_scale": CHURCH_SCALE, "nave_at": NAVE_AT,
        "tower_at": TOWER_AT, "church_paths": church_paths(),
        "hill": {"centre": HILL_C, "craters": craters, "report": report["hill"]},
        "lanes": [{"name": n, "kind": k, "width": WIDTH[k], "points": p} for n, k, p in LANES],
        "report": report,
        "rail_ramp": {"p0": RAMP_P0, "dir": RAMP_DIR, "len": RAMP_LEN, "s0": RAMP_S0, "h": RAMP_H, "knots": RAMP_KNOTS},
    }
    import bku_r5_place
    bku_r5_place.build(Z, data, craters, Z0)
    json.dump(data, open(OUT + "BKU_r5.json", "w"), indent=1)
    lp(json.dumps(report, indent=1))
    lp("actors %d, decals %d, lanes %d" % (len(data["actors"]), len(data["decals"]), len(data["lanes"])))
    lp("\n".join(data["place_log"]))
    for r in data["lane_report"]:
        lp(json.dumps(r))


if __name__ == "__main__":
    main()
