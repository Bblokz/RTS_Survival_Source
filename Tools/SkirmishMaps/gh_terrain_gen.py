"""Heights, Berlin landscape layers, wall runs, nav blockers and dressing for SK_Greenhouse, the shattered-glasshouse
1v1 skirmish map (round 2 MapDesigner blockout, 2026-12-10).

Design source: MapDesigner/Skirmish/Greenhouse/gen_greenhouse.py (its build() is the spec; 612 x 612 m, NOT mirrored:
Potting hall west, Shipping hall east). Writes Saved/SkirmishMaps/Greenhouse/terrain/{GH_height.raw,
GH_layer_<name>.raw, GH_layout.json, GH_dress.json, preview.png, preview_reach.png, check.txt}; gh_map_build.py builds
the map from them in a throwaway editor.

    python Source/Tools/SkirmishMaps/gh_terrain_gen.py

Coordinates are Unreal cm: x north, y east (the design's cm() already gives [north, east]).

What blocks whom (same rules as SK_Domruine, see dom_terrain_gen.py):
  every wall path of the design becomes runs of kit modules between its openings, each run with a null-area nav box;
  gates and ramps of the design cut the walls. Openings up to 6 m (stairs, arches) are built 2.20 m clear: wide for
  men, under the 2.6 m a light tank needs. Vehicle openings (14 m and more) are built as drawn.
  Decks are landscape steps hidden in a 2.5 m concrete coping (SM_GH_Retain scaled); ramps are landscape slopes with
  retaining walls where they stand more than 60 cm off the ground beside them.
  Beds, the specimen trunk and the pool are filled with nav boxes.
The offline check rasterises every blocker (25 cm cells) plus slopes over the navmesh limit and floods from BOTH
starts per unit class; it must agree with the design's route table (MapDesigner/Skirmish/Greenhouse/out/routes.md).
"""
import json
import math
import os
import random
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import dijkstra
from shapely.geometry import LineString, Point, Polygon, box
from shapely.ops import unary_union

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
DESIGN = os.path.join(ROOT, "MapDesigner", "Skirmish", "Greenhouse")
OUT = os.environ.get("GH_TERRAIN_OUT") or os.path.join(ROOT, "Saved", "SkirmishMaps", "Greenhouse", "terrain")
KIT_JSON = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Greenhouse/Model/gh_kit.json"
MAP_PATH = "/Game/RTS_Survival/Maps/Skirmish/SK_Greenhouse"
sys.path.insert(0, DESIGN)
sys.dont_write_bytecode = True
import gen_greenhouse as GG  # noqa: E402

COMPONENTS = 13                         # 819 m: the 612 m play area plus 103 m of camera margin a side
QUADS = 63
QUAD_CM = 100.0
V = COMPONENTS * QUADS + 1
SIZE = COMPONENTS * QUADS * QUAD_CM
SHAPE = (V, V)                          # work arrays: row = north..south, col = west..east
HALF = 30600.0
LAYERS = ["BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud"]
MOD = 500.0                             # kit module length
INF_CLEAR = 220.0                       # built clear width of every infantry-only opening
INF_MAX = 600.0                         # design openings up to this width are infantry-only
CLASSES = (("infantry", 45.0), ("light", 130.0), ("medium", 170.0), ("heavy", 210.0))
SPEED = {"infantry": 300.0, "heavy": 400.0}          # MapDesigner's guesses, for the comparison with routes.md only

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
KIT = ENV + "Greenhouse/Kit/SM_GH_"
# round 2 (owner 2026-12-10): tall curtain walls, pylons, low walls that break, fallen roof glass (gh_r2_build.py)
R2_KIT_JSON = os.environ.get("GH_R2_KIT") or "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Greenhouse/Model/gh_r2_kit.json"
ROUND2 = os.environ.get("GH_ROUND2", "1") != "0"
COVER = ENV + "Greenhouse/Cover/BP_GH_"
GLASS_SPACING = float(os.environ.get("GH_GLASS_SPACING", "2500"))   # grid of the fallen roof glass clusters, cm
START_CLEAR = 10000.0                   # no cover piece within 100 m of a start: the AI built out to 83 m
VEG = ENV + "Greenhouse/Vegetation/Meshes/"
RES = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/"
POOL_BP = ENV + "RadixitePools/BP_RadixitePool_Trichterkette"     # home puddle: owns and regrows its crystals
POOL_BLOCK = (1750.0, 1000.0)          # Trichterkette at yaw 0: its crater mesh and nav boxes cover 35 m north-south x 20 m (measured in the editor)
POOL_CLEAR_Y = 1400.0                   # home small crystals stand at least this far east / west of the pool's long axis
SUPPLY_BP = ENV + "SupplyPoint/BP_SupplyPoint_TowerCrane"
DOME_C = (-2100.0, 0.0)                 # centre of the dome ellipse (north -21 m)

# wall path id -> (style, half thickness of its nav box in cm)
WALL_STYLE = {"campus_wall": ("glazed", 40.0), "dome_ribs": ("dome", 50.0), "west_root": ("root", 140.0),
              "east_root": ("root", 140.0), "potting_baffle": ("shutter", 45.0), "shipping_baffle": ("shutter", 45.0),
              "lab_screen": ("partition", 40.0), "terrace_planters": ("planter", 150.0),
              "orchid_wall": ("glazed", 40.0), "boiler_wall": ("glazed", 40.0)}
RIM_HY = 125.0                          # deck coping: SM_GH_Retain scaled to 2.5 m thick hides the landscape step
SIDE_HY = 75.0                          # ramp side wall: 1.5 m thick

# plants: name -> (mesh, radius it needs in cm, scale range)
P = {
    "crown": ("SM_Greenhouse_01_GlasshouseCrown", 1100.0, (0.55, 0.8)),
    "strangler": ("SM_Greenhouse_02_RibbedStrangler", 150.0, (0.8, 1.25)),
    "creeper": ("SM_Greenhouse_03_LanternCreeper", 220.0, (0.7, 1.1)),
    "rosette": ("SM_Greenhouse_04_GlassfanRosette", 100.0, (1.2, 2.0)),
    "fern": ("SM_Greenhouse_05_LadderFern", 170.0, (1.0, 1.6)),
    "reed": ("SM_Greenhouse_06_HookReed", 90.0, (1.3, 2.2)),
    "lily": ("SM_Greenhouse_07_MirrorLily", 160.0, (1.0, 2.2)),
    "moss": ("SM_Greenhouse_08_SeamMoss", 110.0, (1.6, 3.2)),
    "orchid": ("SM_Greenhouse_09_VeilOrchid", 110.0, (1.2, 1.9)),
    "bramble": ("SM_Greenhouse_10_CopperBramble", 120.0, (1.2, 2.1)),
    "succulent": ("SM_Greenhouse_11_AshSucculent", 100.0, (1.2, 2.1)),
    "seedling": ("SM_Greenhouse_12_SplitSeedling", 60.0, (1.4, 2.4)),
    "banyan": ("SM_GreenhouseTree_01_VaultBanyan", 1100.0, (0.8, 1.1)),
    "willow": ("SM_GreenhouseTree_02_Glasswillow", 650.0, (0.8, 1.1)),
    "spire": ("SM_GreenhouseTree_03_RadixSpire", 570.0, (0.8, 1.15)),
    "lantern": ("SM_GreenhouseTree_04_AmberLanternwood", 690.0, (0.8, 1.1)),
}
REACTIVE = {"jaw": "SK_Greenhouse_13_HingeJaw", "fan": "SK_Greenhouse_14_FoldingFan",
            "pitcher": "SK_Greenhouse_15_CurlingPitcher", "pod": "SK_Greenhouse_16_BurstPod"}


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def fbm(seed, wavelength, octaves=3):
    rng = np.random.RandomState(seed)
    out = np.zeros(SHAPE)
    amp, total = 1.0, 0.0
    for k in range(octaves):
        sigma = wavelength / QUAD_CM / (2.0 ** k) / 2.0
        layer = ndimage.gaussian_filter(rng.rand(*SHAPE), sigma, mode="wrap")
        layer = (layer - layer.min()) / max(1e-9, layer.max() - layer.min())
        out += amp * layer
        total += amp
        amp *= 0.5
    return out / total


def rect(cx, cy, ux, uy, half_len, half_w):
    """Rectangle polygon centred on (cx, cy): half_len along the unit vector (ux, uy), half_w across."""
    nx, ny = -uy, ux
    return Polygon([(cx + ux * half_len + nx * half_w, cy + uy * half_len + ny * half_w),
                    (cx + ux * half_len - nx * half_w, cy + uy * half_len - ny * half_w),
                    (cx - ux * half_len - nx * half_w, cy - uy * half_len - ny * half_w),
                    (cx - ux * half_len + nx * half_w, cy - uy * half_len + ny * half_w)])


