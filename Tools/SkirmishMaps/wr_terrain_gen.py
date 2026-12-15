"""Heights, desert landscape layers, ship walls, nav blockers and dressing for SK_Wrack, the battleship-on-a-dry-sea-floor
1v1 skirmish map (round 4 MapDesigner design, built in Unreal 2026-12-12).

Design source: MapDesigner/Skirmish/Wrack (gen_wrack.py writes sk_wrack.layout.json; Wrack_Design.md; out/routes.md is
the route table this build must agree with). 612 x 612 m, mirrored north / south: HQ 1 south (human), HQ 2 north (AI).
Writes Saved/SkirmishMaps/Wrack/terrain/{WR_height.raw, WR_layer_<name>.raw, WR_layout.json, WR_dress.json,
preview.png, preview_reach.png, check.txt}; wr_map_build.py builds the map from them in a throwaway editor.

    python Source/Tools/SkirmishMaps/wr_terrain_gen.py

Coordinates are Unreal cm: x north, y east (the design's P() already gives [north, east]).

What blocks whom (SK_Domruine / SK_Greenhouse rules): kit walls have ruin collision (shots, clicks) and do not touch the
navmesh; null-area nav boxes shape it.
  every wall path becomes runs of SM_WRK_* modules between its openings, each run with a nav box;
  the edges of the +2.4 m deck terraces (plateau regions) get a deck edge coping and a nav box;
  openings: design widths up to 6 m (stairs, doors) are built 2.2 m clear (men only); 6-10 m (the two hold breaches)
  3.75 m clear (light and medium, not heavy); 14 m and more as drawn;
  rock regions (wreck pieces, the dune bank, pools) are filled with nav boxes; the dune path and the fallen mast leave
  a 2.2 m slot; the salvage tower decks are landscape at +4 / +8 m reached by stairs in that slot;
  the hangar plating is Blueprint breach pieces (AnySideHeavy, wr_breach_build.py): heavy tanks break them, they bring
  their own nav area (no nav box here).
The offline check rasterises every blocker (25 cm cells) plus slopes over the navmesh limit, floods from both HQs per
unit class and compares with out/routes.md.
"""
import json
import math
import os
import random
import re
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import dijkstra
from shapely.geometry import LineString, MultiPolygon, Point, Polygon, box
from shapely.ops import unary_union

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
DESIGN = os.path.join(ROOT, "MapDesigner", "Skirmish", "Wrack")
SPEC_FILE = os.path.join(DESIGN, "sk_wrack.layout.json")
ROUTES_MD = os.path.join(DESIGN, "out", "routes.md")
OUT = os.environ.get("WR_TERRAIN_OUT") or os.path.join(ROOT, "Saved", "SkirmishMaps", "Wrack", "terrain")
KIT_JSON = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Wrack/Model/wrk_kit.json"
MAP_PATH = "/Game/RTS_Survival/Maps/Skirmish/SK_Wrack"
for _k in ("WRACK_R1", "WRACK_R2", "WRACK_R3"):            # the round switches of gen_wrack: never set for a build
    os.environ.pop(_k, None)
sys.path.insert(0, DESIGN)
import gen_wrack as GW  # noqa: E402
import wr_outside as O  # noqa: E402

COMPONENTS = 13                         # 819 m: the 612 m play area plus 103 m of camera margin a side
QUADS = 63
QUAD_CM = 100.0
V = COMPONENTS * QUADS + 1
SIZE = COMPONENTS * QUADS * QUAD_CM
SHAPE = (V, V)                          # work arrays: row = north..south, col = west..east
HALF = 30600.0
LAYERS = ["Sand", "DesertGravel", "DesertRockDark", "ScorchSandyStone", "Weedy", "ScorchConcrete"]
MOD = 500.0                             # run module length
INF_CLEAR = 220.0                       # built clear width of every infantry-only opening
INF_MAX = 600.0
MED_CLEAR = 375.0                       # 6-10 m design openings: light (2.6 m) and medium (3.4 m) pass, heavy (4.2 m) not
MED_MAX = 1000.0
CLASSES = (("infantry", 45.0), ("light", 130.0), ("medium", 170.0), ("heavy", 210.0))
MD_CLASS = {"infantry": "inf", "light": "small", "medium": "medium", "heavy": "heavy"}

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
KIT = ENV + "Wrack/Kit/SM_WRK_"
BREACH = ENV + "Wrack/Breach/BP_WRK_Plating_"
RES = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/"
CAP = ENV + "CaptureObjects/"
PICKUPS = ENV + "Items/WeaponPickups/GerWpPickups/"
CAPTURES = {"supply_point": (ENV + "SupplyPoint/BP_SupplyPoint_TowerCrane", 0.0),
            "obs_post": (CAP + "GerPits/BP_CaptureGerPit_TwinMG42", 90.0),       # on the gallery, looks along the ship
            "gun_a": (CAP + "GerPits/BP_CaptureGerPit_Flak88", 90.0),
            "gun_b": (CAP + "GerPits/BP_CaptureGerPit_Flak37", 90.0),
            "gun_c": (CAP + "GerPits/BP_CaptureGerPit_Flak37", 270.0),
            "gun_d": (CAP + "GerPits/BP_CaptureGerPit_Flak88", 270.0)}
# resource field -> [(dx, dy) cm from the design point of the SOUTH copy, folder, Blueprint]; the north twin mirrors dx
NODES = {
    "home_rdx": [((0, 0), "Radixite", "Resource_Radixite_Crystal_Large"), ((0, 1450), "Radixite", "Resource_Radixite_Crystal"),
                 ((0, -1450), "Radixite", "Resource_Radixite_Crystal")],
    "home_metal": [((0, 0), "Metal", "Resource_Metal_BrokenWaterTank"), ((0, 1200), "Metal", "Resource_Metal_Barrels")],
    "village_rdx": [((0, 0), "Radixite", "Resource_Radixite_Crystal_Large"), ((900, 700), "Radixite", "Resource_Radixite_Crystal")],
    "whale_rdx": [((0, 0), "Radixite", "Resource_Radixite_Crystal_Large"), ((900, -700), "Radixite", "Resource_Radixite_Crystal")],
    "camp_metal": [((0, 0), "Metal", "Resource_Metal_Rails"), ((-500, -900), "Metal", "Resource_Metal_Barrels")],
    "break_metal": [((0, 0), "Metal", "Resource_Metal_Barrels"), ((-900, 300), "Metal", "Resource_Metal_Barrels")],
    "bow_rdx": [((0, 0), "Radixite", "Resource_Radixite_Crystal_Large"), ((0, 700), "Radixite", "Resource_Radixite_Crystal_LargePoint")],
    "stern_rdx": [((0, 0), "Radixite", "Resource_Radixite_Crystal_Large"), ((-800, 450), "Radixite", "Resource_Radixite_Crystal"),
                  ((800, 450), "Radixite", "Resource_Radixite_Crystal")],          # axis field: a +- pair, fair to both
}
# wall style -> (module mesh stems, authored height m, nav box half thickness cm)
WALL = {"hull": (("Hull_A", "Hull_A", "Hull_B"), 4.0, 75.0),
        "bulkhead": (("Bulk_A", "Bulk_B", "Bulk_B", "Bulk_C"), 6.0, 50.0),
        "break": (("Break_A", "Break_B"), 15.0, 90.0),
        "barbette": (("Barbette",), 3.0, 80.0),
        "railing": ((), 1.1, 45.0),
        "rim": (("DeckEdge",), 1.0, 60.0)}
# (2026-12-12 b, owner: "everything is essentially the same height", cf. SK_Domruine's pillars and stepped walls)
# tall moments on the wreck, all seeded from the south-frame position so both halves match:
#   lines along X (N-S bulkheads, break faces) carry the height - the RTS camera looks along them, not over them;
#   lines along Y (hull sides, lane bulkheads) stay low, with tall hull stubs only where they meet a break face
TALL_BULK = 1800.0                      # N-S bulkheads at least this long (cm) may carry a tall run
TALL_SHARE = 0.62                       # share of those that do (by a hash of the line id)
SUPER_LINES = ("hangar_a", "hangar_f")  # the superstructure stood over the hangar: 18 m sides there
BREAK_PEAK = 0.33                       # break faces swell up to +33 % at one or two points, dip to -12 % between
FRAME_STEP = 2400.0                     # standing frames along the hull sides, one per ~24 m
PLATING_HY = 30.0                       # the breach pieces' own nav area: the 0.5 m plate plus its margin
SIDE_HY = 75.0                          # ramp side wall: 1.5 m thick
TOWER_C = (0.0, -29600.0)
T1 = tuple(v * 100.0 for v in GW.T1)    # (x0, x1, y0, y1) cm
T2 = tuple(v * 100.0 for v in GW.T2)
DUNE_PATH_Y, MAST_Y = -29600.0, 29990.0       # mast walkway: clear of the stern screws (they reach y 29869), inside the drawn 4.5 m bridge
START_CLEAR = 9000.0
DROPPED_PLATES = {"plate_%d_%s" % (k, s) for k in (1, 3, 5, 7) for s in "sn"}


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


O.NOISE = fbm


def rect(cx, cy, ux, uy, half_len, half_w):
    nx, ny = -uy, ux
    return Polygon([(cx + ux * half_len + nx * half_w, cy + uy * half_len + ny * half_w),
                    (cx + ux * half_len - nx * half_w, cy + uy * half_len - ny * half_w),
                    (cx - ux * half_len - nx * half_w, cy - uy * half_len - ny * half_w),
                    (cx - ux * half_len + nx * half_w, cy - uy * half_len + ny * half_w)])


def parts(poly):
    if poly.is_empty:
        return []
    return [poly] if poly.geom_type == "Polygon" else [g for g in getattr(poly, "geoms", []) if g.geom_type == "Polygon"]


def stem(fid):
    return fid[:-2] if fid.endswith(("_s", "_n")) else fid


def parse_routes():
    """out/routes.md, first section (plating standing): target -> {(start, class): reached}, room probes from HQ 1."""
    text = open(ROUTES_MD, encoding="utf-8").read()
    first = text.split("## Hangar plating breached")[0]
    targets, rooms, shares = {}, {}, {}
    head = None
    for line in first.splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if line.startswith("| target |"):
            head = cells[1:]
            continue
        if head and line.startswith("| ") and not line.startswith("|---") and len(cells) == len(head) + 1 and \
                not cells[0].startswith(("lane", "room")) and "(" not in cells[0]:
            targets[cells[0]] = {tuple(h.split(" ")): cells[i + 1] != "-" for i, h in enumerate(head)}
            continue
        m = re.match(r"\| (.+) \((-?\d+), (-?\d+)\) \| (.+) \|", line)
        if m:
            rooms[m.group(1)] = ((float(m.group(2)) * 100.0, float(m.group(3)) * 100.0),
                                 [c.strip() == "yes" for c in m.group(4).split("|")])
        m = re.match(r"- (infantry|small vehicles|medium vehicles|heavy vehicles): (\d+)%", line)
        if m:
            shares[m.group(1).split(" ")[0].replace("small", "light")] = float(m.group(2))
        m = re.search(r"\| (west break|east break|through the hangar|round the bow|round the stern) \| (.+) \|", line)
        if m:
            vals = [c.strip() for c in m.group(2).split("|")]
            shares.setdefault("lanes", {})[m.group(1)] = vals
    return targets, rooms, shares


