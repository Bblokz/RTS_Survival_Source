"""City dressing of Ger_Warschau, region by region from the layout: street walls and blocks of ruins, stand-ins for packages that are not delivered,
rubble lots, scrub, trees, grass, street things, cover, resources, marks, the ruined belt outside, navigation boxes of the blocks.

    python Source/Tools/WarsawMap/terrain/warsaw_nav_ways.py        once per layout (class masks)
    python Source/Tools/WarsawMap/terrain/warsaw_dress_gen.py

Runs warsaw_terrain_gen.Gen, puts everything on it, levels the ground under the ruins, writes the terrain files again
and Saved/Warsaw/terrain/gen/Ger_Warschau_dress.json (read by warsaw_dress_place.py in the editor).
"""
import json
import math
import os

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

import warsaw_terrain_gen as tg
import warsaw_roads_gen as roads_gen
import warsaw_line_walls as line_walls
import warsaw_start_rails as start_rails
from warsaw_terrain_gen import SHAPE, fbm, noise, resample, smoothstep, soft

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
B, H = ENV + "Berlin/RuinKit/", ENV + "Paris/Haussmann/"
COVER, STREET = B + "Cover/BP_BerlinCover_", ENV + "Paris/Streets/BP_Paris_"
VEG = ENV + "Kursk/Vegetation/Meshes/SM_KUV_"
DEST = ENV + "DestructableEnvActor/"
DECALS, TRACK_DECALS, RUBBLE_DECALS = "/Game/RTS_Survival/Materials/Decals/", "/Game/RTS_Survival/Materials/ground/Landscape/Berlin/Decals/", ENV + "Berlin/RubbleDecals/"
RES = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/"
with open(os.path.join(tg.ROOT, "Saved", "Warsaw", "terrain", "logs", "probe_levels.json")) as _h:
    BOUNDS = json.load(_h)["meshes"]
# name: (height class, footprint skirt). A street face is local +X. The French fronts with zinc roofs stay in Paris; its burnt shells, stubs and gables fit.
PIECES = {"B1_Facade1St_A": ("low", None), "B1_Facade1St_B": ("low", None), "B2_Facade2St_A": ("mid", None), "B2_Facade2St_B": ("mid", None), "B3_Facade4St": ("tall", None),
          "B4_Firewall": ("tall", None), "B5_CornerL": ("mid", "CornerL"), "B6_Stub_A": ("low", None), "B6_Stub_B": ("low", None), "B7_WallCore": ("mid", None),
          "B8_DebrisBed": ("heap", None), "E1_CornerTower": ("tall", "CornerTenement"), "E2_Courtyard": ("tall", "Courtyard"), "E3_CoreRow": ("tall", "RowStrip"),
          "E4_StubRing_A": ("low", "StubHeap"), "E4_StubRing_B": ("low", "StubHeap"), "E5_Shell1St_A": ("low", "Shell_A"), "E5_Shell1St_B": ("low", "Shell_B"),
          "E6_HeapFin_A": ("mid", "SlabPlot_A"), "E6_HeapFin_B": ("mid", "SlabPlot_B"), "E7_HalfHouse_A": ("mid", "HalfHouse_A"), "E7_HalfHouse_B": ("mid", "HalfHouse_B"),
          "H_B1_BurnedShell": ("tall", None), "H_B2_CollapsedBlock": ("low", None), "H_B3_ShellLow": ("low", None), "H_F7_Stub8": ("low", None), "H_F8_Stub14": ("low", None),
          "H_P1_PartyWall": ("tall", None), "H_P2_PartyWallLow": ("mid", None), "H_Y1_CourtBack": ("tall", None), "H_F5_FacadeLow12": ("mid", None)}


def _bounds(piece):
    key = (H + "Meshes/SM_ParisHaus_" + piece[2:]) if piece.startswith("H_") else B + "Meshes/SM_BerlinRuin_" + piece
    lo, hi = BOUNDS[key][0], BOUNDS[key][1]
    return (lo[0] + hi[0]) / 2.0, (lo[1] + hi[1]) / 2.0, (hi[0] - lo[0]) / 2.0, (hi[1] - lo[1]) / 2.0, hi[2]


KIT = {p: _bounds(p) for p in PIECES}
FRONT_TALL = {"B3_Facade4St": 1.0, "H_B1_BurnedShell": 0.8, "B2_Facade2St_A": 0.8, "B2_Facade2St_B": 0.8, "H_F5_FacadeLow12": 0.5, "E3_CoreRow": 1.3, "E7_HalfHouse_A": 0.5,
              "E7_HalfHouse_B": 0.5, "H_Y1_CourtBack": 0.6, "B5_CornerL": 0.4, "H_F8_Stub14": 0.3}
FRONT_LOW = {"B2_Facade2St_A": 0.7, "B2_Facade2St_B": 0.7, "B1_Facade1St_A": 0.9, "B1_Facade1St_B": 0.9, "H_F5_FacadeLow12": 0.6, "H_F8_Stub14": 0.8, "H_F7_Stub8": 0.5,
             "E5_Shell1St_A": 1.0, "E5_Shell1St_B": 1.0, "H_B3_ShellLow": 0.9, "H_B2_CollapsedBlock": 0.8, "B6_Stub_A": 0.4, "B6_Stub_B": 0.4}
INNER = {"E2_Courtyard": 1.0, "E1_CornerTower": 0.8, "B7_WallCore": 1.0, "E6_HeapFin_A": 0.9, "E6_HeapFin_B": 0.9, "E4_StubRing_A": 0.7, "E4_StubRing_B": 0.7, "H_P1_PartyWall": 0.6,
         "H_P2_PartyWallLow": 0.9, "B8_DebrisBed": 0.9, "E5_Shell1St_A": 0.5, "E5_Shell1St_B": 0.5, "B4_Firewall": 0.5}
# whose stand-ins they are: gone as soon as that package is delivered
PACKAGE = {"church": "escarpment", "castle": "landmarks", "theatre": "landmarks", "station": "landmarks", "tower": "landmarks", "glass": "escarpment",
           "brewery": "pockets", "power": "pockets", "house": "pockets"}


def package_of(raw):
    if raw["id"].startswith(("br_", "pw_", "ot_")):
        return "pockets"
    return "escarpment" if raw["id"] == "station_e" else "tenements" if raw.get("look") in ("ruin_hard", "mound") else PACKAGE.get(raw.get("look"))


SOLID = ("ruin_hard", "mound") + tuple(PACKAGE)
CRACKS = [DECALS + "Concrete/MI_RTS_Decal_Crack%d" % i for i in (1, 3, 4, 5, 6)]      # never Crack2 (owner)
FROZEN = os.environ.get("WARSAW_FROZEN", os.path.join(tg.ROOT, "Saved", "Warsaw", "terrain", "frozen_r5.json"))           # the plan whose ways were tested; empty = everything new by dice
TRACKS = [TRACK_DECALS + "MI_Decal_Dirt_Tracks_%02d_BerlinFilm" % i for i in (1, 2, 3)]
CRATERS = [DECALS + "CraterDirt/MI_Decal_Crater_Dirt_%02d" % i for i in range(1, 7)]
COVERS = [DECALS + "Covers/ManholeCover/MI_RTS_Decal_Round_Manhole_Cover_%s_1K" % n for n in ("ui5idbzcw", "ujbmedgn", "ukfoedrcw")]
SPILLS = [RUBBLE_DECALS + "MI_BerlinRubbleDecal_" + n for n in ("00_BrickSpillFan", "01_BrickHeapSpread", "02_MasonryStrip", "03_CornerPile", "06_RoofTiles", "08_CharredTimber")]
STREET_SPILLS = [RUBBLE_DECALS + "MI_BerlinRubbleDecal_" + n for n in ("09_AshSoot", "09_AshSoot", "13_SteelScrap", "15_GritSpill")]
CARS = [ENV + "Berlin/ScavengeCars/BP_Berlin_ScavCarWreck_" + n for n in ("Cabriolet", "Compact", "Coupe", "Limousine", "Master", "PanelVan", "Sedan", "Truck")]
RAD_SET = [("Radixite/Resource_Radixite_Crater0", 0, 0, 0), ("Radixite/Resource_Radixite_Crystal_Large", 950, -900, 25), ("Radixite/Resource_Radixite_Crystal_LargePoint", -800, 600, 0),
           ("Radixite/Resource_Radixite_Crystal", 750, 850, 40), ("Radixite/Resource_Radixite_Crystal", -850, -600, 160), ("Radixite/Resource_Radixite_Crystal", 0, 1150, 280),
           ("Radixite/Resource_Radixite_Crystal_SmallDecal", 1150, 150, 70), ("Radixite/Resource_Radixite_Crystal_SmallDecal", -1150, 50, 210)]
METAL_SET = [("Metal/Resource_Metal_Ruin1", 0, 0, 90), ("Metal/Resource_Metal_Rails", 950, 100, 90), ("Metal/Resource_Metal_Rails", 1350, 60, 92), ("Metal/Resource_Metal_Barrels", -1100, 300, 0)]
SINK = {"Resource_Metal_Ruin1": 60.0, "Resource_Metal_Barrels": 25.0, "Resource_Metal_Rails": 6.0}        # all scrap shares one shiny material: the darkest pieces, half in the ground


