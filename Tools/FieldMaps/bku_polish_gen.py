"""Polish-round dressing for Field_BerlinKanal (offline; applied by bku_polish.py in the build editor).

    python Source/Tools/FieldMaps/bku_polish_gen.py 1        -> Saved/FieldMaps/BerlinKanal/polish/BKU_polish_r1.json

Round 1 (Ger_Berlin's ground language, MapDesigner/ConvoyMaps/POLISH_ROUNDS.md):
- Berlin rubble decals (16-cell atlas MI_BerlinRubbleDecal_NN) in front of and behind every play-area ruin: brick spill
  fans and masonry strips at the street front, heaps behind, roof/slate/glass litter further out. Decal convention
  (rubble_place_gen.py): rotation (0, -90, yaw), a fan whose wall lies at bearing B gets yaw B + 90, a strip along
  bearing R gets yaw R; DecalColor = (1, brightness, 0 when mirrored else 1, opacity); half size 200 * s.
- Street ground: cracks, concrete debris, torn-up setts and paving slabs on the cobbled roads, manholes, dirt prints
  on the verges, puddles in some craters, crater marks on the bare flats.
- Crushable Berlin furniture (BP_BerlinFurn_*) and its debris decal in front of house ruins; crushable street poles.
- POIs from existing objects: a parked Soviet supply train in the freight yard, a wrecked train by the rail bridge,
  barricades and sandbags at both bridgeheads, a car pile-up, a burnt bus at the tram depot start, crates in the
  warehouse court, an abandoned Flak 88 on the south quay (any squad can crew it).
"""
import json
import math
import os
import random
import sys

import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
T = os.path.join(ROOT, "Saved", "FieldMaps", "BerlinKanal", "terrain")
OUT = os.path.join(ROOT, "Saved", "FieldMaps", "BerlinKanal", "polish")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bku_terrain_gen import B_DIMS, KIT  # noqa: E402

RUB = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RubbleDecals/MI_BerlinRubbleDecal_"
NAMES = ["00_BrickSpillFan", "01_BrickHeapSpread", "02_MasonryStrip", "03_CornerPile", "04_PlasterDust",
         "05_ConcreteRebar", "06_RoofTiles", "07_SlateShards", "08_CharredTimber", "09_AshSoot", "10_GlassShards",
         "11_SettsTornUp", "12_PavingSlabs", "13_SteelScrap", "14_SandstoneBlocks", "15_GritSpill"]
C_FAN, C_HEAP, C_STRIP, C_CORNER, C_PLASTER, C_CONCRETE, C_TILES, C_SLATE, C_TIMBER, C_ASH, C_GLASS, C_SETTS, \
    C_PAVING, C_STEEL, C_SANDSTONE, C_GRIT = range(16)
DEC = "/Game/RTS_Survival/Materials/Decals/"
FURN_DECAL = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Furniture/Materials/MI_BerlinFurnitureDebris_Decal"
FURN = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Furniture/Blueprints/BP_BerlinFurn_"
FURN_NAMES = ["01_Wardrobe", "02_IronBed", "03_KitchenTable", "04_ChairFallen", "05_Armchair", "06_Sofa", "07_Bathtub",
              "08_TiledStove", "09_Piano", "10_ChestOfDrawers", "11_BookshelfFallen", "12_KitchenDresser", "13_Desk",
              "14_Washstand", "15_ClockFallen", "16_Radiator", "17_Toilet", "18_KitchenRange", "19_Sideboard",
              "20_RoundTableTipped", "21_Pram", "22_SewingTable", "23_Gramophone", "24_TrunkAndSuitcases",
              "25_CoatStand", "26_CellarShelf", "27_WashTubMangle", "28_Vitrine", "29_LampAndRug",
              "30_BarrelAndCrates", "31_DoorLeafFallen", "32_HandCart"]
ENV = "/Game/RTS_Survival/Blueprints/Environment/"
DEST = ENV + "DestructableEnvActor/"
POLES = [DEST + "Civilian/Poles/BP_Civilian_Dest_CrushablePole_Electric1",
         DEST + "Civilian/Poles/BP_Civilian_Dest_CrushablePole_Electric2",
         DEST + "Civilian/Poles/BP_Civilian_Dest_CrushablePoleLight"]
CARS = [ENV + "Props/OldCars/Cover/BP_Cover_OldCar_" + n for n in
        ("Sedan", "Limousine", "Coupe", "PanelVan", "Pickup", "Compact", "Fastback", "Cabriolet")]
HEDGEHOG = DEST + "Military/Barricades/BP_Military_Dest_Hedgehog"
HEDGEHOG_L = DEST + "Military/Barricades/BP_Military_Dest_LargeHedgehog"
SANDBAGS = [DEST + "NaturalCover/SandBagWalls/BP_Cover_RusSandbags_" + n for n in
            ("LongArc", "SingleStraight", "Cornered", "ZigZag", "DoubleStraight")]
TRAINS = "/Game/RTS_Survival/Blueprints/GroundVehicles/Trains/Soviet/Meshes/"

MAIN_CLEAR = 1300.0          # props: kept this far from the main-road centre line (flank escorts drive 9 m off it)


