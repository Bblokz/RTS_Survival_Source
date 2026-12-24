"""Heights, landscape paint, stream water, nav blockers and gameplay layout for SK_Kursk (2v2, 2026-12-22).

Every position comes from MapDesigner/Skirmish/Kursk/gen_kursk.py (metres, one authored half + its 180 degree turn).
Dressing (props, splines, decals) is in ku_dress.py. Writes Saved/SkirmishMaps/Kursk/terrain/{KU_height.raw,
KU_layer_<name>.raw, KU_layout.json, KU_dress.json, check.txt, preview*.png}; ku_map_build.py builds the map from them.

    python Source/Tools/SkirmishMaps/ku_terrain_gen.py

Unreal cm: x north, y east. Heights are point symmetric (both teams get the same ground); only noise under 25 cm is not.
Blocking: the streams (nav boxes on the bed between the crossings). Everything else is open ground.
"""
import functools
import hashlib
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
from shapely.geometry import LineString, Point, Polygon

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
DESIGN = os.path.join(ROOT, "MapDesigner", "Skirmish", "Kursk")
OUT = os.path.join(ROOT, "Saved", "SkirmishMaps", "Kursk", "terrain")
MAP_PATH = "/Game/RTS_Survival/Maps/Skirmish/SK_Kursk"
sys.path.insert(0, DESIGN)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_kursk as K  # noqa: E402
try:
    import ku_village as V_  # noqa: E402
except ImportError:
    class V_:                            # not written yet
        PADS, PROPS, FENCES, CROPS, LANES, YARDS, PATHS = [], [], [], [], [], [], []
from ku_brushes import Canvas  # noqa: E402

COMPONENTS, QUADS, QUAD_CM = K.COMPONENTS, 63, 100.0
V = COMPONENTS * QUADS + 1
SIZE = COMPONENTS * QUADS * QUAD_CM
SHAPE = (V, V)
HALF = K.HALF * 100.0
LAYERS = ["KU_DeadSteppe", "KU_Chernozem", "KU_Stubble", "KU_Chalk", "KU_WetMud", "KU_Ash"]
CLASSES = (("infantry", 45.0), ("light", 130.0), ("medium", 170.0), ("heavy", 210.0))
WIND_YAW = 28.0                          # as KU_WindYaw in the landscape shader
WATER_Z = -55.0                          # the streams' level everywhere (cm); land beside them starts at 0
RES = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/"
SUPPLY = "/Game/RTS_Survival/Blueprints/Environment/SupplyPoint/BP_SupplyPoint_TowerCrane"
X = (SIZE / 2.0 - np.arange(V) * QUAD_CM)[:, None] * np.ones((1, V))
Y = (-SIZE / 2.0 + np.arange(V) * QUAD_CM)[None, :] * np.ones((V, 1))


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def cached(fn):
    """Keeps a pure function's arrays on disk by its arguments: noise and distance fields are most of a run and seldom change."""
    @functools.wraps(fn)
    def inner(*args):
        text = repr([np.asarray(a, float).round(3).tolist() if isinstance(a, (list, np.ndarray)) else a for a in args])
        key = hashlib.md5((fn.__name__ + str(fn.__code__.co_code) + str(fn.__code__.co_consts) + str(SHAPE) + text).encode()).hexdigest()
        path = os.path.join(OUT, "cache", key + ".npz")
        if os.path.exists(path):
            with np.load(path) as f:
                got = [f["a%d" % i] for i in range(len(f.files))]
        else:
            res = fn(*args)
            got = list(res) if isinstance(res, tuple) else [res]
            os.makedirs(os.path.dirname(path), exist_ok=True)
            np.savez(path, **{"a%d" % i: a for i, a in enumerate(got)})
        return tuple(got) if len(got) > 1 else got[0]
    return inner


@cached
def fbm(seed, wavelength_m, octaves=3):
    """0..1 noise, wavelength in metres."""
    rng = np.random.RandomState(seed)
    out, amp, total = np.zeros(SHAPE), 1.0, 0.0
    for k in range(octaves):
        layer = ndimage.gaussian_filter(rng.rand(*SHAPE), wavelength_m / 2.0 ** k / 3.0, mode="wrap")
        layer = (layer - layer.min()) / max(1e-9, layer.max() - layer.min())
        out += amp * layer
        total += amp
        amp *= 0.5
    return out / total


def sym(a):
    return 0.5 * (a + a[::-1, ::-1])


def vpx(x, y):
    return ((y + SIZE / 2.0) / QUAD_CM, (SIZE / 2.0 - x) / QUAD_CM)


def mask(pts_cm, scale=4):
    img = Image.new("L", (V * scale, V * scale), 0)
    ImageDraw.Draw(img).polygon([tuple(v * scale for v in vpx(x, y)) for x, y in pts_cm], fill=255)
    return np.asarray(img.resize((V, V), Image.BOX)).astype(float) / 255.0 > 0.5


def catmull(pts, step=200.0):
    P = [np.array(p, float) for p in pts]
    P = [2 * P[0] - P[1]] + P + [2 * P[-1] - P[-2]]
    out = []
    for i in range(1, len(P) - 2):
        n = max(2, int(np.linalg.norm(P[i + 1] - P[i]) / step))
        for k in range(n):
            t = k / n
            out.append(tuple(0.5 * (2 * P[i] + (P[i + 1] - P[i - 1]) * t + (2 * P[i - 1] - 5 * P[i] + 4 * P[i + 1] - P[i + 2]) * t * t +
                                    (3 * P[i] - P[i - 1] - 3 * P[i + 1] + P[i + 2]) * t ** 3)))
    out.append(tuple(P[-2]))
    return out


def resample(pts, step):
    """Even points about `step` apart, both ends kept (spline actors need even spacing)."""
    line = LineString(pts)
    n = max(1, int(round(line.length / step)))
    return [line.interpolate(k / n, normalized=True).coords[0] for k in range(n + 1)]


def curve(pts_m, step=200.0):
    return catmull([(x * 100.0, y * 100.0) for x, y in pts_m], step)


@cached
def field(curve_pts):
    """Distance (cm) of every vertex to a curve, and the index of its nearest curve point."""
    from scipy.spatial import cKDTree
    pts = np.array(resample(curve_pts, 100.0))
    d, i = cKDTree(pts).query(np.stack([X.ravel(), Y.ravel()], 1))
    return d.reshape(SHAPE), i.reshape(SHAPE), pts


