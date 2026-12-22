"""Heights, landscape paint, stream water, nav blockers and gameplay layout for SK_Kursk (2v2, 2026-12-22).

Every position comes from MapDesigner/Skirmish/Kursk/gen_kursk.py (metres, one authored half + its 180 degree turn).
Dressing (props, splines, decals) is in ku_dress.py. Writes Saved/SkirmishMaps/Kursk/terrain/{KU_height.raw,
KU_layer_<name>.raw, KU_layout.json, KU_dress.json, check.txt, preview*.png}; ku_map_build.py builds the map from them.

    python Source/Tools/SkirmishMaps/ku_terrain_gen.py

Unreal cm: x north, y east. Heights are point symmetric (both teams get the same ground); only noise under 25 cm is not.
Blocking: the streams (nav boxes on the bed between the crossings). Everything else is open ground.
"""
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

COMPONENTS, QUADS, QUAD_CM = K.COMPONENTS, 63, 100.0
V = COMPONENTS * QUADS + 1
SIZE = COMPONENTS * QUADS * QUAD_CM
SHAPE = (V, V)
HALF = K.HALF * 100.0
LAYERS = ["KU_DeadSteppe", "KU_Chernozem", "KU_Stubble", "KU_Chalk", "KU_WetMud", "KU_Ash"]
CLASSES = (("infantry", 45.0), ("light", 130.0), ("medium", 170.0), ("heavy", 210.0))
WATER_Z = -55.0                          # the streams' level everywhere (cm); land beside them starts at 0
RES = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/"
SUPPLY = "/Game/RTS_Survival/Blueprints/Environment/SupplyPoint/BP_SupplyPoint_TowerCrane"
X = (SIZE / 2.0 - np.arange(V) * QUAD_CM)[:, None] * np.ones((1, V))
Y = (-SIZE / 2.0 + np.arange(V) * QUAD_CM)[None, :] * np.ones((V, 1))


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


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
        for x, y, r, depth in K.craters():                                     # shallow dishes: tanks drive through
            d = np.hypot(X - x * 100.0, Y - y * 100.0) / (r * 100.0)
            Z = Z - depth * 100.0 * (1.0 - smoothstep(0.25, 1.0, d)) + depth * 28.0 * np.exp(-((d - 1.12) / 0.22) ** 2)
        Z = np.where(self.d_stream < 1600.0, Z * smoothstep(500.0, 1600.0, self.d_stream), Z)
        for name, pts in self.tracks.items():                                  # graded track beds up the hills
            Z = self.bed(Z, pts, 300.0 if "hill" not in name else 420.0, 500.0, K.TRACK_GRADE)
        for pts in self.roads:
            Z = self.bed(Z, pts, 420.0, 450.0, 0.07, lift=22.0)
        Z = self.carve(Z)
        Z = Z + (fbm(41, 9.0, 2) - 0.5) * 22.0 * (1.0 - smoothstep(0.6, 0.0, self.d_start / 9000.0)) * (self.d_road > 500.0) * (self.d_stream > 900.0)
        edge = np.maximum(np.abs(X), np.abs(Y)) - HALF                         # outside the play area the steppe rolls on
        Z = Z + np.clip(sym(fbm(52, 120.0, 2)) - 0.35, 0.0, 1.0) * 1100.0 * smoothstep(500.0, 8000.0, edge) * smoothstep(900.0, 5000.0, self.d_stream)
        self.Z = Z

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
        # one plane under the whole map: overlapping planes show as seams, and nothing but the streams lies this low
        dry = self.d_stream > 2600.0
        if float(self.Z[dry].min()) < WATER_Z + 15.0:
            self.issues.append("ground away from the streams is as low as the water (%.0f cm)" % self.Z[dry].min())
        self.water.append([0.0, 0.0, SIZE, SIZE, 0.0])
        for fid, (x, y) in K.captures().items():
            self.probes.append({"name": fid, "at": [x * 100.0, y * 100.0], "tol": 1300.0})
        for n in self.nodes:
            self.probes.append({"name": "node " + n["label"], "at": [n["x"], n["y"]], "tol": 900.0})
        for name, (x, y) in self.starts.items():
            self.probes.append({"name": name, "at": [x, y], "tol": 300.0})

    # ---- paint --------------------------------------------------------------------------------------------------
    def build_layers(self):
        gx, gy = np.gradient(self.Z, QUAD_CM)
        slope = np.degrees(np.arctan(np.hypot(gx, gy)))
        slope = ndimage.gaussian_filter(slope, 1.2)
        n1, n2, n3 = fbm(71, 70.0, 3), fbm(72, 22.0, 3), fbm(73, 8.0, 2)
        W = {k: np.zeros(SHAPE) for k in LAYERS}
        cover = np.ones(SHAPE)

        def lay(name, w):
            nonlocal cover
            w = np.clip(w, 0.0, 1.0)
            for k in LAYERS:
                W[k] *= 1.0 - w
            W[name] += w
        lay("KU_DeadSteppe", cover)
        for pts in K.stubble():                                               # old field strips, soft ragged edges
            m = mask([(x * 100.0, y * 100.0) for x, y in pts])
            d = ndimage.distance_transform_edt(m) - ndimage.distance_transform_edt(~m)
            lay("KU_Stubble", smoothstep(-2.0, 7.0, d + (n3 - 0.5) * 7.0 + (n2 - 0.5) * 16.0) * (0.55 + 0.4 * smoothstep(0.35, 0.6, n1)))
        lay("KU_Chalk", smoothstep(7.0, 13.0, slope + (n2 - 0.5) * 9.0) * smoothstep(0.18, 0.45, self.hill) *
            smoothstep(0.42, 0.62, n1 * 0.5 + n2 * 0.5) * 0.85)
        lay("KU_Chernozem", smoothstep(0.80, 0.98, self.hill + (n2 - 0.5) * 0.22) * 0.35)
        # height must read from straight above: a broken dark belt where the slope starts, broken chalk where the crown ends
        h = self.hill + (n3 - 0.5) * 0.10
        foot = smoothstep(0.02, 0.09, h) * (1.0 - smoothstep(0.13, 0.30, h)) * smoothstep(0.47, 0.68, n2 * 0.75 + n1 * 0.25)
        lay("KU_Chernozem", foot * 0.62)
        crown = smoothstep(0.66, 0.78, h) * (1.0 - smoothstep(0.84, 0.95, h)) * smoothstep(0.40, 0.56, n2 * 0.6 + n3 * 0.4)
        lay("KU_Chalk", crown * 0.8)
        for pts in K.trenches():
            d, _i, _p = field([(x * 100.0, y * 100.0) for x, y in pts])
            lay("KU_Chernozem", (1.0 - smoothstep(240.0, 760.0, d + (n3 - 0.5) * 520.0)) * 0.75)
        lay("KU_Chernozem", (1.0 - smoothstep(330.0, 760.0, self.d_road + (n3 - 0.5) * 420.0)) * 0.7)
        open_end = np.full(SHAPE, 1.0e9)                                       # a track that leads nowhere thins out over its last metres
        for pts in K.tracks().values():
            for ex, ey in (pts[0], pts[-1]):
                joins = any(q is not pts and min(math.hypot(qx - ex, qy - ey) for qx, qy in q) < 15.0 for q in K.tracks().values() if q != pts)
                if self.at(self.d_road, ex * 100.0, ey * 100.0) > 700.0 and not joins:
                    open_end = np.minimum(open_end, np.hypot(X - ex * 100.0, Y - ey * 100.0))
        lay("KU_Chernozem", (1.0 - smoothstep(180.0, 480.0, self.d_track + (n3 - 0.5) * 300.0)) * 0.6 * smoothstep(300.0, 2000.0, open_end + (n3 - 0.5) * 900.0))
        for hx, hy in self.starts.values():                                   # worn HQ yard: a hint, not a disc
            d = np.hypot(X - hx, Y - hy)
            lay("KU_Chernozem", smoothstep(0.50, 0.66, n2 * 0.6 + n1 * 0.4) * (1.0 - smoothstep(2500.0, 5200.0, d)) * 0.6)
        lay("KU_WetMud", (1.0 - smoothstep(480.0, 1150.0, self.d_stream + (n3 - 0.5) * 500.0)) * 0.95 * (1.0 - self.dam))
        # a ford is a bar of white chalk stones under shallow water: the one pale stretch of the stream says "cross here"
        lay("KU_Chalk", self.ford * (1.0 - smoothstep(560.0, 1250.0, self.d_stream + (n3 - 0.5) * 620.0)) * 0.92)
        for _f, (rx, ry), res, _p in K.resources():                           # blighted soil, uneven, so the crystals' disc has no rim
            if res == "radixite":
                dx, dy = X - rx * 100.0, Y - ry * 100.0
                th, seed = np.arctan2(dy, dx), abs(rx * 0.37 + ry * 0.61)
                lobe = 1.0 + 0.30 * np.sin(2.0 * th + seed) + 0.20 * np.sin(3.0 * th + seed * 2.3) + 0.12 * np.sin(5.0 * th + seed * 4.1)
                d = np.hypot(dx, dy) / lobe + (n2 - 0.5) * 2600.0 + (n3 - 0.5) * 1500.0
                lay("KU_Ash", (1.0 - smoothstep(300.0, 2100.0, d)) * 0.62)
        for x, y, r, _depth in K.craters():
            d = np.hypot(X - x * 100.0, Y - y * 100.0) / (r * 100.0)
            lay("KU_Ash", (1.0 - smoothstep(0.7, 1.5, d + (n3 - 0.5) * 0.7)) * 0.55)
        for x, y, r in K.burns():
            d = np.hypot(X - x * 100.0, Y - y * 100.0) / (r * 100.0)
            lay("KU_Ash", (1.0 - smoothstep(0.45, 1.1, d + (n2 - 0.5) * 0.9)) * 0.5)
        total = sum(W.values())
        out = {k: np.round(W[k] / total * 255.0) for k in LAYERS}
        fix = 255.0 - sum(out.values())
        big = np.argmax(np.stack([out[k] for k in LAYERS]), 0)
        for i, k in enumerate(LAYERS):
            out[k] = (out[k] + np.where(big == i, fix, 0.0)).astype(np.uint8)
        self.W, self.slope = out, slope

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
            zz = self.Z[r < 8800.0]
            lines.append("%s build ground %.0f..%.0f cm, max slope %.1f deg" % (sname, zz.min(), zz.max(), self.slope[r < 8800.0].max()))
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
        wet = (self.Z < WATER_Z)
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
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
