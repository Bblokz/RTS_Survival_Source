"""r8 (owner 2026-12-10): canal ramps on SK_Spreeinsel, offline planner for spi_r8_live.py.

Owner ask (two screenshots): "on both sides of the river make ramps on which the players can place units, make the
roads curve around those ramps, parallel to the train tracks" (the canal past the S-Bahn, both banks) and "at the
fork make small ramps, remove the 3 ruins on each side"; the ruins behind the ramps move so the new roads do not clip
them; plus more of the ruin / street decals. Sketch approved: Saved/SkirmishMaps/Spreeinsel/r8/sketch_spot*.jpg.

Everything is defined once in the EAST frame (the spots in the owner's shots) and applied to both halves: the west twin
is the 180 degree turn (x, y) -> (-x, -y), so the map stays an exact point mirror. The map is NOT regenerated (the owner
hand-edits it): this reads the live exports (spi_r8_live.export_regions / dump_actors / dump_instances) and writes
r8/plan.json + r8/regions/<region>_after.* for spi_r8_live.apply_plan.

    python Source/Tools/SkirmishMaps/spi_r8_plan.py
"""
import json
import math
import random
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

sys.path.insert(0, __file__.rsplit("\\", 1)[0].rsplit("/", 1)[0])
import spi_terrain_gen as T  # noqa: E402  (constants only: decal sets, kit dims)

R8 = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Spreeinsel/r8/"
LAYERS = ("BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud")
REGIONS_E = {"r1e": (234, 634, 505, 724), "r2e": (329, 514, 454, 619)}
LOCAL_MI = "/Game/RTS_Survival/Maps/Skirmish/SK_Spreeinsel/MI_SPI_"
ZS = 100.0 / 128.0                        # cm per uint16 step (landscape z scale 100)

ROAD_HALF = 500.0
PAINT_ROAD = (85, 30, 135, 0, 0, 5)       # sampled under the sett lanes
PAINT_GROUND = (194, 0, 0, 0, 0, 61)

# ---- spot 1: the canal past the S-Bahn (east frame: the north-east end, x north, y east) -------------------------------
# ramp: top box x0..x1, y0..y1 (cm), height, slope runs per side (toe distance from the crest)
RAMPS_1 = [
    dict(name="rail_n_bank", top=(-150.0, 2000.0, 26600.0, 29400.0), h=300.0,
         run={"-x": 500.0, "+x": 1200.0, "-y": 500.0, "+y": 500.0}),            # vehicle slope toward the road (+x)
    dict(name="rail_s_bank", top=(-6100.0, -4600.0, 26600.0, 29400.0), h=300.0,
         run={"+x": 500.0, "-x": 1100.0, "-y": 500.0, "+y": 500.0}),            # vehicle slope toward the road (-x)
]
# the canal-bank roads past the level crossings: crossing -> jog beside the tracks -> round the ramp -> map edge
R_ARC = 900.0
LANE_N = "SPI_Lane_ufer_s_0_N"           # (1800, 30500) .. (1800, 23834): east-frame north-bank road
LANE_S = "SPI_Lane_ufer_s_2"             # long canal road; its tail past (-4960, 23898) is the south-bank road
# rigid moves (rect x0, x1, y0, y1 -> offset): actors, instances, decals and the ground patch under them
MOVES_1 = [
    dict(name="tower", rect=(3100.0, 6200.0, 26000.0, 29100.0), d=(1600.0, 0.0)),
    dict(name="edge_plot", rect=(2600.0, 7300.0, 29300.0, 30800.0), d=(1900.0, 0.0)),
    dict(name="crossing_stub", rect=(3250.0, 3800.0, 25350.0, 26500.0), d=(1950.0, -600.0)),
]
# the south block behind the south ramp is squeezed west (linear in x, 0 at x0, full at x1) so its front row clears
# the new road; the next block west of it does not move
WARP_1 = dict(rect=(-16500.0, -7300.0, 25700.0, 30300.0), dx=-1150.0)
DELETE_1 = [(-7700.0, -6000.0, 26000.0, 27500.0)]   # the plot on the south ramp (its west facade stood past the toe)

# ---- spot 2: the fork (east frame: where the canal splits round the island's east end) --------------------------------
DELETE_2 = [  # ruin plots / yards removed (everything in the box: pieces, feet, chunks, decals, garden walls, trees)
    (200.0, 2500.0, 15500.0, 19300.0),       # north bank: the row of three plots
    (-5500.0, -3500.0, 12700.0, 14400.0),    # south bank: the plot by the fork
    (-5000.0, -3300.0, 14300.0, 15800.0),    # south bank: walled garden 01 + its tree
    (-4800.0, -3300.0, 17700.0, 19100.0),    # south bank: the E5 shell
]
# small ramps laid along the canal road: road segment a -> b, top from s0 to s1 along it, the top's inner edge at
# `off` from the road centre (toward the canal), top width w, vehicle run on the road side, side runs elsewhere
RAMPS_2 = [
    dict(name="fork_n", a=(3537.0, 15361.0), b=(2496.0, 18679.0), s=(250.0, 3250.0), off=1400.0, w=1000.0, h=180.0,
         run_road=700.0, run_side=400.0, side=1),
    dict(name="fork_s_long", a=(-5927.0, 14275.0), b=(-5197.0, 17680.0), s=(250.0, 3400.0), off=1400.0, w=900.0,
         h=180.0, run_road=700.0, run_side=400.0, side=-1),
    dict(name="fork_s_small", a=(-6374.0, 12594.0), b=(-5927.0, 14275.0), s=(450.0, 1450.0), off=1500.0, w=900.0,
         h=180.0, run_road=700.0, run_side=400.0, side=-1),
]
KEEP_CLASSES = ("BP_GroundPathSpline", "Resource_", "BP_Capture", "PointLight", "SpotLight")
KEEP_LABELS = ("SPI_Lane_", "SPI_RailPiece_", "SPI_Mesh_Andreaskreuz", "SPI_Res_", "SPI_Cap_", "SPI_Water", "SPI_Quay",
               "SPI_Canal", "SPI_Rail", "SPI_Bridge")


