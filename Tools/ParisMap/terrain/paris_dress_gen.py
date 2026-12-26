"""City dressing of Coop_Paris: blocks of ruins, streets, trees, marks, cover, resources and the ruined belt outside.

    python Source/Tools/ParisMap/terrain/paris_dress_gen.py

Runs paris_terrain_gen.Gen, places everything on it, levels the ground under the ruins, then writes the terrain files again
and Saved/Paris/terrain/gen_r3/Coop_Paris_dress.json (read by paris_dress_place.py in the editor).
Blocks and plots use the Haussmann kit (pieces "H_..."), hard blocks and a few low heaps still the Berlin ruin kit.
"""
import json
import math
import os

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

import paris_roads_gen
import paris_terrain_gen as tg
from paris_terrain_gen import SHAPE, fbm, noise, smoothstep, soft

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
DECALS = "/Game/RTS_Survival/Materials/Decals/"
TRACK_DECALS = "/Game/RTS_Survival/Materials/ground/Landscape/Berlin/Decals/"
RUBBLE_DECALS = ENV + "Berlin/RubbleDecals/"
# half length of the footprint along local X and Y; a facade's street face is its local +X
KIT = {"E1_CornerTower": (928, 1078), "E2_Courtyard": (1322, 930), "E4_StubRing_A": (475, 528), "E4_StubRing_B": (475, 528),
       "E5_Shell1St_A": (528, 630), "E5_Shell1St_B": (529, 628), "E6_HeapFin_A": (476, 530), "E6_HeapFin_B": (477, 530),
       "E7_HalfHouse_A": (331, 425), "E7_HalfHouse_B": (324, 425), "B5_CornerL": (422, 431), "B1_Facade1St_A": (205, 350),
       "B1_Facade1St_B": (215, 350), "B2_Facade2St_A": (245, 650), "B2_Facade2St_B": (233, 650), "B3_Facade4St": (250, 650),
       "B4_Firewall": (236, 650), "B6_Stub_A": (245, 500), "B6_Stub_B": (205, 500), "B7_WallCore": (640, 800), "B8_DebrisBed": (570, 450),
       "E3_CoreRow": (740, 1500)}
FOOT = {"E7_HalfHouse_A": "HalfHouse_A", "E7_HalfHouse_B": "HalfHouse_B", "E5_Shell1St_A": "Shell_A", "E5_Shell1St_B": "Shell_B",
        "E4_StubRing_A": "StubHeap", "E4_StubRing_B": "StubHeap", "E1_CornerTower": "CornerTenement", "E2_Courtyard": "Courtyard",
        "B5_CornerL": "CornerL"}
HAUS = ENV + "Paris/Haussmann/"
STREET = ENV + "Paris/Streets/BP_Paris_"
with open(os.path.join(tg.ROOT, "Saved", "Paris", "haussmann", "kit_table.json"), "r", encoding="utf-8-sig") as _handle:
    HAUS_PIECES = {"H_" + p["name"]: p for p in json.load(_handle)["pieces"]}
KIT.update({k: (max(abs(p["footprint_cm"]["min"][0]), p["footprint_cm"]["max"][0]), max(abs(p["footprint_cm"]["min"][1]), p["footprint_cm"]["max"][1]))
            for k, p in HAUS_PIECES.items()})
FRONTS = ["H_F1_FacadeWhole16", "H_F2_Facade12", "H_F3_Facade20", "H_F4_Facade8", "H_F5_FacadeLow12", "H_F6_Gateway16", "H_F7_Stub8", "H_F8_Stub14",
          "H_B1_BurnedShell", "H_B2_CollapsedBlock"]
LOW = ["H_F5_FacadeLow12", "H_F7_Stub8", "H_F8_Stub14", "H_B3_ShellLow", "H_B3_ShellLow", "H_F4_Facade8"]
CRATERS = ["CraterDirt/MI_Decal_Crater_Dirt_%02d" % i for i in range(1, 7)]
TRACKS = ["MI_Decal_Dirt_Tracks_%02d_BerlinFilm" % i for i in (1, 2, 3)]
DIRT = ["DirtTracks/MI_Decal_Dirt_%02d" % i for i in (1, 2, 3, 4)]
CRACKS = ["Concrete/MI_RTS_Decal_Crack%d" % i for i in (1, 3, 4, 5, 6)]      # never Crack2 (owner)
COVERS = ["Covers/ManholeCover/MI_RTS_Decal_Round_Manhole_Cover_%s_1K" % n for n in ("ui5idbzcw", "ujbmedgn", "ukfoedrcw")]
SPILLS = ["MI_BerlinRubbleDecal_00_BrickSpillFan", "MI_BerlinRubbleDecal_02_MasonryStrip", "MI_BerlinRubbleDecal_03_CornerPile",
          "MI_BerlinRubbleDecal_04_PlasterDust", "MI_BerlinRubbleDecal_07_SlateShards", "MI_BerlinRubbleDecal_08_CharredTimber",
          "MI_BerlinRubbleDecal_09_AshSoot", "MI_BerlinRubbleDecal_14_SandstoneBlocks"]
STREET_SPILLS = ["MI_BerlinRubbleDecal_12_PavingSlabs", "MI_BerlinRubbleDecal_13_SteelScrap",
                 "MI_BerlinRubbleDecal_10_GlassShards", "MI_BerlinRubbleDecal_09_AshSoot"]
STATION_LAMPS = ((-14670.0, 6670.0), (-14680.0, 9330.0))                     # two lamps of the catacombs station: 2.5 m stay free
AVENUES = ("champs", "stgermain", "kleber")
AVENUE_FRONTS = {"H_F1_FacadeWhole16": 1.0, "H_F2_Facade12": 1.0, "H_F3_Facade20": 1.1, "H_F4_Facade8": 0.6, "H_B1_BurnedShell": 0.6,
                 "H_F6_Gateway16": 0.5, "H_F5_FacadeLow12": 0.4, "H_F8_Stub14": 0.3}
ROUND6, ROUND7, ROUND8 = tg.ROUND6, tg.ROUND7, tg.ROUND8
ROUND5 = os.environ.get("PARIS_ROUND", "") in ("5", "6", "7", "8")           # the closed city; without it the generator still makes the saved round 4
SECOND_FRONTS = {"H_F1_FacadeWhole16": 0.9, "H_F1B_FacadeWhole16": 1.0, "H_F2_Facade12": 0.9, "H_F2B_Facade12": 1.0, "H_F2C_Facade12": 1.0, "H_F3_Facade20": 1.0,
                 "H_F3B_Facade20": 1.1, "H_F3C_Facade20": 1.1, "H_F4_Facade8": 0.7, "H_B1_BurnedShell": 0.5, "H_F5_FacadeLow12": 0.4, "H_F6_Gateway16": 0.5, "H_F8_Stub14": 0.3}
SIDE_FRONTS = {k: v for k, v in SECOND_FRONTS.items() if HAUS_PIECES.get(k, {"height_cm": 1e9})["height_cm"] <= 1450}    # north-south roads: tall fronts would hide units
HEAP_HEIGHT = {"L": 330.0, "S": 220.0, "c": 220.0}               # heaps of the kit, by the last letter of their name; estimated, not measured yet
SLUDGE_END = 36400.0                                         # y where the Seine kit's sludge sheets stop, worked out from their pivots
SAME = 4000.0                                               # no identical model closer than this
WALLS = ENV + "Berlin/RuinKit/Cover/BP_BerlinCover_"
CATA = ENV + "Paris/Catacombs/BP_ParisCata_"
COVER_SET = [STREET + "PavingBarricade", WALLS + "06_Breastwork", CATA + "Sandbags", WALLS + "01_WallRun", STREET + "PavingBarricade_Short",
             WALLS + "02_CornerL", CATA + "Sandbags", WALLS + "04_ToppledSlab"]
CAR_WRECKS = ["Cabriolet", "Compact", "Coupe", "Limousine", "Master", "PanelVan", "Sedan", "Truck"]
RES = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/"
FILM_LOW = [(10100, -2800), (15300, -4300)]                 # film cameras pass here: nothing over 25 m


