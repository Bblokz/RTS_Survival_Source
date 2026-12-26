"""Terrain generator for Coop_Paris: heights, paint layers and a resolved layout, from the MapDesigner layout A.

    python Source/Tools/ParisMap/terrain/paris_terrain_gen.py

Reads  MapDesigner/ParisCoop/paris_A.layout.json (+X north, +Y east, cm) and the seine agent's seine_line.py.
Writes Saved/Paris/terrain/gen_r3/: Coop_Paris_height.raw, Coop_Paris_layer_<Layer>.raw, Coop_Paris_layout.json
(landscape grid, features, paths, nav boxes), Coop_Paris_masks.npz, preview.png, preview_slope.png.
The helpers are copied from berlin_terrain_gen.py. Same file formats as there.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "MapDesigner"))
sys.path.insert(0, os.path.join(ROOT, "Source", "Tools", "ParisMap", "seine"))
from mapdesigner.grid import Raster, Terrain  # noqa: E402
from mapdesigner.spec import Spec, dist_to_polyline  # noqa: E402
import seine_line  # noqa: E402

SPEC_FILE = os.path.join(ROOT, "MapDesigner", "ParisCoop", "paris_A.layout.json")
OUT = os.environ.get("PARIS_GEN_OUT") or os.path.join(ROOT, "Saved", "Paris", "terrain", "gen_r4")   # gen/ is round 2, kept for the review

COMPONENTS_X = COMPONENTS_Y = 14
QUADS = 63
QUAD_CM = 100.0
VX = COMPONENTS_X * QUADS + 1             # 883 vertices each way
VY = COMPONENTS_Y * QUADS + 1
SIZE_X = COMPONENTS_X * QUADS * QUAD_CM   # 88 200 cm
SIZE_Y = COMPONENTS_Y * QUADS * QUAD_CM
SHAPE = (VX, VY)                          # work arrays: row = north..south, col = west..east

# The Paris material is a child of the Berlin one, so the layer names stay Berlin's.
LAYERS = ["BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud"]
LAYER_TRACE = 2         # of 255: a component missing a layer renders washed pale

RIVER_BED = -480.0
RIVER_FLOOR, RIVER_TOP = 3520.0, 3680.0   # the seine agent's cut: bed up to 3520 from the centre line, street from 3680
ETOILE_H = 600.0
RIM_Z = 420.0                             # flat rim band, the horizon planes tuck under it
PIT_DEPTH = 600.0                         # catacomb shafts (paris-catacombs request)
METRO_AT = [-2050.0, 13000.0]             # contract section 5; the layout point (700, 14000) is only the crossing
METRO_APRON = (-2750.0, -600.0, 12200.0, 13800.0)
STRIP_HALF = 250.0
# Moved after the review of round 2, so that both players have the same way to their own fields (79 m and 67-70 m).
# lanes that stay empty: axis with 15 m of approach at both ends, half width = half the lane + 1.5 m (Concorde: 6 m, asked by seine)
LANES = {"Bir-Hakeim": ([(-10004.0, -20756.0), (2304.0, -19244.0)], 650.0), "Concorde": ([(-6316.0, 24460.0), (6036.0, 25540.0)], 600.0),
         "wreck": ([(-5790.0, -5182.0), (-4300.0, -5000.0), (600.0, -4400.0), (4700.0, -3900.0), (6790.0, -3634.0)], 850.0)}
SUNK = (-6500.0, -9900.0, 1700.0)          # sunken paving under the Tower: x, y, radius
MOVED = {"radix_2": (18550.0, 30020.0), "metal_2": (8660.0, 29890.0)}


def box_blur(a, r):
    """Box blur of radius r cells (edge-clamped), separable, via cumulative sums."""
    r = int(round(r))
    if r <= 0:
        return a.astype(np.float64)
    out = a.astype(np.float64)
    for axis in (0, 1):
        pad = [(0, 0), (0, 0)]
        pad[axis] = (r + 1, r)
        p = np.pad(out, pad, mode="edge")
        c = np.cumsum(p, axis=axis)
        n = out.shape[axis]
        hi = np.take(c, np.arange(2 * r + 1, 2 * r + 1 + n), axis=axis)
        lo = np.take(c, np.arange(0, n), axis=axis)
        out = (hi - lo) / (2 * r + 1)
    return out


ROUND8 = os.environ.get("PARIS_ROUND", "") == "8"           # round 7 with streets, burnt ground and stumps outside the play area; same houses, same heights
ROUND7 = os.environ.get("PARIS_ROUND", "") in ("7", "8")
ROUND6 = os.environ.get("PARIS_ROUND", "") in ("6", "7", "8")           # Soviet yard, paving strips, plots between the houses, belt streets, contact stain
ROUND5 = os.environ.get("PARIS_ROUND", "") in ("5", "6", "7", "8")           # ground changes of round 5; without it the saved round 4


def soft(mask, r):
    """Smooth 0..1 version of a mask: two box blurs, about a tent of half width 2r."""
    return box_blur(box_blur(mask.astype(np.float64), r), r)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def noise(seed, wavelength_cells, shape=SHAPE):
    """Smooth value noise in -1..1 with the given feature size."""
    rng = np.random.default_rng(seed)
    n = max(2, int(math.ceil(max(shape) / wavelength_cells)) + 3)
    small = rng.random((n, n)).astype(np.float32)
    img = Image.fromarray(small, mode="F").resize((int(n * wavelength_cells), int(n * wavelength_cells)), Image.BICUBIC)
    big = np.asarray(img, dtype=np.float64)[: shape[0], : shape[1]]
    big = (big - big.mean()) / (big.std() + 1e-9)
    return np.clip(big / 2.2, -1.0, 1.0)


def fbm(seed, wavelength_cells, octaves=3):
    total, amp, norm = 0.0, 1.0, 0.0
    for k in range(octaves):
        total = total + amp * noise(seed + 17 * k, max(2.0, wavelength_cells / (2 ** k)))
        norm += amp
        amp *= 0.5
    return total / norm


def dist_seg_field(X, Y, pts, reach=1e9):
    """Distance field to a polyline; cells further than reach from its box stay at 1e9."""
    pts = np.asarray(pts, float)
    flat = np.c_[X.ravel(), Y.ravel()]
    lo, hi = pts.min(axis=0) - reach, pts.max(axis=0) + reach
    near = (flat[:, 0] >= lo[0]) & (flat[:, 0] <= hi[0]) & (flat[:, 1] >= lo[1]) & (flat[:, 1] <= hi[1])
    d = np.full(flat.shape[0], 1e9)
    d[near] = dist_to_polyline(flat[near], pts)
    return d.reshape(X.shape)


def river_line():
    """The seine agent's rounded centre line every 10 m, run on straight past the landscape rim."""
    pts = [[p[0], p[1]] for p in seine_line.LINE[::5]] + [list(seine_line.LINE[-1][:2])]
    for end, prev in ((0, 1), (-1, -2)):
        d = np.array(pts[end]) - np.array(pts[prev])
        far = np.array(pts[end]) + d / np.hypot(*d) * 12000.0
        pts.insert(0, far.tolist()) if end == 0 else pts.append(far.tolist())
    return pts