class Gen:
    def __init__(self, rnd):
        self.round = rnd
        self.rng = random.Random(1945 + rnd)
        self.lay = json.load(open(os.path.join(T, "BKU_layout.json")))
        self.dress = json.load(open(os.path.join(T, "BKU_dress.json")))
        lay = self.lay["landscape"]
        self.heights = np.fromfile(self.lay["files"]["height"], dtype="<u2").reshape(lay["verts_y"], lay["verts_x"])
        self.decals, self.actors, self.special = [], [], []
        self.paths = {p["id"]: p for p in self.lay["paths"]}
        self.feats = {f["id"]: f for f in self.lay["features"]}
        self.main = np.asarray(self.paths["main_road"]["points"], float)
        self.canal = np.asarray(self.lay["canal"]["axis"], float)
        self.taken = []          # (x, y, r) for props

    # ---- geometry -----------------------------------------------------------------------------------------------
    def gz(self, x, y):
        lay = self.lay["landscape"]
        fx = (x - lay["corner"][0]) / lay["quad_cm"]
        fy = (y - lay["corner"][1]) / lay["quad_cm"]
        ix = int(min(max(fx, 0), lay["verts_x"] - 2))
        iy = int(min(max(fy, 0), lay["verts_y"] - 2))
        tx, ty = fx - ix, fy - iy
        h = lambda i, j: (float(self.heights[j, i]) - 32768.0) * 100.0 / 128.0
        return (h(ix, iy) * (1 - tx) * (1 - ty) + h(ix + 1, iy) * tx * (1 - ty) + h(ix, iy + 1) * (1 - tx) * ty +
                h(ix + 1, iy + 1) * tx * ty)

    @staticmethod
    def dline(p, pts):
        best = 1e18
        for a, b in zip(pts[:-1], pts[1:]):
            e = b - a
            t = max(0.0, min(1.0, float(np.dot(np.asarray(p) - a, e) / max(np.dot(e, e), 1e-9))))
            best = min(best, float(np.linalg.norm(np.asarray(p) - a - t * e)))
        return best

    def inside(self, x, y, pad=300.0):
        b = self.lay["bounds"]
        return b["xmin"] + pad < x < b["xmax"] - pad and b["ymin"] + pad < y < b["ymax"] - pad

    def in_canal(self, x, y, pad=200.0):
        return self.dline((x, y), self.canal) < self.lay["canal"]["half_cm"] + pad

    def free(self, x, y, r, main_clear=MAIN_CLEAR):
        if not self.inside(x, y) or self.in_canal(x, y, 500.0):
            return False
        if self.dline((x, y), self.main) < main_clear:
            return False
        if self.dline((x, y), np.asarray(self.paths["branch_road"]["points"], float)) < 1000.0:
            return False
        for fid in ("hq",):
            p = self.feats[fid]["points"][0]
            if math.hypot(x - p[0], y - p[1]) < 6200.0:
                return False
        for f in self.lay["features"]:
            if f["raw"].get("strength_slot") and math.hypot(x - f["points"][0][0], y - f["points"][0][1]) < 1300.0:
                return False
        for d in self.lay["dams"].values():
            if math.hypot(x - d["centre"][0], y - d["centre"][1]) < 2600.0:
                return False
        for line in self.lay.get("sidings", []):
            if self.dline((x, y), np.asarray(line, float)) < r + 400.0:
                return False
        for (qx, qy, qr) in self.taken:
            if math.hypot(x - qx, y - qy) < r + qr:
                return False
        for e in self.dress["ruins"]:
            if e["kind"] != "backdrop" and math.hypot(x - e["x"], y - e["y"]) < r + 500.0:
                return False
        return True

    # ---- emitters -----------------------------------------------------------------------------------------------
    def rubble(self, cell, x, y, yaw, s, g=None, a=None, mirror=None):
        if not (abs(x) < self.lay["landscape"]["size_x"] / 2 - 500 and abs(y) < self.lay["landscape"]["size_y"] / 2 - 500):
            return
        if self.in_canal(x, y, -200.0) and not self.on_road_bridge((x, y)):
            return
        mirror = self.rng.random() < 0.5 if mirror is None else mirror
        self.decals.append({"mat": RUB + NAMES[cell], "x": round(x, 1), "y": round(y, 1), "z": round(self.gz(x, y), 1),
                            "yaw": round(yaw % 360.0, 2), "half": round(200.0 * s, 1), "depth": 180.0,
                            "color": [1.0, round(g if g is not None else self.rng.uniform(0.82, 1.0), 3),
                                      0.0 if mirror else 1.0, round(a if a is not None else self.rng.uniform(0.85, 1.0), 3)],
                            "sort": 3, "kind": "rubble_" + NAMES[cell][3:]})

    def decal(self, mat, x, y, half, yaw=None, sort=1, kind="ground", color=None):
        if self.in_canal(x, y, -200.0) and not self.on_road_bridge((x, y)):
            return
        e = {"mat": mat, "x": round(x, 1), "y": round(y, 1), "z": round(self.gz(x, y), 1),
             "yaw": round(self.rng.uniform(0, 360) if yaw is None else yaw, 2), "half": round(half, 1), "depth": 160.0,
             "sort": sort, "kind": kind}
        if color is not None:
            e["color"] = color
        self.decals.append(e)

    def actor(self, bp, label, folder, x, y, yaw, scale=1.0, dz=0.0, r=300.0, mesh=False, collision=True, z=None,
              pitch=0.0, roll=0.0):
        self.actors.append({"bp" if not mesh else "mesh": bp, "label": label, "folder": folder, "x": round(x, 1),
                            "y": round(y, 1), "z": round((self.gz(x, y) if z is None else z) + dz, 1),
                            "yaw": round(yaw % 360.0, 2), "scale": scale, "collision": collision,
                            "pitch": round(pitch, 1), "roll": round(roll, 1)})
        self.taken.append((x, y, r))

    # ---- rules --------------------------------------------------------------------------------------------------
    def ruin_frame(self, e):
        hx, hy, ox, oy = KIT.get(e["piece"]) or B_DIMS.get(e["piece"], (60.0, 450.0, 0.0, 0.0))
        yaw = math.radians(e["yaw"])
        f = (math.cos(yaw), math.sin(yaw))
        r = (-math.sin(yaw), math.cos(yaw))
        cx, cy = e["x"] + ox * f[0] + oy * r[0], e["y"] + ox * f[1] + oy * r[1]
        return (cx, cy), f, r, hx, hy, e["yaw"]

    def rubble_at_ruins(self):
        fam = {"E1": "slate", "E2": "slate", "E5": "tiles", "E7": "tiles", "E4": None, "E6": None, "B5": "tiles",
               "B1": "tiles", "B2": "tiles", "B3": "slate", "B4": None, "B6": None}
        for e in self.dress["ruins"]:
            backdrop = e["kind"] == "backdrop"
            if e["piece"][:2] in ("B7", "B8"):
                continue
            if backdrop and self.rng.random() < 0.55:
                continue
            (cx, cy), f, r, hx, hy, yaw = self.ruin_frame(e)
            family = fam.get(e["piece"][:2])
            slots = max(1, int(round(2 * hy / 600.0)))
            for k in range(slots):
                if self.rng.random() > (0.7 if e["piece"][:2] in ("E1", "E2", "E5", "E7") else 0.45):
                    continue
                s = self.rng.uniform(0.8, 1.25)
                h = 200.0 * s
                ly = -hy + (k + 0.5) * 2 * hy / slots + self.rng.uniform(-0.2, 0.2) * 2 * hy / slots
                if self.rng.random() < 0.72:
                    lx = hx + h + (110.0 if self.round >= 2 else -45.0)
                    x, y = cx + f[0] * lx + r[0] * ly, cy + f[1] * lx + r[1] * ly
                    if self.dline((x, y), self.main) > 950.0:
                        if self.round >= 2:
                            self.rubble(C_FAN, x, y, yaw + 180.0 + 90.0, s, g=self.rng.uniform(0.62, 0.85), a=1.0)
                        else:
                            self.rubble(C_FAN, x, y, yaw + 180.0 + 90.0, s)
                else:
                    lx = hx + h * 0.35
                    x, y = cx + f[0] * lx + r[0] * ly, cy + f[1] * lx + r[1] * ly
                    if self.dline((x, y), self.main) > 950.0:
                        self.rubble(C_STRIP, x, y, yaw + 90.0, s)
            if family and self.rng.random() < 0.5:
                lx = hx + self.rng.uniform(380.0, 700.0)
                ly = self.rng.uniform(-hy, hy)
                x, y = cx + f[0] * lx + r[0] * ly, cy + f[1] * lx + r[1] * ly
                cell = {"tiles": (C_TILES, C_GLASS, C_PLASTER), "slate": (C_SLATE, C_GLASS, C_TILES)}[family]
                if self.dline((x, y), self.main) > 950.0:
                    self.rubble(self.rng.choice(cell), x, y, self.rng.uniform(0, 360), self.rng.uniform(0.8, 1.15),
                                a=0.8)
            if self.rng.random() < 0.45:
                s = self.rng.uniform(0.9, 1.3)
                lx = -hx - 200.0 * s * 0.9
                ly = self.rng.uniform(-hy * 0.6, hy * 0.6)
                x, y = cx + f[0] * lx + r[0] * ly, cy + f[1] * lx + r[1] * ly
                self.rubble(C_HEAP if self.rng.random() < 0.6 else C_ASH, x, y, self.rng.uniform(0, 360), s)
            if not backdrop and e["piece"][:2] in ("E1", "E2") and self.rng.random() < 0.6:
                lx, ly = hx * 0.2, self.rng.uniform(-hy * 0.5, hy * 0.5)
                x, y = cx + f[0] * lx + r[0] * ly, cy + f[1] * lx + r[1] * ly
                self.rubble(C_TIMBER, x, y, self.rng.uniform(0, 360), self.rng.uniform(0.9, 1.2), g=0.75)

    def street_ground(self):
        """Cracks, concrete debris, torn setts, paving slabs and manholes on the cobbled roads; prints on the verges."""
        roads = [(self.main, 760.0, 1.0)] + [(np.asarray(p["points"], float), 400.0, 0.6) for p in self.lay["paths"]
                                              if p["kind"] == "road" and p["id"] != "main_road"]
        cracks = [DEC + "Concrete/MI_RTS_Decal_Crack%d" % i for i in (1, 3, 4, 5, 6)]
        debris = [DEC + "Concrete/MI_RTS_Decal_Concrete_Debris_0%d" % i for i in (1, 2, 3, 5)] + \
            [DEC + "Concrete/MI_RTS_Decal_Concrete_Scatter_03"]
        manholes = [DEC + "Covers/ManholeCover/MI_RTS_Decal_Round_Manhole_Cover_ujbmedgn_1K",
                    DEC + "Covers/ManholeCover/MI_RTS_Decal_Round_Manhole_Cover_ukfoedrcw_1K",
                    DEC + "Covers/ManholeCover/MI_RTS_Decal_Round_Manhole_Cover_ui5idbzcw_1K"]
        prints = [DEC + "DirtTracks/MI_Decal_Dirt_Prints_0%d" % i for i in (1, 2, 3)]
        for pts, half, dens in roads:
            for a, b in zip(pts[:-1], pts[1:]):
                L = float(np.linalg.norm(b - a))
                t = (b - a) / L
                n = np.array([t[1], -t[0]])
                bearing = math.degrees(math.atan2(t[1], t[0]))
                s = self.rng.uniform(0, 500)
                while s < L:
                    p = a + t * s
                    u = self.rng.random()
                    if u < 0.35 * dens:
                        q = p + n * self.rng.uniform(-half * 0.8, half * 0.8)
                        if self.inside(*q, pad=0):
                            self.decal(self.rng.choice(cracks), q[0], q[1], self.rng.uniform(250, 450), sort=1, kind="crack")
                    elif u < 0.6 * dens:
                        q = p + n * self.rng.choice([-1, 1]) * self.rng.uniform(half * 0.6, half + 300)
                        if self.inside(*q, pad=0):
                            self.decal(self.rng.choice(debris), q[0], q[1], self.rng.uniform(300, 550), sort=1,
                                       kind="debris")
                    elif u < 0.72 * dens:
                        q = p + n * self.rng.uniform(-half * 0.6, half * 0.6)
                        if self.inside(*q, pad=0):
                            self.rubble(C_SETTS if self.rng.random() < 0.6 else C_PAVING, q[0], q[1],
                                        bearing + self.rng.uniform(-20, 20), self.rng.uniform(0.7, 1.0), a=0.9)
                    elif u < 0.78 * dens and half > 700:
                        q = p + n * self.rng.uniform(-250, 250)
                        if self.inside(*q, pad=0):
                            self.decal(self.rng.choice(manholes), q[0], q[1], 70.0, sort=2, kind="manhole")
                    elif u < 0.9 * dens:
                        q = p + n * self.rng.choice([-1, 1]) * self.rng.uniform(half + 100, half + 600)
                        if self.inside(*q, pad=0):
                            self.decal(self.rng.choice(prints), q[0], q[1], self.rng.uniform(250, 400), sort=1,
                                       kind="prints")
                    s += self.rng.uniform(700.0, 1300.0) / max(dens, 0.3)

    def craters_and_flats(self):
        """Puddles in a third of the craters; crater and ash marks on the bare open ground (the flats near the start
        and on the north bank read as empty from the RTS camera)."""
        for e in self.dress["decals"]:
            if e["kind"] == "crater" and self.rng.random() < 0.35:
                n = int(e["mat"][-2:])
                self.decal(DEC + "CraterDirt/MI_Decal_Crater_Dirt_%02d_Water" % n, e["x"], e["y"], e["size"] * 0.3,
                           sort=2, kind="puddle")
        b = self.lay["bounds"]
        placed = 0
        for _ in range(3000):
            x, y = self.rng.uniform(b["xmin"], b["xmax"]), self.rng.uniform(b["ymin"], b["ymax"])
            if not self.free(x, y, 600.0, main_clear=1200.0):
                continue
            if any(math.hypot(x - e["x"], y - e["y"]) < 2500.0 for e in self.dress["ruins"] if e["kind"] != "backdrop"):
                continue
            u = self.rng.random()
            if u < 0.45:
                self.decal(DEC + "CraterDirt/MI_Decal_Crater_Dirt_%02d" % self.rng.randint(1, 6), x, y,
                           self.rng.uniform(350, 650), sort=0, kind="crater_small")
            elif u < 0.75:
                self.rubble(self.rng.choice([C_ASH, C_GRIT, C_PLASTER]), x, y, self.rng.uniform(0, 360),
                            self.rng.uniform(0.9, 1.4), a=0.75)
            else:
                self.rubble(self.rng.choice([C_HEAP, C_CONCRETE, C_STEEL, C_SANDSTONE]), x, y, self.rng.uniform(0, 360),
                            self.rng.uniform(0.8, 1.2))
            self.taken.append((x, y, 450.0))
            placed += 1
            if placed >= 140:
                break

    def furniture(self):
        """Household wreckage tipped out in front of the house ruins (any tank crushes it) + its debris decal."""
        n = 0
        for e in self.dress["ruins"]:
            if e["kind"] == "backdrop" or e["piece"][:2] not in ("E5", "E7", "E2", "E1"):
                continue
            if self.rng.random() > 0.5:
                continue
            (cx, cy), f, r, hx, hy, yaw = self.ruin_frame(e)
            for _ in range(self.rng.randint(1, 2)):
                lx, ly = hx + self.rng.uniform(250.0, 650.0), self.rng.uniform(-hy, hy)
                x, y = cx + f[0] * lx + r[0] * ly, cy + f[1] * lx + r[1] * ly
                if not self.free(x, y, 180.0):
                    continue
                name = self.rng.choice(FURN_NAMES)
                self.actor(FURN + name, "Furn_%s_%03d" % (name, n), "Furniture", x, y, self.rng.uniform(0, 360), r=180.0)
                self.decal(FURN_DECAL, x + self.rng.uniform(-100, 100), y + self.rng.uniform(-100, 100),
                           self.rng.uniform(200, 320), sort=3, kind="furniture_debris",
                           color=[(self.rng.randint(0, 15) + 0.5) / 16.0, 0.0, 0.0, 1.0])
                n += 1
        print("furniture %d" % n)

    def poles(self):
        """Crushable street poles along the side streets and both verges of the main road (12 m off its centre)."""
        n = 0
        lines = [(self.main, 1250.0, 2600.0)] + [(np.asarray(p["points"], float), 650.0, 2200.0) for p in self.lay["paths"]
                                                 if p["kind"] == "road" and p["id"] not in ("main_road", "branch_road")]
        for pts, off, step in lines:
            side = 1
            for a, b in zip(pts[:-1], pts[1:]):
                L = float(np.linalg.norm(b - a))
                t = (b - a) / L
                nn = np.array([t[1], -t[0]])
                s = self.rng.uniform(300, step)
                while s < L - 200:
                    q = a + t * s + nn * side * off
                    side = -side if self.rng.random() < 0.5 else side
                    if self.free(q[0], q[1], 150.0, main_clear=1200.0) and self.rng.random() < 0.8:
                        yaw = math.degrees(math.atan2(t[1], t[0])) + self.rng.choice([0, 180])
                        self.actor(self.rng.choice(POLES), "Pole_%03d" % n, "Street", q[0], q[1], yaw, r=150.0)
                        n += 1
                    s += step * self.rng.uniform(0.8, 1.2)
        print("poles %d" % n)

    def pois(self):
        """Small scenes from existing objects at the places that matter for the convoy fight."""
        F = self.feats
        # freight yard: a parked Soviet supply train on the freight line next to the yard (laid out in the editor
        # from the mesh lengths along the line, so it sits on the track)
        self.special.append({"kind": "train", "label": "POI_YardTrain", "line": self.lay["rail_line"],
                             "start_x": 33000.0, "cars": ["SM_SovietTrain_Locomotive", "SM_SovietTrain_CargoCar",
                                                          "SM_SovietTrain_CargoCar", "SM_SovietTrain_FuelCar",
                                                          "SM_SovietTrain_CargoCar"], "root": TRAINS})
        # wrecked train south of the rail bridge: derailed loco + cargo car beside the line
        self.special.append({"kind": "wreck_train", "label": "POI_WreckTrain", "line": self.lay["rail_line"],
                             "at_x": -6200.0, "side_cm": 650.0, "root": TRAINS,
                             "cars": ["SM_DestroyedSovietTrain_Locomotive", "SM_DestroyedSovietTrain_CargoCar"]})
        # bridgeheads: Soviet sandbags + hedgehogs on the north side, a pushed-aside German barricade and a car
        # pile-up on the south side; both kept off the road
        road = self.lay["dams"]["road_bridge"]
        c, d = np.asarray(road["centre"]), np.asarray(road["dir"])
        n = np.array([-d[1], d[0]])
        north, south = c - d * 3400.0, c + d * 3400.0          # dir points south-east (bearing 156)
        for k, (side, along) in enumerate(((1, 0), (-1, 300), (1, -900))):
            p = north + n * side * 1700.0 - d * along
            if self.free(p[0], p[1], 300.0):
                self.actor(SANDBAGS[k % len(SANDBAGS)], "POI_BridgeN_Sandbags_%d" % k, "POI/BridgeheadN", p[0], p[1],
                           math.degrees(math.atan2(d[1], d[0])) + 180.0, r=350.0)
        for k in range(5):
            side = 1 if k % 2 else -1
            p = north + n * side * self.rng.uniform(1500.0, 2400.0) - d * self.rng.uniform(600.0, 1800.0)
            if self.free(p[0], p[1], 200.0):
                self.actor(HEDGEHOG if k % 3 else HEDGEHOG_L, "POI_BridgeN_Hedgehog_%d" % k, "POI/BridgeheadN", p[0], p[1],
                           self.rng.uniform(0, 360), r=220.0)
        for k in range(4):
            side = 1 if k % 2 else -1
            p = south + n * side * self.rng.uniform(1500.0, 2300.0) + d * self.rng.uniform(200.0, 1400.0)
            if self.free(p[0], p[1], 200.0):
                self.actor(HEDGEHOG, "POI_BridgeS_Hedgehog_%d" % k, "POI/BridgeheadS", p[0], p[1],
                           self.rng.uniform(0, 360), r=220.0)
        for k in range(3):
            p = south + n * -1 * (1700.0 + 350.0 * k) + d * (700.0 + 500.0 * k)
            if self.free(p[0], p[1], 280.0):
                self.actor(CARS[k], "POI_BridgeS_Car_%d" % k, "POI/BridgeheadS", p[0], p[1],
                           math.degrees(math.atan2(d[1], d[0])) + self.rng.uniform(-40, 40), r=300.0)
        # the tram depot start: a burnt bus and two cars at the yard edge (outside the build area)
        h = F["hq"]["points"][0]
        for k, (dx, dy, yaw, bp) in enumerate(((-6800.0, 1500.0, 80.0, DEST + "Civilian/BP_Civilian_Dest_Bus"),
                                               (-6500.0, -2500.0, 20.0, CARS[3]), (-5600.0, 4800.0, 130.0, CARS[0]))):
            x, y = h[0] + dx, h[1] + dy
            self.actor(bp, "POI_Depot_%d" % k, "POI/TramDepot", x, y, yaw, r=400.0)
        # warehouse court: crates and drums
        w = next(r for r in self.lay["regions"] if r["id"] == "warehouse")["centre"]
        for k, (dx, dy, bp) in enumerate(((-600.0, 900.0, DEST + "Airport/BP_Airport_Dest_CrateStack01"),
                                          (500.0, -700.0, ENV + "Prypyat/Airfield/Blueprints/BP_Prypyat_FuelDrums"),
                                          (800.0, 600.0, ENV + "Prypyat/Airfield/Blueprints/BP_Prypyat_ServiceCrates"))):
            self.special.append({"kind": "bp_if_exists", "bp": bp, "label": "POI_Warehouse_%d" % k,
                                 "folder": "POI/Warehouse", "x": w[0] + dx, "y": w[1] + dy, "yaw": self.rng.uniform(0, 360)})
        # an abandoned Flak 88 on the south quay, aimed across the canal at the north-bank road
        q = F["amb_quay"]["points"][0]
        self.special.append({"kind": "abandoned_gun", "label": "POI_Quay_Flak88", "folder": "POI/SouthQuay",
                             "x": q[0] - 900.0, "y": q[1] - 1400.0, "yaw": 15.0})

    def flats(self):
        """The bare flats (start surroundings, north bank, freight-yard edge) read empty from the RTS camera: rubble heap
        cover and small ruin stubs (destructible kit pieces) spread over them, each with a spill decal."""
        heaps = ["Brick", "Block", "Concrete_A", "Concrete_B", "Concrete_C", "Collapse_S", "Collapse_L"]
        stubs = ["E4_StubRing_A", "E4_StubRing_B", "E6_HeapFin_A", "E6_HeapFin_B"]
        b = self.lay["bounds"]
        nh = ns = 0
        for _ in range(4000):
            if nh >= 45 and ns >= 14:
                break
            x, y = self.rng.uniform(b["xmin"], b["xmax"]), self.rng.uniform(b["ymin"], b["ymax"])
            if any(math.hypot(x - e["x"], y - e["y"]) < 1800.0 for e in self.dress["ruins"] if e["kind"] != "backdrop"):
                continue
            stub = ns < 14 and self.rng.random() < 0.3
            if not self.free(x, y, 900.0 if stub else 450.0, main_clear=1700.0 if stub else 1400.0):
                continue
            yaw = self.rng.uniform(0, 360)
            if stub:
                piece = self.rng.choice(stubs)
                self.actor("/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_" + piece,
                           "Flat_Ruin_%s_%02d" % (piece, ns), "Flats", x, y, yaw, r=900.0)
                self.rubble(C_FAN, x + 650 * math.cos(math.radians(yaw)), y + 650 * math.sin(math.radians(yaw)),
                            yaw + 180.0 + 90.0, 1.1)
                ns += 1
            elif nh < 45:
                key = self.rng.choice(heaps)
                self.actor("/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Cover/BP_BerlinCoverHeap_" + key,
                           "Flat_Heap_%s_%02d" % (key, nh), "Flats", x, y, yaw, scale=self.rng.uniform(0.9, 1.2),
                           dz=-5.0, r=450.0)
                self.rubble(self.rng.choice([C_HEAP, C_GRIT, C_ASH]), x, y, self.rng.uniform(0, 360), 1.2, a=0.85)
                nh += 1
        print("flats: heaps %d, stubs %d" % (nh, ns))

    # ---- round 2 (critique_r1) ---------------------------------------------------------------------------------
    def ruts(self):
        """Wheel and track ruts along the main road (Ger_Berlin's rut rule, berlin_dress_gen): stretches of 20-45 m in two
        lanes, then a gap, so the convoy road has a direction (critique_r1 #5). The tracks texture runs across the
        decal's yaw axis: +90 lays it along the road. A lighter set on the branch road."""
        tracks = [DEC + "DirtTracks/MI_Decal_Dirt_Tracks_0%d" % i for i in (1, 2, 3)]
        n = 0
        for pts, lanes, keep in ((self.main, (-280.0, 280.0), 1.0),
                                 (np.asarray(self.paths["branch_road"]["points"], float), (0.0,), 0.55)):
            samples = []
            for a, b in zip(pts[:-1], pts[1:]):
                L = float(np.linalg.norm(b - a))
                t = (b - a) / L
                for k in range(int(L / 100.0)):
                    samples.append((a + t * 100.0 * k, t))
            for lane in lanes:
                i = self.rng.randint(3, 10)
                off = lane + self.rng.uniform(-40.0, 40.0)          # one offset per lane for the whole road
                while i < len(samples):
                    stretch = self.rng.randint(25, 50)
                    for j in range(i, min(i + stretch, len(samples)), 3):
                        p, t = samples[j]
                        if self.rng.random() > keep:
                            continue
                        q = p + np.array([-t[1], t[0]]) * (off + self.rng.uniform(-15.0, 15.0))
                        if not self.inside(q[0], q[1], pad=0.0):
                            continue
                        if self.in_canal(q[0], q[1], 0.0) and not self.on_road_bridge(q):
                            continue
                        self.decal(self.rng.choice(tracks), q[0], q[1], self.rng.uniform(190.0, 225.0),
                                   yaw=math.degrees(math.atan2(t[1], t[0])) + 90.0 + self.rng.uniform(-4.0, 4.0),
                                   sort=1, kind="rut")
                        n += 1
                    i += stretch + self.rng.randint(4, 8)
        print("ruts %d" % n)

    def on_road_bridge(self, q):
        d = self.lay["dams"]["road_bridge"]
        c, u = np.asarray(d["centre"]), np.asarray(d["dir"])
        rel = np.asarray(q) - c
        return abs(-rel[0] * u[1] + rel[1] * u[0]) < d["half_width_cm"] and abs(float(rel @ u)) < 4000.0

    def cover_lines(self):
        """Lines of 2-3 collapse heaps 30-70 m off the road, parallel to it: cover aimed at the convoy where the flats
        were empty (critique_r1 #6), and a few small ruin stubs with them."""
        heaps = ["Collapse_L", "Collapse_S", "Concrete_A", "Brick"]
        n_groups = n_stub = 0
        s_total = 0.0
        segs = []
        for a, b in zip(self.main[:-1], self.main[1:]):
            L = float(np.linalg.norm(b - a))
            segs.append((a, b, L, s_total))
            s_total += L
        s = 3000.0
        while s < s_total - 2000.0:
            a, b, L, s0 = next(sg for sg in segs if sg[3] <= s <= sg[3] + sg[2])
            t = (b - a) / L
            nrm = np.array([t[1], -t[0]])
            p = a + t * (s - s0)
            for side in (-1, 1):
                if self.rng.random() < 0.35:
                    continue
                c = p + nrm * side * self.rng.uniform(3000.0, 7000.0)
                pts = [c + t * k * 650.0 for k in range(-1, 2)]
                if not all(self.free(q[0], q[1], 420.0, main_clear=1700.0) for q in pts):
                    continue
                for k, q in enumerate(pts[:self.rng.choice([2, 3, 3])]):
                    key = self.rng.choice(heaps)
                    self.actor("/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Cover/BP_BerlinCoverHeap_" + key,
                               "Line_Heap_%s_%02d_%d" % (key, n_groups, k), "CoverLines", q[0], q[1],
                               math.degrees(math.atan2(t[1], t[0])) + self.rng.uniform(-25, 25),
                               scale=self.rng.uniform(0.95, 1.2), dz=-5.0, r=420.0)
                    self.rubble(self.rng.choice([C_HEAP, C_CONCRETE, C_GRIT]), q[0], q[1], self.rng.uniform(0, 360),
                                1.25, g=0.75, a=0.95)
                if n_stub < 8 and self.rng.random() < 0.4:
                    q = c - nrm * side * 900.0
                    if self.free(q[0], q[1], 800.0, main_clear=1900.0):
                        piece = self.rng.choice(["E4_StubRing_A", "E6_HeapFin_A", "E6_HeapFin_B", "E4_StubRing_B"])
                        self.actor("/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_" + piece,
                                   "Line_Ruin_%s_%02d" % (piece, n_stub), "CoverLines", q[0], q[1],
                                   math.degrees(math.atan2(-nrm[1] * side, -nrm[0] * side)), r=800.0)
                        n_stub += 1
                n_groups += 1
            s += self.rng.uniform(5500.0, 8000.0)
        print("cover lines %d, stubs %d" % (n_groups, n_stub))

    def poles2(self):
        """Poles as streets have them (critique_r1 #11): one side per street, one type per street, even ~30 m spacing,
        a quarter of them knocked over into the rubble."""
        n = 0
        lines = [(self.main, 1250.0, 3000.0, POLES[0], 1)]
        k = 0
        for p in self.lay["paths"]:
            if p["kind"] == "road" and p["id"] not in ("main_road", "branch_road"):
                lines.append((np.asarray(p["points"], float), 650.0, 2800.0, POLES[1], -1 if k % 2 else 1))
                k += 1
        for pts, off, step, bp, side in lines:
            for a, b in zip(pts[:-1], pts[1:]):
                L = float(np.linalg.norm(b - a))
                t = (b - a) / L
                nn = np.array([t[1], -t[0]])
                s = step * 0.5
                while s < L - 200:
                    q = a + t * s + nn * side * off
                    s += step
                    if not self.free(q[0], q[1], 150.0, main_clear=1200.0):
                        continue
                    yaw = math.degrees(math.atan2(t[1], t[0]))
                    down = self.rng.random() < 0.25
                    self.actor(bp, "Pole_%03d" % n, "Street", q[0], q[1], yaw + (self.rng.uniform(-30, 30) if down else 0.0),
                               r=150.0, pitch=(self.rng.uniform(65.0, 80.0) * self.rng.choice([-1, 1]) if down else 0.0),
                               dz=(20.0 if down else 0.0))
                    n += 1
        print("poles %d" % n)

    def place_near(self, label, bp, x, y, yaw, r, folder, tries=24, reach=1500.0, scale=1.0, mesh=False, main_clear=None):
        """Place at (x, y) or the nearest free spot within `reach` (spiral search). Returns True when placed."""
        for k in range(tries + 1):
            if k == 0:
                q = (x, y)
            else:
                ang = k * 2.4
                rr = reach * math.sqrt(k / tries)
                q = (x + math.cos(ang) * rr, y + math.sin(ang) * rr)
            if self.free(q[0], q[1], r, main_clear=main_clear or MAIN_CLEAR):
                self.actor(bp, label, folder, q[0], q[1], yaw, r=r, scale=scale, mesh=mesh)
                return True
        self.skips.append(label)
        return False

    def scene(self, name, items, minimum):
        placed = sum(1 for it in items if it)
        self.scenes[name] = (placed, len(items), minimum)
        if placed < minimum:
            self.failures.append("%s: %d of %d placed (minimum %d)" % (name, placed, len(items), minimum))

    def pois2(self):
        F = self.feats
        road = self.lay["dams"]["road_bridge"]
        c, d = np.asarray(road["centre"]), np.asarray(road["dir"])
        nn = np.array([-d[1], d[0]])
        bear = math.degrees(math.atan2(d[1], d[0]))
        # north bridgehead: a Soviet sandbag U-nest each side of the road, 14-20 m off it, hedgehog line behind
        north = c - d * 3800.0
        res = []
        for side in (-1, 1):
            base = north + nn * side * 1700.0
            for k, (piece, du, dv, dyaw) in enumerate((("LongArc", 0.0, 0.0, 0.0), ("SingleStraight", -350.0, 330.0, 90.0),
                                                        ("SingleStraight", -350.0, -330.0, -90.0))):
                q = base - d * du + nn * dv
                res.append(self.place_near("POI_BridgeN_Sandbags_%d_%d" % (side, k), SANDBAGS[["LongArc", "SingleStraight",
                                           "Cornered", "ZigZag", "DoubleStraight"].index(piece)], q[0], q[1],
                                           bear + 180.0 + dyaw, 110.0, "POI/BridgeheadN", reach=1600.0, tries=48))
        for k in range(6):
            side = 1 if k % 2 else -1
            q = north - d * (1500.0 + 380.0 * (k // 2)) + nn * side * self.rng.uniform(1500.0, 2200.0)
            res.append(self.place_near("POI_BridgeN_Hedgehog_%d" % k, HEDGEHOG_L if k < 2 else HEDGEHOG, q[0], q[1],
                                       self.rng.uniform(0, 360), 200.0, "POI/BridgeheadN", reach=1600.0, tries=48))
        self.scene("north bridgehead", res, 9)
        # south bridgehead: a 3-car pile-up shoved onto the verge, large hedgehogs pushed aside
        south = c + d * 3800.0
        res = []
        for k in range(3):
            q = south + d * (400.0 * k) - nn * (1650.0 + 120.0 * k)
            res.append(self.place_near("POI_BridgeS_Car_%d" % k, CARS[k], q[0], q[1], bear + 70.0 + 35.0 * k, 260.0,
                                       "POI/BridgeheadS", reach=1500.0, tries=40))
        for k in range(4):
            side = 1 if k % 2 else -1
            q = south + d * (900.0 + 400.0 * k) + nn * side * self.rng.uniform(1500.0, 2100.0)
            res.append(self.place_near("POI_BridgeS_Hedgehog_%d" % k, HEDGEHOG_L if k % 2 else HEDGEHOG, q[0], q[1],
                                       self.rng.uniform(0, 360), 200.0, "POI/BridgeheadS", reach=2000.0, tries=64))
        for k, (along, side, bp) in enumerate(((3600.0, -1, "Cover/BP_BerlinCoverHeap_Collapse_L"),
                                               (2600.0, -1, "Blueprints/BP_BerlinRuin_B8_DebrisBed"),
                                               (2200.0, 1, "Cover/BP_BerlinCoverHeap_Collapse_L"),
                                               (3200.0, 1, "Blueprints/BP_BerlinRuin_E7_HalfHouse_A"))):
            q = south + d * along + nn * side * 1900.0
            res.append(self.place_near("POI_BridgeS_Fill_%d" % k,
                                       "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/" + bp, q[0], q[1],
                                       bear + 90.0 * side, 450.0, "POI/BridgeheadS", reach=1200.0, tries=30,
                                       main_clear=1250.0))
        self.scene("south bridgehead", res, 9)
        # lock footbridge: hedgehog pairs at both ends, the 5 m footway left clear (it reads infantry-only)
        lk = self.lay["dams"]["weir"]
        lc, ld = np.asarray(lk["centre"]), np.asarray(lk["dir"])
        ln = np.array([-ld[1], ld[0]])
        res = []
        for end in (-1, 1):
            for side in (-1, 1):
                q = lc + ld * end * (self.lay["canal"]["half_cm"] + 450.0) + ln * side * 175.0
                self.actor(HEDGEHOG, "POI_Lock_Hedgehog_%d_%d" % (end, side), "POI/Lock", q[0], q[1],
                           self.rng.uniform(0, 360), r=150.0)
                res.append(True)
        for end in (-1, 1):
            for side in (-1, 1):
                q = lc + ld * end * (self.lay["canal"]["half_cm"] + 700.0) + ln * side * 650.0
                self.actor("/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Cover/BP_BerlinCoverHeap_" +
                           ("Concrete_A" if side < 0 else "Brick"), "POI_Lock_Heap_%d_%d" % (end, side), "POI/Lock",
                           q[0], q[1], self.rng.uniform(0, 360), r=150.0)
                res.append(True)
        self.scene("lock", res, 8)
        # tram depot (round 3, critique_r2 #2): a 60 x 40 m rectangle on the side street west of the HQ build area.
        # Local frame: u along the street (north), v west (away from the street). Fence on the west and south sides with
        # two 7 m gates, the two shed floors side by side on the north side with their walls, tram rails running in,
        # the bus and two cars nose to tail inside the south fence (one askew), crates by the sheds.
        dp = self.lay["depot"]
        C = np.asarray(dp["centre"], float)
        hu, hv = dp["half"]
        U, Vw = np.array([1.0, 0.0]), np.array([0.0, -1.0])

        def at(u, v):
            q = C + U * u + Vw * v
            return float(q[0]), float(q[1])
        res = []
        fence = DEST + "Military/ConcreteWall/BP_Dest_PostApo_ConcreteFenceLong"
        k = 0
        for u in np.arange(-hu + 500.0, hu, 1000.0):                    # west side (v = +hv), one gate
            if abs(u - 500.0) < 400.0:
                continue
            x, y = at(u, hv)
            self.actor(fence, "POI_Depot_Fence_%02d" % k, "POI/TramDepot", x, y, 90.0, r=100.0)
            res.append(True)
            k += 1
        for v in np.arange(-hv + 500.0, hv, 1000.0):                     # south side (u = -hu), one gate
            if abs(v - 1500.0) < 400.0:
                continue
            x, y = at(-hu, v)
            self.actor(fence, "POI_Depot_Fence_%02d" % k, "POI/TramDepot", x, y, 0.0, r=100.0)
            res.append(True)
            k += 1
        for j, v in enumerate((-hv / 2.0 + 200.0, hv / 2.0 - 200.0)):     # sheds side by side on the north side
            x, y = at(hu - 900.0, v)
            self.actor(ENV + "GroundEnvActors/PostApoTown/BP_PostApo_BuildingPlateauRect", "POI_Depot_ShedFloor_%d" % j,
                       "POI/TramDepot", x, y, 0.0, r=100.0)
            res.append(True)
            for i, (piece, du, dv, yaw) in enumerate((("B4_Firewall", 500.0, 0.0, 0.0), ("B7_WallCore", 0.0, 750.0, 90.0))):
                x2, y2 = at(hu - 900.0 + du, v + dv)
                self.actor("/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_" + piece,
                           "POI_Depot_ShedWall_%d_%d" % (j, i), "POI/TramDepot", x2, y2, yaw, r=100.0)
            fx, fy_ = at(hu - 900.0, v + (650.0 if v > 0 else -650.0))
            self.actor("/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_B2_Facade2St_A",
                       "POI_Depot_ShedFacade_%d" % j, "POI/TramDepot", fx, fy_, 90.0 if v > 0 else -90.0, r=100.0)
        # rails stop 3 m short of the firewalls
        self.special.append({"kind": "rails", "label": "POI_Depot_TramRails",
                             "lines": [[list(at(-hu + 400.0, v)), list(at(hu - 900.0, v))]
                                       for v in (-hv / 2.0 + 200.0, hv / 2.0 - 200.0)]})
        for j, (bp, dv, yaw_off) in enumerate(((DEST + "Civilian/BP_Civilian_Dest_Bus", 0.0, 0.0),
                                                (CARS[3], -1600.0, 0.0), (CARS[0], 1600.0, 14.0))):
            x, y = at(-hu + 350.0, dv)
            self.actor(bp, "POI_Depot_Vehicle_%d" % j, "POI/TramDepot", x, y, -90.0 + yaw_off, r=100.0)
            res.append(True)
        for j, (du, dv) in enumerate(((hu - 2300.0, 0.0), (hu - 3300.0, 0.0))):
            x, y = at(du, dv)
            self.actor(DEST + "Airport/BP_Airport_Dest_CrateStack01", "POI_Depot_Crates_%d" % j, "POI/TramDepot", x, y,
                       self.rng.uniform(0, 360), r=100.0)
            res.append(True)
        self.depot_ash = [at(-hu + 350.0, dv) for dv in (0.0, -1600.0, 1600.0)]
        for x, y in self.depot_ash:
            self.rubble(C_ASH, x, y, self.rng.uniform(0, 360), 1.3, a=0.9)
        self.scene("tram depot", res, len(res))
        # south quay: crates and drums against the coping, a sandbag nest round the Flak 88, a facade row behind
        q0 = np.asarray(F["amb_quay"]["points"][0], float)
        res = []
        flak = (q0[0] - 900.0, q0[1] - 1400.0)
        self.special.append({"kind": "abandoned_gun", "label": "POI_Quay_Flak88", "folder": "POI/SouthQuay",
                             "x": flak[0], "y": flak[1], "yaw": 15.0})
        self.taken.append((flak[0], flak[1], 500.0))
        # round 3: a nest that clears the gun's 7 m footprint (Cornered at the front corners, LongArc behind, 4.5-5.5 m
        # from the centre), crates and drums within 6-10 m against the coping, heaps 10-20 m east and west, the ruin
        # frontage behind (critique_r2 #10)
        fy = math.radians(15.0)
        fw, rw = (math.cos(fy), math.sin(fy)), (-math.sin(fy), math.cos(fy))

        def rel(lf, lr):
            return flak[0] + fw[0] * lf + rw[0] * lr, flak[1] + fw[1] * lf + rw[1] * lr
        for k, (piece, lf, lr, dyaw) in enumerate((("Cornered", 650.0, 520.0, 0.0), ("Cornered", 650.0, -520.0, -90.0),
                                                    ("LongArc", -700.0, 0.0, 180.0))):
            x, y = rel(lf, lr)
            self.actor(SANDBAGS[["LongArc", "SingleStraight", "Cornered"].index(piece)], "POI_Quay_FlakSandbags_%d" % k,
                       "POI/SouthQuay", x, y, 15.0 + dyaw, r=120.0)
            self.actors[-1]["clear_of"] = "POI_Quay_Flak88"
            res.append(True)
        for k, (lf, lr, bp) in enumerate(((650.0, 800.0, DEST + "Airport/BP_Airport_Dest_CrateStack01"),
                                          (600.0, -850.0, ENV + "Prypyat/Airfield/Blueprints/BP_Prypyat_FuelDrums"),
                                          (150.0, 950.0, ENV + "Prypyat/Airfield/Blueprints/BP_Prypyat_ServiceCrates"))):
            x, y = rel(lf, lr)
            self.actor(bp, "POI_Quay_Stack_%d" % k, "POI/SouthQuay", x, y, 15.0 + 20.0 * k, r=120.0)
            res.append(True)
        for k, (lf, lr, key) in enumerate(((100.0, 1500.0, "Collapse_S"), (-200.0, -1700.0, "Brick"),
                                           (-300.0, 2000.0, "Concrete_A"))):
            x, y = rel(lf, lr)
            res.append(self.place_near("POI_Quay_Heap_%d" % k,
                                       "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Cover/BP_BerlinCoverHeap_" + key,
                                       x, y, self.rng.uniform(0, 360), 300.0, "POI/SouthQuay", reach=500.0))
        for k in range(3):
            q = q0 + np.array([-2600.0, -2000.0 + 1400.0 * k])
            piece = ["E7_HalfHouse_A", "E7_HalfHouse_B", "E5_Shell1St_A"][k]
            res.append(self.place_near("POI_Quay_Frontage_%d" % k,
                                       "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_" + piece,
                                       q[0], q[1], 0.0, 650.0, "POI/SouthQuay", reach=900.0))
        self.scene("south quay", res, 10)
        # flak battery: a sandbag ring round the ammo bunker, a crate yard at the branch road's end
        bd = np.asarray(F["battery_dest"]["points"][0], float)
        res = []
        for pit, side in enumerate((-1, 1)):
            pc = bd + np.array([side * 1100.0, -700.0])
            for k, (piece, ang, dyaw) in enumerate((("Cornered", 45.0, 0.0), ("Cornered", 135.0, 90.0),
                                                     ("LongArc", 270.0, 0.0))):
                a = math.radians(ang)
                q = pc + np.array([math.cos(a), math.sin(a)]) * 350.0
                self.actor(SANDBAGS[["LongArc", "SingleStraight", "Cornered"].index(piece)],
                           "POI_Battery_Pit%d_Sandbags_%d" % (pit, k), "POI/FlakBattery", q[0], q[1], ang + dyaw, r=100.0)
                self.actors[-1]["clear_of_line"] = "branch_road"
                res.append(True)
        self.scene("flak battery", res, 6)
        # the hill crown (critique_r2 #1): heaps and debris beds round the AA slot, the slot itself kept clear
        s2 = next(f for f in self.lay["features"] if f["id"] == "slot_2")["points"][0]
        res = []
        for k in range(10):
            a = math.radians(k * 36.0 + self.rng.uniform(-12, 12))
            rr = self.rng.uniform(1100.0, 2600.0)
            key = ["Collapse_L", "Concrete_A", "Collapse_S", "Brick", "Concrete_B"][k % 5]
            res.append(self.place_near("POI_Hill_Heap_%d" % k,
                                       "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Cover/BP_BerlinCoverHeap_" + key,
                                       s2[0] + math.cos(a) * rr, s2[1] + math.sin(a) * rr, self.rng.uniform(0, 360), 320.0,
                                       "POI/HillCrown", reach=500.0))
        for k, ang in enumerate((60.0, 240.0)):
            a = math.radians(ang)
            res.append(self.place_near("POI_Hill_DebrisBed_%d" % k,
                                       "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_B8_DebrisBed",
                                       s2[0] + math.cos(a) * 1900.0, s2[1] + math.sin(a) * 1900.0, ang, 500.0, "POI/HillCrown",
                                       reach=600.0))
        self.scene("hill crown", res, 8)
        # freight yard: the parked train on the first siding, crate rows along the second
        sid = self.lay.get("sidings", [])
        if sid:
            self.special.append({"kind": "train", "label": "POI_YardTrain", "line": sid[0], "start_x": 33300.0,
                                 "cars": ["SM_SovietTrain_Locomotive", "SM_SovietTrain_CargoCar", "SM_SovietTrain_CargoCar",
                                          "SM_SovietTrain_FuelCar", "SM_SovietTrain_CargoCar"], "root": TRAINS})
            res = []
            for k in range(4):
                p0, p1 = np.asarray(sid[1][0]), np.asarray(sid[1][1])
                q = p0 + (p1 - p0) * (0.2 + 0.2 * k) + np.array([0.0, 600.0])
                res.append(self.place_near("POI_Yard_Crates_%d" % k, DEST + "Airport/BP_Airport_Dest_CrateStack01", q[0], q[1],
                                           2.0, 260.0, "POI/FreightYard", reach=500.0))
            self.scene("freight yard", res, 3)
        # road bridge (critique_r2 #5): setts and crack decals on the deck, paving slabs at both ends, concrete heap
        # wedges in the corners between deck and coping, 9 m+ off the road centre
        rb = self.lay["dams"]["road_bridge"]
        bc, bu = np.asarray(rb["centre"]), np.asarray(rb["dir"])
        bn = np.array([-bu[1], bu[0]])
        for k in range(6):
            q = bc + bu * self.rng.uniform(-1500.0, 1500.0) + bn * self.rng.uniform(-600.0, 600.0)
            self.rubble(C_SETTS if k % 2 else C_PAVING, q[0], q[1], math.degrees(math.atan2(bu[1], bu[0])), 0.8, a=0.9)
        for end in (-1, 1):
            q = bc + bu * end * 1900.0
            self.rubble(C_PAVING, q[0], q[1], math.degrees(math.atan2(bu[1], bu[0])), 1.0, a=0.9)
        res = []
        for end in (-1, 1):
            for side in (-1, 1):
                q = bc + bu * end * 1500.0 + bn * side * 1150.0
                ok = False
                for step in range(8):
                    qq = q + bu * end * 200.0 * step
                    if not self.in_canal(qq[0], qq[1], 150.0) and self.dline(qq, self.main) > 950.0:
                        self.actor("/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Cover/BP_BerlinCoverHeap_Concrete_A",
                                   "POI_Bridge_Wedge_%d_%d" % (end, side), "POI/RoadBridge", qq[0], qq[1],
                                   self.rng.uniform(0, 360), r=200.0)
                        ok = True
                        break
                res.append(ok)
        self.scene("road bridge wedges", res, 3)
        # smouldering ruins and smoke (critique_r2 #15): Ger_Berlin's NS_BerlinAtmo_Smoulder_* on ruins near the road and
        # the bridgeheads, two slow smoke palls over the north-bank blocks and the hill, one ruin fire at the exit bend
        fx = []
        ruins = [e for e in self.dress["ruins"] if e["kind"] not in ("backdrop",) and e["piece"][:2] in ("E1", "E5", "E7", "B2", "B3")]
        self.rng.shuffle(ruins)
        for e in ruins:
            if len(fx) >= 9:
                break
            if self.dline((e["x"], e["y"]), self.main) < 6000.0:
                fx.append({"system": ["Wisp", "Shell", "Hero"][len(fx) % 3], "x": e["x"], "y": e["y"], "z": e["z"] + 150.0})
        self.special.append({"kind": "fx", "label": "POI_FX", "smoulder": fx,
                             "palls": [[17000.0, -2000.0], [15500.0, 14500.0], [-24000.0, 20000.0]]})
        # wrecked train south of the rail bridge (kept from round 1)
        self.special.append({"kind": "wreck_train", "label": "POI_WreckTrain", "line": self.lay["rail_line"],
                             "at_x": -6200.0, "side_cm": 650.0, "root": TRAINS,
                             "cars": ["SM_DestroyedSovietTrain_Locomotive", "SM_DestroyedSovietTrain_CargoCar"]})
        # warehouse court: crates and drums inside the facade ring
        w = next(r for r in self.lay["regions"] if r["id"] == "warehouse")["centre"]
        res = []
        for k, (dx, dy, bp) in enumerate(((-600.0, 700.0, DEST + "Airport/BP_Airport_Dest_CrateStack01"),
                                          (500.0, -600.0, ENV + "Prypyat/Airfield/Blueprints/BP_Prypyat_FuelDrums"),
                                          (700.0, 600.0, ENV + "Prypyat/Airfield/Blueprints/BP_Prypyat_ServiceCrates"),
                                          (-700.0, -700.0, ENV + "Prypyat/Airfield/Blueprints/BP_Prypyat_ServiceCrates"))):
            self.actor(bp, "POI_Warehouse_%d" % k, "POI/Warehouse", w[0] + dx, w[1] + dy, self.rng.uniform(0, 360), r=200.0)
            res.append(True)
        self.scene("warehouse court", res, 4)

    def run(self):
        if self.round >= 2:
            self.skips, self.failures, self.scenes = [], [], {}
            self.rubble_at_ruins()
            self.pois2()
            self.cover_lines()
            self.furniture()
            self.poles2()
            self.ruts()
            self.street_ground()
            for e in self.dress["decals"]:                       # puddles in a third of the craters
                if e["kind"] == "crater" and self.rng.random() < 0.33:
                    nn_ = int(e["mat"][-2:])
                    self.decal(DEC + "CraterDirt/MI_Decal_Crater_Dirt_%02d_Water" % nn_, e["x"], e["y"], e["size"] * 0.28,
                               sort=2, kind="puddle")
            print("scenes %s" % self.scenes)
            print("skipped %s" % self.skips)
            if self.failures:
                raise SystemExit("NAMED POI FAILURES: %s" % self.failures)
            self.finish()
            return
        self.rubble_at_ruins()
        self.pois()
        self.flats()
        self.furniture()
        self.poles()
        self.street_ground()
        self.craters_and_flats()
        self.finish()

    def finish(self):
        os.makedirs(OUT, exist_ok=True)
        path = os.path.join(OUT, "BKU_polish_r%d.json" % self.round)
        json.dump({"decals": self.decals, "actors": self.actors, "special": self.special}, open(path, "w"))
        kinds = {}
        for d in self.decals:
            kinds[d["kind"]] = kinds.get(d["kind"], 0) + 1
        print("decals %d %s" % (len(self.decals), dict(sorted(kinds.items()))))
        print("actors %d, special %d -> %s" % (len(self.actors), len(self.special), path))


if __name__ == "__main__":
    Gen(int(sys.argv[1]) if len(sys.argv) > 1 else 1).run()