class Dress:
    def __init__(self):
        self.rng = np.random.default_rng(1945)
        self.track_rng = np.random.default_rng(1871)
        self.g = tg.Gen()
        self.g.build_heights()
        self.ruins, self.actors, self.decals, self.feet, self.backdrop = [], [], [], [], []
        self.fronts, self.kerbs, self.exit_stones, self.street_count, self.courts = [], [], [], {}, []
        self.obelisk, self.yard_items = None, []
        self.fills, self.pockets = [], []
        self.strips, self.slabs, self.rail_wreck, self.gate = [], [], None, None
        self.level = []                                     # (x, y, half x, half y, yaw): ground flattened under it
        self.used = np.zeros(SHAPE, dtype=bool)
        self.ruin_mask = np.zeros(SHAPE, dtype=bool)
        self.build_keepout()

    # ---- grid helpers -------------------------------------------------------------------------------------------
    def rc(self, x, y):
        return (min(max(int(round((tg.SIZE_X / 2.0 - x) / 100.0)), 0), tg.VX - 1),
                min(max(int(round((y + tg.SIZE_Y / 2.0) / 100.0)), 0), tg.VY - 1))

    def cells(self, x, y, hx, hy, yaw, grow=0.0):
        """Slices of the box round a turned rectangle and the mask inside it."""
        reach = math.hypot(hx + grow, hy + grow) + 100.0
        r0, c0 = self.rc(x + reach, y - reach)
        r1, c1 = self.rc(x - reach, y + reach)
        sl = (slice(r0, r1 + 1), slice(c0, c1 + 1))
        dx, dy = self.g.X[sl] - x, self.g.Y[sl] - y
        ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        return sl, (np.abs(dx * ca + dy * sa) <= hx + grow) & (np.abs(-dx * sa + dy * ca) <= hy + grow)

    def free(self, x, y, hx, hy, yaw, grow=60.0, keep=None):
        sl, m = self.cells(x, y, hx, hy, yaw, grow)
        block = self.used[sl] | (self.keep if keep is None else keep)[sl]
        return bool(m.any()) and not (block & m).any()

    def take(self, x, y, hx, hy, yaw, ruin=True):
        sl, m = self.cells(x, y, hx, hy, yaw)
        self.used[sl] |= m
        if ruin:
            self.ruin_mask[sl] |= m

    def choice(self, items):
        return items[int(self.rng.integers(0, len(items)))]

    def build_keepout(self):
        g, spec = self.g, self.g.spec
        point = lambda fid: g.feature(fid).points[0]
        keep = g.road_out < 130.0
        keep |= g.river_dist < 4300.0
        base = np.zeros(SHAPE, dtype=bool)
        for fid, r in (("hq_1", 5200), ("hq_2", 5200), ("hq_soviet", 5200), ("crown_tower", 2300), ("crown_arc", 2300), ("crown_invalides", 2300)):
            base |= g.dist_point(point(fid)) < r
        for f in spec.features:
            kind = f.raw.get("paris")
            if kind == "nest":
                base |= g.dist_point(f.points[0]) < 1700.0
            elif kind == "garrison":
                base |= g.dist_point(f.points[0]) < 900.0
            elif kind == "radixite":
                base |= g.dist_point(f.points[0]) < 2500.0
            elif kind == "metal":
                base |= g.dist_point(f.points[0]) < 1900.0
            elif kind == "artery":
                base |= g.dist_line(f.raw["spine"]) < 420.0
        base |= g.dist_line(g.feature("wreck_deck").raw["spine"]) < 1100.0
        base |= g.dist_point(point("heart")) < 2600.0
        big = np.zeros(SHAPE, dtype=bool)
        for rid in ("ecole", "chaillot_w", "inv_dome", "inv_wall_w", "inv_wall_e", "arc_mass", "orsay", "palais", "leg_1", "leg_2", "leg_3", "leg_4"):
            big |= g.masks[rid]
        base |= soft(big, 5) > 0.02
        for r in spec.regions:
            if r.raw.get("look") == "crater":
                base |= g.dist_point(r.raw["blob"]["at"]) < r.raw["blob"]["r"] * 1.1
        base |= g.look("cobble")
        for pts, half in tg.LANES.values():
            base |= g.dist_line(pts) < half + 60.0
        for x, y in self.package_points():                   # what the other packages place keeps its room
            base |= g.dist_point((x, y)) < 520.0
        self.no_go = base
        self.keep = keep | base
        self.play = g.inside
        edge = np.minimum(spec.xmax - np.abs(g.X), spec.ymax - np.abs(g.Y))
        self.keep |= (edge < 250.0) & (edge > -900.0)       # the boundary walls stay free

    @staticmethod
    def package_points(skip=()):
        root, out = os.path.join(tg.ROOT, "Saved", "Paris"), []
        for name in os.listdir(root):
            path = os.path.join(root, name, "placement.json")
            if name != "terrain" and name not in skip and os.path.exists(path):
                with open(path, "r", encoding="utf-8-sig") as handle:
                    out += [(a["at"][0], a["at"][1]) for a in json.load(handle).get("actors", [])]
        return out

    # ---- ruins --------------------------------------------------------------------------------------------------
    def ruin(self, piece, x, y, yaw, kind="block", foot=True, level=True, sink=0.0):
        shade, warm = float(self.rng.uniform(0.92, 1.18)), float(self.rng.uniform(0.0, 0.045))    # pale Paris limestone
        self.ruins.append({"piece": piece, "x": round(x, 1), "y": round(y, 1), "yaw": round(yaw % 360.0, 1), "kind": kind, "sink": sink,
                           "tint": [round(shade + warm, 3), round(shade + 0.4 * warm, 3), round(shade - warm, 3)],
                           "soot": round(float(self.rng.uniform(0.45, 1.25)), 2)})
        hx, hy = KIT[piece]
        self.take(x, y, hx, hy, yaw)
        if level:
            self.level.append((x, y, hx, hy, yaw))
        if foot and piece in HAUS_PIECES:
            self.feet.append(["SM_ParisFoot_" + piece[2:], round(x, 1), round(y, 1), round(yaw % 360.0, 1), 1.0, int(self.rng.integers(0, 4))])
        elif foot and piece in FOOT:
            self.feet.append(["SM_BerlinFoot_" + FOOT[piece], round(x, 1), round(y, 1), round(yaw % 360.0, 1), 1.0, int(self.rng.integers(0, 4))])

    def same_near(self, piece, x, y, gap=SAME):
        """The nearest identical model is closer than gap."""
        return any(e["piece"] == piece and math.hypot(e["x"] - x, e["y"] - y) < gap for e in self.ruins)

    def other(self, names, x, y, weights=None, gap=SAME):
        """A random model of names that has no twin within gap; None if all of them have one."""
        left = [k for k, n in enumerate(names) if not self.same_near(n, x, y, gap)]
        if not left:
            return None
        w = np.array([1.0 if weights is None else weights[k] for k in left], float)
        return names[left[int(self.rng.choice(len(left), p=w / w.sum()))]]

    def avenues(self):
        """Street walls first: long fronts on both sides of the three avenues, broken by an 11 m gap every 40-50 m."""
        rng, made = self.rng, 0
        names, weights = list(AVENUE_FRONTS), list(AVENUE_FRONTS.values())
        park = soft(self.g.masks["champ_de_mars"], 4) > 0.05            # the Champ de Mars stays open ground
        for p in [q for q in self.g.spec.paths if q.id in AVENUES]:
            line = resample(p.pts, 100.0)
            for side in (-1.0, 1.0):
                k, run, limit = 0, 0.0, float(rng.uniform(4000, 5000))
                while k < len(line) - 5:
                    if run > limit:
                        k, run, limit = k + 11, 0.0, float(rng.uniform(4000, 5000))
                        continue
                    done = False
                    for i in np.argsort(-np.array(weights) * rng.random(len(names))):
                        hx, hy = KIT[names[i]]
                        mid = k + int(round(hy / 100.0))
                        if mid >= len(line):
                            continue
                        at, t = line[mid]
                        n = np.array([-t[1], t[0]]) * side
                        q, yaw = at + n * (p.width / 2.0 + 230.0 + hx), math.degrees(math.atan2(-n[1], -n[0]))
                        if not self.play[self.rc(*q)] or park[self.rc(*q)] or self.same_near(names[i], q[0], q[1]) or not self.free(q[0], q[1], hx, hy, yaw, -35.0):
                            continue
                        self.ruin(names[i], q[0], q[1], yaw, "avenue")
                        self.fronts.append((q - n * hx, -n, t, yaw, hy, HAUS_PIECES[names[i]]["ruin_grade"]))
                        k, run, done, made = mid + int(hy / 100.0) + 1, run + 2.0 * hy, True, made + 1
                        break
                    if not done:
                        k, run = k + 2, max(run - 200.0, 0.0)
        return made

    def fronts_along(self, ids, table, twin, kind):
        """More fronts along the given roads where there is room, an 11 m gap after every 55 m."""
        rng, made = self.rng, 0
        names, weights = list(table), np.array(list(table.values()))
        park = soft(self.g.masks["champ_de_mars"], 4) > 0.05
        for p in [q for q in self.g.spec.paths if q.id in ids]:
            line = resample(p.pts, 100.0)
            for side in (-1.0, 1.0):
                k, run = 0, 0.0
                while k < len(line) - 5:
                    if run > 5500.0:
                        k, run = k + 11, 0.0
                        continue
                    done = False
                    for i in np.argsort(-weights * rng.random(len(names))):
                        hx, hy = KIT[names[i]]
                        mid = k + int(round(hy / 100.0))
                        if mid >= len(line):
                            continue
                        at, t = line[mid]
                        n = np.array([-t[1], t[0]]) * side
                        q, yaw = at + n * (p.width / 2.0 + 230.0 + hx), math.degrees(math.atan2(-n[1], -n[0]))
                        if not self.play[self.rc(*q)] or park[self.rc(*q)] or self.same_near(names[i], q[0], q[1], twin) or not self.free(q[0], q[1], hx, hy, yaw, -35.0):
                            continue
                        self.ruin(names[i], q[0], q[1], yaw, kind)
                        self.fronts.append((q - n * hx, -n, t, yaw, hy, HAUS_PIECES[names[i]]["ruin_grade"]))
                        k, run, done, made = mid + int(hy / 100.0) + 1, run + 2.0 * hy, True, made + 1
                        break
                    if not done:
                        k, run = k + 2, max(run - 200.0, 0.0)
        return made

    def backs(self, only=None):
        """What stands behind a front: a party wall that props it up and the wall of the court. Instanced, without damage."""
        walls = courts = 0
        for e in only or [e for e in self.ruins if e["kind"] in ("avenue", "front")]:
            height = HAUS_PIECES[e["piece"]]["height_cm"]
            if height < 1000:
                continue
            hx, hy = KIT[e["piece"]]
            f = np.array([math.cos(math.radians(e["yaw"])), math.sin(math.radians(e["yaw"]))])
            u, c = np.array([-f[1], f[0]]), np.array([e["x"], e["y"]])
            wall = "H_P1_PartyWall" if height > 1500 else "H_P2_PartyWallLow"
            if height > 1500 and any(o["piece"] == wall and math.hypot(o["x"] - c[0], o["y"] - c[1]) < 2600.0 for o in self.ruins):
                wall = "H_P2_PartyWallLow"                                       # no two of the same tall gable side by side
            a, b = KIT[wall]
            self.courts.append((c - f * (hx + 850.0), 850.0, hy + 100.0, e["yaw"]))
            for sg in self.rng.permutation([-1.0, 1.0]):
                q = c + u * sg * (hy - a) - f * (hx + b + 10.0)
                if self.free(q[0], q[1], a, b, e["yaw"], -40.0):
                    self.ruin(wall, q[0], q[1], e["yaw"] + float(self.rng.choice([90.0, -90.0])), "back")
                    walls += 1
                    break
            q = c - f * (hx + 1610.0)
            for piece in ("H_Y1_CourtBack", "H_F5_FacadeLow12"):
                if not self.same_near(piece, q[0], q[1], 1500.0) and self.free(q[0], q[1], *KIT[piece], e["yaw"] + 180.0, -20.0):
                    self.ruin(piece, q[0], q[1], e["yaw"] + 180.0, "back")
                    courts += 1
                    break
        return walls, courts

    def city_blocks(self):
        """Round 5: closed streets on the quays and side streets too, and something behind every front."""
        return (self.fronts_along(("champs", "stgermain", "kleber", "quay_n", "quay_s"), SECOND_FRONTS, 3000.0, "front"),
                self.fronts_along(("motte", "arc_south", "inv_north", "bir"), SIDE_FRONTS, 3000.0, "front"), self.backs())

    def rims(self):
        """Tall things round the three bases, 55-70 m out: whole fronts that look at the yard, a lamp row and one wreck.
        Inside only flat remains without collision, so building stays free."""
        rng = self.rng
        ring = lambda c, a, r: c + r * np.array([math.cos(math.radians(a)), math.sin(math.radians(a))])
        for fid in ("hq_1", "hq_2", "hq_soviet"):
            c, fronts = np.array(self.g.feature(fid).points[0], float), 0
            for a in rng.permutation(np.arange(0.0, 360.0, 7.5)):
                piece = ("H_F1_FacadeWhole16", "H_F3_Facade20", "H_F2_Facade12")[fronts % 3]
                q = ring(c, a, float(rng.uniform(5900, 6800)))
                if fronts < 3 and self.play[self.rc(*q)] and not self.same_near(piece, q[0], q[1], 3000.0) \
                        and all(math.hypot(e["x"] - q[0], e["y"] - q[1]) > 2600 for e in self.ruins if e["kind"] == "rim") and self.free(q[0], q[1], *KIT[piece], a + 180.0, 60.0):
                    self.ruin(piece, q[0], q[1], a + 180.0, "rim")
                    fronts += 1
            lamps, start = 0, float(rng.uniform(0, 360))
            for a in np.arange(start, start + 360.0, 13.0):
                if lamps < 7 and self.street("LampCluster" if lamps % 3 else "LampCluster_Fallen", ring(c, a, 5450.0), a + 180.0):
                    lamps += 1
            for a in rng.permutation(np.arange(0.0, 360.0, 15.0)):
                if self.street("CarVan", ring(c, a, 5700.0), a + 70.0, 160.0):
                    break
            for k in range(16):
                q = ring(c, float(rng.uniform(0, 360)), 4600.0 * math.sqrt(float(rng.uniform(0.02, 1))))
                if k % 4 == 0:
                    self.decal(CRACKS, q[0], q[1], float(rng.uniform(600, 1000)), kind="crack")
                else:
                    self.decal(["MI_BerlinRubbleDecal_09_AshSoot"] if k % 4 == 1 else ["MI_BerlinRubbleDecal_13_SteelScrap", "MI_BerlinRubbleDecal_07_SlateShards"],
                               q[0], q[1], float(rng.uniform(600, 1500)), kind="spill", root=RUBBLE_DECALS)
        return sum(e["kind"] == "rim" for e in self.ruins)

    # ---- cover where the fights are -----------------------------------------------------------------------------
    def put_cover(self, bp, x, y, yaw, reach=230):
        self.actors.append({"bp": bp, "x": round(float(x), 1), "y": round(float(y), 1), "yaw": round(yaw % 360.0, 1), "scale": 1.0, "kind": "Cover"})
        self.take(x, y, reach, reach, yaw, ruin=False)

    def strongpoints(self):
        """6-8 pieces round each crown, 14-28 m out, 8 m or more between two; 4-5 beside the lane at each bridge end."""
        g, rng, report = self.g, self.rng, {}
        big = np.zeros(SHAPE, dtype=bool)
        for rid in ("inv_dome", "inv_wall_w", "inv_wall_e", "arc_mass", "leg_1", "leg_2", "leg_3", "leg_4"):
            big |= g.masks[rid]
        big = soft(big, 3) > 0.02
        packages = self.package_points(("mission",))
        spine = g.dist_line(g.feature("wreck_deck").raw["spine"])
        arc_lane = np.minimum(g.dist_line([(14000.0, -400.0), (14000.0, 4000.0)]), g.dist_line([(16500.0, 2500.0), (11500.0, 2500.0)]))

        lanes = np.minimum.reduce([g.dist_line(pts) - half for pts, half in tg.LANES.values()])

        def fits(x, y, lane=430.0):
            at = self.rc(x, y)
            return lanes[at] > 250.0 and not big[at] and not self.used[at] and g.river_dist[at] > 3950.0 and spine[at] > 1050.0 and arc_lane[at] > 520.0 and g.road_axis[at] > lane \
                and all(math.hypot(x - a, y - b) > 420.0 for a, b in packages) and all(math.hypot(x - a, y - b) > 480.0 for a, b in STATION_LAMPS)
        turn = 0
        for fid in ("crown_tower", "crown_arc", "crown_invalides"):
            c, spots, best = g.feature(fid).points[0], [], []
            for a in np.arange(0.0, 360.0, 6.0):
                for r in (1650.0, 1900.0, 2150.0, 2400.0, 2700.0):
                    x, y = c[0] + r * math.cos(math.radians(a)), c[1] + r * math.sin(math.radians(a))
                    if fits(x, y):
                        spots.append((x, y, a))
            for _ in range(400):                                          # the fullest ring out of many random ones
                pick = []
                for k in rng.permutation(len(spots)):
                    if len(pick) < 8 and all(math.hypot(spots[k][0] - q[0], spots[k][1] - q[1]) > 1350.0 for q in pick):
                        pick.append(spots[k])
                best = pick if len(pick) > len(best) else best
                if len(best) == 8:
                    break
            for x, y, a in best:
                self.put_cover(COVER_SET[turn % len(COVER_SET)], x, y, a + float(rng.uniform(-14, 14)))
                turn += 1
            report[fid] = len(best)
        ends = {"bir_n": ((1700.0, -19300.0), 7.0, 500.0), "bir_s": ((-9400.0, -20650.0), 187.0, 500.0), "conc_n": ((4650.0, 25420.0), 5.0, 350.0),
                "conc_s": ((-4930.0, 24580.0), 185.0, 350.0), "wreck_n": ((5450.0, -3800.0), 7.0, 700.0), "wreck_s": ((-4350.0, -4950.0), 187.0, 700.0)}
        for name, (c, yaw, half) in ends.items():
            u = np.array([math.cos(math.radians(yaw)), math.sin(math.radians(yaw))])
            v, made = np.array([-u[1], u[0]]), []
            for along in (250.0, 700.0, 1150.0, 1600.0, 2100.0, 2600.0, 3100.0):
                for side in (1.0, -1.0):
                    for off in (330.0, 700.0, 1150.0):
                        q = c + u * along + v * side * (half + off)
                        if len(made) < 5 and fits(*q, lane=380.0) and all(np.hypot(*(q - m)) > 1050.0 for m in made) and self.play[self.rc(*q)]:
                            self.put_cover(COVER_SET[turn % len(COVER_SET)], q[0], q[1], yaw + float(rng.uniform(-12, 12)))
                            made.append(q)
                            turn += 1
            report[name] = len(made)
        for x, y in ((-11457.0, 5080.0), (-11160.0, 10920.0)):              # the 3 m bays of the wings: shut for vehicles, squads walk round it
            self.put_cover(STREET + "PavingBarricade_Short", x, y, 90.0)
        return report

    def home_cover(self, want=10):
        """Player 2's home third had half the cover of Player 1's."""
        g, rng, made = self.g, self.rng, 0
        for _ in range(4000):
            if made >= want:
                break
            x, y = float(rng.uniform(4900, 21500)), float(rng.uniform(11900, 34000))
            if 1400.0 > g.at(g.road_out, x, y) > 180.0 and self.free(x, y, 280, 280, 0.0, 60.0) and self.clear_of((x, y), "Cover", 1900.0):
                self.put_cover(COVER_SET[made % len(COVER_SET)], x, y, float(rng.uniform(0, 360)))
                made += 1
        return made

    def heap(self, x, y, big, yaw=None):
        """A collapsed building: natural cover actor of the kit."""
        yaw = float(self.rng.uniform(0, 360)) if yaw is None else yaw
        scale = round(float(self.rng.uniform(0.9, 1.35)), 2)
        name = "L" if big else "Zinc" if self.rng.random() < 0.3 else "S"
        self.actors.append({"bp": HAUS + "Cover/BP_ParisHeap_" + name, "x": round(x, 1), "y": round(y, 1),
                            "yaw": round(yaw, 1), "scale": scale, "kind": "Heaps", "tint": int(self.rng.integers(0, 4))})
        half = (640, 715) if big else (440, 475)
        self.take(x, y, half[0] * scale * 0.85, half[1] * scale * 0.85, yaw)

    def decal(self, mats, x, y, size, yaw=None, kind="mark", root=DECALS):
        self.decals.append({"mat": root + self.choice(mats), "kind": kind, "x": round(x, 1), "y": round(y, 1), "size": round(size),
                            "yaw": round(float(self.rng.uniform(0, 360)) if yaw is None else yaw, 1)})

    def polygons(self, look):
        return [(r.id, np.asarray(r.raw["polygon"], float)) for r in self.g.spec.regions if r.raw.get("look") == look and "polygon" in r.raw]

    def edges(self, poly):
        """Edges of a block with their outward yaw: (start, unit direction, length, yaw, outward normal)."""
        centre, out = poly.mean(axis=0), []
        for i in range(len(poly)):
            a, b = poly[i], poly[(i + 1) % len(poly)]
            d = b - a
            length = float(np.hypot(*d))
            if length < 700.0:
                continue
            u = d / length
            n = np.array([u[1], -u[0]])
            if np.dot((a + b) / 2.0 - centre, n) < 0:
                n = -n
            out.append((a, u, length, math.degrees(math.atan2(n[1], n[0])), n))
        return out

    def block(self, poly, wreckage):
        """A Paris block: walls along the streets, party walls behind them, rubble in the court. wreckage 0..1."""
        rng = self.rng
        placed = 0
        # one corner house at most: it shows +X and -Y to its two streets
        edges = self.edges(poly)
        for i in np.argsort(rng.random(len(poly)))[:3]:
            c = poly[i]
            near = sorted(edges, key=lambda e: min(np.hypot(*(e[0] - c)), np.hypot(*(e[0] + e[1] * e[2] - c))))[:2]
            if len(near) < 2:
                continue
            cross = near[0][4][0] * near[1][4][1] - near[0][4][1] * near[1][4][0]
            first, second = near if cross < 0 else near[::-1]           # -Y of the piece faces the second street
            piece = "H_C1_CornerDome" if placed == 0 and rng.random() > 0.45 + wreckage else "H_C2_CornerLow"
            at = c - first[4] * (KIT[piece][0] + 30.0) - second[4] * (KIT[piece][1] + 30.0)
            if not self.same_near(piece, at[0], at[1]) and self.free(at[0], at[1], *KIT[piece], first[3], 10.0):
                self.ruin(piece, at[0], at[1], first[3])
                placed += 1
                break
        for a, u, length, yaw, n in edges:
            s = 60.0
            while s < length - 400.0:
                if rng.random() < 0.10 + 0.30 * wreckage:           # a house gone: a gap a squad or a tank can use
                    p = a + u * (s + 520.0) - n * 620.0
                    if rng.random() < 0.55 and self.free(p[0], p[1], 420, 460, yaw, 40.0):
                        self.heap(p[0], p[1], rng.random() < 0.35)
                    s += 1050.0
                    continue
                weight = np.array([HAUS_PIECES[k]["weight"] * ((1.7 - 1.6 * wreckage) if HAUS_PIECES[k]["height_cm"] > 1000 else (0.55 + wreckage)) for k in FRONTS])
                here = a + u * (s + 600.0) - n * 300.0
                piece = self.other(FRONTS, here[0], here[1], weight) or self.other(FRONTS, here[0], here[1], weight, 2600.0)
                if piece is None:
                    s += 400.0
                    continue
                hx, hy = KIT[piece]
                p = a + u * (s + hy) - n * (hx + 25.0)
                if s + 2.0 * hy > length + 150.0 or not self.free(p[0], p[1], hx, hy, yaw, -35.0):
                    s += 260.0
                    continue
                self.ruin(piece, p[0], p[1], yaw)
                self.fronts.append((p + n * hx, n, u, yaw, hy, HAUS_PIECES[piece]["ruin_grade"]))
                placed += 1
                if rng.random() < 0.5 and HAUS_PIECES[piece]["height_cm"] > 700:      # the party wall that still props it up
                    wall = "H_P1_PartyWall" if HAUS_PIECES[piece]["height_cm"] > 1500 else "H_P2_PartyWallLow"
                    q = p + u * float(rng.choice([-1.0, 1.0])) * (hy - KIT[wall][0]) - n * (hx + KIT[wall][1] + 20.0)
                    if self.free(q[0], q[1], *KIT[wall], yaw + 90.0, -40.0):
                        self.ruin(wall, q[0], q[1], yaw + 90.0)
                s += 2.0 * hy + float(rng.uniform(5.0, 60.0))
        # the court
        lo, hi = poly.min(axis=0), poly.max(axis=0)
        face = self.edges(poly)[0][3]
        for _ in range(60):
            p = rng.uniform(lo, hi)
            if not ImagePolygon(poly).has(p):
                continue
            yaw = face + float(rng.choice([0, 90, 180, 270]))
            if rng.random() < 0.3:
                if self.free(p[0], p[1], 460, 500, yaw, 30.0):
                    self.heap(p[0], p[1], rng.random() < 0.3)
            else:
                piece = self.other(["H_Y1_CourtBack", "H_P2_PartyWallLow", "H_B3_ShellLow", "H_F7_Stub8", "E4_StubRing_B", "E4_StubRing_A", "E5_Shell1St_A"], p[0], p[1])
                if piece and self.free(p[0], p[1], *KIT[piece], yaw, 130.0):
                    self.ruin(piece, p[0], p[1], yaw)
        for _ in range(5):
            p = rng.uniform(lo - 250.0, hi + 250.0)
            self.decal(SPILLS, p[0], p[1], float(rng.uniform(700, 1500)), kind="spill", root=RUBBLE_DECALS)
        return placed

    def hard_block(self, poly):
        """An impassable heap: wall cores standing out of the mound the terrain already has."""
        c = poly.mean(axis=0)
        size = poly.max(axis=0) - poly.min(axis=0)
        yaw = 90.0 if size[0] > size[1] else 0.0
        self.ruin("E3_CoreRow" if max(size) > 2600 else "B7_WallCore", c[0], c[1], yaw, "hard", foot=False, level=False, sink=60.0)
        for a, u, length, face, n in self.edges(poly):
            s = 500.0
            while s < length - 350.0:
                p = a + u * s - n * 330.0
                piece = self.choice(["H_F3_Facade20", "H_F4_Facade8", "H_F5_FacadeLow12", "H_F8_Stub14"])
                if self.rng.random() < 0.7 and self.free(p[0], p[1], *KIT[piece], face, -40.0):
                    self.ruin(piece, p[0], p[1], face, "hard", level=False, sink=70.0)
                s += 2.0 * KIT[piece][1] + 80.0

    def city(self):
        rng, count = self.rng, 0
        for rid, poly in self.polygons("ruin"):
            count += self.block(poly, float(rng.uniform(0.05, 0.5)))
        for rid, poly in self.polygons("rubble"):
            lo, hi = poly.min(axis=0), poly.max(axis=0)
            for _ in range(26):
                p = rng.uniform(lo, hi)
                if not ImagePolygon(poly).has(p):
                    continue
                if rng.random() < 0.62:
                    if self.free(p[0], p[1], 460, 500, 0.0, 10.0):
                        self.heap(p[0], p[1], rng.random() < 0.45)
                else:
                    piece = self.other(["H_B2_CollapsedBlock", "H_B3_ShellLow", "H_F7_Stub8", "H_F8_Stub14", "E4_StubRing_A"], p[0], p[1])
                    if piece and self.free(p[0], p[1], *KIT[piece], 0.0, 80.0):
                        self.ruin(piece, p[0], p[1], float(rng.uniform(0, 360)))
            for _ in range(7):
                p = rng.uniform(lo - 200, hi + 200)
                self.decal(SPILLS, p[0], p[1], float(rng.uniform(800, 1700)), kind="spill", root=RUBBLE_DECALS)
        for rid, poly in self.polygons("ruin_hard"):
            self.hard_block(poly)
        # the open ground between: single low plots along the avenues, never closing a passage
        roads = [p for p in self.g.spec.paths if p.kind == "road"]
        for p in roads:
            for at, t in resample(p.pts, 900.0):
                for side in (-1.0, 1.0):
                    if rng.random() > 0.42:
                        continue
                    n = np.array([-t[1], t[0]]) * side
                    piece = self.other(LOW + ["H_F1_FacadeWhole16", "H_F2_Facade12", "H_F3_Facade20", "H_B1_BurnedShell"], *(at + n * (p.width / 2.0 + 700.0)))
                    if piece is None:
                        continue
                    q = at + n * (p.width / 2.0 + 260.0 + KIT[piece][0])
                    yaw = math.degrees(math.atan2(-n[1], -n[0]))
                    if self.free(q[0], q[1], *KIT[piece], yaw, 90.0) and self.play[self.rc(*q)]:
                        self.ruin(piece, q[0], q[1], yaw, "plot")
                        self.fronts.append((q - n * KIT[piece][0], -n, t, yaw, KIT[piece][1], HAUS_PIECES[piece]["ruin_grade"]))
                        self.decal(SPILLS, q[0] - n[0] * 400, q[1] - n[1] * 400, float(rng.uniform(800, 1300)), kind="spill", root=RUBBLE_DECALS)
        # open ground off the streets: scattered low remains, 9 m or more apart so every class still gets through
        for gx in np.arange(-21600.0, 21700.0, 1950.0):
            for gy in np.arange(-34200.0, 34300.0, 1950.0):
                x, y = gx + float(rng.uniform(-420, 420)), gy + float(rng.uniform(-420, 420))
                if rng.random() < 0.22 or not self.free(x, y, 480, 700, 0.0, 420.0):
                    continue
                if rng.random() < 0.35:
                    self.heap(x, y, rng.random() < 0.25)
                else:
                    piece = self.other(["H_F7_Stub8", "H_F8_Stub14", "H_B3_ShellLow", "H_P2_PartyWallLow", "E4_StubRing_A", "H_F5_FacadeLow12"], x, y)
                    if piece is None:
                        continue
                    self.ruin(piece, x, y, float(rng.choice([0, 90, 180, 270])) + float(rng.uniform(-14, 14)), "plot")
                self.decal(SPILLS, x + float(rng.uniform(-500, 500)), y + float(rng.uniform(-500, 500)), float(rng.uniform(800, 1500)), kind="spill", root=RUBBLE_DECALS)
        return count

    # ---- streets ------------------------------------------------------------------------------------------------
    def streets(self):
        """Setts round every block, dead trees and wrecks along the avenues, marks on the carriageways."""
        g, rng = self.g, self.rng
        blocks = g.look("ruin", "rubble", "ruin_hard", "scrub")
        dist = ndimage.distance_transform_edt(~blocks) * 100.0
        g.block_street = smoothstep(780.0, 600.0, dist) * smoothstep(10.0, 90.0, dist) * (~self.no_go) * (g.river_dist > 3900.0)
        trees = cars = 0
        lanes = np.minimum.reduce([g.dist_line(pts) - half for pts, half in tg.LANES.values()])
        for p in [q for q in g.spec.paths if q.kind == "road"]:
            wide = p.width >= 1800
            for k, (at, t) in enumerate(resample(p.pts, 950.0 if wide else 1700.0)):
                for side in (-1.0, 1.0):
                    if rng.random() > (0.62 if wide else 0.3):
                        continue
                    n = np.array([-t[1], t[0]]) * side
                    q = at + n * (p.width / 2.0 + 160.0) + t * float(rng.uniform(-60, 60))
                    if self.play[self.rc(*q)] and not self.used[self.rc(*q)] and not self.no_go[self.rc(*q)] and g.river_dist[self.rc(*q)] > 3900.0 \
                            and self.other_road(q, p) > 150.0 and lanes[self.rc(*q)] > 150.0:
                        self.actors.append({"bp": STREET + ("TreeDead" if rng.random() < 0.72 else "TreeStump"),
                                            "x": round(q[0], 1), "y": round(q[1], 1), "yaw": round(float(rng.uniform(0, 360)), 1),
                                            "scale": round(float(rng.uniform(0.75, 1.15)), 2), "kind": "Trees", "snag": 90.0})
                        self.take(q[0], q[1], 60, 60, 0.0, ruin=False)
                        trees += 1
            for at, t in resample(p.pts, 1000.0):
                yaw = math.degrees(math.atan2(t[1], t[0]))
                q = at + rng.uniform(-0.4, 0.4) * p.width * np.array([-t[1], t[0]])
                if g.river_dist[self.rc(*q)] < 3800.0 or not self.play[self.rc(*q)]:
                    continue
                r = rng.random()
                if r < 0.18:
                    self.decal(STREET_SPILLS, q[0], q[1], float(rng.uniform(500, 1000)), kind="spill", root=RUBBLE_DECALS)
                elif r < 0.40:
                    self.decal(CRACKS, q[0], q[1], float(rng.uniform(500, 900)), kind="crack")
                elif r < 0.50:
                    self.decal(COVERS, q[0], q[1], 95.0, kind="manhole")
        # tracks: overlapping stamps along one lane, in runs of 30-90 m
        for p in [q for q in g.spec.paths if q.kind == "road"]:
            if ROUND5:
                self.tracks(p)
                continue
            line, k = resample(p.pts, 620.0), int(rng.integers(0, 4))
            while k < len(line):
                lane, mat, run = float(rng.choice([-0.21, 0.21])) * p.width, [self.choice(TRACKS)], int(rng.integers(5, 15))
                for at, t in line[k:k + run]:
                    q = at + np.array([-t[1], t[0]]) * (lane + float(rng.uniform(-25, 25)))
                    if g.river_dist[self.rc(*q)] > 3800.0 and self.play[self.rc(*q)]:
                        self.decal(mat, q[0], q[1], 880.0, math.degrees(math.atan2(t[1], t[0])) + 90.0 + float(rng.uniform(-3, 3)), "tracks", root=TRACK_DECALS)
                k += run + int(rng.integers(3, 9))
        # car wrecks at the kerb (they can be scavenged, so few of them and the same count on both banks)
        for bank in (-1.0, 1.0):
            made, tries = 0, 0
            while made < 7 and tries < 900:
                tries += 1
                p = self.choice([q for q in g.spec.paths if q.kind == "road" and q.width >= 1800])
                at, t = self.choice(resample(p.pts, 700.0))
                n = np.array([-t[1], t[0]]) * float(rng.choice([-1.0, 1.0]))
                q = at + n * (p.width / 2.0 + 60.0)
                if (g.at(g.river_dist, *q) < 4300.0 or (q[0] - self.river_x(q[1])) * bank < 0 or self.no_go[self.rc(*q)] or not self.play[self.rc(*q)]
                        or not self.clear_of(q, "Wrecks", 5000.0) or self.used[self.rc(*q)]):
                    continue
                self.actors.append({"bp": ENV + "Berlin/ScavengeCars/BP_Berlin_ScavCarWreck_" + CAR_WRECKS[(made + (3 if bank > 0 else 0)) % 8],
                                    "x": round(q[0], 1), "y": round(q[1], 1), "yaw": round(math.degrees(math.atan2(t[1], t[0])) + float(rng.uniform(-35, 35)), 1),
                                    "scale": 1.0, "kind": "Wrecks"})
                self.take(q[0], q[1], 250, 250, 0.0, ruin=False)
                made += 1
            cars += made
        return trees, cars

    def street(self, name, q, yaw, reach=70.0, gap=0.0):
        """One street piece, unless something stands there already or the spot has to stay free."""
        at = self.rc(*q)
        if not self.play[at] or self.no_go[at] or self.g.river_dist[at] < 3900.0 or not self.free(q[0], q[1], reach, reach, 0.0, 20.0, keep=self.no_go):
            return False
        if self.g.river_dist[at] < 4300.0 + reach and name.startswith(("Metro", "Kiosk", "AdHoarding", "TramStop", "Fountain", "Bus", "Car", "Paving")):
            return False                                       # big pieces leave 5 m free along the quay wall (a squad got stuck at a metro entrance)
        if gap and any(a["bp"] == STREET + name and math.hypot(a["x"] - q[0], a["y"] - q[1]) < gap for a in self.actors):
            return False
        self.add_street(name, q, yaw)
        self.take(q[0], q[1], reach, reach, 0.0, ruin=False)
        return True

    def add_street(self, name, q, yaw):
        self.actors.append({"bp": STREET + name, "x": round(float(q[0]), 1), "y": round(float(q[1]), 1), "yaw": round(yaw % 360.0, 1), "scale": 1.0, "kind": "Street"})
        self.street_count[name] = self.street_count.get(name, 0) + 1

    def furnish(self):
        """Street kit by its table: lamps and trees at the kerb, kiosks and columns on the pavement, awnings and cafe sets at
        the fronts, cars and paving barricades on the carriageway (7.5 m always stays open), kerb stones on both sides."""
        g, rng = self.g, self.rng
        roads = [q for q in g.spec.paths if q.kind == "road"]
        square = g.look("cobble")
        for p in roads:
            wide = p.width >= 1800
            for at, t in resample(p.pts, 205.0) if p.id not in dict(paris_roads_gen.ROADS) else []:       # the road meshes have their own kerb
                for side in (-1.0, 1.0):
                    q = at + np.array([-t[1], t[0]]) * side * (p.width / 2.0 + 12.0)
                    cell = self.rc(*q)
                    if rng.random() < 0.2 or not self.play[cell] or g.river_dist[cell] < 3750.0 or self.other_road(q, p) < 20.0 or self.ruin_mask[cell] or square[cell] or self.near_nest(q):
                        continue
                    self.kerbs.append([round(float(q[0]), 1), round(float(q[1]), 1), round(math.degrees(math.atan2(t[1], t[0])) + float(rng.normal(0, 1.6)), 1)])
            for k, (at, t) in enumerate(resample(p.pts, 2500.0 if wide else 3200.0)):
                along = math.degrees(math.atan2(t[1], t[0]))
                for side in (-1.0, 1.0):
                    n = np.array([-t[1], t[0]]) * side
                    face = math.degrees(math.atan2(-n[1], -n[0]))
                    spot = lambda off, shift: at + n * (p.width / 2.0 + off) + t * shift
                    if self.other_road(spot(60.0, 0.0), p) > 150.0:
                        whole = rng.random() < 0.66
                        kind = ("LampCluster" if whole else "LampCluster_Fallen") if wide and k % 2 == 0 else ("LampSingle" if whole else "LampSingle_Bent")
                        self.street(kind, spot(60.0, 0.0), face + float(rng.uniform(-20, 20)))
                    if rng.random() < (0.5 if wide else 0.25):
                        self.street("Bench" if rng.random() < 0.55 else "Bench_Broken", spot(230.0, 450.0), face, 120.0)
                    roll = rng.random()
                    if roll < 0.16:
                        self.street("AdColumn" if rng.random() < 0.7 else "AdColumn_Fallen", spot(330.0, 800.0), float(rng.uniform(0, 360)), 110.0, 5000.0)
                    elif roll < 0.30:
                        self.street("Kiosk" if rng.random() < 0.55 else "Kiosk_Burnt", spot(360.0, 900.0), face, 180.0, 7000.0)
                    elif roll < 0.38:
                        self.street("AdHoarding", spot(380.0, 950.0), face, 200.0, 5000.0)
                    elif roll < 0.43:
                        self.street("Fountain", spot(300.0, 700.0), 0.0, 80.0, 9000.0)
                    elif roll < 0.48 and wide:
                        self.street("TramStop", spot(110.0, 1000.0), face, 200.0, 9000.0)
                    elif roll < 0.60:
                        self.street("BollardChain" if rng.random() < 0.6 else "BollardChain_Broken", spot(60.0, 1100.0), face, 180.0)
                    # wrecks hug the kerb, so at least 7.5 m of carriageway stays open
                    if p.width >= 1400 and rng.random() < 0.34:
                        q = at + n * (p.width / 2.0 - 110.0) + t * 1250.0
                        if self.clear_of(q, "Wrecks", 700.0) and self.other_road(q, p) > 300.0:
                            self.street(["CarSaloon", "CarSmall", "CarVan"][int(rng.integers(0, 3))], q,
                                        along + float(rng.choice([0, 180])) + float(rng.uniform(-18, 18)), 130.0)
        for p in [q for q in roads if q.width >= 1800]:              # torn-up setts, half across, always the other half open
            for at, t in resample(p.pts, 7000.0):
                q = at + np.array([-t[1], t[0]]) * float(rng.choice([-1.0, 1.0])) * (p.width / 2.0 - 330.0)
                if self.other_road(q, p) > 900.0:
                    self.street("PavingBarricade" if rng.random() < 0.6 else "PavingBarricade_Short", q, math.degrees(math.atan2(t[1], t[0])), 200.0)
        metros = []
        for p in sorted(roads, key=lambda q: -q.width):
            for at, t in resample(p.pts, 1900.0):
                q = at + np.array([-t[1], t[0]]) * float(rng.choice([-1.0, 1.0])) * (p.width / 2.0 + 420.0)
                if len(metros) < 4 and all(np.hypot(*(q - m)) > 12000.0 for m in metros) \
                        and self.street("MetroEntrance_Broken" if len(metros) == 1 else "MetroEntrance", q, math.degrees(math.atan2(t[1], t[0])), 330.0):
                    metros.append(q)
        for at, n, u, yaw, half, grade in self.fronts:                # shop fronts: only where a wall still stands
            if grade > 4 or rng.random() > 0.5:
                continue
            wall = at + u * float(rng.uniform(-0.45, 0.45)) * half + n * 6.0
            roll = rng.random()
            if roll < 0.55:
                if rng.random() < 0.6:
                    self.add_street("AwningFrame", wall, yaw)
                self.street("CafeSet" if rng.random() < 0.4 else "CafeSet_Tumbled", wall + n * 200.0, float(rng.uniform(0, 360)), 80.0)
            elif roll < 0.8:
                self.add_street("AdPanelWall_A" if rng.random() < 0.5 else "AdPanelWall_B", wall, yaw)
        return self.street_count

    def tracks(self, p):
        """Round 5: a third of the runs, another stamp and another step every time, faint at both ends, none that starts or ends on a yard."""
        if ROUND6:                                                                 # the stamps are three curved pictures: every run looked like loose pieces that end in nothing
            return
        g, rng = self.g, self.track_rng
        line, k = resample(p.pts, 100.0), int(rng.integers(0, 60))
        while k < len(line):
            run, lane, i = int(rng.integers(30, 85)), float(rng.choice([-0.21, 0.21])) * p.width, k
            stamps = []
            while i < min(k + run, len(line)):
                at, t = line[i]
                q = at + np.array([-t[1], t[0]]) * (lane + float(rng.uniform(-35, 35)))
                stamps.append((q, math.degrees(math.atan2(t[1], t[0]))))
                i += int(round(float(rng.uniform(5.2, 7.6))))
            yard = [min(np.hypot(q[0] - a[0], q[1] - a[1]) for a in (g.feature(f).points[0] for f in ("hq_1", "hq_2", "hq_soviet"))) < 6000.0 for q, _ in stamps]
            if not any(yard) and rng.random() < 0.36 and len(stamps) > 4:
                for n, (q, yaw) in enumerate(stamps):
                    if g.river_dist[self.rc(*q)] > 3800.0 and self.play[self.rc(*q)]:
                        end = min(n, len(stamps) - 1 - n)                              # smaller towards the ends, so a run does not stop at a straight edge
                        self.decal(TRACKS, q[0], q[1], (520.0, 700.0)[end] if end < 2 else float(rng.uniform(820, 920)),
                                   yaw + 90.0 + float(rng.uniform(-5, 5)), "tracks", root=TRACK_DECALS)
            k += run + int(rng.integers(15, 60))

    def near_nest(self, q, reach=1300.0):
        return any(math.hypot(f.points[0][0] - q[0], f.points[0][1] - q[1]) < reach for f in self.g.spec.features if f.raw.get("paris") == "nest")

    def river_x(self, y):
        import seine_line
        return seine_line.at_y(float(np.clip(y, -34000, 34000)))[0]

    def other_road(self, q, own):
        return min([float(tg.dist_to_polyline(np.array([q]), p.pts)[0]) - p.width / 2.0
                    for p in self.g.spec.paths if p.kind == "road" and p.id != own.id] or [1e9])

    def clear_of(self, q, kind, gap):
        return all(math.hypot(a["x"] - q[0], a["y"] - q[1]) > gap for a in self.actors if a["kind"] == kind)

    def cover(self):
        """Low masonry for squads beside the avenues and round the squares, off the clear width."""
        names = ["01_WallRun", "02_CornerL", "03_HeapChunk", "04_ToppledSlab", "05_FallenChimney", "06_Breastwork", "09_CellarLip", "10_MasonryBlock"]
        g, rng, made = self.g, self.rng, 0
        for p in [q for q in g.spec.paths if q.kind == "road"]:
            for at, t in resample(p.pts, 2100.0):
                n = np.array([-t[1], t[0]]) * float(rng.choice([-1.0, 1.0]))
                q = at + n * (p.width / 2.0 + 480.0)
                yaw = math.degrees(math.atan2(n[1], n[0])) + float(rng.uniform(-25, 25))
                if self.play[self.rc(*q)] and self.free(q[0], q[1], 260, 260, yaw, 20.0) and self.other_road(q, p) > 300.0:
                    self.actors.append({"bp": ENV + "Berlin/RuinKit/Cover/BP_BerlinCover_" + names[made % len(names)], "x": round(q[0], 1), "y": round(q[1], 1),
                                        "yaw": round(yaw, 1), "scale": 1.0, "kind": "Cover"})
                    self.take(q[0], q[1], 260, 260, yaw, ruin=False)
                    made += 1
        return made

    def mars(self):
        """The Champ de Mars: rows of dead trees on its two long sides, fallen trunks, shell holes."""
        rng = self.rng
        poly = np.asarray(next(r.raw["polygon"] for r in self.g.spec.regions if r.id == "champ_de_mars"), float)
        shape, made = ImagePolygon(poly), 0
        axis = np.array([-0.88, 0.05])
        axis /= np.hypot(*axis)
        side = np.array([-axis[1], axis[0]])
        c = poly.mean(axis=0)
        for row in (-2900.0, -2250.0, 2250.0, 2900.0):
            for s in np.arange(-4600.0, 4600.0, 900.0):
                q = c + axis * s + side * row + rng.uniform(-90, 90, 2)
                if not shape.has(q) or self.keep[self.rc(*q)] or self.used[self.rc(*q)]:
                    continue
                r = rng.random()
                bp = "DestructableEnvActor/BP_Scorch_Dest_DeadTree" if r < 0.62 else "DestructableEnvActor/NaturalCover/Logs/BP_Cover_DeadTreeLog_%02d" % int(rng.integers(4, 11)) if r < 0.8 else None
                if bp:
                    self.actors.append({"bp": ENV + bp, "x": round(q[0], 1), "y": round(q[1], 1), "yaw": round(float(rng.uniform(0, 360)), 1),
                                        "scale": round(float(rng.uniform(0.8, 1.2)), 2) if "Tree" in bp and "Log" not in bp else 1.0, "kind": "Trees"})
                    self.take(q[0], q[1], 80, 80, 0.0, ruin=False)
                    made += 1
        return made

    # ---- shell craters ------------------------------------------------------------------------------------------
    def craters(self):
        """Decal and a shallow bowl under it. Never in a yard, on a square's middle, at a crown or on the river bank."""
        g, rng = self.g, self.rng
        dip, rim, wet = np.zeros(SHAPE), np.zeros(SHAPE), np.zeros(SHAPE)
        ragged = 0.22 * noise(301, 3.0) + 0.12 * noise(302, 1.6)
        yards = np.zeros(SHAPE, dtype=bool)
        for fid, r in (("hq_1", 5200), ("hq_2", 5200), ("hq_soviet", 5200), ("crown_tower", 2500), ("crown_arc", 2500), ("crown_invalides", 2500)):
            yards |= g.dist_point(g.feature(fid).points[0]) < r
        for f in g.spec.features:
            if f.raw.get("paris") == "nest":
                yards |= g.dist_point(f.points[0]) < 1500.0
        bad = soft(self.ruin_mask, 2) > 0.02
        bad |= yards | (g.river_dist < 4500.0) | (g.dist_line(g.feature("wreck_deck").raw["spine"]) < 1300.0) | (g.d_out > -300.0)
        made = 0
        for _ in range(9000):
            if made >= 105:
                break
            x, y = float(rng.uniform(-22000, 22000)), float(rng.uniform(-34500, 34500))
            if bad[self.rc(x, y)] or self.used[self.rc(x, y)]:
                continue
            size = float(rng.uniform(420, 1150)) if made > 14 else float(rng.uniform(1100, 1600))
            if g.at(g.road_out, x, y) < 0.0:
                size = min(size, 800.0)
            radius, depth = 0.40 * size, min(62.0, 8.0 + 0.04 * size)
            reach = radius * 1.7 + 200.0
            r0, c0 = self.rc(x + reach, y - reach)
            r1, c1 = self.rc(x - reach, y + reach)
            sl = (slice(r0, r1 + 1), slice(c0, c1 + 1))
            if bad[sl].any():
                continue
            d = np.hypot(g.X[sl] - x, g.Y[sl] - y) / radius * (1.0 + ragged[sl])
            dip[sl] += depth * np.clip(1.0 - d * d, 0.0, 1.0) ** 1.4
            rim[sl] = np.maximum(rim[sl], 0.2 * depth * np.exp(-((d - 1.12) / 0.2) ** 2))
            wet[sl] = np.maximum(wet[sl], smoothstep(1.05, 0.55, d))
            bad[sl] |= d < 1.6
            self.decal([c + ("_Water" if rng.random() < 0.25 else "") for c in CRATERS], x, y, size, kind="crater")
            made += 1
        g.Z += rim * (dip < 2.0) - np.minimum(dip, 90.0)
        g.crater_wet = np.clip(wet, 0.0, 1.0)
        return made

    # ---- resources ----------------------------------------------------------------------------------------------
    def resources(self):
        """The layout's ten fields from the existing resource Blueprints: the same set for both players."""
        rad = [("Crater0", 0, 0, 0), ("Crystal_Large", 950, -900, 25), ("Crystal_LargePoint", -800, 600, 0), ("Crystal", 750, 850, 40),
               ("Crystal", -850, -600, 160), ("Crystal", 0, 1150, 280), ("Crystal_SmallDecal", 1150, 150, 70), ("Crystal_SmallDecal", -1150, 50, 210)]
        metal = [("Ruin1", 0, 0, 90), ("Rails", 950, 100, 90), ("Rails", 1350, 60, 92), ("BrokenWaterTank", -1100, 300, 0), ("Barrels", 0, -950, 0)]
        hall = [("Rails", 110, -1330, 90), ("Rails", -200, -1300, 91), ("Barrels", -600, -1150, 0), ("Ruin1", -420, 1330, 0)]      # tested with a Tiger (ParisLandmarks.md)
        count = 0
        for f in self.g.spec.features:
            kind = f.raw.get("paris")
            if kind not in ("radixite", "metal"):
                continue
            cx, cy = f.points[0]
            turn = 0.0 if cx > 0 else 180.0
            items = rad if kind == "radixite" else hall if f.id in ("metal_orsay", "metal_palais") else metal
            ca, sa = math.cos(math.radians(turn)), math.sin(math.radians(turn))
            for k, (name, dx, dy, yaw) in enumerate(items):
                if f.id == "metal_palais" and name == "Barrels":
                    dx, dy, yaw = 450, 1100, 90                          # at the common spot a harvester never starts on it, at (8320, 11560) it blocks the rails
                x, y = cx + dx * ca - dy * sa, cy + dx * sa + dy * ca
                self.actors.append({"bp": RES + ("Radixite/Resource_Radixite_" if kind == "radixite" else "Metal/Resource_Metal_") + name,
                                    "x": round(x, 1), "y": round(y, 1), "yaw": yaw + turn, "scale": 1.0, "kind": "Resources", "label": "%s_%d" % (f.id, k)})
                count += 1
        return count

    # ---- the ruined belt outside the play area ------------------------------------------------------------------
    def belt(self):
        """Blocks of the same kit past the boundary as instanced meshes without collision: 125 m north and south, 60 m east and
        west. Further out they are fewer and sit deeper, so the edge stays lower and quieter than the city; the avenues go on through."""
        g, rng, count = self.g, self.rng, 0
        spec = g.spec
        gap = np.full(SHAPE, 1e9)
        for line in g.exits:
            gap = np.minimum(gap, g.dist_line(line))
        mesh = lambda name: HAUS + "Meshes/SM_ParisHaus_" + name
        for bx in np.arange(-36500.0, 36600.0, 3300.0):
            for by in np.arange(-41500.0, 41600.0, 3500.0):
                x0, y0 = bx + float(rng.uniform(-330, 330)), by + float(rng.uniform(-330, 330))
                turn = float(rng.normal(0.0, 5.0))
                out = max(abs(x0) - spec.xmax, abs(y0) - spec.ymax)
                if out < 1500.0 or abs(y0) > 42000.0 or g.at(g.river_dist, x0, y0) < 6000.0:
                    continue
                row = 0 if out < 4300.0 else 1 if out < 8500.0 else 2
                if rng.random() < (0.07, 0.15, 0.35)[row]:
                    continue
                deep = 750.0 * float(np.clip((out - 3000.0) / 9000.0, 0.0, 1.0))
                for yaw in (turn, turn + 90.0, turn + 180.0, turn + 270.0):
                    n = (math.cos(math.radians(yaw)), math.sin(math.radians(yaw)))
                    s = -1150.0
                    while s < 1000.0:
                        piece = self.choice(["F3_Facade20", "F4_Facade8", "F5_FacadeLow12", "F5_FacadeLow12", "F6_Gateway16", "F8_Stub14", "F2_Facade12", "B2_CollapsedBlock"])
                        hx, hy = KIT["H_" + piece]
                        x, y = x0 + n[0] * (1150.0 - hx) - n[1] * (s + hy), y0 + n[1] * (1150.0 - hx) + n[0] * (s + hy)
                        if rng.random() > (0.32, 0.58, 0.74)[row] and g.at(gap, x, y) > 950.0 + max(hx, hy) * 0.7:
                            self.backdrop.append([mesh(piece), round(x), round(y), yaw, 1.0, float(rng.uniform(0.0, 260.0)) + deep])
                            count += 1
                        s += 2.0 * hy + 60.0
                if rng.random() < (0.5, 0.3, 0.1)[row] and g.at(gap, x0, y0) > 1900.0:
                    self.backdrop.append([mesh(self.choice(["C1_CornerDome", "B1_BurnedShell", "Y1_CourtBack", "P1_PartyWall"])), round(x0), round(y0),
                                          turn + float(rng.choice([0, 90, 180, 270])), 1.0, deep])
                for _ in range(2):
                    x, y = x0 + float(rng.uniform(-1500, 1500)), y0 + float(rng.uniform(-1500, 1500))
                    if g.at(gap, x, y) > 1300.0:
                        self.backdrop.append([mesh(self.choice(["Heap_L", "Heap_L", "Heap_S"])), round(x), round(y), float(rng.uniform(0, 360)), round(float(rng.uniform(1.2, 1.9)), 2), 0.0])
        return count

    def belt_fill(self):
        """Rubble between the walls of the belt, so they do not stand as cut-outs on bare ground: a skirt under every wall and low heaps and
        stubs in between, densest in the north, where Landmarks' far houses begin 100 m behind the play area. Own random numbers: the
        rest of the city stays as it is."""
        g, rng, spec = self.g, np.random.default_rng(2323), self.g.spec
        walls = [e for e in self.backdrop if "Heap" not in e[0]]
        for m, x, y, yaw, s, sink in walls:
            name = m.rsplit("SM_ParisHaus_", 1)[1]
            self.backdrop.append([HAUS + "Footprints/SM_ParisFoot_" + name, x, y, yaw, s, -25.0])
        gap = np.full(SHAPE, 1e9)
        for line in g.exits:
            gap = np.minimum(gap, g.dist_line(line))
        made = []
        half = 0.5 if ROUND5 else 1.0                                                   # pale heaps were the loudest thing from above
        for (x0, x1, y0, y1), want in (((spec.xmax + 500, 37500.0, -42000.0, 42000.0), int(520 * half)), ((-37500.0, spec.xmin - 500, -42000.0, 42000.0), int(300 * half)),
                                       ((spec.xmin, spec.xmax, spec.ymax + 500, 42500.0), int(110 * half)), ((spec.xmin, spec.xmax, -42500.0, spec.ymin - 500), int(110 * half))):
            have = 0
            for _ in range(want * 12):
                x, y = float(rng.uniform(x0, x1)), float(rng.uniform(y0, y1))
                if have >= want or g.at(gap, x, y) < 1250.0 or g.at(g.river_dist, x, y) < 4900.0 or any(abs(x - a) + abs(y - b) < 620.0 for a, b in made):
                    continue
                stub = rng.random() < 0.16
                self.backdrop.append([HAUS + "Meshes/SM_ParisHaus_" + (str(rng.choice(["F8_Stub14", "F7_Stub8", "F5_FacadeLow12"])) if stub else str(rng.choice(["Heap_L", "Heap_S", "Heap_S"]))),
                                      round(x), round(y), float(rng.uniform(0, 360)), round(1.0 if stub else float(rng.uniform(1.0, 2.1)), 2), float(rng.uniform(60, 260) if stub else rng.uniform(10, 45))])
                made.append((x, y))
                have += 1
        if ROUND5:                                                                # every third far wall goes; a part of them closes the bare strip before the skyline
            walls, kept = [], []
            for e in self.backdrop:
                far = max(abs(e[1]) - spec.xmax, abs(e[2]) - spec.ymax) > 4300.0 and "Heap" not in e[0]
                (walls if far else kept).append(e)
            for e in walls:
                if "Footprints" in e[0]:
                    continue
                r = rng.random()
                feet = [o for o in walls if "Footprints" in o[0] and o[1] == e[1] and o[2] == e[2]][:1]
                if r > 0.36:
                    kept += [e] + feet
                elif r < 0.17:
                    x, y = math.copysign(float(rng.uniform(38200.0, 43200.0)), e[1]), float(rng.uniform(-43000.0, 43000.0))
                    if g.at(gap, x, y) > 1400.0:
                        kept.append([e[0], round(x), round(y), float(rng.normal(0.0, 7.0)) + float(rng.choice([0, 90, 180, 270])), e[4], float(rng.uniform(0.0, 250.0))])
            self.backdrop = kept
        return len(made)

    def monument(self):
        """The broken obelisk of the Concorde at the edge of player 2's yard: the stump where the start picture shows it, the fallen part points away."""
        g, (hx, hy) = self.g, g_point(self.g, "hq_2")
        best = None
        for a in range(0, 360, 5):                                                    # the stump 56 m from the middle, on the river side first
            x, y = hx + 5650.0 * math.cos(math.radians(a)), hy + 5650.0 * math.sin(math.radians(a))
            far = math.hypot(x - 10630.0, y - 19325.0)
            for yaw in range(0, 360, 10):
                c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
                q = (x + 950.0 * c, y + 950.0 * s)
                if math.hypot(x + 1550.0 * c - hx, y + 1550.0 * s - hy) < 5700.0 or not self.free(x, y, 300, 300, yaw, 40.0) or not self.free(q[0], q[1], 650, 200, yaw, 30.0):
                    continue
                score = far + 2.0 * abs((yaw - a + 180) % 360 - 180)
                if best is None or score < best[0]:
                    best = (score, x, y, yaw, q)
        if best is None:
            return None
        _, x, y, yaw, q = best
        self.take(x, y, 300, 300, yaw)
        self.take(q[0], q[1], 650, 200, yaw)
        self.obelisk = [round(x, 1), round(y, 1), round(float(self.ground(x, y)), 1), float(yaw)]
        return self.obelisk

    def fill_courts(self):
        """What lies in a Paris court: a garden wall, a collapsed shed, stones, a dead tree.  Only seen: instanced, no collision, no navigation."""
        rng, haus, street, out = np.random.default_rng(1789), HAUS + "Meshes/SM_ParisHaus_", ENV + "Paris/Streets/Meshes/SM_Paris_", []
        nothing = np.zeros(SHAPE, dtype=bool)
        for q, hx, hy, yaw in self.courts:
            f = np.array([math.cos(math.radians(yaw)), math.sin(math.radians(yaw))])
            u = np.array([-f[1], f[0]])
            spots = []
            for name, half, want, turn in ((haus + "F7_Stub8", 330.0, 0.55, 90.0), (haus + "B3_ShellLow", 480.0, 0.22, 0.0), (haus + "Heap_S", 260.0, 0.6, None),
                                           (street + "Remnant_Wood", 170.0, 0.9, None), (street + "Remnant_Stones", 170.0, 0.8, None), (street + "Remnant_Iron", 170.0, 0.35, None),
                                           (street + "TreeDead", 110.0, 0.4, None), (street + "TreeStump", 90.0, 0.25, None)):
                if rng.random() > want:
                    continue
                for _ in range(10):
                    p = q + f * float(rng.uniform(-0.8, 0.7)) * hx + u * float(rng.uniform(-0.85, 0.85)) * hy
                    if self.no_go[self.rc(*p)] or not self.play[self.rc(*p)] or not self.free(p[0], p[1], half, half, yaw, 0.0, nothing) or any(np.hypot(*(p - o)) < half + r for o, r in spots):
                        continue
                    spots.append((p, half))
                    scale = float(rng.uniform(0.9, 1.5)) if "Remnant" in name else float(rng.uniform(0.75, 1.0))
                    out.append([name, round(p[0]), round(p[1]), round(float(rng.uniform(0, 360)) if turn is None else yaw + turn + float(rng.normal(0, 5)), 1), round(scale, 2)])
                    break
        self.yard_items = out
        return len(out)

    # ---- round 6 ------------------------------------------------------------------------------------------------
    def sett(self, group, x, y, yaw, length, width, soot, dust, lift):
        self.strips.append([group, round(x, 1), round(y, 1), round(yaw, 1), round(length), round(width), round(soot, 2), round(dust, 2), round(lift, 1)])

    def paving(self):
        """The square under player 2's yard: rings and rays of single old setts, one to three wide.  A third is torn out, sunk or under dirt.  One mesh (blender/gen_yards.py)."""
        rng, (hx, hy) = np.random.default_rng(1836), g_point(self.g, "hq_2")
        gone, wide, dirt = 0.6 * noise(611, 7.0) + 0.6 * noise(612, 3.0), noise(613, 5.0), 0.7 * noise(614, 9.0) + 0.5 * noise(615, 3.5)
        tried = 0

        def cell(x, y, yaw):
            nonlocal tried
            rows = int(np.clip(round(1.9 + 1.3 * wide[self.rc(x, y)] + float(rng.normal(0, 0.45))), 1, 3))
            tried += rows
            c, s, shift = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), float(rng.normal(0, 7.0))
            for k in range(rows):
                if gone[self.rc(x, y)] > 0.31 or rng.random() < 0.13:
                    continue
                off = (k - (rows - 1) / 2.0) * 39.0 + shift + float(rng.normal(0, 2.5))
                at = float(rng.normal(0, 4.0))
                d = float(np.clip(0.25 + 0.55 * dirt[self.rc(x, y)] + float(rng.normal(0, 0.12)), 0.0, 1.0))
                self.sett("Square", x + c * at - s * off, y + s * at + c * off, yaw + float(rng.normal(0, 3.0)), float(rng.uniform(40, 62)), float(rng.uniform(28, 38)),
                          float(np.clip(rng.normal(0.52, 0.16), 0.1, 0.92)), d, float(rng.uniform(-1.0, 2.6)))
        for r in (1050.0, 1550.0, 2570.0, 3230.0, 4300.0, 4880.0):
            count = int(2.0 * math.pi * r / 64.0)
            for k in range(count):
                a = 2.0 * math.pi * k / count
                cell(hx + r * math.cos(a), hy + r * math.sin(a), math.degrees(a) + 90.0)
        for ray in range(8):
            a = math.pi * ray / 4.0
            u = np.array([math.cos(a), math.sin(a)])
            for r0, r1 in ((1660.0, 2480.0), (3330.0, 4220.0)):
                for r in np.arange(r0, r1, 64.0):
                    for off in (-190.0, 190.0):
                        cell(hx + u[0] * r - u[1] * off, hy + u[1] * r + u[0] * off, math.degrees(a))
        return "%d of %d setts" % (len(self.strips), tried)

    def foundations(self):
        """Loose remains (timber, stones, iron) along the plot borders where a house is gone.  Only seen: nothing to drive round.  No lines of stones: they read as road paint."""
        g, rng = self.g, np.random.default_rng(1870)
        _, seam, best = g.plots()
        run = noise(621, 9.0) + 0.5 * noise(622, 4.0)
        shut = soft(self.used, 1) > 0.3
        park = next(r.id for r in g.spec.regions if r.id == "champ_de_mars")
        ok = ~ndimage.binary_dilation(g.masks[park], iterations=3) & seam & (run > 0.35) & self.play & (best > 900.0) & (g.road_out > 250.0) & ~shut & ~self.no_go & (g.river_dist > 4700.0)
        for fid in ("hq_1", "hq_2", "hq_soviet"):
            ok &= g.dist_point(g.feature(fid).points[0]) > 5500.0
        for f in g.spec.features:
            if f.raw.get("paris") == "nest":
                ok &= g.dist_point(f.points[0]) > 1500.0
        done = np.zeros(SHAPE, dtype=bool)
        street = ENV + "Paris/Streets/Meshes/SM_Paris_"
        rows, cols = np.nonzero(ok)
        for k in np.argsort(rng.random(len(rows))):
            r, c = int(rows[k]), int(cols[k])
            if done[r, c]:
                continue
            done[max(r - 1, 0):r + 2, max(c - 1, 0):c + 2] = True
            x, y = float(g.X[r, c]), float(g.Y[r, c])
            near = [(rows[k] - i, cols[k] - j) for i in (-2, -1, 0, 1, 2) for j in (-2, -1, 0, 1, 2) if 0 <= r + i < SHAPE[0] and 0 <= c + j < SHAPE[1] and seam[r + i, c + j]]
            d = np.array(near, float)
            d -= d.mean(axis=0)
            spread = math.degrees(math.atan2(np.sum(d[:, 0] * -d[:, 1]) * 2.0, np.sum(d[:, 0] ** 2) - np.sum(d[:, 1] ** 2))) / 2.0      # direction of the border: +X is up the rows
            road = g.road_yaw(x, y)
            turn = min((road + 90.0 * q for q in range(4)), key=lambda q: abs((q - spread + 90.0) % 180.0 - 90.0))
            if rng.random() < 0.16:
                name = str(rng.choice(["Remnant_Wood", "Remnant_Stones", "Remnant_Iron", "Debris_Stone_0", "Debris_Stone_1", "Debris_Wood_0", "TreeStump"], p=(0.24, 0.24, 0.12, 0.14, 0.12, 0.08, 0.06)))
                self.yard_items.append([street + name, round(x + float(rng.uniform(-250, 250))), round(y + float(rng.uniform(-250, 250))), round(float(rng.uniform(0, 360)), 1), round(float(rng.uniform(1.0, 1.7)), 2)])
        for (bx, by) in g.BASINS:                                                      # the stone rim of the dry basins
            for k in range(52):
                a = 2.0 * math.pi * k / 52
                x, y = bx + 540.0 * math.cos(a), by + 540.0 * math.sin(a)
                if noise(616, 3.0)[self.rc(x, y)] < 0.55 and rng.random() < 0.88 and not self.used[self.rc(x, y)]:
                    self.sett("Basin", x, y, math.degrees(a) + 90.0 + float(rng.normal(0, 2.0)), float(rng.uniform(48, 63)), float(rng.uniform(36, 48)), float(np.clip(rng.normal(0.35, 0.15), 0.0, 0.9)), 0.3, float(rng.uniform(4, 11)))
        return len(self.yard_items)

    def exit_kerbs(self):
        """Kerb stones along the roads that leave the map: in runs with gaps, some knocked askew.  A road under dust is a road again."""
        g, rng, count = self.g, np.random.default_rng(1955), 0
        gap = 0.7 * noise(661, 9.0) + 0.5 * noise(662, 3.0)
        for line in g.exits:
            for side in (-1.0, 1.0):
                for at, t in resample(np.asarray(line, float), 205.0):
                    q = at + np.array([-t[1], t[0]]) * side * 745.0
                    r, c = self.rc(*q)
                    if g.d_out[r, c] > 10000.0 or gap[r, c] > 0.02 or g.carriage[self.rc(*(at + (q - at) * 0.8))] < 0.35 or g.river_dist[r, c] < 4700.0 or self.used[r, c] or rng.random() < 0.10:
                        continue
                    if min(math.hypot(q[0] - b[0], q[1] - b[1]) for b in (g_point(g, f) for f in ("hq_1", "hq_2", "hq_soviet"))) < 5500.0:
                        continue
                    skew = float(rng.normal(0, 14.0)) if rng.random() < 0.14 else float(rng.normal(0, 2.0))
                    self.exit_stones.append([round(float(q[0] + rng.normal(0, 4)), 1), round(float(q[1] + rng.normal(0, 4)), 1), round(math.degrees(math.atan2(t[1], t[0])) + skew, 1)])
                    count += 1
        return count

    def shaft_rim(self):
        """The shaft at the Arc cuts the Champs-Elysees in straight steps: torn setts and loose stones lie over the cut."""
        g, rng, c = self.g, np.random.default_rng(1968), np.array(g_point(self.g, "nest_arc"), float)
        on_road = lambda q: g.carriage[self.rc(*q)] > 0.5 or g.sidewalk[self.rc(*q)] > 0.5
        stones = 0
        for a in np.arange(0.0, 360.0, 5.0):
            q = c + float(rng.uniform(1350.0, 1950.0)) * np.array([math.cos(math.radians(a)), math.sin(math.radians(a))])
            if not on_road(q):
                continue
            if int(a) % (45 if ROUND7 else 20) == 0:                     # nine of them in a row were a violet half ring
                self.decals.append({"mat": RUBBLE_DECALS + "MI_BerlinRubbleDecal_11_SettsTornUp", "kind": "spill", "x": round(q[0], 1), "y": round(q[1], 1), "size": round(float(rng.uniform(650, 950))), "yaw": round(float(rng.uniform(0, 360)), 1)})
            self.yard_items.append([ENV + "Paris/Streets/Meshes/SM_Paris_" + str(rng.choice(["Debris_Stone_0", "Debris_Stone_1", "Remnant_Stones"])), round(q[0]), round(q[1]), round(float(rng.uniform(0, 360)), 1),
                                    round(float(rng.uniform(0.9, 1.5)), 2)])
            stones += 1
        return stones

    def road_ends(self):
        """The three avenues stop in a straight cut where a square begins: torn setts, soot and loose stones lie over the cut."""
        rng, places, out = np.random.default_rng(1862), {}, []
        roads = os.path.join(tg.ROOT, "Saved", "Paris", "terrain", "roads_r7a")
        with open(os.path.join(roads, "roads.json")) as f:
            pieces = {p["name"]: p for p in json.load(f) if p["road"] in ("champs", "stgermain", "kleber")}
        for name, p in pieces.items():
            with np.load(os.path.join(roads, "meshes", name + ".npz")) as data:
                v = data["v"][:, :2] + np.array(p["at"][:2])
            beside = {s: pieces.get("%s_%02d" % (name[:-3], int(name[-2:]) + s)) for s in (-1, 1)}
            for s in (-1, 1):
                if beside[s] is None and beside[-s] is not None:                        # the road goes on at the other side only: this is an end
                    away = np.array(p["at"][:2]) - np.array(beside[-s]["at"][:2])
                    away /= np.hypot(*away)
                    along = v @ away
                    edge = v[along > along.max() - 60.0]
                    across = edge @ np.array([-away[1], away[0]])
                    places[name, s] = (edge[across.argmin()], edge[across.argmax()])
        for (name, side), (a, b) in places.items():
            mid, width = (a + b) / 2.0, float(np.hypot(*(b - a)))
            if width < 300.0:
                continue
            if self.g.at(self.g.d_out, *mid) > -200.0:
                continue
            out.append((name[13:], side, round(mid[0]), round(mid[1]), round(width)))
            t = (b - a) / width
            n = np.array([-t[1], t[0]])
            for k in range(3):                                                       # two of setts, one of soot; uneven, over the kerbs too
                q = a + t * width * (0.16 + 0.34 * k + float(rng.uniform(-0.08, 0.08))) + n * float(rng.uniform(-170, 170))
                self.decals.append({"mat": RUBBLE_DECALS + ("MI_BerlinRubbleDecal_11_SettsTornUp" if k != 1 else "MI_BerlinRubbleDecal_09_AshSoot"), "kind": "spill", "x": round(q[0], 1), "y": round(q[1], 1),
                                    "size": round(float(rng.uniform(620, 980))), "yaw": round(float(rng.uniform(0, 360)), 1)})
            if min(math.hypot(*(mid - np.array(g_point(self.g, h), float))) for h in ("hq_1", "hq_2", "hq_soviet")) < 5600.0:      # nothing but paint inside a base
                continue
            for _ in range(int(width / 170.0)):
                q = a + t * float(rng.uniform(0, width)) + n * float(rng.normal(0, 130))
                self.yard_items.append([ENV + "Paris/Streets/Meshes/SM_Paris_Debris_Stone_%d" % rng.integers(0, 2), round(q[0]), round(q[1]), round(float(rng.uniform(0, 360)), 1), round(float(rng.uniform(0.45, 0.8)), 2)])
        return out

    def soviet_yard(self):
        """The enemy's base looks used: the torn rail, oil and wheel marks inside; stores, drums, nets and wire on the rim outside 52 m."""
        g, rng, c = self.g, np.random.default_rng(1943), np.array(g_point(self.g, "hq_soviet"), float)
        slope = math.atan(0.12)
        self.rail_wreck = [round(c[0] - 200.0 * math.cos(slope), 1), round(c[1] - 200.0 * math.sin(slope) + 2300.0, 1), 0.0, round(math.degrees(slope), 1)]
        self.decals = [d for d in self.decals if not (d["kind"] == "spill" and math.hypot(d["x"] - self.rail_wreck[0], d["y"] - self.rail_wreck[1]) < 900.0)]
        mark = lambda mat, x, y, size, yaw, kind: self.decals.append({"mat": mat, "kind": kind, "x": round(x, 1), "y": round(y, 1), "size": round(size), "yaw": round(yaw, 1)})
        mark(DECALS + "CraterDirt/MI_Decal_Crater_Dirt_03", self.rail_wreck[0], self.rail_wreck[1], 1150.0, 40.0, "crater")
        worn = noise(651, 4.0)
        torn = noise(654, 9.0) + 0.45 * noise(655, 4.0)
        for stand, (cx, cy, nx, ny) in enumerate(((-2600.0, -900.0, 8, 6), (900.0, -2700.0, 7, 7), (2700.0, 200.0, 6, 8))):    # three vehicle stands of cast slabs: whole in the middle, broken out to a ragged edge
            for i in range(nx):
                for j in range(ny):
                    u, v = (i - nx / 2.0 + 0.5) / (nx / 2.0), (j - ny / 2.0 + 0.5) / (ny / 2.0)
                    x, y = c[0] + cx + (i - nx / 2.0 + 0.5) * 306.0, c[1] + cy + (j - ny / 2.0 + 0.5) * 306.0
                    out = max(abs(u), abs(v)) ** 3 + 0.45 * worn[self.rc(x, y)] + float(rng.normal(0, 0.12))
                    if ROUND8 and stand > 0:                                                         # two of the three broke up: about half their slabs are gone, in one ragged piece
                        out += 1.1 * float(np.clip(torn[self.rc(x, y)] + 0.35, 0.0, 0.8))
                    if out < 0.72:
                        self.slabs.append([round(x, 1), round(y, 1), round(float(np.clip(1.25 * out, 0.0, 1.0)), 2)])
            for _ in range(3):                                                                             # oil and burnt fuel where the engines stood
                q = c + (cx + float(rng.uniform(-750, 750)), cy + float(rng.uniform(-650, 650)))
                mark(RUBBLE_DECALS + "MI_BerlinRubbleDecal_09_AshSoot", q[0], q[1], float(rng.uniform(380, 760)), float(rng.uniform(0, 360)), "spill")
        gate = min((np.asarray(e[1], float) for e in g.exits), key=lambda e: np.hypot(*(e - c)))
        gate = c + (gate - c) / np.hypot(*(gate - c)) * 6500.0
        self.gate = [round(float(v)) for v in gate]
        lanes = [[gate, c + (0.0, -4300.0), c + (900.0, -2700.0), c + (-400.0, -900.0), c + (-2600.0, -900.0)], [c + (900.0, -2700.0), c + (1500.0, -900.0), c + (2700.0, 200.0)]]
        d = np.minimum.reduce([g.dist_line([list(map(float, q)) for q in pts]) for pts in lanes])
        g.wheel_lanes = smoothstep(330.0, 130.0, np.abs(d + 60.0 * noise(652, 5.0))) * smoothstep(-1.3, -0.5, noise(653, 6.0))
        mil = ENV + "DestructableEnvActor/Military/"
        put = lambda bp, q, yaw, kind="Stores": (self.actors.append({"bp": bp, "x": round(float(q[0]), 1), "y": round(float(q[1]), 1), "yaw": round(float(yaw) % 360.0, 1), "scale": 1.0, "kind": kind}))
        ring = lambda a, r: c + r * np.array([math.cos(math.radians(a)), math.sin(math.radians(a))])
        exits = g.exits + [np.asarray(self.g.path(p).pts, float).tolist() for p in ("champs", "kleber", "quay_n", "bir")]
        lane = np.minimum.reduce([g.dist_line(e) for e in exits])
        made, wire = 0, 0
        for a in rng.permutation(np.arange(0.0, 360.0, 9.0)):                                               # eight dumps
            q = ring(a, float(rng.uniform(5750.0, 6100.0)))
            if made >= 8 or not self.play[self.rc(*q)] or lane[self.rc(*q)] < 900.0 or not self.free(q[0], q[1], 420, 420, a, 30.0):
                continue
            u = np.array([-math.sin(math.radians(a)), math.cos(math.radians(a))])
            put(ENV + "Prypyat/Airfield/Blueprints/BP_Prypyat_FuelDrums", q - 260.0 * u, a + 15.0)
            put(ENV + "Prypyat/Airfield/Blueprints/BP_Prypyat_FuelDrums", q - 60.0 * u + 150.0 * (q - c) / np.hypot(*(q - c)), a + 80.0)
            put(mil + "MissileStacks/BP_Military_Dest_MissileStack_%d" % (made % 5 + 1), q + 220.0 * u, a + 90.0)
            if made % 2 == 0:
                put(mil + "BP_Military_Dest_Camonet", q + 40.0 * u, a)
            self.take(q[0], q[1], 420, 420, a, ruin=False)
            mark(RUBBLE_DECALS + "MI_BerlinRubbleDecal_09_AshSoot", q[0], q[1], 900.0, a, "spill")
            made += 1
        a = 0.0
        while a < 360.0:                                                                                    # wire: runs of three, then a gap a tank fits through
            for k in range(3):
                q = ring(a, 5480.0 + 60.0 * math.sin(math.radians(a * 7.0)))
                if self.play[self.rc(*q)] and lane[self.rc(*q)] > 800.0 and self.free(q[0], q[1], 90, 260, a, 20.0):
                    put(mil + "Barricades/BP_Military_Dest_BarbedWireLong", q, a, "Wire")
                    self.take(q[0], q[1], 90, 260, a, ruin=False)
                    wire += 1
                a += 5.9
            a += 9.0
        return made, wire

    def round6_last(self):
        """No skirt of rubble where a belt wall has sunk away.  Hard blocks lose the flat pink core of the Berlin kit; every wall gets a colder, greyer stone (tan stone in blue shade looked green)."""
        gone = {(e[1], e[2]) for e in self.backdrop if "Meshes" in e[0] and e[5] > (120.0 if any(k in e[0] for k in ("F5_", "F7_", "F8_", "B2_")) else 420.0)}
        self.backdrop = [e for e in self.backdrop if "Footprints" not in e[0] or (e[1], e[2]) not in gone]
        for k, e in enumerate(self.ruins):
            if e["piece"] in ("B7_WallCore", "E3_CoreRow"):
                e["piece"], e["sink"] = ("H_B2_CollapsedBlock", "H_B1_BurnedShell")[k % 2], 40.0
            if e["piece"].startswith("H_"):
                shade = sum(e["tint"]) / 3.0
                e["tint"], e["desat"] = [round(shade * 1.045, 3), round(shade * 0.965, 3), round(shade * 0.975, 3)], 0.72

    # ---- round 7 ------------------------------------------------------------------------------------------------
    def clean_bases(self):
        """What a player sees first: no kerb stones within 55 m of a player's HQ, each decal picture once inside 52 m, the middle 25 m free."""
        bases, kerbs, count = [g_point(self.g, "hq_1"), g_point(self.g, "hq_2")], len(self.kerbs), len(self.decals)
        self.kerbs = [k for k in self.kerbs if all(math.hypot(k[0] - x, k[1] - y) > 5500.0 for x, y in bases)]
        for x, y in bases:
            seen, gone = set(), []
            for d in sorted(self.decals, key=lambda e: -math.hypot(e["x"] - x, e["y"] - y)):          # the outermost of each picture stays
                r = math.hypot(d["x"] - x, d["y"] - y)
                if r < 5200.0 + d["size"] / 2.0:
                    if r < 2500.0 + d["size"] / 2.0 or d["mat"] in seen:
                        gone.append(id(d))
                    seen.add(d["mat"])
            self.decals = [d for d in self.decals if id(d) not in gone]
        return kerbs - len(self.kerbs), count - len(self.decals)

    def invalides_cover(self):
        """The crown at the Invalides was an empty yard: two sandbag rows and two fallen column drums 10.8 m from the flag with 10 m between them, and a broken waist-high wall
        between the two cannon rows with a 7 m gate.  Tanks crush the wall and the bags; the drums stay, with room to turn on every side."""
        (cx, cy), drums = g_point(self.g, "crown_invalides"), ENV + "Paris/ArcInvalides/BP_Paris_Inv_ColumnDrums_"
        self.actors = [a for a in self.actors if not (a["kind"] == "Cover" and math.hypot(a["x"] + 10932.1, a["y"] - 7165.7) < 5.0)]      # the crescent stood where the wall runs now
        ring = ((45.0, CATA + "Sandbags"), (135.0, drums + "A"), (225.0, CATA + "Sandbags"), (315.0, drums + "B"))
        wall = ((-10620.0, 6770.0, 4.0, "01_WallRun"), (-10560.0, 7350.0, -3.0, "01_WallRun"), (-10590.0, 8650.0, 2.0, "06_Breastwork"), (-10540.0, 9240.0, -5.0, "01_WallRun"))
        spots = [(cx + 1080.0 * math.cos(math.radians(a)), cy + 1080.0 * math.sin(math.radians(a)), a + turn, bp) for (a, bp), turn in zip(ring, (6.0, 70.0, -8.0, 95.0))]
        for x, y, yaw, bp in spots + [(x, y, yaw, WALLS + name) for x, y, yaw, name in wall]:
            self.actors.append({"bp": bp, "x": round(x, 1), "y": round(y, 1), "yaw": round(yaw % 360.0, 1), "scale": 1.0, "kind": "Cover"})
        return len(spots) + len(wall)

    def move(self, e, dx, dy, moved):
        """A ruin with its skirt; noted for the teams that put fires and sounds there."""
        old = (e["x"], e["y"])
        e["x"], e["y"] = round(e["x"] + dx, 1), round(e["y"] + dy, 1)
        for f in self.feet:
            if (f[1], f[2]) == old:
                f[1], f[2] = e["x"], e["y"]
        self.take(e["x"], e["y"], *KIT[e["piece"]], e["yaw"])
        moved.append({"what": e["piece"], "old": list(old), "new": [e["x"], e["y"]]})

    def close_courts(self, moved):
        """Between the party wall and the back of the court a slit of 2 to 4 m stayed open: squads passed, tanks did not.  The back now joins the wall; the other side of the court stays open."""
        count, sides = 0, [e for e in self.ruins if e["kind"] == "back" and "PartyWall" in e["piece"]]
        for e in [e for e in self.ruins if e["kind"] == "back" and "PartyWall" not in e["piece"]]:
            a = math.radians(e["yaw"])
            f, u, (hx, hy) = np.array([-math.cos(a), -math.sin(a)]), np.array([math.sin(a), -math.cos(a)]), KIT[e["piece"]]      # f: towards the front of the house
            best = None
            for w in sides:
                d = np.array([w["x"] - e["x"], w["y"] - e["y"]])
                gap = float(d @ f) - KIT[w["piece"]][1] - hx
                if abs(float(d @ u)) < hy + KIT[w["piece"]][0] and 0.0 < gap < 600.0 and (best is None or gap < best):
                    best = gap
            if best is not None:
                self.move(e, *(f * (best + 25.0)), moved)
                count += 1
        return count

    def cata_rims(self):
        """The three catacomb entrances end in a clean round plate (radius 7.4 m, their package).  Low rubble in uneven groups breaks that edge,
        with bare stretches between, and a little soot.  Placed last (paris_dress_place.step_rims): the living package's fan and pump go first."""
        rng = np.random.default_rng(1975)
        street, heap = ENV + "Paris/Streets/Meshes/SM_Paris_", HAUS + "Meshes/SM_ParisHaus_Heap_S"
        self.rims = []
        for name in ("nest_arc", "nest_tower", "nest_invalides"):
            cx, cy = g_point(self.g, name)

            def put(mesh, a, r, scale, sink):
                if abs((a - 90.0 + 180.0) % 360.0 - 180.0) < 14.0:                       # the pipe leaves here
                    return
                if mesh.endswith("Remnant_Stones"):                                       # a slab up to 2.9 m from its middle: it must not reach over the open shaft
                    scale = min(scale, (r - 500.0) / 290.0)
                if r < 560.0 or scale < 0.2:
                    return
                x, y = cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a))
                self.rims.append([mesh, round(x), round(y), round(self.ground(x, y) - sink, 1), round(float(rng.uniform(0, 360)), 1), round(scale, 2)])

            for k in range(5):
                a = 72.0 * k + float(rng.uniform(-16, 16))
                r = 750.0 + float(rng.uniform(-20, 60))
                self.decals.append({"mat": RUBBLE_DECALS + "MI_BerlinRubbleDecal_09_AshSoot", "kind": "spill", "x": round(cx + r * math.cos(math.radians(a)), 1), "y": round(cy + r * math.sin(math.radians(a)), 1),
                                    "z": round(self.ground(cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a))), 1), "size": round(float(rng.uniform(600, 1000))), "yaw": round(float(rng.uniform(0, 360)), 1)})
                for _ in range(int(rng.integers(2, 5))):                                  # one group: heaps of half a metre and their stones
                    scale = float(rng.uniform(0.24, 0.46))
                    put(heap, a + float(rng.normal(0, 9)), 745.0 + float(rng.normal(0, 40)), scale, 55.0 * scale)
                for _ in range(9):
                    put(street + str(rng.choice(["Debris_Stone_0", "Debris_Stone_1", "Remnant_Stones"], p=[0.4, 0.35, 0.25])), a + float(rng.normal(0, 17)), 750.0 + float(rng.normal(0, 85)), float(rng.uniform(0.8, 1.9)), 4.0)
        return len(self.rims)

    ROOFS = (("A", 285.0, 408.0), ("B", 224.0, 304.0), ("C", 190.0, 323.0))      # SM_Paris_RoofFall_*, half size (blender/gen_roofs.py)

    def roofs(self, want=110):
        """Fallen zinc roofs, for about one front in four.  Only on ground where the measured navigation of round 7 lets nobody walk (closed courts, burnt shells), because they have
        no collision, and on the ground, not on walls: a front sinks away when it is shot down, and a roof on it would hang in the air."""
        with np.load(os.path.join(tg.ROOT, "Saved", "Paris", "terrain", "men_r7.npz")) as data:
            men = data["men"]                                                      # rows y -35000.., columns x -22500.., 50 cm; True = infantry walks here
        rng, made, count = np.random.default_rng(1853), [], {}
        rows, cols = np.nonzero(~men)
        with open(os.path.join(tg.ROOT, "Saved", "Paris", "terrain", "others_r8.json")) as f:       # places of the other packages on the saved map
            others = [p[1:3] for p in json.load(f)]
        keep_off = [g_point(self.g, n) for n in ("hq_1", "hq_2", "hq_soviet", "nest_arc", "nest_tower", "nest_invalides")]
        places = np.array([(e["x"], e["y"], e["yaw"]) for e in self.ruins])
        for k in rng.permutation(len(rows)):
            if len(made) >= want:
                break
            x, y = -22500.0 + 50.0 * cols[k] + 25.0, -35000.0 + 50.0 * rows[k] + 25.0
            if any(abs(x - a) + abs(y - b) < 1400.0 for a, b in made) or self.g.at(self.g.river_dist, x, y) < 5200.0 or any(math.hypot(x - a, y - b) < 2500.0 for a, b in keep_off):
                continue
            if min(math.hypot(x - a, y - b) for a, b in others) < 480.0:                 # a fire, a tent or a tree of another package stands here
                continue
            d = np.hypot(places[:, 0] - x, places[:, 1] - y)
            if d.min() > 1500.0:                                                   # no house near: this is a crater, a monument or the edge
                continue
            for name, hx, hy in self.ROOFS:
                yaw = float(places[int(d.argmin()), 2]) + float(rng.choice([0.0, 180.0])) + float(rng.normal(0.0, 9.0))
                ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
                u, v = np.meshgrid(np.arange(-hx + 25.0, hx, 50.0), np.arange(-hy + 25.0, hy, 50.0))
                cc, rr = np.floor((x + u * ca - v * sa + 22500.0) / 50.0).astype(int), np.floor((y + u * sa + v * ca + 35000.0) / 50.0).astype(int)
                if cc.min() < 0 or rr.min() < 0 or cc.max() >= men.shape[1] or rr.max() >= men.shape[0] or men[rr, cc].mean() > 0.05:
                    continue
                sl, m = self.cells(x, y, hx, hy, yaw)
                if (self.ruin_mask[sl] & m).sum() > 0.72 * m.sum():                  # mostly inside walls: nothing to see
                    continue
                self.yard_items.append([ENV + "Paris/Terrain/Meshes/SM_Paris_RoofFall_" + name, round(x), round(y), round(yaw, 1), round(float(rng.uniform(0.92, 1.08)), 2)])
                made.append((x, y)); count[name] = count.get(name, 0) + 1
                break
        self.roof_spots = made
        return count

    def calm_decals(self):
        """Plaster dust looks like a chalk circle on dark paving: gone.  The brick fan has one straight side that belongs against a wall: on a street a strip of masonry lies there instead."""
        before, swapped = len(self.decals), 0
        self.decals = [d for d in self.decals if not d["mat"].endswith("_04_PlasterDust")]
        for d in self.decals:
            if d["mat"].endswith("_00_BrickSpillFan") and self.g.road_out[self.rc(d["x"], d["y"])] < 150.0:
                d["mat"], swapped = d["mat"].replace("_00_BrickSpillFan", "_02_MasonryStrip"), swapped + 1
        return "%d dust circles gone, %d brick fans on streets exchanged" % (before - len(self.decals), swapped)

    def calm_heaps(self):
        """The star-shaped heap stood 770 times in the belt, up to twice its size.  Now 0.8 to 1.3, sunk by a third to a half, every fifth gone, and four other shapes between them."""
        rng, out, before = np.random.default_rng(1871), [], sum("_Heap_" in e[0] for e in self.backdrop)
        berlin = ENV + "Berlin/RuinKit/Meshes/SM_BerlinRuin_"
        for m, x, y, yaw, s, sink in self.backdrop:
            if "_Heap_" not in m:
                out.append([m, x, y, yaw, s, sink])
                continue
            r = rng.random()
            if r < 0.20:
                continue
            s = round(float(rng.uniform(0.8, 1.3)), 2)
            if r < 0.62:
                out.append([m, x, y, yaw, s, round(float(rng.uniform(0.3, 0.5)) * HEAP_HEIGHT[m[-1]] * s)])
            elif r < 0.74:
                out.append([berlin + "E6_HeapFin_" + ("A" if rng.random() < 0.5 else "B"), x, y, yaw, s, round(float(rng.uniform(40.0, 110.0)))])
            elif r < 0.84:
                out.append([berlin + "B8_DebrisBed", x, y, yaw, s, 10.0])
            elif r < 0.94:
                out.append([HAUS + "Meshes/SM_ParisHaus_F7_Stub8", x, y, yaw, 1.0, round(float(rng.uniform(80.0, 220.0)))])
            else:
                out.append([HAUS + "Meshes/SM_ParisHaus_B2_CollapsedBlock", x, y, yaw, 1.0, round(float(rng.uniform(150.0, 260.0)))])
        self.backdrop = out
        return "%d -> %d" % (before, sum("_Heap_" in e[0] for e in out))

    def fill_ends(self):
        """The river ends again: the bridge halves stay, behind them fallen walls instead of a hill of heaps, and rubble over the straight cut of the sludge."""
        g, rng, haus = self.g, np.random.default_rng(1910), HAUS + "Meshes/SM_ParisHaus_"
        out, pts = [e for e in self.ends if "Concorde" in e[0]], np.asarray(g.river, float)
        for sign in (1.0, -1.0):
            y = sign * SLUDGE_END
            k = next(i for i in range(len(pts) - 1) if min(pts[i][1], pts[i + 1][1]) <= y <= max(pts[i][1], pts[i + 1][1]))
            a, b = pts[k], pts[k + 1]
            c, t = a + (b - a) * (y - a[1]) / (b[1] - a[1]), (b - a) / np.hypot(*(b - a))
            t = t if t[1] * sign > 0 else -t                                              # points out of the map
            across = np.array([-t[1], t[0]])
            along = math.degrees(math.atan2(across[1], across[0]))

            def put(mesh, u, v, low, pitch=0.0, yaw=None, scale=1.0):
                q = c + across * u + t * v
                if abs(q[1]) < 43300.0:
                    out.append([mesh, round(q[0]), round(q[1]), round(self.ground(*q) + low), round(pitch, 1), round(float(rng.uniform(0, 360)) if yaw is None else yaw, 1), round(scale, 2)])
            for row, off in ((0, -260.0), (1, 330.0)):                                       # silt and stones across the cut, ragged towards the river
                for u in np.arange(-3950.0, 3951.0, 620.0):
                    put(ENV + "Berlin/RuinKit/Meshes/SM_BerlinRuin_B8_DebrisBed", u + float(rng.uniform(-170, 170)) + 310.0 * row, off + float(rng.uniform(-330, 260)), -30.0, scale=float(rng.uniform(0.95, 1.3)))
            for _ in range(26):                                                              # walls that fell flat or lean
                name, lean = str(rng.choice(["F5_FacadeLow12", "F8_Stub14", "P2_PartyWallLow", "F4_Facade8", "F7_Stub8"])), float(rng.uniform(58.0, 84.0))
                put(haus + name, float(rng.uniform(-3700, 3700)), float(rng.uniform(300, 3300)), float(rng.uniform(20.0, 140.0)), lean * (1.0 if rng.random() < 0.5 else -1.0), along + float(rng.normal(90.0, 40.0)))
            for v, low in ((2900.0, -60.0), (4200.0, 40.0), (5200.0, 90.0)):                 # collapsed houses, row by row up to the street
                for u in np.arange(-3600.0, 3601.0, 1450.0):
                    put(haus + "B2_CollapsedBlock", u + float(rng.uniform(-260, 260)), v + float(rng.uniform(-300, 300)), low + float(rng.uniform(-60, 60)), yaw=along + float(rng.normal(0.0, 25.0)) + 90.0 * int(rng.integers(0, 4)), scale=float(rng.uniform(0.95, 1.2)))
            for _ in range(18):
                put(haus + ("Heap_L" if rng.random() < 0.4 else "Heap_S"), float(rng.uniform(-3800, 3800)), float(rng.uniform(100, 4800)), -float(rng.uniform(60, 130)), scale=float(rng.uniform(0.8, 1.3)))
        self.ends = out
        return len(out)

    def thin_spills(self):
        """Round 5: spill decals on ground that is rubble anyway are not seen, but each one is an actor."""
        rubble = soft(self.ruin_mask, 6) > 0.5
        gone = [d for d in self.decals if d["kind"] == "spill" and d["size"] < 1000 and rubble[self.rc(d["x"], d["y"])]]
        self.decals = [d for d in self.decals if d not in gone]
        return len(gone)

    def river_ends(self):
        """The river leaves the map under a fallen bridge: two halves of the Concorde bridge lie broken in the bed, with rubble round
        and behind them until the channel is full. Seen only, no collision (45 m outside is the end of the landscape)."""
        g, rng, out = self.g, self.rng, []
        kit = ENV + "Paris/Seine/Meshes/SM_PSeine_Concorde_"
        pts = np.asarray(g.river, float)
        for sign in (1.0, -1.0):
            y = sign * 37400.0
            k = next(i for i in range(len(pts) - 1) if min(pts[i][1], pts[i + 1][1]) <= y <= max(pts[i][1], pts[i + 1][1]))
            a, b = pts[k], pts[k + 1]
            c = a + (b - a) * (y - a[1]) / (b[1] - a[1])
            t = (b - a) / np.hypot(*(b - a))
            across = np.array([-t[1], t[0]]) * (1.0 if -t[1] > 0 else -1.0)          # points north
            yaw = math.degrees(math.atan2(across[1], across[0]))
            for side, pitch, twist in ((-1.0, -9.5, 4.0), (1.0, -12.0, -7.0)):          # the near end on its bank, the far end down in the silt
                half = 4700.0 * math.cos(math.radians(pitch))
                q = c + across * side * (4350.0 - half) + t * side * 260.0
                z = 4700.0 * math.sin(math.radians(pitch)) + 15.0
                for part in ("Structure", "Deck"):
                    out.append([kit + part, round(q[0]), round(q[1]), round(z), pitch, round(yaw + (180.0 if side > 0 else 0.0) + twist, 1), 1.0])
            for i in range(95):
                behind = i >= 40
                u, v = float(rng.uniform(-3900, 3900)), float(rng.uniform(700, 5200) if behind else rng.normal(0.0, 700.0))
                q = c + across * u + t * (v if t[1] * sign > 0 else -v)
                if abs(q[1]) > 43300.0:
                    continue
                size = float(rng.uniform(1.6, 3.4) if behind else rng.uniform(0.9, 2.1))
                out.append([HAUS + "Meshes/SM_ParisHaus_" + ("Heap_L" if rng.random() < 0.7 else "Heap_S"), round(q[0]), round(q[1]),
                            round(self.ground(*q) - 40.0), float(rng.uniform(-6, 6)), float(rng.uniform(0, 360)), round(size, 2)])
            for i in range(9):                                                        # low walls on top of the fill, so the gap closes
                q = c + across * float(rng.uniform(-3700, 3700)) + t * (1.0 if t[1] * sign > 0 else -1.0) * float(rng.uniform(3600, 5400))
                if abs(q[1]) < 43300.0:
                    out.append([HAUS + "Meshes/SM_ParisHaus_" + self.choice(["F8_Stub14", "F5_FacadeLow12", "B2_CollapsedBlock"]), round(q[0]), round(q[1]),
                                round(self.ground(*q) - 120.0), 0.0, float(rng.uniform(0, 360)), 1.0])
        self.ends = out
        return len(out)

    def plaza(self):
        """Cracks and broken slabs on the Tower square, running out from the sunken corner."""
        rng, (sx, sy, sr) = self.rng, tg.SUNK
        for k in range(9):
            a = 2.0 * math.pi * k / 9.0 + float(rng.uniform(-0.25, 0.25))
            r = sr * float(rng.uniform(0.75, 1.35))
            self.decal(CRACKS, sx + r * math.cos(a), sy + r * math.sin(a), float(rng.uniform(900, 1500)), yaw=math.degrees(a), kind="spill")
        for _ in range(16):
            x, y = float(rng.uniform(-12200, -3000)), float(rng.uniform(-9200, 900))
            self.decal(CRACKS, x, y, float(rng.uniform(600, 1300)), kind="spill")
        for _ in range(5):
            a, r = float(rng.uniform(0, 6.28)), sr * float(rng.uniform(0.2, 0.8))
            self.decal(["MI_BerlinRubbleDecal_12_PavingSlabs"], sx + r * math.cos(a), sy + r * math.sin(a), float(rng.uniform(700, 1200)),
                       kind="spill", root=RUBBLE_DECALS)
        return 30

    # ---- ground under the ruins ---------------------------------------------------------------------------------
    def seat(self):
        """Levels the ground under each piece to its mean height, blended out over 3 m, clear of the carriageways."""
        g = self.g
        num, den, top = np.zeros(SHAPE), np.zeros(SHAPE), np.zeros(SHAPE)
        for x, y, hx, hy, yaw in self.level:
            reach = math.hypot(hx, hy) + 420.0
            r0, c0 = self.rc(x + reach, y - reach)
            r1, c1 = self.rc(x - reach, y + reach)
            sl = (slice(r0, r1 + 1), slice(c0, c1 + 1))
            dx, dy = g.X[sl] - x, g.Y[sl] - y
            ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            d = np.hypot(np.maximum(np.abs(dx * ca + dy * sa) - hx, 0.0), np.maximum(np.abs(-dx * sa + dy * ca) - hy, 0.0))
            w = smoothstep(300.0, 0.0, d)
            target = float(g.Z[sl][d <= 0.0].mean()) if (d <= 0.0).any() else float(g.Z[self.rc(x, y)])
            num[sl] += w * target
            den[sl] += w
            top[sl] = np.maximum(top[sl], w)
        weight = top * smoothstep(0.0, 160.0, g.road_out) * (g.river_dist > 4100.0)
        g.Z = g.Z * (1.0 - weight) + np.where(den > 1e-6, num / np.maximum(den, 1e-6), 0.0) * weight

    def low_z(self, x, y, hx, hy, yaw):
        sl, m = self.cells(x, y, hx, hy, yaw)
        z = self.g.Z[sl][m]
        return float(np.percentile(z, 25)) if z.size else float(self.g.Z[self.rc(x, y)])

    def ground(self, x, y):
        g = self.g
        fx, fy = (tg.SIZE_X / 2.0 - x) / 100.0, (y + tg.SIZE_Y / 2.0) / 100.0
        return float(ndimage.map_coordinates(g.Z, [[fx], [fy]], order=1, mode="nearest")[0])

    # ---- round 8: the last word on pieces without collision -----------------------------------------------------------
    def under(self, mesh, x, y, yaw, scale, n=11):
        """World points under the box of a piece, their ground height, and the share of them on ground that one of the four navigation meshes reaches (a tree or a lamp: its trunk only)."""
        b = self.boxes[mesh]
        if "TreeDead" in mesh or "LampSingle" in mesh:
            b = [-40.0, -40.0, b[2], 40.0, 40.0, b[5]]
        u, v = np.meshgrid(np.linspace(b[0], b[3], n) * scale, np.linspace(b[1], b[4], n) * scale)
        ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        px, py = (x + u * ca - v * sa).ravel(), (y + u * sa + v * ca).ravel()
        g = self.g
        z = ndimage.map_coordinates(g.Z, [(tg.SIZE_X / 2.0 - px) / 100.0, (py + tg.SIZE_Y / 2.0) / 100.0], order=1, mode="nearest")
        cc, rr = np.floor((px + 22500.0) / 50.0).astype(int), np.floor((py + 35000.0) / 50.0).astype(int)
        ok = (cc >= 0) & (rr >= 0) & (cc < self.walk.shape[1]) & (rr < self.walk.shape[0])
        open_ = np.zeros(ok.shape)
        open_[ok] = self.walk[rr[ok], cc[ok]]
        return px, py, z, float(open_.mean()), b[5] * scale

    def settle8(self):
        """Nothing higher than 1 m without collision on ground where a unit walks; no roof in the air: it is tilted to its slope, or left out; no small piece within 5 m of the living set;
        no twins among the heaps; heaps over the last straight cuts.  Works on the finished lists, so all random numbers and all other pieces stay as they were."""
        w = os.path.join(tg.ROOT, "Saved", "Paris", "terrain", "")
        with np.load(w + "walk4_r8.npz") as data:
            self.walk = data["walk"].astype(float)                                 # 50 cm cells, open for at least one of the four meshes
        with open(w + "mesh_boxes_r8.json") as f:
            self.boxes = json.load(f)
        with open(w + "living_places_r8.json") as f:
            living = [p[1:3] for p in json.load(f)]
        with open(w + "others_r8.json") as f:
            others = np.array([p[1:3] for p in json.load(f)], float)
        kept, gone, tilted, stepped_roofs = [], {}, 0, 0

        def drop(e, why):
            key = "Roof" if "RoofFall" in e[0] else e[0].split("SM_Paris_")[-1].split("SM_ParisHaus_")[-1]
            gone.setdefault(why, {}).setdefault(key, 0)
            gone[why][key] += 1

        def lay(mesh, x, y, yaw, scale, most, rest=45.0, steepest=27.0):
            """The piece on the plane through the ground under it: [mesh, x, y, yaw, scale, lift, pitch, roll], or None when it is too steep or hangs."""
            px, py, z = self.under(mesh, x, y, yaw, scale)[:3]
            a = np.stack([px - x, py - y, np.ones(px.size)], axis=1)
            gx, gy, c = np.linalg.lstsq(a, z, rcond=None)[0]
            air = float((a @ (gx, gy, c) - z).max())
            sink = min(max(air - 12.0, 0.0), most)
            if air - sink > rest or math.degrees(math.atan(math.hypot(gx, gy))) > steepest:
                return None
            f = np.array([math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0.0])
            f[2] = gx * f[0] + gy * f[1]
            f /= np.linalg.norm(f)
            side = np.cross(np.array([-gx, -gy, 1.0]) / math.sqrt(gx * gx + gy * gy + 1.0), f)
            pitch = math.degrees(math.asin(f[2]))
            roll = math.degrees(math.asin(np.clip(-side[2] / math.cos(math.radians(pitch)), -1.0, 1.0)))
            return [mesh, x, y, yaw, scale, round(c - self.ground(x, y) - sink, 1), round(pitch, 1), round(roll, 1)]

        def seat_roof(mesh, x, y, yaw, scale):
            """At its place, or up to 3.5 m beside it and a little turned."""
            for r, turn in ((r, t) for r in (0.0, 80.0, 160.0, 250.0, 350.0) for t in (0.0, 12.0, -12.0, 90.0)):
                for k in range(1 if r == 0.0 else 12):
                    qx, qy, qyaw = round(x + r * math.cos(k * math.pi / 6.0)), round(y + r * math.sin(k * math.pi / 6.0)), round(yaw + turn, 1)
                    if r > 0.0 and np.hypot(others[:, 0] - qx, others[:, 1] - qy).min() < 480.0:
                        continue
                    if self.under(mesh, qx, qy, qyaw, scale)[3] <= 0.05:
                        e = lay(mesh, qx, qy, qyaw, scale, 40.0)
                        if e:
                            return e, r > 0.0 or turn != 0.0
            return None, False
        for e in self.yard_items:
            mesh, x, y, yaw, scale = e
            px, py, z, share, top = self.under(mesh, x, y, yaw, scale)
            if "RoofFall" in mesh:
                new, other = seat_roof(*e)
                if new is None:
                    drop(e, "no level closed place"); continue
                kept.append(new); tilted += 1; stepped_roofs += other
                continue
            if top > 100.0 and share > 0.05:
                drop(e, "walkable"); continue
            if any(math.hypot(x - a, y - b) < 500.0 for a, b in living):
                drop(e, "living"); continue
            if float((self.ground(x, y) - z).max()) > 45.0:
                new = lay(mesh, x, y, yaw, scale, 8.0)
                if new is None:
                    drop(e, "in the air"); continue
                kept.append(new); tilted += 1
                continue
            kept.append(e)
        self.yard_items = kept

        # the edge: two sheets of debris in the air go; pieces that reach into walkable ground step out
        before = len(self.backdrop)
        self.backdrop = [e for e in self.backdrop if not any("DebrisBed" in e[0] and math.hypot(e[1] - a, e[2] - b) < 60.0 for a, b in ((23384, -3467), (642, -35638)))]
        sheets, stepped = before - len(self.backdrop), 0
        for e in self.backdrop + self.ends:
            if "SM_PSeine_" in e[0] or e[0] not in self.boxes:
                continue
            yaw, scale = (e[3], e[4]) if e in self.backdrop else (e[5], e[6])
            for _ in range(12):
                share, top = self.under(e[0], e[1], e[2], yaw, scale)[3:]
                if share <= 0.05 or top <= 100.0:
                    break
                if abs(e[1]) / 22500.0 > abs(e[2]) / 35000.0:
                    e[1] += int(math.copysign(80, e[1]))
                else:
                    e[2] += int(math.copysign(80, e[2]))
                stepped += 1

        # twins: the same heap at the same angle within 18 m
        rng, heaps, turned = np.random.default_rng(1977), [e for e in self.backdrop if "Heap" in e[0] or "DebrisBed" in e[0]], 0
        for _ in range(6):
            pairs = [(a, b) for i, a in enumerate(heaps) for b in heaps[i + 1:] if a[0] == b[0] and abs(a[1] - b[1]) < 1800.0 and math.hypot(a[1] - b[1], a[2] - b[2]) < 1800.0
                     and abs((a[3] - b[3] + 180.0) % 360.0 - 180.0) < 25.0]
            if not pairs:
                break
            for a, b in pairs:
                b[3] = round((b[3] + 130.0 + float(rng.uniform(-20, 20))) % 360.0, 1); turned += 1

        # low heaps over the staircase edge of the pavement at the west river end, over the cut quay road at the east edge and over the square end of the ballast
        heap, haus = "Heap_%s", HAUS + "Meshes/SM_ParisHaus_"
        for x, y, yaw, size, scale, sink in ((-4430, -36480, 118.0, "L", 1.0, 70), (-4225, -36080, 25.0, "S", 1.1, 55), (-3985, -35790, 200.0, "L", 0.85, 60), (-4560, -36800, 300.0, "S", 0.95, 45),
                                             (4560, 36500, 75.0, "S", 1.05, 50), (4010, 36560, 170.0, "L", 0.95, 75), (3480, 36540, 280.0, "S", 1.0, 40), (4840, 36060, 20.0, "S", 0.85, 45)):
            self.backdrop.append([haus + heap % size, x, y, yaw, scale, sink])
        stone = ENV + "Paris/Streets/Meshes/SM_Paris_"
        for x, y, r in ((4700, 36300, 0), (4250, 36420, 1), (3800, 36420, 2), (3520, 36330, 3), (4640, 35900, 4), (4760, 35560, 5)):
            self.backdrop.append([stone + ("Remnant_Stones" if r in (1, 4) else "Debris_Stone_%d" % (r % 2)), x, y, 57.0 * r, 0.8 if r in (1, 4) else 0.7, -21])
        for x, y, size, mat in ((4420, 36380, 900, "11_SettsTornUp"), (3700, 36400, 860, "11_SettsTornUp"), (4060, 36330, 820, "09_AshSoot")):
            self.decals.append({"mat": RUBBLE_DECALS + "MI_BerlinRubbleDecal_" + mat, "kind": "spill", "x": x, "y": y, "size": size, "yaw": round(float(rng.uniform(0, 360)), 1)})
        for x, y, yaw, scale in ((4830, -26800, 35.0, 0.62), (4905, -27020, 160.0, 0.5), (4890, -26560, 250.0, 0.46)):          # under 1 m high: a tank rolls over it
            self.yard_items.append([haus + "Heap_S", x, y, yaw, scale, -22.0, 0.0, 0.0])
        # heaps on the slope of the bank at the edge: tilted to it, a corner of the box may stand out 60 cm
        self.belt_lay, leaning = {}, 0
        for k, e in enumerate(self.backdrop):
            if e[0] not in self.boxes or not any(n in e[0] for n in ("_Heap_", "HeapFin", "DebrisBed", "TreeStump")):
                continue
            px, py, z = self.under(e[0], e[1], e[2], e[3], e[4])[:3]
            low = self.ground(e[1], e[2]) - 25.0 - e[5] + self.boxes[e[0]][2] * e[4]
            if float((low - z > 45.0).mean()) > 0.04:
                new = lay(e[0], e[1], e[2], e[3], e[4], 60.0, 90.0, 45.0)
                if new:
                    self.belt_lay[k] = new[5:]; leaning += 1
        return "left out %s, tilted %d, roofs %d (%d beside their place), sheets gone %d, steps outward %d, twins turned %d, edge heaps tilted %d" % (gone, tilted, sum("RoofFall" in e[0] for e in kept), stepped_roofs, sheets, stepped, turned, leaning)

    def leave_out(self):
        """Pieces taken out of the finished map or moved in it, named in left_out.json: [label, x, y, why] goes, [label, x, y, why, new x, new y, turn] moves.
        What goes stays in the lists as "out", because the CITY_ and MARK_ labels carry the list number and other teams' things hang on those labels.
        A ruin's rubble skirt goes with it."""
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "left_out.json")) as handle:
            wanted = json.load(handle)
        for label, x, y, _why, *new in wanted:
            kind, k = label.split("_", 1)[1][:-5], int(label[-4:])
            lists = (self.decals[k:k + 1],) if label.startswith("MARK_") else (self.actors[k:k + 1], self.ruins[k:k + 1])
            found = [e for part in lists for e in part if kind in (e["kind"], e.get("piece")) and math.hypot(e["x"] - x, e["y"] - y) < 5.0]
            assert len(found) == 1, (label, "is not at this place any more: the lists were renumbered, correct left_out.json")
            if new:
                found[0].update(x=float(new[0]), y=float(new[1]), yaw=(found[0]["yaw"] + new[2]) % 360.0)
                continue
            found[0]["out"] = True
            if "piece" in found[0]:
                feet = [f for f in self.feet if math.hypot(f[1] - x, f[2] - y) >= 50.0]
                assert len(feet) >= len(self.feet) - 1, label
                self.feet = feet
        return "%d out, %d moved" % (sum(len(w) == 4 for w in wanted), sum(len(w) > 4 for w in wanted))

    def write(self):
        for e in self.ruins:
            e["z"] = round(self.low_z(e["x"], e["y"], *KIT[e["piece"]], e["yaw"]) - e.pop("sink"), 1)
        for e in self.actors + self.decals:
            e["z"] = round(self.ground(e["x"], e["y"]), 1)
        feet = [[m, x, y, round(self.ground(x, y), 1), yaw, s, b] for m, x, y, yaw, s, b in self.feet]
        lie = getattr(self, "belt_lay", {})
        belt = [[m, x, y, round(self.ground(x, y) - 25.0 - sink + (lie[k][0] if k in lie else 0.0), 1), yaw, s] + ([0] + lie[k][1:] if k in lie else []) for k, (m, x, y, yaw, s, sink) in enumerate(self.backdrop)]
        kerbs = [[x, y, round(self.ground(x, y), 1), yaw] for x, y, yaw in self.kerbs]
        haze = []
        for f in self.g.spec.features:
            if f.raw.get("paris") == "nest":
                haze.append([f.points[0][0], f.points[0][1], round(self.g.nest_z[f.id], 1), 800.0])          # none at the heart: the purple turn is the mission's
        with open(os.path.join(tg.OUT, "Coop_Paris_dress.json"), "w") as handle:
            json.dump({"ruins": self.ruins, "actors": self.actors, "decals": self.decals, "feet": feet, "belt": belt, "kerbs": kerbs, "haze": haze, "ends": self.ends, "roads": self.roads,
                       **({"fills": [[x, y, round(self.ground(x, y), 1), yaw, width] for x, y, yaw, width in self.fills],
                           "pockets": [[x, y, hx, hy, round(self.ground(x, y), 1)] for x, y, hx, hy in self.pockets]} if self.fills else {}),
                       **({"obelisk": self.obelisk} if self.obelisk else {}),
                       **({"round": 8 if ROUND8 else 7 if ROUND7 else 6, "strips": [s[:3] + [round(self.ground(s[1], s[2]), 1)] + s[3:] for s in self.strips],
                           "exit_kerbs": [[x, y, round(self.ground(x, y), 1), yaw] for x, y, yaw in self.exit_stones],
                           "slabs": [[x, y, round(self.ground(x, y), 1), wear] for x, y, wear in self.slabs],
                           "rail_wreck": self.rail_wreck[:2] + [round(self.ground(*self.rail_wreck[:2]), 1), self.rail_wreck[3]]} if ROUND6 else {}),
                       **({"rims": self.rims} if getattr(self, "rims", None) else {}), **({"yards": [[e[0], e[1], e[2], round(self.ground(e[1], e[2]) - 4.0 + (e[5] if len(e) > 5 else 0.0), 1), e[3], e[4]] + ([0] + e[6:8] if len(e) > 5 else []) for e in self.yard_items]} if self.yard_items else {})}, handle)
        tall = [e["piece"] for e in self.ruins if any(math.hypot(e["x"] - x, e["y"] - y) < 2500 for x, y in FILM_LOW)]
        print("ruins near the two film points (tallest kit piece is 21 m): %d" % len(tall))

    def review(self):
        """The numbers the review of round 2 measured, on this layout: street walls, twins, corners, field distances, cover."""
        g = self.g
        wall, tall = np.zeros(SHAPE, dtype=bool), np.zeros(SHAPE, dtype=bool)
        for e in self.ruins:
            sl, m = self.cells(e["x"], e["y"], *KIT[e["piece"]], e["yaw"])
            wall[sl] |= m
            if HAUS_PIECES.get(e["piece"], {"height_cm": 0})["height_cm"] >= 1000:
                tall[sl] |= m
        near, near_tall = ndimage.distance_transform_edt(~wall) * 100.0, ndimage.distance_transform_edt(~tall) * 100.0
        square = g.look("cobble", "shelf") | (g.river_dist < 4300.0)
        for p in [q for q in g.spec.paths if q.kind == "road"]:
            hit = []
            for at, t in resample(p.pts, 200.0):
                for side in (-1.0, 1.0):
                    q = at + np.array([-t[1], t[0]]) * side * (p.width / 2.0 + 750.0)
                    if self.play[self.rc(*q)]:
                        hit.append((near[self.rc(*q)] < 750.0, near_tall[self.rc(*q)] < 750.0, not square[self.rc(*at)] and not square[self.rc(*q)]))
            h = np.array(hit)
            if len(h) and h[:, 2].any():
                print("street wall %-10s all %.0f%% (10 m+ %.0f%%), off squares, bases and bank %.0f%% (10 m+ %.0f%%)" % (
                    p.id, 100 * h[:, 0].mean(), 100 * h[:, 1].mean(), 100 * h[h[:, 2], 0].mean(), 100 * h[h[:, 2], 1].mean()))
        same = [min([math.hypot(e["x"] - f["x"], e["y"] - f["y"]) for f in self.ruins if f is not e and f["piece"] == e["piece"]] or [1e9]) for e in self.ruins]
        heights = [HAUS_PIECES[e["piece"]]["height_cm"] for e in self.ruins if e["piece"] in HAUS_PIECES]
        print("twins within 25 m: %d, 40 m: %d of %d; C2 corners %d; median height %.1f m" % (
            sum(d < 2500 for d in same), sum(d < 4000 for d in same), len(same), sum(e["piece"] == "H_C2_CornerLow" for e in self.ruins), np.median(heights) / 100))
        for name, (pts, half) in tg.LANES.items():
            d = g.dist_line(pts)
            hits = ["%s %.0f cm from the axis" % (a.get("bp", a.get("piece", "")).rsplit("/", 1)[-1], g.at(d, a["x"], a["y"])) for a in self.actors + self.ruins if g.at(d, a["x"], a["y"]) < half + 100.0]
            print("in the lane of", name, hits or "nothing")
        pt = lambda f: g.feature(f).points[0]
        for hq, fields in (("hq_1", ("radix_1", "metal_1")), ("hq_2", ("radix_2", "metal_2"))):
            print(hq, {f: "%.0f m" % (math.hypot(pt(hq)[0] - pt(f)[0], pt(hq)[1] - pt(f)[1]) / 100) for f in fields},
                  "cover in the home third", sum(a["kind"] in ("Cover", "Heaps") and a["y"] > 11700 and (a["x"] > 4500 if hq == "hq_2" else a["x"] < -3000) for a in self.actors))

    def preview(self):
        im = Image.open(os.path.join(tg.OUT, "preview.png")).convert("RGB")
        d = ImageDraw.Draw(im)
        px = lambda x, y: ((y + tg.SIZE_Y / 2.0) / 50.0, (tg.SIZE_X / 2.0 - x) / 50.0)
        def rect(x, y, hx, hy, yaw, fill):
            ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            d.polygon([px(x + u * ca - v * sa, y + u * sa + v * ca) for u, v in ((hx, hy), (hx, -hy), (-hx, -hy), (-hx, hy))], fill=fill)
        for m, x, y, yaw, s, _ in self.backdrop:
            piece = "H_" + m.split("ParisHaus_")[-1]
            if piece in KIT:
                rect(x, y, *KIT[piece], yaw, (110, 90, 90))
        for e in self.ruins:
            rect(e["x"], e["y"], *KIT[e["piece"]], e["yaw"], {"block": (205, 160, 110), "plot": (170, 190, 220), "hard": (230, 80, 70), "avenue": (250, 220, 120), "rim": (250, 220, 120), "front": (250, 170, 90), "back": (190, 120, 90)}[e["kind"]])
        colours = {"Trees": (60, 140, 50), "Cover": (240, 240, 80), "Wrecks": (60, 200, 230), "Resources": (220, 60, 230), "Heaps": (150, 120, 90), "Street": (250, 250, 250)}
        for a in self.actors:
            x, y = px(a["x"], a["y"])
            r = 7 if a["kind"] == "Heaps" else 4
            d.ellipse([x - r, y - r, x + r, y + r], fill=colours.get(a["kind"], (255, 130, 40)))
        im.save(os.path.join(tg.OUT, "preview_dress.png"))