class Gen:
    def __init__(self):
        self.issues, self.nodes, self.captures, self.navboxes, self.water, self.probes = [], [], [], [], [], []
        self.starts = {"hq_%d" % p: (x * 100.0, y * 100.0) for p, (x, y), _team in K.starts()}
        self.streams = [curve(p) for p in K.streams()]
        self.roads = [curve(p) for p in K.roads()]
        self.tracks = {n: curve(p) for n, p in K.tracks().items()}
        self.crossings = K.crossings()                       # (id, kind, (x, y) m, width m)
        self.d_stream = np.minimum.reduce([field(c)[0] for c in self.streams])
        self.d_road = np.minimum.reduce([field(c)[0] for c in self.roads])
        self.d_track = np.minimum.reduce([field(c)[0] for c in self.tracks.values()])
        self.d_start = np.minimum.reduce([np.hypot(X - x, Y - y) for x, y in self.starts.values()])

    # ---- heights ------------------------------------------------------------------------------------------------
    def build_heights(self):
        swell = (sym(fbm(11, 190.0, 2)) - 0.42) * 900.0                       # broad steppe swells, up to ~2.5 m
        Z = np.clip(swell, 0.0, 330.0) * smoothstep(1200.0, 7000.0, self.d_stream)
        self.hill = np.zeros(SHAPE)                                           # 0..1 up a hill (paint uses it)
        self.top = np.zeros(SHAPE, bool)
        for h in K.hills():
            rings = [(0.0, mask([(x * 100.0, y * 100.0) for x, y in h["foot"]]))]
            for z, ring in h["rings"]:
                rings.append((z * 100.0, mask([(x * 100.0, y * 100.0) for x, y in ring])))
            H = np.zeros(SHAPE)
            for (z0, m0), (z1, m1) in zip(rings, rings[1:]):
                d_out = ndimage.distance_transform_edt(m0)
                d_in = ndimage.distance_transform_edt(~m1)
                t = d_out / np.maximum(d_out + d_in, 1e-6)
                H = np.where(m0 & ~m1, z0 + (z1 - z0) * t, H)
            H = np.where(rings[-1][1], rings[-1][0], H)
            top = ndimage.binary_dilation(rings[-1][1], iterations=1)
            zt = rings[-1][0]
            H = ndimage.gaussian_filter(H, 5.0)
            H = np.where(rings[-1][1], np.maximum(H, zt - 25.0), H)
            H = ndimage.gaussian_filter(H, 1.5)
            u = np.clip(H / zt, 0.0, 1.0)
            flank = np.sin(np.pi * u) ** 1.0
            rough = (sym(fbm(23 + int(zt), 34.0, 3)) - 0.5) * 2.0
            H = H + rough * flank * min(150.0, zt * 0.10) * (1.0 - top)
            Z = Z * (1.0 - smoothstep(0.0, 0.18, u)) + np.maximum(H, 0.0)
            self.hill = np.maximum(self.hill, u)
            self.top |= rings[-1][1]
        for hx, hy in self.starts.values():                                    # level build ground
            d = np.hypot(X - hx, Y - hy)
            ring = (d > 8500.0) & (d < 10500.0)
            level = float(np.median(Z[ring & (self.d_stream > 1500.0)]))
            level = min(level, 160.0)
            w = 1.0 - smoothstep(8800.0, 11500.0, d)
            Z = Z * (1.0 - w) + level * w
        Z = np.where(self.d_stream < 1600.0, Z * smoothstep(500.0, 1600.0, self.d_stream), Z)
        Z = self.level_pads(Z)                                                 # before the roads: their beds win where they meet
        for name, pts in self.tracks.items():                                  # graded track beds up the hills
            Z = self.bed(Z, pts, 300.0 if "hill" not in name else 420.0, 500.0, K.TRACK_GRADE)
        for pts in self.roads:
            Z = self.bed(Z, pts, 420.0, 450.0, 0.07, lift=22.0)
        Z = self.carve(Z)
        Z = self.dig(Z)
        Z = Z + (fbm(41, 9.0, 2) - 0.5) * 22.0 * (1.0 - smoothstep(0.6, 0.0, self.d_start / 9000.0)) * (self.d_road > 500.0) * (self.d_stream > 900.0) * (1.0 - self.dug) * (1.0 - self.pad)
        edge = np.maximum(np.abs(X), np.abs(Y)) - HALF                         # outside the play area the steppe rolls on
        Z = Z + np.clip(sym(fbm(52, 120.0, 2)) - 0.35, 0.0, 1.0) * 1100.0 * smoothstep(500.0, 8000.0, edge) * smoothstep(900.0, 5000.0, self.d_stream)
        self.Z = Z

    def level_pads(self, Z):
        """Level ground under the village houses: each plot at its own mean height, blended out over 4 m."""
        self.pad = np.zeros(SHAPE)
        for pts in V_.PADS:
            m = mask([(x * 100.0, y * 100.0) for x, y in pts])
            w = 1.0 - smoothstep(0.0, 4.5, ndimage.distance_transform_edt(~m))
            Z = Z * (1.0 - w) + float(Z[m].mean()) * w
            self.pad = np.maximum(self.pad, w)
        return Z

    # ---- everything dug or blown out of the ground -------------------------------------------------------------------
    def dig(self, Z):
        """Old craters, the crystal craters and the open cuts. self.dug: 1 inside, 0 outside (the noise, the water and the
        level-ground checks leave these alone)."""
        self.dug, self.rills, self.silt, self.lip, self.wall, self.old = (np.zeros(SHAPE) for _ in range(6))
        self.cut_face, self.cut_floor, self.spoil, self.tread = (np.zeros(SHAPE) for _ in range(4))
        for k, (x, y, r, depth) in enumerate(K.craters()):                     # twins share their shape (seed), turned
            Z = self.old_crater(Z, x, y, r, depth, 500 + k // 2, -1.0 if k % 2 else 1.0, 1.0)
        for k, (x, y, r, depth) in enumerate(K.radixite_craters()):
            Z = self.old_crater(Z, x, y, r, depth, 560 + k // 2, -1.0 if k % 2 else 1.0, 0.7)
        for k, spec in enumerate(K.mines()):
            Z = self.open_cut(Z, spec, 580 + k // 2)
        return Z

    def old_crater(self, Z, x, y, r, depth, seed, sgn, age):
        """A crater after eighty years of rain: the outline has slumped unevenly, the rim is low, broad and breached, gullies
        run down the wall and end in fans on a silted, level floor. Metres in, cm out."""
        rng = np.random.RandomState(seed)
        win = (np.abs(X - x * 100.0) < r * 260.0) & (np.abs(Y - y * 100.0) < r * 260.0)
        i0, i1 = np.where(win.any(1))[0][[0, -1]]
        j0, j1 = np.where(win.any(0))[0][[0, -1]]
        sl = (slice(i0, i1 + 1), slice(j0, j1 + 1))
        dx, dy = (X[sl] / 100.0 - x) * sgn, (Y[sl] / 100.0 - y) * sgn
        a, d = np.arctan2(dy, dx), np.hypot(dx, dy)
        calm = {4: 0.3, 5: 0.7} if age > 0.9 else {}                           # a strong 4th wave makes a square of it
        wobble = sum(rng.uniform(0.02, 0.075) * calm.get(n, 1.0) * np.cos(n * a + rng.uniform(0, 2 * math.pi)) for n in (2, 3, 4, 5))
        slump = rng.uniform(0, 2 * math.pi)                                    # one side has slid in: longer, gentler wall
        lean = 0.5 + 0.5 * np.cos(a - slump)
        u = d / (r * (1.0 + wobble + 0.16 * lean ** 3))
        wall = 1.0 - smoothstep(0.34 - 0.12 * lean, 1.06, u)
        bowl = -depth * wall
        low = 0.68 if age > 0.9 else 0.45                                      # the rim closes the bowl nearly all round
        rim = depth * 0.34 * np.exp(-((u - 1.16) / 0.24) ** 2) * (low + (1.0 - low) * np.cos(2 * a + rng.uniform(0, 6)) ** 2)
        breach = np.exp(-((((a - slump + math.pi + 0.6) + math.pi) % (2 * math.pi) - math.pi) / 0.30) ** 2)
        rim = rim * (1.0 - 0.9 * breach)
        n = max(4, int(round(r * 0.85)))
        gully, fan = np.zeros_like(a), np.zeros_like(a)
        for g in range(n):
            ga = 2 * math.pi * (g + rng.uniform(-0.32, 0.32)) / n
            bend = 0.22 * np.sin(u * rng.uniform(3.0, 5.0) + rng.uniform(0, 6))
            off = np.abs(((a - ga - bend) + math.pi) % (2 * math.pi) - math.pi) * d      # metres across the gully
            top = rng.uniform(0.95, 1.28)
            wide = 0.55 + 0.75 * np.clip((top - u) / 0.6, 0.0, 1.0)
            run = smoothstep(top, top - 0.22, u) * smoothstep(0.30, 0.46, u)
            gully = np.maximum(gully, np.exp(-(off / wide) ** 2) * run * rng.uniform(0.6, 1.0))
            fan = np.maximum(fan, np.exp(-(off / 1.7) ** 2) * np.exp(-((u - 0.40) / 0.13) ** 2))
        strength = min(1.0, r / 9.0) * age
        H = bowl + rim - 0.24 * depth * gully * strength + 0.10 * depth * fan * strength
        H = ndimage.gaussian_filter(H, 0.55)
        inside = 1.0 - smoothstep(1.0, 1.5, u)
        Zs = Z[sl]
        base = Zs * (1.0 - 0.8 * inside) + float(np.median(Zs[(u > 1.0) & (u < 1.6)])) * 0.8 * inside
        Z = Z.copy()
        Z[sl] = base + H * 100.0
        for store, val in ((self.dug, 1.0 - smoothstep(1.15, 1.5, u)), (self.rills, gully * strength), (self.silt, (1.0 - smoothstep(0.30, 0.55, u)) * min(1.0, r / 9.0)),
                           (self.lip, np.exp(-((u - 1.10) / 0.17) ** 2) * (1.0 - 0.8 * breach) * strength * (age > 0.9)),
                           (self.wall, smoothstep(1.18, 0.74, u) * strength * (age > 0.9)),
                           (self.old, smoothstep(1.62, 1.22, u) * (age > 0.9))):
            store[sl] = np.maximum(store[sl], val)
        return Z

    def open_cut(self, Z, spec, seed):
        """A small open-cut mine: two benches of white chalk over the ore, a level floor, a haul ramp out of one end, spoil heaps."""
        (cx, cy), la, lb, depth, heaps, sgn = spec
        rng = np.random.RandomState(seed)
        dx, dy = (X / 100.0 - cx) * sgn, (Y / 100.0 - cy) * sgn
        near = (np.abs(dx) < 75.0) & (np.abs(dy) < 60.0)
        a = np.arctan2(dy / lb, dx / la)
        bite = sum(rng.uniform(0.012, 0.035) * np.cos(n * a + rng.uniform(0, 6.28)) for n in (3, 5, 8, 11))
        rho = (np.abs(dx / la) ** 3.2 + np.abs(dy / lb) ** 3.2) ** (1.0 / 3.2)
        din = np.where(near, (1.0 + bite - rho) * lb, -99.0)                    # metres inside the edge, about
        din = din + (sym(fbm(64, 11.0, 3)) - 0.5) * 7.5 * near
        half = depth * 0.5
        # the bench is wide here, a ledge there, and gone where the face has come down in one slope
        wander = 1.6 * np.sin(2 * a + rng.uniform(0, 6)) + 0.8 * np.sin(5 * a + rng.uniform(0, 6)) - 1.6
        z = -half * smoothstep(0.0, 2.0, din) - (depth - half) * smoothstep(4.6 + wander, 6.6 + wander, din)
        u0, u1 = la - 9.0, la + 15.0                                           # the ramp: floor level to ground level
        ramp = -depth * np.clip((u1 - dx) / (u1 - u0), 0.0, 1.0)
        lane = (1.0 - smoothstep(4.6, 6.8, np.abs(dy - 1.5 * np.sin((dx - u0) / 9.0)))) * (dx > u0 - 6.0) * (dx < u1 + 1.0) * near
        z = z * (1.0 - lane) + np.where(dx > u0, ramp, -depth) * lane
        level = float(np.median(Z[near & (din > -8.0) & (din < -2.0)]))
        lane = lane * (1.0 - smoothstep(u1 - 7.0, u1 - 0.5, dx + (fbm(63, 7.0, 2) - 0.5) * 9.0))       # the haul road fades into the grass
        inside = np.maximum(smoothstep(-6.0, -1.0, din), lane)
        Z = Z * (1.0 - inside) + level * inside + z * 100.0
        for hx, hy, r, h in heaps:                                             # tipped off the end of a cart track: steep, slumped, runnels
            ex, ey = X / 100.0 - cx - hx, Y / 100.0 - cy - hy
            b, d = np.arctan2(ey * sgn, ex * sgn), np.hypot(ex, ey)
            w = d / (r * (1.0 + 0.10 * np.cos(2 * b + rng.uniform(0, 6)) + 0.06 * np.cos(5 * b + rng.uniform(0, 6))))
            cone = np.clip(1.0 - w, 0.0, 1.0)
            cone = ndimage.gaussian_filter(np.minimum(cone * 1.35, 0.92), 0.9) * (1.0 - 0.12 * np.maximum(0.0, np.cos(9 * b)) * smoothstep(0.2, 0.6, w))
            Z = Z + cone * h * 100.0
            self.spoil = np.maximum(self.spoil, smoothstep(0.0, 0.25, cone))
        self.dug = np.maximum(self.dug, np.maximum(smoothstep(-3.0, 0.0, din), np.maximum(lane, self.spoil * near)))
        self.cut_floor = np.maximum(self.cut_floor, np.maximum(smoothstep(4.8 + wander, 6.6 + wander, din), lane))
        face = np.maximum(np.exp(-((din - 1.0) / 1.3) ** 2), np.exp(-((din - 5.6 - wander) / 1.3) ** 2)) * (1.0 - lane)
        self.cut_face = np.maximum(self.cut_face, face)
        self.tread = np.maximum(self.tread, smoothstep(0.5, 2.5, din) * (1.0 - smoothstep(4.0 + wander, 7.0 + wander, din)) * (1.0 - lane))
        return Z

    def bed(self, Z, pts, half, blend, grade, lift=0.0):
        d, i, p = field(pts)
        z = np.array([self.at(Z, x, y) for x, y in p])
        z = ndimage.gaussian_filter1d(z, 8.0, mode="nearest")
        for _ in range(3):                                                    # cap the grade from both ends (1 m steps)
            for k in range(1, len(z)):
                z[k] = np.clip(z[k], z[k - 1] - grade * 100.0, z[k - 1] + grade * 100.0)
            for k in range(len(z) - 2, -1, -1):
                z[k] = np.clip(z[k], z[k + 1] - grade * 100.0, z[k + 1] + grade * 100.0)
        z = ndimage.gaussian_filter1d(z, 4.0, mode="nearest") + lift
        w = 1.0 - smoothstep(half, half + blend, d)
        return Z * (1.0 - w) + z[i] * w

    def carve(self, Z):
        """Stream beds: a dished channel with uneven banks; fords wide and shallow; at a bridge the road is a dam with a
        culvert (the water passes under in pipes), so no unit ever needs a bridge deck."""
        vary = (fbm(61, 26.0, 2) - 0.5) * 420.0
        half = K.RIVER_W * 50.0
        d = self.d_stream + vary * smoothstep(100.0, 700.0, self.d_stream)
        bed = -175.0 + 175.0 * smoothstep(half * 0.35, half + 420.0, d)
        ford = np.zeros(SHAPE)
        dam = np.zeros(SHAPE)
        for _id, kind, (x, y), w in self.crossings:
            r = np.hypot(X - x * 100.0, Y - y * 100.0)
            k = 1.0 - smoothstep(w * 50.0 + 150.0, w * 50.0 + 750.0, r)
            if kind == "bridge":
                dam = np.maximum(dam, (1.0 - smoothstep(330.0, 620.0, self.d_road)) * (r < 3000.0))
                # dry over the whole drivable width, but only at the crossing: north, the road runs on beside the stream
                # the bank closes in on the pipe mouth: the water ends in a rounded, uneven point instead of a square tank
                side = np.clip(self.d_stream / half, 0.0, 1.6)
                reach = self.d_road - 900.0 * side ** 1.7 + (fbm(62, 9.0, 2) - 0.5) * 700.0
                dam = np.maximum(dam, (1.0 - smoothstep(800.0, 1250.0, reach)) * (1.0 - smoothstep(1900.0, 2700.0, r)))
            else:
                ford = np.maximum(ford, k)
        shallow = -72.0 + 72.0 * smoothstep(half * 0.8, half + 900.0, self.d_stream)
        bed = bed * (1.0 - ford) + shallow * ford
        near = self.d_stream < half + 1500.0
        carved = np.where(near, np.minimum(Z, Z + bed), Z)
        self.ford, self.dam = ford, dam
        return carved * (1.0 - dam) + np.maximum(Z, 45.0) * dam

    @staticmethod
    def at(F, x, y):
        fi = min(max((SIZE / 2.0 - x) / QUAD_CM, 0.0), V - 1.001)
        fj = min(max((y + SIZE / 2.0) / QUAD_CM, 0.0), V - 1.001)
        i, j = int(fi), int(fj)
        a, b = fi - i, fj - j
        return float(F[i, j] * (1 - a) * (1 - b) + F[i + 1, j] * a * (1 - b) + F[i, j + 1] * (1 - a) * b + F[i + 1, j + 1] * a * b)

    def z(self, x, y):
        return self.at(self.Z, x, y)

    # ---- gameplay -----------------------------------------------------------------------------------------------
    def build_gameplay(self):
        for fid, (x, y) in K.captures().items():
            self.captures.append({"label": fid, "bp": SUPPLY, "x": x * 100.0, "y": y * 100.0, "yaw": K.CAPTURE_YAW.get(fid, 0.0)})
        for fid, (x, y), res, parts in K.resources():
            for k, (dx, dy, name) in enumerate(parts):
                px, py = (x + dx) * 100.0, (y + dy) * 100.0
                self.nodes.append({"label": "%s_%d" % (fid, k), "field": fid, "kind": res, "x": px, "y": py,
                                   "yaw": (hash_yaw(px, py)), "bp": RES + ("Radixite/" if res == "radixite" else "Metal/") + name})
        half = K.RIVER_W * 50.0
        for s in self.streams:                                                # nav boxes on the deep bed
            pts = resample(s, 500.0)
            for a, b in zip(pts, pts[1:]):
                m = ((a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0)
                if max(abs(m[0]), abs(m[1])) > HALF + 600.0:
                    continue
                if any(math.hypot(m[0] - cx * 100.0, m[1] - cy * 100.0) < w * 50.0 + 230.0 for _i, _k, (cx, cy), w in self.crossings):
                    continue
                self.navboxes.append([m[0], m[1], math.hypot(b[0] - a[0], b[1] - a[1]) / 2.0 + 40.0, half * 0.62,
                                      math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])), -300.0, 60.0])
        # one sheet of tiles that touch but never overlap (overlaps show as seams), only where the streams are: the open cuts and
        # the old craters are deeper than the water's level and must stay dry
        dry = (self.d_stream > 2600.0) & (self.dug < 0.01)
        if float(self.Z[dry].min()) < WATER_Z + 15.0:
            self.issues.append("ground away from the streams is as low as the water (%.0f cm)" % self.Z[dry].min())
        low = self.Z < WATER_Z + 12.0
        wet, pit = low & (self.d_stream <= 2600.0) & (self.dug < 0.01), low & (self.dug >= 0.01)

        def part(i, j, ni, nj):
            """Quadtree over the vertex grid: i, j the north west vertex, ni x nj quads."""
            box = (slice(i, i + ni + 1), slice(j, j + nj + 1))
            if not wet[box].any():
                return
            if pit[box].any() and max(ni, nj) > 7:
                hi, hj = ni // 2, nj // 2
                for di, mi in ((0, hi), (hi, ni - hi)):
                    for dj, mj in ((0, hj), (hj, nj - hj)):
                        part(i + di, j + dj, mi, mj)
                return
            if pit[box].any():
                self.issues.append("water would stand in a pit near a stream")
            self.water.append([SIZE / 2.0 - (i + ni / 2.0) * QUAD_CM, -SIZE / 2.0 + (j + nj / 2.0) * QUAD_CM, ni * QUAD_CM, nj * QUAD_CM, 0.0])
        for i in range(0, V - 1, 126):
            for j in range(0, V - 1, 126):
                part(i, j, 126, 126)
        for fid, (x, y) in K.captures().items():
            self.probes.append({"name": fid, "at": [x * 100.0, y * 100.0], "tol": 1300.0})
        for n in self.nodes:
            self.probes.append({"name": "node " + n["label"], "at": [n["x"], n["y"]], "tol": 900.0})
        for name, _bp, (x, y), _yaw, _r in K.forts():
            self.probes.append({"name": "gun pit " + name, "at": [x * 100.0, y * 100.0], "tol": 1500.0})
        for name, (x, y) in self.starts.items():
            self.probes.append({"name": name, "at": [x, y], "tol": 300.0})

    # ---- paint --------------------------------------------------------------------------------------------------
    def build_layers(self):
        """Broad masks say where a ground belongs, noise brushes (ku_brushes.py) draw its rim and its strays. A weight under
        about 0.3 does not show as ground of its own: the shader reads it as a stain (damp, soot, chalk dust), so a soft halo
        round a hard body is wanted."""
        gx, gy = np.gradient(self.Z, QUAD_CM)
        slope = np.degrees(np.arctan(np.hypot(gx, gy)))
        slope = ndimage.gaussian_filter(slope, 1.2)
        soft = ndimage.gaussian_filter(self.Z, 6.0)
        sx, sy = np.gradient(soft, QUAD_CM)
        down = np.degrees(np.arctan2(-sy, sx))                                  # yaw straight downhill (rows run south)
        n1, n2, n3 = fbm(71, 70.0, 3), fbm(72, 22.0, 3), fbm(73, 8.0, 2)
        W = {k: np.zeros(SHAPE) for k in LAYERS}
        cm = lambda pts: [(x * 100.0, y * 100.0) for x, y in pts]
        coat = lambda seed: Canvas(SHAPE, SIZE, QUAD_CM, seed)
        wind = WIND_YAW

        def lay(name, w):
            w = np.clip(w, 0.0, 1.0)
            for k in LAYERS:
                W[k] *= 1.0 - w
            W[name] += w
        lay("KU_DeadSteppe", np.ones(SHAPE))
        in_play = (np.abs(X) < HALF + 3000.0) & (np.abs(Y) < HALF + 3000.0)
        quiet = in_play & (self.hill < 0.05) & (self.d_stream > 3500.0) & (self.d_road > 2500.0) & (self.d_track > 1800.0)

        # the open steppe: a few long wind scars where the thatch has blown off, far apart
        c = coat(301)
        c.scatter("bristle", quiet, 30, 1700.0, yaw=wind, aspect=2.8, strength=(0.8, 1.0), apart=6200.0, turn=12.0)
        lay("KU_Chernozem", np.maximum(c.a * 0.70, smoothstep(0.02, 0.4, ndimage.gaussian_filter(c.a, 6.0)) * 0.14))

        # old field strips: the drill rows run out unevenly at the ends, the steppe eats in from the sides and in patches
        for q, (pts, yaw) in enumerate(self.stubble_rows()):
            m = mask(cm(pts))
            short = 100.0 * min(math.dist(pts[k], pts[(k + 1) % len(pts)]) for k in range(len(pts)))      # cm: small fields get small bites
            d = ndimage.distance_transform_edt(m) - ndimage.distance_transform_edt(~m)
            a = math.radians(yaw)
            gi, gj = np.gradient(ndimage.gaussian_filter(d, 3.0))
            end = np.abs(gi * math.cos(a) - gj * math.sin(a)) > 0.72 * np.hypot(gi, gj)     # rims the rows run into
            c = coat(310 + q)
            c.a[...] = smoothstep(1.0, 6.0, d + (n2 - 0.5) * 9.0)
            c.border("bristle", m, 950.0, 420.0, yaw=yaw, out=100.0, aspect=1.5, strength=(0.8, 1.0), turn=3.0, where=end)
            c.border("bristle", m, 1000.0, 700.0, yaw=yaw, out=60.0, aspect=3.4, strength=(0.7, 1.0), share=0.6, turn=2.0, where=~end)
            c.border("bristle", m, 1100.0, 800.0, yaw=yaw, out=-120.0, aspect=3.4, strength=(0.8, 1.0), share=0.6, turn=2.0, erase=True, where=~end)
            c.border("torn", m, min(780.0, short * 0.11), 900.0, out=-60.0, strength=(0.8, 1.0), share=0.55, turn=180.0, erase=True, where=end)
            corner = m & (d < 16.0) & (ndimage.uniform_filter(m.astype(float), 41) < 0.46)
            c.scatter("torn", corner, 4, min(900.0, short * 0.15), strength=(0.9, 1.0), apart=700.0, turn=180.0, erase=True)
            # bays, not holes: chains of overlapping bites that start at the rim and follow the rows
            rim = np.argwhere(m & end & (d > 1.0) & (d < 4.0))
            for i, j in rim[c.rng.choice(len(rim), int(m.sum() / 2300), replace=False)]:
                x, y = SIZE / 2.0 - i * QUAD_CM, -SIZE / 2.0 + j * QUAD_CM
                cx, cy = float(X[m].mean()) - x, float(Y[m].mean()) - y
                sgn = 1.0 if cx * math.cos(a) + cy * math.sin(a) > 0.0 else -1.0
                r = min(c.rng.uniform(550.0, 1000.0), short * 0.14)
                for _k in range(int(c.rng.integers(2, 4))):
                    c.stamp("torn", x, y, r, c.rng.uniform(0, 360), 1.0, c.rng.uniform(0.7, 1.0), erase=True)
                    c.stamp("bristle", x, y, r * 1.6, yaw, 2.2, 1.0, erase=True)
                    side = c.rng.normal() * 260.0
                    x, y, r = x + sgn * math.cos(a) * r * 0.9 - math.sin(a) * side, y + sgn * math.sin(a) * r * 0.9 + math.cos(a) * side, r * 0.82
            c.scatter("bristle", m & (d > 5.0), max(3, int(m.sum() / 700)), 1500.0, yaw=yaw, aspect=3.4, strength=(0.6, 1.0), apart=1200.0, turn=1.5, erase=True)
            side = np.argwhere(m & ~end & (d > 0.0) & (d < 3.0))                  # the long sides are not ruled lines either
            for i, j in side[c.rng.choice(len(side), 6, replace=False)]:
                c.stamp("torn", SIZE / 2.0 - i * QUAD_CM, -SIZE / 2.0 + j * QUAD_CM, min(850.0, short * 0.12), yaw, 1.8, c.rng.uniform(0.7, 1.0), erase=True)
            thin = ndimage.gaussian_filter(c.a, 2.6)                              # rows thin out over 3-5 m before the grass has won
            c.a[...] = np.where(d < 14.0, 0.45 * c.a + 0.55 * np.minimum(thin * 1.15, 1.0), c.a)
            self.field = np.maximum(getattr(self, "field", 0.0), c.a)
            lay("KU_Stubble", c.a * (0.62 + 0.36 * smoothstep(0.30, 0.6, n1)))

        # hills: chalk breaks out under the crown and washes down in tongues; torn black soil gathers at the foot
        c = coat(330)
        h = self.hill + (n3 - 0.5) * 0.10
        body = smoothstep(7.0, 13.0, slope + (n2 - 0.5) * 9.0) * smoothstep(0.22, 0.48, self.hill) * smoothstep(0.46, 0.64, n1 * 0.45 + n2 * 0.55)
        crown = smoothstep(0.66, 0.78, h) * (1.0 - smoothstep(0.84, 0.95, h)) * smoothstep(0.42, 0.58, n2 * 0.6 + n3 * 0.4)
        c.a[...] = np.maximum(body * 0.85, crown * 0.75)
        big = ndimage.maximum_filter(self.Z, size=81) > 1000.0                    # the two hills; the kurgan keeps its grass
        flank = big & (self.hill > 0.42) & (self.hill < 0.74) & (slope > 6.0)
        c.scatter("fingers", flank * (0.06 + smoothstep(0.42, 0.62, n1 * 0.5 + n2 * 0.5)), 70, 1150.0, yaw=down, aspect=1.7, strength=(0.7, 1.0), apart=850.0, turn=18.0)
        c.scatter("scab", big & (self.hill > 0.12) & (self.hill < 0.55) & (slope > 4.0), 46, 700.0, strength=(0.7, 1.0), apart=1100.0)
        c.scatter("torn", flank, 26, 720.0, strength=(0.8, 1.0), apart=1600.0, erase=True)          # grass that held on
        c.scatter("bristle", flank, 40, 1000.0, yaw=down, aspect=2.4, strength=(0.7, 1.0), apart=1100.0, turn=10.0, erase=True)
        halo = smoothstep(0.02, 0.6, ndimage.gaussian_filter(c.a, 5.0)) * 0.22                       # chalk dust on the grass round it
        dust = 1.0 - 0.74 * smoothstep(0.3, 0.6, ndimage.gaussian_filter(self.field, 2.0))         # on ploughed ground it is only washed in
        lay("KU_Chalk", np.maximum(c.a, halo * (self.hill > 0.03)) * dust)
        c = coat(331)
        clear = smoothstep(500.0, 1100.0, self.d_track) * smoothstep(900.0, 1600.0, self.d_road)        # tracks and burns stay legible
        for x, y, r in K.burns():
            clear = clear * smoothstep(0.8, 1.1, np.hypot(X - x * 100.0, Y - y * 100.0) / (r * 100.0))
        foot = big & (self.hill > 0.03) & (self.hill < 0.16)
        c.scatter("torn", foot * clear * smoothstep(0.42, 0.6, n2 * 0.75 + n1 * 0.25), 16, 900.0, strength=(0.55, 0.8), apart=1900.0)
        c.scatter("fingers", big & (self.hill > 0.15) & (self.hill < 0.32) & (slope > 5.0), 30, 1100.0, yaw=down, aspect=1.7, strength=(0.5, 0.9), apart=1700.0, turn=14.0)
        c.scatter("torn", big & (self.hill > 0.93), 9, 620.0, strength=(0.5, 0.8), apart=1500.0)            # trodden crowns
        c.a *= 0.35 + 0.65 * clear
        lay("KU_Chernozem", np.maximum(c.a * 0.46, smoothstep(0.05, 0.5, ndimage.gaussian_filter(c.a, 4.0)) * 0.16))

        # trenches: a thrown bank, heavier in places, with clods well clear of it
        c = coat(332)
        for pts in K.trenches():
            line = curve(pts)
            d, _i, _p = field(cm(pts))
            c.a[...] = np.maximum(c.a, (1.0 - smoothstep(230.0, 480.0, d + (n3 - 0.5) * 260.0)) * 0.85)
            c.stroke("torn", line, 430.0, 330.0, scatter=170.0, turn=180.0, strength=(0.7, 1.0))
            c.stroke("spatter", line, 780.0, 620.0, scatter=300.0, turn=180.0, strength=(0.7, 1.0), skip=0.35)
        lay("KU_Chernozem", np.maximum(c.a * 0.88, smoothstep(0.02, 0.5, ndimage.gaussian_filter(c.a, 3.5)) * 0.18))

        # the road's shoulders: churned to different depths, wheels that left it, then grass right up to the edge again
        c = coat(333)
        for pts in self.roads:
            c.stroke("torn", pts, 820.0, 560.0, scatter=190.0, turn=180.0, strength=(0.8, 1.0), skip=0.2)
            c.stroke("bristle", pts, 1700.0, 800.0, scatter=430.0, turn=7.0, aspect=3.2, strength=(0.8, 1.0), skip=0.2)
            c.stroke("spatter", pts, 800.0, 2300.0, scatter=300.0, turn=180.0, strength=(0.6, 0.9), skip=0.3)
        near = 1.0 - smoothstep(260.0, 560.0, self.d_road + (n3 - 0.5) * 520.0 + (n2 - 0.5) * 260.0)
        c.a *= 1.0 - smoothstep(700.0, 1300.0, self.d_road)
        lay("KU_Chernozem", np.maximum(np.maximum(c.a, near) * 0.62, smoothstep(0.02, 0.5, ndimage.gaussian_filter(c.a, 4.0)) * 0.15))

        open_end = np.full(SHAPE, 1.0e9)                                       # a track that leads nowhere thins out over its last metres
        for pts in K.tracks().values():
            for ex, ey in (pts[0], pts[-1]):
                joins = any(q is not pts and min(math.hypot(qx - ex, qy - ey) for qx, qy in q) < 15.0 for q in K.tracks().values() if q != pts)
                if self.at(self.d_road, ex * 100.0, ey * 100.0) > 700.0 and not joins:
                    open_end = np.minimum(open_end, np.hypot(X - ex * 100.0, Y - ey * 100.0))
        c = coat(334)
        for pts in self.tracks.values():
            c.stroke("bristle", pts, 1100.0, 330.0, scatter=80.0, turn=4.0, aspect=2.4, strength=(0.8, 1.0), skip=0.2)
            c.stroke("torn", pts, 520.0, 640.0, scatter=170.0, turn=180.0, strength=(0.8, 1.0), skip=0.3)
        lay("KU_Chernozem", np.maximum(c.a, (1.0 - smoothstep(150.0, 400.0, self.d_track + (n3 - 0.5) * 300.0)) * 0.9) * 0.72 *
            smoothstep(300.0, 2000.0, open_end + (n3 - 0.5) * 900.0))

        c = coat(335)
        for hx, hy in self.starts.values():                                   # worn HQ yard: a hint, not a disc
            yard = np.hypot(X - hx, Y - hy) < 4600.0
            c.scatter("bristle", yard, 6, 1500.0, aspect=2.6, strength=(0.5, 0.9), apart=2200.0)
        lay("KU_Chernozem", c.a * 0.26)                                       # a stain, never open ground: dark blots read as dirt here

        # streams: a bank that is a cut edge here and a trodden bog there
        bog = smoothstep(0.52, 0.74, n1 * 0.4 + n2 * 0.6)
        c = coat(336)
        reach = 560.0 + 330.0 * bog + 260.0 * (n3 - 0.35)
        c.a[...] = 1.0 - smoothstep(0.80, 1.20, self.d_stream / np.maximum(reach, 420.0))
        shore = c.a.copy()
        for pts in self.streams:
            for side in (-1.0, 1.0):
                c.stroke("torn", pts, 900.0, 520.0, scatter=90.0, side=side * 700.0, turn=14.0, aspect=2.4, strength=(0.35, 0.65), skip=0.3)
                c.stroke("bristle", pts, 1300.0, 900.0, scatter=170.0, side=side * 860.0, turn=6.0, aspect=3.2, strength=(0.6, 1.0), skip=0.35)
        damp = (1.0 - smoothstep(700.0, 2400.0, self.d_stream - 500.0 * bog + (n3 - 0.5) * 500.0)) * 0.24
        c.a *= 1.0 - smoothstep(900.0, 1500.0, self.d_stream)
        lay("KU_WetMud", np.maximum(np.maximum(shore * 0.95, c.a * 0.62), damp) * (1.0 - self.dam))

        # a ford is a bar of white chalk stones under shallow water: the one pale stretch of the stream says "cross here"
        c, keep = coat(337), coat(338)
        bed = np.zeros(SHAPE)                                                  # 1 on the crossing itself, 0 up and down the stream
        for _id, kind, (x, y), w in self.crossings:
            if kind != "ford":
                continue
            x, y = x * 100.0, y * 100.0
            _d, i, p = min((field(s) for s in self.streams), key=lambda f: float(f[0][int((SIZE / 2 - x) / QUAD_CM), int((y + SIZE / 2) / QUAD_CM)]))
            k = int(i[int((SIZE / 2 - x) / QUAD_CM), int((y + SIZE / 2) / QUAD_CM)])
            t = p[min(k + 4, len(p) - 1)] - p[max(k - 4, 0)]
            along = math.degrees(math.atan2(t[1], t[0]))
            u = np.array([math.cos(math.radians(along)), math.sin(math.radians(along))])
            v = np.array([-u[1], u[0]])
            off = np.abs((X - x) * u[0] + (Y - y) * u[1]) + (n3 - 0.5) * 520.0 + (n2 - 0.5) * 300.0
            bed = np.maximum(bed, (1.0 - smoothstep(w * 26.0, w * 66.0, off)) * (np.hypot(X - x, Y - y) < 4000.0))
            for s in np.linspace(-1.0, 1.0, 7):                                # the bar itself, bank to bank
                q = np.array([x, y]) + v * s * 760.0 + u * c.rng.normal() * 170.0
                c.stamp("torn", q[0], q[1], w * 38.0 * c.rng.uniform(0.7, 1.15), c.rng.uniform(0, 360), 1.0, 1.0)
                c.stamp("scab", q[0], q[1], w * 38.0 * c.rng.uniform(0.8, 1.2), c.rng.uniform(0, 360), 1.0, 1.0)
            c.stamp("fingers", x + u[0] * w * 62.0, y + u[1] * w * 62.0, 1000.0, along, 1.0, 0.9)     # stones carried downstream
            c.stamp("fingers", x - u[0] * w * 52.0, y - u[1] * w * 52.0, 620.0, along + 180.0, 1.0, 0.8)
            for s in (-1.0, 1.0):                                              # grit and mud dragged up both banks by tracks
                for _k in range(9):
                    far = c.rng.uniform(0.0, 1.0)
                    q = np.array([x, y]) + v * s * (850.0 + 900.0 * far) + u * c.rng.normal() * (520.0 - 200.0 * far)
                    c.stamp("scab" if _k % 2 else "torn", q[0], q[1], c.rng.uniform(300.0, 480.0) * (1.0 - 0.35 * far), c.rng.uniform(0, 360), 1.0, 0.85 - 0.55 * far)
                for wheel in (-170.0, 170.0):                                  # and thins out into the two wheel lines
                    q = np.array([x, y]) + v * s * 1750.0 + u * wheel
                    c.stamp("bristle", q[0], q[1], 1100.0, along + 90.0, 5.0, 0.7)
                q = np.array([x, y]) + v * s * 1700.0
                keep.stamp("spatter", q[0], q[1], 1100.0, along, 1.0, 1.0)
                keep.stamp("bristle", q[0], q[1], 1500.0, along + 90.0, 2.0, 1.0)
        lay("KU_Chernozem", keep.a * 0.34 * smoothstep(650.0, 950.0, self.d_stream))
        core = self.ford * (1.0 - smoothstep(520.0, 900.0, self.d_stream + (n3 - 0.5) * 700.0)) * smoothstep(0.55, 0.9, self.ford + (n3 - 0.5) * 0.8)
        bar = np.maximum(core, c.a) * (0.12 + 0.88 * bed)
        wet = smoothstep(0.05, 0.5, ndimage.gaussian_filter(bar, 3.0))
        lay("KU_WetMud", wet * 0.45)                                           # wet gravel round the stones, not a white rim on grass
        lay("KU_Chalk", np.maximum(bar * (0.30 + 0.42 * n2), wet * 0.10))       # wet stones: never brighter than an objective

        # blight round the crystals, shell holes and burnt ground: soot in the middle, thrown and blown outwards
        c = coat(339)
        for _f, (rx, ry), res, _p in K.resources():
            if res == "radixite" and len(_p) < 10:
                rx, ry = rx * 100.0, ry * 100.0
                for _k in range(5):
                    a, r = c.rng.uniform(0, 2 * math.pi), c.rng.uniform(0.0, 800.0)
                    c.stamp("torn", rx + r * math.cos(a), ry + r * math.sin(a), c.rng.uniform(700.0, 1250.0), c.rng.uniform(0, 360), 1.0, c.rng.uniform(0.7, 1.0))
                for _k in range(3):                                           # blown with the wind, not a star of veins
                    r = c.rng.uniform(500.0, 1500.0)
                    c.stamp("bristle", rx + r * math.cos(math.radians(wind)), ry + r * math.sin(math.radians(wind)) + c.rng.normal() * 500.0, 1500.0, wind, 2.4, 0.8)
        lay("KU_Ash", np.maximum(c.a * 0.72, smoothstep(0.02, 0.5, ndimage.gaussian_filter(c.a, 7.0)) * 0.24))
        # old craters: the grass is back on the slopes; bare soil only in the gullies and on the slumped lip, silt on the floor
        lay("KU_DeadSteppe", smoothstep(0.25, 0.75, self.old + (n3 - 0.5) * 0.5 + (n2 - 0.5) * 0.3) * 0.96)     # no plough went through it: rows and chalk stop at the rim
        soil = coat(341)
        for x, y, r, _depth in K.craters():
            x, y, r = x * 100.0, y * 100.0, r * 100.0
            for _k in range(3 if r > 700.0 else 1):
                a = soil.rng.uniform(0, 2 * math.pi)
                soil.stamp("torn", x + r * 0.95 * math.cos(a), y + r * 0.95 * math.sin(a), r * 0.42, math.degrees(a), 1.0, soil.rng.uniform(0.6, 0.9))
        scar = np.maximum(smoothstep(0.15, 0.75, self.rills + (n3 - 0.5) * 0.25) * 0.62, soil.a * 0.42)
        lay("KU_Chernozem", np.maximum(scar, smoothstep(0.02, 0.5, ndimage.gaussian_filter(scar, 2.5)) * 0.20))
        # the ring that makes it a crater from the game camera: a dark bowl inside a worn, pale lip
        lay("KU_Chernozem", smoothstep(0.15, 0.95, self.wall * (0.55 + 0.75 * n2)) * 0.50)
        lay("KU_WetMud", smoothstep(0.25, 0.9, self.silt + (n3 - 0.5) * 0.7) * 0.34)
        lay("KU_Chalk", smoothstep(0.34, 1.05, self.lip * (0.25 + 0.55 * n3 + 0.75 * n2)) * 0.34)
        lay("KU_Chalk", smoothstep(0.35, 0.9, self.rills * (0.4 + n2)) * 0.16)                    # the subsoil shows in the deepest cuts

        # the crystal craters: burnt glassy soil in the bowl, blown out of it with the wind
        c = coat(342)
        for x, y, r, _depth in K.radixite_craters():
            x, y, r = x * 100.0, y * 100.0, r * 100.0
            d = np.hypot(X - x, Y - y) / r
            c.a[...] = np.maximum(c.a, (1.0 - smoothstep(0.45, 1.02, d + (n3 - 0.5) * 0.55 + (n2 - 0.5) * 0.4)) * 0.85)
            for _k in range(7):
                a, q = c.rng.uniform(0, 2 * math.pi), c.rng.uniform(0.6, 1.15) * r
                c.stamp("torn", x + q * math.cos(a), y + q * math.sin(a), r * c.rng.uniform(0.24, 0.4), c.rng.uniform(0, 360), 1.0, c.rng.uniform(0.6, 1.0))
        lay("KU_Ash", np.maximum(c.a * 0.74, smoothstep(0.02, 0.5, ndimage.gaussian_filter(c.a, 6.0)) * 0.22))

        # the open cuts: white chalk faces, a churned dark floor and haul road, spoil of both on the heaps
        c, dirt = coat(343), coat(344)
        for (cx, cy), la, lb, _d, heaps, sgn in K.mines():
            m = (np.abs(X / 100.0 - cx) < la + 24.0) & (np.abs(Y / 100.0 - cy) < lb + 24.0)
            edge = m & (self.cut_face > 0.3)
            c.scatter("scab", edge, 26, 330.0, strength=(0.7, 1.0), apart=260.0)
            dirt.scatter("torn", m & (self.cut_floor > 0.6), 14, 620.0, strength=(0.6, 0.95), apart=520.0)
            mx = cx + sgn * (la + 17.0)                                        # wheels carry the floor out of the ramp
            dirt.stamp("bristle", mx * 100.0, cy * 100.0, 1500.0, 0.0, 2.0, 0.8)
            dirt.scatter("spatter", m & (self.dug > 0.02) & (self.cut_floor < 0.3), 8, 700.0, strength=(0.5, 0.9), apart=800.0)
            for hx, hy, r, _h in heaps:
                for _k in range(9):
                    a = c.rng.uniform(0, 360)
                    q = r * c.rng.uniform(20.0, 75.0)
                    (c if _k % 2 else dirt).stamp("fingers", (cx + hx) * 100.0 + q * math.cos(math.radians(a)), (cy + hy) * 100.0 + q * math.sin(math.radians(a)), r * 38.0, a, 1.7, c.rng.uniform(0.7, 1.0))
        lay("KU_Chernozem", np.maximum(np.maximum(self.cut_floor * 0.35, dirt.a * 0.45), np.maximum(self.spoil * 0.60, self.tread * 0.85)))
        # the floor is broken chalk trodden into the soil. No KU_Ash here: that ground has moss in it and turned the floor olive
        lay("KU_Chernozem", self.cut_floor * 0.80)
        lay("KU_Chalk", self.cut_floor * (0.26 + 0.42 * smoothstep(0.34, 0.66, n3 * 0.55 + n2 * 0.45)) * (1.0 - 0.45 * dirt.a))
        lay("KU_Chalk", np.maximum(np.maximum(smoothstep(0.3, 0.8, self.cut_face * (0.55 + 0.9 * n2) + (n3 - 0.5) * 0.9) * 0.92, np.maximum(c.a * 0.8, self.tread * smoothstep(0.40, 0.62, n3 * 0.6 + n2 * 0.4) * 0.75)),
                                   smoothstep(0.02, 0.6, ndimage.gaussian_filter(np.maximum(self.cut_face, c.a), 4.0)) * 0.22) * (1.0 - 0.8 * self.cut_floor))

        # the village: trodden yards, worn bare where people walked, and the plots' own soot is left to the burnt houses
        c = coat(345)
        for pts in V_.YARDS:
            m = mask(cm(pts))
            r = min(700.0, 45.0 * math.sqrt(max(1.0, m.sum())))
            c.scatter("torn", m, max(3, int(m.sum() / 40)), r, strength=(0.5, 0.95), apart=r * 0.6)
            c.scatter("bristle", m, max(2, int(m.sum() / 90)), r * 1.4, yaw=wind, aspect=2.2, strength=(0.5, 0.9), apart=r)
        for pts in V_.PATHS:
            c.stroke("torn", curve(pts), 230.0, 210.0, scatter=60.0, turn=180.0, strength=(0.6, 0.95), skip=0.15)
        lay("KU_Chernozem", np.maximum(c.a * 0.78, smoothstep(0.02, 0.5, ndimage.gaussian_filter(c.a, 5.0)) * 0.30))
        c = coat(346)                                                          # trodden ground in and behind the gun pits
        for _n, _bp, (x, y), yaw, r in K.forts():
            b = math.radians(yaw)
            for back, size in ((0.0, r * 1.5), (r + 2.0, r * 0.9)):
                c.stamp("torn", (x - back * math.cos(b)) * 100.0, (y - back * math.sin(b)) * 100.0, size * 100.0, c.rng.uniform(0, 360), 1.0, 0.95)
            c.stamp("bristle", (x - (r + 9.0) * math.cos(b)) * 100.0, (y - (r + 9.0) * math.sin(b)) * 100.0, 900.0, yaw, 2.4, 0.8)
        lay("KU_Chernozem", np.maximum(c.a * 0.58, smoothstep(0.02, 0.5, ndimage.gaussian_filter(c.a, 4.0)) * 0.16))
        c = coat(340)
        for x, y, r in K.burns():
            x, y, r = x * 100.0, y * 100.0, r * 100.0
            spot = np.hypot(X - x, Y - y) < r * 0.75
            c.scatter("torn", spot, 9, r * 0.36, strength=(0.6, 0.95), apart=r * 0.28)
            c.scatter("bristle", np.hypot(X - x - r * 0.4 * math.cos(math.radians(wind)), Y - y - r * 0.4 * math.sin(math.radians(wind))) < r, 11, r * 0.55, yaw=wind,
                      aspect=2.6, strength=(0.6, 0.95), apart=r * 0.22, turn=9.0)       # the fire ran with the wind
        lay("KU_Ash", np.maximum(c.a * 0.75, smoothstep(0.02, 0.5, ndimage.gaussian_filter(c.a, 5.0)) * 0.22))
        total = sum(W.values())
        out = {k: np.round(W[k] / total * 255.0) for k in LAYERS}
        fix = 255.0 - sum(out.values())
        big = np.argmax(np.stack([out[k] for k in LAYERS]), 0)
        for i, k in enumerate(LAYERS):
            out[k] = (out[k] + np.where(big == i, fix, 0.0)).astype(np.uint8)
        self.W, self.slope = out, slope

    @staticmethod
    def stubble_rows():
        """[(outline in m, row yaw)]: the rows' yaw as the landscape shader has it (KU_StubbleField0..2, nearest field or its twin)."""
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "Kursk", "Landscape"))
        import ku_landscape_build as LB
        fields = [LB.P["KU_StubbleField%d" % i][0] for i in range(3)]
        out = []
        for pts in K.stubble():
            cx, cy = sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts)
            yaw = min(fields, key=lambda f: min(math.hypot(cx - f[0], cy - f[1]), math.hypot(cx + f[0], cy + f[1])))[2]
            out.append((pts, yaw))
        return out

    # ---- checks -------------------------------------------------------------------------------------------------
    def check(self):
        C = 50.0
        N = int(2 * HALF / C)
        img = Image.new("L", (N, N), 0)
        dr = ImageDraw.Draw(img)
        for cx, cy, hx, hy, yaw, _a, _b in self.navboxes:
            c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            quad = [(cx + sx * hx * c - sy * hy * s, cy + sx * hx * s + sy * hy * c) for sx, sy in ((1, 1), (1, -1), (-1, -1), (-1, 1))]
            dr.polygon([((y + HALF) / C, (HALF - x) / C) for x, y in quad], fill=1)
        blocked = np.asarray(img) > 0
        qi = np.clip(((SIZE / 2.0 - (HALF - (np.arange(N) + 0.5) * C)) / QUAD_CM).astype(int), 0, V - 2)
        qj = np.clip((((-HALF + (np.arange(N) + 0.5) * C) + SIZE / 2.0) / QUAD_CM).astype(int), 0, V - 2)
        blocked = blocked | (self.slope[np.ix_(qi, qj)] > 38.0)
        blocked[0, :] = blocked[-1, :] = blocked[:, 0] = blocked[:, -1] = True
        dist = ndimage.distance_transform_edt(~blocked) * C
        lines = []
        for sname, (hx, hy) in self.starts.items():
            for cname, rad in CLASSES:
                lab, _ = ndimage.label(dist > rad)
                home = lab[int((HALF - hx) / C), int((hy + HALF) / C)]
                for p in self.probes:
                    i, j, k = int((HALF - p["at"][0]) / C), int((p["at"][1] + HALF) / C), int(p["tol"] / C)
                    if home == 0 or not (lab[max(0, i - k):i + k, max(0, j - k):j + k] == home).any():
                        self.issues.append("%s cannot reach %s from %s" % (cname, p["name"], sname))
        for sname, (hx, hy) in self.starts.items():
            r = self.d_start * 0 + np.hypot(X - hx, Y - hy)
            flat = (r < 8800.0) & (self.dug < 0.01)                            # the crater and the open cut are meant to be there
            zz = self.Z[flat]
            lines.append("%s build ground %.0f..%.0f cm, max slope %.1f deg, dug out %.0f%%" % (sname, zz.min(), zz.max(), self.slope[flat].max(), 100.0 * (self.dug[r < 8800.0] > 0.01).mean()))
            if zz.max() - zz.min() > 90.0:
                self.issues.append("%s build ground is not level" % sname)
        for c in self.captures:
            r = np.hypot(X - c["x"], Y - c["y"])
            zz = self.Z[r < 1800.0]
            lines.append("%s top within 18 m: %.0f..%.0f cm" % (c["label"], zz.min(), zz.max()))
            if zz.max() - zz.min() > 70.0:
                self.issues.append("%s top is not level" % c["label"])
        for name, pts in list(self.tracks.items()) + [("road_%d" % i, r) for i, r in enumerate(self.roads)]:
            pp = resample(pts, 400.0)
            zz = [self.z(*p) for p in pp]
            g = max(abs(b - a) / 400.0 for a, b in zip(zz, zz[1:])) * 100.0
            lines.append("%s: %.0f m, steepest 4 m %.0f%%" % (name, 4.0 * len(pp), g))
            if g > 25.0:
                self.issues.append("%s too steep: %.0f%%" % (name, g))
        twin = np.abs(self.Z - self.Z[::-1, ::-1])
        lines.append("half against half: max height difference %.0f cm" % twin[(np.abs(X) < HALF) & (np.abs(Y) < HALF)].max())
        lines.append("slope over 25 deg: %.2f%% of the play area" % (100.0 * (self.slope[(np.abs(X) < HALF) & (np.abs(Y) < HALF)] > 25.0).mean()))
        self.report = lines
        return not self.issues

    # ---- output -------------------------------------------------------------------------------------------------
    @staticmethod
    def grid(a):
        return a[::-1, :].T                                                   # file: row = Y from west, column = X from south

    def write(self, dress):
        os.makedirs(OUT, exist_ok=True)
        out = OUT.replace("\\", "/")
        files = {"height": out + "/KU_height.raw", "layers": {k: out + "/KU_layer_%s.raw" % k for k in LAYERS}}
        np.ascontiguousarray(np.clip(np.round(32768.0 + self.grid(self.Z) * 1.28), 0, 65535).astype("<u2")).tofile(files["height"])
        for k in LAYERS:
            np.ascontiguousarray(self.grid(self.W[k])).tofile(files["layers"][k])
        hq = self.starts["hq_1"]
        layout = {"map": MAP_PATH, "landscape": {"components_x": COMPONENTS, "components_y": COMPONENTS, "quads_per_component": QUADS,
                                                 "quad_cm": QUAD_CM, "verts_x": V, "verts_y": V, "size_x": SIZE, "size_y": SIZE,
                                                 "corner": [-SIZE / 2.0, -SIZE / 2.0]},
                  "bounds": {"xmin": -HALF, "xmax": HALF, "ymin": -HALF, "ymax": HALF},
                  "z_range": [float(self.Z.min()), float(self.Z.max())], "starts": self.starts, "nodes": self.nodes,
                  "captures": self.captures, "layers": LAYERS, "files": files, "regions": [], "paths": [], "water_z": WATER_Z,
                  "features": [{"id": "hq", "kind": "player_start", "points": [list(hq)]}], "probes": self.probes}
        json.dump(layout, open(out + "/KU_layout.json", "w"), indent=1)
        dress.update(navboxes=self.navboxes, water=self.water)
        json.dump(dress, open(out + "/KU_dress.json", "w"))
        np.save(out + "/Z.npy", self.Z.astype(np.float32))
        text = "\n".join(self.report + ["ISSUES: %d" % len(self.issues)] + self.issues)
        open(out + "/check.txt", "w").write(text)
        print(text)

    def preview(self, dress):
        col = {"KU_DeadSteppe": (150, 134, 98), "KU_Chernozem": (58, 48, 40), "KU_Stubble": (120, 98, 66), "KU_Chalk": (196, 190, 174),
               "KU_WetMud": (66, 58, 46), "KU_Ash": (74, 72, 72)}
        rgb = sum(self.W[k][:, :, None] / 255.0 * np.array(col[k])[None, None, :] for k in LAYERS)
        gx, gy = np.gradient(ndimage.gaussian_filter(self.Z, 0.8), QUAD_CM)
        nz = 1.0 / np.sqrt(gx ** 2 + gy ** 2 + 1.0)
        az, el = math.radians(-60.0), math.radians(24.0)                       # low sun from the west north west
        light = (gx * math.cos(az) * math.cos(el) - gy * math.sin(az) * math.cos(el) + math.sin(el)) * nz / math.sin(el)
        rgb = rgb * np.clip(light, 0.25, 1.9)[:, :, None]
        wet = (self.Z < WATER_Z) & (self.dug < 0.01)
        rgb[wet] = rgb[wet] * 0.3 + np.array((70, 92, 100)) * 0.7
        img = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).resize((V * 2, V * 2), Image.BILINEAR)
        dr = ImageDraw.Draw(img)

        def px(x, y):
            a, b = vpx(x, y)
            return a * 2.0, b * 2.0
        for sp in dress["splines"]:
            c = {"road": (120, 112, 104), "track": (92, 78, 60), "trench": (24, 18, 14), "fence": (180, 160, 120), "field": (230, 200, 90)}.get(sp["kind"], (0, 255, 255))
            dr.line([px(*p) for p in (sp["pts"] + sp["pts"][:1] if sp["kind"] == "field" else sp["pts"])], fill=c, width={"road": 14, "track": 6, "trench": 8}.get(sp["kind"], 2))
        for p in dress["props"]:
            x, y = px(p["x"], p["y"])
            r = max(2.0, p.get("r", 200.0) / 50.0)
            dr.ellipse([x - r, y - r, x + r, y + r], outline=p.get("col", (255, 210, 60)))
        for n in self.nodes:
            x, y = px(n["x"], n["y"])
            dr.ellipse([x - 6, y - 6, x + 6, y + 6], fill=(170, 60, 220) if n["kind"] == "radixite" else (90, 160, 220))
        for c in self.captures:
            x, y = px(c["x"], c["y"])
            dr.rectangle([x - 9, y - 9, x + 9, y + 9], outline=(255, 255, 255), width=3)
        for x, y in self.starts.values():
            a, b = px(x, y)
            dr.ellipse([a - 180, b - 180, a + 180, b + 180], outline=(80, 160, 255))
        dr.rectangle([px(HALF, -HALF), px(-HALF, HALF)], outline=(255, 255, 255))
        img.save(os.path.join(OUT, "preview.png"))


def hash_yaw(x, y):
    return round((abs(math.sin(x * 0.0131 + y * 0.0177)) * 43758.5453) % 1.0 * 360.0, 1)


def main():
    import ku_dress
    g = Gen()
    g.build_heights()
    g.build_gameplay()
    g.build_layers()
    dress = ku_dress.build(g)
    ok = g.check()
    g.write(dress)
    g.preview(dress)
    import ku_vegetation
    ku_vegetation.preview(*g.plan, OUT + "/vegetation_plan.png")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