# ======================================================================================================== helpers
def smooth01(t):
    t = np.clip(t, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def arc(c, r, a0, a1, step=300.0):
    n = max(2, int(abs(a1 - a0) * r / step) + 1)
    return [(c[0] + r * math.cos(a), c[1] + r * math.sin(a)) for a in np.linspace(a0, a1, n)]


def line(p, q, step=1500.0):
    L = math.hypot(q[0] - p[0], q[1] - p[1])
    n = max(1, int(math.ceil(L / step)))
    return [(p[0] + (q[0] - p[0]) * k / n, p[1] + (q[1] - p[1]) * k / n) for k in range(n + 1)]


def join(*parts):
    out = []
    for part in parts:
        for p in part:
            if not out or math.hypot(p[0] - out[-1][0], p[1] - out[-1][1]) > 50.0:
                out.append((float(p[0]), float(p[1])))
    return out


def road_n():
    """East-frame north-bank road, map edge -> crossing (the lane's own point order)."""
    x0, xr = 1800.0, 4100.0
    yj = 25450.0                                   # the jog beside the tracks (rail ~24220)
    c1 = (x0 + R_ARC, 24550.0)                     # crossing heading +y turns to +x (north)
    c2 = (xr - R_ARC, yj + R_ARC)                  # heading +x turns to +y (east)
    pts = join(line((xr, 30500.0), (xr, c2[1])),
               arc(c2, R_ARC, 0.0, -math.pi / 2),            # (xr, c2y) -> (c2x, yj)
               line((c2[0], yj), (c1[0], yj)),
               arc(c1, R_ARC, math.pi / 2, math.pi),         # (c1x, yj) -> (x0, 24550)
               line((x0, 24550.0), (x0, 23834.0)))
    return pts


def road_s_tail():
    """East-frame south-bank road tail from the lane point (-4960, 23898) to the map edge."""
    x0, xr = -4990.0, -7900.0
    yj = 25450.0
    c1 = (x0 - R_ARC, 24550.0)
    c2 = (xr + R_ARC, yj + R_ARC)
    return join(line((-4960.0, 23898.0), (x0, 24550.0)),
                arc(c1, R_ARC, 0.0, math.pi / 2),             # (x0, 24550) -> (c1x, yj)
                line((c1[0], yj), (c2[0], yj)),
                arc(c2, R_ARC, -math.pi / 2, -math.pi),       # (c2x, yj) -> (xr, c2y)
                line((xr, c2[1]), (xr, 30500.0)))


def dist_poly(px, py, pts):
    """Distance field from arrays px, py to a polyline."""
    best = np.full(np.shape(px), 1e12)
    for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
        dx, dy = bx - ax, by - ay
        L2 = dx * dx + dy * dy + 1e-9
        t = np.clip(((px - ax) * dx + (py - ay) * dy) / L2, 0.0, 1.0)
        best = np.minimum(best, np.hypot(px - ax - t * dx, py - ay - t * dy))
    return best


def ramp1_frac(X, Y, r):
    x0, x1, y0, y1 = r["top"]
    run = r["run"]
    fx = np.where(X < x0, 1.0 - (x0 - X) / run["-x"], np.where(X > x1, 1.0 - (X - x1) / run["+x"], 1.0))
    fy = np.where(Y < y0, 1.0 - (y0 - Y) / run["-y"], np.where(Y > y1, 1.0 - (Y - y1) / run["+y"], 1.0))
    return np.clip(np.minimum(fx, fy), 0.0, 1.0)


def ramp2_frame(r):
    a, b = np.array(r["a"]), np.array(r["b"])
    t = (b - a) / np.linalg.norm(b - a)
    n = np.array([-t[1], t[0]]) * r["side"]        # toward the canal
    return a, t, n


def ramp2_frac(X, Y, r):
    a, t, n = ramp2_frame(r)
    s = (X - a[0]) * t[0] + (Y - a[1]) * t[1]
    v = (X - a[0]) * n[0] + (Y - a[1]) * n[1]
    s0, s1 = r["s"]
    v0, v1 = r["off"], r["off"] + r["w"]
    fs = np.where(s < s0, 1.0 - (s0 - s) / r["run_side"], np.where(s > s1, 1.0 - (s - s1) / r["run_side"], 1.0))
    fv = np.where(v < v0, 1.0 - (v0 - v) / r["run_road"], np.where(v > v1, 1.0 - (v - v1) / r["run_side"], 1.0))
    return np.clip(np.minimum(fs, fv), 0.0, 1.0)


def ramp2_polys(r):
    a, t, n = ramp2_frame(r)
    s0, s1 = r["s"]
    v0, v1 = r["off"], r["off"] + r["w"]

    def P(s, v):
        q = a + t * s + n * v
        return (float(q[0]), float(q[1]))
    top = [P(s0, v0), P(s1, v0), P(s1, v1), P(s0, v1)]
    rs, rr = r["run_side"], r["run_road"]
    foot = [P(s0 - rs, v0 - rr), P(s1 + rs, v0 - rr), P(s1 + rs, v1 + rs), P(s0 - rs, v1 + rs)]
    return top, foot


def ramp1_polys(r):
    x0, x1, y0, y1 = r["top"]
    run = r["run"]
    top = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    foot = [(x0 - run["-x"], y0 - run["-y"]), (x1 + run["+x"], y0 - run["-y"]), (x1 + run["+x"], y1 + run["+y"]),
            (x0 - run["-x"], y1 + run["+y"])]
    return top, foot


def in_poly(x, y, poly):
    inside = False
    j = len(poly) - 1
    for i in range(len(poly)):
        xi, yi = poly[i]
        xj, yj = poly[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi + 1e-12) + xi:
            inside = not inside
        j = i
    return inside


def in_rect(x, y, r, pad=0.0):
    return r[0] - pad <= x <= r[1] + pad and r[2] - pad <= y <= r[3] + pad


def warp_dx(x, w=WARP_1):
    x0, x1 = w["rect"][0], w["rect"][1]
    return w["dx"] * min(max((x - x0) / (x1 - x0), 0.0), 1.0)


# ======================================================================================================== regions
class Region:
    def __init__(self, name):
        self.name = name
        east = name[:-1] + "e"
        i0, j0, i1, j1 = REGIONS_E[east]
        self.box_e = (i0, j0, i1, j1)
        self.w, self.h = i1 - i0 + 1, j1 - j0 + 1
        self.flip = name.endswith("w")
        self.X = (-40950.0 + 100.0 * (i0 + np.arange(self.w)))[None, :] * np.ones((self.h, 1))
        self.Y = (-40950.0 + 100.0 * (j0 + np.arange(self.h)))[:, None] * np.ones((1, self.w))
        raw = np.fromfile(R8 + "regions/%s_before.r16" % name, dtype="<u2").reshape(self.h, self.w)
        lay = np.stack([np.fromfile(R8 + "regions/%s_before_%s.r8" % (name, n), dtype=np.uint8).reshape(self.h, self.w)
                        for n in LAYERS]).astype(float)
        if self.flip:                                  # bring the west twin into the east frame
            raw, lay = raw[::-1, ::-1], lay[:, ::-1, ::-1]
        self.Z0 = (raw.astype(float) - 32768.0) * ZS
        self.L0 = lay
        self.Z = self.Z0.copy()
        self.L = self.L0.copy()
        self.lock = self.Z0 < -40.0                    # canal bed and quay faces never change
        self.lock = ndimage.binary_dilation(self.lock, iterations=2)

    def contains(self, x, y, pad=300.0):
        return (self.X[0, 0] + pad <= x <= self.X[0, -1] - pad) and (self.Y[0, 0] + pad <= y <= self.Y[-1, 0] - pad)

    def ground(self, x, y, after=True):
        Z = self.Z if after else self.Z0
        fc = (x - self.X[0, 0]) / 100.0
        fr = (y - self.Y[0, 0]) / 100.0
        c = int(min(max(math.floor(fc), 0), self.w - 2))
        r = int(min(max(math.floor(fr), 0), self.h - 2))
        tc, tr = fc - c, fr - r
        return float(Z[r, c] * (1 - tr) * (1 - tc) + Z[r, c + 1] * (1 - tr) * tc + Z[r + 1, c] * tr * (1 - tc) +
                     Z[r + 1, c + 1] * tr * tc)

    def base_level(self):
        """Flat street ground: the median of the cells that are not plateau, canal or ramp."""
        m = (~self.lock) & (np.abs(self.Z0) < 40.0)
        return float(np.median(self.Z0[m]))

    def write(self):
        Z = np.clip(np.round(self.Z / ZS + 32768.0), 0, 65535).astype("<u2")
        L = np.clip(np.round(self.L), 0, 255).astype(np.uint8)
        # renormalise to 255 per vertex (ImportLandscapeRegion writes the layers as-is)
        s = L.astype(int).sum(axis=0)
        bad = s != 255
        if bad.any():
            k = np.argmax(L, axis=0)
            for li in range(len(LAYERS)):
                sel = bad & (k == li)
                L[li][sel] = np.clip(L[li][sel].astype(int) + (255 - s[sel]), 0, 255).astype(np.uint8)
        if self.flip:
            Z, L = Z[::-1, ::-1], L[:, ::-1, ::-1]
        Z.tofile(R8 + "regions/%s_after.r16" % self.name)
        for li, n in enumerate(LAYERS):
            np.ascontiguousarray(L[li]).tofile(R8 + "regions/%s_after_%s.r8" % (self.name, n))


def paint(region, weight, mix):
    w = np.clip(weight, 0.0, 1.0)[None, :, :]
    region.L = region.L * (1.0 - w) + np.asarray(mix, float)[:, None, None] * w


# ======================================================================================================== heights
def heights_spot1(R, noise):
    base = R.base_level()
    X, Y = R.X, R.Y
    changed = np.zeros(R.Z.shape, dtype=bool)
    # 1) rigid moves of the ground under the moved groups (crater rim of the tower, the edge plot's pad)
    for mv in MOVES_1:
        x0, x1, y0, y1 = mv["rect"]
        dx, dy = mv["d"]
        src = (X >= x0) & (X <= x1) & (Y >= y0) & (Y <= y1)
        patch_Z = R.Z.copy()
        patch_L = R.L.copy()
        R.Z = np.where(src & ~R.lock, base, R.Z)
        paint(R, src & ~R.lock, PAINT_GROUND)
        di, dj = int(round(dx / 100.0)), int(round(dy / 100.0))
        dst = np.roll(np.roll(src, dj, axis=0), di, axis=1)
        moved_Z = np.roll(np.roll(patch_Z, dj, axis=0), di, axis=1)
        moved_L = np.roll(np.roll(patch_L, dj, axis=1), di, axis=2)
        put = dst & ~R.lock
        R.Z = np.where(put, moved_Z, R.Z)
        R.L = np.where(put[None], moved_L, R.L)
        changed |= src | dst
    # 2) the south block squeezed west (resample along x)
    x0, x1, y0, y1 = WARP_1["rect"]
    k = 1.0 + WARP_1["dx"] / (x1 - x0)
    band = (Y >= y0) & (Y <= y1) & (X >= x0) & (X <= x1)
    xs = np.where(X <= x0 + k * (x1 - x0), x0 + (X - x0) / k, np.nan)
    fc = (xs - X[0, 0]) / 100.0
    rows = (Y - Y[0, 0]) / 100.0
    valid = band & np.isfinite(fc)
    coords = np.array([np.where(valid, rows, 0.0), np.where(valid, fc, 0.0)])
    warped = ndimage.map_coordinates(R.Z, coords, order=1)
    warpedL = np.stack([ndimage.map_coordinates(R.L[li], coords, order=1) for li in range(len(LAYERS))])
    vac = band & ~np.isfinite(fc)
    R.Z = np.where(valid & ~R.lock, warped, np.where(vac & ~R.lock, base, R.Z))
    R.L = np.where((valid & ~R.lock)[None], warpedL, R.L)
    paint(R, vac & ~R.lock, PAINT_GROUND)
    changed |= band
    # 3) old road strips no longer road, new road flat + sett paint
    old_n = [(1800.0, 24600.0), (1800.0, 30500.0)]
    old_s = [(-4990.0, 24600.0), (-5076.0, 25636.0), (-5192.0, 27373.0), (-5307.0, 29110.0), (-5400.0, 30500.0)]
    for old in (old_n, old_s):
        d = dist_poly(X, Y, old)
        m = (d < ROAD_HALF + 200.0) & ~R.lock
        paint(R, m * 1.0, PAINT_GROUND)
        changed |= m
    for new in (road_n(), road_s_tail()):
        d = dist_poly(X, Y, new)
        m = (d < ROAD_HALF + 150.0) & ~R.lock & (Y > 24450.0)
        blend = smooth01((ROAD_HALF + 450.0 - d) / 300.0) * (Y > 24450.0) * ~R.lock
        R.Z = R.Z * (1.0 - blend) + base * blend
        paint(R, smooth01((ROAD_HALF + 100.0 - d) / 150.0) * (Y > 24450.0) * ~R.lock, PAINT_ROAD)
        changed |= blend > 0
    # 4) ramps (max with the ground) + earth paint
    for r in RAMPS_1:
        f = ramp1_frac(X, Y, r)
        z = base + r["h"] * f + noise * (f > 0.97) * 6.0
        top = f >= 0.999
        R.Z = np.where((f > 0) & ~R.lock, np.maximum(R.Z, z), R.Z)
        slope = (f > 0) & (f < 0.999)
        paint(R, slope * 0.9 * ~R.lock, (95, 30, 0, 0, 0, 130))
        paint(R, top * 0.85 * ~R.lock, (170, 25, 0, 10, 0, 50))
        changed |= f > 0
    return changed


def heights_spot2(R, noise):
    base = R.base_level()
    X, Y = R.X, R.Y
    changed = np.zeros(R.Z.shape, dtype=bool)
    for (x0, x1, y0, y1) in DELETE_2:            # the removed plots' rubble beds go back to street level
        m = (X >= x0) & (X <= x1) & (Y >= y0) & (Y <= y1) & ~R.lock
        w = ndimage.gaussian_filter(m.astype(float), 1.2)
        R.Z = R.Z * (1.0 - w) + base * w
        paint(R, w * 0.8, PAINT_GROUND)
        changed |= w > 0.01
    for r in RAMPS_2:
        f = ramp2_frac(X, Y, r)
        z = base + r["h"] * f + noise * (f > 0.97) * 4.0
        R.Z = np.where((f > 0) & ~R.lock, np.maximum(R.Z, z), R.Z)
        slope = (f > 0) & (f < 0.999)
        paint(R, slope * 0.9 * ~R.lock, (95, 30, 0, 0, 0, 130))
        paint(R, (f >= 0.999) * 0.85 * ~R.lock, (170, 25, 0, 10, 0, 50))
        changed |= f > 0
    return changed


# ======================================================================================================== actors
def load_actors():
    acts = json.load(open(R8 + "actors.json"))
    for a in acts:
        a["ex"], a["ey"] = a["x"] * a["sg"], a["y"] * a["sg"]          # east frame
        b = a["bc"] if max(a["bc"][3], a["bc"][4]) > 1.0 else a["b"]
        a["bx"], a["by"] = b[0] * a["sg"], b[1] * a["sg"]
        a["hx"], a["hy"] = b[3], b[4]
    return acts


def keep(a):
    return a["label"].startswith(KEEP_LABELS) or a["cls"].startswith(KEEP_CLASSES)


def to_world(sg, x, y):
    return sg * x, sg * y


def plan():
    rng = random.Random(808)
    acts = load_actors()
    inst = json.load(open(R8 + "instances.json"))
    regions = {n: Region(n) for n in ("r1e", "r1w", "r2e", "r2w")}
    noise = np.random.default_rng(8).normal(0.0, 1.0, regions["r1e"].Z.shape)
    noise = ndimage.gaussian_filter(noise, 2.0) * 3.0
    noise2 = np.random.default_rng(9).normal(0.0, 1.0, regions["r2e"].Z.shape)
    noise2 = ndimage.gaussian_filter(noise2, 2.0) * 3.0
    changed = {}
    for n, R in regions.items():
        changed[n] = heights_spot1(R, noise) if n.startswith("r1") else heights_spot2(R, noise2)
        # seams: a light blur where the ground changed (never into the locked canal cells)
        band = ndimage.binary_dilation(changed[n], iterations=2) & ~R.lock
        soft = ndimage.gaussian_filter(R.Z, 0.7)
        keep_sharp = np.zeros_like(band)
        for r in (RAMPS_1 if n.startswith("r1") else []):
            keep_sharp |= ramp1_frac(R.X, R.Y, r) >= 0.999
        R.Z = np.where(band & ~keep_sharp, soft, R.Z)

    def region_for(sg, ex, ey):
        for n, R in regions.items():
            if n.endswith("e" if sg > 0 else "w") and R.contains(ex, ey):
                return R
        return None

    ramp_polys = [ramp1_polys(r) for r in RAMPS_1] + [ramp2_polys(r) for r in RAMPS_2]
    on_ramp = lambda x, y: any(in_poly(x, y, foot) for _top, foot in ramp_polys)     # noqa: E731
    on_top = lambda x, y: any(in_poly(x, y, top) for top, _foot in ramp_polys)        # noqa: E731
    new_roads = [road_n(), road_s_tail()]

    def on_new_road(x, y, pad=0.0):
        return min(float(dist_poly(np.array(x), np.array(y), rd)) for rd in new_roads) < ROAD_HALF + pad

    def ramp_zone(x, y):
        """Spot-1 ramp footprints and spot-2 delete boxes / ramps (east frame)."""
        return on_ramp(x, y) or any(in_rect(x, y, b) for b in DELETE_2 + DELETE_1)

    def move_of(x, y):
        for mv in MOVES_1:
            if in_rect(x, y, mv["rect"]):
                return mv["d"]
        if in_rect(x, y, WARP_1["rect"]):
            return (warp_dx(x), 0.0)
        return None

    moves, deletes, report = {}, [], {"moved": [], "deleted": [], "kept_on_ramp": [], "reseated": 0}
    explicit = {}
    # the toppled slab on the south ramp's toe goes up onto the ramp top as cover
    for a in acts:
        if a["cls"].startswith("BP_BerlinCover_04_ToppledSlab") and in_rect(a["ex"], a["ey"], (-7300, -6800, 28000, 28800)):
            explicit[a["label"]] = (-5300.0, 28100.0, a["yaw"] + 25.0)
        # the bridgehead heap by the south crossing stood on the new road's first bend: 6 m toward the ramp
        if a["cls"].startswith("BP_BerlinCoverHeap_Block") and in_rect(a["ex"], a["ey"], (-4400, -3900, 25000, 25500)):
            explicit[a["label"]] = (a["ex"] + 100.0, a["ey"] + 600.0, a["yaw"])
    trees = [a for a in acts if a["cls"].startswith("BP_Scorch_Dest_Dead")]
    for a in acts:
        lab, sg = a["label"], a["sg"]
        ex, ey = a["ex"], a["ey"]
        R = region_for(sg, ex, ey)
        if R is None or keep(a):
            continue
        if lab in explicit:
            nx, ny, yaw = explicit[lab]
            wx, wy = to_world(sg, nx, ny)
            moves[lab] = [wx, wy, R.ground(nx, ny) + (a["z"] - R.ground(ex, ey, after=False)), yaw if sg > 0 else yaw]
            report["moved"].append(lab)
            continue
        if a["cls"] == "RTS_BP_NavBlocker_CharOnly_C":
            continue                                # follows its tree below
        d = move_of(ex, ey)
        if d is not None and not any(in_rect(ex, ey, b) for b in DELETE_2 + DELETE_1) and \
                (not on_ramp(ex, ey) or any(in_rect(ex, ey, mv["rect"]) for mv in MOVES_1)):
            nx, ny = ex + d[0], ey + d[1]
            wx, wy = to_world(sg, nx, ny)
            dz = R.ground(nx, ny) - R.ground(ex, ey, after=False)
            moves[lab] = [wx, wy, a["z"] + dz, None]
            report["moved"].append(lab)
            continue
        if ramp_zone(ex, ey) or (a["cls"] == "DecalActor" and on_new_road(ex, ey, 150.0)):
            deletes.append(lab)
            report["deleted"].append(lab)
            continue
        dz = R.ground(ex, ey) - R.ground(ex, ey, after=False)
        if abs(dz) > 4.0:
            moves[lab] = [a["x"], a["y"], a["z"] + dz, None]
            report["reseated"] += 1
    # nav blockers follow their trees (same xy)
    for nb in [a for a in acts if a["cls"] == "RTS_BP_NavBlocker_CharOnly_C"]:
        for t in trees:
            if abs(t["x"] - nb["x"]) < 5 and abs(t["y"] - nb["y"]) < 5:
                if t["label"] in deletes:
                    deletes.append(nb["label"])
                elif t["label"] in moves:
                    m = moves[t["label"]]
                    moves[nb["label"]] = [m[0], m[1], nb["z"] + (m[2] - t["z"]), None]
    # instances: feet / chunks / stones / backdrop
    inst_plan = {}
    for lab, comp, k, x, y, z in inst:
        for sg in (1, -1):
            ex, ey = sg * x, sg * y
            R = region_for(sg, ex, ey)
            if R is None:
                continue
            d = move_of(ex, ey)
            if d is not None and not any(in_rect(ex, ey, b) for b in DELETE_2 + DELETE_1) and \
                    (not on_ramp(ex, ey) or any(in_rect(ex, ey, mv["rect"]) for mv in MOVES_1)):
                nx, ny = ex + d[0], ey + d[1]
                wx, wy = to_world(sg, nx, ny)
                inst_plan.setdefault(lab, []).append([k, wx, wy, z + R.ground(nx, ny) - R.ground(ex, ey, after=False)])
            elif ramp_zone(ex, ey) or on_new_road(ex, ey, 100.0):
                inst_plan.setdefault(lab, []).append([k, None])
            else:
                dz = R.ground(ex, ey) - R.ground(ex, ey, after=False)
                if abs(dz) > 4.0:
                    inst_plan.setdefault(lab, []).append([k, x, y, z + dz])
            break
    # lanes (both halves): spline points with z = ground + 120 (step_lanes)
    lanes = {}
    lane_pts = {a["label"]: a for a in acts}
    pts_n = road_n()
    tail_s = road_s_tail()
    full_s_head = [(-9064, -3628), (-9175, -1894), (-9137, -153), (-9098, 1588), (-9059, 3328), (-9021, 5069),
                   (-8891, 6103), (-8304, 7740), (-7657, 9357), (-7011, 10973), (-6374, 12594), (-5927, 14275),
                   (-5562, 15977), (-5197, 17680), (-4842, 19384), (-4747, 20423), (-4844, 22161)]
    for sg, lab_n, lab_s in ((1, LANE_N, LANE_S), (-1, "SPI_Lane_ufer_s_0", "SPI_Lane_ufer_s_2_N")):
        Rr = regions["r1e" if sg > 0 else "r1w"]
        lanes[lab_n] = [[sg * x, sg * y, Rr.ground(x, y) + 120.0] for x, y in pts_n]
        out = []
        for x, y in full_s_head + tail_s:
            R = region_for(sg, x, y)
            z = (R.ground(x, y) + 120.0) if R is not None else None     # None: keep the lane's own z there
            out.append([sg * x, sg * y, z])
        lanes[lab_s] = out
    # clip check: collision actors that stay / move vs. the new roads and the ramp feet
    clips = []
    for a in acts:
        if keep(a) or a["cls"] in ("DecalActor", "StaticMeshActor") or a["label"] in deletes:
            continue
        if max(a["hx"], a["hy"]) < 30 or max(a["hx"], a["hy"]) > 4000:
            continue
        ex, ey = a["bx"], a["by"]
        if a["label"] in moves:
            m = moves[a["label"]]
            ex, ey = ex + (m[0] - a["x"]) * a["sg"], ey + (m[1] - a["y"]) * a["sg"]
        hx, hy = a["hx"], a["hy"]
        samples = [(ex + u * hx, ey + v * hy) for u in np.linspace(-1, 1, 5) for v in np.linspace(-1, 1, 5)]
        if region_for(a["sg"], ex, ey) is None:
            continue
        hit_road = any(on_new_road(px, py, 50.0) for px, py in samples)
        hit_ramp = a["label"] not in explicit and any(on_ramp(px, py) for px, py in samples)
        if hit_road or hit_ramp:
            clips.append((a["label"], "road" if hit_road else "ramp", round(ex), round(ey), round(hx), round(hy)))
    # moved collision actors vs. each other and vs. unmoved ones
    boxes = []
    for a in acts:
        if keep(a) or a["cls"] in ("DecalActor", "StaticMeshActor", "RTS_BP_NavBlocker_CharOnly_C") or a["label"] in deletes:
            continue
        if not a["cls"].startswith(("BP_BerlinRuin", "BP_BerlinCover", "BP_BerlinGarden", "BP_Env_", "BP_Scorch")):
            continue
        ex, ey = a["bx"], a["by"]
        if a["label"] in moves:
            m = moves[a["label"]]
            ex, ey = ex + (m[0] - a["x"]) * a["sg"], ey + (m[1] - a["y"]) * a["sg"]
        boxes.append((a["label"], a["sg"], ex, ey, a["hx"], a["hy"], a["label"] in moves, a["cls"]))
    overlaps = []
    for i in range(len(boxes)):
        for j in range(i + 1, len(boxes)):
            A, B = boxes[i], boxes[j]
            if A[1] != B[1] or not (A[6] or B[6]):
                continue
            if "DebrisBed" in A[7] or "DebrisBed" in B[7]:
                continue
            if abs(A[2] - B[2]) < A[4] + B[4] - 60 and abs(A[3] - B[3]) < A[5] + B[5] - 60:
                # pieces of one plot overlap by design: only report pairs that were apart before
                pa = next(a for a in acts if a["label"] == A[0])
                pb = next(a for a in acts if a["label"] == B[0])
                if abs(pa["bx"] - pb["bx"]) < pa["hx"] + pb["hx"] and abs(pa["by"] - pb["by"]) < pa["hy"] + pb["hy"]:
                    continue
                overlaps.append((A[0], B[0]))
    decals = plan_decals(rng, acts, moves, deletes, regions, region_for, new_roads, on_ramp)
    for R in regions.values():
        R.write()
    out = {"regions": list(regions), "lanes": lanes, "move": moves, "delete": sorted(set(deletes)),
           "instances": inst_plan, "decals": decals}
    json.dump(out, open(R8 + "plan.json", "w"), indent=0)
    summary = {"moved": len(report["moved"]), "deleted": len(set(deletes)), "reseated": report["reseated"],
               "instances": {k: (sum(1 for i in v if i[1] is None), sum(1 for i in v if i[1] is not None))
                             for k, v in inst_plan.items()},
               "decals": len(decals), "clips": clips, "overlaps": overlaps}
    json.dump(summary, open(R8 + "plan_summary.json", "w"), indent=1)
    print(json.dumps({k: v for k, v in summary.items() if k != "instances"}, indent=1))
    print("deleted non-decal:", sorted(l for l in set(deletes) if not l.startswith("SPI_Decal")))
    print("moved ruins:", sorted(l for l in report["moved"] if "Ruin" in l or "Cover" in l or "Garden" in l))
    debug_plot(regions, acts, moves, deletes, decals)
    return out


# ======================================================================================================== decals
RUB = T.RUB


def pack(path):
    """Crater_Decals pack -> the map's matte local copy (spi_map_build.decal_material)."""
    if path.startswith(T.PACK):
        return LOCAL_MI + path.rsplit("/", 1)[1].replace("MI_Decal_", "Decal_")
    return path


def rub_color(rng, g=None, a=None):
    return [1.0, round(g if g is not None else rng.uniform(0.7, 0.9), 3), 0.0 if rng.random() < 0.5 else 1.0,
            round(a if a is not None else rng.uniform(0.8, 1.0), 3)]


def plan_decals(rng, acts, moves, deletes, regions, region_for, new_roads, on_ramp):
    """r8 decals (owner: "add more of the decals we developed for around ruins and around the roads"), east frame then
    turned for the west twin with the same random draws:
    - the new road stretches: kerb-side debris / rubble cells / grit both sides, every 6-11 m (street_decals was 14-26 m);
    - the ramps: dark spill strips along the toes, tank-track dirt up the vehicle slopes, scorch / grit on the tops;
    - every ruin piece left in the four spots (moved or not): wall-base strips (the r5 ruin recipe, all sides), soot in
      the shells, a pad-edge strip on the camera side;
    - the old road strips that are now open ground: torn setts + grit, so the old line still reads as a broken street."""
    out = []
    pad_mats = [RUB + "08_CharredTimber", RUB + "01_BrickHeapSpread", pack(T.PACK + "Concrete/MI_Decal_Concrete_Scatter_01"),
                pack(T.PACK + "Concrete/MI_Decal_Concrete_Scatter_02"),
                pack(T.PACK + "Scorched/MI_Decal_Scorched_Dirt_Debris_01"),
                pack(T.PACK + "Concrete_Bricks/MI_Decal_Crater_Bricks_Debris_01")]
    base_mats = [RUB + "02_MasonryStrip", RUB + "02_MasonryStrip", RUB + "06_RoofTiles", RUB + "07_SlateShards",
                 RUB + "13_SteelScrap", RUB + "15_GritSpill", RUB + "08_CharredTimber",
                 pack(T.PACK + "Concrete/MI_Decal_Concrete_Debris_04")]
    street_mats = list(T.DEBRIS_DECALS)

    def add(sg, mat, x, y, size, kind, yaw=None, sort=2, size2=None, depth=None, color=None):
        R = region_for(sg, x, y)
        if R is None or R.ground(x, y) < -60.0:
            return
        e = {"mat": mat, "x": round(sg * x, 1), "y": round(sg * y, 1), "z": round(R.ground(x, y), 1),
             "yaw": round(((rng.uniform(0, 360) if yaw is None else yaw) + (180.0 if sg < 0 else 0.0)) % 360.0, 1),
             "size": round(size, 1), "kind": kind, "sort": sort}
        if size2:
            e["size2"] = round(size2, 1)
        if depth:
            e["depth"] = depth
        if color is None and mat.startswith(RUB):
            color = rub_color(rng)
        if color:
            e["color"] = color
        out.append(e)

    def strip(sg, mat, x, y, along, L, S, kind, sort=3, depth=None, jitter=10.0):
        add(sg, mat, x, y, L, kind, yaw=along - 90.0 + rng.gauss(0.0, jitter), sort=sort, size2=S, depth=depth)

    for sg in (1, -1):
        # roads
        for rd in new_roads:
            for (ax, ay), (bx, by) in zip(rd[:-1], rd[1:]):
                L = math.hypot(bx - ax, by - ay)
                if L < 1.0:
                    continue
                tx, ty = (bx - ax) / L, (by - ay) / L
                nx, ny = ty, -tx
                s = rng.uniform(0, 400)
                while s < L:
                    side = rng.choice([-1, 1])
                    o = side * rng.uniform(ROAD_HALF * 0.7, ROAD_HALF + 250.0)
                    x, y = ax + tx * s + nx * o, ay + ty * s + ny * o
                    if not on_ramp(x, y):
                        add(sg, rng.choice(street_mats), x, y, rng.uniform(450.0, 800.0), "street", sort=2)
                    if rng.random() < 0.6:
                        o2 = -side * rng.uniform(ROAD_HALF + 50.0, ROAD_HALF + 400.0)
                        x2, y2 = ax + tx * (s + 250) + nx * o2, ay + ty * (s + 250) + ny * o2
                        if not on_ramp(x2, y2):
                            cell = rng.choice(["00_BrickSpillFan", "01_BrickHeapSpread", "04_PlasterDust",
                                               "11_SettsTornUp", "12_PavingSlabs", "15_GritSpill"])
                            add(sg, RUB + cell, x2, y2, 400.0 * rng.uniform(0.7, 1.05), "street", sort=3)
                    s += rng.uniform(600.0, 1100.0)
        # old road lines
        for old in ([(1800.0, 25900.0), (1800.0, 30400.0)], [(-5076.0, 25700.0), (-5307.0, 29110.0), (-5400.0, 30400.0)]):
            for (ax, ay), (bx, by) in zip(old[:-1], old[1:]):
                L = math.hypot(bx - ax, by - ay)
                tx, ty = (bx - ax) / L, (by - ay) / L
                s = 300.0
                while s < L:
                    x, y = ax + tx * s, ay + ty * s
                    if not on_ramp(x, y):
                        add(sg, RUB + rng.choice(["11_SettsTornUp", "12_PavingSlabs", "15_GritSpill"]), x + rng.gauss(0, 150),
                            y + rng.gauss(0, 150), rng.uniform(380, 520), "oldroad", sort=3)
                    s += rng.uniform(700.0, 1200.0)
        # ramps
        for r in RAMPS_1:
            top, foot = ramp1_polys(r)
            x0, x1, y0, y1 = r["top"]
            run = r["run"]
            veh = "+x" if run["+x"] > run["-x"] else "-x"
            xv = x1 + run["+x"] / 2.0 if veh == "+x" else x0 - run["-x"] / 2.0
            for k in range(4):                      # tank tracks up the vehicle slope
                y = rng.uniform(y0 + 300, y1 - 300)
                add(sg, rng.choice(T.DIRT_DECALS), xv, y, rng.uniform(700, 950), "ramp", yaw=rng.uniform(-12, 12) +
                    (0.0 if veh == "+x" else 180.0), sort=2, size2=rng.uniform(380, 480))
            for (px, py), (qx, qy) in zip(foot, foot[1:] + foot[:1]):     # spill along the toes
                L = math.hypot(qx - px, qy - py)
                along = math.degrees(math.atan2(qy - py, qx - px))
                n = max(2, int(L / 900))
                for k in range(n):
                    t = (k + rng.uniform(0.2, 0.8)) / n
                    strip(sg, rng.choice(pad_mats), px + (qx - px) * t, py + (qy - py) * t, along,
                          rng.uniform(700, 1000), rng.uniform(300, 420), "ramp", sort=2)
            for k in range(5):                      # scorch / grit / shell holes on the top
                x, y = rng.uniform(x0 + 200, x1 - 200), rng.uniform(y0 + 200, y1 - 200)
                mat = rng.choice([RUB + "15_GritSpill", RUB + "09_AshSoot", T.CRATER_DECALS[rng.randrange(6)],
                                  RUB + "05_ConcreteRebar"])
                add(sg, mat, x, y, rng.uniform(380, 650), "ramp", sort=2, depth=200.0)
        for r in RAMPS_2:
            top, foot = ramp2_polys(r)
            for (px, py), (qx, qy) in zip(foot, foot[1:] + foot[:1]):
                L = math.hypot(qx - px, qy - py)
                along = math.degrees(math.atan2(qy - py, qx - px))
                n = max(1, int(L / 1000))
                for k in range(n):
                    t = (k + rng.uniform(0.2, 0.8)) / n
                    strip(sg, rng.choice(pad_mats), px + (qx - px) * t, py + (qy - py) * t, along,
                          rng.uniform(600, 900), rng.uniform(260, 360), "ramp", sort=2)
            a_, t_, n_ = ramp2_frame(r)
            for k in range(3):
                s = rng.uniform(*r["s"])
                q = a_ + t_ * s + n_ * (r["off"] - r["run_road"] / 2.0)
                add(sg, rng.choice(T.DIRT_DECALS), q[0], q[1], rng.uniform(600, 800), "ramp",
                    yaw=math.degrees(math.atan2(n_[1], n_[0])) + rng.uniform(-12, 12), sort=2, size2=rng.uniform(360, 440))
            for k in range(3):
                q = a_ + t_ * rng.uniform(*r["s"]) + n_ * (r["off"] + rng.uniform(0.2, 0.8) * r["w"])
                add(sg, rng.choice([RUB + "15_GritSpill", RUB + "09_AshSoot", T.CRATER_DECALS[rng.randrange(6)]]),
                    q[0], q[1], rng.uniform(350, 550), "ramp", sort=2, depth=200.0)
        # ruins left in the spots: wall bases on every side, soot in shells, pad edge on the camera side
        for a in acts:
            if a["sg"] != sg or not a["cls"].startswith("BP_BerlinRuin_") or a["label"] in deletes:
                continue
            piece = a["cls"][len("BP_BerlinRuin_"):-2]
            dims = T.KIT.get(piece) or T.B_DIMS.get(piece)
            if not dims or piece == "B8_DebrisBed":
                continue
            ex, ey, yaw = a["ex"], a["ey"], a["yaw"] + (180.0 if sg < 0 else 0.0)
            if a["label"] in moves:
                m = moves[a["label"]]
                ex, ey = sg * m[0], sg * m[1]
            if region_for(sg, ex, ey) is None:
                continue
            hx, hy, ox, oy = dims
            ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            cx, cy = ex + ox * ca - oy * sa, ey + ox * sa + oy * ca
            sides = [(hx, 0.0, 0.0, hy), (-hx, 0.0, 180.0, hy)]
            if piece[0] == "E" or piece.startswith("B5"):
                sides += [(0.0, hy, 90.0, hx), (0.0, -hy, -90.0, hx)]
            for lx, ly, out_, hs in sides:
                if rng.random() < 0.25:
                    continue
                out_w = yaw + out_
                along = out_w + 90.0
                av = (math.cos(math.radians(along)), math.sin(math.radians(along)))
                ov = (math.cos(math.radians(out_w)), math.sin(math.radians(out_w)))
                bx, by = cx + lx * ca - ly * sa, cy + lx * sa + ly * ca
                for _ in range(rng.randint(1, 2)):
                    d, t = rng.uniform(40.0, 240.0), rng.uniform(-0.8, 0.8) * hs
                    L = rng.uniform(380.0, 560.0)
                    px, py = bx + ov[0] * d + av[0] * t, by + ov[1] * d + av[1] * t
                    if min(float(dist_poly(np.array(px), np.array(py), rd)) for rd in new_roads) < ROAD_HALF:
                        continue
                    strip(sg, rng.choice(base_mats), px, py, along, L, L * rng.uniform(0.55, 0.85), "ruin", sort=3,
                          jitter=15.0)
            if piece[0] == "E" and "HeapFin" not in piece:
                strip(sg, RUB + "09_AshSoot", cx, cy, yaw + 90.0 + rng.uniform(-15, 15), 2.0 * hy * 0.8, 2.0 * hx * 0.7,
                      "ruin", sort=2, depth=60.0)
            # camera side (south, -x) pad edge
            fx = cx - (hx + 200.0) if piece[0] == "E" else cx - 300.0
            if rng.random() < 0.6:
                strip(sg, rng.choice(pad_mats), fx, cy + rng.gauss(0, 150), 90.0, rng.uniform(900, 1200),
                      rng.uniform(380, 500), "ruin", sort=2)
    return out


# ======================================================================================================== debug
def debug_plot(regions, acts, moves, deletes, decals):
    for name in ("r1e", "r2e", "r1w"):
        R = regions[name]
        sg = 1 if name.endswith("e") else -1
        img = np.clip((R.Z + 30.0) / 360.0, 0, 1)
        S = 4
        im = Image.fromarray((img[:, ::-1].T * 255).astype(np.uint8)).convert("RGB")   # up = +x, right = +y
        im = im.resize((im.width * S, im.height * S), Image.NEAREST)
        dr = ImageDraw.Draw(im)
        x_top, y_left = R.X[0, -1], R.Y[0, 0]

        def P(x, y):
            return ((y - y_left) / 100.0 * S, (x_top - x) / 100.0 * S)
        for rd in (road_n(), road_s_tail()):
            dr.line([P(*p) for p in rd], fill=(60, 160, 255), width=3)
        for a in acts:
            if a["sg"] != sg or a["cls"] == "DecalActor":
                continue
            ex, ey = a["bx"], a["by"]
            col = (200, 200, 200)
            if a["label"] in deletes:
                col = (255, 40, 40)
            elif a["label"] in moves and abs(moves[a["label"]][0] - a["x"]) + abs(moves[a["label"]][1] - a["y"]) > 1:
                m = moves[a["label"]]
                ex, ey = ex + (m[0] - a["x"]) * sg, ey + (m[1] - a["y"]) * sg
                col = (60, 255, 60)
            hx, hy = max(a["hx"], 40), max(a["hy"], 40)
            if max(hx, hy) > 3000:
                continue
            p0, p1 = P(ex + hx, ey - hy), P(ex - hx, ey + hy)
            dr.rectangle([p0, p1], outline=col, width=1)
        for e in decals:
            ex, ey = e["x"] * sg, e["y"] * sg
            p = P(ex, ey)
            dr.point(p, fill=(255, 200, 0))
        im.save(R8 + "plan_%s.png" % name)


if __name__ == "__main__":
    plan()
