"""Terrain generator of Ger_Warschau: heights, paint layers, navigation boxes and a resolved layout, from MapDesigner layout C.

    python Source/Tools/WarsawMap/terrain/warsaw_terrain_gen.py        bare terrain; warsaw_dress_gen.py runs it with the city on it

Reads  MapDesigner/Warsaw/warsaw_C.layout.json (+X north, +Y east, cm) and Saved/Warsaw/escarpment/terrain_spec.json
       (ground that the Escarpment package stands on: straight slope, ramp beds, zoo pits).
Writes Saved/Warsaw/terrain/gen/: Ger_Warschau_height.raw, Ger_Warschau_layer_<Layer>.raw, Ger_Warschau_layout.json,
ground_profile.json (quay line, causeways: for the package River), preview.png, preview_slope.png.
Helpers and file formats as in ParisMap/terrain/paris_terrain_gen.py.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

RAILS_AT = (-19000.0, 32800.0)                         # origin of Saved/Warsaw/vault/rails.json
ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "MapDesigner"))
from mapdesigner.grid import Raster, Terrain  # noqa: E402
from mapdesigner.spec import Spec, dist_to_polyline  # noqa: E402

SPEC_FILE = os.path.join(ROOT, "MapDesigner", "Warsaw", "warsaw_C.layout.json")
ESC_FILE = os.path.join(ROOT, "Saved", "Warsaw", "escarpment", "terrain_spec.json")
OUT = os.environ.get("WARSAW_GEN_OUT") or os.path.join(ROOT, "Saved", "Warsaw", "terrain", "gen")

COMPONENTS_X = COMPONENTS_Y = 16          # 194 m past the play area north and south, 129 m east and west
QUADS, QUAD_CM = 63, 100.0
VX, VY = COMPONENTS_X * QUADS + 1, COMPONENTS_Y * QUADS + 1
SIZE_X, SIZE_Y = COMPONENTS_X * QUADS * QUAD_CM, COMPONENTS_Y * QUADS * QUAD_CM
SHAPE = (VX, VY)                          # work arrays: row = north..south, col = west..east

# children of the Berlin graph, so the layer names stay Berlin's: Ash = river sand and dust, Glass = old asphalt, Mud = cracked river bed
LAYERS = ["BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud"]
LAYER_TRACE = 2                           # of 255: a component missing a layer renders washed pale

UP, BED, ISLAND = 1200.0, -300.0, -100.0
SLUDGE_Z = -385.0                         # floor of the two channels, 85 cm under the bed
RIM_Z = 380.0                             # flat rim of the landscape, the horizon planes tuck under it
STAIRS = (-10300.0, -1500.0, 8200.0)      # the three stone steps, infantry only
STAIR_HALF = 220.0
BREACHES = (22500.0, 1800.0, -11200.0, -24500.0)     # fallen pieces of the quay wall: infantry climbs there
BREACH_HALF = 420.0
RAMPS, SLIPS = ("ksiazeca", "karowa", "mostowa"), ("slip_n", "slip_m", "slip_s")


def box_blur(a, r):
    r = int(round(r))
    if r <= 0:
        return a.astype(np.float64)
    out = a.astype(np.float64)
    for axis in (0, 1):
        pad = [(0, 0), (0, 0)]
        pad[axis] = (r + 1, r)
        c = np.cumsum(np.pad(out, pad, mode="edge"), axis=axis)
        n = out.shape[axis]
        out = (np.take(c, np.arange(2 * r + 1, 2 * r + 1 + n), axis=axis) - np.take(c, np.arange(0, n), axis=axis)) / (2 * r + 1)
    return out


def soft(mask, r):
    return box_blur(box_blur(mask.astype(np.float64), r), r)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def noise(seed, wavelength_cells, shape=SHAPE):
    rng = np.random.default_rng(seed)
    n = max(2, int(math.ceil(max(shape) / wavelength_cells)) + 3)
    img = Image.fromarray(rng.random((n, n)).astype(np.float32), mode="F").resize((int(n * wavelength_cells), int(n * wavelength_cells)), Image.BICUBIC)
    big = np.asarray(img, dtype=np.float64)[: shape[0], : shape[1]]
    return np.clip((big - big.mean()) / (big.std() + 1e-9) / 2.2, -1.0, 1.0)


def bilinear(field, r, c):
    """field at fractional rows and columns, wrapped round."""
    r, c = r % (field.shape[0] - 1), c % (field.shape[1] - 1)
    r0, c0 = r.astype(np.int32), c.astype(np.int32)
    a, b = r - r0, c - c0
    return (field[r0, c0] * (1 - a) + field[r0 + 1, c0] * a) * (1 - b) + (field[r0, c0 + 1] * (1 - a) + field[r0 + 1, c0 + 1] * a) * b


def fbm(seed, wavelength_cells, octaves=3):
    total, amp, norm = 0.0, 1.0, 0.0
    for k in range(octaves):
        total = total + amp * noise(seed + 17 * k, max(2.0, wavelength_cells / (2 ** k)))
        norm += amp
        amp *= 0.5
    return total / norm


# driven and trodden lanes: main gate to the silos and the loading place, second gate to the silos, two paths across Theatre Square
PLACE_LANES = [[(24561, -18644), (23000, -18350), (21400, -17500), (19900, -17000), (18600, -17100), (18000, -17600)], [(19900, -17000), (19300, -18300), (18500, -19600)],
               [(16372, -12695), (17548, -14313), (18200, -15800), (18600, -17100)], [(7000, -16100), (4600, -16900), (2300, -17000), (700, -18900)], [(4600, -16900), (3500, -19000)]]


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


def curve(points, step=250.0, passes=3):
    """Rounded copy of a polyline (Chaikin), ends kept."""
    pts = [np.asarray(p, float) for p in points]
    for _ in range(passes):
        new = [pts[0]]
        for a, b in zip(pts[:-1], pts[1:]):
            new += [a * 0.75 + b * 0.25, a * 0.25 + b * 0.75]
        pts = new + [pts[-1]]
    return [p for p, _ in resample(pts, step)]


class Gen:
    def __init__(self):
        self.spec = Spec(SPEC_FILE)
        with open(ESC_FILE) as handle:
            self.esc = json.load(handle)
        raster = Raster(self.spec, QUAD_CM)
        raster.xmax = SIZE_X / 2.0 + QUAD_CM / 2.0        # pixel centres on the landscape vertices
        raster.ymin = -SIZE_Y / 2.0 - QUAD_CM / 2.0
        raster.rows, raster.cols = VX, VY
        self.raster = raster
        self.masks = Terrain(self.spec, raster).region_masks
        self.X = (SIZE_X / 2.0 - np.arange(VX) * QUAD_CM)[:, None] * np.ones((1, VY))
        self.Y = np.ones((VX, 1)) * (-SIZE_Y / 2.0 + np.arange(VY) * QUAD_CM)[None, :]
        self.d_out = np.maximum(np.abs(self.X) - self.spec.xmax, np.abs(self.Y) - self.spec.ymax)
        self.inside = self.d_out <= 0.0
        self.out_masks = {}
        self.roads = self.road_lines()
        self.ramps = {f.id: (np.asarray(f.centreline, float), float(f.width), [100.0 * h for h in f.raw["heights_m"]]) for f in self.spec.features if f.kind == "ramp"}
        self.crossings = [f for f in self.spec.features if f.raw.get("wa") == "crossing"]
        self.shell_craters = self.crater_wet = self.ruin_stain = self.contact = self.front = None

    # ---- lookups ------------------------------------------------------------------------------------------------
    def look(self, *looks):
        m = np.zeros(SHAPE, dtype=bool)
        for r in self.spec.regions:
            if r.raw.get("look") in looks:
                m |= self.masks[r.id]
        return m

    def feature(self, fid):
        return next(f for f in self.spec.features if f.id == fid)

    def path(self, pid):
        return next(p for p in self.spec.paths if p.id == pid)

    def contour(self, cid):
        return np.asarray(next(c for c in self.spec.raw["elevation"]["contours"] if c["id"] == cid)["polygon"], float)

    def dist_line(self, pts, reach=6000.0):
        pts = np.asarray(pts, float)
        lo, hi = pts.min(axis=0) - reach, pts.max(axis=0) + reach
        near = (self.X >= lo[0]) & (self.X <= hi[0]) & (self.Y >= lo[1]) & (self.Y <= hi[1])
        d = np.full(SHAPE, 1e9)
        if near.any():
            d[near] = dist_to_polyline(np.c_[self.X[near], self.Y[near]], pts)
        return d

    def along_line(self, pts, reach=3000.0):
        """Distance to a polyline, the share of its length (0..1) at the nearest point, and whether the point lies beside it (not past an end)."""
        pts = np.asarray(pts, float)[:, :2]
        lo, hi = pts.min(axis=0) - reach, pts.max(axis=0) + reach
        near = (self.X >= lo[0]) & (self.X <= hi[0]) & (self.Y >= lo[1]) & (self.Y <= hi[1])
        x, y = self.X[near], self.Y[near]
        best, share, run = np.full(x.shape, 1e9), np.zeros(x.shape), 0.0
        for a, b in zip(pts[:-1], pts[1:]):
            d = b - a
            length = float(np.hypot(*d))
            s = np.clip(((x - a[0]) * d[0] + (y - a[1]) * d[1]) / length, 0.0, length)
            q = np.hypot(x - a[0] - d[0] / length * s, y - a[1] - d[1] / length * s)
            hit = q < best
            best, share = np.where(hit, q, best), np.where(hit, run + s, share)
            run += length
        dist, t = np.full(SHAPE, 1e9), np.zeros(SHAPE)
        dist[near], t[near] = best, share / run
        return dist, t, (t > 0.0) & (t < 1.0)

    def dist_point(self, p):
        return np.hypot(self.X - p[0], self.Y - p[1])

    def polygon(self, pts):
        img = Image.new("L", (VY, VX), 0)
        ImageDraw.Draw(img).polygon([((y + SIZE_Y / 2.0) / 100.0, (SIZE_X / 2.0 - x) / 100.0) for x, y in pts], fill=1)
        return np.asarray(img, dtype=bool)

    def at(self, field, x, y):
        r = min(max(int(round((SIZE_X / 2.0 - x) / QUAD_CM)), 0), VX - 1)
        c = min(max(int(round((y + SIZE_Y / 2.0) / QUAD_CM)), 0), VY - 1)
        return field[r, c]

    def road_lines(self):
        """{id: (points, width, tier)} of the layout's streets; those that end at the play edge go on to the rim of the landscape."""
        out = {}
        for p in [q for q in self.spec.paths if q.kind == "road"]:
            pts = [np.asarray(q, float) for q in p.pts]
            for end in (0, -1):
                a, b = pts[end], pts[1 if end == 0 else -2]
                if abs(a[0]) > self.spec.xmax - 300.0 or abs(a[1]) > self.spec.ymax - 300.0:
                    d = (a - b) / np.hypot(*(a - b))
                    far = a + d * 21000.0 + np.array([-d[1], d[0]]) * (1500.0 if (len(p.id) + end) % 2 else -1800.0)
                    pts.insert(0, far) if end == 0 else pts.append(far)
            width = float(p.width)
            out[p.id] = (curve(pts), width, "avenue" if width >= 2000 else "street" if width >= 1500 else "track")
        return out

    # ---- heights ------------------------------------------------------------------------------------------------
    def escarpment(self):
        """Straight slope from the foot line to the top line, as esc_line.natural() of the Escarpment package."""
        foot, top = self.contour("c_esc_foot"), self.contour("c_esc_top")
        in_foot, in_top = self.polygon(foot), self.polygon(top)
        d_foot, d_top = self.dist_line(np.vstack([foot, foot[:1]]), 1e6), self.dist_line(np.vstack([top, top[:1]]), 1e6)
        s = np.where(in_top, 1.0, np.where(in_foot, d_foot / np.maximum(d_foot + d_top, 1.0), 0.0))
        self.esc_s, self.esc_d = s, np.where(in_top, d_top, np.where(in_foot, 0.0, -d_foot))
        self.slope = (s > 0.0) & (s < 1.0)
        self.uphill = np.where(in_foot, d_foot, 0.0)               # cm from the foot line; Escarpment builds and paves 0 to 2700
        return UP * s

    def build_heights(self):
        spec, X, Y = self.spec, self.X, self.Y
        base = self.escarpment()
        rough = 24.0 * fbm(11, 80.0, 3) + 7.0 * noise(12, 9.0)

        town, rubble, scrub = self.look("ruin_hard", "house"), self.look("rubble"), self.look("scrub")
        rough += soft(town, 3) * (14.0 + 26.0 * np.abs(fbm(31, 7.0, 2)))
        rough += soft(rubble, 4) * (35.0 + 90.0 * np.abs(fbm(32, 9.0, 2)))
        rough += soft(scrub, 4) * (-12.0 + 22.0 * fbm(37, 12.0, 2))
        self.out_masks.update(town=town, rubble=rubble, scrub=scrub, park=self.look("park", "zoo", "meadow"))
        rough += soft(self.look("park", "zoo"), 4) * (-18.0 + 30.0 * fbm(41, 14.0, 2))

        road, carriage, sidewalk = np.full(SHAPE, 1e9), np.zeros(SHAPE), np.zeros(SHAPE)
        self.road_axis, self.tier_mask = np.full(SHAPE, 1e9), {k: np.zeros(SHAPE) for k in ("avenue", "street", "track")}
        for rid, (pts, width, tier) in self.roads.items():
            d, half = self.dist_line(pts), width / 2.0
            road, self.road_axis = np.minimum(road, d - half), np.minimum(self.road_axis, d)
            kerb = half - {"avenue": 300.0, "street": 250.0, "track": 200.0}[tier]
            lane = smoothstep(kerb + 60.0, kerb - 60.0, d if tier != "track" else d + 160.0 * noise(47, 6.0))
            carriage, self.tier_mask[tier] = np.maximum(carriage, lane), np.maximum(self.tier_mask[tier], lane)
            if tier != "track":
                sidewalk = np.maximum(sidewalk, smoothstep(half + 60.0, half - 40.0, d))
        hq = self.feature("hq").points[0]                         # the streets end at the old market under the base: no strip runs through the start
        self.dist_hq = np.hypot(self.X - hq[0], self.Y - hq[1])
        away = smoothstep(3300.0, 4300.0, self.dist_hq + 260.0 * noise(48, 9.0))
        carriage, sidewalk = carriage * away, sidewalk * away
        self.tier_mask = {k: v * away for k, v in self.tier_mask.items()}
        self.road_out, self.carriage, self.sidewalk = road, carriage, sidewalk
        rough *= 1.0 - 0.88 * smoothstep(260.0, 0.0, road)

        pads = self.look("cobble", "shelf", "goods", "fort", "station", "castle", "theatre", "church", "brewery", "power", "silo", "barracks", "tower", "glass")
        self.out_masks["pads"] = pads
        rough *= 1.0 - 0.88 * smoothstep(0.2, 0.9, soft(pads, 4))
        rough -= 12.0 * carriage * (1.0 - smoothstep(0.2, 0.8, soft(pads, 3)))

        for r in spec.regions:                               # the layout's craters and the sunk ground of the radixite fields
            if r.raw.get("look") == "crater":
                rad = r.raw["blob"]["r"]
                q = self.dist_point(r.raw["blob"]["at"]) / rad + 0.12 * noise(43, 5.0)
                depth = 0.19 * rad
                rough += -depth * np.clip(1.0 - q * q, 0.0, 1.0) ** 1.4 + 0.22 * depth * np.exp(-((q - 1.12) / 0.24) ** 2)
            elif r.raw.get("look") == "radix":
                q = self.dist_point(r.raw["blob"]["at"]) / (1.05 * r.raw["blob"]["r"]) + 0.10 * noise(44, 9.0)
                rough += -45.0 * np.clip(1.0 - q * q, 0.0, 1.0) + 22.0 * np.exp(-((q - 1.05) / 0.15) ** 2)
        if self.shell_craters is not None:
            rough += self.shell_craters
        near_slope = np.clip(1.6 * soft(self.slope, 3), 0.0, 1.0)       # walls stand on the slope: at most 15 cm of noise there
        rough = rough * (1.0 - near_slope) + np.clip(0.35 * rough, -14.0, 14.0) * near_slope
        Z = base + rough

        # the Citadel's ground: level inside, a dry ditch and a low crest outside, open where roads come in
        fort = np.asarray(self.path("fort_wall").pts, float)
        d = self.dist_line(np.vstack([fort, fort[:1]]), 9000.0)
        out = np.where(self.polygon(fort), -d, d)
        self.fort_out = out
        west = smoothstep(0.0, 500.0, self.esc_d) * (self.esc_s >= 1.0)        # never on the slope
        open_road = smoothstep(150.0, 900.0, road)
        ditch = -170.0 * np.exp(-((out - 1750.0) / 560.0) ** 2) + 150.0 * np.exp(-((out - 3500.0) / 1000.0) ** 2)
        Z += ditch * smoothstep(300.0, 1200.0, self.esc_d) * west * open_road
        level = smoothstep(1000.0, 550.0, out) * west
        Z = Z * (1.0 - level) + UP * level

        Z = self.river(Z)
        for fid in SLIPS:                                    # slipways through the quay wall
            pts, width, (h0, h1) = self.ramps[fid]
            dist, t, _ = self.along_line(pts)
            deck = h0 + (h1 - h0) * (0.35 * t + 0.65 * smoothstep(0.0, 1.0, t))                 # softer at both ends
            w = smoothstep(width / 2.0 + 130.0, width / 2.0 + 20.0, dist)
            w = np.maximum(w, smoothstep(width / 2.0 + 900.0, width / 2.0 + 20.0, dist) * (np.abs(Z - deck) < 90.0))   # no step where the ground is nearly level already
            Z = Z * (1.0 - w) + deck * w
        beds = np.zeros(SHAPE)
        for fid in RAMPS:                                    # beds under the Escarpment package's decks: a sharp step, its walls stand on it
            r = self.esc["ramps"][fid]
            line = np.asarray(r["centre_line"], float)
            dist, t, beside = self.along_line(line)
            run = np.r_[0.0, np.cumsum(np.hypot(*np.diff(line[:, :2], axis=0).T))]
            deck = np.interp(t, run / run[-1], line[:, 2])
            w = np.clip((r["natural_from"] - dist) / (r["natural_from"] - r["half_width"]), 0.0, 1.0) * beside
            Z = Z * (1.0 - w) + deck * w
            beds = np.maximum(beds, w)
        self.raised = np.zeros(SHAPE, dtype=bool)             # the street ground runs on to the parapet of the package Escarpment, about 11 m past the top line; a ramp bed wins
        with open(os.path.join(ROOT, "Saved", "Warsaw", "escarpment", "raise_area.json"), encoding="utf-8-sig") as handle:
            for area in json.load(handle)["areas"]:
                self.raised |= self.polygon(area["polygon"])
        self.raised &= beds <= 0.0
        with open(os.path.join(ROOT, "Saved", "Warsaw", "vault", "rails.json"), encoding="utf-8-sig") as handle:
            self.rail_d = np.min([self.dist_line(np.asarray(q, float)[:, :2] + RAILS_AT) for q in json.load(handle)["lines"]], axis=0)
        Z = np.where(self.raised, UP, Z)
        self.pits = [p for p in self.esc["zoo_pits"] if self.at(road, *p["at"]) > max(p["rx"], p["ry"]) + 100.0]        # two of them lie under Targowa
        for pit in self.pits:
            q = np.hypot((X - pit["at"][0]) / pit["rx"], (Y - pit["at"][1]) / pit["ry"])
            Z -= pit["depth"] * np.clip(1.0 - (q - 1.0) * min(pit["rx"], pit["ry"]) / 60.0, 0.0, 1.0)

        hq = self.feature("hq").points[0]                    # the building ground is really level
        Z *= 1.0 - 0.9 * smoothstep(7200.0, 6200.0, self.dist_point(hq))
        # outside the play area: lumpy ground, then the flat rim
        rise = smoothstep(1500.0, 9000.0, self.d_out) * (1.0 - self.bed_w)
        Z += rise * (120.0 + 160.0 * fbm(61, 38.0, 3))
        rim = SIZE_X / 2.0 - np.maximum(np.abs(X), np.abs(Y))
        w = smoothstep(4200.0, 900.0, rim)
        self.rise, self.Z = rise, Z * (1.0 - w) + RIM_Z * w

    def stair_ends(self, x0):
        """y of the top and of the foot of the slope at x0."""
        return tuple(float(np.interp(x0, *np.asarray(self.esc[k], float).T)) for k in ("top", "foot"))

    def bank_y(self, x, west=True):
        """y of the top edge of the bank (contour c_bed_rim), run on straight past its ends."""
        rim = self.contour("c_bed_rim")
        half = len(rim) // 2
        side = rim[:half] if west else rim[half:]
        side = side[np.argsort(side[:, 0])]
        lo, hi = (side[1, 1] - side[0, 1]) / (side[1, 0] - side[0, 0]), (side[-1, 1] - side[-2, 1]) / (side[-1, 0] - side[-2, 0])
        y = np.interp(x, side[:, 0], side[:, 1])
        return np.where(x < side[0, 0], side[0, 1] + lo * (x - side[0, 0]), np.where(x > side[-1, 0], side[-1, 1] + hi * (x - side[-1, 0]), y))

    def river(self, Z):
        """West: a quay wall, 3 m straight down. East: the beach. In the bed the island and two channels of sludge with a firm causeway at each crossing."""
        X, Y = self.X, self.Y
        yw, ye = self.bank_y(X), self.bank_y(X, False)
        self.west_d, self.east_d = Y - yw, ye - Y                # cm into the river from each bank
        breach = np.zeros(SHAPE)
        for x0 in BREACHES:
            breach = np.maximum(breach, smoothstep(BREACH_HALF + 260.0, BREACH_HALF, np.abs(X - x0) + 90.0 * noise(52, 3.0)))
        self.breach = breach
        wall = np.clip(self.west_d / 130.0, 0.0, 1.0)
        slope = smoothstep(-260.0, 560.0, self.west_d)
        west = wall * (1.0 - breach) + slope * breach
        wander = 260.0 * fbm(53, 34.0, 2)
        east = np.clip((self.east_d + wander) / 2000.0, 0.0, 1.0)
        east = 0.55 * east + 0.45 * smoothstep(0.0, 1.0, east)
        cut = np.minimum(west, east)
        flat = smoothstep(-900.0, -100.0, self.west_d) * (self.esc_s <= 0.0)          # the river road behind the wall is level
        Z = np.where((self.west_d > -900.0) & (self.east_d > 0.0), Z * (1.0 - flat), Z)

        bed = BED + 15.0 * fbm(54, 22.0, 3) + 9.0 * np.sin((Y - 0.35 * X) / 420.0 + 2.0 * fbm(55, 30.0, 2)) * smoothstep(0.1, 0.5, fbm(56, 40.0, 2))     # silt with sand waves
        foot, top = self.contour("c_isl_foot"), self.contour("c_isl_top")
        in_foot, in_top = self.polygon(foot), self.polygon(top)
        d_foot, d_top = self.dist_line(np.vstack([foot, foot[:1]])), self.dist_line(np.vstack([top, top[:1]]))
        isle = np.where(in_top, 1.0, np.where(in_foot, d_foot / np.maximum(d_foot + d_top, 1.0), 0.0))
        isle = smoothstep(0.0, 1.0, np.clip(isle + 0.10 * fbm(57, 12.0, 2) * (isle > 0.02), 0.0, 1.0))
        self.island = isle
        bed = bed + isle * (ISLAND - BED) + isle * 22.0 * fbm(58, 16.0, 2)

        self.sludge = np.zeros(SHAPE)
        self.sludge_lines = {}
        for r in [q for q in self.spec.regions if q.raw.get("look") == "sludge"]:
            pts = [np.asarray(p, float) for p in r.raw["line"]]
            for end, nxt in ((0, 1), (-1, -2)):
                if r.id == "sludge_w":                    # the east channel starts and ends in the west one
                    d = (pts[end] - pts[nxt]) / np.hypot(*(pts[end] - pts[nxt]))
                    pts.insert(0, pts[0] + d * 20000.0) if end == 0 else pts.append(pts[-1] + d * 20000.0)
            line = curve(pts, 200.0, 2)
            self.sludge_lines[r.id] = line
            d = self.dist_line(line) + 85.0 * noise(59, 7.0) + 45.0 * noise(60, 3.0)
            self.sludge = np.maximum(self.sludge, smoothstep(1010.0, 830.0, d))
        causeway, calm = np.zeros(SHAPE), np.zeros(SHAPE)
        for f in self.crossings:
            u, v = self.crossing_frame(f)
            off = np.maximum(np.maximum(np.abs(u) - 1300.0, np.abs(v) - f.width / 2.0), 0.0)
            calm = np.maximum(calm, smoothstep(800.0, 450.0, off))          # the River package's decks meet a level bed
            causeway = np.maximum(causeway, smoothstep(f.width / 2.0 + 170.0, f.width / 2.0 + 20.0, np.abs(v) + 40.0 * noise(62, 4.0)) * (np.abs(u) < 1700.0))
        self.causeway = causeway * (self.sludge > 0.01)
        wet = self.sludge * (1.0 - causeway)
        bed = bed * (1.0 - calm) + np.maximum(BED, BED + isle * (ISLAND - BED)) * calm
        bed = bed * (1.0 - wet) + SLUDGE_Z * wet
        bed = bed * (1.0 - self.causeway) + (BED - 8.0) * self.causeway
        choke = smoothstep(15500.0, 19000.0, np.abs(X) - self.spec.xmax + 500.0 * noise(63, 9.0))        # silted up before the rim of the landscape
        bed = bed * (1.0 - choke) + (RIM_Z - 80.0) * choke
        self.wet = wet * (1.0 - choke) * (cut > 0.5)
        self.bed_w = cut
        self.out_masks["river"] = cut > 0.01
        return Z * (1.0 - cut) + bed * cut

    def crossing_frame(self, f, X=None, Y=None):
        """(along the crossing, across it) from its middle."""
        b = math.radians(f.raw["bearing"])
        x, y = (self.X if X is None else X) - f.points[0][0], (self.Y if Y is None else Y) - f.points[0][1]
        return x * math.cos(b) + y * math.sin(b), -x * math.sin(b) + y * math.cos(b)

    # ---- paint --------------------------------------------------------------------------------------------------
    def build_layers(self):
        n_big, n_mid, n_fine, n_grit = fbm(81, 60.0, 3), fbm(82, 18.0, 2), noise(83, 5.0), noise(84, 2.4)
        X, Y = self.X, self.Y
        face = np.clip(4.0 * self.esc_s * (1.0 - self.esc_s), 0.0, 1.0) * ~self.raised
        praga = (self.east_d < 0.0).astype(float)
        worn = smoothstep(-0.9, -0.45, n_mid + 0.5 * n_fine)
        frayed = lambda look, r, k=0.16: smoothstep(0.36, 0.64, soft(self.look(*look), r) + k * n_mid + 0.10 * n_fine)

        # streets: avenues and squares by surface
        avenue, street, track = self.tier_mask["avenue"], self.tier_mask["street"], self.tier_mask["track"]
        patch = smoothstep(-0.05, 0.20, fbm(85, 34.0, 2) + 0.15 * n_fine)              # long runs of asphalt over the setts
        tar = np.maximum(0.96 * avenue, 0.9 * street * patch)
        cobble = 0.96 * street * (1.0 - patch)
        pavement = np.clip(self.sidewalk - self.carriage, 0.0, 1.0)
        cobble = np.maximum(cobble, 0.55 * pavement * smoothstep(-0.3, 0.1, n_mid + 0.4 * n_fine))
        square = frayed(("cobble",), 3) * (1.0 - self.bed_w)
        holes = smoothstep(0.26, 0.40, fbm(141, 4.5, 2) + 0.22 * n_grit)                          # stones torn out in beds of 2 to 5 m
        dust = 0.42 * smoothstep(-0.05, 0.45, fbm(142, 13.0, 3) + 0.25 * n_fine)                  # brown dirt over parts of every square
        cobble = np.maximum(cobble, 0.94 * square * worn * (1.0 - 0.88 * holes) * (1.0 - dust))
        tar = tar * (1.0 - 0.8 * square)

        # goods yard: cinders and oil between the rails; the fort's court: worn setts, tar at the stands
        goods = frayed(("goods",), 4)
        tar = np.maximum(tar, goods * 0.75 * smoothstep(-0.5, 0.3, n_mid + 0.5 * n_fine))
        fort = smoothstep(150.0, -150.0, self.fort_out + 90.0 * n_fine)
        cobble = np.maximum(cobble, 0.85 * fort * smoothstep(-0.55, 0.0, n_mid + 0.4 * n_fine))
        tar = np.maximum(tar, 0.7 * fort * smoothstep(0.15, 0.55, fbm(86, 20.0, 2)))
        # two empty places get large shapes that read from the player camera: remains of paving with a clear edge, damp dark hollows, driven and trodden lanes. Paint only
        place = smoothstep(500.0, -300.0, np.maximum(np.abs(X - 4000.0) - 3100.0, np.abs(Y + 17250.0) - 2150.0) + 420.0 * n_mid + 90.0 * n_fine)
        yard = fort * smoothstep(6200.0, 4800.0, self.dist_point((18700.0, -17600.0)) + 700.0 * n_mid)
        shape = np.maximum(place, yard)
        paved = smoothstep(-0.035, 0.035, fbm(151, 17.0, 3) + 0.10 * n_fine + 0.05 + 0.06 * place)
        damp = smoothstep(0.10, 0.24, fbm(152, 14.0, 3) + 0.10 * n_fine) * (1.0 - 0.75 * paved)
        lane = smoothstep(330.0, 210.0, np.minimum.reduce([self.dist_line(np.array(q, float)) for q in PLACE_LANES]) + 60.0 * n_fine + 60.0 * n_mid) * shape
        cobble = cobble * (1.0 - shape) + shape * 0.96 * paved * (1.0 - 0.70 * lane)
        tar = tar * (1.0 - shape) + shape * np.maximum(0.80 * damp, np.maximum(0.62 * lane, 0.16 * (1.0 - paved)))

        # the old Praga market under the base: one whole old square with worn beds, and the ways of the carts worn in: in from the western street,
        # out by the three ways in the east. Paint only: the ground stays level and free for the base
        hq = self.feature("hq").points[0]
        x, y = X - hq[0], Y - hq[1]
        on = smoothstep(6900.0, 5400.0, self.dist_hq + 900.0 * n_mid)
        market = smoothstep(4300.0, 3100.0, ((np.abs(x) / 1.12) ** 4 + np.abs(y) ** 4) ** 0.25 + 900.0 * n_mid + 260.0 * n_fine)
        whole = smoothstep(-1.15, -0.45, fbm(131, 10.0, 3) + 0.30 * n_fine + 0.22 * n_grit)              # wide soft edges: grass and dirt creep in between the stones
        ways = 1e6 * np.ones(SHAPE)
        for line in (((0, -11500), (150, -6000), (300, -3900), (1700, -3000), (2900, -900), (2850, 1300), (1500, 2800), (100, 4600), (-250, 7000)),
                     ((300, -3900), (-1300, -3000), (-2650, -900), (-2700, 1300), (-3700, 3000), (-5600, 3900), (-8000, 4300)), ((2850, 1300), (4200, 2500), (7800, 3300))):
            curve = np.array(line, float)
            for _ in range(3):                                                                         # corners cut three times: a curve
                a, b = curve[:-1], curve[1:]
                curve = np.vstack([curve[:1], np.stack([0.75 * a + 0.25 * b, 0.25 * a + 0.75 * b], 1).reshape(-1, 2), curve[-1:]])
            ways = np.minimum(ways, self.dist_line(curve + np.array(hq)))
        way = smoothstep(330.0, 110.0, ways + 120.0 * n_fine + 90.0 * n_mid) * smoothstep(8200.0, 5200.0, self.dist_hq)
        grime = market * (0.30 + 0.45 * smoothstep(-0.6, 0.9, fbm(134, 14.0, 3) + 0.3 * n_fine))                    # cinders and brown dirt on the setts: this place alone was too light
        cobble = np.maximum(cobble, 0.94 * market * whole) * (1.0 - 0.42 * way) * (1.0 - 0.55 * grime)
        sand = on * 0.34 * (1.0 - market * whole) * smoothstep(-0.2, 0.35, fbm(132, 11.0, 2) + 0.3 * n_fine)
        tar = np.maximum(tar, on * 0.55 * (1.0 - market * whole) * smoothstep(0.02, 0.34, fbm(133, 9.0, 2) + 0.25 * n_fine))      # cinders and oil
        tar = np.maximum(tar, 0.62 * grime)
        tar = np.maximum(tar, 0.50 * way * smoothstep(-1.1, 0.2, n_mid + 0.4 * n_fine))

        # sand and dust: the beach, the island, Praga's open ground, plaster over the rubble lots
        beach = smoothstep(-1500.0, -300.0, self.east_d + 420.0 * n_mid + 200.0 * n_fine) * smoothstep(3000.0, 1900.0, self.east_d + 300.0 * n_mid)
        sand = np.maximum(sand, 0.70 * beach)
        sand = np.maximum(sand, 0.78 * smoothstep(0.42, 0.72, self.island + 0.14 * n_mid + 0.06 * n_fine) * self.bed_w)      # the crown; its foot stays dark mud
        silt = self.bed_w * smoothstep(0.12, 0.55, fbm(87, 26.0, 3) + 0.18 * n_fine)                      # sand banks in the bed
        sand = np.maximum(sand, 0.75 * silt * (1.0 - self.wet))
        lots = np.zeros(SHAPE)
        for i, reg in enumerate([q for q in self.spec.regions if q.raw.get("look") in ("ruin_hard", "rubble", "house")]):
            if (i * 7) % 5 < 2:
                lots = np.maximum(lots, self.masks[reg.id].astype(float))
        sand = np.maximum(sand, 0.55 * smoothstep(0.35, 0.65, soft(lots, 4) + 0.25 * n_mid))
        sand = np.maximum(sand, 0.30 * praga * smoothstep(0.05, 0.45, n_big + 0.35 * n_mid))
        sand = np.maximum(sand, 0.55 * pavement * smoothstep(-0.2, 0.3, -n_mid + 0.4 * n_fine))
        sand = np.maximum(sand, 0.6 * track * worn)

        # dry grass: glacis, parks, cleared lots, the slope, and what thirty years let grow between the plots
        grass = 0.96 * frayed(("park", "zoo", "scrub"), 4)
        meadow = smoothstep(11600.0, 9200.0, self.dist_point((18700.0, -17900.0)) + 900.0 * n_mid) * (self.esc_s >= 1.0) * smoothstep(-50.0, 350.0, self.fort_out)
        grass = np.maximum(grass, meadow * smoothstep(-0.75, -0.2, n_mid + 0.45 * n_fine))
        slip_scar = smoothstep(0.18, 0.5, fbm(91, 15.0, 3) + 0.2 * n_fine)                    # bare earth where the slope slid
        grass = np.maximum(grass, 0.95 * smoothstep(0.02, 0.3, face) * (1.0 - 0.85 * slip_scar))
        wild = smoothstep(0.12, 0.42, fbm(88, 30.0, 3) + 0.12 * n_fine) * (1.0 - self.bed_w) * smoothstep(-200.0, 700.0, self.road_out)
        grass = np.maximum(grass, 0.75 * wild)
        grass = np.maximum(grass, 0.55 * self.island * smoothstep(0.15, 0.45, fbm(89, 13.0, 2) + 0.15 * n_grit))
        paths = self.park_paths()
        grass, sand = grass * (1.0 - 0.92 * paths), np.maximum(sand, 0.8 * paths * worn)

        # the slope: damp dark earth at the foot, brown and worn above, streaks down the fall line, nothing across it; the upper street begins at 26 m
        street_side = ndimage.binary_dilation(self.raised, iterations=1)               # painted like the street behind it
        up, wash = np.where(street_side, 40.0, self.uphill / 100.0), bilinear(fbm(134, 5.0, 2), (X + SIZE_X / 2.0) / 100.0 * 2.2, self.uphill / 100.0 / 4.5)
        on_slope = smoothstep(0.0, 1.0, up) * smoothstep(19.0, 17.0, up)
        shade = np.where(up < 6.0, 0.62, 0.36 + 0.26 * smoothstep(9.0, 6.0, up)) + 0.28 * wash
        tar = np.maximum(tar * (1.0 - on_slope), on_slope * np.clip(shade, 0.0, 0.9))
        grass, sand, cobble = grass * (1.0 - 0.55 * on_slope), sand * (1.0 - on_slope), cobble * (1.0 - on_slope)

        # the bed: cracked mud everywhere, wet and dark in the channels
        mud = np.maximum(np.clip(self.bed_w * (1.0 - 0.15 * n_big), 0.0, 1.0), self.wet)
        mud = np.maximum(mud, 0.45 * slip_scar * smoothstep(0.05, 0.4, face))
        for reg in self.spec.regions:
            if reg.raw.get("look") in ("crater", "radix"):
                q = self.dist_point(reg.raw["blob"]["at"]) / reg.raw["blob"]["r"] + 0.18 * n_fine
                mud = np.maximum(mud, 0.85 * smoothstep(1.15, 0.6, q))
        rim = np.exp(-((self.sludge - 0.35) / 0.25) ** 2) * self.bed_w
        sand = sand * (1.0 - self.wet) * (1.0 - 0.5 * rim)
        # what the river left: long pale streaks along the flow and old water lines at four heights round the island and on the beach
        flow = fbm(92, 15.0, 3)
        along = ((X + SIZE_X / 2.0) / 100.0 / 7.5, (self.west_d + 0.12 * 1000.0 * n_mid) / 100.0 / 1.35 + 300.0)            # 7 times longer than wide
        streak = bilinear(flow, *along)
        tongue = smoothstep(0.08, 0.36, streak + 0.10 * n_mid + 0.05 * n_fine)
        level = self.Z + 7.0 * n_mid + 3.0 * n_fine
        lines = np.zeros(SHAPE)
        for z0, strong in ((-262.0, 1.0), (-226.0, 0.7), (-186.0, 0.85), (-146.0, 0.55)):
            lines = np.maximum(lines, strong * np.exp(-((level - z0) / 6.5) ** 2))
        shore = self.bed_w * (1.0 - self.wet) * np.clip(np.maximum(smoothstep(0.03, 0.12, self.island), smoothstep(2300.0, 1700.0, self.east_d)), 0.0, 1.0)
        lines *= shore * smoothstep(-0.55, -0.1, n_mid + 0.5 * n_fine)
        crown = soft(self.island, 9) + 0.10 * n_mid + 0.04 * n_fine                          # the dark, once wet foot reaches 6 to 10 m up the island
        foot_isle = smoothstep(0.02, 0.14, self.island) * smoothstep(0.93, 0.74, crown) * self.bed_w * (1.0 - self.causeway)
        washed = smoothstep(-0.30, 0.25, streak + 0.12 * n_fine)
        sand = sand * (1.0 - self.island * (1.0 - foot_isle) * 0.62 * (1.0 - washed))
        sand = np.maximum(sand * (1.0 - 0.9 * foot_isle), 0.75 * lines)
        bank = np.clip(2.2 * box_blur(self.wet, 5), 0.0, 1.0)                                # 3 to 6 m beside the sludge: soft ground, no plates
        sand = np.maximum(sand, self.bed_w * (1.0 - self.wet) * np.maximum(0.82 * tongue, 0.5 * bank * smoothstep(-0.4, 0.3, n_mid)))
        tar = np.maximum(np.maximum(tar * (1.0 - self.bed_w), 0.42 * foot_isle * (1.0 - lines)), 0.85 * self.wet)                          # black under the sludge
        if self.crater_wet is not None:
            mud = np.maximum(mud, 0.8 * self.crater_wet)
            cobble, tar = cobble * (1.0 - 0.8 * self.crater_wet), tar * (1.0 - 0.8 * self.crater_wet * (1.0 - self.bed_w))
        if self.ruin_stain is not None:                                                      # under the ruins: brick rubble and soot, no fresh paving
            k = self.ruin_stain
            cobble, tar, sand, grass = cobble * (1.0 - 0.7 * k), tar * (1.0 - 0.6 * k), sand * (1.0 - 0.7 * k), grass * (1.0 - 0.6 * k)
        if self.contact is not None:
            foot = np.clip(self.contact * (1.0 - self.carriage) * (0.75 + 0.25 * n_fine), 0.0, 1.0)
            tar = np.maximum(tar, 0.5 * foot)
            sand, grass, cobble = sand * (1.0 - 0.6 * foot), grass * (1.0 - 0.6 * foot), cobble * (1.0 - 0.45 * foot)
        if self.front is not None:                                                           # broken pavement along the house fronts, down to the street
            slabs = self.front * smoothstep(-0.75, -0.2, n_mid + 0.6 * n_fine + 0.3 * n_grit) * (1.0 - self.carriage)
            cobble, grass, tar = np.maximum(cobble, 0.86 * slabs), grass * (1.0 - 0.8 * slabs), tar * (1.0 - 0.5 * slabs)
        cinder = np.clip(smoothstep(560.0, 330.0, self.rail_d + 110.0 * n_mid + 60.0 * n_fine) + 0.8 * smoothstep(4200.0, 2600.0, self.dist_point(RAILS_AT)) * smoothstep(1100.0, 700.0, self.rail_d), 0.0, 1.0)
        tar = np.maximum(tar, cinder * (0.62 + 0.25 * n_mid))                                 # coal and cinders 4 m to both sides of the goods tracks and round the junction; the ballast is a mesh
        grass, cobble, sand = grass * (1.0 - 0.85 * cinder), cobble * (1.0 - 0.8 * cinder), sand * (1.0 - 0.9 * cinder)
        grass *= 1.0 - np.clip(self.carriage, 0.0, 1.0)
        sand *= 1.0 - 0.85 * np.maximum(avenue, street) * (1.0 - self.bed_w)
        dusty = smoothstep(0.25, 0.6, fbm(90, 12.0, 3)) * np.maximum(avenue, street)         # sand blown over the carriageway in tongues
        sand = np.maximum(sand, 0.45 * dusty)
        # past the line of play: darker and wilder
        edge = smoothstep(-200.0, 900.0, self.d_out + 350.0 * n_mid) * (1.0 - self.bed_w)
        cobble, sand, tar = cobble * (1.0 - 0.7 * edge), sand * (1.0 - 0.45 * edge), np.maximum(tar, 0.28 * edge)

        w = {"BerlinRubble": np.ones(SHAPE)}
        for name, layer in (("BerlinMud", mud), ("BerlinScrub", grass), ("BerlinAsh", sand), ("BerlinCobble", cobble), ("BerlinGlass", tar)):
            layer = np.clip(layer if name in ("BerlinCobble", "BerlinGlass") else box_blur(layer, 1), 0.0, 1.0)
            for other in w:
                w[other] = w[other] * (1.0 - layer)
            w[name] = layer
        plain = smoothstep(3500.0, 1200.0, SIZE_X / 2.0 - np.maximum(np.abs(X), np.abs(Y)))
        for name in w:
            w[name] = w[name] * (1.0 - plain) + (plain if name == "BerlinRubble" else 0.0)
        total = sum(w.values())
        budget = 255 - LAYER_TRACE * len(LAYERS)
        ints = {n: np.floor(w[n] / total * budget).astype(np.int32) + LAYER_TRACE for n in LAYERS}
        ints["BerlinRubble"] += 255 - sum(ints.values())
        self.W = {n: ints[n].astype(np.uint8) for n in LAYERS}

    def park_paths(self):
        """Saxon Garden: a long axis, a cross walk, two diagonals and the ring of the fountain."""
        reg = next(r for r in self.spec.regions if r.id == "saxon").raw["rect"]
        x, y = self.X - reg["at"][0], self.Y - reg["at"][1]
        hx, hy = reg["size"][0] / 2.0, reg["size"][1] / 2.0
        inside = (np.abs(x) < hx) & (np.abs(y) < hy)
        band = lambda d, half: smoothstep(half + 80.0, half - 50.0, np.abs(d) + 45.0 * noise(94, 4.0))
        out = np.maximum(band(x, 260.0), band(y, 210.0))
        for s in (1.0, -1.0):
            out = np.maximum(out, band((x - s * y) / math.sqrt(2.0), 160.0))
        out = np.maximum(out, band(np.hypot(x, y) - 1050.0, 230.0))
        out = np.maximum(out, band(np.maximum(np.abs(x) - hx, np.abs(y) - hy) + 420.0, 130.0))
        return out * inside

    # ---- navigation boxes ---------------------------------------------------------------------------------------
    def nav(self):
        """x, y, half x, half y, z0, z1, yaw.  null: nobody; infantry: only soldiers; light: no medium and no heavy tanks.
        slope_*: the same on the escarpment, only placed while the Escarpment package (WAR_ESC_NavLine) is missing."""
        out = {k: [] for k in ("null", "infantry", "light", "slope_null", "slope_infantry")}
        box = lambda kind, x, y, hx, hy, z0, z1, yaw=0.0: out[kind].append([round(float(v), 1) for v in (x, y, hx, hy, z0, z1, yaw)])
        xm, ym = self.spec.xmax + 300.0, self.spec.ymax + 300.0

        def strip(points, free, half, z0, z1, kind="null", longest=1200.0):
            """Turned boxes along a line wherever free(point) is False."""
            run, heading = [], None

            def flush():
                if len(run) > 1:
                    a, b = run[0], run[-1]
                    d = b - a
                    box(kind, *((a + b) / 2.0), np.hypot(*d) / 2.0 + 60.0, half, z0, z1, math.degrees(math.atan2(d[1], d[0])))
            for p, u in resample(points, 100.0):
                if abs(p[0]) > xm or abs(p[1]) > ym or free(p):
                    flush()
                    run = []
                    continue
                if run and (np.hypot(*(p - run[0])) > longest or float(np.dot(u, heading)) < 0.985):
                    flush()
                    run = [run[-1]]
                    heading = u
                if not run:
                    heading = u
                run.append(p)
            flush()

        def on_crossing(p):
            for f in self.crossings:
                u, v = self.crossing_frame(f, p[0], p[1])
                if abs(u) < 2200.0 and abs(v) < f.width / 2.0 + 60.0:
                    return True
            return False
        for line in self.sludge_lines.values():
            strip(line, on_crossing, 930.0, -900.0, -180.0)
        for f in self.crossings:
            if f.width < 800:
                box("light", f.points[0][0], f.points[0][1], 1350.0, f.width / 2.0 + 90.0, -700.0, 150.0, f.raw["bearing"])
        # quay wall: a box over its brink, open at the slipways, soldiers climb the fallen pieces
        slips = [(self.ramps[k][0][0][0], self.ramps[k][1] / 2.0 + 30.0) for k in SLIPS]
        quay = [np.array([x, float(self.bank_y(np.array(x))) + 60.0]) for x in np.arange(-31300.0, 31301.0, 100.0)]
        strip(quay, lambda p: any(abs(p[0] - x) < h for x, h in slips) or any(abs(p[0] - x) < BREACH_HALF for x in BREACHES), 170.0, -700.0, 260.0)
        for x in BREACHES:
            box("infantry", x, float(self.bank_y(np.array(x))) + 150.0, BREACH_HALF + 40.0, 520.0, -700.0, 260.0)
        # the slipway behind the pontoon wreck (7 m) stays open to all: the layout only closes the wreck itself
        # stand-in for WAR_ESC_NavLine: the middle of the slope, open at the ramps and the steps
        middle = (np.asarray(self.esc["top"], float) + np.asarray(self.esc["foot"], float)) / 2.0
        free = np.zeros(SHAPE, dtype=bool)
        for fid in RAMPS:
            free |= self.along_line(self.esc["ramps"][fid]["centre_line"])[0] < self.ramps[fid][1] / 2.0 + 20.0
        for x0 in STAIRS:
            free |= np.abs(self.X - x0) < STAIR_HALF
        strip(middle, lambda p: self.at(free, p[0], p[1]), 260.0, -200.0, 1700.0, "slope_null")
        for x0 in STAIRS:
            y0, y1 = self.stair_ends(x0)
            box("slope_infantry", x0, (y0 + y1) / 2.0, STAIR_HALF + 60.0, (y1 - y0) / 2.0 + 60.0, -200.0, 1700.0)
        return out

    # ---- output -------------------------------------------------------------------------------------------------
    @staticmethod
    def to_grid(a):
        return np.ascontiguousarray(a[::-1, :].T)

    def write(self):
        os.makedirs(OUT, exist_ok=True)
        fwd = lambda name: os.path.join(OUT, name).replace("\\", "/")
        files = {"height": fwd("Ger_Warschau_height.raw"), "layers": {}}
        np.clip(np.round(32768.0 + self.to_grid(self.Z) * 1.28), 0, 65535).astype("<u2").tofile(files["height"])
        for name in LAYERS:
            files["layers"][name] = fwd("Ger_Warschau_layer_%s.raw" % name)
            self.to_grid(self.W[name]).tofile(files["layers"][name])
        spec, nav = self.spec, self.nav()
        r1 = lambda pts: [[round(float(a), 1), round(float(b), 1)] for a, b in pts]
        layout = {
            "map": "/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau", "spec": SPEC_FILE.replace("\\", "/"),
            "landscape": {"components_x": COMPONENTS_X, "components_y": COMPONENTS_Y, "quads_per_component": QUADS, "quad_cm": QUAD_CM,
                          "verts_x": VX, "verts_y": VY, "size_x": SIZE_X, "size_y": SIZE_Y, "corner": [-SIZE_X / 2.0, -SIZE_Y / 2.0]},
            "bounds": {"xmin": spec.xmin, "xmax": spec.xmax, "ymin": spec.ymin, "ymax": spec.ymax},
            "layers": LAYERS, "files": files, "rim_z": RIM_Z, "bed_z": BED, "nav": nav,
            "roads": {k: {"points": r1(p), "width": w, "tier": t} for k, (p, w, t) in self.roads.items()},
            "sludge": {k: r1(p) for k, p in self.sludge_lines.items()},
            "regions": [{"id": r.id, "kind": r.kind, "raw": r.raw} for r in spec.regions],
            "features": [{"id": f.id, "kind": f.kind, "points": [[float(a), float(b)] for a, b in f.points], "raw": f.raw} for f in spec.features],
            "paths": [{"id": p.id, "kind": p.kind, "width": p.width, "raw": p.raw, "points": [[float(a), float(b)] for a, b in p.pts]} for p in spec.paths],
        }
        with open(fwd("Ger_Warschau_layout.json"), "w") as handle:
            json.dump(layout, handle)
        with open(fwd("ground_profile.json"), "w") as handle:
            json.dump({"note": "cm. quay: top edge of the quay wall (street 0, bed -300), the landscape falls within 1.3 m of it. Bed noise +-25 cm.",
                       "quay": [[float(x), round(float(self.bank_y(np.array(x))))] for x in np.arange(-34000.0, 34001.0, 500.0)],
                       "quay_breaches_x": list(BREACHES), "quay_breach_half_width": BREACH_HALF,
                       "causeways": [{"id": f.id, "at": [float(v) for v in f.points[0]], "bearing": f.raw["bearing"], "width": f.width, "ground_z": BED - 8.0} for f in self.crossings],
                       "sludge_floor_z": SLUDGE_Z, "sludge_width": 1900, "sludge": layout["sludge"]}, handle, indent=1)
        self.preview()
        print("nav boxes", {k: len(v) for k, v in nav.items()})
        for name in LAYERS:
            print("layer %-13s %.3f" % (name, self.W[name][self.inside].mean() / 255.0))

    def preview(self):
        colours = {"BerlinRubble": (112, 96, 84), "BerlinAsh": (178, 164, 138), "BerlinCobble": (104, 104, 106),
                   "BerlinGlass": (52, 52, 56), "BerlinScrub": (118, 112, 66), "BerlinMud": (92, 78, 64)}
        rgb = sum((self.W[n] / 255.0)[:, :, None] * np.array(c)[None, None, :] for n, c in colours.items())
        gx, gy = np.gradient(self.Z, axis=1) / QUAD_CM, np.gradient(self.Z, axis=0) / QUAD_CM
        rgb = np.clip(rgb * np.clip(0.9 + 1.2 * (gx + gy) / 1.4, 0.25, 1.4)[:, :, None], 0, 255)
        r0, r1 = int((SIZE_X / 2 - self.spec.xmax) / 100), int((SIZE_X / 2 + self.spec.xmax) / 100)
        c0, c1 = int((SIZE_Y / 2 - self.spec.ymax) / 100), int((SIZE_Y / 2 + self.spec.ymax) / 100)
        rgb[[r0, r1], c0:c1] = (255, 220, 0)
        rgb[r0:r1, [c0, c1]] = (255, 220, 0)
        Image.fromarray(rgb.astype(np.uint8)).resize((VY * 2, VX * 2)).save(os.path.join(OUT, "preview.png"))
        slope = np.degrees(np.arctan(np.hypot(gx, gy)))
        img = np.zeros((VX, VY, 3), dtype=np.uint8)
        img[..., 0] = np.clip(slope * 5, 0, 255)
        img[..., 1] = np.clip((self.Z + 500.0) / 2000.0 * 255, 0, 255)
        img[slope > 44.0] = (255, 0, 255)
        Image.fromarray(img).save(os.path.join(OUT, "preview_slope.png"))


def main():
    gen = Gen()
    gen.build_heights()
    gen.build_layers()
    gen.write()


if __name__ == "__main__":
    main()