class Gen:
    def __init__(self):
        self.spec = Spec(SPEC_FILE)
        if self.spec.errors():
            raise RuntimeError("spec errors: %s" % [str(i.msg) for i in self.spec.errors()])
        for f in self.spec.features:
            if f.id in MOVED:
                f.points = [MOVED[f.id]] if isinstance(f.points, list) else np.array([MOVED[f.id]])
        for r in self.spec.regions:
            if r.id.replace("_ground", "") in MOVED:
                r.raw["blob"]["at"] = list(MOVED[r.id.replace("_ground", "")])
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
        self.river = river_line()
        self.river_dist = dist_seg_field(self.X, self.Y, self.river)
        self.exits = self.avenue_exits()
        self.side_streets = [(pts, 1700.0) for pts in self.exits]
        self.ruin_stain = self.ruin_near = None
        self.shell_craters = None
        self.back_lines, self.edge_dark = [], None                                    # round 7, see paris_back_streets.py

    def avenue_exits(self):
        """The avenues and quays go on through the ruined belt outside, plus one axis north of the Etoile and one south of the Invalides."""
        out, xm, ym = [], self.spec.xmax + 200.0, self.spec.ymax + 200.0
        for pid, ends in (("champs", (0, -1)), ("stgermain", (0, -1)), ("kleber", (-1,)), ("quay_n", (0, -1)), ("quay_s", (0, -1))):
            pts = np.asarray(self.path(pid).pts, float)
            for end in ends:
                a = pts[end]
                far = pts[min(len(pts) - 1, 2)] if end == 0 else pts[max(0, len(pts) - 3)]
                d = (a - far) / np.hypot(*(a - far))
                d = np.array([0.45 * d[0], math.copysign(1.0, d[1])])                 # all of them leave to the east or west
                d /= np.hypot(*d)
                start = a + d * max(0.0, (ym - abs(a[1])) / abs(d[1]))
                if ROUND5:                                                             # from the real end of the road, or from the far rim of the base it ends in
                    for fid in ("hq_1", "hq_2", "hq_soviet"):
                        c = np.asarray(self.feature(fid).points[0], float)
                        if np.hypot(*(a - c)) < 6500.0:
                            a = c + d * 5000.0
                    out.append([a.tolist(), (a + d * max(1000.0, (44000.0 - abs(a[1])) / abs(d[1]))).tolist()])
                    continue
                out.append([start.tolist(), (start + d * 9000.0).tolist()])
        out.append([[17700.0, 3800.0], [xm, 3400.0], [xm + 15500.0, 1800.0]])
        out.append([[-16800.0, 8000.0], [-xm, 8300.0], [-xm - 15500.0, 9600.0]])
        return out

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

    def dist_line(self, pts, reach=6000.0):
        return dist_seg_field(self.X, self.Y, pts, reach)

    def dist_point(self, p):
        return np.hypot(self.X - p[0], self.Y - p[1])

    def at(self, field, x, y):
        r = min(max(int(round((SIZE_X / 2.0 - x) / QUAD_CM)), 0), VX - 1)
        c = min(max(int(round((y + SIZE_Y / 2.0) / QUAD_CM)), 0), VY - 1)
        return field[r, c]

    # ---- heights ------------------------------------------------------------------------------------------------
    def build_heights(self):
        spec = self.spec
        arc = self.feature("crown_arc").points[0]
        hill = ETOILE_H * smoothstep(8800.0, 4000.0, self.dist_point(arc) + 260.0 * fbm(17, 40.0, 2))
        Z = 26.0 * fbm(11, 80.0, 3) + 7.0 * noise(12, 9.0)

        # city blocks: raised, lumpy; collapsed blocks: rubble mounds a vehicle can still climb; hard ones: steep heaps
        town, rubble, hard = self.look("ruin"), self.look("rubble"), self.look("ruin_hard")
        for keep_flat in ("ecole", "inv_wall_w", "inv_wall_e", "chaillot_w"):
            hard &= ~self.masks[keep_flat]                 # real buildings stand here, not heaps
        for hall in ("orsay", "palais"):
            rubble &= ~self.masks[hall]
        Z += soft(town, 3) * (22.0 + 34.0 * np.abs(fbm(31, 7.0, 2)))
        Z += soft(rubble, 4) * (35.0 + 85.0 * np.abs(fbm(32, 9.0, 2)))
        core = smoothstep(0.40, 0.80, soft(hard, 2) + 0.16 * noise(33, 5.0) + 0.08 * noise(34, 13.0))
        Z = Z * (1.0 - 0.6 * core) + core * (250.0 + 60.0 * noise(35, 6.0) + 45.0 * noise(36, 14.0))
        self.out_masks.update(town=town, rubble=rubble, hard=hard)

        # the Champ de Mars: lawns 25 cm low between its walks, churned
        park = self.masks["champ_de_mars"]
        self.out_masks["park"] = park
        Z += soft(park, 4) * (-20.0 + 32.0 * fbm(41, 14.0, 2))

        # shell craters (small, off the streets) are added by the dressing; the layout's nine large ones are here
        road = np.full(SHAPE, 1e9)                          # distance outside the clear width of any road
        carriage = np.zeros(SHAPE)
        sidewalk = np.zeros(SHAPE)
        self.road_axis = np.full(SHAPE, 1e9)
        for p in [q for q in spec.paths if q.kind == "road"]:
            half = p.width / 2.0
            d = self.dist_line(p.pts)
            road = np.minimum(road, d - half)
            self.road_axis = np.minimum(self.road_axis, d)
            kerb = half - (300.0 if p.width >= 1800 else 150.0)
            carriage = np.maximum(carriage, smoothstep(kerb + 60.0, kerb - 60.0, d))
            sidewalk = np.maximum(sidewalk, smoothstep(half + 60.0, half - 40.0, d))
        for pts, width in self.side_streets:
            d = self.dist_line(pts)
            road = np.minimum(road, d - width / 2.0)
            if ROUND6:                                                             # the roads out of the map: borders eaten by rubble, dirt across the setts in long patches
                frayed = d + 130.0 * noise(631, 6.0) + 90.0 * noise(632, 2.5)
                buried = 0.45 + 0.55 * smoothstep(-0.45, 0.15, fbm(633, 13.0, 3))
                carriage = np.maximum(carriage, 0.8 * buried * smoothstep(width / 2.0 - 30.0, width / 2.0 - 230.0, frayed))
                sidewalk = np.maximum(sidewalk, 0.7 * buried * smoothstep(width / 2.0 + 90.0, width / 2.0 - 90.0, frayed))
                continue
            carriage = np.maximum(carriage, 0.8 * smoothstep(width / 2.0 - 60.0, width / 2.0 - 160.0, d))
            sidewalk = np.maximum(sidewalk, smoothstep(width / 2.0 + 40.0, width / 2.0 - 40.0, d))
        self.road_out, self.carriage, self.sidewalk = road, carriage, sidewalk
        street = smoothstep(260.0, 0.0, road)
        Z = Z * (1.0 - 0.88 * street)

        # squares and bases: nearly flat
        pads = self.look("cobble", "shelf") | self.masks["orsay"] | self.masks["palais"] | self.masks["ecole"] | \
            self.masks["inv_wall_w"] | self.masks["inv_wall_e"] | self.masks["inv_dome"] | self.masks["arc_mass"] | self.masks["chaillot_w"]
        self.out_masks["pads"] = pads
        Z *= 1.0 - 0.88 * smoothstep(0.2, 0.9, soft(pads, 4))
        crowns = [self.feature(c).points[0] for c in ("crown_tower", "crown_arc", "crown_invalides")]
        for p in crowns:                                     # containment stations stand within 21 m of the flag
            Z *= 1.0 - smoothstep(3400.0, 2400.0, self.dist_point(p))
        Z -= 12.0 * carriage * (1.0 - smoothstep(0.2, 0.8, soft(pads, 3)))

        for r in spec.regions:                               # the nine large craters
            if r.raw.get("look") == "crater":
                rad = r.raw["blob"]["r"]
                d = self.dist_point(r.raw["blob"]["at"]) / rad + 0.12 * noise(43, 5.0)
                depth = 0.19 * rad
                Z += (-depth * np.clip(1.0 - d * d, 0.0, 1.0) ** 1.4 + 0.22 * depth * np.exp(-((d - 1.12) / 0.24) ** 2))
        x, y = self.X - SUNK[0], self.Y - SUNK[1]            # the paving gave way beside the buckled north-west leg of the Tower
        foot = np.maximum(np.abs(self.X + 5300.0), np.abs(self.Y + 8000.0)) - 750.0
        d = np.hypot(x, y) / SUNK[2] + 0.12 * noise(45, 5.0)
        Z -= 75.0 * np.clip(1.0 - d * d, 0.0, 1.0) * smoothstep(150.0, 650.0, foot)
        for fid in ("radix_1", "radix_2", "radix_s", "radix_n", "radix_sov"):
            d = self.dist_point(self.feature(fid).points[0]) / 2300.0 + 0.10 * noise(44, 9.0)
            Z += -45.0 * np.clip(1.0 - d * d, 0.0, 1.0) + 25.0 * np.exp(-((d - 1.05) / 0.15) ** 2)
        if self.shell_craters is not None:
            Z += self.shell_craters
        Z += hill

        # the river: flat banks at street level, then the wall-hidden slope and a flat bed
        d = self.river_dist
        bank = smoothstep(5200.0, 3990.0, d)
        Z *= 1.0 - bank
        for fid in ("bir_hakeim", "concorde"):               # the last 11 m of the decks and the ramps behind them
            f = self.feature(fid)
            b = math.radians(f.raw["bearing"])
            u = np.array([math.cos(b), math.sin(b)])
            a, e = np.array(f.points[0]) - u * 6000.0, np.array(f.points[0]) + u * 6000.0
            Z *= 1.0 - smoothstep(f.width / 2.0 + 700.0, f.width / 2.0 + 250.0, self.dist_line([a, e]))
        wreck = self.feature("wreck_deck").raw["spine"]      # foot and head seated on flat banks
        foot = smoothstep(2300.0, 1300.0, self.dist_line(wreck[:3]))
        Z *= 1.0 - foot
        tip = smoothstep(1900.0, 1000.0, self.dist_line(wreck[2:]))
        Z = Z * (1.0 - tip) + tip * box_blur(box_blur(Z, 9), 9)

        # catacomb shafts: the street level round each one, then the pit
        self.nest_z = {}
        for f in [q for q in spec.features if q.raw.get("paris") == "nest"]:
            nd = self.dist_point(f.points[0])
            level = float(Z[(nd > 580.0) & (nd < 900.0)].mean())
            self.nest_z[f.id] = level
            w = smoothstep(2100.0, 1000.0, nd)
            Z = Z * (1.0 - w) + level * w
        cut = np.clip((RIVER_TOP - d) / (RIVER_TOP - RIVER_FLOOR), 0.0, 1.0)
        bed = np.full(SHAPE, RIVER_BED)
        silt = smoothstep(36800.0, 42600.0, np.abs(self.Y) + 500.0 * noise(51, 9.0))   # the channel chokes before the rim
        bed = bed * (1.0 - silt) + (RIM_Z - 60.0) * silt

        # past the play edge: low city to the north and south (the camera looks out there), then rubble hills
        ns, ew = np.abs(self.X) - spec.xmax, np.abs(self.Y) - spec.ymax
        rise = np.maximum(smoothstep(8000.0, 17500.0, ns), smoothstep(900.0, 6500.0, ew))
        Z += rise * (330.0 + 230.0 * fbm(61, 38.0, 3))
        Z = Z * (1.0 - cut) + bed * cut
        for f in [q for q in spec.features if q.raw.get("paris") == "nest"]:
            nd = self.dist_point(f.points[0])
            pit = (nd < 580.0).astype(float)         # one hard step: the package covers the edge (its request)
            Z = Z * (1.0 - pit) + (self.nest_z[f.id] - PIT_DEPTH) * pit
        rim = SIZE_X / 2.0 - np.maximum(np.abs(self.X), np.abs(self.Y))
        w = smoothstep(4500.0, 1000.0, rim)
        Z = Z * (1.0 - w) + RIM_Z * w
        self.bed_w, self.rise = cut, rise
        self.out_masks["river"] = cut > 0.01
        self.Z = Z

    # ---- paint --------------------------------------------------------------------------------------------------
    def build_layers(self):
        """Zones, not noise: every surface keeps one layer near full weight, so the ground splits into clear families."""
        n_big, n_mid, n_fine = fbm(81, 60.0, 3), fbm(82, 18.0, 2), noise(83, 5.0)
        # carriageway: dark setts, kerb to kerb. Pavement: pale dust over slabs, so the road stands out by itself.
        kept = smoothstep(-1.05, -0.75, 0.8 * fbm(84, 6.0, 2) + 0.4 * n_mid)
        cobble = 0.97 * self.carriage * kept
        pavement = 0.9 * np.clip(self.sidewalk - self.carriage, 0.0, 1.0)
        if self.block_street is not None:
            pavement = np.maximum(pavement, 0.8 * self.block_street * (1.0 - self.carriage) * smoothstep(-0.30, -0.10, n_mid + 0.4 * n_fine))
        square = smoothstep(0.40, 0.60, soft(self.look("cobble"), 3) + 0.10 * n_mid)
        cobble = np.maximum(cobble, 0.97 * square * kept)
        quay = smoothstep(4500.0, 4350.0, self.river_dist) * (self.river_dist > RIVER_TOP)
        pavement = np.maximum(pavement, 0.9 * quay * (1.0 - self.carriage))
        yard = self.yards(n_mid, n_fine)
        cobble = np.maximum(cobble, yard["cobble"] * kept)
        if self.court is not None:
            cobble = np.maximum(cobble, 0.9 * smoothstep(0.35, 0.65, self.court + 0.15 * n_fine) * smoothstep(-0.55, -0.25, n_mid + 0.5 * n_fine))
        # tar over the setts: long whole stretches of the carriageway with a broken edge
        tar = np.maximum(self.carriage * smoothstep(-0.02, 0.14, fbm(85, 42.0, 2) + 0.12 * n_fine) * (1.0 - square), yard["tar"])
        # plaster dust: whole blocks of it, brick rubble in the others
        ash = np.zeros(SHAPE)
        for i, r in enumerate([q for q in self.spec.regions if q.raw.get("look") in ("ruin", "rubble")]):
            if (i * 7) % 5 < 2:
                ash = np.maximum(ash, soft(self.masks[r.id], 4))
        ash = np.maximum(np.maximum(0.92 * smoothstep(0.35, 0.65, ash + 0.25 * n_mid), pavement), yard["dust"])
        park = smoothstep(0.40, 0.60, soft(self.out_masks["park"], 4) + 0.12 * n_mid + 0.05 * n_fine)
        lots = smoothstep(0.40, 0.60, soft(self.look("scrub"), 4) + 0.12 * n_mid)
        scrub = np.maximum(0.95 * np.maximum(park, lots), yard["grass"])
        mud = np.where(self.river_dist < RIVER_FLOOR + 40.0, 1.0, 0.0)              # the slope behind the quay walls stays rubble
        for r in self.spec.regions:
            if r.raw.get("look") in ("crater", "radix"):
                d = self.dist_point(r.raw["blob"]["at"]) / r.raw["blob"]["r"] + 0.18 * n_fine
                mud = np.maximum(mud, 0.85 * smoothstep(1.15, 0.6, d))
        for f in [q for q in self.spec.features if q.raw.get("paris") == "nest"]:
            mud = np.maximum(mud, 0.8 * smoothstep(2000.0, 700.0, self.dist_point(f.points[0]) + 350.0 * n_mid))
        if ROUND6:                                                                 # the dry bed: gravel banks and black hollows in no rhythm, so the 16 m tile does not show
            bed = self.river_dist < RIVER_FLOOR + 40.0
            mud = np.where(bed, 1.0 - 0.65 * smoothstep(0.0, 0.9, fbm(601, 24.0, 3)), mud)
            tar = np.where(bed, 0.75 * smoothstep(-0.1, 0.8, fbm(602, 17.0, 3)), tar)
        heart = self.feature("heart").points[0]
        mud = np.maximum(mud, 0.7 * smoothstep(2600.0, 600.0, self.dist_point(heart) + 600.0 * n_mid))
        if self.crater_wet is not None:
            mud = np.maximum(mud, 0.85 * self.crater_wet)
            cobble, tar = cobble * (1.0 - 0.8 * self.crater_wet), tar * (1.0 - 0.8 * self.crater_wet)
        if self.ruin_stain is not None:
            ash = ash * (1.0 - 0.8 * self.ruin_stain)
            cobble = cobble * (1.0 - 0.7 * self.ruin_stain)
            tar = tar * (1.0 - 0.7 * self.ruin_stain)
            scrub = scrub * (1.0 - 0.5 * self.ruin_stain)
            mud = np.maximum(mud, 0.3 * self.ruin_stain * np.clip(0.6 + 0.8 * n_fine, 0.0, 1.0))
        if ROUND6:
            kind, seam, _ = self.plots()
            free = np.clip(1.0 - np.maximum.reduce([cobble, tar, ash * 0.6, mud, 1.2 * self.sidewalk, 1.2 * self.carriage]), 0.0, 1.0) * (self.river_dist > 4600.0) \
                * smoothstep(-1500.0, 200.0, 9000.0 - np.maximum(self.d_out, 0.0)) * (1.0 - np.clip(2.0 * soft(self.out_masks["hard"], 2), 0.0, 1.0))
            free = free * (1.0 - 0.75 * np.clip(park + 0.0, 0.0, 1.0))                                        # the Champ de Mars stays a park
            for fid in ("hq_1", "hq_2", "hq_soviet"):
                free = free * smoothstep(5000.0, 5500.0, self.dist_point(self.feature(fid).points[0]))
            worn = smoothstep(-0.95, -0.35, n_mid + 0.6 * n_fine)
            gravel, basin = self.park_paths()
            ash = np.maximum(ash, 0.85 * gravel * worn * self.masks["champ_de_mars"])
            scrub = scrub * (1.0 - 0.9 * gravel * self.masks["champ_de_mars"])
            mud = np.maximum(mud, 0.9 * basin)
            if ROUND7:                                                                                      # the paint wanders up to 8 m over the plot line: no paving starts or ends in a straight line
                shift = lambda a, b, c: np.rint(5.5 * fbm(a, 11.0, 3) + 3.0 * noise(b, 5.0) + 1.5 * noise(c, 2.2)).astype(int)
                ri, ci = np.indices(SHAPE)
                kind = kind[np.clip(ri + shift(751, 752, 753), 0, SHAPE[0] - 1), np.clip(ci + shift(754, 755, 756), 0, SHAPE[1] - 1)]
            frayed = lambda k: smoothstep(0.30, 0.72, soft(kind == k, 3) + 0.20 * n_fine + 0.10 * n_mid)         # a border of 3-4 m that the dirt has crossed
            cobble = np.maximum(cobble, 0.82 * free * worn * frayed(1))
            ash = np.maximum(ash, 0.62 * free * worn * frayed(2))
            tar = np.maximum(tar, 0.62 * free * smoothstep(-0.6, 0.2, n_mid + 0.5 * n_fine) * frayed(3))
            scrub = np.maximum(scrub, 0.85 * free * worn * frayed(4))
            if self.wheel_lanes is not None:                                                               # mud carried into the Soviet yard: from the gate to the stands
                mud = np.maximum(mud, 0.92 * self.wheel_lanes * (0.70 + 0.30 * np.clip(n_fine + 0.5, 0.0, 1.0)))
                cobble, tar = cobble * (1.0 - 0.5 * self.wheel_lanes), tar * (1.0 - 0.5 * self.wheel_lanes)
            if self.contact is not None:                                                                   # soot at the foot of every ruin: without shadows it is all that ties a wall to the ground
                foot = self.contact * (1.0 - np.clip(1.2 * self.carriage, 0.0, 1.0)) * (0.75 + 0.25 * np.clip(n_fine, -1.0, 1.0))
                tar = np.maximum(tar, 0.60 * foot)
                cobble, ash, scrub = cobble * (1.0 - 0.45 * foot), ash * (1.0 - 0.6 * foot), scrub * (1.0 - 0.6 * foot)
        if self.edge_dark is not None:                                             # outside the line of play: darker, no fresh setts, no pale dust
            dark = self.edge_dark * (1.0 - 0.55 * smoothstep(1800.0, 3600.0, self.d_out)) if ROUND8 else self.edge_dark
            cobble, ash, scrub = cobble * (1.0 - 0.85 * dark), ash * (1.0 - 0.8 * dark), scrub * (1.0 - 0.3 * dark)
            tar = np.maximum(tar, 0.30 * dark)
        if ROUND8:
            road, walk, burnt, dust = self.far_streets(n_mid, n_fine)
            cobble, tar = np.maximum(cobble, 0.80 * road), np.maximum(tar, np.maximum(0.70 * burnt, 0.55 * road * smoothstep(-0.25, 0.25, n_mid)))   # the streets keep half of their tar: dark against the brown
            ash, scrub = np.maximum(np.maximum(ash, 0.58 * dust) * (1.0 - road), 0.55 * walk) * (1.0 - 0.8 * burnt), scrub * (1.0 - np.maximum(road, burnt))
            mud = np.maximum(mud, 0.35 * burnt * np.clip(0.5 + n_fine, 0.0, 1.0))
        w = {"BerlinRubble": np.ones(SHAPE)}
        for name, layer in (("BerlinAsh", ash), ("BerlinScrub", scrub), ("BerlinCobble", cobble),
                            ("BerlinGlass", 0.96 * tar), ("BerlinMud", mud)):
            layer = np.clip(layer if name in ("BerlinCobble", "BerlinGlass") else box_blur(layer, 1), 0.0, 1.0)
            for other in w:
                w[other] = w[other] * (1.0 - layer)
            w[name] = layer
        plain = np.clip(smoothstep(0.3, 0.7, soft(self.out_masks["hard"], 2)) + smoothstep(0.5, 1.0, self.rise) * 0.6, 0.0, 1.0)
        rim = SIZE_X / 2.0 - np.maximum(np.abs(self.X), np.abs(self.Y))
        plain = np.maximum(plain * (1.0 - np.clip(2.0 * w["BerlinMud"], 0.0, 1.0)), smoothstep(3500.0, 1200.0, rim))
        for name in w:
            w[name] = w[name] * (1.0 - plain) + (plain if name == "BerlinRubble" else 0.0)
        total = sum(w.values())
        budget = 255 - LAYER_TRACE * len(LAYERS)
        ints = {n: np.floor(w[n] / total * budget).astype(np.int32) + LAYER_TRACE for n in LAYERS}
        ints["BerlinRubble"] += 255 - sum(ints.values())
        self.W = {n: ints[n].astype(np.uint8) for n in LAYERS}

    BELT_GRID = (-36500.0, 3300.0, -41500.0, 3500.0)                            # first block and step in x and y of the ruined blocks outside (paris_dress_gen.belt)

    def far_streets(self, n_mid, n_fine):
        """Outside the play area the blocks stand on a grid: its streets, 6 m of setts with a pavement, broken and buried in places, and burnt ground."""
        x0, dx, y0, dy = self.BELT_GRID
        X = self.X + 420.0 * fbm(801, 34.0, 3) + 45.0 * n_fine
        Y = self.Y + 420.0 * fbm(802, 34.0, 3) + 45.0 * n_fine
        chance = np.random.default_rng(1853).random((3, 64, 64))
        i, j = np.floor((X - x0) / dx).astype(int) % 64, np.floor((Y - y0) / dy).astype(int) % 64
        ic, jc = np.rint((X - x0) / dx).astype(int) % 64, np.rint((Y - y0) / dy).astype(int) % 64
        d = np.full(SHAPE, 1e9)
        for k, (v, first, step, a, b) in enumerate(((X, x0, dx, i, jc), (Y, y0, dy, ic, j))):       # one stretch from crossing to crossing: nearly half of them are buried, no two equally wide
            q = chance[k, a, b]
            d = np.minimum(d, np.where(q < 0.45, 1e9, np.abs((v - first) % step - step / 2.0) + 170.0 * (q - 0.45) / 0.55))
        there = smoothstep(1000.0, 1900.0, self.d_out) * smoothstep(5200.0, 6200.0, self.river_dist) * np.clip(1.0 - 1.5 * self.sidewalk - 1.5 * self.carriage, 0.0, 1.0)
        open_ = smoothstep(-0.45, 0.05, fbm(803, 19.0, 3) + 0.25 * n_fine)
        road = smoothstep(410.0, 310.0, d) * open_ * there
        walk = smoothstep(600.0, 520.0, d) * (1.0 - smoothstep(410.0, 310.0, d)) * smoothstep(-0.35, 0.10, fbm(804, 14.0, 2) + 0.3 * n_fine) * there
        burnt = smoothstep(0.08, 0.55, fbm(805, 15.0, 3) + 0.15 * n_fine) * there * (1.0 - 0.5 * road)
        dust = smoothstep(-0.30, 0.30, fbm(806, 21.0, 3) + 0.2 * n_fine) * there                    # grey plaster dust where whole blocks came down
        return road, walk, burnt, dust

    # ---- round 6: the ground between the houses -----------------------------------------------------------------
    def plots(self):
        """Paris ground is cut into plots at right angles to the streets: a strip of 14-22 m along the road, two or three deep.
        kind: 0 rubble as before, 1 setts of a court, 2 plaster dust, 3 burnt, 4 garden.  seam: 1 on the border of two plots."""
        best = np.full(SHAPE, 1e9)
        X = self.X + 420.0 * fbm(641, 15.0, 3) + 130.0 * noise(642, 4.0)           # no plot has a straight border any more after thirty years
        Y = self.Y + 420.0 * fbm(643, 15.0, 3) + 130.0 * noise(644, 4.0)
        road, along, side = np.zeros(SHAPE, int), np.zeros(SHAPE), np.zeros(SHAPE)
        lines = [np.asarray(self.path(p).pts, float) for p in ("champs", "kleber", "arc_south", "hq2_quay", "stgermain", "inv_north", "hq1_quay", "motte", "bir", "quay_n", "quay_s")]
        lines += [np.asarray(e, float) for e in self.exits + self.back_lines]
        for i, pts in enumerate(lines):
            run = 0.0
            for a, b in zip(pts[:-1], pts[1:]):
                d = b - a
                length = float(np.hypot(*d))
                u = d / length
                s = np.clip((X - a[0]) * u[0] + (Y - a[1]) * u[1], 0.0, length)
                px, py = X - a[0] - u[0] * s, Y - a[1] - u[1] * s
                dist = np.hypot(px, py)
                near = dist < best
                best = np.where(near, dist, best)
                road = np.where(near, i, road)
                along = np.where(near, run + s, along)
                side = np.where(near, np.sign(u[0] * (Y - a[1]) - u[1] * (X - a[0])), side)
                run += length
        rng = np.random.default_rng(1871)
        cuts = np.cumsum(rng.uniform(1300.0, 2300.0, 90))
        depths = np.array([900.0, 2300.0, 3900.0, 5200.0, 6900.0, 8300.0, 9900.0, 11700.0, 13300.0])
        shift = along + 700.0 * side + 900.0 * road                               # the two sides of a street do not line up
        row = np.searchsorted(depths, best)
        shift = shift + 520.0 * row
        col = np.searchsorted(cuts, shift)
        ident = (road * 7919 + (side > 0) * 3571 + row * 1013 + col * 131).astype(np.int64)
        self.plot_line = (road, along, side, lines)
        kind = np.random.default_rng(1889).choice(5, size=4096, p=(0.24, 0.27, 0.19, 0.14, 0.16))[(ident * 2654435761 % 4294967296) >> 20]
        seam = np.zeros(SHAPE, dtype=bool)
        seam[1:, :] |= ident[1:, :] != ident[:-1, :]
        seam[:, 1:] |= ident[:, 1:] != ident[:, :-1]
        return kind, seam, best

    BASINS = ((-16900.0, -3700.0),)                                            # the round basin of the Champ de Mars, dry since 1945

    def park_paths(self):
        """Champ de Mars: two long gravel walks, two cross walks and a ring round the basin."""
        a, u = np.array(self.BASINS[0]), np.array([-0.994, 0.110])
        s, t = (self.X - a[0]) * u[0] + (self.Y - a[1]) * u[1], -(self.X - a[0]) * u[1] + (self.Y - a[1]) * u[0]
        line = lambda d, half: smoothstep(half + 70.0, half - 40.0, np.abs(d))
        path = np.maximum(line(np.abs(t) - 1450.0, 210.0), np.maximum(line(s - 1750.0, 170.0), line(s + 1550.0, 170.0)) * (np.abs(t) < 1600.0))
        basin = np.zeros(SHAPE)
        for q in self.BASINS:
            r = self.dist_point(q)
            path, basin = np.maximum(path, line(r - 760.0, 200.0)), np.maximum(basin, smoothstep(560.0, 440.0, r))
        return path * (1.0 - basin), basin

    def road_yaw(self, x, y):
        """Direction of the nearest street, for the foundations on the plot borders."""
        r, c = min(max(int(round((SIZE_X / 2.0 - x) / 100.0)), 0), VX - 1), min(max(int(round((y + SIZE_Y / 2.0) / 100.0)), 0), VY - 1)
        road, along, _, lines = self.plot_line
        run, pts = float(along[r, c]), lines[int(road[r, c])]
        for a, b in zip(pts[:-1], pts[1:]):
            d = b - a
            if run <= np.hypot(*d) or b is pts[-1]:
                break
            run -= float(np.hypot(*d))
        return math.degrees(math.atan2(d[1], d[0]))

    def yards(self, n_mid, n_fine):
        """The flat ground of the three bases, painted only, so building stays free. HQ1: the Esplanade with its lawns and gravel
        paths; HQ2: the rings and rays of the Concorde paving; Soviet yard: worn setts, tarred stands and two rail beds."""
        out = {k: np.zeros(SHAPE) for k in ("cobble", "tar", "dust", "grass")}
        worn = smoothstep(-0.75, -0.35, n_mid + 0.35 * n_fine)
        band = lambda d, half: smoothstep(half + 60.0, half - 40.0, np.abs(d))

        def local(fid):
            p = self.feature(fid).points[0]
            x, y = self.X - p[0], self.Y - p[1]
            r = np.hypot(x, y)
            return x, y, r, smoothstep(5400.0, 4300.0, r + 500.0 * n_mid) if ROUND5 else smoothstep(5100.0, 4800.0, r + 220.0 * n_mid)

        x, y, r, on = local("hq_1")
        paths = np.maximum(np.maximum(band(y, 420.0), band(x, 420.0)), np.maximum(band(np.abs(x) - 2500.0, 170.0), band(np.abs(y) - 2700.0, 170.0)))
        paths = np.maximum(paths, np.maximum(band(r - 1100.0, 260.0), band(r - 4700.0, 200.0)))
        out["dust"] = np.maximum(out["dust"], 0.93 * on * paths * worn)
        out["grass"] = np.maximum(out["grass"], 0.95 * on * (1.0 - paths) * (r > 1100.0) * smoothstep(-0.95, -0.6, n_mid + 0.3 * n_fine))
        out["cobble"] = np.maximum(out["cobble"], 0.95 * on * (r < 900.0))

        x, y, r, on = local("hq_2")
        ray = np.abs(np.sin(4.0 * np.arctan2(y, x))) * r / 4.0                 # distance to the nearest of eight rays
        lines = np.maximum(np.maximum(band(r - 1300.0, 150.0), band(r - 2900.0, 190.0)), band(r - 4600.0, 170.0))
        lines = np.maximum(lines, band(ray, 95.0) * (r > 1300.0))
        if ROUND5:                                                             # twice as wide and unbroken: seen from the start zoom
            lines = np.maximum(np.maximum(band(r - 1300.0, 300.0), band(r - 2900.0, 380.0)), np.maximum(band(r - 4600.0, 340.0), band(ray, 190.0) * (r > 1300.0)))
        out["cobble"] = np.maximum(out["cobble"], 0.96 * on * smoothstep(-1.0, -0.7, n_mid + 0.3 * n_fine))
        out["dust"] = np.maximum(out["dust"], 0.93 * on * lines * (1.0 if ROUND5 else worn))
        if ROUND5:                                                             # every second wedge between the rays is dark tar: tone against tone reads from the start zoom
            wedge = smoothstep(-0.06, 0.06, np.sin(4.0 * np.arctan2(y, x))) * smoothstep(1500.0, 1650.0, r) * smoothstep(2650.0, 2500.0, r)
            out["tar"] = np.maximum(out["tar"], 0.95 * on * np.maximum(wedge, smoothstep(780.0, 640.0, r)) * (1.0 - lines))
        out["tar"] = np.maximum(out["tar"], 0.95 * on * band(r - 3750.0, 430.0) * (1.0 - lines) * (1.0 if ROUND5 else smoothstep(-0.45, -0.25, n_mid)))

        # the square under the Tower: pale stone bands, setts and asphalt fields between them, two rings round the middle
        x, y = self.X + 8300.0, self.Y + 5000.0
        r, on = np.hypot(x, y), smoothstep(0.35, 0.65, soft(self.masks["tower_square"], 3) + 0.08 * n_fine)
        grid = np.minimum(np.abs((x + 625.0) % 1250.0 - 625.0), np.abs((y + 625.0) % 1250.0 - 625.0))
        lines = np.maximum(band(grid, 75.0) * (r > 2500.0), np.maximum(band(r - 2400.0, 150.0), band(r - 1200.0, 110.0)))
        field = (np.floor((x + 5.0e4) / 1250.0) + np.floor((y + 5.0e4) / 1250.0)) % 2.0
        broken = smoothstep(1.25, 0.8, np.hypot(self.X - SUNK[0], self.Y - SUNK[1]) / SUNK[2] + 0.25 * n_fine)
        out["dust"] = np.maximum(out["dust"], 0.93 * on * lines * worn * (1.0 - broken))
        out["cobble"] = np.maximum(out["cobble"], 0.96 * on * (1.0 - lines) * (1.0 - 0.9 * broken))
        out["tar"] = np.maximum(out["tar"], 0.9 * on * (1.0 - lines) * field * (r > 2500.0) * smoothstep(-0.15, 0.20, n_mid + 0.6 * n_fine) * (1.0 - broken))

        x, y, r, on = local("hq_soviet")
        rails = np.maximum(band(y - 0.12 * x - 2300.0, 190.0), band(y - 0.12 * x - 3000.0, 190.0))
        stands = np.zeros(SHAPE)
        for cx, cy, hx, hy in ((-2600.0, -900.0, 1300.0, 900.0), (900.0, -2700.0, 1100.0, 1200.0), (2700.0, 200.0, 1000.0, 1300.0), (-600.0, 800.0, 900.0, 700.0)):
            stands = np.maximum(stands, band(x - cx, hx) * band(y - cy, hy))
        out["cobble"] = np.maximum(out["cobble"], 0.95 * on * smoothstep(-0.95, -0.65, n_mid + 0.3 * n_fine))
        out["tar"] = np.maximum(out["tar"], 0.94 * on * np.maximum(stands * (1.0 if ROUND5 else smoothstep(-0.30, 0.10, n_mid + 0.6 * n_fine)), rails))
        return out

    crater_wet = None
    contact = wheel_lanes = None
    block_street = None
    court = None

    # ---- navigation boxes ---------------------------------------------------------------------------------------
    def bed_boxes(self):
        """Axis-aligned boxes (centre x, y, half x, half y) over the bed: sludge (nobody) and firm ground (infantry)."""
        step = 200.0
        xs = np.arange(-14000.0, 6001.0, step) + step / 2.0
        ys = np.arange(-35200.0, 35200.0, step) + step / 2.0
        X, Y = np.meshgrid(xs, ys, indexing="ij")
        bed = dist_seg_field(X, Y, self.river) < 3720.0
        firm = np.zeros(X.shape, dtype=bool)
        firm |= dist_seg_field(X, Y, seine_line.strip()[::3] + [seine_line.strip()[-1]]) < STRIP_HALF + 60.0
        for stair in seine_line.stairs().values():
            firm |= dist_seg_field(X, Y, [stair["top"], stair["foot"], stair["link"][1]]) < STRIP_HALF + 60.0
            t, f = np.array(stair["top"]), np.array(stair["foot"])          # 12 m beside the stair foot: whoever falls there finds the way up
            d = (f - t) / np.hypot(*(f - t))
            a = np.array([-d[1], d[0]])
            n = np.hypot(*(f - t))                                          # and 5 m past the end piers, which stand 9.2 m out
            for out in (430.0, n + 60.0):
                firm |= dist_seg_field(X, Y, [tuple(t + d * out - a * 1100.0), tuple(t + d * out + a * 1100.0)]) < 520.0
        x0, x1, y0, y1 = METRO_APRON
        firm |= (X > x0 - 400) & (X < x1) & (Y > y0) & (Y < y1 + 200)
        firm &= bed
        self.firm_grid = (xs, ys, firm)

        def merge(mask):
            m, out = mask.copy(), []
            for i in range(m.shape[0]):
                j = 0
                while j < m.shape[1]:
                    if not m[i, j]:
                        j += 1
                        continue
                    j1 = j
                    while j1 < m.shape[1] and m[i, j1]:
                        j1 += 1
                    i1 = i + 1
                    while i1 < m.shape[0] and m[i1, j:j1].all():
                        i1 += 1
                    m[i:i1, j:j1] = False
                    out.append([float((xs[i] + xs[i1 - 1]) / 2), float((ys[j] + ys[j1 - 1]) / 2),
                                (i1 - i) * step / 2.0, (j1 - j) * step / 2.0])
                    j = j1
            return out
        hard = soft(self.out_masks["hard"], 2) > 0.55
        px = np.arange(self.spec.xmin, self.spec.xmax, step) + step / 2.0
        py = np.arange(self.spec.ymin, self.spec.ymax, step) + step / 2.0
        heaps = np.array([[self.at(hard, x, y) for y in py] for x in px])
        sludge, solid = merge(bed & ~firm), merge(firm)
        xs, ys = px, py
        return sludge, solid, merge(heaps)

    @staticmethod
    def quay_edges():
        """Turned boxes along the brink of both quay walls (x, y, half x, half y, z0, z1, yaw): nobody walks there, two soldiers fell
        into the bed at a collapsed piece. Open at the stairs and under the bridges."""
        sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/seine")
        import place_kit
        tops = [s["top"] for s in seine_line.stairs().values()]
        out = []
        for it in place_kit.layout():
            if "_Quay_" not in it["mesh"] or "End" in it["mesh"]:
                continue
            x, y, yaw = it["at"][0], it["at"][1], it["rot"][1]
            broken = "Broken" in it["mesh"]
            back, front, low = (450.0 if ROUND7 else 380.0, 80.0, -330.0) if broken else (300.0 if ROUND7 else 170.0, 20.0, -60.0)       # +X of a piece looks at the river
            mid, c, n = (front - back) / 2.0, math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            whole = 605.0 * it["scale"][1]
            parts = [(-whole, whole)]                             # along the piece, without the 5 m of a stair and one soldier (0.8 m) at each side
            for t in tops:
                dx, dy = t[0] - x, t[1] - y
                if abs(dx * c + dy * n) < 600.0:
                    u = -dx * n + dy * c
                    parts = [q for a, b in parts for q in ((a, min(b, u - 330.0)), (max(a, u + 330.0), b)) if q[1] - q[0] > 20.0]
            for a, b in parts:
                count = max(1, round((b - a) / 300.0)) if place_kit._crossing(x, y, 1300) else 1      # short boxes only beside the bridges
                for k in range(count):
                    along, half = a + (b - a) * (k + 0.5) / count, (b - a) / count / 2.0
                    px, py = x + mid * c - along * n, y + mid * n + along * c
                    if not place_kit._crossing(px, py, 650):
                        out.append([round(px, 1), round(py, 1), (front + back) / 2.0, round(half, 1), low, 160.0, round(yaw, 2)])
        return out

    # ---- output -------------------------------------------------------------------------------------------------
    @staticmethod
    def to_grid(a):
        return np.ascontiguousarray(a[::-1, :].T)

    def write(self):
        os.makedirs(OUT, exist_ok=True)
        fwd = lambda name: os.path.join(OUT, name).replace("\\", "/")
        files = {"height": fwd("Coop_Paris_height.raw"), "layers": {}, "masks": fwd("Coop_Paris_masks.npz")}
        np.clip(np.round(32768.0 + self.to_grid(self.Z) * 1.28), 0, 65535).astype("<u2").tofile(files["height"])
        for name in LAYERS:
            files["layers"][name] = fwd("Coop_Paris_layer_%s.raw" % name)
            self.to_grid(self.W[name]).tofile(files["layers"][name])
        np.savez_compressed(files["masks"], **{k: self.to_grid(v) for k, v in self.out_masks.items()})
        sludge, firm, heaps = self.bed_boxes()
        spec = self.spec
        layout = {
            "map": "/Game/RTS_Survival/Maps/COOP/Coop_Paris", "spec": SPEC_FILE.replace("\\", "/"),
            "lanes": {n: {"axis": pts, "half": half} for n, (pts, half) in LANES.items()},
                "landscape": {"components_x": COMPONENTS_X, "components_y": COMPONENTS_Y, "quads_per_component": QUADS,
                          "quad_cm": QUAD_CM, "verts_x": VX, "verts_y": VY, "size_x": SIZE_X, "size_y": SIZE_Y,
                          "corner": [-SIZE_X / 2.0, -SIZE_Y / 2.0]},
            "bounds": {"xmin": spec.xmin, "xmax": spec.xmax, "ymin": spec.ymin, "ymax": spec.ymax},
            "layers": LAYERS, "files": files, "rim_z": RIM_Z, "bed_z": RIVER_BED, "metro_at": METRO_AT,
            "nest_z": self.nest_z, "river": self.river,
            "nav": {"sludge": sludge, "firm": firm, "heaps": heaps, "quay": self.quay_edges()},
            "regions": [{"id": r.id, "kind": r.kind, "raw": r.raw} for r in spec.regions],
            "features": [{"id": f.id, "kind": f.kind, "points": [[float(a), float(b)] for a, b in f.points],
                          "raw": f.raw} for f in spec.features],
            "paths": [{"id": p.id, "kind": p.kind, "width": p.width, "paris": p.raw.get("paris"),
                       "points": [[float(a), float(b)] for a, b in p.pts]} for p in spec.paths],
        }
        with open(fwd("Coop_Paris_layout.json"), "w") as handle:
            json.dump(layout, handle, indent=1)
        self.preview()
        z = self.Z[self.inside & (self.river_dist > RIVER_TOP)]
        print("street heights cm: min %.0f max %.0f; bed boxes: sludge %d, firm %d, heap boxes %d; nests %s" % (
            z.min(), z.max(), len(sludge), len(firm), len(heaps), {k: round(v) for k, v in self.nest_z.items()}))
        for name in LAYERS:
            print("layer %-13s %.3f" % (name, self.W[name][self.inside].mean() / 255.0))
        for c in ("crown_tower", "crown_arc", "crown_invalides"):
            m = (self.dist_point(self.feature(c).points[0]) < 2200.0) & (self.river_dist > RIVER_TOP)
            for n in spec.features:
                if n.raw.get("paris") == "nest":
                    m &= self.dist_point(n.points[0]) > 700.0
            print("flat %s: %.0f cm range" % (c, self.Z[m].max() - self.Z[m].min()))

    def preview(self):
        colours = {"BerlinRubble": (126, 116, 104), "BerlinAsh": (150, 148, 142), "BerlinCobble": (92, 92, 96),
                   "BerlinGlass": (50, 50, 54), "BerlinScrub": (112, 108, 62), "BerlinMud": (52, 40, 44)}
        rgb = sum((self.W[n] / 255.0)[:, :, None] * np.array(c)[None, None, :] for n, c in colours.items())
        gx, gy = np.gradient(self.Z, axis=1) / QUAD_CM, np.gradient(self.Z, axis=0) / QUAD_CM
        rgb = np.clip(rgb * np.clip(0.75 + 1.6 * (gx + gy) / 1.4, 0.25, 1.4)[:, :, None], 0, 255)
        r0, r1 = int((SIZE_X / 2 - self.spec.xmax) / 100), int((SIZE_X / 2 + self.spec.xmax) / 100)
        c0, c1 = int((SIZE_Y / 2 - self.spec.ymax) / 100), int((SIZE_Y / 2 + self.spec.ymax) / 100)
        rgb[[r0, r1], c0:c1] = (255, 220, 0)
        rgb[r0:r1, [c0, c1]] = (255, 220, 0)
        Image.fromarray(rgb.astype(np.uint8)).resize((VY * 2, VX * 2)).save(os.path.join(OUT, "preview.png"))
        slope = np.degrees(np.arctan(np.hypot(gx, gy)))
        img = np.zeros((VX, VY, 3), dtype=np.uint8)
        img[..., 0] = np.clip(slope * 5, 0, 255)
        img[..., 1] = np.clip((self.Z + 700.0) / 1500.0 * 255, 0, 255)
        img[slope > 40.0] = (255, 0, 255)
        Image.fromarray(img).save(os.path.join(OUT, "preview_slope.png"))


def main():
    """Bare terrain (round 1). From round 2 on paris_dress_gen.py runs this with the city on it."""
    gen = Gen()
    gen.build_heights()
    gen.build_layers()
    gen.write()


if __name__ == "__main__":
    main()
