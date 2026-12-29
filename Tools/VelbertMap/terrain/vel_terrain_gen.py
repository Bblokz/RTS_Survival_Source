"""Terrain generator of Ger_Velbert: heights, paint layers, navigation boxes and a resolved layout, from MapDesigner layout decoy C.

    python Source/Tools/VelbertMap/terrain/vel_terrain_gen.py [quick]      bare terrain; vel_dress_gen.py runs it with the dressing on it

Reads  MapDesigner/MissionIdeas/decoy/decoy_C.layout.json (+X north, +Y east, cm) and VelbertMap/bridges/brg_plan.py
       (where bridges, stairs and ramps stand), V:/RR_Velbert/heath/wall_line.json (the lip of every rock wall: one hard step 120 cm behind it).
Writes V:/RR_Velbert/terrain/gen/: Ger_Velbert_height.raw, Ger_Velbert_layer_<Layer>.raw, Ger_Velbert_layout.json,
       ground_profile.json (for the other packages), height.npy, preview.png, preview_slope.png, routes.txt.
Work arrays: row = north..south, col = west..east, one value per landscape vertex (1 m).
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

ROOT = "D:/UE5Projects/RTS_Survival"
for folder in (os.path.join(ROOT, "MapDesigner"), os.path.join(ROOT, "Source", "Tools", "VelbertMap", "bridges")):
    sys.path.insert(0, folder)
import brg_plan as BRG  # noqa: E402
from mapdesigner.spec import Spec, dist_to_polyline  # noqa: E402

SPEC_FILE = os.path.join(ROOT, "MapDesigner", "MissionIdeas", "decoy", "decoy_C.layout.json")
WALLS = "V:/RR_Velbert/heath/wall_line_r6.json"
OUT = os.environ.get("VELBERT_GEN_OUT") or "V:/RR_Velbert/terrain/gen"
MAP = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert"

COMPONENTS_X = COMPONENTS_Y = 16          # 204 m past the play area north and south, 129 m east and west
QUADS, QUAD_CM = 63, 100.0
VX, VY = COMPONENTS_X * QUADS + 1, COMPONENTS_Y * QUADS + 1
SIZE_X, SIZE_Y = COMPONENTS_X * QUADS * QUAD_CM, COMPONENTS_Y * QUADS * QUAD_CM
SHAPE = (VX, VY)

LAYERS = ["VelBurnt", "VelGrass", "VelHeath", "VelField", "VelSlag", "VelGravel", "VelRoad", "VelSlate"]
LAYER_TRACE = 2                           # of 255: a component missing a layer renders washed pale

HILL, SPUR, STUMP, BED = 900.0, 900.0, 1000.0, -800.0
RIM_Z = 420.0                             # flat rim of the landscape, the horizon planes tuck under it
LIES = [((-400.0, -10800.0), (4900.0, 6900.0)), ((4200.0, 11200.0), (4900.0, 6900.0)), ((11000.0, 32000.0), (4010.0, 5560.0))]
# Places that moved after the layout was drawn: the scrap field lay on the high road and hid the village street (critic, round 4).
MOVED = {"metal": (-19750.0, -17800.0), "radixite_3": (17100.0, -17600.0)}       # field 3 stood in the way of wave 1, of ramp 2 and of the ways to the first howitzers (critic, round 6)
# Where the inspection column comes in and leaves: ground and navigation run on 26 m past the border, x0, x1, y0, y1.
CORRIDORS = {"east": (22800.0, 25000.0, 37400.0, 40100.0), "north": (29900.0, 32700.0, -16100.0, -13300.0)}
PURPLE_DEATH = [(22400.0, -12400.0), (22400.0, 8200.0), (24600.0, 30800.0)]          # 25 m round each: level, no tall props


def box_blur(a, r):
    return ndimage.uniform_filter(a.astype(np.float64), 2 * int(round(r)) + 1, mode="nearest") if r > 0 else a.astype(np.float64)


def soft(mask, r):
    return box_blur(box_blur(mask, r), r)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def noise(seed, wavelength_cells, shape=SHAPE):
    rng = np.random.default_rng(seed)
    n = max(2, int(math.ceil(max(shape) / wavelength_cells)) + 3)
    side = int(n * wavelength_cells)
    img = Image.fromarray(rng.random((n, n)).astype(np.float32), mode="F").resize((side, side), Image.BICUBIC)
    big = np.asarray(img, dtype=np.float64)[: shape[0], : shape[1]]
    return np.clip((big - big.mean()) / (big.std() + 1e-9) / 2.2, -1.0, 1.0)


def fbm(seed, wavelength_cells, octaves=3):
    total, amp, norm = 0.0, 1.0, 0.0
    for k in range(octaves):
        total = total + amp * noise(seed + 17 * k, max(2.0, wavelength_cells / (2 ** k)))
        norm += amp
        amp *= 0.5
    return total / norm


def resample(points, step):
    """[(point, unit tangent)] every step cm along a polyline."""
    pts, out, left = [np.asarray(p, float) for p in points], [], 0.0
    u = np.array([1.0, 0.0])
    for a, b in zip(pts[:-1], pts[1:]):
        d = b - a
        length = float(np.hypot(*d))
        if length < 1e-6:
            continue
        u, s = d / length, left
        while s < length:
            out.append((a + u * s, u))
            s += step
        left = s - length
    out.append((pts[-1], u))
    return out


def curve(points, step=250.0, passes=2):
    """Rounded copy of a polyline (Chaikin), ends kept."""
    pts = [np.asarray(p, float) for p in points]
    for _ in range(passes):
        new = [pts[0]]
        for a, b in zip(pts[:-1], pts[1:]):
            new += [a * 0.75 + b * 0.25, a * 0.25 + b * 0.75]
        pts = new + [pts[-1]]
    return [p for p, _ in resample(pts, step)]


def rectangles(mask, smallest=1):
    """Few rectangles (r0, r1, c0, c1; ends exclusive) that together cover exactly the true cells: the largest first."""
    left, out = mask.copy(), []
    while left.any():
        rows, cols = left.shape
        run, best = np.zeros(cols, int), (0, None)
        for r in range(rows):
            run = np.where(left[r], run + 1, 0)
            stack = []
            for c in range(cols + 1):
                h = run[c] if c < cols else 0
                start = c
                while stack and stack[-1][1] >= h:
                    start, height = stack.pop()
                    if height * (c - start) > best[0]:
                        best = (height * (c - start), (r - height + 1, r + 1, start, c))
                stack.append((start, h))
        if best[0] < smallest:
            break
        r0, r1, c0, c1 = best[1]
        left[r0:r1, c0:c1] = False
        out.append(best[1])
    return out


# centre, half size (north, east), turn, how much of the bumps stays: guns/for_others.md, workshop/for_terrain.md, cinema's lamp
LEVEL = [((23800.0, -21800.0), (1400.0, 2200.0), 0.0, 0.15), ((26600.0, 2500.0), (1400.0, 2200.0), 0.0, 0.15), ((27900.0, 26600.0), (1300.0, 2000.0), 0.0, 0.15),
         ((-20600.0, 29200.0), (650.0, 650.0), 0.0, 0.12), ((-7800.0, -5600.0), (800.0, 650.0), 110.0, 0.12), ((-25000.0, 34600.0), (2000.0, 2000.0), 0.0, 0.45),
         ((-6750.0, -29750.0), (4200.0, 7800.0), 0.0, 0.15), ((400.0, -21600.0), (1250.0, 1250.0), 0.0, 0.12)]

# The bomb graveyard: craters of mine between those of the layout, rim to rim (centre x, y, radius of the lip). They keep 2.5 m and more from every dud and sign of the package Guns.
GRAVE = [(-27000.0, 33050.0, 430.0), (-26100.0, 32000.0, 480.0), (-25150.0, 32650.0, 480.0), (-24450.0, 33500.0, 450.0), (-28000.0, 32250.0, 420.0), (-28900.0, 32950.0, 500.0),
         (-26250.0, 33700.0, 330.0), (-27900.0, 34150.0, 420.0), (-28650.0, 35200.0, 520.0), (-27300.0, 36000.0, 540.0)]


# Six places where a bomb broke the road or its edge (centre of the hole; 330 to the lip). Tracks go round on the other side, the paving blocks are Heath's. 13 m and more from every piece of the others.
BREAKS = [(-13959.0, -23468.0), (-15425.0, -8573.0), (-11296.0, 3940.0), (-8355.0, 17056.0), (20693.0, 5370.0), (25141.0, -14364.0)]
BREAK_R = 330.0
# earth washed over the lower half of the scrap: round the big piece of both fields (cm high, radius)
SCRAP_EARTH = 170.0, 880.0
# the high road leaves two bridges straight and bends back to its old line: bridge -> from, to (m from the middle, eastwards)
ROAD_ENDS = {"hb1": (20.0, 64.0), "hb2": (22.0, 54.0)}


# where the ways from the six ramp tops go on: into the yard of the lie
RAMP_WAYS = {"r1": [(-6300, -12300), (-3900, -11200), (-1500, -10900)], "r2": [(5600, -10600), (3000, -11300), (900, -11200)], "r3": [(10000, 12100), (7600, 11300), (5400, 11300)],
             "r6": [(-700, 10900), (1500, 11300), (3400, 11200)], "r4": [(5300, 30800), (7600, 31500), (9700, 31800)], "r5": [(16700, 32100), (14400, 31900), (12300, 32000)]}


class Gen:
    def __init__(self):
        self.spec = Spec(SPEC_FILE)
        self.X = (SIZE_X / 2.0 - np.arange(VX) * QUAD_CM)[:, None] * np.ones((1, VY))
        self.Y = np.ones((VX, 1)) * (-SIZE_Y / 2.0 + np.arange(VY) * QUAD_CM)[None, :]
        self.d_out = np.maximum(np.abs(self.X) - self.spec.xmax, np.abs(self.Y) - self.spec.ymax)
        self.inside = self.d_out <= 0.0
        # craters of the graveyard deep enough to hold rain: (centre, radius of the bowl), read by vel_tone.py
        self.pools = [(*r.raw["blob"]["at"], 0.75 * r.raw["blob"]["r"]) for r in self.spec.regions if r.id.startswith("crater") and r.raw["blob"]["at"][0] < -20500.0 and r.raw["blob"]["at"][1] > 30000.0
                      and r.raw["blob"]["r"] >= 490.0] + [q for q in GRAVE if q[2] >= 480.0]
        self.pools += [(x, y, 520.0) for x, y in BREAKS]
        self.region("radix_ground_3").raw["blob"]["at"] = list(MOVED["radixite_3"])
        self.corridor = np.zeros(SHAPE, dtype=bool)
        for x0, x1, y0, y1 in CORRIDORS.values():
            self.corridor |= (self.X >= x0) & (self.X <= x1) & (self.Y >= y0) & (self.Y <= y1)
        self.raw = self.spec.raw
        self.pads = {p["id"]: p for p in self.raw["elevation"]["pads"]}
        self.hq = np.asarray(self.feature("hq").points[0], float)
        for fid in MOVED:
            self.feature(fid)
        self.dist_hq = np.hypot(self.X - self.hq[0], self.Y - self.hq[1])
        self.frames = {}
        for i in BRG.CROSSINGS + tuple(BRG.STAIRS) + BRG.RAMPS:
            (cx, cy), yaw, length = BRG.frame(i)
            c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            self.frames[i] = ((self.X - cx) * c + (self.Y - cy) * s, -(self.X - cx) * s + (self.Y - cy) * c, length * 50.0)      # along, across, half length (cm)
        self.extra_height = self.ruin_stain = self.contact = None        # filled by vel_dress_gen.py

    # ---- lookups ------------------------------------------------------------------------------------------------
    def feature(self, fid):
        found = next(f for f in self.spec.features if f.id == fid)
        if fid in MOVED:                                                                  # routes, dressing and the layout file all see the new place
            found.points[0] = MOVED[fid]
        return found

    def region(self, rid):
        return next(r for r in self.spec.regions if r.id == rid)

    def path(self, pid):
        return next(p for p in self.spec.paths if p.id == pid)

    def dist_line(self, pts, reach=6000.0, x=None, y=None):
        pts = np.asarray(pts, float)
        x, y = self.X if x is None else x, self.Y if y is None else y
        lo, hi = pts.min(axis=0) - reach, pts.max(axis=0) + reach
        near = (x >= lo[0]) & (x <= hi[0]) & (y >= lo[1]) & (y <= hi[1])
        d = np.full(SHAPE, 1e9)
        if near.any():
            d[near] = dist_to_polyline(np.c_[x[near], y[near]], pts)
        return d

    def dist_point(self, p):
        return np.hypot(self.X - p[0], self.Y - p[1])

    def polygon(self, pts):
        k = 4                                              # drawn four times finer: Pillow rounds to whole pixels
        img = Image.new("L", (VY * k, VX * k), 0)
        ImageDraw.Draw(img).polygon([(((y + SIZE_Y / 2.0) / 100.0 + 0.5) * k, ((SIZE_X / 2.0 - x) / 100.0 + 0.5) * k) for x, y in pts], fill=1)
        return np.asarray(img, dtype=bool)[k // 2::k, k // 2::k]

    def signed(self, pts, reach=2600.0):
        """Distance to a closed outline, negative inside."""
        pts = np.asarray(pts, float)
        d = self.dist_line(np.vstack([pts, pts[:1]]), reach)
        return np.where(self.polygon(pts), -d, d)

    def rc(self, x, y):
        return (min(max(int(round((SIZE_X / 2.0 - x) / QUAD_CM)), 0), VX - 1), min(max(int(round((y + SIZE_Y / 2.0) / QUAD_CM)), 0), VY - 1))

    def at(self, field, x, y):
        return field[self.rc(x, y)]

    # ---- heights ------------------------------------------------------------------------------------------------
    def signed_run(self, lip, reach=1300.0):
        """Distance to a wall line, positive on its low side (right of the run); 1e9 out of reach or past an end."""
        pts = np.asarray(lip, float)[:, :2]
        keep = np.r_[True, np.hypot(*np.diff(pts, axis=0).T) > 1.0]
        pts = pts[keep]
        out = np.full(SHAPE, 1e9)
        lo, hi = pts.min(axis=0) - reach, pts.max(axis=0) + reach
        r0, c0 = self.rc(hi[0], lo[1])
        r1, c1 = self.rc(lo[0], hi[1])
        x, y = self.X[r0:r1 + 1, c0:c1 + 1], self.Y[r0:r1 + 1, c0:c1 + 1]
        near = np.full(x.shape, 1e9)
        val = np.full(x.shape, 1e9)
        for k in range(0, len(pts) - 1, 24):                    # in pieces: only the cells round each piece
            q = pts[k:k + 25]
            a, b = q.min(axis=0) - reach, q.max(axis=0) + reach
            m = (x >= a[0]) & (x <= b[0]) & (y >= a[1]) & (y <= b[1])
            if not m.any():
                continue
            px, py = x[m][:, None], y[m][:, None]
            d = np.diff(q, axis=0)
            n = np.hypot(*d.T)
            t = ((px - q[:-1, 0]) * d[:, 0] + (py - q[:-1, 1]) * d[:, 1]) / n ** 2
            tc = np.clip(t, 0.0, 1.0)
            dist = np.hypot(px - q[:-1, 0] - tc * d[:, 0], py - q[:-1, 1] - tc * d[:, 1])
            j = dist.argmin(axis=1)
            i = np.arange(len(j))
            cross = d[j, 0] * (py[:, 0] - q[j, 1]) - d[j, 1] * (px[:, 0] - q[j, 0])         # Unreal axes: +Y lies to the right of +X
            best = dist[i, j]
            signed = np.where(cross >= 0.0, best, -best)
            last, first = (k + 25 >= len(pts)) & (j == len(n) - 1) & (t[i, j] > 1.0), (k == 0) & (j == 0) & (t[i, j] < 0.0)
            signed = np.where(last | first, 1e9, signed)
            old = near[m]
            near[m], val[m] = np.minimum(old, best), np.where(best < old, signed, val[m])
        out[r0:r1 + 1, c0:c1 + 1] = np.where(near <= reach, val, 1e9)
        return out

    def build_shape(self):
        """high and deep: hills and ravines as one hard step at the wall line of the package Heath; the plain 7 m side only at the crossings of Bridges."""
        near = lambda best, d: np.where(np.abs(d) < np.abs(best), d, best)
        hill, ravine = np.full(SHAPE, 1e9), np.full(SHAPE, 1e9)
        with open(WALLS) as handle:
            runs = json.load(handle)["runs"]
            for run in runs:
                if run["kind"] == "hill":
                    hill = near(hill, self.signed_run(run["lip"]))
                elif run["kind"] == "ravine":
                    ravine = near(ravine, self.signed_run(run["lip"]))
        self.d_hill, self.d_ravine = hill, ravine
        self.outline = {pid: self.wide_copy(self.signed(p["polygon"]), -200.0, straight=True) for pid, p in self.pads.items()}
        pads = np.minimum.reduce([self.outline[p] for p in ("pad", "pad_2", "pad_3", "pad_6", "pad_7", "pad_8")])
        high = np.where(np.abs(hill) < 1300.0, hill <= -120.0, pads <= 0.0)
        beds = np.minimum(self.outline["pad_4"], self.outline["pad_5"])
        far = np.abs(self.X) > 30500.0                                                              # there the ravines end in a head wall of Heath (round 6): bed only inside its line
        bed = np.zeros(SHAPE, dtype=bool)
        for run in runs:
            if run["kind"] == "ravine" and max(abs(q[0]) for q in run["lip"]) > 31500.0:
                bed |= self.signed(np.asarray(run["lip"], float)[:, :2].tolist()) <= 0.0
        low = np.where(np.abs(ravine) < 1300.0, ravine > -120.0, np.where(far, bed, beds <= 230.0))
        self.crossing = np.zeros(SHAPE, dtype=bool)
        deep = low.astype(float)
        for i in BRG.CROSSINGS:
            s, v, half = self.frames[i]
            here = (np.abs(v) <= BRG.crossing(i)["body_width_m"] * 50.0 + 400.0) & (np.abs(s) <= half + 1500.0)
            self.crossing |= here
            deep = np.where(here, np.clip(1.0 - beds / 700.0, 0.0, 1.0), deep)
        deep = np.where(high, 0.0, deep)
        self.high, self.deep = high.astype(float), deep
        self.massif = np.minimum(np.minimum(self.outline["pad_6"], self.outline["pad_7"]), self.outline["pad_8"])        # the stump hill and both spurs: nobody up there
        self.stump = self.wide_copy(smoothstep(200.0, -900.0, self.massif)) * self.high
        self.high, self.deep = self.wide_copy(self.high, end=0.0), self.deep
        self.lip = self.wide_copy(np.minimum(np.abs(hill), np.abs(ravine)), end="far")              # distance to the next wall
        self.lip = np.where(far, np.minimum(self.lip, np.abs(ravine)), self.lip)
        self.quiet = smoothstep(480.0, 1100.0, self.lip) if self.lip is not None else None

    def wide_copy(self, field, past=2500.0, end=None, straight=False):
        """field as it is up to 25 m past the play area (the walls run on there). From there on its border value, but on a line that bends away, so that no edge runs out straight.
        end: value it runs out to within 40 m (ravines and hills end there); "far": the distance grows. straight: no bend (the drawn outlines, which stop at the border)."""
        X, Y, spec = self.X, self.Y, self.spec
        ox, oy = np.maximum(np.abs(X) - spec.xmax - past, 0.0), np.maximum(np.abs(Y) - spec.ymax - past, 0.0)
        wander = 700.0 * fbm(62, 34.0, 3) + (420.0 + 200.0 * self.off_rails()) * fbm(63, 9.0, 2)                       # the short waves: no straight piece longer than 10 m
        bend = lambda o: smoothstep(0.0, 2500.0, o) * (0.45 * o + 750.0 * np.sin(o / 1500.0) + wander)
        x = np.clip(X - np.sign(Y) * bend(oy) * (ox == 0.0), -spec.xmax - past, spec.xmax + past)
        y = np.clip(Y + np.sign(X) * bend(ox) * (oy == 0.0), -spec.ymax - past, spec.ymax + past)
        if straight:
            x, y = np.clip(X, -spec.xmax - past, spec.xmax + past), np.clip(Y, -spec.ymax - past, spec.ymax + past)
        got = ndimage.map_coordinates(np.asarray(field, float), [(SIZE_X / 2.0 - x) / 100.0, (y + SIZE_Y / 2.0) / 100.0], order=1, mode="nearest")
        over = np.maximum(ox, oy)
        got = np.where(over > 0.0, got, field)
        if end is None:
            return got
        if end == "far":
            return got + 2.0 * over
        k = smoothstep(150.0, 4000.0, over + 1.2 * wander * smoothstep(0.0, 900.0, over))
        return got * (1.0 - k) + end * k

    def off_rails(self):
        """0 within 15 m of the railway: its mesh is baked to these heights, also outside the border. 1 from 40 m on."""
        if getattr(self, "_off_rails", None) is None:
            self._off_rails = smoothstep(1500.0, 4000.0, self.dist_line(self.road_lines()["rail"][0], 6000.0))
        return self._off_rails

    def road_lines(self):
        """{id: (points, width)}; roads that end at the play border run on to the rim of the landscape."""
        out = {}
        for pid in ("high_road", "north_road", "rail"):
            p = self.path(pid)
            pts = [np.asarray(q, float) for q in p.pts]
            for end in (0, -1):
                a, b = pts[end], pts[1 if end == 0 else -2]
                if abs(a[0]) > self.spec.xmax - 300.0 or abs(a[1]) > self.spec.ymax - 300.0:
                    d = (a - b) / np.hypot(*(a - b))
                    bend = np.array([-d[1], d[0]]) * (900.0 if end == 0 else -1200.0) * (0.0 if pid == "rail" else 1.0)
                    far = [a + d * 7000.0 + bend, a + d * 22000.0 + 2.5 * bend]
                    pts = far[::-1] + pts if end == 0 else pts + far
            out[pid] = (curve(pts), float(p.width))
        pts = np.asarray(out["high_road"][0], float).copy()
        for i, (a, b) in ROAD_ENDS.items():                                                   # 10 and 6 m beside the axis at the deck's end, and turned: it stopped in the grass
            (cx, cy), yaw, _ = BRG.frame(i)
            c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            along, across = ((pts[:, 0] - cx) * c + (pts[:, 1] - cy) * s) / 100.0, (-(pts[:, 0] - cx) * s + (pts[:, 1] - cy) * c) / 100.0
            t = np.clip((along - a) / (b - a), 0.0, 1.0)
            w = np.where((along > 0.0) & (np.abs(across) < 60.0) & (along < b), t ** 3 * (t * (6.0 * t - 15.0) + 10.0), 1.0)
            v = across * w
            pts = np.stack([cx + 100.0 * (along * c - v * s), cy + 100.0 * (along * s + v * c)], 1)
        out["high_road"] = (pts, out["high_road"][1])
        return out

    def build_burnt(self):
        """1 under the crust plates of the Radixite and up to 2 m beyond their edge (crust.json: the plates as the package Heath places them, crust_places.py)."""
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "crust.json")) as handle:
            plates = json.load(handle)
        X, Y, self.burnt = self.X, self.Y, np.zeros(SHAPE)
        ragged = 70.0 * noise(48, 5.0) + 45.0 * noise(49, 2.2)
        for x, y, yaw, long, wide in plates:
            a = math.radians(yaw)
            u, v = (X - x) * math.cos(a) + (Y - y) * math.sin(a), -(X - x) * math.sin(a) + (Y - y) * math.cos(a)
            q = np.hypot(u / long, v / wide)
            self.burnt = np.maximum(self.burnt, smoothstep(190.0, 60.0, (q - 1.0) * 0.5 * (long + wide) + ragged))

    def break_frames(self):
        """For every broken place: (hole, nearest point of the road, along the road, from the hole to the road)."""
        if getattr(self, "_breaks", None) is None:
            self._breaks = []
            for h in BREAKS:
                best = None
                for rid in ("high_road", "north_road"):
                    for p, u in resample(self.roads[rid][0], 100.0):
                        d = math.hypot(p[0] - h[0], p[1] - h[1])
                        if best is None or d < best[0]:
                            best = (d, p, u)
                d, p, u = best
                n = np.array([-u[1], u[0]])
                n = n if (p - np.asarray(h)) @ n > 0 else -n
                self._breaks.append((np.asarray(h), p, u, n))
        return self._breaks

    @staticmethod
    def break_q(x, y, h):
        """1 at the lip of a hole in the road: longer than wide, with corners, each one another."""
        a, k = np.arctan2(y - h[1], x - h[0]), h[0] * 0.013
        return np.hypot(x - h[0], y - h[1]) / BREAK_R * (1.0 + 0.17 * np.sin(2.0 * a + k) + 0.10 * np.sin(3.0 * a + 2.1 * k) + 0.05 * np.sin(7.0 * a + 0.7 * k))

    def bypasses(self):
        """The tracks that go round the holes: off the paving on the far side and back."""
        out = []
        for h, p, u, n in self.break_frames():
            out.append(curve([p + u * s + n * v for s, v in ((-1500.0, 60.0), (-1050.0, 190.0), (-520.0, 430.0), (0.0, 520.0), (560.0, 420.0), (1000.0, 200.0), (1450.0, 60.0))], 150.0, 3))
        return out

    def flat_near(self):
        """1 where nothing of another package stands: banks, ditches and furrows keep 4 m off single things, 12 m off houses, camps and guns."""
        if getattr(self, "_flat_near", None) is None:
            free = np.ones(SHAPE)
            for package, reach in (("village", 12.0), ("camps", 12.0), ("guns", 12.0), ("death", 12.0), ("decoy", 12.0), ("bridges", 12.0), ("workshop", 12.0), ("heath", 4.0), ("living", 4.0)):
                path = "V:/RR_Velbert/%s/%s.json" % (package, "placed" if package == "living" else "placement")
                if not os.path.exists(path):
                    continue
                with open(path, encoding="utf-8-sig") as handle:
                    data = json.load(handle)
                spot = np.ones(SHAPE, dtype=bool)
                for a in data.get("actors") or data.get("placed"):
                    spot[self.rc(*a["at"][:2])] = False
                free = np.minimum(free, smoothstep(reach - 1.0, reach + 2.5, ndimage.distance_transform_edt(spot)))
            self._flat_near = free
        return self._flat_near

    def build_heights(self):
        X, Y = self.X, self.Y
        self.build_shape()
        self.roads = self.road_lines()
        self.road_d = {k: self.dist_line(p) for k, (p, _) in self.roads.items()}
        for k in ("ring_track", "ring_track_2", "ring_track_3"):
            self.road_d[k] = self.dist_line(np.vstack([self.path(k).pts, self.path(k).pts[:1]]))
        self.ways = self.trodden_ways()
        import vel_forms
        self.forms = vel_forms.Forms(self, sys.modules[__name__])                          # parcels, field strips, hollows, paths: they decide what grows on open ground

        rough = 26.0 * fbm(11, 70.0, 3) + 11.0 * fbm(12, 14.0, 2) + 5.0 * noise(13, 4.0)              # moor: long swells, tussocks
        rough += self.high * (9.0 * fbm(14, 9.0, 2))
        rough += self.stump * (60.0 + 75.0 * fbm(15, 26.0, 3) + 16.0 * noise(16, 5.0))                  # the massif is lumpy and up to 1.5 m higher inside
        drill = np.zeros(SHAPE)
        for i, rid in enumerate(("field", "field_2", "field_3")):
            d = self.signed(self.region(rid).raw["polygon"], 1500.0) + 160.0 * noise(24 + i, 14.0)
            m = smoothstep(150.0, -350.0, d)
            a = math.radians((4.0, -3.0, 2.0)[i])
            u = -X * math.sin(a) + Y * math.cos(a)
            drill += m * 9.0 * np.sin(u / 100.0 * 2.0 * math.pi / 4.4 + 0.8 * fbm(27, 40.0, 2))         # broad lands of the plough, 4.4 m; the furrows are in the normals
            setattr(self, "m_" + rid, m)
        self.fields = np.clip(self.m_field + self.m_field_2 + self.m_field_3, 0.0, 1.0)
        rough = rough * (1.0 - 0.6 * self.fields) + drill * (1.0 - np.minimum(1.0, 3.0 * self.forms.strip))

        road = np.minimum(self.road_d["high_road"] - 500.0, self.road_d["north_road"] - 500.0)
        rail = np.minimum(self.road_d["rail"] - 400.0, np.minimum.reduce([self.road_d[k] for k in ("ring_track", "ring_track_2", "ring_track_3")]) - 230.0)
        self.road_out, self.rail_out = road, rail
        works = np.zeros(SHAPE)
        for rid in ("works", "works_2", "works_3"):
            works = np.maximum(works, smoothstep(250.0, -250.0, self.signed(self.region(rid).raw["polygon"])))
        self.works = works
        self.mill = smoothstep(900.0, -300.0, self.box_out((-5700.0, -29900.0), 2500.0, 6300.0) + 200.0 * noise(28, 9.0))       # the hammer mills' yard
        self.start = smoothstep(6900.0, 5900.0, self.dist_hq)
        rough *= 1.0 - 0.80 * smoothstep(350.0, 0.0, road)
        rough *= 1.0 - 0.85 * smoothstep(250.0, 0.0, rail)
        rough *= 1.0 - 0.80 * box_blur(self.corridor.astype(float), 4)
        rough *= 1.0 - 0.80 * works
        for (cx, cy), (hx, hy) in LIES:                          # the rings of the three lies: level within 10 cm
            rough *= 1.0 - 0.72 * smoothstep(1.25, 1.02, np.hypot((X - cx) / hx, (Y - cy) / hy))
        rough *= 1.0 - 0.80 * self.mill
        rough *= 1.0 - 0.88 * self.start
        for (cx, cy), (hx, hy), yaw, keep in LEVEL:              # places other packages build on: within 10 cm
            c, q = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            out = np.maximum(np.abs((X - cx) * c + (Y - cy) * q) - hx, np.abs(-(X - cx) * q + (Y - cy) * c) - hy)
            rough *= 1.0 - (1.0 - keep) * smoothstep(700.0, 0.0, out)
        for p in PURPLE_DEATH:
            rough *= 1.0 - 0.75 * smoothstep(3400.0, 2500.0, self.dist_point(p))
        bed_noise = 24.0 * fbm(29, 13.0, 3) + 7.0 * noise(30, 3.0)
        rough = rough * (1.0 - self.deep) + bed_noise * self.deep

        for r in self.spec.regions:
            if r.id.startswith("crater"):
                blob = r.raw["blob"]
                rad, at = float(blob["r"]), blob["at"]
                if self.at(road, *at) < rad * 0.8 or self.at(rail, *at) < rad * 0.8:
                    continue
                q = self.dist_point(at) / (0.75 * rad) + 0.08 * noise(43, 5.0)                     # only the bowl: the grown-in rim is a mesh of Heath
                depth = 60.0 if rad < 320.0 else 90.0 if rad < 450.0 else 110.0
                if at[0] < -20500.0 and at[1] > 30000.0:                                            # the bomb graveyard: deep, still to be walked (36 degrees at most)
                    depth = 0.33 * rad
                rough += -depth * np.clip(1.0 - q * q, 0.0, 1.0) ** 1.2
                if at[0] < -20500.0 and at[1] > 30000.0:                                            # round 6: the lip is thrown up in the ground itself, the ten rim meshes of Heath are gone
                    lip = 0.055 * rad * np.exp(-((q - 1.12) / 0.16) ** 2)
                    rough += np.where(self.dist_point(at) < 1.35 * rad, lip * smoothstep(1.35 * rad, 1.05 * rad, self.dist_point(at)), 0.0)
            elif r.id.startswith("radix_ground"):
                blob = r.raw["blob"]
                q = self.dist_point(blob["at"]) / (1.05 * blob["r"]) + 0.10 * noise(44, 9.0)
                rough += -40.0 * np.clip(1.0 - q * q, 0.0, 1.0) + 18.0 * np.exp(-((q - 1.05) / 0.15) ** 2)
        for k, (cx, cy, rad) in enumerate(GRAVE):
            q = self.dist_point((cx, cy)) / rad + 0.05 * noise(45 + k, 4.0)
            rough += -0.44 * rad * np.clip(1.0 - q * q, 0.0, 1.0) ** 1.2 + 0.055 * rad * np.exp(-((q - 1.12) / 0.16) ** 2)
        ditch = np.exp(-((self.road_d["high_road"] - 720.0) / 130.0) ** 2) + np.exp(-((self.road_d["north_road"] - 720.0) / 130.0) ** 2)
        openings = np.minimum.reduce([np.maximum(np.abs(s) - half - 500.0, np.abs(v) - 900.0) for s, v, half in self.frames.values()])
        self.open_d = openings
        flat_here = (1.0 - self.works) * (1.0 - self.mill) * (1.0 - self.start) * smoothstep(0.0, 500.0, openings) * smoothstep(0.0, 400.0, rail) * (1.0 - self.deep) * self.quiet
        self.ditch = np.clip(ditch, 0.0, 1.0) * flat_here * smoothstep(-0.7, 0.1, fbm(31, 45.0, 2))
        rough -= 42.0 * self.ditch
        if self.extra_height is not None:
            rough += self.extra_height
        away = np.ones(SHAPE)                                 # banks, ditches and furrows of the old fields: not on roads, rails, ways, places of others
        for d, a, b in ((road, 100.0, 500.0), (rail, 100.0, 500.0), (self.ways - 330.0, 0.0, 300.0), (openings, 0.0, 600.0), (self.dist_hq, 5000.0, 6000.0), (-self.d_out, 0.0, 400.0)):
            away *= smoothstep(a, b, d)
        for p in PURPLE_DEATH:
            away *= smoothstep(2500.0, 3200.0, self.dist_point(p))
        for (cx, cy), (hx, hy), yaw, _ in LEVEL:
            away *= smoothstep(0.0, 500.0, np.hypot(X - cx, Y - cy) - math.hypot(hx, hy) * 0.8)
        self.relief_share = away * self.flat_near() * (1.0 - self.deep) * (1.0 - self.works) * (1.0 - self.mill)
        rough += self.forms.relief * self.relief_share
        for h, p, u, n in self.break_frames():
            q = self.break_q(X, Y, h) + 0.09 * noise(46, 4.0)
            to_road = ((X - h[0]) * n[0] + (Y - h[1]) * n[1]) / BREAK_R
            rough += -88.0 * np.clip(1.0 - q * q, 0.0, 1.0) ** 1.2 + 20.0 * np.exp(-((q - 1.12) / 0.18) ** 2) * smoothstep(0.9, 0.2, to_road)          # no lip on the side of the free lane
        self.build_burnt()
        self.scrap_earth = np.zeros(SHAPE)
        for fid in ("metal", "metal_2"):
            self.scrap_earth = np.maximum(self.scrap_earth, SCRAP_EARTH[0] * smoothstep(1.0, 0.25, self.dist_point(self.feature(fid).points[0]) / SCRAP_EARTH[1] + 0.12 * noise(47, 4.0)))
        rough += self.scrap_earth
        rough *= self.quiet                                   # the rock kit wants level ground: 4.5 m behind the lip, 4 m before the foot
        Z = HILL * self.high + BED * self.deep + rough

        # the brook: a dry channel that winds through each bed
        self.brook = np.zeros(SHAPE)
        for k, rid in enumerate(("ravine1", "ravine2")):
            pts = np.asarray(self.region(rid).raw["line"], float)
            a, b = pts[0], pts[-1]
            pts = np.vstack([a + (a - pts[1]) / np.hypot(*(a - pts[1])) * 22000.0, pts, b + (b - pts[-2]) / np.hypot(*(b - pts[-2])) * 22000.0])
            line, s = [], 0.0
            for p, u in resample(pts, 250.0):
                line.append(p + np.array([-u[1], u[0]]) * (300.0 * math.sin(s / 1900.0 + k) + 130.0 * math.sin(s / 830.0 + 2.0 * k)))
                s += 250.0
            d = self.dist_line(line, 1500.0) + 45.0 * noise(33 + k, 5.0)
            self.brook = np.maximum(self.brook, smoothstep(330.0, 120.0, d))
        self.brook *= smoothstep(0.80, 0.98, self.deep) * smoothstep(300.0, 700.0, self.lip)
        Z -= 55.0 * self.brook

        # outside the play area: the moor climbs to a low ridge and falls to the flat rim
        crooked = (520.0 * fbm(64, 11.0, 2) + 260.0 * noise(65, 5.0)) * smoothstep(0.0, 1500.0, self.d_out) * smoothstep(8600.0, 7000.0, self.d_out) * self.off_rails()      # the foot of the ridge runs in and out
        out = smoothstep(2600.0, 7600.0, self.d_out + crooked)
        ridge = 380.0 + 330.0 * fbm(61, 42.0, 3)
        Z = Z * (1.0 - out) + np.maximum(Z * 0.8, ridge) * out
        self.out = out
        rim = SIZE_X / 2.0 - np.maximum(np.abs(X), np.abs(Y))
        w = smoothstep(4200.0, 900.0, rim)
        Z = Z * (1.0 - w) + RIM_Z * w
        self.Z = self.carve(Z)

    def box_out(self, at, hx, hy):
        return np.maximum(np.abs(self.X - at[0]) - hx, np.abs(self.Y - at[1]) - hy)

    def trodden_ways(self):
        """Distance to the paths of the crews and their carts: from the road to the ramps, on over the hill tops, to the guns."""
        n = lambda i, end: np.asarray(BRG.at(i, (-1 if end == 0 else 1) * BRG.frame(i)[2] / 2.0))
        lines = [[(-15700, -16600), n("r1", 0), n("r1", 1), (-6800, -11800), (-3000, -13800)], [n("r2", 1), (5200, -9800), (2400, -12800), (-1000, -15000)], [(22300, -10800), n("r2", 0)],
                 [n("r6", 1), (-1000, 11000), (1000, 13600), (4200, 15300)], [(-9700, 10600), n("r6", 0)], [n("r3", 1), (9600, 12000), (6700, 10700)], [(20900, 12000), n("r3", 0)],
                 [n("r4", 1), (5600, 30700), (8800, 31000)], [(-5000, 27700), n("r4", 0)], [n("r5", 1), (15600, 32000), (13200, 31500)], [(24200, 32100), n("r5", 0)],
                 [n("s1", 1), (2600, -6400), (900, -8200)], [n("s2", 1), (4600, 7200)], [n("s3", 1), (5900, 15400), (4200, 13600)], [n("s4", 1), (8600, 29000), (10300, 30200)],
                 [(23300, -13000), (24600, -17000), (24500, -21000)], [(22000, 1600), (26400, 1000)], [(23700, 26000), (28600, 26200)],
                 [(-13200, -29630), (-10400, -29630), (-7300, -29900)], [(-13200, -25400), (-10400, -25400), (-7300, -25700)], [(-7000, -30800), (-7000, -26000)], [(-7000, -30800), (-7000, -35000)], [(-15200, -5000), (-10500, -6600), (-7600, -7200)]]
        lines += [[(-20400, -28700), (-19500, -27500), (-18300, -27300), (-16300, -28300), (-14300, -29200), (-12700, -29600)],             # from the headquarters past Village's stove cart to the high road
                  [(-20300, -30500), (-19700, -31300), (-19250, -31850), (-18900, -32000)]]           # to the stove cart, where it stands since round 7
        for wishes in ("V:/RR_Velbert/village/tracks.json", "V:/RR_Velbert/camps/tracks.json"):                 # worn tracks into Village's yards and through its camps
            if os.path.exists(wishes):
                with open(wishes, encoding="utf-8-sig") as handle:
                    found = [[tuple(p) for p in t["points"]] for t in json.load(handle)["tracks"]]
                lines += found
                if "camps" in wishes:
                    self.camp_d = np.minimum.reduce([self.dist_line(curve(q, 200.0, 3), 1500.0) for q in found])          # rutted lanes, seen by vel_tone.py as well
        self.way_lines = [curve(q, 200.0, 3) for q in lines] + self.bypasses()
        return np.minimum.reduce([self.dist_line(q, 1500.0) for q in self.way_lines])

    def ramp_tracks(self):
        """Distance to the worn tracks: up each ramp and on into the yard of its lie, where they run out."""
        if getattr(self, "_tracks", None) is None:
            out = np.full(SHAPE, 1e6)
            for rid, points in RAMP_WAYS.items():
                half = BRG.frame(rid)[2] / 2.0
                line = curve([BRG.at(rid, -half), BRG.at(rid, half)] + points, 200.0, 3)
                out = np.minimum(out, self.dist_line(line, 1500.0) + 330.0 * smoothstep(1300.0, 100.0, self.dist_point(points[-1])))
            self._tracks = out
        return self._tracks

    def carve(self, Z):
        """Ground under and beside bridges, stairs and ramps, exactly as the package Bridges asks (abutments.json)."""
        mix = lambda Z, target, w: Z * (1.0 - w) + target * w
        for i in BRG.RAMPS:
            s, v, half = self.frames[i]
            deck = HILL * np.clip((s + half) / (2.0 * half), 0.0, 1.0)
            w = np.clip((800.0 - np.abs(v)) / 100.0, 0.0, 1.0) * (np.abs(s) <= half)
            past = np.clip(1.0 - (np.abs(s) - half) / 500.0, 0.0, 1.0) * np.clip((1000.0 - np.abs(v)) / 300.0, 0.0, 1.0)      # flush at both ends
            Z = mix(Z, deck, np.maximum(w, past * (np.abs(s) > half)))
        for i in BRG.STAIRS:
            s, v, half = self.frames[i]
            south = 1.0 if i in ("s2", "s4") else -1.0
            stair = np.interp(s, np.linspace(-half, half, 601), [BRG.stair_height(i, q / 100.0) for q in np.linspace(-half, half, 601)])
            along = (s >= -half - 50.0) & (s <= half + 60.0)
            limit = stair + 160.0 + 0.95 * np.clip(v * south - 380.0, 0.0, None)             # the hill lies back on the side of the camera
            Z = np.where(along & (v * south > 0.0), np.minimum(Z, np.maximum(limit, 0.0)), Z)
            w = np.clip((390.0 - np.abs(v)) / 110.0, 0.0, 1.0) * along
            Z = mix(Z, np.maximum(stair - 30.0, -30.0), w)
            top = np.clip((420.0 - np.abs(v)) / 150.0, 0.0, 1.0) * np.clip((s - half) / 60.0, 0.0, 1.0) * np.clip((half + 700.0 - s) / 400.0, 0.0, 1.0)
            Z = mix(Z, HILL, top)
        for i in BRG.CROSSINGS:
            c = BRG.crossing(i)
            s, v, _ = self.frames[i]
            clear = c["clear_width_m"] * 50.0
            west, east = c["rim_stations_m"]["0.0"][0] * 100.0, c["rim_stations_m"]["0.0"][3] * 100.0
            s0, s1 = c["deck_from_to_m"][0] * 100.0, c["deck_from_to_m"][1] * 100.0
            wide = np.clip((clear + 260.0 - np.abs(v)) / 120.0, 0.0, 1.0)
            under = wide * (((s > s0 + 80.0) & (s < west)) | ((s > east) & (s < s1 - 80.0)))
            Z = mix(Z, -25.0, under)
            if i[0] != "f":
                flush = wide * np.clip(np.minimum(s - (s0 - 900.0), s0 + 100.0 - s + 100.0) / 100.0, 0.0, 1.0) * (s < s0 + 100.0)
                flush = np.maximum(flush, wide * np.clip(np.minimum((s1 + 900.0) - s, s - s1 + 200.0) / 100.0, 0.0, 1.0) * (s > s1 - 100.0))
                Z = mix(Z, 0.0, flush)
        return Z

    # ---- paint --------------------------------------------------------------------------------------------------
    def build_layers(self):
        X, Y = self.X, self.Y
        big, mid, fine, grit = fbm(81, 60.0, 3), fbm(82, 18.0, 2), noise(83, 5.0), noise(84, 2.4)
        gx, gy = np.gradient(self.Z, axis=0) / QUAD_CM, np.gradient(self.Z, axis=1) / QUAD_CM
        steep = np.degrees(np.arctan(np.hypot(gx, gy)))
        self.steep = steep
        tear = 700.0 * fbm(94, 34.0, 3) + 420.0 * mid + 170.0 * fine                      # no rugs: the border of trodden ground wanders by 10 m
        works = np.zeros(SHAPE)
        for rid in ("works", "works_2", "works_3"):
            works = np.maximum(works, smoothstep(700.0, -700.0, self.signed(self.region(rid).raw["polygon"]) + 1.3 * tear + 250.0))
        mill = smoothstep(500.0, -500.0, self.box_out((-5700.0, -29900.0), 2300.0, 6300.0) + tear)
        self.works_paint = works

        # burnt ground is the base. Heath: large wandering stands on the moor and the hill tops, with the bare soil of the fires between them
        burnt_here = smoothstep(-0.10, 0.45, fbm(85, 75.0, 3) + 0.10 * fine + 0.25 * self.stump) * (1.0 - 0.45 * self.high)
        heath = smoothstep(-0.55, 0.45, fbm(86, 48.0, 3) + 0.30 * mid + 0.22 * fine + 0.16 * grit) * (1.0 - 0.80 * burnt_here)
        grass = smoothstep(-0.25, 0.60, fbm(87, 38.0, 3) + 0.25 * mid + 0.22 * fine + 0.15 * grit + 0.12 * self.high) * (1.0 - 0.45 * burnt_here)
        # heather: closed stands on the hills and the slopes below them, a few in the valley; round the lies hardly any
        slope = smoothstep(4200.0, 1500.0, self.lip + 900.0 * mid) * (self.deep < 0.05)
        place = np.clip(0.22 + 0.78 * np.maximum(0.85 * self.high, slope), 0.0, 1.0)
        heath = smoothstep(0.28, 0.66, heath * (0.45 + 0.55 * place) + 0.10 * fine) * (0.35 + 0.65 * place)
        apron = np.zeros(SHAPE)
        for rid in ("works", "works_2", "works_3"):
            apron = np.maximum(apron, smoothstep(3400.0, 300.0, self.signed(self.region(rid).raw["polygon"], 4500.0) + 1.2 * tear))
        heath, grass = self.forms.heath * (1.0 - 0.75 * self.stump) * (1.0 - 0.6 * apron), self.forms.grass
        trampled = apron * smoothstep(-0.1, 0.5, fbm(97, 19.0, 3) + 0.25 * fine)              # earth and gravel where the crews walk and drive
        # the foot of every hill and the brink of the ravines: dry grass in a ragged hem
        hem = smoothstep(900.0, 250.0, self.lip + 260.0 * mid) * (self.deep < 0.05)
        grass = np.maximum(grass, 0.85 * hem * smoothstep(-0.55, 0.05, mid + 0.4 * fine))

        slate = np.maximum(smoothstep(30.0, 42.0, steep + 4.0 * mid + 3.0 * fine), 0.25 * (1.0 - self.out) * smoothstep(210.0, 60.0, self.lip + 60.0 * fine + 40.0 * grit))      # the walls, their lip and scree at the foot
        slate = np.maximum(slate, 0.75 * self.stump * smoothstep(0.30, 0.55, fbm(88, 12.0, 2) + 0.2 * grit))                                          # ribs of rock on the massif
        grass = np.maximum(grass, 0.6 * smoothstep(12.0, 25.0, steep) * smoothstep(40.0, 30.0, steep))

        # the bed in three zones: scree at the foot of the walls, mud with dead leaves (the burnt base), the narrow brook with washed gravel in places
        talus = smoothstep(640.0, 230.0, self.lip + 170.0 * mid + 90.0 * fine) * self.deep * (1.0 - self.out)
        bars = smoothstep(0.15, 0.55, fbm(89, 11.0, 2) + 0.25 * fine)
        gravel = np.maximum(self.deep * (1.0 - 0.45 * self.out) * (0.06 + 0.50 * bars), 0.60 * self.brook * smoothstep(-0.6, 0.2, mid + 0.5 * fine))
        gravel = np.maximum(gravel, 0.40 * talus)
        gravel = np.maximum(gravel, 0.42 * trampled * smoothstep(-0.2, 0.4, fine + mid))
        grass = grass * (1.0 - 0.55 * trampled)
        slate = np.maximum(slate, 0.62 * talus * smoothstep(-0.6, 0.2, fine + 0.6 * grit))

        # slag and cinders: works in the rings, the mill yard, along the rails, tipped heaps at the stump hill's foot
        patchy = 0.50 + 0.50 * smoothstep(-0.35, 0.25, fbm(96, 13.0, 3) + 0.25 * fine)            # cinder, bare soil and trodden grass in one yard
        slag = np.maximum(0.86 * patchy * self.works_ground(mid, fine), 0.88 * mill * patchy)
        slag = np.maximum(slag, 0.90 * smoothstep(330.0, 60.0, self.rail_out + 130.0 * mid + 60.0 * fine))
        slag = np.maximum(slag, 0.45 * self.stump * smoothstep(0.25, 0.6, fbm(90, 15.0, 2)))

        gravel = np.maximum(gravel, self.forms.gravel * (1.0 - self.deep))
        field = self.forms.field * (1.0 - self.deep)
        weeds = smoothstep(0.30, 0.60, fbm(91, 16.0, 3) + 0.2 * fine)
        field *= 1.0 - 0.40 * weeds
        baulk = np.zeros(SHAPE)                                                           # the grass between strips comes from vel_forms.py
        for rid in ("field", "field_2", "field_3"):
            m = getattr(self, "m_" + rid)
            baulk = np.maximum(baulk, 0.4 * np.clip(4.0 * m * (1.0 - m), 0.0, 1.0))
        grass = np.maximum(grass, 0.85 * baulk * smoothstep(-0.7, 0.0, mid + 0.5 * fine))

        # roads: broken macadam, two worn wheel lanes, a green middle where nobody drives, frayed edges; ways: gravel and trodden soil
        road = np.minimum(self.road_d["high_road"], self.road_d["north_road"])
        edge = smoothstep(470.0, 330.0, road + 70.0 * fine + 80.0 * mid + 25.0 * grit)
        holes = smoothstep(0.30, 0.55, fbm(92, 7.0, 2) + 0.25 * grit)
        lanes = np.clip(np.exp(-((road - 40.0 * mid - 155.0) / 75.0) ** 2) + 0.55 * np.exp(-((road - 380.0) / 60.0) ** 2), 0.0, 1.0)
        tar = edge * (0.42 + 0.58 * lanes) * (1.0 - 0.45 * holes * (1.0 - 0.7 * lanes))
        middle = np.exp(-((road - 40.0 * mid) / 62.0) ** 2) * smoothstep(-1.1, -0.3, fbm(95, 12.0, 2) + 0.4 * fine)
        ditch = np.exp(-((road - 40.0 * mid - 560.0) / 85.0) ** 2) * smoothstep(260.0, 420.0, self.ways) * (1.0 - self.deep)
        self.ditch = ditch
        ramps = np.zeros(SHAPE)
        for i in BRG.RAMPS:
            s, v, half = self.frames[i]
            narrow = 330.0 * smoothstep(-900.0, 350.0, s - half)                                  # at the top it narrows into the worn track, no square patch
            ramps = np.maximum(ramps, smoothstep(700.0, 480.0, np.abs(v) + narrow + 60.0 * fine) * smoothstep(700.0, -300.0, np.abs(s) - half + 260.0 * mid + 120.0 * fine))
        wheels = np.zeros(SHAPE)                                                                    # two worn wheel lanes up every ramp, the paving between them under grit: no even spots
        for i in BRG.RAMPS:
            wheels = np.maximum(wheels, np.exp(-((np.abs(self.frames[i][1] + 45.0 * mid) - 165.0) / 80.0) ** 2))
        tar = np.maximum(tar, ramps * (0.30 + 0.45 * wheels) * (0.88 + 0.12 * np.clip(big, -1.0, 1.0)))
        broken = np.zeros(SHAPE)                                                                    # torn paving round the holes: a ragged edge, earth on it, none left in the bowl
        for h, p, u, n in self.break_frames():
            broken = np.maximum(broken, smoothstep(1.95, 1.60, self.break_q(X, Y, h) + 0.26 * fine + 0.20 * grit))
        self.broken = broken
        tar *= 1.0 - broken
        worn = smoothstep(330.0, 170.0, self.ramp_tracks() + 60.0 * fine + 50.0 * mid) * (1.0 - self.deep)
        for i in ("hb1", "hb2", "nb1", "nb2"):                                                    # the road widens to the deck: no deck that ends on heath
            s, v, half = self.frames[i]
            apron = smoothstep(780.0, 520.0, np.abs(v) + 330.0 * smoothstep(0.0, 450.0, np.abs(s) - half) + 90.0 * fine + 60.0 * mid) * smoothstep(620.0, 150.0, np.abs(s) - half + 160.0 * mid + 120.0 * fine) * smoothstep(620.0, 470.0, road + 60.0 * fine)      # not past the ditch
            tar = np.maximum(tar, 0.80 * apron * smoothstep(-0.9, -0.2, fine + 0.5 * mid))
            worn = np.maximum(worn, apron)
        tar *= 1.0 - self.deep
        shoulder = smoothstep(760.0, 480.0, road + 120.0 * mid) * (1.0 - edge)
        way = smoothstep(260.0, 110.0, self.ways + 70.0 * fine + 60.0 * mid)
        gravel = np.maximum(gravel, np.maximum(0.45 * shoulder * smoothstep(-0.4, 0.2, fine + mid), 0.42 * way * smoothstep(-0.5, 0.2, mid + 0.5 * fine)))
        gravel = np.maximum(gravel, np.maximum(0.40 * ramps, 0.55 * worn * smoothstep(-0.7, 0.1, mid + 0.5 * fine)))
        gravel = np.maximum(gravel, 0.50 * edge * (1.0 - lanes) * smoothstep(-0.4, 0.3, grit + 0.6 * fine))

        spots = [(r.raw["blob"]["at"], r.raw["blob"]["r"]) for r in self.spec.regions if r.id.startswith(("crater", "radix_ground"))] + [((cx, cy), rad) for cx, cy, rad in GRAVE]
        for at, rad in spots:                                 # craters and Radixite ground: burnt bare soil with a slag heart
            q = self.dist_point(at) / rad + 0.20 * fine + 0.10 * mid
            m = smoothstep(1.35, 0.8, q)
            heath, grass, field = heath * (1.0 - 0.9 * m), grass * (1.0 - 0.85 * m), field * (1.0 - 0.9 * m)
            slag = np.maximum(slag, 0.6 * smoothstep(0.75, 0.3, q))
        gravel, slag = np.maximum(gravel, 0.42 * broken * smoothstep(-0.6, 0.2, grit + 0.5 * fine)), slag * (1.0 - broken)
        bare = np.clip(np.maximum(np.maximum(np.maximum(way, worn), broken), np.maximum(0.8 * shoulder, np.clip(self.scrap_earth / 40.0, 0.0, 1.0))), 0.0, 1.0)
        heath, grass = heath * (1.0 - 0.92 * bare) * (1.0 - 0.95 * self.burnt), grass * (1.0 - 0.75 * np.maximum(way, worn)) * (1.0 - 0.9 * smoothstep(8.0, 60.0, self.scrap_earth + 14.0 * fine + 8.0 * grit)) * (1.0 - 0.95 * self.burnt)
        field = field * (1.0 - 0.9 * worn)
        heath, grass = heath * (1.0 - works) * (1.0 - mill), grass * (1.0 - 0.45 * works) * (1.0 - 0.75 * mill)
        grass = np.maximum(grass * (1.0 - 0.8 * edge), 0.85 * middle)
        grass = np.maximum(grass, 0.80 * ditch)
        gravel = gravel * (1.0 - 0.85 * ditch)
        heath *= (1.0 - edge) * (1.0 - np.maximum(self.fields, smoothstep(0.35, 0.8, self.deep)))
        grass *= 1.0 - 0.8 * smoothstep(0.7, 0.95, self.deep)
        yard = smoothstep(150.0, -150.0, self.box_out((-6800.0, -30050.0), 1500.0, 6550.0) + 120.0 * mid + 60.0 * fine)       # Workshop wants cinder and trodden soil there: no grass, no leaves
        yard = np.maximum(yard, smoothstep(140.0, -140.0, self.box_out((-8400.0, -30050.0), 900.0, 6700.0) + 130.0 * mid + 70.0 * fine))      # the tank lane west of the stands
        for cross in (-29630.0, -25400.0):                                                # over the rails to the high road
            yard = np.maximum(yard, smoothstep(130.0, -130.0, self.box_out((-10300.0, cross), 1900.0, 420.0) + 110.0 * mid + 60.0 * fine))
        self.yard = yard
        heath, field = heath * (1.0 - yard), field * (1.0 - yard)
        grass = grass * (1.0 - smoothstep(0.0, 0.25, yard))                               # Workshop wants none in the yard
        coal = smoothstep(0.02, 0.42, fbm(98, 12.0, 3) + 0.22 * fine)                     # coal dust and cinder in patches on brown earth, gravel between them
        slag = slag * (1.0 - yard) + yard * (0.10 + 0.72 * coal)
        self.coal = coal * yard
        gravel = gravel * (1.0 - yard) + yard * 0.62 * smoothstep(-0.15, 0.35, fbm(99, 7.0, 2) + 0.3 * grit) * (1.0 - 0.6 * coal)
        slate *= 1.0 - np.clip(ramps * 1.5, 0.0, 1.0)
        if self.ruin_stain is not None:
            k = self.ruin_stain
            heath, grass, field, slag = heath * (1.0 - 0.8 * k), grass * (1.0 - 0.6 * k), field * (1.0 - 0.7 * k), np.maximum(slag, 0.45 * k)
        if self.contact is not None:
            foot = np.clip(self.contact * (0.75 + 0.25 * fine), 0.0, 1.0)
            heath, grass, tar = heath * (1.0 - 0.7 * foot), grass * (1.0 - 0.5 * foot), tar * (1.0 - 0.4 * foot)

        heath, grass, slag = heath * (1.0 - self.deep), grass * (1.0 - 0.7 * self.deep), slag * (1.0 - self.deep)
        w = {"VelBurnt": np.ones(SHAPE)}
        for name, layer in (("VelHeath", heath), ("VelGrass", grass), ("VelField", field), ("VelSlag", slag), ("VelGravel", gravel), ("VelSlate", slate), ("VelRoad", tar)):
            layer = np.clip(layer if name == "VelRoad" else box_blur(layer, 1), 0.0, 1.0)
            for other in w:
                w[other] = w[other] * (1.0 - layer)
            w[name] = layer
        total = sum(w.values())
        budget = 255 - LAYER_TRACE * len(LAYERS)
        ints = {n: np.floor(w[n] / total * budget).astype(np.int32) + LAYER_TRACE for n in LAYERS}
        ints["VelBurnt"] += 255 - sum(ints.values())
        self.W = {n: ints[n].astype(np.uint8) for n in LAYERS}

    def works_ground(self, mid, fine):
        """Trodden cinders of the three lies: round every dummy hall and drum and along the ring track, not one oval rug."""
        out = np.zeros(SHAPE)
        for r in self.spec.regions:
            if r.id.startswith(("hall", "drum", "chimney")) and r.id not in ("hall_10", "hall_11", "hall_12", "chimney_10"):
                d = self.signed(r.raw["polygon"], 1700.0)
                out = np.maximum(out, 0.9 * smoothstep(850.0, 100.0, d + 520.0 * mid + 200.0 * fine))
        ring = np.minimum.reduce([self.road_d[k] for k in ("ring_track", "ring_track_2", "ring_track_3")])
        out = np.maximum(out, 0.55 * smoothstep(330.0, 130.0, ring + 170.0 * mid + 100.0 * fine) * smoothstep(-0.7, 0.0, fine + mid))
        return np.maximum(out, 0.55 * self.works_paint * smoothstep(-0.05, 0.45, fbm(93, 24.0, 3) + 0.2 * fine))

    # ---- navigation ---------------------------------------------------------------------------------------------
    def closed_ground(self):
        """Where nobody may walk although it is level: the ravine beds, the stump hill and both spurs (they join the top of hill 1). The walls themselves are too steep."""
        return ((self.deep > 0.10) | ((self.massif < 0.0) & (self.high > 0.5))) & (self.d_out <= 600.0)

    def nav(self):
        """x, y, half x, half y, z0, z1, yaw.  null: nobody.  standin_infantry / standin_light: on crossings and stairs, only while the package Bridges is missing."""
        out = {"null": [], "standin_infantry": [], "standin_light": []}
        shut = self.closed_ground()
        self.shut = shut
        # hill sides and massif: boxes from the ground up; ravine: boxes that end below the decks
        ravine = self.deep > 0.10
        cells = lambda m, k: m[: VX // k * k, : VY // k * k].reshape(VX // k, k, VY // k, k).mean(axis=(1, 3)) >= 0.5
        for mask, z0, z1, k in ((shut & ~ravine, -300.0, 1600.0, 2), (shut & ravine, -1300.0, -70.0, 4)):
            for r0, r1, c0, c1 in rectangles(cells(mask, k), 1):
                x0, x1 = SIZE_X / 2.0 - (r1 * k - 0.5) * 100.0, SIZE_X / 2.0 - (r0 * k - 0.5) * 100.0
                y0, y1 = -SIZE_Y / 2.0 + (c0 * k - 0.5) * 100.0, -SIZE_Y / 2.0 + (c1 * k - 0.5) * 100.0
                out["null"].append([round(v, 1) for v in ((x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2, (y1 - y0) / 2, z0, z1, 0.0)])
        for i in ("f1", "f2") + tuple(BRG.STAIRS):                     # not hb2: what is shut when the map is saved never opens in play
            (cx, cy), yaw, length = BRG.frame(i)
            top = 1300.0 if i in BRG.STAIRS else 200.0
            out["standin_light" if i == "hb2" else "standin_infantry"].append([round(v, 1) for v in (cx, cy, length * 50.0, 640.0 if i == "hb2" else 330.0, -200.0, top, yaw)])
        return out

    # ---- output -------------------------------------------------------------------------------------------------
    @staticmethod
    def to_grid(a):
        return np.ascontiguousarray(a[::-1, :].T)

    def write(self):
        os.makedirs(OUT, exist_ok=True)
        fwd = lambda name: os.path.join(OUT, name).replace("\\", "/")
        files = {"height": fwd("Ger_Velbert_height.raw"), "layers": {}}
        np.clip(np.round(32768.0 + self.to_grid(self.Z) * 1.28), 0, 65535).astype("<u2").tofile(files["height"])
        np.save(fwd("height.npy"), self.Z.astype(np.float32))
        for name in LAYERS:
            files["layers"][name] = fwd("Ger_Velbert_layer_%s.raw" % name)
            self.to_grid(self.W[name]).tofile(files["layers"][name])
        spec, nav = self.spec, self.nav()
        r1 = lambda pts: [[round(float(a), 1), round(float(b), 1)] for a, b in pts]
        layout = {
            "map": MAP, "spec": SPEC_FILE.replace("\\", "/"),
            "landscape": {"components_x": COMPONENTS_X, "components_y": COMPONENTS_Y, "quads_per_component": QUADS, "quad_cm": QUAD_CM,
                          "verts_x": VX, "verts_y": VY, "size_x": SIZE_X, "size_y": SIZE_Y, "corner": [-SIZE_X / 2.0, -SIZE_Y / 2.0]},
            "bounds": {"xmin": spec.xmin, "xmax": spec.xmax, "ymin": spec.ymin, "ymax": spec.ymax},
            "corridors": CORRIDORS, "layers": LAYERS, "files": files, "rim_z": RIM_Z, "bed_z": BED, "nav": nav,
            "roads": {k: {"points": r1(p), "width": w} for k, (p, w) in self.roads.items()},
            "ways": [r1(p) for p in self.way_lines],
            "regions": [{"id": r.id, "kind": r.kind, "raw": r.raw} for r in spec.regions],
            "features": [{"id": f.id, "kind": f.kind, "points": [[float(a), float(b)] for a, b in f.points], "raw": f.raw} for f in spec.features],
            "paths": [{"id": p.id, "kind": p.kind, "width": p.width, "raw": p.raw, "points": [[float(a), float(b)] for a, b in p.pts]} for p in spec.paths],
        }
        with open(fwd("Ger_Velbert_layout.json"), "w") as handle:
            json.dump(layout, handle)
        self.profile(fwd("ground_profile.json"))
        self.preview()
        print("nav boxes", {k: len(v) for k, v in nav.items()}, " z %.0f .. %.0f" % (self.Z.min(), self.Z.max()))
        for name in LAYERS:
            print("layer %-10s %.3f" % (name, self.W[name][self.inside].mean() / 255.0))

    def profile(self, path):
        """What the other packages need to know about the ground: where the rims run and how high the finished ground is."""
        rims = {}
        for pid, p in self.pads.items():
            pts, line = np.asarray(p["polygon"], float), []
            for q, u in resample(np.vstack([pts, pts[:1]]), 400.0):
                if abs(q[0]) > self.spec.xmax or abs(q[1]) > self.spec.ymax:
                    continue
                n = np.array([u[1], -u[0]])
                if self.at(self.outline[pid], *(q + 300.0 * n)) < 0:
                    n = -n
                foot = q + n * 100.0 * p["blend_m"]
                line.append([round(float(v)) for v in (*q, self.at(self.Z, *(q - n * 300.0)), *foot, self.at(self.Z, *foot), math.degrees(math.atan2(n[1], n[0])))])
            rims[pid] = {"is": {"pad": "hill 1", "pad_2": "hill 2", "pad_3": "hill 3", "pad_4": "ravine 1 bed", "pad_5": "ravine 2 bed", "pad_6": "stump hill", "pad_7": "spur", "pad_8": "spur 2"}[pid],
                         "height": 100 * p["height_m"], "side_width": 100 * p["blend_m"], "line": line}
        with open(path, "w") as handle:
            json.dump({"note": "cm, x north, y east. Walls: V:/RR_Velbert/heath/wall_line.json (hard step 120 cm behind the lip); joints with bridges, stairs and ramps: V:/RR_Velbert/terrain/walls_and_bridges.txt. "
                               "line = [x, y of the layout's outline, z 3 m behind it, x, y 7 or 8 m before it, z there, bearing from the first to the second point].",
                       "height_grid": {"file": OUT + "/height.npy", "rows": "north to south", "cols": "west to east", "first": [SIZE_X / 2.0, -SIZE_Y / 2.0], "step_cm": 100},
                       "keep_free_purple_death": {"radius_cm": 2500, "at": PURPLE_DEATH}, "sides": rims}, handle)

    def preview(self):
        colours = {"VelBurnt": (74, 58, 46), "VelGrass": (136, 122, 78), "VelHeath": (104, 78, 84), "VelField": (112, 88, 62), "VelSlag": (60, 60, 66), "VelGravel": (140, 134, 122), "VelRoad": (108, 108, 110), "VelSlate": (88, 94, 102)}
        rgb = sum((self.W[n] / 255.0)[:, :, None] * np.array(c)[None, None, :] for n, c in colours.items())
        gx, gy = np.gradient(self.Z, axis=1) / QUAD_CM, np.gradient(self.Z, axis=0) / QUAD_CM
        rgb = np.clip(1.25 * rgb * np.clip(0.9 + 0.9 * (gx + gy) / 1.4, 0.25, 1.5)[:, :, None], 0, 255)
        r0, r1 = int((SIZE_X / 2 - self.spec.xmax) / 100), int((SIZE_X / 2 + self.spec.xmax) / 100)
        c0, c1 = int((SIZE_Y / 2 - self.spec.ymax) / 100), int((SIZE_Y / 2 + self.spec.ymax) / 100)
        rgb[[r0, r1], c0:c1] = (255, 220, 0)
        rgb[r0:r1, [c0, c1]] = (255, 220, 0)
        Image.fromarray(rgb.astype(np.uint8)).resize((VY * 2, VX * 2)).save(os.path.join(OUT, "preview.png"))
        slope = np.degrees(np.arctan(np.hypot(gx, gy)))
        img = np.zeros((VX, VY, 3), dtype=np.uint8)
        img[..., 0] = np.clip(slope * 5, 0, 255)
        img[..., 1] = np.clip((self.Z + 900.0) / 2300.0 * 255, 0, 255)
        img[self.shut, 2] = 255
        img[(slope > 44.0) & ~self.shut] = (255, 0, 255)
        Image.fromarray(img).save(os.path.join(OUT, "preview_slope.png"))


def main():
    gen = Gen()
    gen.build_heights()
    gen.build_layers()
    gen.write()
    import vel_tone
    vel_tone.write(gen)


if __name__ == "__main__":
    main()