def inside_hull_poly():
    pts = GW.OUTLINE_S + [(-px, py) for px, py in GW.OUTLINE_S[::-1]][1:-1]
    return Polygon([(px * 100.0, py * 100.0) for px, py in pts])


class Gen:
    def __init__(self):
        self.spec = json.load(open(SPEC_FILE))
        self.regions = {r["id"]: r for r in self.spec["regions"]}
        for r in self.spec["regions"]:
            if "rect" in r and "polygon" not in r:
                (cx, cy), (sx, sy) = r["rect"]["at"], r["rect"]["size"]
                r["polygon"] = [[cx - sx / 2, cy - sy / 2], [cx - sx / 2, cy + sy / 2], [cx + sx / 2, cy + sy / 2],
                                [cx + sx / 2, cy - sy / 2]]
        self.features = {f["id"]: f for f in self.spec["features"]}
        self.paths = {p["id"]: p for p in self.spec["paths"]}
        self.kit = json.load(open(KIT_JSON))["meshes"] if os.path.exists(KIT_JSON) else {}
        self.X = (SIZE / 2.0 - np.arange(V) * QUAD_CM)[:, None] * np.ones((1, V))
        self.Y = (-SIZE / 2.0 + np.arange(V) * QUAD_CM)[None, :] * np.ones((V, 1))
        self.inst, self.navboxes, self.actors, self.nodes, self.captures, self.pickups = [], [], [], [], [], []
        self.runs = []                 # (x0, y0, x1, y1, hy): long thin blockers (walls, rims, ramp sides)
        self.plating = []              # (x0, y0, x1, y1, hy): the breach pieces (heavy tanks break them)
        self.areas = []                # shapely polygons that block
        self.issues, self.warnings = [], []
        self.counts = {}
        self.hull = inside_hull_poly()
        self.dune = Polygon(self.regions["bow_dune"]["polygon"])
        self.pool = Polygon(self.regions["stern_pool"]["polygon"])
        self.tower1 = box(T1[0], T1[2], T1[1], T1[3])
        self.tower2 = box(T2[0], T2[2], T2[1], T2[3])
        self.dune_slot = box(-7200.0, DUNE_PATH_Y - INF_CLEAR / 2.0, 7200.0, DUNE_PATH_Y + INF_CLEAR / 2.0)
        self.mast_slot = box(-6600.0, MAST_Y - INF_CLEAR / 2.0, 6600.0, MAST_Y + INF_CLEAR / 2.0)
        # wall lines: every wall path of the design plus the edges of the raised deck terraces (rims)
        self.wall_style, self.wall_height, self.wall_line = {}, {}, {}
        for pid, p in self.paths.items():
            if p["kind"] == "wall":
                self.wall_line[pid] = LineString(p["points"]).simplify(40.0)
                self.wall_style[pid] = p.get("style", "bulkhead")
                self.wall_height[pid] = float(p.get("height_m", 3.0))
        self.plateaus = {rid: r for rid, r in self.regions.items() if r["kind"] == "plateau"}
        for rid, r in self.plateaus.items():
            ring = Polygon(r["polygon"]).exterior
            self.wall_line[rid + "_rim"] = LineString(list(ring.coords)).simplify(60.0)
            self.wall_style[rid + "_rim"] = "rim"
            self.wall_height[rid + "_rim"] = float(r["z"]) / 100.0
        self.wall_lines = unary_union(list(self.wall_line.values()))
        self.real_walls = unary_union([l for k, l in self.wall_line.items() if self.wall_style[k] != "rim"])

    # ---- raster helpers -----------------------------------------------------------------------------------------
    @staticmethod
    def vpx(x, y):
        return ((y + SIZE / 2.0) / QUAD_CM, (SIZE / 2.0 - x) / QUAD_CM)

    def mask(self, poly):
        img = Image.new("L", (V, V), 0)
        dr = ImageDraw.Draw(img)
        for part in parts(poly):
            dr.polygon([self.vpx(x, y) for x, y in part.exterior.coords], fill=1)
            for hole in part.interiors:
                dr.polygon([self.vpx(x, y) for x, y in hole.coords], fill=0)
        return np.asarray(img) > 0

    def inside_dist(self, poly):
        """Distance in cm from the polygon's edge, inside it (0 outside)."""
        m = self.mask(poly)
        return ndimage.distance_transform_edt(m) * QUAD_CM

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
    def add(self, mesh, x, y, yaw, sx=1.0, sy=1.0, sz=1.0, z=None, dz=0.0, pitch=0.0, roll=0.0, collision=True):
        zz = (self.z(x, y) if z is None else z) + dz
        self.inst.append({"mesh": KIT + mesh, "x": round(x, 1), "y": round(y, 1), "z": round(zz, 1),
                          "yaw": round(yaw % 360.0, 2), "pitch": round(pitch, 3), "roll": round(roll, 3),
                          "s": [round(sx, 4), round(sy, 4), round(sz, 4)], "collision": collision})
        self.counts[mesh] = self.counts.get(mesh, 0) + 1

    def navbox(self, x0, y0, x1, y1, hy, z0, z1):
        ln = math.hypot(x1 - x0, y1 - y0)
        if ln < 1.0:
            return
        yaw = math.degrees(math.atan2(y1 - y0, x1 - x0))
        self.navboxes.append([round((x0 + x1) / 2.0, 1), round((y0 + y1) / 2.0, 1), round(ln / 2.0, 1), round(hy, 1),
                              round(yaw, 2), round(z0, 1), round(z1, 1)])

    def fill_boxes(self, poly, z0, z1, cell=100.0, exact=False):
        """Null boxes that cover a polygon: greedy axis-aligned rectangles on a raster (edge cells count as filled, so
        the boxes overshoot by up to a cell). exact: a 25 cm raster of the polygon shrunk by half a cell, so the boxes
        end within 12.5 cm of its edge either way - for blocks beside narrow passages (the dune path, the mast)."""
        if exact:
            cell = 25.0
            poly = poly.buffer(-cell / 2.0, join_style=2)
        if poly.is_empty:
            return 0
        x0, y0, x1, y1 = poly.bounds
        nx, ny = int(math.ceil((x1 - x0) / cell)), int(math.ceil((y1 - y0) / cell))
        img = Image.new("L", (ny, nx), 0)
        dr = ImageDraw.Draw(img)
        for part in parts(poly):
            dr.polygon([((y - y0) / cell, (x - x0) / cell) for x, y in part.exterior.coords], fill=1)
            for hole in part.interiors:
                dr.polygon([((y - y0) / cell, (x - x0) / cell) for x, y in hole.coords], fill=0)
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

    def fit(self, mesh, poly, z=None, collision=True, sz=None, across_max=1.8, dz=0.0, yaw_add=0.0):
        """Place a kit mesh over a region's footprint: the mesh's long axis on the polygon's long axis, scaled to it."""
        info = self.kit.get("SM_WRK_" + mesh)
        if info is None:
            self.warnings.append("no kit entry for %s" % mesh)
            return
        (lx, ly, lz), (hx, hy, hz) = info["bounds_m_unreal"]
        mrr = poly.minimum_rotated_rectangle
        c = list(mrr.exterior.coords)[:4]
        e1 = (c[1][0] - c[0][0], c[1][1] - c[0][1])
        e2 = (c[2][0] - c[1][0], c[2][1] - c[1][1])
        l1, l2 = math.hypot(*e1), math.hypot(*e2)
        along, (long_len, short_len) = (e1, (l1, l2)) if l1 >= l2 else (e2, (l2, l1))
        ang = math.atan2(along[1], along[0])
        mx, my = (hx - lx) * 100.0, (hy - ly) * 100.0
        if my > mx:                                  # mesh long along its local y: turn so local y follows the long axis
            ang -= math.pi / 2.0
            sx, sy = short_len / mx, long_len / my
            sx = min(max(sx, 0.6), across_max)
        else:
            sx, sy = long_len / mx, short_len / my
            sy = min(max(sy, 0.6), across_max)
        ang += math.radians(yaw_add)
        s_z = sz if sz is not None else min(max(math.sqrt(sx * sy), 0.7), 1.6)
        bcx, bcy = (lx + hx) * 50.0 * sx, (ly + hy) * 50.0 * sy
        cx, cy = mrr.centroid.x, mrr.centroid.y
        px = cx - (bcx * math.cos(ang) - bcy * math.sin(ang))
        py = cy - (bcx * math.sin(ang) + bcy * math.cos(ang))
        self.add(mesh, px, py, math.degrees(ang), sx, sy, s_z, z=self.z(cx, cy) if z is None else z, dz=dz,
                 collision=collision)

    # ---- heights ------------------------------------------------------------------------------------------------
    def ramps(self):
        """Every ramp of the design plus the four tower stairs: dicts with ends, width and end heights."""
        out = []
        for f in self.spec["features"]:
            if f["kind"] != "ramp":
                continue
            if "ends" in f:
                (ax, ay), (bx, by) = f["ends"]
                z0, z1 = f["heights_m"][0] * 100.0, f["heights_m"][1] * 100.0
                ln0 = math.hypot(bx - ax, by - ay)
                ux0, uy0 = (bx - ax) / ln0, (by - ay) / ln0
                if abs(z0) < 1.0:                       # an end on the floor meets the floor as it lies (the blast pit is low)
                    z0 = self.z(ax - ux0 * 150.0, ay - uy0 * 150.0, self.Zpads)
                if abs(z1) < 1.0:
                    z1 = self.z(bx + ux0 * 150.0, by + uy0 * 150.0, self.Zpads)
            else:
                b = math.radians(f["bearing"])
                hl = f["length"] / 2.0
                ax, ay = f["at"][0] - math.cos(b) * hl, f["at"][1] - math.sin(b) * hl
                bx, by = f["at"][0] + math.cos(b) * hl, f["at"][1] + math.sin(b) * hl
                z0, z1 = self.z(ax, ay, self.Zpads), self.z(bx, by, self.Zpads)
            ln = math.hypot(bx - ax, by - ay)
            out.append(dict(id=f["id"], a=(ax, ay), b=(bx, by), ln=ln, u=((bx - ax) / ln, (by - ay) / ln),
                            w=float(f["width"]), z0=z0, z1=z1, inf=f["width"] <= INF_MAX, tower=False))
        tx, ty = TOWER_C
        for sgn in (-1.0, 1.0):                         # ground -> deck 1 -> deck 2, both ends of the dune path
            for a, b, z0, z1 in ((1800.0, 1200.0, 0.0, 400.0), (1100.0, 550.0, 400.0, 800.0)):
                ax, bx = tx + sgn * a, tx + sgn * b
                out.append(dict(id="tower_stair_%s_%d" % ("n" if sgn > 0 else "s", int(z1)), a=(ax, ty), b=(bx, ty),
                                ln=abs(bx - ax), u=(-sgn, 0.0), w=INF_CLEAR + 2.0 * SIDE_HY, z0=z0, z1=z1, inf=True, tower=True))
        return out

    def build_heights(self):
        Z = np.zeros(SHAPE)
        # the anchor bank: a sand ridge up to 3.3 m, kept low round the tower so deck 1 (+4 m) stands clear of it,
        # with the dune path cut down to the sea floor along it
        d = self.inside_dist(self.dune)
        n = fbm(31, 2400.0)
        ridge = 330.0 * smoothstep(0.0, 700.0, d) * (0.8 + 0.4 * n)
        ridge *= 1.0 - 0.45 * smoothstep(3200.0, 1800.0, np.abs(self.X - TOWER_C[0])) * (np.abs(self.Y - TOWER_C[1]) < 1500)
        ridge *= smoothstep(150.0, 420.0, np.abs(self.Y - DUNE_PATH_Y))
        Z += ridge
        # dips: craters, the blast pit, the scour pool (a sand bar left under the fallen mast), the drowned-hold pool
        for rid, r in self.regions.items():
            look = r.get("look", "")
            if look.startswith("crater") or look == "blast":
                p = Polygon(r["polygon"])
                depth = {"crater_salt": 160.0, "crater_torpedo": 140.0, "blast": 90.0}.get(look, 80.0)
                Z -= depth * smoothstep(0.0, min(500.0, math.sqrt(p.area) / 3.0), self.inside_dist(p))
        self.water = {}
        for rid, depth, spit in (("stern_pool", 140.0, MAST_Y), ("hold_pool", 80.0, None)):
            p = self.poly(rid)
            dip = depth * smoothstep(0.0, 400.0, self.inside_dist(p))
            if spit is not None:
                dip *= smoothstep(170.0, 420.0, np.abs(self.Y - spit))
            Z -= dip
            self.water[rid] = (p, -depth * 0.35)
        # outside the hull: swells, hills, crater dishes, path beds (wr_outside.py, 2026-12-12)
        O.relief(self, Z)
        # levels: every region with a z (deck terraces +2.4, the gallery, the tower decks +4 / +8), in design order
        self.deck = {}
        for r in self.spec["regions"]:
            if "z" in r:
                p = Polygon(r["polygon"])
                Z[self.mask(p)] = float(r["z"])
                self.deck[r["id"]] = (p, float(r["z"]))
        self.Zpads = Z.copy()
        self.Z = Z
        self.ramp_list = self.ramps()
        for r in self.ramp_list:
            (ax, ay), (ux, uy) = r["a"], r["u"]
            t = ((self.X - ax) * ux + (self.Y - ay) * uy) / r["ln"]
            lat = np.abs(-(self.X - ax) * uy + (self.Y - ay) * ux)
            inside = (t >= 0.0) & (t <= 1.0) & (lat <= r["w"] / 2.0)
            Z[inside] = (r["z0"] + (r["z1"] - r["z0"]) * t)[inside]
        # camera margin: low rolling sand beyond the play area
        edge = np.maximum(np.abs(self.X), np.abs(self.Y)) - (HALF + 400.0)
        # (2026-12-12) framing dunes just past the play edge: crests of 6-12 m the RTS camera sees round the map
        # broken along the rim (a noisy onset, crests that swell and die away), never a square frame
        onset = edge - 1600.0 * (fbm(12, 5200.0) - 0.5) - 600.0
        crest = (0.15 + 0.85 * fbm(11, 7000.0) ** 1.5) * (0.6 + 0.8 * fbm(13, 2400.0, 2))
        Z += smoothstep(0.0, 4200.0, onset) * crest * 1250.0
        self.Z = Z

    # ---- openings and wall runs ---------------------------------------------------------------------------------
    def axis(self, f):
        if "ends" in f:
            return LineString(f["ends"])
        b = math.radians(f["bearing"])
        hl = f["length"] / 2.0
        return LineString([(f["at"][0] - math.cos(b) * hl, f["at"][1] - math.sin(b) * hl),
                           (f["at"][0] + math.cos(b) * hl, f["at"][1] + math.sin(b) * hl)])

    def gap_points(self, f):
        hit = self.axis(f).intersection(self.wall_lines)
        if hit.is_empty:
            return []
        return [hit] if hit.geom_type == "Point" else [g for g in getattr(hit, "geoms", []) if g.geom_type == "Point"]

    def openings(self):
        """(polygon as built, polygon as drawn, id, class) of every gate, ramp and pass. class: inf / med / all."""
        if getattr(self, "_openings", None) is not None:
            return self._openings
        out = []
        for f in self.spec["features"]:
            if f["kind"] not in ("gate", "ramp", "pass", "bridge"):
                continue
            w = float(f["width"])
            ax = self.axis(f)
            (x0, y0), (x1, y1) = ax.coords[0], ax.coords[-1]
            ln = math.hypot(x1 - x0, y1 - y0)
            ux, uy = (x1 - x0) / ln, (y1 - y0) / ln
            drawn = rect((x0 + x1) / 2.0, (y0 + y1) / 2.0, ux, uy, ln / 2.0 + (150.0 if f["kind"] == "ramp" else 0.0), w / 2.0)
            cls = "inf" if w <= INF_MAX else ("med" if w <= MED_MAX else "all")
            if cls == "all":
                built = drawn
            else:
                pts = self.gap_points(f)
                if not pts and f["kind"] in ("gate", "ramp"):
                    self.warnings.append("opening %s crosses no wall" % f["id"])
                rad = (INF_CLEAR if cls == "inf" else MED_CLEAR) / 2.0
                built = unary_union([pt.buffer(rad) for pt in pts]) if pts else Point(1e9, 1e9).buffer(1.0)
            out.append((built, drawn, f["id"], cls))
        self._openings = out
        return out

    def pieces(self, line, cut):
        rest = line.difference(cut)
        geoms = [rest] if rest.geom_type == "LineString" else list(getattr(rest, "geoms", []))
        out = []
        for g in geoms:
            c = list(g.coords)
            for k in range(len(c) - 1):
                p, q = c[k], c[k + 1]
                if math.hypot(q[0] - p[0], q[1] - p[1]) < 20.0:
                    continue
                out.append((p, q))
        return out

    def wall_z(self, p, q, field=None):
        zs = [self.z(p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t, field) for t in (0.0, 0.25, 0.5, 0.75, 1.0)]
        return min(zs), max(zs)

    def modules(self, p, q):
        ln = math.hypot(q[0] - p[0], q[1] - p[1])
        n = max(1, int(round(ln / MOD)))
        sx = ln / (n * MOD)
        ux, uy = (q[0] - p[0]) / ln, (q[1] - p[1]) / ln
        return [(p[0] + ux * k * MOD * sx, p[1] + uy * k * MOD * sx, sx) for k in range(n)], math.degrees(math.atan2(uy, ux))

    @staticmethod
    def facing(p, q, toward):
        """Order p, q so the module's local +Y (left of p -> q: (-uy, ux)) points at `toward`."""
        ux, uy = q[0] - p[0], q[1] - p[1]
        mx, my = (p[0] + q[0]) / 2.0, (p[1] + q[1]) / 2.0
        if (-uy) * (toward[0] - mx) + ux * (toward[1] - my) < 0.0:
            return q, p
        return p, q

    # ---- tall moments ------------------------------------------------------------------------------------------
    @staticmethod
    def _key(pid):
        return pid[:-2] if pid.endswith(("_n", "_s")) else pid

    @staticmethod
    def _south(pid, x, y):
        return (-x, y) if pid.endswith("_n") else (x, y)

    def _hash(self, *parts):
        return random.Random("wr:tall:" + ":".join(str(p) for p in parts)).random()

    def _south_line(self, pid):
        k = self._key(pid)
        return self.wall_line.get(k + "_s", self.wall_line[pid]) if pid.endswith(("_n", "_s")) else self.wall_line[pid]

    def tall_centres(self, pid, style):
        """south-frame points along the line where it rises, with their radius (cm). [] = the line stays as designed."""
        line, key = self._south_line(pid), self._key(pid)
        out = []
        if style == "break":
            n = 1 if line.length < 6000.0 else 2
            for k in range(n):
                t = (k + 0.25 + 0.5 * self._hash(key, "brk", k)) / n
                out.append((line.interpolate(t, normalized=True), 900.0 + 500.0 * self._hash(key, "brkr", k)))
        elif style == "bulkhead" and line.length >= TALL_BULK and self.line_runs_x(line):
            if any(key.startswith(sl) for sl in SUPER_LINES):
                for t in (0.3, 0.72):
                    out.append((line.interpolate(t + 0.06 * (self._hash(key, "sup", t) - 0.5), normalized=True), 1150.0))
            elif self._hash(key, "pick") < TALL_SHARE:
                t = 0.2 + 0.6 * self._hash(key, "t")
                r = min(0.42 * line.length, 650.0 + 450.0 * self._hash(key, "r"))
                out.append((line.interpolate(t, normalized=True), r))
        return out

    @staticmethod
    def line_runs_x(line):
        c = list(line.coords)
        dx = sum(abs(b[0] - a[0]) for a, b in zip(c, c[1:]))
        dy = sum(abs(b[1] - a[1]) for a, b in zip(c, c[1:]))
        return dx > dy

    def tall_module(self, pid, style, centres, x, y, ux, uy, ln, h):
        """(stem, sz, flip) override for the module from (x, y) along (ux, uy) of length ln, or None."""
        if not centres:
            return None
        mx, my = self._south(pid, x + ux * ln / 2.0, y + uy * ln / 2.0)
        best = min(centres, key=lambda c: Point(mx, my).distance(c[0]))
        P, R = best
        d = Point(mx, my).distance(P)
        if style == "break":
            # a smooth skyline: a swell at each centre, a slight dip elsewhere
            swell = sum(math.exp(-(Point(mx, my).distance(c[0]) / c[1]) ** 2) for c in centres)
            m = 1.0 - 0.12 + (BREAK_PEAK + 0.12) * min(1.0, swell)
            return (None, h * m / 14.0, False)
        if d > R:
            return None
        key = self._key(pid)
        sup = any(key.startswith(sl) for sl in SUPER_LINES)
        # which way along the line the centre lies (in the south frame; the north line is its mirror)
        sx_, sy_ = self._south(pid, x, y)
        ex, ey = self._south(pid, x + ux * ln, y + uy * ln)
        toward_start = math.hypot(P.x - sx_, P.y - sy_) < math.hypot(P.x - ex, P.y - ey)
        if d < 0.5 * R:
            if sup:
                return ("SuperWall", 0.94 + 0.08 * self._hash(key, "sz", round(d / 250.0)), False)
            return ("BulkTall_A", 0.92 + 0.12 * self._hash(key, "sz", round(d / 250.0)), False)
        # shoulder: the stepped piece, its 12 m end (local x = 0) toward the centre
        return ("BulkTall_B", 1.0 if sup else 0.9 + 0.1 * self._hash(key, "szb"), not toward_start)

    def build_frames(self, cut):
        """standing frames ("pillars") along the hull sides: placed on the south lines, mirrored to the north."""
        for pid in sorted(self.wall_line):
            if self.wall_style[pid] != "hull" or not pid.endswith("_s"):
                continue
            key = self._key(pid)
            for p, q in self.pieces(self.wall_line[pid], cut):
                ln = math.hypot(q[0] - p[0], q[1] - p[1])
                if ln < 700.0:
                    continue
                ux, uy = (q[0] - p[0]) / ln, (q[1] - p[1]) / ln
                s0 = 350.0 + (FRAME_STEP * 0.6) * self._hash(key, "f0", round(p[0]), round(p[1]))
                s = s0
                k = 0
                while s < ln - 350.0:
                    x, y = p[0] + ux * s, p[1] + uy * s
                    k += 1
                    if self.dune_slot.distance(Point(x, y)) < 800.0 or self.mast_slot.distance(Point(x, y)) < 800.0:
                        s += FRAME_STEP
                        continue
                    var = "A" if self._hash(key, "fv", k, round(s)) < 0.55 else "B"
                    skip = self._hash(key, "fs", k, round(s)) < 0.18
                    if not skip:
                        for side in ("s", "n"):
                            fx, fy = (x, y) if side == "s" else (-x, y)
                            dx, dy = (ux, uy) if side == "s" else (-ux, uy)
                            a, b = self.facing((fx, fy), (fx + dx, fy + dy), (0.0, fy))      # +Y (the lean) inboard
                            yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
                            zz = min(self.z(fx + ox, fy + oy, self.Zpads) for ox, oy in ((0, 0), (90, 0), (-90, 0), (0, 90), (0, -90)))
                            jit = (self._hash(key, "fy", k) - 0.5) * 8.0
                            self.add("FrameTall_" + var, fx, fy, yaw + jit, z=zz, sz=0.85 + 0.25 * self._hash(key, "fz", k))
                            self.navbox(fx - dx * 90.0, fy - dy * 90.0, fx + dx * 90.0, fy + dy * 90.0, 95.0, zz - 500.0,
                                        zz + 2600.0)
                            self.frames.append((round(fx, 1), round(fy, 1), var))
                    s += FRAME_STEP * (0.85 + 0.3 * self._hash(key, "fd", k))

    def build_walls(self):
        cut = unary_union([o[0] for o in self.openings()])
        rng = random.Random("wr:walls")
        self.frames = []
        break_lines = unary_union([l for k, l in self.wall_line.items() if self.wall_style[k] == "break"])
        for pid, line in sorted(self.wall_line.items()):
            style = self.wall_style[pid]
            h = self.wall_height[pid]
            stems, auth, hy = WALL.get(style, WALL["bulkhead"])
            if style == "plating":
                self.build_plating(pid, line, cut)
                continue
            for p, q in self.pieces(line, cut):
                zlo, zhi = self.wall_z(p, q, self.Zpads)
                if style == "rim":
                    self.navbox(p[0], p[1], q[0], q[1], hy, -300.0, h * 100.0 + 2600.0)
                else:
                    self.navbox(p[0], p[1], q[0], q[1], hy, zlo - 500.0, zhi + 2600.0)
                self.runs.append((p[0], p[1], q[0], q[1], hy))
                if not stems:
                    continue
                mid = ((p[0] + q[0]) / 2.0, (p[1] + q[1]) / 2.0)
                if style == "rim":
                    # the deck edge plate hides the landscape step; not where a wall stands on that edge anyway
                    if self.real_walls.distance(Point(mid)) < 160.0:
                        continue
                    deck = Polygon(self.plateaus[pid[:-4]]["polygon"])
                    ln = math.hypot(q[0] - p[0], q[1] - p[1])
                    nx, ny = -(q[1] - p[1]) / ln * 200.0, (q[0] - p[0]) / ln * 200.0
                    low = (mid[0] - nx, mid[1] - ny) if deck.contains(Point(mid[0] + nx, mid[1] + ny)) else (mid[0] + nx, mid[1] + ny)
                    a, b = self.facing(p, q, (2 * mid[0] - low[0], 2 * mid[1] - low[1]))     # lip (-Y) on the low side
                    mods, yaw = self.modules(a, b)
                    for x, y, sx in mods:
                        self.add("DeckEdge", x, y, yaw, sx=sx, sy=1.0, sz=(h * 100.0 + 45.0) / 100.0, z=-45.0)
                    continue
                if style == "hull":
                    a, b = self.facing(p, q, (0.0, mid[1]))                       # frames inside, red anti-fouling out
                else:
                    a, b = (p, q) if rng.random() < 0.5 else (q, p)
                mods, yaw = self.modules(a, b)
                centres = self.tall_centres(pid, style)
                for k, (x, y, sx) in enumerate(mods):
                    s = rng.choice(stems)                       # drawn for every module: the old stems stay as they were
                    a_h = 4.6 if s == "Bulk_C" else (14.0 if style == "break" else auth)
                    ux, uy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
                    over = self.tall_module(pid, style, centres, x, y, ux, uy, MOD * sx, h)
                    if style == "hull" and break_lines.distance(Point(x + ux * MOD * sx / 2.0, y + uy * MOD * sx / 2.0)) < 1200.0:
                        # the hull side still stands to the upper decks where it meets a torn section face
                        dmid = break_lines.distance(Point(x + ux * MOD * sx / 2.0, y + uy * MOD * sx / 2.0))
                        over = ("HullTall", 1.0 if dmid < 650.0 else 0.72, False)
                    if over is None:
                        self.add(s, x, y, yaw, sx=sx, sz=h / a_h, z=zlo)
                        continue
                    stem, sz, flip = over
                    if stem is None:                              # a break face: same stem, its own height
                        self.add(s, x, y, yaw, sx=sx, sz=sz, z=zlo)
                    elif flip:                                    # pivot at the far end, turned round
                        self.add(stem, x + ux * MOD * sx, y + uy * MOD * sx, yaw + 180.0, sx=sx, sz=sz, z=zlo)
                    else:
                        self.add(stem, x, y, yaw, sx=sx, sz=sz, z=zlo)
        self.build_frames(cut)

    def build_plating(self, pid, line, cut):
        """The hangar side plating, cut by its two infantry doors. The run between the doors (the design's 26 m breach)
        is breach pieces that heavy tanks break; the short runs at the corners are static plating."""
        rng = random.Random("wr:" + pid)
        h = self.wall_height[pid]
        for p, q in self.pieces(line, cut):
            mid = ((p[0] + q[0]) / 2.0, (p[1] + q[1]) / 2.0)
            a, b = self.facing(p, q, (0.0, mid[1]))
            mods, yaw = self.modules(a, b)
            breach = math.hypot(q[0] - p[0], q[1] - p[1]) > 2000.0
            if not breach:
                zlo, zhi = self.wall_z(p, q, self.Zpads)
                self.navbox(p[0], p[1], q[0], q[1], WALL["hull"][2], zlo - 500.0, zhi + 2600.0)
                self.runs.append((p[0], p[1], q[0], q[1], WALL["hull"][2]))
                for x, y, sx in mods:
                    self.add(rng.choice(("Plating_A", "Plating_B")), x, y, yaw, sx=sx, sz=h / 4.0, z=zlo)
                continue
            # unscaled 5 m pieces (their wall line and nav depth are baked per Blueprint), centred; stubs at the ends
            ln = math.hypot(b[0] - a[0], b[1] - a[1])
            ux, uy = (b[0] - a[0]) / ln, (b[1] - a[1]) / ln
            n = int(ln // MOD)
            rest = (ln - n * MOD) / 2.0
            zlo, zhi = self.wall_z(p, q, self.Zpads)
            for k in range(n):
                x, y = a[0] + ux * (rest + k * MOD), a[1] + uy * (rest + k * MOD)
                self.actors.append({"bp": BREACH + "AB"[k % 2], "label": "%s_%02d" % (pid, k), "x": round(x, 1),
                                    "y": round(y, 1), "z": round(self.z(x, y, self.Zpads), 1), "yaw": round(yaw, 2),
                                    "folder": "Hangar"})
            s0, s1 = (a[0] + ux * rest, a[1] + uy * rest), (b[0] - ux * rest, b[1] - uy * rest)
            self.plating.append((s0[0], s0[1], s1[0], s1[1], PLATING_HY))
            if rest > 5.0:
                for e0, e1 in ((a, s0), (s1, b)):
                    self.navbox(e0[0], e0[1], e1[0], e1[1], WALL["hull"][2], zlo - 500.0, zhi + 2600.0)
                    self.runs.append((e0[0], e0[1], e1[0], e1[1], WALL["hull"][2]))
                    self.add("Plating_A", e0[0], e0[1], yaw, sx=rest / MOD, sz=h / 4.0, z=zlo)

    def build_ramp_sides(self):
        """Retaining plates along a ramp where it stands more than 60 cm off the floor beside it, and the stair flights
        of the infantry ramps (no collision: the treads are drawn, the landscape carries the units)."""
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
                    if r["tower"]:
                        continue
                    sx = step / MOD
                    if (d0 + d1) < 0.0:                         # the ramp runs below the floor: plate up to the floor
                        top = max(zo0, zo1)
                        base = min(zr0, zr1) - 60.0
                        self.add("DeckEdge", ex0, ey0, yaw, sx=sx, sy=2.0, sz=(top - base) / 100.0, z=base)
                    else:                                       # the ramp stands above the floor: plate follows its slope
                        hh = max(d0, d1) + 100.0
                        self.add("DeckEdge", ex0, ey0, yaw, sx=sx, sy=2.0, sz=hh / 100.0, z=zr0 - hh,
                                 pitch=math.degrees(math.atan(grade)))
            rise = abs(r["z1"] - r["z0"])
            if r["inf"] and rise > 50.0:
                lo_end, up = (r["a"], 1.0) if r["z1"] > r["z0"] else (r["b"], -1.0)
                self.add("Stair", lo_end[0], lo_end[1], yaw if up > 0 else yaw + 180.0, sx=ln / 100.0,
                         sy=(r["w"] / 2.0 - 20.0) / 110.0, sz=rise / 100.0, z=min(r["z0"], r["z1"]) + 4.0, collision=False)
            for end, want in ((r["a"], r["z0"]), (r["b"], r["z1"])):     # each end must meet the floor it joins
                ux2, uy2 = (ux, uy) if end is r["b"] else (-ux, -uy)
                got = self.z(end[0] + ux2 * 150.0, end[1] + uy2 * 150.0, self.Zpads)
                if abs(got - want) > 60.0 and not r["tower"]:
                    self.warnings.append("ramp %s end (%.0f, %.0f): floor %.0f, ramp %.0f" % (r["id"], end[0], end[1], got, want))

    # ---- set pieces, water, dune --------------------------------------------------------------------------------
    ROCK_MESH = {"jetty": None, "anchor": "Anchor", "plate": "BeltPlate", "pistons": "Pistons", "rib": "Rib",
                 "peeled": "Peeled", "uptake": "Uptake", "sec_turret": "SecTurret", "sec_turret_fallen": "SecTurretFallen",
                 "tower": "Tower", "funnel": "Funnel", "floatplane": "Floatplane", "rudder": "Rudder", "screw": "Screw"}

    def build_set_pieces(self):
        rng = random.Random("wr:set")
        for rid, r in self.regions.items():
            look = r.get("look", "")
            if r["kind"] != "rock" or look == "dune":
                continue
            if rid in DROPPED_PLATES:                # declutter (2026-12-12): every other armour-belt plate on the sand
                continue
            p = Polygon(r["polygon"])
            base = self.z(p.centroid.x, p.centroid.y, self.Zpads)
            self.areas.append(p)
            self.fill_boxes(p, base - 300.0, base + 2600.0, exact=True)
            if look == "jetty":                                        # timber jetty on stilts, 6 m segments
                mrr = p.minimum_rotated_rectangle
                c = list(mrr.exterior.coords)
                e = max(((c[i], c[i + 1]) for i in range(4)), key=lambda s: math.hypot(s[1][0] - s[0][0], s[1][1] - s[0][1]))
                (x0, y0), (x1, y1) = e
                ln = math.hypot(x1 - x0, y1 - y0)
                ux, uy = (x1 - x0) / ln, (y1 - y0) / ln
                cx, cy = mrr.centroid.x, mrr.centroid.y
                n = max(1, int(round(ln / 600.0)))
                for k in range(n):
                    t = -ln / 2.0 + k * ln / n
                    self.add("JettySeg", cx + ux * t, cy + uy * t, math.degrees(math.atan2(uy, ux)), sx=ln / n / 600.0, z=0.0)
                continue
            mesh = self.ROCK_MESH.get(look)
            if mesh is None:
                self.warnings.append("rock region %s (%s): no mesh" % (rid, look))
                continue
            if look in ("sec_turret", "screw", "uptake", "rib"):
                self.fit(mesh, p, z=base, across_max=1.3, yaw_add=rng.choice((0.0, 180.0)) if look == "rib" else 0.0)
            elif look == "tower":
                self.fit(mesh, p, z=base, sz=1.0)
                tx, ty = p.centroid.x, p.centroid.y
                self.add("Searchlight", tx + 300.0, ty + 600.0, 40.0, z=base + 1250.0, collision=False)
            elif look == "rudder":
                self.fit(mesh, p, z=base - 60.0, across_max=1.4)
            else:
                self.fit(mesh, p, z=base)
        # the anchor bank: blocked but for the dune path and the tower decks
        dune_block = self.dune.difference(self.dune_slot).difference(self.tower1.buffer(5.0))
        self.areas.append(dune_block)
        self.fill_boxes(dune_block, -300.0, 2000.0, exact=True)
        tx, ty = TOWER_C
        self.add("Scaffold", tx, ty, 0.0, z=0.0, collision=False)
        # water: the scour pool (the fallen mast is the only way over) and the drowned-hold pool
        for rid, (p, wz) in self.water.items():
            block = p.buffer(40.0)
            if rid == "stern_pool":
                block = block.difference(self.mast_slot)
            self.areas.append(block)
            self.fill_boxes(block, -700.0, 900.0, exact=True)
            x0, y0, x1, y1 = p.bounds
            self.add("WaterSheet", (x0 + x1) / 2.0, (y0 + y1) / 2.0, 0.0, sx=(x1 - x0 + 200.0) / 1000.0,
                     sy=(y1 - y0 + 200.0) / 1000.0, z=wz, collision=False)
        for k in range(5):                    # the fallen mainmast beside the walk line on the sand bar, sunk in the brine
            x = -5200.0 + k * 2600.0
            self.add("Mast" if k == 2 else "MastTube", x, MAST_Y + 190.0, 90.0 + rng.uniform(-1.5, 1.5), z=-45.0,
                     collision=False)

    # ---- gameplay -----------------------------------------------------------------------------------------------
    def build_gameplay(self):
        rng = random.Random("wr:nodes")
        for f in self.spec["features"]:
            if f["kind"] != "resource":
                continue
            st = stem(f["id"])
            north = f["id"].endswith("_n")
            x0, y0 = f["at"]
            for i, ((dx, dy), kind, bp) in enumerate(NODES[st]):
                x, y = x0 + (-dx if north else dx), y0 + dy
                yaw = rng.uniform(0, 360)
                self.nodes.append(dict(label="%s_%d" % (f["id"], i), bp=RES + kind + "/" + bp, x=x, y=y,
                                       z=round(self.z(x, y), 1), yaw=round(yaw, 1), kind=kind, field=f["id"]))
        for f in self.spec["features"]:
            if f["kind"] == "capture":
                bp, yaw = CAPTURES[f["id"]]
                x, y = f["at"]
                self.captures.append(dict(label=f["id"], bp=bp, x=x, y=y, z=round(self.z(x, y), 1), yaw=yaw))
            if f["kind"] == "poi" and f.get("pickups"):
                for k, pk in enumerate(f["pickups"]):
                    x, y = pk["at"]
                    self.pickups.append(dict(label="%s_%d" % (pk["asset"].replace("Ger_WeaponPickup_", ""), k),
                                             bp=PICKUPS + pk["asset"], x=x, y=y, z=round(self.z(x, y), 1), yaw=0.0))

    # ---- dressing -----------------------------------------------------------------------------------------------
    def free(self, x, y, r):
        pt = Point(x, y)
        if any(a.distance(pt) < r for a in self.areas):
            return False
        if self.wall_lines.distance(pt) < r + 80.0:
            return False
        for o in self.openings():
            if o[1].distance(pt) < r:
                return False
        for n in self.nodes:
            if math.hypot(n["x"] - x, n["y"] - y) < r + 700.0:
                return False
        for c in self.captures:
            if math.hypot(c["x"] - x, c["y"] - y) < r + 900.0:
                return False
        return True

    def level(self, x, y, r=250.0):
        zs = [self.z(x + dx, y + dy) for dx, dy in ((0, 0), (r, r), (r, -r), (-r, r), (-r, -r))]
        return max(zs) - min(zs) < 6.0, zs[0]

    def build_dress(self):
        rng = random.Random("wr:dress")
        n0 = len(self.inst)
        hull = self.hull
        lanes = unary_union([Polygon(r["polygon"]) for r in self.spec["regions"] if r.get("look") in ("break_w", "break_e")])
        holds = unary_union([Polygon(r["polygon"]) for r in self.spec["regions"] if r.get("look", "").startswith("hold")])
        decks = unary_union([p for p, z in self.deck.values() if abs(z - 240.0) < 1.0])
        # deck plating on the hull floor and the deck terraces: 5 m tiles in connected patches (a low noise over the
        # floor: plating survives in sheets with drifted sand between), teak on the terraces
        patch = fbm(31, 3200.0, 2)

        def at(field, x, y):
            c, r = self.vpx(x, y)
            return field[int(min(V - 1, max(0, r))), int(min(V - 1, max(0, c)))]
        for gx in np.arange(-HALF + 250.0, HALF, 500.0):
            for gy in np.arange(-HALF + 250.0, HALF, 500.0):
                pt = Point(gx, gy)
                if not hull.contains(pt) or lanes.contains(pt):
                    continue
                if any(a.distance(pt) < 360.0 for a in self.areas) or self.wall_lines.distance(pt) < 120.0:
                    continue
                if any(o[1].contains(pt) for o in self.openings() if o[3] != "all"):
                    continue
                flat, z = self.level(gx, gy)
                if not flat:
                    continue
                on_deck = decks.contains(pt)
                cut = 0.3 if on_deck else (0.72 if holds.contains(pt) else 0.6)
                if at(patch, gx, gy) < cut or rng.random() < 0.06:
                    continue
                if on_deck and rng.random() < 0.7:
                    self.add("Teak", gx, gy, rng.choice((0.0, 180.0)), z=z + 1.0, collision=False)
                else:
                    self.add(rng.choice(("DeckPlate_A", "DeckPlate_A", "DeckPlate_B", "DeckPlate_C")), gx, gy,
                             rng.choice((0.0, 90.0, 180.0, 270.0)), z=z + 1.0, collision=False)
        # debris belts, break lanes, holds, craters: scatter (no collision)
        for r in self.spec["regions"]:
            look = r.get("look", "")
            spacing = {"break_w": 1300.0, "break_e": 1300.0, "blast": 700.0, "shells": 450.0,
                       "chains": 500.0, "crater": 1700.0, "crater_salt": 800.0, "crater_torpedo": 800.0}.get(look)
            if look.startswith("hold"):
                spacing = 1600.0
            if spacing is None:
                continue
            p = Polygon(r["polygon"])
            x0, y0, x1, y1 = p.bounds
            for gx in np.arange(x0 + spacing / 2, x1, spacing):
                for gy in np.arange(y0 + spacing / 2, y1, spacing):
                    x, y = gx + rng.uniform(-0.4, 0.4) * spacing, gy + rng.uniform(-0.4, 0.4) * spacing
                    if not p.contains(Point(x, y)) or not self.free(x, y, 200.0):
                        continue
                    if look == "shells":                              # fallen 38 cm shells
                        self.add("GunBarrel", x, y, rng.uniform(0, 360), sx=0.14, sy=0.55, sz=0.55, dz=-10.0, collision=False)
                    elif look == "chains":
                        self.add("ChainSeg", x, y, rng.uniform(0, 360), dz=-3.0, collision=False)
                    else:
                        self.add(rng.choice(("Debris_A", "Debris_B", "Debris_C")), x, y, rng.uniform(0, 360),
                                 sx=rng.uniform(0.8, 1.4), sy=rng.uniform(0.8, 1.4), dz=-4.0, collision=False)
        # the belt's scrap: a few fans spilling out of the hull (wr_outside, declutter 2026-12-12), not an even scatter
        O.debris_fans(self, self.add)
        # anchor chains along the wire paths
        for p in self.spec["paths"]:
            if p["kind"] != "wire":
                continue
            line = LineString(p["points"])
            s = 0.0
            while s < line.length - 300.0:
                a, b = line.interpolate(s), line.interpolate(s + 300.0)
                self.add("ChainSeg", a.x, a.y, math.degrees(math.atan2(b.y - a.y, b.x - a.x)), dz=-4.0, collision=False)
                s += 300.0
        # landmarks
        for f in self.spec["features"]:
            if f["kind"] != "landmark":
                continue
            x, y = f["at"]
            st = stem(f["id"])
            sg = -1.0 if f["id"].endswith("_n") else 1.0
            if st == "boats":
                for k, (dx, dy) in enumerate(((0, 0), (900, 600), (-700, 900))):
                    self.add("Boat", x + sg * dx, y + dy, rng.uniform(0, 360), z=self.z(x + sg * dx, y + dy), collision=False)
            elif st == "racks":
                for k in range(4):
                    self.add("DryRack", x + sg * (k % 2) * 450.0, y + k * 500.0, 90.0 + rng.uniform(-8, 8), collision=False)
            elif st == "buoys":
                for k in range(3):
                    by = -9500.0 - k * 1400.0
                    self.add("Buoy", x + rng.uniform(-150, 150), by, rng.uniform(0, 360), collision=False)
                    self.add("ChainSeg", x, by + 300.0, 90.0, dz=-3.0, collision=False)
            elif st == "oilfan":
                pass                                                # painted (build_layers)
        # the fishing villages and the salvagers' camps are Blueprint POIs now (wr_outside: sanded ruins, water tower,
        # tent, stores); the kit adds one salvaged 38 cm barrel beside each camp and a net rack by each village jetty
        for r in self.spec["regions"]:
            look = r.get("look", "")
            if look not in ("village", "camp"):
                continue
            p = Polygon(r["polygon"])
            cx, cy = p.centroid.x, p.centroid.y
            sg = -1.0 if cx > 0 else 1.0
            if look == "village":
                self.add("DryRack", cx + sg * 1500.0, cy + 900.0, 90.0 + rng.uniform(-6, 6), collision=False)
            else:
                self.add("GunBarrel", cx + sg * 1500.0, cy - 1200.0, 88.0, sx=0.8, sy=0.8, sz=0.8, dz=-12.0, collision=False)
        # whale skeleton (walkable: no collision)
        for rid, r in self.regions.items():
            if r.get("look") == "whale":
                self.fit("WhaleBones", Polygon(r["polygon"]), collision=False, sz=1.0)
        # nothing within START_CLEAR of a start: the AI builds out that far
        starts = [self.at("hq_s"), self.at("hq_n")]
        keep = self.inst[:n0]
        for e in self.inst[n0:]:
            if min(math.hypot(e["x"] - sx, e["y"] - sy) for sx, sy in starts) < START_CLEAR:
                self.counts[e["mesh"].rsplit("_WRK_", 1)[1]] -= 1
                continue
            keep.append(e)
        self.inst = keep

    # ---- layers -------------------------------------------------------------------------------------------------
    def build_layers(self):
        n1, n2, n3 = fbm(21, 2600.0), fbm(22, 900.0, 2), fbm(23, 5200.0)
        W = {k: np.zeros(SHAPE) for k in LAYERS}
        # the dry sea floor: cracked mud with pale salt-pebble pans, sand and gravel (Leitungsbruch's open-ground mix:
        # in this material Sand alone is a dark red sand)
        W["Weedy"] += 0.28 + 0.3 * (n1 - 0.5)
        W["ScorchSandyStone"] += 0.2 + 0.35 * smoothstep(0.45, 0.75, n3)
        W["Sand"] += 0.24 + 0.2 * (n2 - 0.5)
        W["DesertGravel"] += 0.2 + 0.2 * (0.5 - n1)

        edge = fbm(41, 1800.0, 3)

        def lay(mask, weights, soft=1.5):
            if soft >= 2.0:          # open-ground regions: wide, noise-broken edges (no drawn shapes on the sand)
                m = ndimage.gaussian_filter(mask.astype(float), soft * 2.5)
                m = np.clip((m - 0.5 + 0.5 * (edge - 0.5)) * 2.0 + 0.5, 0.0, 1.0)
            else:
                m = ndimage.gaussian_filter(mask.astype(float), soft)
            for k in LAYERS:
                W[k] *= (1.0 - m)
            for k, v in weights.items():
                W[k] += m * v

        looks = {
            "salt": {"ScorchSandyStone": 0.7 + 0.2 * (n2 - 0.5), "Sand": 0.3},
            "mud": {"DesertRockDark": 0.55 + 0.2 * (n1 - 0.5), "Weedy": 0.25, "Sand": 0.2},
            "dune": {"Sand": 0.55, "ScorchSandyStone": 0.25, "Weedy": 0.2},
            "shelf": {"DesertGravel": 0.6, "Sand": 0.3, "ScorchSandyStone": 0.1},
            "belt": {"DesertGravel": 0.45, "DesertRockDark": 0.3, "Sand": 0.25},
            "break_w": {"DesertGravel": 0.4, "DesertRockDark": 0.35, "Sand": 0.25},
            "break_e": {"DesertGravel": 0.4, "DesertRockDark": 0.35, "Sand": 0.25},
            "village": {"DesertGravel": 0.45, "Weedy": 0.25 + 0.2 * (n2 - 0.5), "Sand": 0.3},
            "camp": {"DesertGravel": 0.55, "DesertRockDark": 0.25, "ScorchConcrete": 0.2},
            "whale": {"ScorchSandyStone": 0.6, "Sand": 0.4},
            "crater": {"DesertRockDark": 0.45, "ScorchSandyStone": 0.35, "Sand": 0.2},
            "brine": {"DesertRockDark": 0.7, "ScorchSandyStone": 0.3},
        }
        def wlay(w, weights):
            w = np.clip(w, 0.0, 1.0)
            for k in LAYERS:
                W[k] *= (1.0 - w)
            for k, v in weights.items():
                W[k] += w * v

        hull_mask = self.mask(self.hull)
        # open ground (2026-12-12): no region shapes on the sand any more (the salt / mud quarters, the yards and the
        # belt read as rectangles, discs and an oval from the camera). Salt pans and dark mud flats follow two broad
        # noises, the belt is a scrap-dark band that fades with the distance from the hull.
        outside = 1.0 - ndimage.gaussian_filter(hull_mask.astype(float), 4.0)
        pans, flats = fbm(141, 5200.0, 3), fbm(142, 4300.0, 3)
        wlay(smoothstep(0.58, 0.74, pans) * outside * 0.9, {"ScorchSandyStone": 0.7 + 0.2 * (n2 - 0.5), "Sand": 0.3})
        wlay(smoothstep(0.62, 0.78, flats) * outside * 0.8, {"Weedy": 0.5, "DesertRockDark": 0.3 + 0.2 * (n1 - 0.5), "Sand": 0.2})
        hd = ndimage.distance_transform_edt(~hull_mask) * QUAD_CM
        wlay((1.0 - smoothstep(600.0, 3800.0, hd + 1400.0 * (edge - 0.5))) * outside * 0.75,
             {"DesertGravel": 0.45, "DesertRockDark": 0.3, "Sand": 0.25})
        for r in self.spec["regions"]:
            look = r.get("look", "")
            if look in looks and r["kind"] != "water" and look not in ("salt", "mud", "shelf", "belt", "village", "camp",
                                                                                  "break_w", "break_e"):
                lay(self.mask(Polygon(r["polygon"])), looks[look], 2.0 if look != "dune" else 3.0)
        # inside the hull: rusted steel deck under drifted sand, darker in the holds, soot amidships
        lay(hull_mask, {"ScorchConcrete": 0.5 + 0.2 * (n2 - 0.5), "ScorchSandyStone": 0.25, "Sand": 0.12 + 0.2 * (n1 - 0.5),
                        "DesertRockDark": 0.08}, 1.0)
        for r in self.spec["regions"]:
            look = r.get("look", "")
            p = Polygon(r["polygon"])
            if look.startswith("deck_hi") or look == "gallery":
                lay(self.mask(p), {"ScorchConcrete": 0.72, "Sand": 0.18, "DesertRockDark": 0.1}, 1.0)
            elif look.startswith("hold"):
                lay(self.mask(p), {"DesertRockDark": 0.3, "ScorchConcrete": 0.4, "ScorchSandyStone": 0.3}, 1.5)
            elif look in ("deck_burnt", "blast"):
                lay(self.mask(p), {"DesertRockDark": 0.75 + 0.15 * (n2 - 0.5), "ScorchConcrete": 0.25}, 1.5)
            elif look in ("crater_salt", "crater_torpedo", "chains", "shells"):
                lay(self.mask(p), looks["crater"], 2.0)
            elif look in ("scaffold1", "scaffold2"):
                lay(self.mask(p), {"DesertGravel": 0.7, "Sand": 0.3}, 1.0)
        for rid, (p, _wz) in self.water.items():
            lay(self.mask(p.buffer(300.0)), looks["brine"], 2.0)
        # the tracks: wr_outside paints the graded beds under the two-track splines; the starts get trampled gravel in
        # broken patches (no disc)
        for f in self.spec["features"]:
            if f["kind"] == "player_start":
                d = np.hypot(self.X - f["at"][0], self.Y - f["at"][1])
                wlay((1.0 - smoothstep(1800.0, 6500.0, d + 2600.0 * (edge - 0.5))) * smoothstep(0.35, 0.6, n2 + 0.3 * (n1 - 0.5)) * 0.8,
                     {"DesertGravel": 0.55, "ScorchConcrete": 0.2, "Sand": 0.25})
            if f["kind"] == "landmark" and stem(f["id"]) == "oilfan":
                x, y = f["at"]
                sg = 1.0 if f["id"].endswith("_s") else -1.0
                fan = Polygon([(x + sg * 400, y - 500), (x - sg * 1700, y - 2200), (x - sg * 2400, y + 300),
                               (x - sg * 1300, y + 1900), (x + sg * 300, y + 600)])
                lay(self.mask(fan), {"DesertRockDark": 0.95, "ScorchConcrete": 0.05}, 2.5)
        for n in self.nodes:
            if n["kind"] == "Radixite":
                lay(np.hypot(self.X - n["x"], self.Y - n["y"]) < 450.0, {"Weedy": 0.55, "DesertRockDark": 0.45}, 2.5)
        O.paint(self, W)
        # rust stains at the wall feet
        img = Image.new("L", (V, V), 0)
        dr = ImageDraw.Draw(img)
        for x0, y0, x1, y1, hy in self.runs + self.plating:
            dr.line([self.vpx(x0, y0), self.vpx(x1, y1)], fill=1, width=3)
        foot = np.clip(ndimage.gaussian_filter((np.asarray(img) > 0).astype(float), 2.0) * 2.0, 0.0, 0.6)
        for k in LAYERS:
            W[k] *= (1.0 - foot)
        W["DesertRockDark"] += foot * 0.65
        W["ScorchConcrete"] += foot * 0.35
        tot = sum(np.clip(W[k], 0.0, None) for k in LAYERS) + 1e-6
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
    def check(self):
        C = 25.0
        N = int(2 * HALF / C)

        def px(x, y):
            return ((y + HALF) / C, (HALF - x) / C)

        def raster(runs, areas):
            img = Image.new("L", (N, N), 0)
            dr = ImageDraw.Draw(img)
            for x0, y0, x1, y1, hy in runs:
                ln = math.hypot(x1 - x0, y1 - y0) or 1.0
                nx, ny = -(y1 - y0) / ln * hy, (x1 - x0) / ln * hy
                dr.polygon([px(x0 + nx, y0 + ny), px(x1 + nx, y1 + ny), px(x1 - nx, y1 - ny), px(x0 - nx, y0 - ny)], fill=1)
            for poly in areas:
                for part in parts(poly):
                    dr.polygon([px(x, y) for x, y in part.exterior.coords], fill=1)
                    for hole in part.interiors:
                        dr.polygon([px(x, y) for x, y in hole.coords], fill=0)
            return np.asarray(img) > 0

        base = raster(self.runs, self.areas)
        plate = raster(self.plating, [])
        lim = math.tan(math.radians(44.0)) * QUAD_CM
        ex = np.abs(self.Z[1:, :] - self.Z[:-1, :]) > lim
        ey = np.abs(self.Z[:, 1:] - self.Z[:, :-1]) > lim
        steep = ex[:, 1:] | ex[:, :-1] | ey[1:, :] | ey[:-1, :]
        qi = np.clip(((SIZE / 2.0 - (HALF - (np.arange(N) + 0.5) * C)) / QUAD_CM).astype(int), 0, V - 2)
        qj = np.clip((((-HALF + (np.arange(N) + 0.5) * C) + SIZE / 2.0) / QUAD_CM).astype(int), 0, V - 2)
        base |= steep[np.ix_(qi, qj)]
        base[0, :] = base[-1, :] = base[:, 0] = base[:, -1] = True
        blocked = base | plate
        dist = ndimage.distance_transform_edt(~blocked) * C
        dist_breach = ndimage.distance_transform_edt(~base) * C          # heavy tanks break the plating

        def cell(x, y):
            return int(min(N - 1, max(0, (HALF - x) / C))), int(min(N - 1, max(0, (y + HALF) / C)))

        starts = [("hq_s", self.at("hq_s")), ("hq_n", self.at("hq_n"))]
        reach = {}
        for sname, hq in starts:
            for name, rad in CLASSES:
                lab, _ = ndimage.label(dist > rad)
                reach[(sname, name)] = lab == lab[cell(*hq)]
                if lab[cell(*hq)] == 0:
                    self.issues.append("%s stands on blocked ground for %s" % (sname, name))
            lab, _ = ndimage.label(dist_breach > dict(CLASSES)["heavy"])
            reach[(sname, "heavy_breach")] = lab == lab[cell(*hq)]

        def near(key, x, y, r):
            rr, cc = cell(x, y)
            k = int(r / C)
            return bool(reach[key][max(0, rr - k):rr + k + 1, max(0, cc - k):cc + k + 1].any())

        want_targets, want_rooms, want_shares = parse_routes()
        lines, ok = [], True
        lines.append("target | from | infantry light medium heavy | design | ")
        for tid, want in want_targets.items():
            f = self.features[tid]
            x, y = f["at"]
            rad = 900.0 if f["kind"] == "resource" else 400.0
            for sname, _ in starts:
                got = "".join("1" if near((sname, n), x, y, rad) else "0" for n, _ in CLASSES)
                exp = "".join("1" if want[(sname, MD_CLASS[n])] else "0" for n, _ in CLASSES)
                flag = "ok" if got == exp else "DIFFERS"
                ok &= got == exp
                lines.append("%-16s %s | %s | %s %s" % (tid, sname, got, exp, flag))
        lines.append("rooms from hq_s | infantry light medium heavy | design")
        for label, ((x, y), want) in want_rooms.items():
            got = "".join("1" if near(("hq_s", n), x, y, 250.0) else "0" for n, _ in CLASSES)
            exp = "".join("1" if w else "0" for w in want)
            flag = "ok" if got == exp else "DIFFERS"
            ok &= got == exp
            lines.append("%-22s | %s | %s %s" % (label, got, exp, flag))
        for n in self.nodes:                      # every node of a field reachable by the classes its field is
            want = want_targets.get(n["field"])
            for sname, _ in starts:
                got = "".join("1" if near((sname, c), n["x"], n["y"], 700.0) else "0" for c, _ in CLASSES)
                exp = "".join("1" if want[(sname, MD_CLASS[c])] else "0" for c, _ in CLASSES) if want else "1111"
                if got != exp:
                    ok = False
                    lines.append("node %-22s %s | %s | %s DIFFERS" % (n["label"], sname, got, exp))
        lines.append("resource nodes: %d checked from both starts" % len(self.nodes))
        # the salvage tower: each pickup and a deck 1 corner away from the stair corridor, men only
        tprobes = [("pickup " + pk["label"], pk["x"], pk["y"], 150.0) for pk in self.pickups]
        tprobes.append(("deck 1 corner", T1[1] - 150.0, T1[3] - 150.0, 60.0))
        tprobes.append(("deck 2 corner", T2[0] + 120.0, T2[2] + 120.0, 60.0))
        for label, x, y, r in tprobes:
            for sname, _ in starts:
                got = "".join("1" if near((sname, n), x, y, r) else "0" for n, _ in CLASSES)
                flag = "ok" if got == "1000" else "DIFFERS"
                ok &= got == "1000"
                lines.append("tower %-24s %s | %s | 1000 %s" % (label, sname, got, flag))
        bad_open = 0
        for f in self.spec["features"]:           # every narrow opening: the classes it lets through
            if f["kind"] not in ("gate", "ramp", "pass") or f["width"] > MED_MAX:
                continue
            exp = "1000" if f["width"] <= INF_MAX else "1110"
            for pt in self.gap_points(f):
                if self.dune.buffer(-50.0).contains(pt) and f["kind"] == "pass":
                    pass
                got = "".join("1" if (dist[cell(pt.x, pt.y)] > rad) else "0" for _, rad in CLASSES)
                if got != exp:
                    bad_open += 1
                    ok = False
                    lines.append("opening %-16s | %s | %s DIFFERS (gap at %.0f, %.0f)" % (f["id"], got, exp, pt.x, pt.y))
        lines.append("narrow openings that let the wrong classes through: %d" % bad_open)
        # share of the hull floor each class reaches from HQ 1 (routes.md: inf 100, small 47, medium 47, heavy 41)
        hi_ = Image.new("L", (N, N), 0)
        ImageDraw.Draw(hi_).polygon([px(x, y) for x, y in self.hull.exterior.coords], fill=1)
        inside = np.asarray(hi_) > 0
        floor = (reach[("hq_s", "infantry")] & inside).sum()
        for name, _ in CLASSES:
            share = 100.0 * (reach[("hq_s", name)] & inside).sum() / max(1, floor)
            want = want_shares.get(name)
            flag = ""
            if want is not None:
                flag = "design %.0f%% %s" % (want, "ok" if abs(share - want) <= 8.0 else "DIFFERS")
                ok &= abs(share - want) <= 8.0
            lines.append("hull floor reached by %-8s %5.1f%%  %s" % (name, share, flag))
        hb = 100.0 * (reach[("hq_s", "heavy_breach")] & inside).sum() / max(1, floor)
        lines.append("hull floor reached by heavy once it breaks the plating: %5.1f%%" % hb)
        # lanes: HQ 1 to HQ 2 when the keel line (x = 0) may only be crossed inside one band of y (wrack_checks LANES)
        lanes = [("west break", GW.Y_BF, GW.Y_MF), ("east break", GW.Y_MA, getattr(GW, "Y_SK", GW.Y_SF)),
                 ("through the hangar", -GW.Y_HG, GW.Y_HG), ("round the bow", -306, GW.Y_TIP + 2),
                 ("round the stern", GW.Y_END - 2, 306)]
        r_axis = cell(0.0, 0.0)[0]
        lines.append("lane | built infantry light medium heavy | design")
        for lane, y0, y1 in lanes:
            got = ""
            for name, rad in CLASSES:
                free = dist > rad
                c0, c1 = sorted((cell(0.0, y0 * 100.0)[1], cell(0.0, y1 * 100.0)[1]))
                wall = np.ones(N, dtype=bool)
                wall[c0:c1 + 1] = False
                free[r_axis - 2:r_axis + 3, wall] = False
                lab, _ = ndimage.label(free)
                a, b = lab[cell(*self.at("hq_s"))], lab[cell(*self.at("hq_n"))]
                got += "1" if a and a == b else "0"
            want = want_shares.get("lanes", {}).get(lane)
            exp = "".join("0" if v == "-" else "1" for v in want) if want else "?"
            flag = "ok" if got == exp else "DIFFERS"
            ok &= got == exp
            lines.append("%-20s | %s | %s %s" % (lane, got, exp, flag))
        # route lengths (1 m grid) for infantry and heavy, against routes.md
        lines.append("route (m) | built infantry / heavy | hq_s, hq_n")
        route = {}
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
            if cname == "heavy":                 # heavy tanks breaking the plating: routes.md "breached" table
                fb = (dist_breach > rad)[::4, ::4]
                rows, cols, wts = [], [], []
                for di, dj, w in ((0, 1, 1.0), (1, 0, 1.0), (1, 1, math.sqrt(2.0)), (1, -1, math.sqrt(2.0))):
                    a = idx[max(0, -di):n - max(0, di), max(0, -dj):n - max(0, dj)]
                    b = idx[max(0, di):n - max(0, -di), max(0, dj):n - max(0, -dj)]
                    okm = fb.reshape(-1)[a.reshape(-1)] & fb.reshape(-1)[b.reshape(-1)]
                    rows.append(a.reshape(-1)[okm])
                    cols.append(b.reshape(-1)[okm])
                    wts.append(np.full(int(okm.sum()), w))
                gb = coo_matrix((np.concatenate(wts), (np.concatenate(rows), np.concatenate(cols))), shape=(n * n, n * n)).tocsr()
                db = dijkstra(gb, directed=False, indices=[node(*self.at("hq_s"))])
                sup = float(db[0][node(*self.at("supply_point"))])
                hq2 = float(db[0][node(*self.at("hq_n"))])
                flag = "ok" if sup <= 214.0 * 1.15 and hq2 <= 430.0 * 1.15 else "DIFFERS"
                ok &= flag == "ok"
                lines.append("heavy, plating broken: hq_s -> supply %.0f m (design 214), hq_s -> hq_n %.0f m (design 430) %s"
                             % (sup, hq2, flag))
            for tid in want_targets:
                route[(tid, cname)] = [float(d[k][node(*self.at(tid))]) for k in range(2)]
            route[("HQ to HQ", cname)] = [float(d[0][node(*self.at("hq_n"))])] * 2
        for tid in list(want_targets) + ["HQ to HQ"]:
            inf, hv = route[(tid, "infantry")], route[(tid, "heavy")]
            lines.append("%-16s | %4.0f / %4.0f | %4.0f / %4.0f" % (tid, inf[0], hv[0], inf[1], hv[1]))
        self.route = route
        # the nav boxes themselves (not the polygons they stand for) must leave the narrow passages open
        from shapely import affinity
        for name, slot in (("dune path", self.dune_slot), ("mast", self.mast_slot)):
            core = slot.buffer(-15.0, join_style=2)
            hit = 0
            for cx, cy, hx, hy, yaw, z0, z1 in self.navboxes:
                if abs(cx - slot.centroid.x) > 9000.0 + hx + hy or abs(cy - slot.centroid.y) > 2000.0 + hx + hy:
                    continue
                rect = affinity.rotate(box(cx - hx, cy - hy, cx + hx, cy + hy), yaw, origin=(cx, cy))
                if rect.intersection(core).area > 1.0:
                    hit += 1
            ok &= hit == 0
            lines.append("nav boxes inside the %s slot: %d %s" % (name, hit, "ok" if hit == 0 else "DIFFERS"))
        lines.append("warnings: %s" % (self.warnings or "none"))
        lines.append("issues: %s" % (self.issues or "none"))
        ok &= not self.issues
        lines.append("RESULT %s" % ("PASS" if ok else "FAIL"))
        os.makedirs(OUT, exist_ok=True)
        with open(os.path.join(OUT, "check.txt"), "w") as handle:
            handle.write("\n".join(lines) + "\n")
        print("\n".join(lines))
        self.reach, self.blocked = reach, blocked
        return ok

    # ---- output -------------------------------------------------------------------------------------------------
    @staticmethod
    def to_grid(a):
        return np.ascontiguousarray(a[::-1, :].T)

    def write(self):
        os.makedirs(OUT, exist_ok=True)
        files = {"height": os.path.join(OUT, "WR_height.raw").replace("\\", "/"), "layers": {}}
        heights = np.clip(np.round(32768.0 + self.to_grid(self.Z) * 128.0 / 100.0), 0, 65535).astype("<u2")
        heights.tofile(files["height"])
        for name in LAYERS:
            path = os.path.join(OUT, "WR_layer_%s.raw" % name).replace("\\", "/")
            self.to_grid(self.W[name]).tofile(path)
            files["layers"][name] = path
        regions = [{"id": r["id"], "kind": r["kind"], "label": r.get("label", ""), "points": r["polygon"]}
                   for r in self.spec["regions"]]
        features = []
        for f in self.spec["features"]:
            pts = [f["at"]] if "at" in f else (f.get("points") or f.get("ends"))
            features.append({"id": f["id"], "kind": f["kind"], "label": f.get("label", ""),
                             "points": [[float(a), float(b)] for a, b in pts]})
        hq = dict(next(f for f in features if f["id"] == "hq_s"))
        hq["id"] = "hq"                                        # wismut's step_fit_level_actors wants a feature "hq"
        features.append(hq)
        paths = [{"id": p["id"], "kind": p["kind"], "width": p.get("width"), "points": p["points"]} for p in self.spec["paths"]]
        layout = {
            "map": MAP_PATH, "spec": SPEC_FILE.replace("\\", "/"),
            "landscape": {"components_x": COMPONENTS, "components_y": COMPONENTS, "quads_per_component": QUADS,
                          "quad_cm": QUAD_CM, "verts_x": V, "verts_y": V, "size_x": SIZE, "size_y": SIZE,
                          "corner": [-SIZE / 2.0, -SIZE / 2.0]},
            "bounds": {"xmin": -HALF, "xmax": HALF, "ymin": -HALF, "ymax": HALF},
            "z_range": [float(self.Z.min()), float(self.Z.max())],
            "starts": {"south": list(self.at("hq_s")), "north": list(self.at("hq_n"))},
            "nodes": self.nodes, "captures": self.captures, "pickups": self.pickups,
            "tower": {"center": list(TOWER_C), "deck1_z": 400.0, "deck2_z": 800.0},
            "layers": LAYERS, "files": files, "regions": regions, "features": features, "paths": paths,
        }
        # what the real navmeshes must show (wr_nav_probe.py): routes.md's reach per start and class, the rooms from
        # HQ 1, the tower, and the classes each narrow opening lets through
        want_targets, want_rooms, _sh = parse_routes()
        probes = []
        for tid, want in want_targets.items():
            f = self.features[tid]
            probes.append({"name": tid, "at": list(f["at"]), "tol": 900.0 if f["kind"] == "resource" else 400.0,
                           "want": {st: "".join("1" if want[(st, MD_CLASS[n])] else "0" for n, _ in CLASSES)
                                    for st in ("hq_s", "hq_n")}})
        for pr in probes:
            if self.features[pr["name"]]["kind"] == "capture":
                pr["tol"] = 1000.0                        # the capture pit or crane keeps units off its middle
        caps = [(c["x"], c["y"]) for c in self.captures]
        for label, ((x, y), want) in want_rooms.items():
            near_cap = any(math.hypot(x - cx, y - cy) < 600.0 for cx, cy in caps)
            probes.append({"name": "room " + label, "at": [x, y], "tol": 1000.0 if near_cap else 300.0,
                           "want": {"hq_s": "".join("1" if w else "0" for w in want)}})
        for pk in self.pickups:
            probes.append({"name": "pickup " + pk["label"], "at": [pk["x"], pk["y"]], "tol": 200.0,
                           "want": {"hq_s": "1000", "hq_n": "1000"}})
        for n in self.nodes:
            want = want_targets.get(n["field"])
            probes.append({"name": "node " + n["label"], "at": [n["x"], n["y"]], "tol": 800.0,
                           "want": {st: "".join("1" if want[(st, MD_CLASS[c])] else "0" for c, _ in CLASSES)
                                    for st in ("hq_s", "hq_n")}})
        gaps = []
        for f in self.spec["features"]:
            if f["kind"] in ("gate", "ramp", "pass") and f["width"] <= MED_MAX:
                for pt in self.gap_points(f):
                    gaps.append({"id": f["id"], "at": [round(pt.x, 1), round(pt.y, 1)],
                                 "want": "1000" if f["width"] <= INF_MAX else "1110"})
        layout["probes"] = probes + self.extra_probes
        layout["gaps"] = gaps
        layout["walls"] = [{"id": k, "style": self.wall_style[k], "points": [list(c) for c in v.coords]}
                           for k, v in self.wall_line.items()]
        with open(os.path.join(OUT, "WR_layout.json"), "w") as handle:
            json.dump(layout, handle, indent=1)
        with open(os.path.join(OUT, "WR_dress.json"), "w") as handle:
            json.dump({"inst": self.inst, "navboxes": self.navboxes, "actors": self.actors, "props": self.props,
                       "splines": self.splines, "decals": self.decals}, handle)
        self.preview()
        print("instances %d in %d meshes; nav boxes %d; breach pieces %d; resource nodes %d" % (
            len(self.inst), len(self.counts), len(self.navboxes), len(self.actors), len(self.nodes)))
        print("  " + ", ".join("%s %d" % (k, v) for k, v in sorted(self.counts.items())))
        inside = (np.abs(self.X) < HALF) & (np.abs(self.Y) < HALF)
        for name in LAYERS:
            print("layer %-17s mean %.3f (inside)" % (name, self.W[name][inside].mean() / 255.0))
        print("z range %.0f .. %.0f cm; wrote %s" % (self.Z.min(), self.Z.max(), OUT))

    def preview(self):
        colours = {"Sand": (196, 170, 128), "DesertGravel": (150, 136, 112), "DesertRockDark": (88, 74, 64),
                   "ScorchSandyStone": (214, 200, 172), "Weedy": (120, 128, 84), "ScorchConcrete": (128, 120, 112)}
        rgb = np.zeros(SHAPE + (3,))
        for k in LAYERS:
            rgb += (self.W[k].astype(float) / 255.0)[:, :, None] * np.array(colours[k])[None, None, :]
        rgb *= (1.0 + np.clip(self.Z / 1600.0, -0.3, 0.45))[:, :, None]
        img = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).resize((V * 2, V * 2), Image.BILINEAR)
        dr = ImageDraw.Draw(img)

        def px(x, y):
            return ((y + SIZE / 2.0) / QUAD_CM * 2.0, (SIZE / 2.0 - x) / QUAD_CM * 2.0)

        for x0, y0, x1, y1, hy in self.runs:
            dr.line([px(x0, y0), px(x1, y1)], fill=(40, 36, 34), width=max(2, int(hy / 25)))
        for x0, y0, x1, y1, hy in self.plating:
            dr.line([px(x0, y0), px(x1, y1)], fill=(220, 120, 40), width=5)
        for poly in self.areas:
            for part in parts(poly):
                dr.polygon([px(x, y) for x, y in part.exterior.coords], fill=(70, 64, 60))
        for n in self.nodes:
            x, y = px(n["x"], n["y"])
            col = (60, 220, 90) if n["kind"] == "Radixite" else (240, 190, 60)
            dr.ellipse([x - 7, y - 7, x + 7, y + 7], outline=col, width=3)
        for c in self.captures + self.pickups:
            x, y = px(c["x"], c["y"])
            dr.ellipse([x - 10, y - 10, x + 10, y + 10], outline=(255, 220, 40), width=3)
        for f in self.spec["features"]:
            if f["kind"] == "player_start":
                x, y = px(*f["at"])
                dr.ellipse([x - 14, y - 14, x + 14, y + 14], outline=(60, 120, 255), width=4)
        dr.rectangle([px(HALF, -HALF), px(-HALF, HALF)], outline=(255, 255, 255), width=2)
        img.save(os.path.join(OUT, "preview.png"))
        if hasattr(self, "reach"):
            N = self.blocked.shape[0]
            rgb = np.zeros((N, N, 3), dtype=np.uint8) + 235
            rgb[self.reach[("hq_s", "infantry")]] = (90, 110, 150)
            rgb[self.reach[("hq_s", "medium")]] = (190, 170, 90)
            rgb[self.reach[("hq_s", "heavy")]] = (200, 110, 70)
            rgb[self.blocked] = (25, 22, 20)
            Image.fromarray(rgb).resize((N // 2, N // 2)).save(os.path.join(OUT, "preview_reach.png"))


def main():
    g = Gen()
    g.build_heights()
    g.build_walls()
    g.build_ramp_sides()
    g.build_set_pieces()
    g.build_gameplay()
    O.build(g)
    for w in O.validate(g):
        g.warnings.append("outside: " + w)
    g.build_dress()
    g.build_layers()
    ok = g.check()
    g.write()
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