class ImagePolygon:
    def __init__(self, pts):
        self.p = np.asarray(pts, float)

    def has(self, q):
        inside, j = False, len(self.p) - 1
        for i in range(len(self.p)):
            (xi, yi), (xj, yj) = self.p[i], self.p[j]
            if (yi > q[1]) != (yj > q[1]) and q[0] < (xj - xi) * (q[1] - yi) / (yj - yi) + xi:
                inside = not inside
            j = i
        return inside


def resample(points, step):
    """(point, unit tangent) every step cm along a polyline."""
    pts, out, carry = np.asarray(points, float), [], step * 0.5
    for a, b in zip(pts[:-1], pts[1:]):
        d = b - a
        length = float(np.hypot(*d))
        s = carry
        while s < length:
            out.append((a + d * s / length, d / length))
            s += step
        carry = s - length
    return out


def g_point(g, fid):
    return g.feature(fid).points[0]


def main():
    dress = Dress()
    g = dress.g
    print("resources", dress.resources())
    print("cover at crowns and bridge ends", dress.strongpoints())
    print("avenue fronts", dress.avenues())
    if ROUND5:
        print("obelisk", dress.monument())
        print("second fronts, side streets, (party walls, court backs)", dress.city_blocks())
    print("base rims", dress.rims())
    print("cover for player 2", dress.home_cover(), "block pieces", dress.city())
    print("trees, wrecks", dress.streets())
    print("street kit", dress.furnish(), "kerbs", len(dress.kerbs))
    print("champ de mars trees", dress.mars())
    print("cover", dress.cover())
    print("belt walls", dress.belt(), "tower square", dress.plaza())
    if ROUND5:
        print("things in the courts", dress.fill_courts())
        print("small spills on rubble taken away", dress.thin_spills())
    if ROUND6:
        print("kerb stones on the roads out", dress.exit_kerbs())
        print("stones at the Arc shaft", dress.shaft_rim())
        print("Soviet yard (stores, wire)", dress.soviet_yard(), "paving stones", dress.paving(), "foundation stones", dress.foundations())
    dress.seat()
    print("river ends", dress.river_ends())
    print("belt fill", dress.belt_fill())
    if ROUND6:
        dress.round6_last()
    print("craters", dress.craters())
    if ROUND7:
        print("bases: kerb stones and decals taken away", dress.clean_bases())
        print("belt heaps", dress.calm_heaps(), "river end pieces", dress.fill_ends())
        print("cover at the Invalides", dress.invalides_cover())
        dress.moved = []
        import paris_back_streets
        print("back streets and edge", paris_back_streets.build(dress))
        if ROUND8:
            print("far streets", paris_back_streets.far_life(dress))
        print("decals", dress.calm_decals(), "stones on the catacomb rims", dress.cata_rims())
        print("courts closed", dress.close_courts(dress.moved))
        # this stub stood between two slits (4.5 and 5.4 m) on the squads' way from player 2 to the metro: gone, so that both are wide open and the way stays as short as it was
        gone = [e for e in dress.ruins if e["piece"] == "H_F7_Stub8" and math.hypot(e["x"] - 7160.0, e["y"] - 18040.0) < 60.0]
        dress.ruins = [e for e in dress.ruins if e not in gone]
        dress.feet = [f for f in dress.feet if math.hypot(f[1] - 7160.0, f[2] - 18040.0) > 60.0]
        wall = [e for e in dress.ruins if e["piece"] == "H_P2_PartyWallLow" and math.hypot(e["x"] - 7231.8, e["y"] - 18711.6) < 60.0]
        for e in wall:
            dress.move(e, -110.0, 0.0, dress.moved)                                                          # 5.4 -> 6.5 m
        print("stubs taken away", len(gone), "walls moved", len(wall))
        path = os.path.join(tg.ROOT, "Saved", "Paris", "terrain", "gaps_r7.json")                 # written by gap_scan.py for one state of the city
        if os.environ.get("PARIS_FILLS") and os.path.exists(path):
            with open(path) as handle:
                dress.fills = json.load(handle)
            with open(path.replace("gaps_", "pockets_")) as handle:
                dress.pockets = json.load(handle)
        if ROUND8:
            print("fallen roofs", dress.roofs())
            print("road ends", dress.road_ends())
        print("gaps filled", len(dress.fills), "boxes over closed courts", len(dress.pockets))
        with open(os.path.join(tg.OUT, "moved_r7.json"), "w") as handle:
            json.dump(dress.moved, handle, indent=1)
    g.ruin_stain = np.clip(soft(dress.ruin_mask, 3) * 1.6, 0.0, 1.0)
    g.ruin_near = np.clip(1.0 - soft(dress.ruin_mask, 9) * 0.6, 0.0, 1.0)
    if ROUND5:
        court = np.zeros(SHAPE, dtype=bool)                                       # the ground between a front and the back of its court: old setts, no field
        for q, hx, hy, yaw in dress.courts:
            sl, m = dress.cells(q[0], q[1], hx, hy, yaw)
            court[sl] |= m
        g.court = soft(court & ~dress.no_go, 2)
    if ROUND6:
        g.contact = np.clip(1.1 * tg.box_blur(ndimage.binary_dilation(dress.ruin_mask, iterations=1).astype(float), 1), 0.0, 1.0)
    g.build_layers()
    g.write()
    print(paris_roads_gen.build(dress))
    with open(paris_roads_gen.OUT + "/roads.json") as handle:
        dress.roads = json.load(handle)
    if ROUND8:
        print("last word on round 8:", dress.settle8())
        print("left out by left_out.json:", dress.leave_out())
    dress.write()
    dress.preview()
    dress.review()
    kinds = {}
    for a in dress.actors:
        kinds[a["kind"]] = kinds.get(a["kind"], 0) + 1
    print("ruins %d, actors %s, decals %d, feet %d, belt %d" % (len(dress.ruins), kinds, len(dress.decals), len(dress.feet), len(dress.backdrop)))


if __name__ == "__main__":
    main()