class Gen:
    def __init__(self):
        self.spec = GG.build()
        self.regions = {r["id"]: r for r in self.spec["regions"]}
        self.features = {f["id"]: f for f in self.spec["features"]}
        self.paths = {p["id"]: p for p in self.spec["paths"]}
        self.pads = {p["id"]: p for p in self.spec["elevation"]["pads"]}
        self.kit = json.load(open(KIT_JSON)) if os.path.exists(KIT_JSON) else {"meshes": {}}
        self.r2 = json.load(open(R2_KIT_JSON))["meshes"] if ROUND2 and os.path.exists(R2_KIT_JSON) else {}
        self.cover_polys, self.cover_counts = [], {}
        self.X = (SIZE / 2.0 - np.arange(V) * QUAD_CM)[:, None] * np.ones((1, V))
        self.Y = (-SIZE / 2.0 + np.arange(V) * QUAD_CM)[None, :] * np.ones((V, 1))
        self.inst, self.navboxes, self.actors, self.skeletal, self.nodes = [], [], [], [], []
        self.runs = []                 # (x0, y0, x1, y1, hy): everything long and thin that blocks
        self.areas = []                # shapely polygons that block
        self.discs = []                # (x, y, r) that block
        self.issues = []
        self.counts = {}
        self.plant_spots = []          # (x, y, r) of placed plants, to keep them apart
        # every wall of the design as the line that gets built (rims lose their 1 m wobble)
        self.wall_line = {pid: LineString(p["points"]).simplify(150.0 if pid.endswith("_rim") else 40.0)
                          for pid, p in self.paths.items() if p["kind"] == "wall"}
        self.wall_lines = unary_union(list(self.wall_line.values()))

    # ---- raster helpers -----------------------------------------------------------------------------------------
    @staticmethod
    def vpx(x, y):
        return ((y + SIZE / 2.0) / QUAD_CM, (SIZE / 2.0 - x) / QUAD_CM)

    def mask(self, poly):
        img = Image.new("L", (V, V), 0)
        dr = ImageDraw.Draw(img)
        for part in ([poly] if poly.geom_type == "Polygon" else list(poly.geoms)):
            dr.polygon([self.vpx(x, y) for x, y in part.exterior.coords], fill=1)
            for hole in part.interiors:
                dr.polygon([self.vpx(x, y) for x, y in hole.coords], fill=0)
        return np.asarray(img) > 0

    def z(self, x, y, field=None):
        f = self.Z if field is None else field
        fi = min(max((SIZE / 2.0 - x) / QUAD_CM, 0.0), V - 1.001)
        fj = min(max((y + SIZE / 2.0) / QUAD_CM, 0.0), V - 1.001)
        i, j = int(fi), int(fj)
        ti, tj = fi - i, fj - j
        return float(f[i, j] * (1 - ti) * (1 - tj) + f[i + 1, j] * ti * (1 - tj) + f[i, j + 1] * (1 - ti) * tj +
                     f[i + 1, j + 1] * ti * tj)

    def poly(self, rid):
        return Polygon(self.regions[rid]["polygon"])

    def at(self, fid):
        return tuple(self.features[fid]["at"])

    # ---- dress helpers ------------------------------------------------------------------------------------------
    def add(self, mesh, x, y, yaw, sx=1.0, sy=1.0, sz=1.0, z=None, dz=0.0, pitch=0.0, roll=0.0, collision=True,
            mat=None):
        zz = (self.z(x, y) if z is None else z) + dz
        self.inst.append({"mesh": mesh, "x": round(x, 1), "y": round(y, 1), "z": round(zz, 1), "yaw": round(yaw % 360.0, 2),
                          "pitch": round(pitch, 3), "roll": round(roll, 3), "s": [round(sx, 4), round(sy, 4), round(sz, 4)],
                          "collision": collision, "mat": mat})
        key = mesh.rsplit("/", 1)[1]
        self.counts[key] = self.counts.get(key, 0) + 1

    def navbox(self, x0, y0, x1, y1, hy, z0, z1):
        ln = math.hypot(x1 - x0, y1 - y0)
        if ln < 1.0:
            return
        yaw = math.degrees(math.atan2(y1 - y0, x1 - x0))
        self.navboxes.append([round((x0 + x1) / 2.0, 1), round((y0 + y1) / 2.0, 1), round(ln / 2.0, 1), round(hy, 1),
                              round(yaw, 2), round(z0, 1), round(z1, 1)])

    def fill_boxes(self, poly, z0, z1, cell=100.0):
        """Null boxes that cover a polygon: greedy axis-aligned rectangles on a 1 m raster."""
        x0, y0, x1, y1 = poly.bounds
        nx, ny = int(math.ceil((x1 - x0) / cell)), int(math.ceil((y1 - y0) / cell))
        img = Image.new("L", (ny, nx), 0)
        dr = ImageDraw.Draw(img)
        for part in ([poly] if poly.geom_type == "Polygon" else list(poly.geoms)):
            dr.polygon([((y - y0) / cell, (x - x0) / cell) for x, y in part.exterior.coords], fill=1)
        grid = np.asarray(img) > 0
        done = np.zeros_like(grid)
        count = 0
        for i in range(nx):
            j = 0
            while j < ny:
                if not grid[i, j] or done[i, j]:
                    j += 1
                    continue
                j1 = j
                while j1 < ny and grid[i, j1] and not done[i, j1]:
                    j1 += 1
                i1 = i + 1
                while i1 < nx and grid[i1, j:j1].all() and not done[i1, j:j1].any():
                    i1 += 1
                done[i:i1, j:j1] = True
                cx, cy = x0 + (i + i1) / 2.0 * cell, y0 + (j + j1) / 2.0 * cell
                self.navboxes.append([round(cx, 1), round(cy, 1), (i1 - i) * cell / 2.0, (j1 - j) * cell / 2.0, 0.0,
                                      z0, z1])
                count += 1
                j = j1
        return count

    # ---- heights ------------------------------------------------------------------------------------------------
    def ramps(self):
        out = []
        for f in self.spec["features"]:
            if f["kind"] != "ramp":
                continue
            (ax, ay), (bx, by) = f["ends"]
            ln = math.hypot(bx - ax, by - ay)
            out.append(dict(id=f["id"], a=(ax, ay), b=(bx, by), ln=ln, u=((bx - ax) / ln, (by - ay) / ln),
                            w=float(f["width"]), z0=f["heights_m"][0] * 100.0, z1=f["heights_m"][1] * 100.0,
                            inf=f["width"] <= INF_MAX))
        return out

    def build_heights(self):
        Z = np.zeros(SHAPE)
        self.deck = {}
        for pid, pad in self.pads.items():
            poly = Polygon(pad["polygon"])
            Z[self.mask(poly)] = pad["height_m"] * 100.0
            self.deck[pid] = (poly, pad["height_m"] * 100.0)
        # home craters: flat floor. The pool Blueprint brings its own 35 m crater mesh, which sits on level ground
        # (a dish in the landscape buried its ends and outer crystals); the crater only shows in the paint.
        self.craters = []
        for key in ("potting", "shipping"):
            cx, cy = self.at("radixite_" + key)
            self.craters.append((cx, cy, 1800.0))
        self.Zpads = Z.copy()
        self.ramp_list = self.ramps()
        for r in self.ramp_list:
            (ax, ay), (ux, uy) = r["a"], r["u"]
            t = ((self.X - ax) * ux + (self.Y - ay) * uy) / r["ln"]
            lat = np.abs(-(self.X - ax) * uy + (self.Y - ay) * ux)
            inside = (t >= 0.0) & (t <= 1.0) & (lat <= r["w"] / 2.0)
            Z[inside] = (r["z0"] + (r["z1"] - r["z0"]) * t)[inside]
            for end, want in ((r["a"], r["z0"]), (r["b"], r["z1"])):          # the ends must meet the floor they join
                got = self.z(end[0] - (0 if end is r["a"] else 0), end[1], self.Zpads)
                if abs(got - want) > 60.0:
                    px, py = (end[0] - ux * 150.0, end[1] - uy * 150.0) if end is r["a"] else (end[0] + ux * 150.0, end[1] + uy * 150.0)
                    got = self.z(px, py, self.Zpads)
                    if abs(got - want) > 60.0:
                        self.issues.append("ramp %s end at (%.0f, %.0f): floor %.0f, ramp %.0f" % (r["id"], end[0], end[1], got, want))
        # camera margin: low rolling ground beyond the play area
        edge = np.maximum(np.abs(self.X), np.abs(self.Y)) - (HALF + 400.0)
        Z += smoothstep(0.0, 3500.0, edge) * (fbm(11, 9000.0) - 0.35) * 420.0
        self.Z = Z

    # ---- openings and wall runs ---------------------------------------------------------------------------------
    def gap_points(self, f):
        """Where the axis of an opening crosses a wall line."""
        if f["kind"] == "gate":
            b = math.radians(f["bearing"])
            hl = f["length"] / 2.0
            axis = LineString([(f["at"][0] - math.cos(b) * hl, f["at"][1] - math.sin(b) * hl),
                               (f["at"][0] + math.cos(b) * hl, f["at"][1] + math.sin(b) * hl)])
        else:
            axis = LineString(f["ends"])
        hit = axis.intersection(self.wall_lines)
        return [hit] if hit.geom_type == "Point" else [g for g in getattr(hit, "geoms", []) if g.geom_type == "Point"]

    def inf_cut(self, f, radius):
        """An infantry opening is cut square to the wall it crosses: a disc on each crossing point. (Cutting along the
        stair let light tanks through where a stair meets its rim at 40 degrees: the gap along the wall grew to 3.4 m.)"""
        pts = self.gap_points(f)
        if not pts:
            self.issues.append("infantry opening %s crosses no wall" % f["id"])
            return Point(1e9, 1e9).buffer(1.0)
        return unary_union([pt.buffer(radius) for pt in pts])

    def openings(self):
        """(polygon as built, polygon as drawn, id, infantry-only) of every gate and ramp."""
        if getattr(self, "_openings", None) is not None:
            return self._openings
        out = []
        for f in self.spec["features"]:
            if f["kind"] == "gate":
                b = math.radians(f["bearing"])
                ux, uy = math.cos(b), math.sin(b)
                w = float(f["width"])
                built = INF_CLEAR if w <= INF_MAX else w
                x, y = f["at"]
                drawn = rect(x, y, ux, uy, f["length"] / 2.0, w / 2.0)
                out.append((self.inf_cut(f, INF_CLEAR / 2.0) if w <= INF_MAX else drawn, drawn, f["id"], w <= INF_MAX))
            elif f["kind"] == "ramp":
                (ax, ay), (bx, by) = f["ends"]
                ln = math.hypot(bx - ax, by - ay)
                ux, uy = (bx - ax) / ln, (by - ay) / ln
                w = float(f["width"])
                built = INF_CLEAR if w <= INF_MAX else w
                cx, cy = (ax + bx) / 2.0, (ay + by) / 2.0
                drawn = rect(cx, cy, ux, uy, ln / 2.0 + 150.0, w / 2.0)
                out.append((self.inf_cut(f, INF_CLEAR / 2.0) if w <= INF_MAX else drawn, drawn, f["id"], w <= INF_MAX))
        self._openings = out
        return out

    def pieces(self, line, cut):
        """Straight segments of a wall line that survive the openings: [(p, q, starts_at_opening, ends_at_opening)]."""
        rest = line.difference(cut)
        geoms = [rest] if rest.geom_type == "LineString" else list(getattr(rest, "geoms", []))
        out = []
        for g in geoms:
            c = list(g.coords)
            for k in range(len(c) - 1):
                p, q = c[k], c[k + 1]
                if math.hypot(q[0] - p[0], q[1] - p[1]) < 20.0:
                    continue
                out.append((p, q, k == 0, k == len(c) - 2))
        return out

    def wall_z(self, p, q):
        zs = [self.z(p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t) for t in (0.0, 0.25, 0.5, 0.75, 1.0)]
        return min(zs), max(zs)

    def modules(self, p, q):
        """Module starts along p -> q: [(x, y, sx)], yaw."""
        ln = math.hypot(q[0] - p[0], q[1] - p[1])
        n = max(1, int(round(ln / MOD)))
        sx = ln / (n * MOD)
        ux, uy = (q[0] - p[0]) / ln, (q[1] - p[1]) / ln
        return [(p[0] + ux * k * MOD * sx, p[1] + uy * k * MOD * sx, sx) for k in range(n)], math.degrees(math.atan2(uy, ux))

    def facing(self, p, q, toward):
        """Order p, q so that the module's local +Y (left of p -> q in x north / y east: (-uy, ux)) points at `toward`."""
        ux, uy = q[0] - p[0], q[1] - p[1]
        mx, my = (p[0] + q[0]) / 2.0, (p[1] + q[1]) / 2.0
        if (-uy) * (toward[0] - mx) + ux * (toward[1] - my) < 0.0:
            return q, p
        return p, q

    def build_walls(self):
        ops = self.openings()
        cut = unary_union([o[0] for o in ops])
        root_cut = unary_union([cut] + [self.inf_cut(self.features[k + "_arch"], 250.0) for k in ("west_root", "east_root")])
        campus = Polygon([GG.cm(c) for c in GG.CAMPUS.exterior.coords])
        self.campus = campus
        rng = random.Random("gh:walls")
        self.post_spots = []
        for pid, path in self.paths.items():
            if path["kind"] != "wall":
                continue
            rim = pid.endswith("_rim")
            style, hy = ("rim", RIM_HY) if rim else WALL_STYLE[pid]
            line = self.wall_line[pid]
            visual_cut = cut if style != "root" else root_cut
            for p, q, open0, open1 in self.pieces(line, cut):
                zlo, zhi = self.wall_z(p, q)
                self.navbox(p[0], p[1], q[0], q[1], hy, zlo - 500.0, zhi + 2600.0)
                self.runs.append((p[0], p[1], q[0], q[1], hy))
            deck_h = self.deck[pid[:-4] + "_level"][1] if rim else 0.0
            tier, left = "Mid", 0
            for p, q, open0, open1 in self.pieces(line, visual_cut):
                ln = math.hypot(q[0] - p[0], q[1] - p[1])
                ew = abs(q[1] - p[1]) > abs(q[0] - p[0])                 # runs west - east: the camera looks over it
                if style == "rim":
                    self.rim_run(rng, p, q, deck_h)
                    continue
                zlo, _ = self.wall_z(p, q)
                curtain = False
                if style == "root":
                    mods, yaw = self.modules(p, q)
                    for k, (x, y, sx) in enumerate(mods):
                        self.add(KIT + "Root_Seg_" + "AB"[k % 2], x, y, yaw, sx=sx, z=zlo)
                    continue
                if style == "planter":
                    mods, yaw = self.modules(p, q)
                    for x, y, sx in mods:
                        self.add(KIT + "Retain", x, y, yaw, sx=sx, sy=5.0, sz=1.5, z=zlo - 30.0)
                    continue
                if style == "shutter":
                    mods, yaw = self.modules(p, q)
                    for k, (x, y, sx) in enumerate(mods):
                        self.add(KIT + "Shutter_" + "AB"[k % 2], x, y, yaw, sx=sx, z=zlo)
                    continue
                if style == "dome":
                    p, q = self.facing(p, q, DOME_C)
                    mods, yaw = self.modules(p, q)
                    for k, (x, y, sx) in enumerate(mods):
                        south = (x - DOME_C[0]) < -0.3 * 16800.0          # the arc nearest the camera stays low
                        tall = not south and k % 2 == 0
                        ab = rng.choice("AB")
                        huge = "SM_GH_DomeRib_Tall" in self.r2 and tall and k % 4 == 0 and (x - DOME_C[0]) > 0.1 * 16800.0
                        self.add(KIT + ("DomeRib_Tall" if huge else ("DomeRib_" if tall else "DomeRing_") + ab), x, y, yaw, sx=sx, z=zlo)
                else:                                                     # glazed, partition
                    mid = ((p[0] + q[0]) / 2.0, (p[1] + q[1]) / 2.0)
                    nx, ny = -(q[1] - p[1]) / ln * 300.0, (q[0] - p[0]) / ln * 300.0
                    inside = (mid[0] + nx, mid[1] + ny) if campus.contains(Point(mid[0] + nx, mid[1] + ny)) else (mid[0] - nx, mid[1] - ny)
                    p, q = self.facing(p, q, inside)
                    mods, yaw = self.modules(p, q)
                    # Curtain walls (19 to 21 m) where they hide no playable ground from the camera, which looks north:
                    # the campus wall unless the inside lies north of it, inner glazed walls only where they run north.
                    north_in = (inside[0] - mid[0]) / 300.0
                    curtain = "SM_GH_Curtain_A" in self.r2 and style == "glazed" and (
                        north_in < 0.35 if pid == "campus_wall" else abs(q[0] - p[0]) / ln > 0.92)
                    for x, y, sx in mods:
                        if left <= 0:
                            roll = rng.random()
                            ctier = "A" if roll < 0.45 else ("B" if roll < 0.8 else "C")
                            if style == "partition":
                                tier = "Mid"
                            elif ew:
                                tier = "Mid" if roll < 0.55 else "Low"
                            else:
                                tier = "Tall" if roll < 0.45 else ("Mid" if roll < 0.85 else "Low")
                            left = rng.randint(2, 5)
                        left -= 1
                        ab = rng.choice("AB")
                        self.add(KIT + ("Curtain_" + ctier if curtain else "Wall_%s_%s" % (tier, ab)), x, y, yaw, sx=sx, z=zlo)
                for end, is_open in ((p, open0), (q, open1)):
                    if style in ("glazed", "dome", "partition"):
                        self.post_spots.append((end[0], end[1], style == "glazed" and curtain))
            if style == "root":                                           # tips and the arch
                c = list(line.coords)
                for a, b in ((c[0], c[1]), (c[-1], c[-2])):
                    yaw = math.degrees(math.atan2(a[1] - b[1], a[0] - b[0]))
                    self.add(KIT + "Root_Tip", a[0], a[1], yaw, z=self.z(a[0], a[1]))
                gate = self.features[pid + "_arch"]
                gx, gy = gate["at"]
                s = line.project(Point(gx, gy))
                a, b = line.interpolate(max(0.0, s - 250.0)), line.interpolate(min(line.length, s + 250.0))
                yaw = math.degrees(math.atan2(b.y - a.y, b.x - a.x))
                self.add(KIT + "Root_Arch", a.x, a.y, yaw, z=self.z(gx, gy), collision=False)   # its lintel hull hangs over the doorway: it would eat clicks and shots
        seen = {}
        for x, y, tall in self.post_spots:                                 # one pier per wall end and corner
            key = (round(x / 50.0), round(y / 50.0))
            seen[key] = (x, y, tall or seen.get(key, (0, 0, False))[2])
        for x, y, tall in seen.values():
            self.add(KIT + ("Post_Tall" if tall else "Post"), x, y, 0.0)

    def rim_run(self, rng, p, q, deck_h):
        """Coping round a deck: a retaining panel from the lower level to the upper one, 2.5 m thick, with a railing."""
        lo, hi = min(deck_h, 0.0), max(deck_h, 0.0)
        mods, yaw = self.modules(p, q)
        for x, y, sx in mods:
            self.add(KIT + "Retain", x, y, yaw, sx=sx, sy=RIM_HY * 2.0 / 50.0, sz=(hi - lo + 40.0) / 100.0, z=lo - 40.0)
            self.add(KIT + "Parapet_" + ("B" if rng.random() < 0.4 else "A"), x, y, yaw, sx=sx, z=hi)

    def build_ramp_sides(self):
        """Retaining walls along a ramp wherever it stands more than 60 cm above or below the floor beside it, and the
        stair flights of the infantry ramps."""
        for r in self.ramp_list:
            (ax, ay), (ux, uy), ln = r["a"], r["u"], r["ln"]
            nx, ny = -uy, ux
            half = r["w"] / 2.0
            n = max(1, int(round(ln / MOD)))
            step = ln / n
            yaw = math.degrees(math.atan2(uy, ux))
            grade = (r["z1"] - r["z0"]) / ln
            for side in (1.0, -1.0):
                for k in range(n):
                    s0, s1 = k * step, (k + 1) * step
                    zr0, zr1 = r["z0"] + grade * s0, r["z0"] + grade * s1
                    ex0, ey0 = ax + ux * s0 + nx * side * half, ay + uy * s0 + ny * side * half
                    ex1, ey1 = ax + ux * s1 + nx * side * half, ay + uy * s1 + ny * side * half
                    off = 230.0
                    zo0 = self.z(ex0 + nx * side * off, ey0 + ny * side * off, self.Zpads)
                    zo1 = self.z(ex1 + nx * side * off, ey1 + ny * side * off, self.Zpads)
                    d0, d1 = zr0 - zo0, zr1 - zo1
                    if max(abs(d0), abs(d1)) < 60.0:
                        continue
                    zmin, zmax = min(zr0, zr1, zo0, zo1), max(zr0, zr1, zo0, zo1)
                    self.navbox(ex0, ey0, ex1, ey1, SIDE_HY, zmin - 300.0, zmax + 600.0)
                    self.runs.append((ex0, ey0, ex1, ey1, SIDE_HY))
                    sx = step / MOD
                    if (d0 + d1) < 0.0:                         # the ramp runs below the floor: wall up to the floor
                        top = max(zo0, zo1)
                        base = min(zr0, zr1) - 60.0
                        self.add(KIT + "Retain", ex0, ey0, yaw, sx=sx, sy=3.0, sz=(top - base) / 100.0, z=base)
                    else:                                       # the ramp stands above the floor: wall follows its slope
                        h = max(d0, d1) + 160.0
                        self.add(KIT + "Retain", ex0, ey0, yaw, sx=sx, sy=3.0, sz=h / 100.0, z=zr0 - h,
                                 pitch=math.degrees(math.atan(grade)))
            if r["inf"]:
                lo_end, up = (r["a"], 1.0) if r["z1"] > r["z0"] else (r["b"], -1.0)
                rise = abs(r["z1"] - r["z0"])
                self.add(KIT + "Stair", lo_end[0], lo_end[1], yaw if up > 0 else yaw + 180.0, sx=ln / 100.0, sy=2.0,
                         sz=rise / 100.0, z=min(r["z0"], r["z1"]) + 6.0, collision=False)

    # ---- set pieces, beds, pool ---------------------------------------------------------------------------------
    def pivot(self, mesh_name, poly_points):
        info = self.kit["meshes"].get(mesh_name, {})
        if "pivot_cm" in info:
            return tuple(info["pivot_cm"])
        pts = poly_points[:-1] if poly_points[0] == poly_points[-1] else poly_points
        return (sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts))

    def build_set_pieces(self):
        self.beds = {}
        for rid, r in self.regions.items():
            if r["kind"] == "rock":
                poly = Polygon(r["polygon"])
                base = self.z(poly.centroid.x, poly.centroid.y)
                self.areas.append(poly)
                self.fill_boxes(poly, base - 300.0, base + 2600.0)
                if rid == "root_mass":
                    cx, cy = self.at("specimen")
                    self.add(KIT + "Specimen", cx, cy, 0.0, z=base)
                    self.specimen = (cx, cy)
                else:
                    name = "SM_GH_Bed_" + rid
                    px, py = self.pivot(name, r["polygon"])
                    self.add(KIT + "Bed_" + rid, px, py, 0.0, z=base)
                    self.beds[rid] = poly
        pools = [Polygon(r["polygon"]) for rid, r in self.regions.items() if rid.startswith("pool_water")]
        self.pool = unary_union(pools)
        self.areas.append(self.pool.buffer(60.0))
        self.fill_boxes(self.pool.buffer(60.0), -700.0, 900.0)
        pts = [list(p) for part in pools for p in part.exterior.coords[:-1]]
        px, py = self.pivot("SM_GH_PoolWater", pts)
        self.water_z = -150.0
        self.add(KIT + "PoolWater", px, py, 0.0, z=self.water_z, collision=False)
        for part in pools:                                      # the pool rim: 60 cm of kerb above the floor
            ring = LineString(list(part.exterior.coords)).simplify(120.0)
            c = list(ring.coords)
            for a, b in zip(c[:-1], c[1:]):
                if math.hypot(b[0] - a[0], b[1] - a[1]) < 60.0:
                    continue
                mods, yaw = self.modules(a, b)
                for x, y, sx in mods:
                    self.add(KIT + "Retain", x, y, yaw, sx=sx, sy=3.0, sz=5.0, z=-440.0)
                self.runs.append((a[0], a[1], b[0], b[1], SIDE_HY))

    # ---- gameplay -----------------------------------------------------------------------------------------------
    def build_gameplay(self):
        rng = random.Random("gh:nodes")
        pools = []
        for f in sorted(self.spec["features"], key=lambda f: not f.get("regrowth")):
            if f["kind"] != "resource":
                continue
            if f.get("regrowth"):
                x, y = f["at"]
                self.nodes.append(dict(label=f["id"], bp=POOL_BP, x=x, y=y, yaw=0.0, kind="Radixite", pool=True))
                self.areas.append(box(x - POOL_BLOCK[0], y - POOL_BLOCK[1], x + POOL_BLOCK[0], y + POOL_BLOCK[1]))
                pools.append((x, y))
                continue
            pts = f.get("points") or [f["at"]]
            bp = f.get("blueprint")
            kind = "Radixite" if f.get("resource") == "radixite" else "Metal"
            for i, (x, y) in enumerate(pts):
                for px, py in pools:        # the pool is longer than the design's round crater: keep the crystals beside it
                    if abs(x - px) < POOL_BLOCK[0] + 300.0 and abs(y - py) < POOL_CLEAR_Y:
                        y = py + math.copysign(POOL_CLEAR_Y, (y - py) or 1.0)
                self.nodes.append(dict(label="%s_%d" % (f["id"], i), bp=bp, x=x, y=y, yaw=round(rng.uniform(0, 360), 1),
                                       kind=kind, pool=False))
        sx, sy = self.at("supply")
        self.captures = [dict(label="supply", bp=SUPPLY_BP, x=sx, y=sy, yaw=0.0)]


    # ---- round 2: pylons, cover walls, fallen roof glass -------------------------------------------------------
    def clear_dist(self, C=50.0):
        """Distance in cm to the nearest blocked ground (walls, copings, beds, water, discs, slopes over 44 degrees)."""
        N = int(2 * HALF / C)

        def px(x, y):
            return ((y + HALF) / C, (HALF - x) / C)

        img = Image.new("L", (N, N), 0)
        dr = ImageDraw.Draw(img)
        for x0, y0, x1, y1, hy in self.runs:
            ln = math.hypot(x1 - x0, y1 - y0) or 1.0
            nx, ny = -(y1 - y0) / ln * hy, (x1 - x0) / ln * hy
            dr.polygon([px(x0 + nx, y0 + ny), px(x1 + nx, y1 + ny), px(x1 - nx, y1 - ny), px(x0 - nx, y0 - ny)], fill=1)
        for poly in self.areas:
            for part in ([poly] if poly.geom_type == "Polygon" else list(poly.geoms)):
                dr.polygon([px(x, y) for x, y in part.exterior.coords], fill=1)
        for x, y, r in self.discs:
            dr.ellipse([px(x + r, y - r), px(x - r, y + r)], fill=1)
        blocked = np.asarray(img) > 0
        lim = math.tan(math.radians(44.0)) * QUAD_CM
        ex = np.abs(self.Z[1:, :] - self.Z[:-1, :]) > lim
        ey = np.abs(self.Z[:, 1:] - self.Z[:, :-1]) > lim
        steep = ex[:, 1:] | ex[:, :-1] | ey[1:, :] | ey[:-1, :]
        qi = np.clip(((SIZE / 2.0 - (HALF - (np.arange(N) + 0.5) * C)) / QUAD_CM).astype(int), 0, V - 2)
        qj = np.clip((((-HALF + (np.arange(N) + 0.5) * C) + SIZE / 2.0) / QUAD_CM).astype(int), 0, V - 2)
        blocked = blocked | steep[np.ix_(qi, qj)]
        dist = ndimage.distance_transform_edt(~blocked) * C

        def at(x, y):
            return float(dist[int(min(N - 1, max(0, (HALF - x) / C))), int(min(N - 1, max(0, (y + HALF) / C)))])
        return at

    def cover_keep_out(self, road_pad, start):
        """Ground no round 2 piece may stand on: roads, every opening and ramp with 4.5 m round it, the starts, the
        supply point, resource nodes with their approach, build pads."""
        shapes = []
        for p in self.spec["paths"]:
            if p["kind"] in ("road", "lane"):
                shapes.append(LineString(p["points"]).buffer(p["width"] / 2.0 + road_pad))
        for o in self.openings():
            shapes.append(o[1].buffer(450.0))
        for f in self.spec["features"]:
            if f["kind"] == "player_start":
                shapes.append(Point(f["at"]).buffer(start))
            elif f["kind"] == "capture":
                shapes.append(Point(f["at"]).buffer(2400.0))
        for n in self.nodes:
            shapes.append(Point(n["x"], n["y"]).buffer(3400.0 if n["pool"] else 1600.0))
        for r in self.spec["regions"]:
            if r.get("kind") == "pad":
                shapes.append(self.poly(r["id"]).buffer(450.0))
        return unary_union(shapes)

    def build_pylons(self):
        """Free-standing roof columns: along the lines between the halls (where no wall stands) and on the corners of
        the deck copings. Thin lattice, so they hide nothing; each ground pylon is a small solid for the check."""
        if "SM_GH_Pylon_A" not in self.r2:
            return
        rng = random.Random("gh:pylons")
        dist = self.clear_dist()
        ko = self.cover_keep_out(250.0, 6000.0)
        inside = self.campus.buffer(-600.0)
        spots = []

        def far(x, y, gap):
            return all((x - a) ** 2 + (y - b) ** 2 > gap * gap for a, b in spots)

        def place(x, y, z, yaw):
            name = "Pylon_A" if rng.random() < 0.6 else "Pylon_B"
            self.add(KIT + name, x, y, yaw, z=z)
            spots.append((x, y))

        # a. corners of the deck copings (2.5 m thick: the 1.6 m base stands on them, no new blocked ground)
        open_cut = unary_union([o[1].buffer(350.0) for o in self.openings()])
        for pid, line in self.wall_line.items():
            if not pid.endswith("_rim"):
                continue
            deck_h = self.deck[pid[:-4] + "_level"][1]
            c = list(line.coords)
            closed = math.hypot(c[0][0] - c[-1][0], c[0][1] - c[-1][1]) < 1.0
            idx = range(len(c) - 1) if closed else range(1, len(c) - 1)
            for i in idx:
                a, b, d = c[i - 1 if i > 0 else -2], c[i], c[i + 1]
                t = abs((math.degrees(math.atan2(d[1] - b[1], d[0] - b[0]) - math.atan2(b[1] - a[1], b[0] - a[0])) + 180.0) % 360.0 - 180.0)
                if t < 28.0 or open_cut.contains(Point(b)) or not far(b[0], b[1], 2600.0):
                    continue
                place(b[0], b[1], max(deck_h, 0.0), rng.choice((0.0, 90.0)))
        on_rims = len(spots)
        # b. the lines between the halls
        halls = ["potting_hall", "shipping_hall", "nursery_gallery", "fern_ravine", "orchid_court", "boiler_wing",
                 "propagation_lab"]
        lines = unary_union([LineString(self.poly(h).exterior.coords) for h in halls])
        lines = lines.difference(self.wall_lines.buffer(900.0))
        for g in ([lines] if lines.geom_type == "LineString" else list(lines.geoms)):
            s_ = 900.0
            while s_ < g.length - 400.0:
                pt = g.interpolate(s_)
                x, y = pt.x, pt.y
                if (inside.contains(pt) and not ko.contains(pt) and dist(x, y) >= 750.0 and far(x, y, 2600.0)):
                    place(x, y, self.z(x, y), rng.choice((0.0, 90.0)))
                    self.discs.append((x, y, 110.0))
                    self.navbox(x - 90.0, y, x + 90.0, y, 90.0, self.z(x, y) - 500.0, self.z(x, y) + 2600.0)
                    s_ += 2800.0
                else:
                    s_ += 350.0
        print("pylons: %d on deck corners, %d between the halls" % (on_rims, len(spots) - on_rims))

    def cover_shape(self, name, x, y, yaw):
        """World footprint of a breach piece: one rectangle per leg of its wall line (40 cm past each end: the breach
        nav pads the ends by that much), sample points on the line, half width."""
        k = self.r2["SM_GH_" + name]
        hw = k["thickness_cm"] / 2.0 + 20.0
        c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))

        def w(lx, ly):
            return (x + lx * c - ly * s_, y + lx * s_ + ly * c)

        polys, pts = [], []
        path = k["path_cm"]
        for (ax, ay), (bx, by) in zip(path, path[1:]):
            ln = math.hypot(bx - ax, by - ay)
            ux, uy = (bx - ax) / ln, (by - ay) / ln
            nx, ny = -uy * hw, ux * hw
            a0, b0 = (ax - ux * 40.0, ay - uy * 40.0), (bx + ux * 40.0, by + uy * 40.0)
            polys.append(Polygon([w(a0[0] + nx, a0[1] + ny), w(b0[0] + nx, b0[1] + ny), w(b0[0] - nx, b0[1] - ny),
                                  w(a0[0] - nx, a0[1] - ny)]))
            n = max(1, int(ln / 50.0))
            pts += [w(ax + (bx - ax) * i / n, ay + (by - ay) * i / n) for i in range(n + 1)]
        return polys, pts, hw

    def cover_len(self, name):
        path = self.r2["SM_GH_" + name]["path_cm"]
        return math.hypot(path[-1][0] - path[0][0], path[-1][1] - path[0][1])

    def chain(self, x, y, a, names, rng, centred=True):
        """Pieces joined end to end (15 cm apart) along bearing a; centred on (x, y) or starting there."""
        total = sum(self.cover_len(n) for n in names) + 15.0 * (len(names) - 1)
        off = -total / 2.0 if centred else 0.0
        ca, sa = math.cos(math.radians(a)), math.sin(math.radians(a))
        out = []
        for n in names:
            ln = self.cover_len(n)
            m = off + ln / 2.0
            out.append((n, x + ca * m, y + sa * m, a - 90.0 + (180.0 if rng.random() < 0.5 else 0.0)))
            off += ln + 15.0
        return out

    def ell(self, x, y, yaw, legs, rng):
        """The corner piece with a run joined to each of its two ends."""
        out = [("Cover_Corner_A", x, y, yaw)]
        path = self.r2["SM_GH_Cover_Corner_A"]["path_cm"]
        c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        for end, nb, names in ((path[0], path[1], legs[0]), (path[-1], path[-2], legs[1])):
            if not names:
                continue
            dx, dy = end[0] - nb[0], end[1] - nb[1]
            ln = math.hypot(dx, dy)
            a = yaw + math.degrees(math.atan2(dy, dx))
            wx, wy = x + end[0] * c - end[1] * s_, y + end[0] * s_ + end[1] * c
            ca, sa = math.cos(math.radians(a)), math.sin(math.radians(a))
            out += self.chain(wx + ca * 15.0, wy + sa * 15.0, a, names, rng, centred=False)
        return out

    def try_cover(self, pieces, folder, clear, gap_other, ko, inside, dist):
        """Places a group of pieces if every one stands on free, flat ground: `clear` cm from anything blocked,
        `gap_other` cm from every earlier group, outside the keep-out. Pieces of one group join or leave an aisle."""
        shapes = []
        for name, x, y, yaw in pieces:
            polys, pts, hw = self.cover_shape(name, x, y, yaw)
            zs = [self.z(px_, py_) for px_, py_ in pts]
            if max(zs) - min(zs) > 10.0:
                return False
            if any(dist(px_, py_) < hw + clear for px_, py_ in pts):
                return False
            for poly in polys:
                if ko.intersects(poly) or not inside.contains(poly):
                    return False
                cx, cy = poly.centroid.x, poly.centroid.y
                for other, ox, oy in self.cover_polys:
                    if abs(ox - cx) < 1500.0 and abs(oy - cy) < 1500.0 and other.distance(poly) < gap_other:
                        return False
            shapes.append((name, x, y, yaw, polys, pts, hw))
        for name, x, y, yaw, polys, pts, hw in shapes:
            self.cover_counts[name] = self.cover_counts.get(name, 0) + 1
            self.actors.append({"bp": COVER + name, "x": round(x, 1), "y": round(y, 1), "z": round(self.z(x, y), 1),
                                "yaw": round(yaw % 360.0, 2), "scale": [1.0, 1.0, 1.0], "folder": folder,
                                "label": "%s_%03d" % (name, len(self.actors))})
            for poly in polys:
                self.areas.append(poly)
                self.cover_polys.append((poly, poly.centroid.x, poly.centroid.y))
            for px_, py_ in pts[::3]:
                self.plant_spots.append((px_, py_, hw + 70.0))
        return True

    def build_cover(self):
        """Low and medium walls that medium and heavy tanks crush (BP_GH_Cover_*) and fallen roof glazing that any
        vehicle crushes (BP_GH_RoofFall_*); shells hole both. Every piece is solid for the reach check, so check()
        proves that no route of any class depends on breaking one. A Blueprint brings its own nav area: no nav box."""
        if "SM_GH_Cover_Low_A" not in self.r2:
            return
        from shapely.prepared import prep
        rng = random.Random("gh:cover")
        dist = self.clear_dist()
        inside = prep(self.campus.buffer(-500.0))
        ko = prep(self.cover_keep_out(250.0, START_CLEAR))

        def group(kind, x, y, a):
            if kind == "bench":                      # potting benches: two or three parallel rows with 3.3 m aisles
                rows, out = rng.choice((2, 2, 3)), []
                names = rng.choice((["Cover_Bench_A", "Cover_Bench_A"], ["Cover_Bench_A", "Cover_Bench_B"],
                                    ["Cover_Bench_A", "Cover_Bench_A", "Cover_Bench_B"], ["Cover_Bench_A"]))
                step = self.r2["SM_GH_Cover_Bench_A"]["thickness_cm"] + 330.0
                na, nb = -math.sin(math.radians(a)), math.cos(math.radians(a))
                for r in range(rows):
                    m = (r - (rows - 1) / 2.0) * step
                    row = list(names)
                    rng.shuffle(row)
                    out += self.chain(x + na * m, y + nb * m, a, row, rng)
                return out
            if kind == "low":
                return self.chain(x, y, a, rng.choice((["Cover_Low_A", "Cover_Low_B"], ["Cover_Low_C", "Cover_Low_A"],
                                                       ["Cover_Low_B", "Cover_Low_A", "Cover_Low_B"], ["Cover_Low_A"],
                                                       ["Cover_Low_A", "Cover_Low_A", "Cover_Low_C"])), rng)
            if kind == "med":
                return self.chain(x, y, a, rng.choice((["Cover_Med_A", "Cover_Med_B"], ["Cover_Low_B", "Cover_Med_A"],
                                                       ["Cover_Med_B", "Cover_Med_A", "Cover_Low_B"], ["Cover_Med_B"],
                                                       ["Cover_Low_A", "Cover_Med_A", "Cover_Med_B"])), rng)
            legs = rng.choice(((["Cover_Low_A"], []), (["Cover_Low_C"], ["Cover_Low_B"]), ([], ["Cover_Low_A"]),
                               (["Cover_Med_B"], ["Cover_Low_C"]), (["Cover_Low_B"], ["Cover_Low_A"])))
            return self.ell(x, y, a, legs, rng)

        def attempt(kind, x, y, a, folder="Cover"):
            for da in (0.0, 90.0):
                if self.try_cover(group(kind, x, y, a + da), folder, 300.0, 520.0, ko, inside, dist):
                    return True
            return False

        # 1. the fight over the supply point: six groups on a ring, tangent to it
        sx, sy = self.at("supply")
        for k in range(6):
            b = math.radians(30.0 + 60.0 * k + rng.uniform(-8, 8))
            attempt(rng.choice(("low", "med", "ell")), sx + math.cos(b) * 3300.0, sy + math.sin(b) * 3300.0,
                    math.degrees(b) + 90.0)
        # 2. two low runs beside every expansion pad
        for r in self.spec["regions"]:
            if r.get("kind") != "pad" or "expansion" not in r["id"]:
                continue
            c = self.poly(r["id"]).centroid
            done = 0
            for b in rng.sample((0.0, 90.0, 180.0, 270.0), 4):
                if done < 2 and attempt("low", c.x + math.cos(math.radians(b)) * 2500.0,
                                        c.y + math.sin(math.radians(b)) * 2500.0, b + 90.0):
                    done += 1
        # 3. the halls: benches in the working halls, wall stubs and corners elsewhere
        plan = {"potting_hall": (("bench", "bench", "low", "med"), 3300.0),
                "shipping_hall": (("bench", "bench", "low", "med"), 3300.0),
                "nursery_gallery": (("bench", "bench", "bench", "low", "ell"), 3000.0),
                "orchid_court": (("low", "med", "ell", "bench"), 3400.0),
                "boiler_wing": (("low", "med", "med", "ell"), 3400.0),
                "fern_ravine": (("low", "ell", "low", "med"), 3400.0),
                "dome": (("low", "med", "ell", "ell"), 3600.0)}
        for hall, (kinds, spacing) in plan.items():
            for x, y in self.scatter(rng, self.poly(hall), spacing):
                if rng.random() > 0.8:
                    continue
                if hall == "dome":
                    a = math.degrees(math.atan2(y - DOME_C[1], x - DOME_C[0])) + 90.0 + rng.uniform(-12, 12)
                else:
                    a = rng.choice((0.0, 90.0)) + rng.uniform(-7, 7)
                attempt(rng.choice(kinds), x, y, a)
        walls = sum(self.cover_counts.values())
        # 4. roof glazing where it fell: singles and loose clusters all over the house
        ko_glass = prep(self.cover_keep_out(100.0, START_CLEAR - 1500.0))
        weights = ["RoofFall_A"] * 5 + ["RoofFall_B"] * 3 + ["RoofFall_C"] * 5 + ["RoofFall_D"] * 2 + ["RoofFall_E"] * 5
        # 2500, not 1900: 263 pieces cut the infantry navmesh so fine that the longest cross-map searches ran out of
        # the path search's node budget (4096); see Rounds.md round 2.
        for x, y in self.scatter(rng, self.campus, GLASS_SPACING):
            if rng.random() > 0.72:
                continue
            n = rng.choice((1, 1, 1, 2, 2, 3))
            for i in range(n):
                px_, py_ = (x, y) if i == 0 else (x + rng.uniform(-900, 900), y + rng.uniform(-900, 900))
                self.try_cover([(rng.choice(weights), px_, py_, rng.uniform(0, 360))], "RoofGlass", 250.0, 330.0,
                               ko_glass, inside, dist)
        # 5. loose shards round every fallen piece: dressing only (no collision, no nav), so a fall reads larger
        lrng = random.Random("gh:glasslitter")
        litter = 0
        for a in [a for a in self.actors if a["folder"] == "RoofGlass"]:
            for _ in range(lrng.randint(5, 9)):
                r, b = lrng.uniform(150.0, 520.0), lrng.uniform(0.0, 2.0 * math.pi)
                px_, py_ = a["x"] + r * math.cos(b), a["y"] + r * math.sin(b)
                s_ = lrng.uniform(1.6, 3.6)
                if abs(self.z(px_, py_) - a["z"]) > 12.0:
                    continue
                # the shard mesh stands in its XZ plane: roll 90 lays it flat
                self.add(ENV + "Greenhouse/Cover/SM_GH_Debris_Glass_%d" % lrng.randrange(4), px_, py_,
                         lrng.uniform(0.0, 360.0), sx=s_, sz=s_, dz=3.0, roll=90.0, collision=False)
                litter += 1
        print("cover: %d wall pieces, %d roof glass pieces, %d loose shards" % (
            walls, sum(self.cover_counts.values()) - walls, litter))
        print("  " + ", ".join("%s %d" % kv for kv in sorted(self.cover_counts.items())))

    # ---- plants -------------------------------------------------------------------------------------------------
    def keep_out(self):
        """Ground that stays clear of plants: roads, ramps, openings, build floors, resources, the supply point."""
        shapes = []
        for p in self.spec["paths"]:
            if p["kind"] in ("road", "lane"):
                shapes.append(LineString(p["points"]).buffer(p["width"] / 2.0 + 150.0))
        for o in self.openings():
            shapes.append(o[1].buffer(250.0))
        for f in self.spec["features"]:
            if f["kind"] == "player_start":
                shapes.append(Point(f["at"]).buffer(5000.0))
            elif f["kind"] == "capture":
                shapes.append(Point(f["at"]).buffer(1800.0))
            elif f["kind"] == "poi":
                shapes.append(Point(f["at"]).buffer(2000.0))
        for n in self.nodes:
            shapes.append(Point(n["x"], n["y"]).buffer(2300.0 if n["pool"] else 1100.0))
        for r in self.spec["regions"]:
            if r.get("kind") == "pad":
                shapes.append(self.poly(r["id"]).buffer(150.0))
        return unary_union(shapes)

    def plant(self, kind, x, y, rng, scale=None, z=None, yaw=None, gap=1.0):
        mesh, r, (s0, s1) = P[kind]
        s = scale if scale is not None else rng.uniform(s0, s1)
        rr = r * s * gap
        for px, py, pr in self.plant_spots:
            if (px - x) ** 2 + (py - y) ** 2 < (rr + pr) ** 2 * 0.55:
                return False
        self.plant_spots.append((x, y, rr))
        self.add(VEG + mesh, x, y, rng.uniform(0, 360) if yaw is None else yaw, sx=s, sy=s, sz=s, z=z, collision=False)
        return True

    def scatter(self, rng, poly, spacing, jitter=0.45):
        x0, y0, x1, y1 = poly.bounds
        pts = []
        x = x0 + spacing / 2.0
        while x < x1:
            y = y0 + spacing / 2.0
            while y < y1:
                px, py = x + rng.uniform(-jitter, jitter) * spacing, y + rng.uniform(-jitter, jitter) * spacing
                if poly.contains(Point(px, py)):
                    pts.append((px, py))
                y += spacing
            x += spacing
        rng.shuffle(pts)
        return pts

    def build_plants(self):
        rng = random.Random("gh:plants")
        keep = self.keep_out()
        blockers = unary_union([LineString([(a, b), (c, d)]).buffer(hy + 60.0) for a, b, c, d, hy in self.runs] + self.areas)
        campus = self.campus
        dome = Polygon([GG.cm(c) for c in GG.DOME.exterior.coords])
        decks = unary_union([poly for poly, _ in self.deck.values()])
        ramps = unary_union([o[1].buffer(200.0) for o in self.openings()])
        free = campus.difference(unary_union([keep, blockers, ramps]))
        # 1. beds: the tall growth
        tall = {"west_specimen_beds": ["crown", "strangler", "creeper", "fern", "fern"],
                "east_specimen_beds": ["banyan", "strangler", "creeper", "fern", "fern"],
                "orchid_beds": ["lantern", "orchid", "orchid", "fern", "creeper"],
                "orchid_south_beds": ["orchid", "orchid", "fern", "strangler"]}
        for rid, kinds in tall.items():
            poly = self.beds[rid]
            c = poly.centroid
            top = self.z(c.x, c.y) + 95.0
            first = kinds[0]
            if first in ("crown", "banyan", "lantern"):
                self.plant(first, c.x, c.y, rng, scale=0.6 if first != "lantern" else 0.7, z=top, gap=0.25)
            for x, y in self.scatter(rng, poly.buffer(-90.0), 260.0):
                self.plant(rng.choice(kinds[1:]), x, y, rng, z=top, gap=0.6)
        # 2. the specimen: creepers and stranglers round the trunk's foot
        cx, cy = self.specimen
        ground = self.z(cx, cy)
        for dx, dy, dz, sc in ((-450.0, 0.0, 1700.0, 0.6), (-800.0, 520.0, 1300.0, 0.46), (-300.0, -600.0, 1400.0, 0.48)):   # small and south of the axis: their camera shadow stays on the root mass
            self.add(VEG + P["crown"][0], cx + dx, cy + dy, rng.uniform(0, 360), sx=sc, sy=sc, sz=sc, z=ground + dz, collision=False)
        for k in range(90):
            a = rng.uniform(0, 2 * math.pi)
            f = rng.uniform(0.55, 1.3)
            x, y = cx + math.cos(a) * 1900.0 * f, cy + math.sin(a) * 2300.0 * f
            if not keep.contains(Point(x, y)):
                self.plant(rng.choice(["creeper", "strangler", "strangler", "fern", "bramble", "creeper"]), x, y, rng, gap=0.7)
        # 3. along the walls, inside: medium growth where no door is
        band = unary_union([LineString(self.paths[k]["points"]).buffer(950.0) for k in ("campus_wall", "dome_ribs")])
        wall_band = band.intersection(free)
        for x, y in self.scatter(rng, wall_band, 390.0):
            self.plant(rng.choice(["fern", "reed", "bramble", "strangler", "creeper", "rosette", "fern", "strangler"]), x, y, rng, gap=0.75)
        # 4. the fern ravine: ferns over the trench
        ravine = self.poly("fern_ravine").difference(unary_union([keep, blockers, ramps]))
        trench = self.deck["trench_level"][0]
        for x, y in self.scatter(rng, ravine.intersection(trench.buffer(900.0)).difference(trench.buffer(130.0)), 330.0):
            self.plant(rng.choice(["fern", "fern", "fern", "reed", "moss"]), x, y, rng)
        for x, y in self.scatter(rng, trench.buffer(-250.0), 700.0):
            self.plant(rng.choice(["moss", "reed"]), x, y, rng)
        # 5. the pool: lilies on the water, reeds on the rim
        for x, y in self.scatter(rng, self.pool.buffer(-250.0), 520.0):
            self.plant("lily", x, y, rng, z=self.water_z)
        for x, y in self.scatter(rng, self.pool.buffer(420.0).difference(self.pool.buffer(190.0)).difference(unary_union([keep, ramps])), 470.0):
            self.plant(rng.choice(["reed", "reed", "rosette", "moss"]), x, y, rng)
        # 6. decks with their own growth
        by_deck = {"orchid_bowl_level": (["orchid", "orchid", "rosette", "moss", "fern"], 620.0),
                   "nursery_deck_level": (["seedling", "seedling", "seedling", "succulent", "rosette"], 520.0),
                   "planting_terrace_level": (["bramble", "succulent", "rosette", "fern", "strangler"], 480.0),
                   "potting_terrace_level": (["seedling", "succulent", "bramble", "moss"], 560.0),
                   "lab_wing_level": (["seedling", "moss", "orchid"], 520.0),
                   "boiler_platform_level": (["moss", "bramble", "succulent"], 1100.0),
                   "lower_dome_aisle_level": (["moss", "reed", "rosette"], 900.0)}
        for did, (kinds, spacing) in by_deck.items():
            poly = self.deck[did][0].buffer(-300.0).difference(unary_union([keep, blockers, ramps]))
            for x, y in self.scatter(rng, poly, spacing):
                self.plant(rng.choice(kinds), x, y, rng)
        # 7. open floors: low, sparse; denser inside the dome
        def clumps(area, spacing, kinds, lo=3, hi=7, reach=380.0):
            for x, y in self.scatter(rng, area, spacing):
                for _ in range(rng.randint(lo, hi)):
                    a, d = rng.uniform(0, 2 * math.pi), rng.uniform(0.0, reach)
                    px, py = x + math.cos(a) * d, y + math.sin(a) * d
                    if area.contains(Point(px, py)):
                        self.plant(rng.choice(kinds), px, py, rng, gap=0.7)

        open_dome = free.intersection(dome).difference(decks.buffer(300.0))
        open_halls = free.difference(dome).difference(decks.buffer(300.0))
        clumps(open_dome, 1500.0, ["fern", "rosette", "bramble", "orchid", "reed", "creeper", "moss"])
        clumps(open_halls, 2100.0, ["bramble", "succulent", "fern", "seedling", "moss", "reed"], 2, 5)
        for x, y in self.scatter(rng, open_dome, 900.0):
            self.plant(rng.choice(["moss", "moss", "rosette", "succulent", "seedling", "orchid"]), x, y, rng)
        for x, y in self.scatter(rng, open_halls, 1350.0):
            self.plant(rng.choice(["moss", "moss", "succulent", "seedling", "bramble"]), x, y, rng)
        # 8. outside: trees in the grounds (trunk blocked), brush along the outer wall
        play = Polygon([(-HALF, -HALF), (-HALF, HALF), (HALF, HALF), (HALF, -HALF)])
        grounds = play.buffer(-700.0).difference(unary_union([campus.buffer(900.0), keep.buffer(900.0)]))
        for x, y in self.scatter(rng, grounds, 2300.0):
            kind = rng.choice(["spire", "lantern", "willow", "spire"])
            if self.plant(kind, x, y, rng, gap=0.5):
                self.discs.append((x, y, 110.0))
                self.navboxes.append([round(x, 1), round(y, 1), 110.0, 110.0, 0.0, self.z(x, y) - 200.0, self.z(x, y) + 800.0])
        outer = play.buffer(-300.0).difference(unary_union([campus.buffer(120.0), keep, blockers]))
        for x, y in self.scatter(rng, outer.intersection(campus.buffer(700.0)), 560.0):
            self.plant(rng.choice(["bramble", "reed", "fern", "creeper", "strangler"]), x, y, rng)
        vx, vy = self.at("vault")
        self.plant("banyan", vx - 900.0, vy + 300.0, rng, scale=1.0, gap=0.3)        # the breached seed vault's tree
        self.discs.append((vx - 900.0, vy + 300.0, 160.0))
        self.navboxes.append([vx - 900.0, vy + 300.0, 160.0, 160.0, 0.0, -200.0, 800.0])
        # 9. camera margin: a tree belt as the horizon
        belt = Polygon([(-SIZE / 2 + 600, -SIZE / 2 + 600), (-SIZE / 2 + 600, SIZE / 2 - 600), (SIZE / 2 - 600, SIZE / 2 - 600),
                        (SIZE / 2 - 600, -SIZE / 2 + 600)]).difference(play.buffer(900.0))
        for x, y in self.scatter(rng, belt, 2700.0):
            self.plant(rng.choice(["spire", "spire", "lantern", "willow", "banyan"]), x, y, rng, gap=0.45)
        # 10. reactive plants beside the quieter paths (placed as still skeletal meshes this round)
        def react(kind, x, y, n, spread):
            placed = 0
            for _ in range(n * 8):
                px, py = x + rng.uniform(-spread, spread), y + rng.uniform(-spread, spread)
                pt = Point(px, py)
                if keep.contains(pt) or blockers.contains(pt) or ramps.contains(pt) or not play.buffer(-300.0).contains(pt):
                    continue
                if any((px - a) ** 2 + (py - b) ** 2 < (r + 200.0) ** 2 for a, b, r in self.plant_spots):
                    continue
                self.plant_spots.append((px, py, 150.0))
                self.skeletal.append(dict(label="React_%s_%02d" % (kind, len(self.skeletal)), mesh=VEG + REACTIVE[kind],
                                          x=round(px, 1), y=round(py, 1), z=round(self.z(px, py), 1),
                                          yaw=round(rng.uniform(0, 360), 1), scale=round(rng.uniform(1.6, 2.4), 2)))
                placed += 1
                if placed >= n:
                    break

        jx, jy = self.at("carnivorous_plants")
        react("jaw", jx, jy, 4, 900.0)
        react("jaw", *GG.cm((152, 232)), 3, 700.0)                 # ravine upper ledge
        px_, py_ = self.at("seed_pods")
        react("pod", px_, py_, 6, 1500.0)
        react("pod", *GG.cm((-150, 281)), 4, 1200.0)               # service lane, west
        react("fan", *GG.cm((-262, -246)), 3, 600.0)               # orchid rim stair
        react("fan", *GG.cm((84, 196)), 3, 600.0)                  # lab side of the ravine
        react("pitcher", *GG.cm((286, -232)), 3, 600.0)            # boiler side stair
        react("pitcher", *GG.cm((-150, 232)), 3, 700.0)            # nursery stair

    # ---- paint --------------------------------------------------------------------------------------------------
    def build_layers(self):
        n1, n2, n3 = fbm(21, 2600.0), fbm(22, 900.0, 2), fbm(23, 5200.0)
        W = {k: np.zeros(SHAPE) for k in LAYERS}
        W["BerlinScrub"] += 0.5 + 0.3 * (n1 - 0.5)                 # the grounds outside
        W["BerlinMud"] += 0.3 + 0.3 * (n2 - 0.5)
        W["BerlinRubble"] += 0.2 * smoothstep(0.45, 0.7, n3)

        def lay(mask, weights, soft=1.5):
            m = ndimage.gaussian_filter(mask.astype(float), soft)
            for k in LAYERS:
                W[k] *= (1.0 - m)
            for k, v in weights.items():
                W[k] += m * v

        lay(self.mask(self.campus), {"BerlinAsh": 0.58 + 0.25 * (n2 - 0.5), "BerlinCobble": 0.3 + 0.3 * (n1 - 0.5),
                                     "BerlinRubble": 0.12}, 2.0)
        dome = Polygon([GG.cm(c) for c in GG.DOME.exterior.coords])
        lay(self.mask(dome), {"BerlinAsh": 0.22, "BerlinCobble": 0.18 + 0.2 * (n1 - 0.5), "BerlinScrub": 0.2 + 0.35 * smoothstep(0.3, 0.7, n3),
                              "BerlinMud": 0.12 + 0.2 * (n1 - 0.5), "BerlinGlass": 0.14 + 0.25 * (n2 - 0.5)}, 2.0)
        soil = {"BerlinScrub": 0.5 + 0.3 * (n1 - 0.5), "BerlinMud": 0.38, "BerlinAsh": 0.12}
        for rid in ("fern_ravine", "nursery_gallery", "orchid_court"):
            lay(self.mask(self.poly(rid).intersection(self.campus)), soil, 3.0)
        for did in ("planting_terrace_level", "potting_terrace_level", "orchid_bowl_level", "nursery_deck_level"):
            lay(self.mask(self.deck[did][0]), {"BerlinMud": 0.55, "BerlinScrub": 0.35 + 0.3 * (n2 - 0.5), "BerlinAsh": 0.1}, 1.5)
        lay(self.mask(self.deck["trench_level"][0]), {"BerlinMud": 0.85, "BerlinScrub": 0.15}, 1.0)
        for did in ("boiler_platform_level", "lab_wing_level", "shipping_bay_level", "lower_dome_aisle_level"):
            lay(self.mask(self.deck[did][0]), {"BerlinAsh": 0.6, "BerlinRubble": 0.2 + 0.2 * (n2 - 0.5), "BerlinCobble": 0.2}, 1.5)
        roads = unary_union([LineString(p["points"]).buffer(p["width"] / 2.0) for p in self.spec["paths"]
                             if p["kind"] in ("road", "lane")])
        lay(self.mask(roads), {"BerlinCobble": 0.62, "BerlinAsh": 0.38}, 1.5)
        lay(self.mask(unary_union([o[1] for o in self.openings() if not o[3]])), {"BerlinCobble": 0.55, "BerlinAsh": 0.45}, 1.0)
        for f in self.spec["features"]:
            if f["kind"] == "player_start":
                lay(self.mask(Point(f["at"]).buffer(4900.0)), {"BerlinAsh": 0.62, "BerlinCobble": 0.38}, 3.0)
        for cx, cy, rad in self.craters:
            lay(np.hypot(self.X - cx, self.Y - cy) < rad, {"BerlinMud": 0.6, "BerlinGlass": 0.4}, 2.0)
        for n in self.nodes:
            if n["kind"] == "Radixite" and not n["pool"]:
                lay(np.hypot(self.X - n["x"], self.Y - n["y"]) < 500.0, {"BerlinGlass": 0.6, "BerlinMud": 0.4}, 2.5)
        # broken glazing at the wall feet
        img = Image.new("L", (V, V), 0)
        dr = ImageDraw.Draw(img)
        for x0, y0, x1, y1, hy in self.runs:
            dr.line([self.vpx(x0, y0), self.vpx(x1, y1)], fill=1, width=3)
        foot = np.clip(ndimage.gaussian_filter((np.asarray(img) > 0).astype(float), 2.2) * 2.2, 0.0, 0.7)
        for k in LAYERS:
            W[k] *= (1.0 - foot)
        W["BerlinGlass"] += foot * 0.6
        W["BerlinRubble"] += foot * 0.4
        tot = sum(np.clip(W[k], 0.0, None) for k in LAYERS)
        self.W = {}
        acc = np.zeros(SHAPE)
        for k in LAYERS[:-1]:
            w = np.round(np.clip(W[k], 0.0, None) / tot * 255.0)
            self.W[k] = w
            acc += w
        self.W[LAYERS[-1]] = np.clip(255.0 - acc, 0.0, 255.0)
        over = acc > 255.0
        if over.any():
            self.W[LAYERS[0]] = np.where(over, self.W[LAYERS[0]] - (acc - 255.0), self.W[LAYERS[0]])
        for k in LAYERS:
            self.W[k] = np.clip(self.W[k], 0, 255).astype(np.uint8)

    # ---- offline reach check ------------------------------------------------------------------------------------
    def probes(self):
        """The design's route table: (label, (x, y), vehicles reach it)."""
        import review_greenhouse as RG
        return [(label, tuple(GG.cm(pt)), veh) for label, pt, veh in RG.PROBES]

    def check(self):
        C = 25.0
        N = int(2 * HALF / C)

        def px(x, y):
            return ((y + HALF) / C, (HALF - x) / C)

        img = Image.new("L", (N, N), 0)
        dr = ImageDraw.Draw(img)
        for x0, y0, x1, y1, hy in self.runs:
            ln = math.hypot(x1 - x0, y1 - y0) or 1.0
            nx, ny = -(y1 - y0) / ln * hy, (x1 - x0) / ln * hy
            dr.polygon([px(x0 + nx, y0 + ny), px(x1 + nx, y1 + ny), px(x1 - nx, y1 - ny), px(x0 - nx, y0 - ny)], fill=1)
        for poly in self.areas:
            for part in ([poly] if poly.geom_type == "Polygon" else list(poly.geoms)):
                dr.polygon([px(x, y) for x, y in part.exterior.coords], fill=1)
        for x, y, r in self.discs:
            dr.ellipse([px(x + r, y - r), px(x - r, y + r)], fill=1)
        blocked = np.asarray(img) > 0
        walls = blocked.copy()
        lim = math.tan(math.radians(44.0)) * QUAD_CM
        ex = np.abs(self.Z[1:, :] - self.Z[:-1, :]) > lim
        ey = np.abs(self.Z[:, 1:] - self.Z[:, :-1]) > lim
        steep = ex[:, 1:] | ex[:, :-1] | ey[1:, :] | ey[:-1, :]
        qi = np.clip(((SIZE / 2.0 - (HALF - (np.arange(N) + 0.5) * C)) / QUAD_CM).astype(int), 0, V - 2)
        qj = np.clip((((-HALF + (np.arange(N) + 0.5) * C) + SIZE / 2.0) / QUAD_CM).astype(int), 0, V - 2)
        blocked |= steep[np.ix_(qi, qj)]
        blocked[0, :] = blocked[-1, :] = blocked[:, 0] = blocked[:, -1] = True
        dist = ndimage.distance_transform_edt(~blocked) * C
        lines, ok = [], True

        def cell(x, y):
            return int(min(N - 1, max(0, (HALF - x) / C))), int(min(N - 1, max(0, (y + HALF) / C)))

        starts = [("Potting", self.at("hq_potting")), ("Shipping", self.at("hq_shipping"))]
        reach = {}
        for sname, hq in starts:
            for name, rad in CLASSES:
                lab, _ = ndimage.label(dist > rad)
                reach[(sname, name)] = lab == lab[cell(*hq)]
                if not reach[(sname, name)][cell(*hq)] or lab[cell(*hq)] == 0:
                    self.issues.append("%s HQ stands on blocked ground for %s" % (sname, name))

        def near(key, x, y, r):
            rr, cc = cell(x, y)
            k = int(r / C)
            return bool(reach[key][max(0, rr - k):rr + k + 1, max(0, cc - k):cc + k + 1].any())

        lines.append("probe | from | infantry light medium heavy | design")
        for label, (x, y), veh in self.probes():
            want = "1111" if veh else "1000"
            for sname, _ in starts:
                rad = 1600.0 if "home Radixite" in label else 300.0     # the pool itself is blocked ground
                got = "".join("1" if near((sname, n), x, y, rad) else "0" for n, _ in CLASSES)
                flag = "ok" if got == want else "DIFFERS"
                ok &= got == want
                lines.append("%-26s %-8s | %s | %s %s" % (label, sname, got, want, flag))
        for n in self.nodes:
            for sname, _ in starts:
                got = "".join("1" if near((sname, c), n["x"], n["y"], 1600.0 if n["pool"] else 900.0) else "0" for c, _ in CLASSES)
                if got != "1111":
                    ok = False
                    lines.append("node %-24s %-8s | %s | 1111 DIFFERS" % (n["label"], sname, got))
        lines.append("resource nodes: %d checked from both starts (every class within 9 m)" % len(self.nodes))
        for f in self.spec["features"]:                        # every infantry opening: men pass, no vehicle does
            if f["kind"] not in ("gate", "ramp") or f["width"] > INF_MAX:
                continue
            pts = self.gap_points(f)
            for pt in pts:
                got = "".join("1" if (dist[cell(pt.x, pt.y)] > rad) else "0" for _, rad in CLASSES)
                flag = "ok" if got == "1000" else "DIFFERS"
                ok &= got == "1000"
                lines.append("opening %-22s | %s | 1000 %s (gap at %.0f, %.0f)" % (f["id"], got, flag, pt.x, pt.y))
        # route lengths against routes.md (1 m grid, 8 neighbours)
        lines.append("route (m) | built infantry / heavy | start")
        for cname in ("infantry", "heavy"):
            rad = dict(CLASSES)[cname]
            free = (dist > rad)[::4, ::4]
            n = free.shape[0]
            idx = np.arange(n * n).reshape(n, n)
            rows, cols, wts = [], [], []
            for di, dj, w in ((0, 1, 1.0), (1, 0, 1.0), (1, 1, math.sqrt(2.0)), (1, -1, math.sqrt(2.0))):
                a = idx[max(0, -di):n - max(0, di), max(0, -dj):n - max(0, dj)]
                b = idx[max(0, di):n - max(0, -di), max(0, dj):n - max(0, -dj)]
                okm = free.reshape(-1)[a.reshape(-1)] & free.reshape(-1)[b.reshape(-1)]
                rows.append(a.reshape(-1)[okm])
                cols.append(b.reshape(-1)[okm])
                wts.append(np.full(int(okm.sum()), w))
            g = coo_matrix((np.concatenate(wts), (np.concatenate(rows), np.concatenate(cols))), shape=(n * n, n * n)).tocsr()

            def node(x, y):
                r, c = cell(x, y)
                r, c = r // 4, c // 4
                if free[r, c]:
                    return idx[r, c]
                rr, cc = np.nonzero(free[max(0, r - 12):r + 13, max(0, c - 12):c + 13])
                if not len(rr):
                    return idx[r, c]
                k = np.argmin((rr - min(r, 12)) ** 2 + (cc - min(c, 12)) ** 2)
                return idx[max(0, r - 12) + rr[k], max(0, c - 12) + cc[k]]

            d = dijkstra(g, directed=False, indices=[node(*hq) for _, hq in starts])
            self.route = getattr(self, "route", {})
            for label, (x, y), veh in self.probes():
                if not veh and cname != "infantry":
                    continue
                self.route[(label, cname)] = [float(d[k][node(x, y)]) for k in range(2)]
        for label, _, veh in self.probes():
            inf = self.route[(label, "infantry")]
            hv = self.route.get((label, "heavy"), [float("nan")] * 2)
            lines.append("%-26s | Potting %4.0f / %4.0f | Shipping %4.0f / %4.0f" % (label, inf[0], hv[0], inf[1], hv[1]))
        inside = np.zeros((N, N), dtype=bool)
        ci = Image.new("L", (N, N), 0)
        ImageDraw.Draw(ci).polygon([px(x, y) for x, y in self.campus.exterior.coords], fill=1)
        inside = np.asarray(ci) > 0
        base = (reach[("Potting", "infantry")] & inside).sum()
        for name, _ in CLASSES:
            lines.append("greenhouse floor reached by %-8s %5.1f%%" % (name, 100.0 * (reach[("Potting", name)] & inside).sum() / max(1, base)))
        lines.append("issues: %s" % (self.issues or "none"))
        ok &= not self.issues
        lines.append("RESULT %s" % ("PASS" if ok else "FAIL"))
        os.makedirs(OUT, exist_ok=True)
        with open(os.path.join(OUT, "check.txt"), "w") as handle:
            handle.write("\n".join(lines) + "\n")
        print("\n".join(lines))
        self.reach, self.blocked, self.walls_raster = reach, blocked, walls
        return ok

    # ---- output -------------------------------------------------------------------------------------------------
    @staticmethod
    def to_grid(a):
        return np.ascontiguousarray(a[::-1, :].T)

    def write(self):
        os.makedirs(OUT, exist_ok=True)
        files = {"height": os.path.join(OUT, "GH_height.raw").replace("\\", "/"), "layers": {}}
        heights = np.clip(np.round(32768.0 + self.to_grid(self.Z) * 128.0 / 100.0), 0, 65535).astype("<u2")
        heights.tofile(files["height"])
        for name in LAYERS:
            path = os.path.join(OUT, "GH_layer_%s.raw" % name).replace("\\", "/")
            self.to_grid(self.W[name]).tofile(path)
            files["layers"][name] = path
        regions = [{"id": r["id"], "kind": r["kind"], "label": r.get("label", ""), "points": r["polygon"]}
                   for r in self.spec["regions"]]
        features = []
        for f in self.spec["features"]:
            pts = [f["at"]] if "at" in f else (f.get("points") or f.get("ends"))
            features.append({"id": f["id"], "kind": f["kind"], "label": f.get("label", ""),
                             "points": [[float(a), float(b)] for a, b in pts]})
        hq = dict(next(f for f in features if f["id"] == "hq_potting"))
        hq["id"] = "hq"                                        # wismut's step_fit_level_actors wants a feature "hq"
        features.append(hq)
        paths = [{"id": p["id"], "kind": p["kind"], "width": p.get("width"), "points": p["points"]} for p in self.spec["paths"]]
        layout = {
            "map": MAP_PATH, "spec": os.path.join(DESIGN, "sk_greenhouse.layout.json").replace("\\", "/"),
            "landscape": {"components_x": COMPONENTS, "components_y": COMPONENTS, "quads_per_component": QUADS,
                          "quad_cm": QUAD_CM, "verts_x": V, "verts_y": V, "size_x": SIZE, "size_y": SIZE,
                          "corner": [-SIZE / 2.0, -SIZE / 2.0]},
            "bounds": {"xmin": -HALF, "xmax": HALF, "ymin": -HALF, "ymax": HALF},
            "z_range": [float(self.Z.min()), float(self.Z.max())],
            "starts": {"potting": list(self.at("hq_potting")), "shipping": list(self.at("hq_shipping"))},
            "nodes": self.nodes, "captures": self.captures, "water_z": self.water_z,
            "probes": [[label, [x, y], veh] for label, (x, y), veh in self.probes()],
            "inf_openings": [f["id"] for f in self.spec["features"] if f["kind"] in ("gate", "ramp") and f["width"] <= INF_MAX],
            "layers": LAYERS, "files": files, "regions": regions, "features": features, "paths": paths,
        }
        with open(os.path.join(OUT, "GH_layout.json"), "w") as handle:
            json.dump(layout, handle, indent=1)
        with open(os.path.join(OUT, "GH_dress.json"), "w") as handle:
            json.dump({"inst": self.inst, "navboxes": self.navboxes, "actors": self.actors, "skeletal": self.skeletal}, handle)
        self.preview()
        print("instances %d in %d meshes; nav boxes %d; reactive plants %d; resource nodes %d" % (
            len(self.inst), len(self.counts), len(self.navboxes), len(self.skeletal), len(self.nodes)))
        print("  " + ", ".join("%s %d" % (k.replace("SM_", ""), v) for k, v in sorted(self.counts.items())))
        inside = (np.abs(self.X) < HALF) & (np.abs(self.Y) < HALF)
        for name in LAYERS:
            print("layer %-13s mean %.3f (inside)" % (name, self.W[name][inside].mean() / 255.0))
        print("z range %.0f .. %.0f cm; wrote %s" % (self.Z.min(), self.Z.max(), OUT))

    def preview(self):
        colours = {"BerlinRubble": (178, 172, 163), "BerlinAsh": (124, 121, 116), "BerlinCobble": (156, 154, 148),
                   "BerlinGlass": (120, 160, 150), "BerlinScrub": (104, 124, 82), "BerlinMud": (96, 84, 70)}
        rgb = np.zeros(SHAPE + (3,))
        for k in LAYERS:
            rgb += (self.W[k].astype(float) / 255.0)[:, :, None] * np.array(colours[k])[None, None, :]
        rgb *= (1.0 + np.clip(self.Z / 2400.0, -0.3, 0.4))[:, :, None]
        img = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).resize((V * 2, V * 2), Image.BILINEAR)
        dr = ImageDraw.Draw(img)

        def px(x, y):
            return ((y + SIZE / 2.0) / QUAD_CM * 2.0, (SIZE / 2.0 - x) / QUAD_CM * 2.0)

        for x0, y0, x1, y1, hy in self.runs:
            dr.line([px(x0, y0), px(x1, y1)], fill=(40, 30, 28), width=max(2, int(hy / 25)))
        for poly in self.areas:
            for part in ([poly] if poly.geom_type == "Polygon" else list(poly.geoms)):
                dr.polygon([px(x, y) for x, y in part.exterior.coords], fill=(70, 82, 70))
        for e in self.inst:
            if "/Vegetation/" in e["mesh"]:
                r = 3 if "Tree" not in e["mesh"] and "Crown" not in e["mesh"] else 10
                x, y = px(e["x"], e["y"])
                dr.ellipse([x - r, y - r, x + r, y + r], outline=(40, 130, 60))
        for s in self.skeletal:
            x, y = px(s["x"], s["y"])
            dr.rectangle([x - 4, y - 4, x + 4, y + 4], outline=(230, 90, 200), width=2)
        for poly, _, _ in self.cover_polys:
            dr.polygon([px(x, y) for x, y in poly.exterior.coords], fill=(250, 150, 40))
        for a in self.actors:
            if a["folder"] == "RoofGlass":
                x, y = px(a["x"], a["y"])
                dr.ellipse([x - 3, y - 3, x + 3, y + 3], fill=(170, 235, 255))
        for e in self.inst:
            if "Pylon" in e["mesh"] or "Curtain" in e["mesh"] or "DomeRib_Tall" in e["mesh"]:
                x, y = px(e["x"], e["y"])
                dr.rectangle([x - 3, y - 3, x + 3, y + 3], outline=(255, 60, 60), width=1)
        for n in self.nodes:
            x, y = px(n["x"], n["y"])
            col = (60, 220, 90) if n["kind"] == "Radixite" else (240, 190, 60)
            r = 14 if n["pool"] else 6
            dr.ellipse([x - r, y - r, x + r, y + r], outline=col, width=3)
        for f in self.spec["features"]:
            if f["kind"] in ("player_start", "capture", "poi"):
                x, y = px(*f["at"])
                col = {"player_start": (60, 120, 255), "capture": (255, 220, 40), "poi": (190, 110, 240)}[f["kind"]]
                dr.ellipse([x - 12, y - 12, x + 12, y + 12], outline=col, width=4)
        dr.rectangle([px(HALF, -HALF), px(-HALF, HALF)], outline=(255, 255, 255), width=2)
        img.save(os.path.join(OUT, "preview.png"))
        if hasattr(self, "reach"):
            N = self.blocked.shape[0]
            rgb = np.zeros((N, N, 3), dtype=np.uint8)
            rgb[self.reach[("Potting", "infantry")]] = (90, 110, 150)
            rgb[self.reach[("Potting", "medium")]] = (190, 170, 90)
            rgb[self.reach[("Potting", "heavy")]] = (200, 110, 70)
            rgb[self.blocked] = (25, 22, 20)
            Image.fromarray(rgb).resize((N // 2, N // 2)).save(os.path.join(OUT, "preview_reach.png"))


def main():
    g = Gen()
    g.build_heights()
    g.build_walls()
    g.build_ramp_sides()
    g.build_set_pieces()
    g.build_gameplay()
    g.build_pylons()
    g.build_cover()
    g.build_plants()
    g.build_layers()
    ok = g.check()
    g.write()
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