class Dress:
    def __init__(self):
        self.rng = np.random.default_rng(1976)
        plain = tg.Gen()
        plain.build_heights()
        river_z = plain.Z.astype(np.float32)
        del plain
        self.g = tg.Gen()
        self.g.shell_craters = self.craters()
        self.g.build_heights()
        self.river, self.river_z = self.g.bed_w > 0.0, river_z          # agreed with the package River: these heights never change
        for x0 in (22500.0, 1800.0, -11200.0, -24500.0):
            self.river |= (np.abs(self.g.X - x0) < 700.0) & (self.g.west_d > -900.0) & (self.g.west_d < 200.0)
        self.ruins, self.actors, self.decals, self.feet, self.belt, self.grass, self.rails, self.hulls = ([] for _ in range(8))
        self.level = []                                     # (x, y, half x, half y, yaw): ground flattened under it
        self.used = np.zeros(SHAPE, dtype=bool)
        self.ruin_mask = np.zeros(SHAPE, dtype=bool)
        self.solid = self.g.look(*SOLID) | self.g.look("hull", "steamer", "silo", "barracks")
        g = self.g
        edge = np.minimum(g.spec.xmax - np.abs(g.X), g.spec.ymax - np.abs(g.Y))
        self.edge = edge
        ways = np.zeros(SHAPE, dtype=bool)                  # raid and convoy tracks, rails, ramps, steps, crossings and gates stay free
        for p in g.spec.paths:
            if p.raw.get("wa") in ("raid", "convoy", "convoy_b", "rail"):
                ways |= g.dist_line(p.pts) < 520.0
        for fid, (pts, width, _) in g.ramps.items():
            ways |= g.dist_line(pts) < width / 2.0 + 500.0
        with open(os.path.join(tg.ROOT, "Saved", "Warsaw", "terrain", "gen", "nav_ways.json")) as handle:       # the only tested tank way that leaves the streets for open rubble
            ways |= (g.dist_line(np.array(json.load(handle)["routes"]["hq to truck"]["medium"]["way"], float)) < 480.0) & (g.road_out > 0.0)
        with open(os.path.join(tg.ROOT, "Saved", "Warsaw", "escarpment", "terrain_spec.json"), encoding="utf-8-sig") as handle:
            for ramp in json.load(handle)["ramps"].values():                                # their decks and parapets; more room at both ends
                line = np.array(ramp["centre_line"], float)[:, :2]
                ways |= g.dist_line(line) < ramp["half_width"] + 330.0
                for end in (line[0], line[-1]):
                    ways |= g.dist_point(end) < 1500.0
        for x0 in tg.STAIRS:                                                                # squads gather at both ends
            top, foot = g.stair_ends(x0)
            ways |= (np.abs(g.X - x0) < 700.0) & (g.Y > top - 1500.0) & (g.Y < foot + 800.0)
        ways |= (g.X > -10700.0) & (g.X < -8000.0) & (g.Y > -5400.0) & (g.Y < -4500.0)      # strip at the foot of the southern steps
        for f in g.crossings:
            u, v = g.crossing_frame(f)
            ways |= (np.abs(u) < 3200.0) & (np.abs(v) < f.width / 2.0 + 700.0)
        points = np.zeros(SHAPE, dtype=bool)
        hq = g.feature("hq").points[0]
        points |= g.dist_point(hq) < 6100.0
        for f in g.spec.features:
            if f.kind in ("gate", "ally_group", "enemy_group", "capture", "defense_point", "spawn", "resource", "trigger") and f.points and f.id not in ("dz_assault", "vault_vision"):
                points |= g.dist_point(f.points[0]) < {"resource": 2100.0, "ally_group": 1500.0, "trigger": 700.0}.get(f.kind, 800.0)
        for pit in g.pits:
            points |= g.dist_point(pit["at"]) < max(pit["rx"], pit["ry"]) + 300.0
        for x, y, reach in self.delivered():
            sl, _ = self.cells_raw(x, y, reach)
            points[sl] |= np.hypot(g.X[sl] - x, g.Y[sl] - y) < reach
        with open(os.path.join(tg.ROOT, "Saved", "Warsaw", "death", "field_outlines.json")) as handle:       # Death's six wheat fields: nothing of mine inside
            self.wheat = np.zeros(SHAPE, dtype=bool)
            for field in json.load(handle)["fields"]:
                self.wheat |= g.polygon(np.array(field["keep_clear"], float))
        points |= self.wheat | ((g.uphill > 0.0) & (g.uphill < 2800.0))            # the package Escarpment furnishes slope and brink
        ways |= self.wheat
        tight = self.wheat.copy()                           # what tanks need and no more: 10 m along every raid and convoy track, the ramps with their walls
        for p in g.spec.paths:
            if p.raw.get("wa") in ("raid", "convoy", "convoy_b"):
                tight |= g.dist_line(p.pts) < 560.0
        for fid, (pts, width, _) in g.ramps.items():
            tight |= g.dist_line(pts) < width / 2.0 + 420.0
        for x0 in tg.STAIRS:
            top, foot = g.stair_ends(x0)
            tight |= (np.abs(g.X - x0) < 500.0) & (g.Y > top - 1000.0) & (g.Y < foot + 800.0)
        for f in g.crossings:
            u, v = g.crossing_frame(f)
            tight |= (np.abs(u) < 3200.0) & (np.abs(v) < max(f.width / 2.0 + 150.0, 520.0))
        self.tight = tight
        self.ways, self.points = ways, points
        self.busy = ways | points | (np.abs(edge) < 250.0) | (np.clip(4 * g.esc_s * (1 - g.esc_s), 0, 1) > 0.0) | self.solid

    @staticmethod
    def delivered():
        """(x, y, reach) of everything the packages place on open ground: my things keep off it."""
        reach, out, base = {"landmarks": 1300.0, "death": 750.0, "vault": 450.0, "river": 500.0, "citadel": 500.0, "escarpment": 700.0, "pockets": 500.0}, [], os.path.join(tg.ROOT, "Saved", "Warsaw")
        for package in sorted(os.listdir(base)):
            path = os.path.join(base, package, "placement.json")
            if package != "terrain" and os.path.exists(path):
                with open(path, encoding="utf-8-sig") as handle:
                    out += [(e["at"][0], e["at"][1], 3300.0 if "_Yard_" in e["label"] else reach.get(package, 400.0)) for e in json.load(handle)["actors"] if math.hypot(*e["at"][:2]) > 1.0]
        return out

    def tenements(self):
        """What the package Tenements will put down (its own plan, same seed): closed for my things, level and rubble-coloured ground under it."""
        path = os.path.join(tg.ROOT, "Saved", "Warsaw", "tenements", "place.py")
        self.their_ground, self.street_things = np.zeros(SHAPE, dtype=bool), []
        self.house_mask = np.zeros(SHAPE, dtype=bool)
        if not os.path.exists(path):
            return False
        import importlib.util
        spec = importlib.util.spec_from_file_location("tenements_place", path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        module.STREET_PROPS, module.TRAM_TRACKS = True, False          # as warsaw_placement_import.SWITCHES; the rails are in the road meshes
        city = module.plan(1944)
        for h in city.props:
            b = city.street[h["key"]]["bounds"]
            self.take(h["at"][0], h["at"][1], max(-b[0], b[3], 130.0), max(-b[1], b[4], 130.0), h["yaw"])
            self.street_things.append((h["key"], h["at"][0], h["at"][1]))
        for h in city.houses:
            k = city.kit["houses"][h["key"]]
            hx, hy = k["depth_x"] / 2.0 * h["scale"], k["width_y"] / 2.0 * h["scale"]
            self.take(h["at"][0], h["at"][1], hx, hy, h["yaw"], True)
            self.level.append((h["at"][0], h["at"][1], hx, hy, h["yaw"]))
            sl, m = self.cells(h["at"][0], h["at"][1], hx, hy, h["yaw"])
            self.house_mask[sl] |= m
        for h in city.heaps:
            b = city.kit["heaps"][h["key"]]["bounds"]
            self.take(h["at"][0], h["at"][1], max(-b[0], b[3]) * h["scale"], max(-b[1], b[4]) * h["scale"], h["yaw"], True)
        for h in city.fields:
            sl, m = self.cells(h["at"][0], h["at"][1], 480.0, 480.0, h["yaw"])
            self.their_ground[sl] |= m
        print("Tenements: %d houses, %d heaps, %d brick fields" % (len(city.houses), len(city.heaps), len(city.fields)))
        return True

    # ---- grid helpers -------------------------------------------------------------------------------------------
    def rc(self, x, y):
        return (min(max(int(round((tg.SIZE_X / 2.0 - x) / 100.0)), 0), tg.VX - 1), min(max(int(round((y + tg.SIZE_Y / 2.0) / 100.0)), 0), tg.VY - 1))

    def cells(self, x, y, hx, hy, yaw, grow=0.0):
        reach = math.hypot(hx + grow, hy + grow) + 100.0
        r0, c0 = self.rc(x + reach, y - reach)
        r1, c1 = self.rc(x - reach, y + reach)
        sl = (slice(r0, r1 + 1), slice(c0, c1 + 1))
        dx, dy = self.g.X[sl] - x, self.g.Y[sl] - y
        ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        return sl, (np.abs(dx * ca + dy * sa) <= hx + grow) & (np.abs(-dx * sa + dy * ca) <= hy + grow)

    def free(self, x, y, hx, hy, yaw, grow=60.0, keep=None):
        sl, m = self.cells(x, y, hx, hy, yaw, grow)
        block = self.used[sl] | (self.busy if keep is None else keep)[sl]
        return bool(m.any()) and not (block & m).any()

    def take(self, x, y, hx, hy, yaw, ruin=False):
        sl, m = self.cells(x, y, hx, hy, yaw)
        self.used[sl] |= m
        if ruin:
            self.ruin_mask[sl] |= m

    def pick(self, items):
        return items[int(self.rng.integers(0, len(items)))]

    def z(self, x, y):
        """Bilinear height of the finished ground."""
        r, c = (tg.SIZE_X / 2.0 - x) / 100.0, (y + tg.SIZE_Y / 2.0) / 100.0
        r0, c0 = min(max(int(r), 0), tg.VX - 2), min(max(int(c), 0), tg.VY - 2)
        a, b = min(max(r - r0, 0.0), 1.0), min(max(c - c0, 0.0), 1.0)
        q = self.g.Z[r0:r0 + 2, c0:c0 + 2]
        return float(q[0, 0] * (1 - a) * (1 - b) + q[1, 0] * a * (1 - b) + q[0, 1] * (1 - a) * b + q[1, 1] * a * b)

    # ---- ground scars -------------------------------------------------------------------------------------------
    def craters(self):
        """Small shell holes of 1944, half filled: on roads, lots and in the parks. None on the base, the slope or the river."""
        g, out = self.g, np.zeros(SHAPE)
        g.escarpment()
        hq, self.holes = g.feature("hq").points[0], []
        for _ in range(900):
            if len(self.holes) >= 190:
                break
            x, y = self.rng.uniform(-30500, 30500), self.rng.uniform(-37000, 37000)
            rad = float(self.rng.choice([190, 240, 300, 380], p=[0.35, 0.35, 0.2, 0.1]))
            off_w, off_e = y - float(g.bank_y(np.array(x))), float(g.bank_y(np.array(x), False)) - y
            if math.hypot(x - hq[0], y - hq[1]) < 7400 or (off_w > -1200 and off_e > -900) or not (g.at(g.esc_d, x, y) > 700 or g.at(g.esc_s, x, y) == 0.0 and g.at(g.esc_d, x, y) < -700):
                continue
            if any(math.hypot(x - q[0], y - q[1]) < 900 for q in self.holes):
                continue
            self.holes.append((x, y, rad))
            sl, m = self.cells_raw(x, y, 2.0 * rad)
            q = np.hypot(g.X[sl] - x, g.Y[sl] - y) / rad
            out[sl] += -0.17 * rad * np.clip(1.0 - q * q, 0.0, 1.0) + 0.045 * rad * np.exp(-((q - 1.2) / 0.28) ** 2)
        return out

    def cells_raw(self, x, y, reach):
        r0, c0 = self.rc(x + reach, y - reach)
        r1, c1 = self.rc(x - reach, y + reach)
        return (slice(r0, r1 + 1), slice(c0, c1 + 1)), None

    # ---- ruins --------------------------------------------------------------------------------------------------
    def ruin(self, piece, cx, cy, yaw, tint, package=None, kind="block", sink=0.0, scale=1.0):
        """Bounding box middle at (cx, cy)."""
        ox, oy, hx, hy, _ = KIT[piece]
        a = math.radians(yaw)
        x, y = cx - scale * (ox * math.cos(a) - oy * math.sin(a)), cy - scale * (ox * math.sin(a) + oy * math.cos(a))
        shade = float(self.rng.uniform(0.94, 1.08))
        self.ruins.append({"piece": piece, "x": round(x, 1), "y": round(y, 1), "at": [round(cx, 1), round(cy, 1)], "yaw": round(yaw % 360.0, 1), "kind": kind, "sink": sink, "package": package,
                           "tint": [round(shade * t, 3) for t in tint], "soot": round(float(self.rng.uniform(0.5, 1.25)), 2)})
        self.take(cx, cy, hx, hy, yaw, True)
        self.level.append((cx, cy, hx, hy, yaw))
        foot = PIECES[piece][1]
        if foot:
            self.feet.append(["SM_BerlinFoot_" + foot, round(x, 1), round(y, 1), round(yaw % 360.0, 1), 1.0, int(self.rng.integers(0, 4)), package or ""])

    def twin(self, piece, x, y, gap):
        return any(e["piece"] == piece and math.hypot(e["at"][0] - x, e["at"][1] - y) < gap for e in self.ruins)

    def road_near(self, p):
        """(distance to the kerb, unit vector towards the street) of the nearest street."""
        best = None
        for pts, width, _ in self.g.roads.values():
            q = np.asarray(pts)
            d = np.hypot(q[:, 0] - p[0], q[:, 1] - p[1])
            i = int(d.argmin())
            if best is None or d[i] - width / 2.0 < best[0]:
                best = (d[i] - width / 2.0, (q[i] - p) / max(d[i], 1.0))
        return best

    def fill(self, region):
        """Fills one solid lot: a street wall on the side of the nearest street, then inner ruins and heaps until nothing looks open."""
        raw = region.raw
        if "rect" in raw:
            r = raw["rect"]
            c, (lx, ly), yaw = np.array(r["at"], float), r["size"], r.get("yaw", 0.0)
        else:
            q = np.array(raw["polygon"], float)
            c, (e, f) = q.mean(axis=0), (q[1] - q[0], q[2] - q[1])
            lx, ly, yaw = np.hypot(*e), np.hypot(*f), math.degrees(math.atan2(e[1], e[0]))
        look, package = raw.get("look"), package_of(raw)
        u, v = np.array([math.cos(math.radians(yaw)), math.sin(math.radians(yaw))]), np.array([-math.sin(math.radians(yaw)), math.cos(math.radians(yaw))])
        sides = [(u, v, lx / 2.0, ly / 2.0), (-u, v, lx / 2.0, ly / 2.0), (v, u, ly / 2.0, lx / 2.0), (-v, u, ly / 2.0, lx / 2.0)]       # outward normal, along, half depth, half length
        _, to_road = self.road_near(c)
        sides.sort(key=lambda s: -float(np.dot(s[0], to_road)) - 0.15 * s[3] / 1000.0)
        outside = ~self.cells(c[0], c[1], lx / 2.0, ly / 2.0, yaw, 75.0)[1]
        sl = self.cells(c[0], c[1], lx / 2.0, ly / 2.0, yaw, 75.0)[0]
        keep = np.ones(SHAPE, dtype=bool)
        keep[sl] = outside
        self.region_keep = keep
        warm = float(self.rng.choice([0.0, 0.03, 0.07], p=[0.45, 0.35, 0.2]))                # grey plaster, ochre, raw brick
        base = float(self.rng.uniform(0.80, 1.02))
        tint = (base * (1 + warm), base * (1 + 0.1 * warm), base * (1 - warm))
        start = len(self.ruins)
        many = 4 if min(lx, ly) > 2400.0 else 1 if look != "house" else 1
        for n, along, half_d, half_l in sides[:many]:
            low = look == "mound" or n[1] < -0.5 or look == "house" and n[1] < 0.2            # the camera looks west: what stands east of a street stays low, or it hides it
            table = FRONT_LOW if low else FRONT_TALL
            names, weights = list(table), np.array(list(table.values()))
            t = -half_l
            while t < half_l - 250.0:
                done = False
                for i in np.argsort(-weights * self.rng.random(len(names))):
                    _, _, hx, hy, _ = KIT[names[i]]
                    if t + 2.0 * hy > half_l + 90.0 or 2.0 * hx > 2.0 * half_d + 120.0:
                        continue
                    p = c + n * (half_d - hx) + along * (t + hy)
                    face = math.degrees(math.atan2(n[1], n[0]))
                    if self.twin(names[i], p[0], p[1], 2600.0) and self.rng.random() < 0.93 or not self.free(p[0], p[1], hx, hy, face, -70.0, keep):
                        continue
                    self.ruin(names[i], p[0], p[1], face, tint, package, "front" if many == 1 else "block")
                    t, done = t + 2.0 * hy + 20.0, True
                    break
                if not done:
                    t += 100.0
        names = sorted(INNER, key=lambda k: -KIT[k][2] * KIT[k][3])
        for name in names:                                                                  # from large to small
            _, _, hx, hy, _ = KIT[name]
            for _ in range(int(10 + lx * ly / 5.0e5)):
                p = c + u * self.rng.uniform(-lx / 2.0, lx / 2.0) + v * self.rng.uniform(-ly / 2.0, ly / 2.0)
                face = yaw + 90.0 * int(self.rng.integers(0, 4)) + float(self.rng.uniform(-4, 4))
                if self.rng.random() < INNER[name] and self.free(p[0], p[1], hx, hy, face, -45.0, keep) and not self.twin(name, p[0], p[1], 1500.0):
                    self.ruin(name, p[0], p[1], face, tint, package, "inner")
        # what is still open is heaped up: nothing here can be entered
        for _ in range(int(14 + lx * ly / 2.2e5)):
            p = c + u * self.rng.uniform(-lx / 2.0, lx / 2.0) + v * self.rng.uniform(-ly / 2.0, ly / 2.0)
            s, big = float(self.rng.uniform(0.8, 1.25)), self.rng.random() < 0.55
            if self.free(p[0], p[1], 170.0 if big else 120.0, 170.0 if big else 120.0, 0.0, 0.0, keep):
                self.belt.append([H + "Meshes/SM_ParisHaus_Heap_" + ("L" if big else self.pick(["S", "S", "Zinc"])), round(p[0], 1), round(p[1], 1), -30.0 * s, round(float(self.rng.uniform(0, 360)), 1),
                                  round(s, 2), 4, package or ""])
                self.take(p[0], p[1], 180.0, 180.0, 0.0, True)
        return len(self.ruins) - start

    # ---- open lots ----------------------------------------------------------------------------------------------
    def put(self, bp, x, y, yaw, kind, reach=200.0, scale=1.0, **more):
        self.actors.append(dict({"bp": bp, "x": round(float(x), 1), "y": round(float(y), 1), "yaw": round(yaw % 360.0, 1), "scale": round(scale, 2), "kind": kind}, **more))
        self.take(x, y, reach, reach, 0.0)

    def decal(self, names, x, y, size, yaw=None, kind="spill"):
        self.decals.append({"mat": self.pick(names), "x": round(float(x), 1), "y": round(float(y), 1), "size": round(float(size)), "yaw": round(float(self.rng.uniform(0, 360) if yaw is None else yaw), 1), "kind": kind})

    def inside(self, region, n):
        """n random points in a region."""
        r, c = np.nonzero(self.g.masks[region.id] & self.g.inside)
        if len(r) == 0:
            return []
        k = self.rng.integers(0, len(r), n)
        return [(tg.SIZE_X / 2.0 - r[i] * 100.0 + float(self.rng.uniform(-50, 50)), c[i] * 100.0 - tg.SIZE_Y / 2.0 + float(self.rng.uniform(-50, 50))) for i in k]

    def lots(self):
        """Collapsed blocks: flat rubble one can drive over, a few solid lumps as cover, stumps of walls at the back. Cleared lots: young growth and a dead tree."""
        g = self.g
        for r in g.spec.regions:
            look, area = r.raw.get("look"), float(g.masks[r.id].sum())            # in square metres
            if look == "rubble":
                for x, y in self.inside(r, int(area / 45)):
                    if self.free(x, y, 200, 200, 0, 0.0) and not g.at(self.their_ground, x, y):
                        self.feet.append(["SM_BerlinFoot_" + self.pick(["CollapseHeap_L", "CollapseHeap_S", "SlabPlot_A", "SlabPlot_B", "StubHeap"]), round(x, 1), round(y, 1),
                                          round(float(self.rng.uniform(0, 360)), 1), round(float(self.rng.uniform(0.7, 1.15)), 2), int(self.rng.integers(0, 4)), ""])
                        self.take(x, y, 300, 300, 0)
                for x, y in self.inside(r, 5):
                    self.decal(SPILLS, x, y, self.rng.uniform(700, 1300))
                n = 0
                for x, y in self.inside(r, 40):
                    if n < 1 + area / 260 and self.free(x, y, 260, 260, 0, 380.0, self.busy | (g.road_out < 150.0)) and not self.crowded(x, y, 1100.0):
                        self.put(COVER + self.pick(["01_WallRun", "02_CornerL", "03_HeapChunk", "04_ToppledSlab", "05_FallenChimney", "07_Doorway", "08_FacadePanels", "10_MasonryBlock"]),
                                 x, y, float(self.rng.uniform(0, 360)), "Cover", 260.0)
                        n += 1
            elif look in ("scrub", "park", "zoo"):
                n = 0
                for x, y in self.inside(r, 60 if look == "scrub" else 500):
                    if n < (1 + area / 170 if look == "scrub" else area / 210) and self.free(x, y, 160, 160, 0, 200.0, self.busy | (g.road_out < 100.0) | (self.parkway > 0.3)) and not self.crowded(x, y, 700.0):
                        self.tree(x, y)
                        n += 1

    def between(self):
        """The ground that belongs to no lot: yard walls, low heaps with a skirt, a tree, a log, all small and loosely grouped, so that no stretch is bare."""
        g, rng, n = self.g, self.rng, 0
        none = np.ones(SHAPE, dtype=bool)
        for r in g.spec.regions:
            if r.raw.get("look") not in (None, "ground", "meadow", "shelf", "island", "cobble", "fort"):
                none &= ~g.masks[r.id]
        ok = none & g.inside & (g.road_out > 250.0) & (g.bed_w <= 0.0) & ((g.esc_s <= 0.0) | (g.esc_s >= 1.0)) & ~self.busy & (self.parkway < 0.2)
        spots = np.argwhere(ok)
        middle = []
        for i in rng.permutation(len(spots))[:9000]:
            x, y = tg.SIZE_X / 2.0 - spots[i][0] * 100.0, spots[i][1] * 100.0 - tg.SIZE_Y / 2.0
            if any(math.hypot(x - a, y - b) < 1500.0 for a, b in middle) or not self.free(x, y, 300, 300, 0, 0.0):
                continue
            middle.append((x, y))
            yaw, what = float(rng.uniform(0, 360)), rng.random()
            if not g.at(self.their_ground, x, y):
                self.feet.append(["SM_BerlinFoot_" + self.pick(["CollapseHeap_L", "CollapseHeap_S", "StubHeap", "SlabPlot_A"]), round(x, 1), round(y, 1), round(yaw, 1), round(float(rng.uniform(0.7, 1.1)), 2), int(rng.integers(0, 4)), ""])
            if what < 0.45:
                self.belt.append([H + "Meshes/SM_ParisHaus_Heap_" + self.pick(["L", "S", "S"]), round(x, 1), round(y, 1), -85.0, round(yaw, 1), round(float(rng.uniform(0.7, 1.0)), 2), 5, ""])
                self.take(x, y, 250, 250, 0)
            elif what < 0.62:
                self.put(COVER + self.pick(["01_WallRun", "02_CornerL", "07_Doorway", "04_ToppledSlab"]), x, y, yaw, "Cover", 260.0)
            for _ in range(int(rng.integers(0, 3))):
                q = (x + float(rng.uniform(-700, 700)), y + float(rng.uniform(-700, 700)))
                if self.free(q[0], q[1], 130, 130, 0, 100.0, self.busy | (g.road_out < 150.0)):
                    self.tree(*q)
            n += 1
        return n

    def crowded(self, x, y, gap):
        return any(math.hypot(a["x"] - x, a["y"] - y) < gap for a in self.actors[-400:])

    def tree(self, x, y):
        bp = self.pick([DEST + "BP_Scorch_Dest_DeadTree", DEST + "BP_Scorch_Dest_DeadWillow", STREET + "TreeDead", STREET + "TreeDead", STREET + "TreeStump"])
        self.put(bp, x, y, float(self.rng.uniform(0, 360)), "Trees", 130.0, float(self.rng.uniform(0.85, 1.2)))

    def theirs_near(self, kinds, p, reach):
        """Street furniture of the package Tenements within reach: no second row of lamps or cars."""
        return any(k.startswith(kinds) and abs(x - p[0]) < reach and abs(y - p[1]) < reach for k, x, y in self.street_things)

    # ---- streets ------------------------------------------------------------------------------------------------
    def streets(self):
        """Lamps in a row on one side, dead street trees on the other, wrecks at the kerb, remains of 1944 barricades, marks on the carriageway."""
        g, rng = self.g, self.rng
        for rid, (pts, width, tier) in g.roads.items():
            line = [(p, t) for p, t in resample(pts, 100.0) if abs(p[0]) < g.spec.xmax - 200 and abs(p[1]) < g.spec.ymax - 200]
            half, wide = width / 2.0, width >= 1500.0
            broad = width >= 1800.0                                     # below 18 m solid things stand beside the road: the layout's width stays free
            keep, lane, run = self.points | self.solid | self.ways, 0.0, 0
            for k in range(8, len(line) - 8, 1):
                p, t = line[k]
                n = np.array([-t[1], t[0]])
                yaw = math.degrees(math.atan2(t[1], t[0]))
                if g.at(g.bed_w, *p) > 0.0 or g.at(self.busy, *p) and not g.at(self.ways, *p):
                    continue
                if wide and k % 22 == 0 and not self.theirs_near("Lamp", p, 2600.0):
                    q = p + n * (half - 60.0 if broad else half + 60.0)
                    if self.free(q[0], q[1], 40, 40, yaw, 60.0, keep):
                        self.put(STREET + ("LampSingle" if rng.random() < 0.62 else "LampSingle_Bent"), q[0], q[1], yaw - 90.0, "Lamps", 60.0)
                if tier == "avenue" and k % 13 == 5 and rng.random() < 0.62:
                    q = p - n * (half - 80.0 if broad else half + 90.0)
                    if self.free(q[0], q[1], 60, 60, yaw, 80.0, keep):
                        self.put(STREET + ("TreeDead" if rng.random() < 0.7 else "TreeStump"), q[0], q[1], float(rng.uniform(0, 360)), "Trees", 90.0, float(rng.uniform(0.8, 1.1)))
                if wide and k % 31 == 11 and rng.random() < 0.75 and not self.theirs_near("Car", p, 2600.0):
                    q = p + n * (half - 170.0 if broad else half + 190.0) * rng.choice([-1.0, 1.0])
                    if self.free(q[0], q[1], 240, 130, yaw, 60.0, keep):
                        self.put(self.pick(CARS), q[0], q[1], yaw + float(rng.uniform(-24, 24)) + 180.0 * int(rng.integers(0, 2)), "Wrecks", 240.0)
                if lane and k % 11 == 3:                                                 # ruts follow a lane in runs of 40 to 90 m, 3 m wide, end to end
                    self.decal(TRACKS, *(p + n * lane * width), 1240.0, yaw + 90.0 + float(rng.uniform(-1.5, 1.5)), "track")
                    self.decals[-1]["wide"], self.decals[-1]["along"] = 320, 1
                    run -= 1
                    lane = lane if run > 0 else 0.0
                elif not lane and rng.random() < 0.02:
                    lane, run = float(rng.choice([-1.0, 1.0])) * float(rng.uniform(0.10, 0.17)), int(rng.integers(4, 9))
                if wide and k % 19 == 9:
                    self.decal(CRACKS, *(p + n * rng.uniform(-0.3, 0.3) * width), rng.uniform(500, 900), None, "crack")
                if wide and k % 43 == 20:
                    self.decal(COVERS, *(p + n * rng.uniform(-0.2, 0.2) * width), 110.0, None, "manhole")
                if k % 27 == 14:
                    self.decal(STREET_SPILLS, *(p + n * rng.uniform(-0.45, 0.45) * width), rng.uniform(500, 1000), None, "spill")
                if broad and k % 97 == 50 and not self.theirs_near(("Barricade", "Tram"), p, 2600.0):                                          # a barricade torn open in the middle
                    for s in (-1.0, 1.0):
                        q = p + n * s * (half - 130.0)
                        if self.free(q[0], q[1], 130, 300, yaw, 20.0, keep):
                            self.put(STREET + self.pick(["PavingBarricade_Short", "PavingBarricade_Short", "PavingBarricade"]), q[0], q[1], yaw, "Cover", 200.0)
        for x, y, rad in self.holes:
            self.decal(CRATERS, x, y, rad * 3.0, None, "crater")

    def kerb_stones(self):
        """Kerbs along the asphalt, in runs with gaps, some stones askew: they draw the streets from above and hide the 1 m steps of the paint. Only seen."""
        g, rng, out = self.g, self.rng, []
        gap = 0.7 * noise(661, 9.0) + 0.5 * noise(662, 3.0)
        every = [(rid, np.asarray(p, float), w / 2.0) for rid, (p, w, _) in g.roads.items()]
        for rid, (pts, width, tier) in g.roads.items():
            if tier not in ("avenue", "street") or rid in roads_gen.IDS:                       # the road meshes bring their own kerbs
                continue
            for side in (-1.0, 1.0):
                run = []
                for at, t in list(resample(pts, 205.0)) + [(None, None)]:
                    if at is None:
                        out += run if len(run) >= 7 else []
                        continue
                    n = np.array([-t[1], t[0]]) * side
                    q = at + n * (width / 2.0 - {"avenue": 300.0, "street": 250.0}[tier] + 14.0)      # where warsaw_terrain_gen ends the asphalt
                    r, c = self.rc(*q)
                    asphalt = [float(g.W["BerlinGlass"][self.rc(*(q + n * k))]) for k in (-130.0, 130.0)]
                    if asphalt[0] - asphalt[1] < 60.0:                                       # a kerb only where asphalt ends: no lines that begin and end on the paving
                        if len(run) < 7:
                            run = []
                            continue
                        out, run = out + run, []
                        continue
                    if g.dist_hq[r, c] < 4300.0 or gap[r, c] > 0.40 or g.d_out[r, c] > 6000.0 or g.bed_w[r, c] > 0.0 or 0.0 < g.esc_s[r, c] < 1.0 or self.ruin_mask[r, c] or rng.random() < 0.04:
                        continue
                    if any(o != rid and np.hypot(p[:, 0] - q[0], p[:, 1] - q[1]).min() < h + 60.0 for o, p, h in every):      # another street joins here
                        continue
                    run.append([round(float(q[0]), 1), round(float(q[1]), 1), round(math.degrees(math.atan2(t[1], t[0])) + float(rng.normal(0, 1.8)), 1)])
        return out

    def keep_few_feet(self):
        """Berlin's rubble skirts are smooth discs: about 60 stay, only in the nameless rubble lots, sunk, their edge covered by bricks. Never as a floor or in the open."""
        g, kept = self.g, []
        lot = g.look("rubble")
        for k in self.rng.permutation(len(self.feet)):
            name, x, y, yaw, s, tint, package = self.feet[k]
            if package or len(kept) >= 60 or not g.at(lot, x, y) or g.at(self.wheat, x, y) or any(math.hypot(x - q[1], y - q[2]) < 1300.0 for q in kept):
                continue
            kept.append([name, x, y, yaw, round(0.8 * s, 2), tint, package])
            for a in (0.0, 2.1, 4.2):
                a += float(self.rng.uniform(-0.5, 0.5))
                self.decal(SPILLS, x + 330.0 * s * math.cos(a), y + 330.0 * s * math.sin(a), self.rng.uniform(480, 720))
        self.feet = kept
        self.decals = [d for d in self.decals if not g.at(self.wheat, d["x"], d["y"])]

    def feet_of_walls(self):
        """Rubble that slid from the fronts onto the pavement: a skirt and a brick fan at most fronts."""
        for e in [q for q in self.ruins if q["kind"] in ("front", "block")]:
            _, _, hx, hy, _ = KIT[e["piece"]]
            a = math.radians(e["yaw"])
            f, s = np.array([math.cos(a), math.sin(a)]), np.array([-math.sin(a), math.cos(a)])
            for _ in range(1 + int(hy > 600)):
                q = np.array(e["at"]) + f * (hx + float(self.rng.uniform(-40, 130))) + s * float(self.rng.uniform(-0.8, 0.8)) * hy
                if self.rng.random() < 0.8:
                    self.decal(SPILLS, q[0], q[1], self.rng.uniform(550, 1050))
            if self.rng.random() < 0.45:
                q = np.array(e["at"]) + f * (hx + 30.0) + s * float(self.rng.uniform(-0.6, 0.6)) * hy
                self.belt.append([H + "Meshes/SM_ParisHaus_Heap_" + self.pick(["S", "S", "Zinc"]), round(q[0], 1), round(q[1], 1), -75.0, round(float(self.rng.uniform(0, 360)), 1),
                                  round(float(self.rng.uniform(0.65, 0.95)), 2), 5, e["package"] or ""])

    # ---- fights, resources, river, base -------------------------------------------------------------------------
    def landing_cover(self):
        """Five pieces beside each west landing and at ambush spots 1 and 2, 12 to 25 m from the middle, 10 m apart so that tanks pass between them."""
        g, total, self.cover_report = self.g, 0, {}
        names = ["06_Breastwork", "01_WallRun", "02_CornerL", "04_ToppledSlab", "09_CellarLip", "10_MasonryBlock"]
        spots = [(f.id, np.array(f.points[0]), None) for f in g.spec.features if f.id in ("ambush_1", "ambush_2")]
        for f in g.crossings:
            b = math.radians(f.raw["bearing"])
            west = np.array([math.cos(b), math.sin(b)]) * (1.0 if math.sin(b) < 0 else -1.0)
            spots.append((f.id + " west", np.array(f.points[0]) + west * 1900.0, west))
        for name, c, west in spots:
            made = []
            for reach, apart in ((2000.0, 1360.0), (2500.0, 1360.0), (3000.0, 1360.0), (3000.0, 1260.0)):
                for _ in range(260):
                    if len(made) >= 5:
                        break
                    a, d = self.rng.uniform(0, 2 * math.pi), self.rng.uniform(1150.0, reach)
                    p = c + d * np.array([math.cos(a), math.sin(a)])
                    if any(np.hypot(*(p - q)) < apart for q in made):
                        continue
                    if g.at(g.inside, *p) and g.at(g.wet, *p) < 0.02 and self.free(p[0], p[1], 230, 230, 0, 60.0, self.tight | self.solid | (g.road_out < -150.0) | g.slope | (self.edge < 400)):
                        self.put(COVER + self.pick(names), p[0], p[1], math.degrees(a) + float(self.rng.uniform(-20, 20)), "Cover", 230.0)
                        made.append(p)
            total += len(made)
            self.cover_report[name] = [[round(float(v)) for v in p] for p in made]
            print("cover %-14s %d pieces, nearest %s m" % (name, len(made), round(min(np.hypot(*(p - c)) for p in made) / 100.0) if made else "-"))
        with open(os.path.join(tg.OUT, "cover_spots.json"), "w") as handle:
            json.dump(self.cover_report, handle, indent=1)
        return total

    def cover_spots(self):
        """Low walls near the places the mission fights for, never on a way."""
        g, n = self.g, self.landing_cover()
        names = ["06_Breastwork", "01_WallRun", "02_CornerL", "04_ToppledSlab", "09_CellarLip", "10_MasonryBlock"]
        for f in g.spec.features:
            many = {"crossing": 5, "ambush": 5, "weigh": 4}.get(f.raw.get("wa"), 4 if f.kind in ("defense_point", "enemy_group") else 5 if f.kind == "bridge" else 0)
            if not many or not f.points:
                continue
            c, made = np.array(f.points[0]), 0
            for _ in range(120):
                if made >= many:
                    break
                a, d = self.rng.uniform(0, 2 * math.pi), self.rng.uniform(900, 2500) + (900 if f.kind == "bridge" else 0)
                p = c + d * np.array([math.cos(a), math.sin(a)])
                if g.at(g.inside, *p) and g.at(g.wet, *p) < 0.02 and self.free(p[0], p[1], 280, 280, 0, 160.0, self.ways | self.solid | (g.road_out < -150.0) | (g.slope) | (self.edge < 400)):
                    self.put(COVER + self.pick(names), p[0], p[1], math.degrees(a) + float(self.rng.uniform(-20, 20)), "Cover", 280.0)
                    made += 1
                    n += 1
        return n

    def resources(self):
        for f in [q for q in self.g.spec.features if q.kind == "resource"]:
            c, turn = np.array(f.points[0]), float(self.rng.choice([0.0, 90.0, 180.0, 270.0]))
            a = math.radians(turn)
            for k, (name, dx, dy, yaw) in enumerate(RAD_SET if f.raw["resource"] == "radixite" else METAL_SET):
                p = c + np.array([dx * math.cos(a) - dy * math.sin(a), dx * math.sin(a) + dy * math.cos(a)])
                self.put(RES + name, p[0], p[1], yaw + turn, "Resources", 260.0, label="%s_%d" % (f.id, k))

    def riverbed(self):
        """Driftwood, reeds along the sludge, stones and old iron. Barges and steamer belong to the package River; plain barges stand in for them."""
        g, rng = self.g, self.rng
        n = 0
        for _ in range(3000):
            if n >= 26:
                break
            x, y = rng.uniform(-30500, 30500), rng.uniform(-5000, 18000)
            if g.at(g.bed_w, x, y) > 0.95 and g.at(g.sludge, x, y) < 0.01 and self.free(x, y, 420, 420, 0, 250.0) and not self.crowded(x, y, 2600.0):
                self.put(DEST + "NaturalCover/Logs/BP_Cover_DeadTreeLog_%02d" % int(rng.choice([1, 2, 4, 5, 6, 7, 8, 9, 10])), x, y, float(rng.uniform(0, 360)), "Logs", 420.0)
                n += 1
        for r in [q for q in g.spec.regions if q.raw.get("look") in ("hull", "steamer")]:
            q = r.raw["rect"]
            self.hulls.append([r.id, *q["at"], q.get("yaw", 0.0), q["size"][0], q["size"][1]])
            self.level.append((*q["at"], q["size"][0] / 2.0, q["size"][1] / 2.0, q.get("yaw", 0.0)))

    def square(self):
        """The old Praga market under the base: burnt stalls in short crooked rows, drain covers, the old tram loop. All of it is paint: the HQ fits everywhere."""
        hq, rng = np.array(self.g.feature("hq").points[0], float), self.rng
        for row in range(4):
            for k in range(6):
                p = hq + np.array([-2500.0 + 1450.0 * row + rng.uniform(-120, 120), -2500.0 + 980.0 * k + rng.uniform(-140, 140)])
                if rng.random() < 0.30 or abs(p[1] - hq[1] + 300.0) < 420.0:            # gaps, and the lane from the western street
                    continue
                self.decal([RUBBLE_DECALS + "MI_BerlinRubbleDecal_" + n for n in ("08_CharredTimber", "09_AshSoot", "09_AshSoot")], p[0], p[1], rng.uniform(420, 620), float(rng.choice([0.0, 90.0])) + float(rng.uniform(-9, 9)), "stall")
        for k in range(7):
            self.decal(COVERS, hq[0] + rng.uniform(-3200, 3200), hq[1] + rng.uniform(-3200, 3200), 110.0, None, "manhole")
        kept = len(self.decals)                                                      # a ring of ruts was here; it looked like brushwood. The dice still roll, so that
        for k in range(16):                                                          # everything placed after the square stays where the navigation was tested
            self.decal(TRACKS, hq[0], hq[1], 1300.0, float(rng.uniform(-6, 6)), "track")
        del self.decals[kept:]
        kept = len(self.decals)                                                      # the tram decals of round 5: a mesh replaces them, only their dice still roll
        curve = np.array([(300, -6600), (300, -3700), (650, -2500), (1700, -1300), (2500, 200), (2350, 1500), (1300, 2300)], float)
        for _ in range(3):
            curve = np.vstack([curve[:1], np.stack([0.75 * curve[:-1] + 0.25 * curve[1:], 0.25 * curve[:-1] + 0.75 * curve[1:]], 1).reshape(-1, 2), curve[-1:]])
        line = [p for p, _ in resample([tuple(q) for q in curve + hq], 400.0)]
        for k in range(len(line) - 1):
            if k not in (9, 10, 17):
                self.decal(["MI_WAR_Track_%d" % int(rng.integers(0, 4))], hq[0], hq[1], 400.0, 0.0, "tram")
        del self.decals[kept:]
        dice, self.rng, first = self.rng, np.random.default_rng(78), len(self.decals)
        # the tram line itself is a mesh (warsaw_start_rails.py). Under its tears: soot and grit; beside it the wheel tracks of the carts that still cross the square
        track = [p for p, _ in resample([tuple(q) for q in start_rails.curve(hq)], 100.0)]
        for k, name, size in ((21, "09_AshSoot", 900), (25, "15_GritSpill", 700), (52, "15_GritSpill", 520), (74, "09_AshSoot", 620)):
            self.decal([RUBBLE_DECALS + "MI_BerlinRubbleDecal_" + name], *track[min(k, len(track) - 1)], size, None, "spill")
        for way in (((-150, -7400), (-250, -5200), (-900, -3600), (-2300, -2100), (-2950, 200), (-2700, 2200)), ((-500, -4300), (500, -3300), (3300, -2300), (4300, -200))):
            line = np.array(way, float) + hq
            for _ in range(3):
                line = np.vstack([line[:1], np.stack([0.75 * line[:-1] + 0.25 * line[1:], 0.25 * line[:-1] + 0.75 * line[1:]], 1).reshape(-1, 2), line[-1:]])
            line = [np.array(p) for p, _ in resample([tuple(q) for q in line], 700.0)]
            for a, b in zip(line[:-1], line[1:]):
                d = b - a
                self.decal(TRACKS, *((a + b) / 2.0), 860.0, math.degrees(math.atan2(d[1], d[0])) + 90.0, "track")
                self.decals[-1]["wide"], self.decals[-1]["along"] = 320, 1
        self.rng, self.start_decals = dice, self.decals[first:]

    def freeze(self):
        """The tested map stays as it is: trees, cover, wrecks, logs, lamps, decals and debris of the frozen plan (WARSAW_FROZEN) replace what the dice gave, so a new row in a package
        cannot shift them. New things come from correct(), line_walls and places(), each with dice of its own."""
        hq = self.g.feature("hq").points[0]
        with open(FROZEN) as handle:
            old = json.load(handle)
        self.actors[:] = [e for e in old["actors"] if not ("/BP_WAR_Street_" in e["bp"] and math.hypot(e["x"] - hq[0], e["y"] - hq[1]) < 9000.0)           # the start rim is set again by correct()
                           and (round(e["x"]), round(e["y"])) not in ((6929, 24292), (7072, 23185))]                 # a car wreck and a stump make room for the gable in the west
        with open(os.path.join(os.path.dirname(FROZEN), "frozen_r5_cover.json")) as handle:
            self.cover_report = json.load(handle)
        self.decals[:] = [e for e in old["decals"] if e["kind"] != "tram"] + self.start_decals
        self.used[:] = self.used_early
        for e in self.ruins[self.ruins_early:]:
            self.take(*e["at"], KIT[e["piece"]][2], KIT[e["piece"]][3], e["yaw"])
        for e in self.actors:
            self.take(e["x"], e["y"], 220.0, 220.0, 0.0)
        self.frozen, self.used_frozen = old, self.used.copy()

    def places(self):
        """Theatre Square and the yard of the seed vault: wheel tracks along the painted lanes, spilled dust at the loading place, soot and torn setts at the edges. Own dice."""
        dice, self.rng = self.rng, np.random.default_rng(77)
        for k, lane in enumerate(tg.PLACE_LANES):
            line = np.array(lane, float)
            for _ in range(3):
                line = np.vstack([line[:1], np.stack([0.75 * line[:-1] + 0.25 * line[1:], 0.25 * line[:-1] + 0.75 * line[1:]], 1).reshape(-1, 2), line[-1:]])
            line = [np.array(p) for p, _ in resample([tuple(q) for q in line], 700.0)]
            for a, b in zip(line[:-1], line[1:]):
                d = b - a
                self.decal(TRACKS, *((a + b) / 2.0), 860.0, math.degrees(math.atan2(d[1], d[0])) + 90.0, "track")
                self.decals[-1]["wide"], self.decals[-1]["along"] = 320, 1
        for name, x, y, size in (("15_GritSpill", 18300, -17300, 900), ("04_PlasterDust", 18600, -19500, 1000), ("15_GritSpill", 19000, -18800, 700), ("09_AshSoot", 20300, -16500, 1100), ("11_SettsTornUp", 20900, -18300, 800),
                                 ("11_SettsTornUp", 5400, -18200, 900), ("11_SettsTornUp", 2700, -16000, 800), ("09_AshSoot", 3600, -17900, 1200), ("12_PavingSlabs", 6100, -15900, 800), ("04_PlasterDust", 6400, -18600, 900)):
            self.decal([RUBBLE_DECALS + "MI_BerlinRubbleDecal_" + name], x, y, size, None, "spill")
        for e in self.decals:
            e["z"] = round(self.z(e["x"], e["y"]), 1)
        self.rng = dice

    def base_rim(self):
        """Praga's old houses round the building ground, 61 to 74 m out, the west side first; the inner 60 m stay flat and empty."""
        hq, n = np.array(self.g.feature("hq").points[0]), 0
        order = sorted(self.rng.permutation(np.arange(0.0, 360.0, 7.5)), key=lambda a: abs((a - 270.0 + 180.0) % 360.0 - 180.0) > 75.0)       # west (270) is what the first camera sees
        for a in order:
            p = hq + self.rng.uniform(6150, 7400) * np.array([math.cos(math.radians(a)), math.sin(math.radians(a))])
            k = n % 3
            if k == 0 and n < 24:
                piece = self.pick(["E7_HalfHouse_A", "E7_HalfHouse_B", "B2_Facade2St_A", "E5_Shell1St_A", "H_P2_PartyWallLow"])
                if self.g.road_out[self.rc(*p)] > 900 and self.free(p[0], p[1], KIT[piece][2], KIT[piece][3], a + 180.0, 120.0, self.ways | self.solid | (np.abs(self.edge) < 250)):
                    self.ruin(piece, p[0], p[1], a + 180.0, (0.95, 0.90, 0.84), None, "rim")
                    n += 1
            elif self.g.road_out[self.rc(*p)] > 250 and self.free(p[0], p[1], 200, 200, 0, 120.0, self.ways | self.solid):
                if k == 1:
                    self.tree(*p)
                else:
                    self.put(self.pick(CARS), p[0], p[1], a + 90.0, "Wrecks", 240.0)
                n += 1

    def correct(self):
        """Corrections by hand after the dice (critique of round 4). They roll no dice of the plan, so everything else stays where the navigation was tested."""
        g, dice = self.g, self.rng
        self.rng = np.random.default_rng(4)
        note = {"base": 0, "bed": 0}
        base = np.array([-17000.0, -1900.0])                                        # forward base: a truck unfolds here, 22 m free
        keep = []
        for e in self.actors:
            if e["kind"] in ("Cover", "Wrecks", "Trees") and np.hypot(e["x"] - base[0], e["y"] - base[1]) < 2450.0:
                note["base"] += 1
                continue
            keep.append(e)
        self.actors[:] = keep
        bags = ["ZigZag", "DoubleStraight", "LongArc", "Cornered", "SingleStraight"]
        for e in self.actors:                                                       # no cellars on a river bed: sandbags of Berling's soldiers and lumps of the blown bridges
            if e["kind"] == "Cover" and g.at(g.bed_w, e["x"], e["y"]) > 0.5 and e["y"] > float(g.bank_y(np.array(e["x"]))) + 1500.0:
                note["bed"] += 1
                e["bp"] = (ENV + "DestructableEnvActor/NaturalCover/SandBagWalls/BP_Cover_RusSandbags_" + bags[note["bed"] % 5]) if note["bed"] % 3 else B + "Cover/BP_BerlinCoverHeap_Concrete_" + "ABC"[note["bed"] // 3 % 3]
            if e["kind"] == "Cover" and np.hypot(e["x"] + 12046.0, e["y"] - 10332.0) < 60.0:
                e["x"], e["y"] = -11000.0, 8900.0                                   # light tanks cannot crush it as the heavier ones do: it closed their direct way
            if e.get("label") == "met_island_0":
                e["x"], e["y"] = e["x"] - 350.0, e["y"] - 350.0
                e["bp"] = RES + "Metal/Resource_Metal_Barrels"                      # same amount of metal, a tenth of the shine beside the steamer
        keep = self.tight | self.solid | (g.road_out < -100.0) | g.slope
        spot, made = np.array([13100.0, -6900.0]), [np.array(p, float) for p in self.cover_report["ambush_2"]]           # ambush 2 had two pieces
        for d in np.arange(1050.0, 2600.0, 75.0) if not FROZEN else ():               # the frozen plan has them already
            for a in np.radians(np.arange(0.0, 360.0, 10.0)):
                p = spot + d * np.array([math.cos(a), math.sin(a)])
                if len(made) < 5 and all(np.hypot(*(p - q)) > 950.0 for q in made) and self.free(p[0], p[1], 190, 190, 0, 30.0, keep):
                    self.put(COVER + self.pick(["01_WallRun", "02_CornerL", "06_Breastwork"]), p[0], p[1], math.degrees(a), "Cover", 190.0)
                    made.append(p)
        self.cover_report["ambush_2"] = [[round(float(v)) for v in p] for p in made]
        lanes = np.zeros(SHAPE, dtype=bool)                                                 # a heavy tank needs 10 m: nothing new within 8 m of a tested way
        with open(os.path.join(tg.OUT, "nav_ways.json")) as handle:
            for name, route in json.load(handle)["routes"].items():
                for cls in ("small", "medium", "heavy"):
                    if route.get(cls):
                        lanes |= g.dist_line(np.array(route[cls]["way"], float)[:, :2]) < 800.0
        field = np.array(g.feature("met_island").points[0])
        self.actors = [e for e in self.actors if e["kind"] != "Cover" or math.hypot(e["x"] - field[0], e["y"] - field[1]) > 1000.0]      # a heap in the metal field stood in the way
        hq, street, stood = np.array(g.feature("hq").points[0]), ENV + "Warsaw/Tenements/Streets/BP_WAR_Street_", []
        _, _, gx, gy, _ = KIT["B4_Firewall"]
        tram = (g.dist_line(start_rails.curve(hq)) < 260.0) & (g.dist_hq > 5800.0)
        # what stands over the square in the first picture: 62 to 78 m out, in the west (bearing 270) first. (what, wished bearing, half size, turn against the bearing)
        for name, bearing, hx, hy, turn in (("gable", 236.0, gx, gy, 0.0), ("TramToppled", 298.0, 620.0, 210.0, 68.0), ("gable", 304.0, gx, gy, 0.0), ("AdColumn", 262.0, 150.0, 150.0, 0.0), ("BarricadeS", 292.0, 350.0, 150.0, 90.0),
                                            ("Kiosk", 254.0, 200.0, 200.0, 20.0), ("AdColumn", 318.0, 150.0, 150.0, 0.0), ("gable", 215.0, gx, gy, 0.0)):
            place = [(b, r) for b in sorted(np.arange(-26.0, 26.5, 2.0), key=abs) for r in np.arange(6250.0, 8250.0, 200.0)]
            near = name == "TramToppled"                                                      # the wreck lies at the very edge of the building area, inside the first picture
            if near:
                place = [(b, r) for r in np.arange(6450.0, 7100.0, 150.0) for b in sorted(np.arange(-16.0, 16.5, 2.0), key=abs)]
            for db, r in place:
                a = math.radians(bearing + db)
                x, y = hq + r * np.array([math.cos(a), math.sin(a)])
                yaw = bearing + db + turn
                if self.free(x, y, hx, hy, yaw, 40.0, (self.tight & ~(near & (g.dist_hq < 7200.0))) | self.solid | lanes | tram | (g.road_out < 100.0)):
                    if name == "gable":
                        self.ruin("B4_Firewall", x, y, yaw, (0.95, 0.88, 0.80), None, "rim")
                    else:
                        self.put(street + name, x, y, yaw, "Wrecks", float(max(hx, hy)))
                    stood.append("%s %d m bearing %d" % (name, r / 100.0, bearing + db))
                    break
        for d in self.decals:                                                       # two star-shaped heaps of beams were the only thing on the square
            if d["kind"] == "stall" and "CharredTimber" in d["mat"]:
                d["mat"] = RUBBLE_DECALS + "MI_BerlinRubbleDecal_09_AshSoot"
        with open(os.path.join(tg.OUT, "cover_spots.json"), "w") as handle:
            json.dump(self.cover_report, handle, indent=1)
        print("corrected", note, "ambush_2", len(self.cover_report["ambush_2"]), "start rim", stood)
        self.rng = dice

    # ---- grass --------------------------------------------------------------------------------------------------
    def green(self):
        """Dry growth of thirty years: tall and thick on glacis, slope and lots, tufts in the cracks of the streets, reeds at the sludge."""
        g, rng = self.g, self.rng
        w = g.W["BerlinScrub"] / 255.0
        clump = smoothstep(-0.35, 0.35, fbm(120, 9.0, 2))
        sets = [   # meshes, density per square metre at full weight, scale, where
            (("FeatherGrass_Drift", "FeatherGrass_DriftB", "FeatherGrass_DriftC", "Fescue_Clump", "Fescue_ClumpB"), 0.16, (0.8, 1.25), w * (0.25 + 0.75 * clump)),
            (("Wormwood_A", "Dock_A", "Hogweed_A", "Thistle_A"), 0.045, (0.8, 1.3), w * clump),
            (("MeadowGrass_Clump", "Tussock_Low", "Fescue_A"), 0.05, (0.8, 1.2), np.clip(w + 0.25 * (g.road_out > -100) * (g.road_out < 300) * (g.bed_w <= 0), 0, 1)),
            (("Blackthorn_A",), 0.007, (0.9, 1.6), w * clump * (g.road_out > 300)),
            (("MeadowGrass_Clump", "Tussock_Low", "Fescue_A"), 0.11, (0.6, 1.0), (g.rail_d > 120.0) * (g.rail_d < 520.0) * (0.3 + 0.7 * clump)),                      # weeds in the ballast
            (("Reed_A", "Reed_B", "Reed_Fringe"), 0.16, (0.7, 1.15), (g.sludge > 0.01) * (g.sludge < 0.45) * smoothstep(-0.05, 0.35, fbm(121, 12.0, 2)) * (g.bed_w > 0.9))]
        hq = g.feature("hq").points[0]
        ok = (g.d_out < 2600.0) & (g.dist_point(hq) > 5300.0) & ~self.wheat & ~self.ruin_mask & ~((g.uphill > 0.0) & (g.uphill < 2800.0)) & (g.carriage < 0.3) & (self.parkway < 0.3) & ~self.ways
        for names, density, scale, where in sets:
            hit = np.argwhere((rng.random(SHAPE) < density * where) & ok)
            for r, c in hit:
                x, y = tg.SIZE_X / 2.0 - r * 100.0 + rng.uniform(-50, 50), c * 100.0 - tg.SIZE_Y / 2.0 + rng.uniform(-50, 50)
                self.grass.append([self.pick(names), round(x), round(y), int(rng.integers(0, 360)), round(float(rng.uniform(*scale)), 2)])

    # ---- outside ------------------------------------------------------------------------------------------------
    def outside(self):
        """Behind the line of play the city goes on as street blocks, instances without collision. The camera's pivot stops 375 m from the middle on both axes
        (fog square). Arm 52 m, 52 degrees down, field of view 90: it sees 66 m ahead and 114 m into a corner of the picture (Living River: at most 122 m)."""
        g, rng, start = self.g, self.rng, len(self.belt)
        hx, hy, reach = g.spec.xmax, g.spec.ymax, 48600.0
        with open(os.path.join(tg.ROOT, "Saved", "Warsaw", "tenements", "kit_table.json")) as handle:
            kit = {k: h for k, h in json.load(handle)["houses"].items() if not h["corner"]}
        zones = {z: [k for k, h in kit.items() if h["zone"] == z and h["width_y"] >= 1000] for z in ("inner", "praga")}

        def blocked(x, y, r0, r1, yaw):
            sl, m = self.cells(x, y, r0, r1, yaw, 80.0)
            slope = (g.esc_s[sl] > 0.0) & (g.esc_s[sl] < 1.0)
            inner, core = self.cells(x, y, r0 - 110.0, r1 - 110.0, yaw)              # neighbours share a wall
            return bool((((g.road_out[sl] < 120.0) | (g.bed_w[sl] > 0.0) | slope | (g.d_out[sl] < 700.0)) & m).any() or (self.used[inner] & core).any())
        corners = [(hx, -hy), (hx, hy), (-hx, hy), (-hx, -hy), (hx, -hy)]
        # rubble along the line of play: heaps of different size in a line that wanders and breaks off
        for k, (p, t) in enumerate(resample(corners, 300.0)):
            out = np.array([t[1], -t[0]])
            out = out if g.at(g.d_out, *(p + out * 400.0)) > 0 else -out
            wander = 0.5 + 0.5 * math.sin(k * 0.21) * math.cos(k * 0.083 + 1.0)
            if math.sin(k * 0.137 + 2.0) + 0.5 * math.sin(k * 0.41) > 0.75 or rng.random() < 0.12:
                continue
            q = p + out * (200.0 + 1150.0 * wander + float(rng.uniform(-90, 90))) + t * float(rng.uniform(-130, 130))
            if g.at(g.road_out, *q) < 60.0 or g.at(g.bed_w, *q) > 0.02 or 0.0 < g.at(g.esc_s, *q) < 1.0:
                continue
            s = float(rng.uniform(0.6, 1.6))
            self.belt.append([H + "Meshes/SM_ParisHaus_Heap_" + self.pick(["L", "S", "S"]), round(q[0], 1), round(q[1], 1), round(-55.0 * s, 1), round(float(rng.uniform(0, 360)), 1), round(s, 2), 6, ""])
        # blocks: two rows back to back, then a street; 3 to 6 houses, then a side street; every block a little out of line
        houses, fallen = 0, False
        for a, c in zip(corners[:-1], corners[1:]):
            a, c = np.array(a, float), np.array(c, float)
            length = float(np.hypot(*(c - a)))
            t = (c - a) / length
            out = np.array([t[1], -t[0]])
            out = out if (a + c).dot(out) > 0 else -out
            limit = reach - abs((a + c).dot(out)) / 2.0
            depth = 1950.0
            while depth < limit:
                at = -limit
                while at < length + limit:
                    n, turn, shift = int(rng.integers(3, 7)), float(rng.uniform(-4.0, 4.0)), float(rng.uniform(-220, 220))
                    for row, face in ((0.0, 180.0), (1320.0, 0.0)):
                        along = at
                        for _ in range(n):
                            zone = "praga" if g.at(g.Y, *np.clip(a + t * along, -reach, reach)) > 0 else "inner"
                            name = self.pick(zones[zone])
                            half = kit[name]["width_y"] / 2.0
                            along += half
                            mid = at + n * 700.0
                            p = a + t * along + out * (depth + row + shift + math.tan(math.radians(turn)) * (along - mid))
                            along += half + 8.0
                            yaw = math.degrees(math.atan2(out[1], out[0])) + face + turn
                            if max(abs(p[0]), abs(p[1])) > reach or blocked(p[0], p[1], 650.0, half, yaw):
                                continue
                            far = 7 if depth < 5000.0 else 8
                            fallen = rng.random() < 0.20 and not fallen     # never two in a row, and no two alike
                            if fallen:
                                self.belt.append([B + "Meshes/SM_BerlinRuin_B8_DebrisBed", round(p[0], 1), round(p[1], 1), -20.0, round(yaw + 180.0 * int(rng.integers(0, 2)) + float(rng.uniform(-22, 22)), 1), round(float(rng.uniform(0.8, 1.15)), 2), far, ""])
                            else:
                                self.belt.append([kit[name]["mesh"], round(p[0], 1), round(p[1], 1), -12.0, round(yaw, 1), 1.0, far, ""])
                                houses += 1
                            self.take(p[0], p[1], 650.0, half, yaw)
                    at += n * 1400.0 + float(rng.uniform(900, 1700))
                depth += 1320.0 + 1300.0 + float(rng.uniform(1250, 1700))
        print("outer city: %d houses, camera pivot limit %.0f m, sees to %.0f m" % (houses, max(hx, hy) / 100.0, reach / 100.0))
        return len(self.belt) - start

    # ---- navigation of the blocks --------------------------------------------------------------------------------
    def nav_blocks(self):
        """Solid lots as turned boxes; lanes under 6 m for soldiers only, under 8 m without medium and heavy, under 10 m without heavy tanks (from the layout tool's masks)."""
        g, out = self.g, {"blocks": [], "blocks_infantry": [], "blocks_light": [], "blocks_noheavy": []}
        for r in g.spec.regions:
            look = r.raw.get("look")
            if look not in SOLID + ("hull", "steamer"):
                continue
            if "rect" in r.raw:
                q = r.raw["rect"]
                (x, y), (lx, ly), yaw = q["at"], q["size"], q.get("yaw", 0.0)
            else:
                q = np.array(r.raw["polygon"], float)
                (x, y), e, f = q.mean(axis=0), q[1] - q[0], q[2] - q[1]
                lx, ly, yaw = np.hypot(*e), np.hypot(*f), math.degrees(math.atan2(e[1], e[0]))
            z = self.z(x, y)
            package = package_of(r.raw) or ("river" if look in ("hull", "steamer") else "")
            out["blocks"].append([round(float(v), 1) for v in (x, y, lx / 2.0 - 20.0, ly / 2.0 - 20.0, z - 250.0, z + 700.0, yaw)] + ["" if package == "tenements" else package])      # house rows stay closed as whole lots, whoever builds them
        data = np.load(os.path.join(tg.OUT, "nav_masks.npz"))
        cell, xmax, ymin = float(data["cell"]), float(data["xmax"]), float(data["ymin"])
        i, s, m, h = (data[k] for k in ("infantry", "small", "medium", "heavy"))
        rows, cols = np.indices(i.shape)
        X, Y = xmax - (rows + 0.5) * cell, ymin + (cols + 0.5) * cell
        rr, cc = np.clip(np.round((tg.SIZE_X / 2.0 - X) / 100.0).astype(int), 0, tg.VX - 1), np.clip(np.round((Y + tg.SIZE_Y / 2.0) / 100.0).astype(int), 0, tg.VY - 1)
        mine = (g.bed_w[rr, cc] <= 0.0) & ((g.esc_s[rr, cc] <= 0.0) | (g.esc_s[rr, cc] >= 1.0)) & ~g.polygon(self.fort_poly())[rr, cc]
        mine &= ~ndimage.binary_dilation(self.package_ground, iterations=3)[rr, cc]              # pockets, landmarks and Citadel bring their own
        for key, field in (("blocks_infantry", s & ~i), ("blocks_light", m & ~s), ("blocks_noheavy", h & ~m)):
            f = field & mine
            lab, n = ndimage.label(f, structure=np.ones((3, 3)))
            size = ndimage.sum(f, lab, range(1, n + 1)) if n else []
            f &= ~np.isin(lab, [k + 1 for k, v in enumerate(size) if v < 3])
            left = f.copy()
            for r0 in range(f.shape[0]):                                                          # greedy rectangles
                for c0 in range(f.shape[1]):
                    if not left[r0, c0]:
                        continue
                    c1 = c0
                    while c1 + 1 < f.shape[1] and left[r0, c1 + 1]:
                        c1 += 1
                    r1 = r0
                    while r1 + 1 < f.shape[0] and left[r1 + 1, c0:c1 + 1].all():
                        r1 += 1
                    left[r0:r1 + 1, c0:c1 + 1] = False
                    x, y = xmax - (r0 + r1 + 1) / 2.0 * cell, ymin + (c0 + c1 + 1) / 2.0 * cell
                    z = self.z(x, y)
                    out[key].append([round(x, 1), round(y, 1), (r1 - r0 + 1) * cell / 2.0, (c1 - c0 + 1) * cell / 2.0, round(z - 250.0, 1), round(z + 400.0, 1)])
        return out

    def fort_poly(self):
        return self.g.path("fort_wall").pts

    # ---- everything ---------------------------------------------------------------------------------------------
    def run(self):
        g = self.g
        self.parkway = g.park_paths()
        self.package_ground = g.look(*PACKAGE)
        theirs = self.tenements()
        solid = [r for r in g.spec.regions if r.raw.get("look") in SOLID and not (theirs and package_of(r.raw) == "tenements")]
        solid.sort(key=lambda r: -float(g.masks[r.id].sum()))
        n = [self.fill(r) for r in solid]
        print("solid lots %d, pieces %d, lots without a piece %s" % (len(solid), len(self.ruins), [r.id for r, k in zip(solid, n) if k == 0]))
        self.used_early, self.ruins_early = self.used.copy(), len(self.ruins)
        self.resources()
        self.base_rim()
        print("cover", self.cover_spots())
        self.streets()
        self.lots()
        print("between the lots", self.between())
        self.feet_of_walls()
        self.keep_few_feet()
        self.square()
        self.riverbed()
        if FROZEN:
            self.freeze()
        self.correct()
        self.line = line_walls.build(self, resample) if os.environ.get("WARSAW_LINE", "1") == "1" else []
        fresh = self.used & ~self.used_frozen if FROZEN else None
        print("outside", self.outside())
        for x, y, hx, hy, yaw in self.level:                         # level ground under every ruin, soft towards the street
            sl, m = self.cells(x, y, hx, hy, yaw, 500.0)
            if (g.slope[sl] & m).any():
                continue
            dx, dy = g.X[sl] - x, g.Y[sl] - y
            a = math.radians(yaw)
            d = np.maximum(np.maximum(np.abs(dx * math.cos(a) + dy * math.sin(a)) - hx, np.abs(-dx * math.sin(a) + dy * math.cos(a)) - hy), 0.0)
            w = smoothstep(420.0, 60.0, d)
            z = float(np.median(g.Z[sl][d <= 0.0])) if (d <= 0.0).any() else self.z(x, y)
            g.Z[sl] = g.Z[sl] * (1.0 - w) + z * w
        g.Z[self.river] = self.river_z[self.river]
        under = self.ruin_mask | g.look("ruin_hard", "rubble", "house")                      # brick and mortar under the whole block and the lots, not only under the walls
        g.ruin_stain = np.clip(soft(under, 3) * (0.95 + 0.35 * fbm(130, 7.0, 2)), 0.0, 1.0)
        g.contact = np.clip(soft(ndimage.binary_dilation(self.ruin_mask, iterations=2), 2) - self.ruin_mask, 0.0, 1.0)
        walls = self.house_mask | (self.ruin_mask & g.look("house", "ruin_hard"))              # pavement: 4 to 5 m along every house front that looks on a street
        g.front = smoothstep(560.0, 380.0, ndimage.distance_transform_edt(~walls) * 100.0) * smoothstep(1700.0, 1300.0, g.road_out) * (g.road_out > 0.0)
        g.build_layers()
        self.green()
        boxes = self.nav_blocks()
        plain = g.nav
        g.nav = lambda: dict(plain(), **boxes)
        g.write()
        for e in self.ruins:
            e["z"] = round(self.z(*e["at"]) - 6.0 - e.pop("sink"), 1)
        for e in self.actors:
            e["z"] = round(self.z(e["x"], e["y"]) - 4.0 - SINK.get(e["bp"].rsplit("/", 1)[-1], 0.0), 1)
        for e in self.decals:
            e["z"] = round(self.z(e["x"], e["y"]), 1)
        self.feet = [[f[0], f[1], f[2], round(self.z(f[1], f[2]) - 22.0, 1)] + f[3:] for f in self.feet]
        self.belt = [[f[0], f[1], f[2], round(self.z(f[1], f[2]) + f[3], 1)] + f[4:] for f in self.belt]
        if FROZEN:                                                   # debris of the frozen plan, but nothing under a new wall or a new piece
            self.belt = [f for f in self.frozen["belt"] if not g.at(fresh, f[1], f[2])]
            walls = np.array([[f[1], f[2]] for f in self.line], float).reshape(-1, 2)
            self.actors = [e for e in self.actors if e["kind"] not in ("Trees", "Logs", "Cover") or not len(walls) or np.hypot(*(walls - (e["x"], e["y"])).T).min() > 260.0]
        self.grass = [[n_, x, y, round(self.z(x, y) - 3.0), yaw, s] for n_, x, y, yaw, s in self.grass]
        self.rails = [[x, y, round(self.z(x, y), 1), yaw] for x, y, yaw in self.rails]
        self.hulls = [[i, x, y, round(self.z(x, y), 1), yaw, a, b] for i, x, y, yaw, a, b in self.hulls]
        self.kerbs = [[x, y, round(self.z(x, y), 1), yaw] for x, y, yaw in self.kerb_stones()]
        print("kerb stones", len(self.kerbs))
        print("roads", roads_gen.build(self))
        print(start_rails.build(self, resample))
        self.places()
        n_all = len(self.decals)
        crossing = sum((g.dist_line(pts) < w / 2.0 + 250.0).astype(int) for pts, w, _ in g.roads.values()) > 1
        self.decals = [e for e in self.decals if e["kind"] == "crater" or not (g.at(self.on_mesh, e["x"], e["y"]) or (e["kind"] == "track" and g.at(crossing, e["x"], e["y"])))]
        print("decals off the road meshes and crossings:", n_all - len(self.decals), "of", n_all)
        with open(os.path.join(tg.OUT, "Ger_Warschau_dress.json"), "w") as handle:
            json.dump({"ruins": self.ruins, "actors": self.actors, "decals": self.decals, "feet": self.feet, "belt": self.belt, "grass": self.grass, "rails": self.rails, "kerbs": self.kerbs, "line": self.line, "hulls": self.hulls, "barge": next(k for k in BOUNDS if k.endswith("/SM_Berlin_Barge"))}, handle)
        kinds = {}
        for a in self.actors:
            kinds[a["kind"]] = kinds.get(a["kind"], 0) + 1
        print("ruins %d, actors %s, decals %d, feet %d, belt %d, grass %d, rails %d" % (len(self.ruins), kinds, len(self.decals), len(self.feet), len(self.belt), len(self.grass), len(self.rails)))
        print("block boxes", {k: len(v) for k, v in boxes.items()})
        self.plan()

    def plan(self):
        k = 2.0
        img = Image.open(os.path.join(tg.OUT, "preview.png")).convert("RGB")
        d = ImageDraw.Draw(img)
        px = lambda x, y: ((y + tg.SIZE_Y / 2.0) / 100.0 * k, (tg.SIZE_X / 2.0 - x) / 100.0 * k)

        def rect(x, y, hx, hy, yaw, colour):
            a = math.radians(yaw)
            d.polygon([px(x + sx * hx * math.cos(a) - sy * hy * math.sin(a), y + sx * hx * math.sin(a) + sy * hy * math.cos(a)) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))], outline=colour)
        for e in self.ruins:
            c = {"tall": (255, 90, 60), "mid": (255, 160, 60), "low": (240, 210, 90), "heap": (190, 170, 140)}[PIECES[e["piece"]][0]]
            rect(*e["at"], KIT[e["piece"]][2], KIT[e["piece"]][3], e["yaw"], c)
        for e in self.belt:
            q = px(e[1], e[2])
            d.point([q, (q[0] + 1, q[1])], fill=(150, 130, 120))
        colours = {"Cover": (80, 220, 255), "Trees": (60, 160, 60), "Lamps": (255, 255, 255), "Wrecks": (230, 60, 230), "Logs": (200, 140, 60), "Resources": (80, 255, 160)}
        for e in self.actors:
            q = px(e["x"], e["y"])
            d.rectangle([q[0] - 2, q[1] - 2, q[0] + 2, q[1] + 2], fill=colours.get(e["kind"], (0, 0, 0)))
        img.crop((int(px(0, -38500)[0]), int(px(32000, 0)[1]), int(px(0, 38500)[0]), int(px(-32000, 0)[1]))).save(os.path.join(tg.OUT, "plan.png"))


if __name__ == "__main__":
    Dress().run()
