"""Field_BerlinKanal round 5: placement data (church, graveyard, hill dressing, lanes, decals) for bku_r5.py.

Called by bku_r5_gen.main() after the terrain patch, so every z here is on the NEW ground. Clearance against the
standing dressing uses the live-level dump r5/dump_pre.json (xy never changes in round 5).

Entry formats (bku_r5.py):
  actors: {"bp" | "mesh": path, "label", "folder", "x", "y", "z", "yaw", "pitch", "roll", "scale": [sx, sy, sz],
           "collision": bool, "nav": bool, "seat": "pivot" | "mesh"}
  decals: bku_polish format {"mat", "x", "y", "z", "yaw", "half", "depth", "sort", "kind", "color"?}
  lanes:  {"name", "kind", "bp", "width", "points": [[x, y], ...] (evenly resampled, corners rounded), "offset"}
"""
import json
import math
import random

import numpy as np

import bku_r5_gen as G

CH = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Church/"
RUIN = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/"
B8 = RUIN + "Blueprints/BP_BerlinRuin_B8_DebrisBed"
MASONRY = RUIN + "Cover/BP_BerlinCover_10_MasonryBlock"
HEAP_CHUNK = RUIN + "Cover/BP_BerlinCover_03_HeapChunk"
HEAPS = [RUIN + "Cover/BP_BerlinCoverHeap_" + n for n in ("Brick", "Collapse_S", "Concrete_A")]
DEAD_TREE = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/BP_Scorch_Dest_DeadTree"
COLUMNS = ("/Game/Modular_MedievalTown_WI/Meshes/Buildings/SM_Column_Stone_1",
           "/Game/Modular_MedievalTown_WI/Meshes/Buildings/SM_Column_Stone_2")
LANE_BP = {"sett": "/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/BerlinLane/BP_GroundPathSpline_BerlinSett",
           "track": "/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/BerlinLane/BP_GroundPathSpline_BerlinTrack",
           "path": "/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/BerlinLane/BP_GroundPathSpline_BerlinTrack"}
RUB = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RubbleDecals/MI_BerlinRubbleDecal_"
RUBN = ["00_BrickSpillFan", "01_BrickHeapSpread", "02_MasonryStrip", "03_CornerPile", "04_PlasterDust",
        "05_ConcreteRebar", "06_RoofTiles", "07_SlateShards", "08_CharredTimber", "09_AshSoot", "10_GlassShards",
        "11_SettsTornUp", "12_PavingSlabs", "13_SteelScrap", "14_SandstoneBlocks", "15_GritSpill"]
DEC = "/Game/RTS_Survival/Materials/Decals/"
CRATER = [DEC + "CraterDirt/MI_Decal_Crater_Dirt_%02d" % k for k in (1, 2, 3, 4, 5, 6)]
CRACK = [DEC + "Concrete/MI_RTS_Decal_Crack%d" % k for k in (1, 3, 4, 5, 6)]
DEBRIS = [DEC + "Concrete/MI_RTS_Decal_Concrete_Debris_0%d" % k for k in (1, 2, 3, 5)]
DIRT = [DEC + "DirtTracks/MI_Decal_Dirt_0%d" % k for k in (1, 2, 3, 4)]
PRINTS = [DEC + "DirtTracks/MI_Decal_Dirt_Prints_0%d" % k for k in (1, 2, 3)]
TRACKS = [DEC + "DirtTracks/MI_Decal_Dirt_Tracks_0%d" % k for k in (1, 2, 3)]
MANHOLES = [DEC + "Covers/ManholeCover/MI_RTS_Decal_Round_Manhole_Cover_ui5idbzcw_1K",
            DEC + "Covers/ManholeCover/MI_RTS_Decal_Round_Manhole_Cover_ujbmedgn_1K"]
S = G.CHURCH_SCALE
NO_PUSH = ("Line_Heap", "POI_BridgeS", "POI_BridgeN", "Battery", "POI_Lock", "WreckTrain")   # designed barricades / positions stay
SANDBAGS = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/SandBagWalls/BP_Cover_RusSandbags_Cornered"
# the column / gravestone meshes carry no vertex colour (reads white: full dust + soot in M_BerlinRuin), so they get
# their own instances with dust and soot dialled down; the stones use the plaster branch as grey-ochre stone
PIER_MAT = [[0, CH + "MI_Church_PierBrick"]]
STONE_MAT = [[0, CH + "MI_Church_GraveStone"]]
PIER_CPD = [0.8, 0.66, 0.58, 0.6]
STONE_CPD = [0.66, 0.63, 0.56, 0.7]
CHURCH_CPD = [1.0, 0.9, 0.8, 0.7]
MAIN_HALF = 800.0


line_pts = {}


class Placer:
    def __init__(self, Z, dump, lay):
        self.Z = Z
        self.rng = random.Random(1207)
        self.actors, self.decals, self.lanes, self.log, self.push = [], [], [], [], []
        self.lay = lay
        self.dump = dump
        self.main = np.asarray(next(p for p in lay["paths"] if p["id"] == "main_road")["points"], float)
        self.canal = np.asarray(lay["canal"]["axis"], float)
        paths = {q["id"]: np.asarray(q["points"], float) for q in lay["paths"]}
        # painted roads a lane may run into: (centreline, cobble edge off the centre)
        self.roads = {"main": (self.main, 720.0), "branch": (paths["branch_road"], 460.0),
                      "rail": (paths["freight_line"], 1050.0)}      # rail: the embankment foot
        # standing obstacles (not round-5, not decals, not map-wide): xy box for lane clearance
        self.obst = []
        for a in dump:
            lab = a["label"]
            if a["cls"] in ("DecalActor",) or lab.startswith("BKU_R5_") or "ism" in a:
                continue
            if not lab.startswith("BKU_") or lab.startswith(("BKU_Landscape", "BKU_Convoy", "BKU_Marker", "BKU_Canal",
                                                             "BKU_Rails", "BKU_Site", "BKU_Strength", "BKU_P4_FX")):
                continue
            ex, ey = a["be"][0], a["be"][1]
            polluted = max(ex, ey) > 2500.0
            if polluted:     # trees / poles / hedgehogs: their bounds include child nav blockers; use a pivot disc
                self.obst.append((lab, a["loc"][0] - 150, a["loc"][0] + 150, a["loc"][1] - 150, a["loc"][1] + 150))
            else:
                self.obst.append((lab, a["bo"][0] - ex, a["bo"][0] + ex, a["bo"][1] - ey, a["bo"][1] + ey))
        self.ism = []        # (owner label, x, y) instance positions (feet / backdrop ruins)
        self.decal_xy = [(a["loc"][0], a["loc"][1]) for a in dump if a["cls"] == "DecalActor"]

    # ---------------------------------------------------------------------------------------------- helpers
    def gz(self, x, y):
        fx = (x - G.CORNER) / G.Q
        fy = (y - G.CORNER) / G.Q
        i = int(min(max(fx, 0), G.V - 2))
        j = int(min(max(fy, 0), G.V - 2))
        tx, ty = fx - i, fy - j
        Z = self.Z
        return float(Z[j, i] * (1 - tx) * (1 - ty) + Z[j, i + 1] * tx * (1 - ty) + Z[j + 1, i] * (1 - tx) * ty +
                     Z[j + 1, i + 1] * tx * ty)

    @staticmethod
    def dline(p, pts):
        pts = np.asarray(pts, float)
        best = 1e18
        for a, b in zip(pts[:-1], pts[1:]):
            e = b - a
            t = max(0.0, min(1.0, float(np.dot(np.asarray(p) - a, e) / max(np.dot(e, e), 1e-9))))
            best = min(best, float(np.linalg.norm(np.asarray(p) - a - t * e)))
        return best

    def actor(self, path, label, x, y, yaw=0.0, scale=1.0, mesh=False, z=None, dz=0.0, pitch=0.0, roll=0.0,
              collision=True, nav=True, folder="Church", seat="pivot", cpd=None, mat=None):
        sc = list(scale) if isinstance(scale, (list, tuple)) else [scale, scale, scale]
        if cpd is not None or mat is not None:
            self._extra = {"cpd": cpd, "mat": mat}
        else:
            self._extra = None
        self.actors.append({("mesh" if mesh else "bp"): path, "label": label, "folder": folder, "x": round(x, 1),
                            "y": round(y, 1), "z": round((self.gz(x, y) if z is None else z) + dz, 1),
                            "yaw": round(yaw % 360.0, 2), "pitch": round(pitch, 2), "roll": round(roll, 2),
                            "scale": [v if isinstance(v, str) else round(v, 4) for v in sc], "collision": collision, "nav": nav, "seat": seat})
        if self._extra:
            self.actors[-1].update({k: v for k, v in self._extra.items() if v is not None})

    def decal(self, mat, x, y, half, yaw=None, sort=1, kind="r5", color=None, depth=170.0):
        if self.dline((x, y), self.canal) < self.lay["canal"]["half_cm"] + 150.0:
            return
        e = {"mat": mat, "x": round(x, 1), "y": round(y, 1), "z": round(self.gz(x, y), 1),
             "yaw": round(self.rng.uniform(0, 360) if yaw is None else yaw % 360.0, 2), "half": round(half, 1),
             "depth": depth, "sort": sort, "kind": kind}
        if color is not None:
            e["color"] = color
        self.decals.append(e)
        self.decal_xy.append((x, y))

    def rubble(self, cell, x, y, yaw, s, kind, g=None, a=None):
        self.decal(RUB + RUBN[cell], x, y, 200.0 * s, yaw, sort=3, kind=kind,
                   color=[1.0, round(g if g is not None else self.rng.uniform(0.7, 0.9), 3),
                          0.0 if self.rng.random() < 0.5 else 1.0, round(a if a is not None else self.rng.uniform(0.8, 1.0), 3)])

    # ---------------------------------------------------------------------------------------------- church
    def church(self):
        nx, ny = G.NAVE_AT
        tx, ty = G.TOWER_AT
        pad = G.PAD_Z
        self.actor(CH + "BP_Church_Nave", "Church_Nave", nx, ny, scale=S, z=self.gz(nx, ny), cpd=CHURCH_CPD)
        self.actor(CH + "BP_Church_Tower", "Church_Tower", tx, ty, scale=S, z=self.gz(tx, ty), cpd=CHURCH_CPD)
        # piers inside the roofless nave: two straight rows 9 m apart, 4.4 m bays, brick (the nave's own ruin material),
        # 55-70% of the wall height; three broken: a stump plus its shaft lying flat in the bay, a drum across the aisle
        rnd = random.Random(15)
        wall_h = 1229.0 * S
        k = 0
        for xo in (-450.0, 450.0):
            x = nx + xo
            inward = 0.0 if xo < 0 else 180.0
            for i in range(8):
                y = ny - 1300.0 + 440.0 * i
                if k in (3, 9, 12):
                    self.actor(COLUMNS[k % 2], "Church_Pier_Stump_%02d" % k, x, y, yaw=90.0, mesh=True,
                               scale=["XY120", "XY120", "Z%.0f" % rnd.uniform(110, 190)], folder="Church/Piers",
                               seat="base", mat=PIER_MAT, cpd=PIER_CPD)
                    ln = rnd.uniform(250, 290)
                    self.actor(COLUMNS[k % 2], "Church_Pier_Fallen_%02d" % k, x + rnd.uniform(-20, 20),
                               y + 220.0 - ln / 2.0, yaw=90.0 + rnd.uniform(-6, 6), mesh=True, pitch=-90.0, dz=52.0,
                               scale=["XY120", "XY120", "Z%.0f" % ln], collision=False, nav=False,
                               folder="Church/Piers", mat=PIER_MAT, cpd=PIER_CPD)
                    self.actor(COLUMNS[(k + 1) % 2], "Church_Pier_Drum_%02d" % k, x + (90.0 if xo < 0 else -90.0), y + 40.0,
                               yaw=inward + rnd.uniform(-15, 15), mesh=True, pitch=-90.0, dz=52.0,
                               scale=["XY120", "XY120", "Z%.0f" % rnd.uniform(170, 230)], collision=False, nav=False,
                               folder="Church/Piers", mat=PIER_MAT, cpd=PIER_CPD)
                else:
                    f = rnd.uniform(0.55, 0.7) if rnd.random() < 0.75 else rnd.uniform(0.28, 0.42)
                    self.actor(COLUMNS[k % 2], "Church_Pier_%02d" % k, x, y, yaw=90.0, mesh=True,
                               pitch=0.0, roll=rnd.uniform(-1.5, 1.5),
                               scale=["XY120", "XY120", "Z%.0f" % (wall_h * f)], folder="Church/Piers", seat="base",
                               mat=PIER_MAT, cpd=PIER_CPD)
                    if rnd.random() < 0.7:      # a 0.3-0.5 m rubble collar round the foot
                        self.actor(HEAP_CHUNK, "Church_PierCollar_%02d" % k, x + rnd.uniform(-25, 25),
                                   y + rnd.uniform(-25, 25), yaw=rnd.uniform(0, 360), scale=rnd.uniform(0.55, 0.7),
                                   dz=-25.0, collision=False, nav=False, folder="Church/Piers")
                k += 1
        # rubble cones: spire collapse by the tower (sunk so its tip is not lifted), nave rubble inside
        for i, (rx, ry, yaw, sc) in enumerate(((-850.0, -800.0, 110.0, 0.55), (1100.0, -950.0, 250.0, 0.5))):
            self.actor(B8, "Church_SpireCone_%d" % i, tx + rx * S, ty + ry * S, yaw=yaw, scale=sc, dz=-85.0)
        for i, (rx, ry, yaw, sc) in enumerate(((-400.0, -700.0, 100.0, 0.7), (500.0, 2700.0, 190.0, 0.6))):
            self.actor(B8, "Church_NaveRubble_%d" % i, nx + rx * S, ny + ry * S, yaw=yaw, scale=sc, dz=-30.0)
        # the tower shaft (5.8 m square inside, pivot at its centre, walls 16-20 m) is open to the sky: two debris beds
        # wedged at ~45% height, fitted to the inner faces minus 30 cm, crossed 90 degrees so the corners fill and
        # the crown mounds (B8 native half extents 573 x 450 x 188, pivot 128 cm above its base)
        inner = 289.0 - 30.0
        for i, yaw in enumerate((0.0, 90.0)):
            self.actor(B8, "Church_TowerShaftFill_%d" % i, tx, ty, yaw=yaw,
                       scale=[inner / 573.0, inner / 450.0, 1.6 - 0.4 * i], z=self.gz(tx, ty) + 900.0 - 40.0 * i,
                       collision=False, nav=False)
        for i, (path, rx, ry, yaw) in enumerate(((MASONRY, 650.0, -1600.0, 0.0), (HEAP_CHUNK, -650.0, 500.0, 50.0),
                                                 (MASONRY, 700.0, 1300.0, 100.0))):
            self.actor(path, "Church_NaveCover_%d" % i, nx + rx * S, ny + ry * S, yaw=yaw)
        # rubble banked against ~60% of the long wall bases, outside and in (breaks the clean battlement line)
        hx = 1080.0 * S
        for i, (side, ry, out) in enumerate(((-1, -1500.0, 1), (-1, 282.0, -1), (-1, 1700.0, 1), (-1, 2700.0, 1),
                                             (1, -1100.0, 1), (1, 600.0, 1), (1, 1318.0, -1), (1, 2600.0, 1))):
            x = nx + side * ((hx + 170.0) if out > 0 else (hx - 230.0))
            self.actor(HEAPS[i % 3], "Church_WallHeap_%d" % i, x, ny + ry * S,
                       yaw=rnd.uniform(-10, 10) if out < 0 else rnd.uniform(-20, 20),
                       scale=0.55 if out < 0 else 0.85, dz=-25.0, folder="Church")

    # ---------------------------------------------------------------------------------------------- graveyard
    def gates(self):
        x0, x1, y0, y1 = G.WALL
        tx, ty = G.TOWER_AT
        walk_x = G.NAVE_AT[0] - 1080.0 * S - 260.0
        # side: (p0, p1, gate centre along the side as a world coordinate)
        return walk_x, {
            "N": ((x1, y0), (x1, y1), ty),          # north wall (street), gate at the tower door
            "S": ((x0, y0), (x0, y1), -9180.0),     # south wall, gate on the cross walk
            "W": ((x0, y0), (x1, y0), walk_x),      # west wall, gate on the long walk
            "E": ((x0, y1), (x1, y1), walk_x),      # east wall
        }

    def graveyard(self):
        rnd = random.Random(41)
        walk_x, sides = self.gates()
        GATE, POST = 330.0, 80.0
        n_wall = n_post = 0
        for key, (p0, p1, gate_at) in sides.items():
            yaw = math.degrees(math.atan2(p1[1] - p0[1], p1[0] - p0[0]))
            ln = math.dist(p0, p1)
            along_x = abs(p1[0] - p0[0]) > abs(p1[1] - p0[1])
            c = (gate_at - p0[0]) if along_x else (gate_at - p0[1])
            a, b = c - GATE / 2.0 - POST / 2.0, c + GATE / 2.0 + POST / 2.0
            for s0, s1 in ((0.0, a), (b, ln)):
                n = max(1, int(round((s1 - s0) / 400.0)))
                seg = (s1 - s0) / n
                for k in range(n):
                    t = (s0 + (k + 0.5) * seg) / ln
                    x, y = p0[0] + (p1[0] - p0[0]) * t, p0[1] + (p1[1] - p0[1]) * t
                    broken = rnd.random() < 0.25
                    self.actor(CH + ("SM_Church_GraveWall_B" if broken else "SM_Church_GraveWall_A"),
                               "GY_Wall_%s_%02d" % (key, n_wall), x, y, yaw=yaw, mesh=True,
                               scale=[seg / 400.0, 1.0, 1.0], folder="Church/Graveyard", seat="base")
                    n_wall += 1
            for s in (a, b):
                t = s / ln
                x, y = p0[0] + (p1[0] - p0[0]) * t, p0[1] + (p1[1] - p0[1]) * t
                self.actor(CH + "SM_Church_GatePost", "GY_GatePost_%s_%d" % (key, n_post), x, y, yaw=yaw, mesh=True,
                           folder="Church/Graveyard", seat="base")
                n_post += 1
        x0, x1, y0, y1 = G.WALL
        for k, (x, y) in enumerate(((x0, y0), (x1, y0), (x0, y1), (x1, y1))):
            self.actor(CH + "SM_Church_GatePost", "GY_CornerPost_%d" % k, x, y, mesh=True, folder="Church/Graveyard",
                       seat="base")
        trees = ((13150.0, -12450.0), (12700.0, -10500.0), (13550.0, -7850.0), (12850.0, -6300.0),
                 (16250.0, -12850.0), (12700.0, -8400.0), (13400.0, -10900.0))
        placed_t = []
        for k, (x, y) in enumerate(trees):
            x, y = self.tree_spot(x, y, placed_t, walls=G.WALL)
            placed_t.append((x, y))
            self.actor(DEAD_TREE, "GY_DeadTree_%d" % k, x, y, yaw=rnd.uniform(0, 360), folder="Church/Graveyard")
        trees = placed_t
        stones = [CH + "SM_Church_Gravestone_%s" % c for c in "ABCD"]
        n = 0
        # rows 2.55 m apart, graves 1.2 m apart in a row (80% taken), grey-ochre and weathered (custom data tint),
        # 20% leaning, 10% toppled flat; the shell craters (G.GY_CRATERS) blew holes in the rows
        xs = [x0 + 260.0 + 255.0 * i for i in range(6)]
        for x in xs:
            y = y0 + 520.0
            while y < y1 - 220.0:
                px, py = x + rnd.uniform(-30, 30), y + rnd.uniform(-25, 25)
                keep_free = abs(py - (-9180.0)) < 280.0 or any(math.hypot(px - tx_, py - ty_) < 280 for tx_, ty_ in trees)
                crater = min(math.hypot(px - cx_, py - cy_) / cr for cx_, cy_, cr in G.GY_CRATERS)
                if crater < 0.85:
                    keep_free = True
                if rnd.random() < 0.7 and not keep_free and px < walk_x - 230.0:
                    r = rnd.random()
                    kind = 0 if r < 0.42 else 1 if r < 0.66 else 2 if r < 0.86 else 3
                    q = rnd.random()
                    if crater < 1.6:
                        q = min(q, rnd.random() * 0.45)      # near a crater: mostly knocked over
                    flat = q < 0.10
                    lean = (rnd.choice((-1, 1)) * rnd.uniform(8, 18)) if q < 0.30 else rnd.uniform(-2, 2)
                    self.actor(stones[kind], "GY_Stone_%03d" % n, px, py,
                               yaw=rnd.uniform(-8, 8) + (rnd.uniform(-40, 40) if flat else 0.0), mesh=True,
                               pitch=-82.0 if flat else 0.0, roll=0.0 if flat else lean, collision=False, nav=False,
                               folder="Church/Graveyard/Stones", seat="base", cpd=STONE_CPD, mat=STONE_MAT)
                    n += 1
                y += 120.0
        # a row of tall crosses and slabs along the west wall (the family plots)
        for k in range(6):
            x, y = x0 + 330.0 + 270.0 * k, y0 + 260.0
            self.actor(stones[3 if k % 2 == 0 else 2], "GY_WallGrave_%d" % k, x, y, yaw=rnd.uniform(-3, 3), mesh=True,
                       roll=rnd.uniform(-4, 4), collision=False, nav=False, folder="Church/Graveyard/Stones",
                       seat="base", cpd=STONE_CPD, mat=STONE_MAT)
        for k, (cx_, cy_, cr) in enumerate(G.GY_CRATERS):
            self.decal(self.rng.choice(CRATER), cx_, cy_, cr * 1.15, kind="r5church", sort=4)
            self.rubble(9, cx_, cy_, self.rng.uniform(0, 360), cr / 200.0 * 1.2, "r5church", g=0.55, a=0.95)
            self.rubble(self.rng.choice([1, 15]), cx_ + cr, cy_, self.rng.uniform(0, 360), 0.6, "r5church")
        self.log.append("graveyard: wall pieces %d, posts %d, stones %d" % (n_wall, n_post + 4, n))

    def church_decals(self):
        nx, ny = G.NAVE_AT
        tx, ty = G.TOWER_AT
        # the roofless nave floor: burnt roof timbers, soot, torn-up paving and plaster between the pier rows
        rnd = random.Random(23)
        for k in range(16):
            x = nx + rnd.uniform(-820.0, 820.0)
            y = ny + rnd.uniform(-1700.0, 2500.0)
            cell = (8, 9, 12, 9, 8, 5, 12, 2)[k % 8]
            self.rubble(cell, x, y, rnd.choice((0.0, 90.0)) + rnd.uniform(-25, 25), rnd.uniform(0.9, 1.5), "r5church",
                        g=0.6 if cell in (8, 9) else None, a=0.95)
        hx, hy0, hy1 = 1080.0 * S, -2168.0, 3063.0
        # rubble spilled from the walls: fans along the north (street) side and round the apse and tower
        for k in range(14):
            y = ny + hy0 + (hy1 - hy0) * (k + 0.5) / 14
            side = 1 if k % 2 == 0 else -1
            x = nx + side * (hx + self.rng.uniform(90, 220))
            self.rubble(self.rng.choice([0, 1, 14, 7]), x, y, (90.0 if side > 0 else 270.0) + self.rng.uniform(-25, 25),
                        self.rng.uniform(0.7, 1.0), "r5church")
        for k in range(6):
            a = math.radians(-60 + 24 * k)
            self.rubble(self.rng.choice([0, 14, 9]), nx + math.cos(a) * 900 * S, ny + hy1 + math.sin(a) * 250 + 120,
                        self.rng.uniform(0, 360), self.rng.uniform(0.7, 1.0), "r5church")
        for k in range(5):
            self.rubble(self.rng.choice([1, 14, 0]), tx + self.rng.uniform(-900, 700) * S,
                        ty + self.rng.uniform(-1200, -700) * S, self.rng.uniform(0, 360), self.rng.uniform(0.8, 1.1),
                        "r5church")
        # trodden earth on the walks + footprints at the gates
        walk_x, sides = self.gates()
        for pts, half in G.church_paths():
            (ax, ay), (bx, by) = pts
            L = math.hypot(bx - ax, by - ay)
            for t in np.arange(250.0, L - 100.0, 520.0):
                x, y = ax + (bx - ax) * t / L, ay + (by - ay) * t / L
                self.decal(self.rng.choice(DIRT), x, y, half * 1.4, kind="r5church", sort=1)
        for key, (p0, p1, at) in sides.items():
            along_x = abs(p1[0] - p0[0]) > abs(p1[1] - p0[1])
            x, y = (at, p0[1]) if along_x else (p0[0], at)
            self.decal(self.rng.choice(PRINTS), x, y, 260.0, kind="r5church", sort=2)

    # ---------------------------------------------------------------------------------------------- hill
    def hill(self, craters):
        """dressing on the rubble hill: crater scorch + ejecta, brick/beam rubble half buried in the flanks (it is
        a Truemmerberg), dead trees, a worn foot trail (decals, one switchback) up to a sandbag post on the crest."""
        cx, cy = G.HILL_CREST
        dx, dy = G.HILL_DIR
        rnd = random.Random(77)
        def hill_h(x, y):
            return self.gz(x, y) - self.base(x, y)
        for k, (px, py, rad) in enumerate(craters):
            self.rubble(9, px, py, self.rng.uniform(0, 360), rad / 200.0 * 1.25, "r5hill", g=0.5, a=0.95)
            for e in range(3):          # ejecta thrown downslope / outwards
                a = self.rng.uniform(0, 2 * math.pi)
                self.rubble(self.rng.choice([15, 1, 0]), px + math.cos(a) * rad * 1.35, py + math.sin(a) * rad * 1.35,
                            math.degrees(a) + 90.0, rad / 200.0 * 0.7, "r5hill")
        # rubble pieces: 18 heaps / masonry / chunks / small debris beds, sunk 20-45 cm into the slope
        pieces = [HEAPS[0], MASONRY, HEAP_CHUNK]        # brick only: debris beds / concrete heaps read as pale plates
        placed = []
        tries = 0
        while len(placed) < 9 and tries < 2000:
            tries += 1
            u = rnd.uniform(-1500.0, 3800.0)
            v = rnd.uniform(-1900.0, 1900.0)
            x, y = cx + u * dx - v * dy, cy + u * dy + v * dx
            if hill_h(x, y) < 70.0 or any(math.hypot(x - qx, y - qy) < qr + 250.0 for qx, qy, qr in craters):
                continue
            if max(abs(v) for v in self.slope_tilt(x, y, 0.0, 250.0)) > 15.0:
                continue                         # heaps on gentle ground only: on the scarp their rims cut the slope
            if any(math.hypot(x - a, y - b) < 900.0 for a, b in placed):
                continue
            path = HEAPS[0]              # fewer, bigger brick heaps: single blocks read as litter (critique r5-3)
            sc0 = rnd.uniform(0.9, 1.2)
            # the heap's thin base apron (~3.8 m radius) lifts out as crescents where the ground falls away from its
            # plane (convex crest, scarp lip): keep spots where the ground stays within 20 cm of it (critique f5)
            g0 = self.gz(x, y)
            gx_ = (self.gz(x + 250.0, y) - self.gz(x - 250.0, y)) / 500.0
            gy_ = (self.gz(x, y + 250.0) - self.gz(x, y - 250.0)) / 500.0
            sc = None
            for f in (1.0, 0.85, 0.7, 0.6):         # a smaller heap where a big apron would lift out
                rim = 380.0 * sc0 * f
                if min(self.gz(x + rim * math.cos(a), y + rim * math.sin(a))
                       - (g0 + gx_ * rim * math.cos(a) + gy_ * rim * math.sin(a))
                       for a in [i * math.pi / 8.0 for i in range(16)]) >= -35.0:   # sunk 45-55 cm
                    sc = sc0 * f
                    break
            if sc is None:
                continue
            yaw = rnd.uniform(0, 360)
            pitch, roll = self.slope_tilt(x, y, yaw, 250.0)     # lie with the slope, not level on it
            self.actor(path, "Hill_Rubble_%02d" % len(placed), x, y, yaw=yaw, scale=sc, pitch=pitch, roll=roll,
                       dz=-rnd.uniform(45.0, 55.0), folder="Hill", cpd=[0.5, 0.44, 0.38, 0.9])   # earth-dark, not pale
            placed.append((x, y))
        # exposed masonry in the scarp face: three blocks half buried, tilted with the slope (the hill is rubble)
        for k, (u, v) in enumerate(((-900.0, -700.0), (-1050.0, 350.0), (-750.0, 1150.0))):
            x, y = cx + u * dx - v * dy, cy + u * dy + v * dx
            self.actor(MASONRY, "Hill_ScarpMasonry_%d" % k, x, y, yaw=math.degrees(math.atan2(dy, dx)) + rnd.uniform(-25, 25),
                       pitch=rnd.uniform(14, 22), scale=rnd.uniform(0.75, 0.95), dz=-75.0, folder="Hill",
                       cpd=[0.5, 0.44, 0.38, 0.9])     # earth-stained strata, not pale crates (critique f5)
            placed.append((x, y))
        trees = []
        for (u, v) in ((300.0, 900.0), (1500.0, -1100.0), (2600.0, 600.0), (-400.0, -800.0), (3300.0, -400.0)):
            x, y = cx + u * dx - v * dy, cy + u * dy + v * dx
            if any(math.hypot(x - a, y - b) < 400.0 for a, b in placed):
                x += 450.0
            for qx, qy, qr in craters:          # off the crater lips (>= 3 m past the rim)
                d = math.hypot(x - qx, y - qy)
                if d < qr * 1.2 + 300.0:
                    f = (qr * 1.2 + 300.0) / max(d, 1.0)
                    x, y = qx + (x - qx) * f, qy + (y - qy) * f
            for _ in range(3):                  # tree clearance and crater lips can fight: settle both
                x, y = self.tree_spot(x, y, trees)
                for qx, qy, qr in craters:
                    d = math.hypot(x - qx, y - qy)
                    if d < qr * 1.2 + 300.0:
                        f = (qr * 1.2 + 300.0) / max(d, 1.0)
                        x, y = qx + (x - qx) * f, qy + (y - qy) * f
            self.actor(DEAD_TREE, "Hill_DeadTree_%d" % len(trees), x, y, yaw=rnd.uniform(0, 360), folder="Hill")
            trees.append((x, y))
        # foot trail from the back road up the tail with one switchback, to a sandbag post on the crest
        best = max(((hill_h(cx + a, cy + b), cx + a, cy + b) for a in range(-1200, 1201, 100)
                    for b in range(-1200, 1201, 100)
                    if all(math.hypot(cx + a - qx, cy + b - qy) > qr * 1.3 + 150 for qx, qy, qr in craters)))
        pts = [(cx + 3600.0 * dx + 900.0 * dy, cy + 3600.0 * dy - 900.0 * dx),
               (cx + 2300.0 * dx + 1200.0 * dy, cy + 2300.0 * dy - 1200.0 * dx),
               (cx + 1700.0 * dx - 300.0 * dy, cy + 1700.0 * dy + 300.0 * dx),
               (cx + 700.0 * dx + 400.0 * dy, cy + 700.0 * dy - 400.0 * dx),
               (best[1] + 250.0 * dx, best[2] + 250.0 * dy)]
        dense, L = self.resample(self.chaikin(pts, 3), 180.0)
        for k, (x, y) in enumerate(dense[:-1]):
            nx_, ny_ = dense[k + 1]
            hd = math.degrees(math.atan2(ny_ - y, nx_ - x))
            self.decal(self.rng.choice(DIRT), x + self.rng.uniform(-25, 25), y + self.rng.uniform(-25, 25),
                       self.rng.uniform(120, 150), yaw=hd + 90.0 + self.rng.uniform(-12, 12), kind="r5hill", sort=1)
            if k % 4 == 2:
                self.decal(self.rng.choice(PRINTS), x, y, 110.0, yaw=hd + 90.0, kind="r5hill", sort=2)
        self.actor(SANDBAGS, "Hill_SandbagPost", best[1], best[2],
                   yaw=math.degrees(math.atan2(dy, dx)) + 90.0, folder="Hill")
        self.trail = [list(map(float, p)) for p in dense]

    def slope_tilt(self, x, y, yaw, r):
        """pitch / roll (UE degrees) that lay an actor's up axis along the ground normal (gradient over +-r cm).
        UE: +pitch raises the nose (+X), +roll lowers the right side (+Y)."""
        gx = (self.gz(x + r, y) - self.gz(x - r, y)) / (2.0 * r)
        gy = (self.gz(x, y + r) - self.gz(x, y - r)) / (2.0 * r)
        c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        gf = gx * c + gy * s_
        gr = -gx * s_ + gy * c
        return math.degrees(math.atan(gf)), -math.degrees(math.atan(gr))

    def tree_spot(self, x, y, own, walls=None):
        """push a dead tree >= 6 m clear of standing trees (dump) and of the trees placed here; inside a wall box keep
        it >= 4 m off the walls (branches over the coping)."""
        others = [((a + b) / 2.0, (c + d) / 2.0) for lab, a, b, c, d in self.obst if "Tree" in lab] + list(own)
        for _ in range(12):
            near = [(ox, oy) for ox, oy in others if math.hypot(x - ox, y - oy) < 1000.0]
            if not near:
                break
            ox, oy = near[0]
            d = max(math.hypot(x - ox, y - oy), 1.0)
            x, y = ox + (x - ox) / d * 1020.0, oy + (y - oy) / d * 1020.0
        if walls:
            x0, x1, y0, y1 = walls
            x, y = min(max(x, x0 + 560.0), x1 - 560.0), min(max(y, y0 + 560.0), y1 - 560.0)
        return x, y

    def base(self, x, y):
        if getattr(self, "Z0", None) is None:
            return 0.0
        keep = self.Z
        self.Z = self.Z0
        try:
            return self.gz(x, y)
        finally:
            self.Z = keep

    def base_z(self, x, y):
        return 0.0

    # ---------------------------------------------------------------------------------------------- lanes
    @staticmethod
    def chaikin(pts, it=3):
        p = [tuple(q) for q in pts]
        for _ in range(it):
            out = [p[0]]
            for a, b in zip(p[:-1], p[1:]):
                out.append((0.75 * a[0] + 0.25 * b[0], 0.75 * a[1] + 0.25 * b[1]))
                out.append((0.25 * a[0] + 0.75 * b[0], 0.25 * a[1] + 0.75 * b[1]))
            out.append(p[-1])
            p = out
        return p

    @staticmethod
    def resample(pts, step):
        pts = np.asarray(pts, float)
        seg = np.hypot(*(pts[1:] - pts[:-1]).T)
        s = np.concatenate([[0.0], np.cumsum(seg)])
        n = max(2, int(round(s[-1] / step)) + 1)
        t = np.linspace(0.0, s[-1], n)
        return np.c_[np.interp(t, s, pts[:, 0]), np.interp(t, s, pts[:, 1])], s[-1]

    def trim_main(self, pts, half):
        """drop the stretch inside the main road (centre +- 8 m minus a 40 cm overlap onto its gutter)."""
        keep = [p for p in pts if self.dline(p, self.main) > MAIN_HALF - 40.0]
        return keep

    MAIN_EDGE = 720.0       # the main road's cobble paint fades out 7-8 m off its centre (50% at ~7.2 m)

    def _joins(self):
        """per lane end: ("road", key) when it meets a painted road (main, branch) or the freight-line embankment
        (rail), ("lane", parent) when it meets another lane's design polyline (within 3 m), else None.
        Parents are drawn above their branches (higher GroundOffset)."""
        polys = {n: np.asarray(p, float) for n, k, p in G.LANES}
        out = {}
        for name, kind, pts in G.LANES:
            ends = []
            for e in (pts[0], pts[-1]):
                hit = None
                for key in ("main", "branch", "rail"):
                    if self.dline(e, self.roads[key][0]) < 2500.0:
                        hit = ("road", key)
                        break
                if hit is None:
                    for other, op in polys.items():
                        if other != name and self.dline(e, op) < 300.0:
                            hit = ("lane", other)
                ends.append(hit)
            out[name] = ends
        return out

    @staticmethod
    def _tangent(dense, at_end):
        a, b = (dense[-4], dense[-1]) if at_end else (dense[3], dense[0])
        v = np.asarray(b, float) - np.asarray(a, float)
        return v / (np.linalg.norm(v) + 1e-9)

    def _seg_dir(self, pts, p):
        """unit direction of the polyline segment nearest to p."""
        pts = np.asarray(pts, float)
        best, bd = None, 1e18
        for a, b in zip(pts[:-1], pts[1:]):
            ab = b - a
            t = np.clip(np.dot(np.asarray(p) - a, ab) / (np.dot(ab, ab) + 1e-9), 0, 1)
            d = np.linalg.norm(a + t * ab - p)
            if d < bd:
                bd, best = d, ab / (np.linalg.norm(ab) + 1e-9)
        return best

    def _fit_end(self, dense, at_end, target, half):
        """cut the end back out of the target, then extend it along its tangent in 5 cm steps until it reaches the
        join distance: main road -> its far corner exactly on the cobble edge; parent lane -> the parent's centreline."""
        kind, line = target
        dense = list(map(tuple, dense))
        if kind == "road":
            ref, edge = self.roads[line]
            clear = edge + half + 100.0
        else:
            clear = G.WIDTH[[k for n, k, p in G.LANES if n == line][0]] / 2.0 + half + 100.0
            ref = line_pts[line]
        while len(dense) > 6 and self.dline(dense[-1] if at_end else dense[0], ref) < clear:
            dense = dense[:-1] if at_end else dense[1:]
        t = self._tangent(dense, at_end)
        p = np.asarray(dense[-1] if at_end else dense[0], float)
        if kind == "road":
            cos_t = abs(float(np.dot(t, self._seg_dir(ref, p))))
            stop = edge - half * cos_t
        else:
            stop = 0.0
        ext = []
        prev = self.dline(tuple(p), ref)
        for _ in range(4000):
            q = p + t * 5.0
            d = self.dline(tuple(q), ref)
            if d <= stop or d > prev + 1.0:     # reached, or moving away (never closer)
                break
            p, prev = q, d
            if len(ext) == 0 or np.linalg.norm(p - ext[-1]) >= 100.0:
                ext.append(p.copy())
        ext.append(p.copy())
        ext = [tuple(e) for e in ext]
        return (dense + ext) if at_end else (ext[::-1] + dense), round(prev - stop)

    def lanes_build(self):
        global line_pts
        report = []
        joins = self._joins()
        line_pts = {}
        smooth = {}
        for name, kind, pts in G.LANES:
            sm = self.chaikin(pts, 4)
            smooth[name], _ = self.resample(sm, 100.0)
            line_pts[name] = np.asarray(smooth[name], float)
        # draw order: parents above branches
        depth = {n: 0 for n, k, p in G.LANES}
        for _ in range(4):
            for name, ends in joins.items():
                for e in ends:
                    if e and e[0] == "lane":
                        depth[e[1]] = max(depth[e[1]], depth[name] + 1)
        for name, kind, pts in G.LANES:
            half = G.WIDTH[kind] / 2.0
            dense = list(map(tuple, smooth[name]))
            js = joins[name]
            if js[0] is None and js[1] is None:
                dense = self.trim_main(dense, half)
            if len(dense) < 2:
                continue
            fit = []
            for at_end, j in ((False, js[0]), (True, js[1])):
                if j is not None:
                    dense, miss = self._fit_end(dense, at_end, j, half)
                    fit.append((("end" if at_end else "start"), j[0], j[1], miss))
            if kind != "path":      # free ends only: stop short of embankments (drop ends that climb > 1.2 m)
                zs = [self.gz(x, y) for x, y in dense]
                zm = float(np.median(zs))
                while js[1] is None and len(dense) > 2 and self.gz(*dense[-1]) - zm > 120.0:
                    dense = dense[:-1]
                while js[0] is None and len(dense) > 2 and self.gz(*dense[0]) - zm > 120.0:
                    dense = dense[1:]
            # rail ends stop at the embankment foot: drop end points that climb > 25 cm over the last 15 m
            for at_end, j in ((False, js[0]), (True, js[1])):
                if j == ("road", "rail"):
                    while len(dense) > 20:
                        e, r = (dense[-1], dense[-16]) if at_end else (dense[0], dense[15])
                        if self.gz(*e) - self.gz(*r) <= 25.0:
                            break
                        dense = dense[:-1] if at_end else dense[1:]
            # an at-grade quay rail (no embankment): the track crosses it and runs on to 3 m short of the quay drop
            for at_end, j in ((False, js[0]), (True, js[1])):
                if j != ("road", "rail"):
                    continue
                e = np.asarray(dense[-1] if at_end else dense[0], float)
                t = self._tangent(dense, at_end)
                ze = self.gz(*e)
                if max(self.gz(*(e + t * d)) for d in range(100, 1600, 100)) - ze > 40.0:
                    continue                                # an embankment: stays at its foot (path fan in decals)
                rail = self.roads["rail"][0]
                if True:
                    # at grade: a level crossing where it clears the canal; else the quay toe run below. Run over the track to 4.5 m past its centre when the far
                    # side stays level; otherwise stop at the near ballast shoulder (3.2 m off the centre)
                    ext, near, crossed = [], [], False
                    prev = self.dline(tuple(e), rail)
                    for k in range(1, 60):
                        q = e + t * 100.0 * k
                        d = self.dline(tuple(q), rail)
                        if abs(self.gz(*q) - ze) > 40.0 or self.dline(tuple(q), self.canal) < self.lay["canal"]["half_cm"] + 250.0:
                            break
                        if any(math.hypot(max(ox0 - q[0], 0.0, q[0] - ox1), max(oy0 - q[1], 0.0, q[1] - oy1)) < 0.0
                               for lab, ox0, ox1, oy0, oy1 in self.obst if "Pole" not in lab):
                            break                   # a wreck / heap on the track: the crossing stops short
                        if d > prev:
                            crossed = True
                        prev = d
                        ext.append(tuple(q))
                        if not crossed and d >= 320.0 + half * 0.3:
                            near.append(tuple(q))
                        if crossed and d >= 200.0:
                            break                   # just past the far sleeper ends: a level crossing
                    if crossed and prev >= 200.0:
                        dense = (list(dense) + ext) if at_end else (ext[::-1] + list(dense))
                        fit.append(("end" if at_end else "start", "crossing", "rail", len(ext)))
                        continue
                    if self.dline(tuple(e), self.canal) > self.lay["canal"]["half_cm"] + 2500.0:
                        dense = (list(dense) + near) if at_end else (near[::-1] + list(dense))
                        fit.append(("end" if at_end else "start", "ballast", "rail", len(near)))
                        continue
                ext, toe = [], False
                for k in range(1, 60):
                    q = e + t * 100.0 * k
                    if self.dline(tuple(q), rail) < 400.0:
                        toe = True                          # the quay rail runs ~2 m off the water: no crossing,
                        break                               # the lane runs on to its ballast toe (critique f5)
                    if self.gz(*q) < ze - 40.0 or self.dline(tuple(q), self.canal) < self.lay["canal"]["half_cm"] + 250.0:
                        break
                    ext.append(tuple(q))
                if not toe:
                    ext = ext[:-5]                          # 5 m short of the quay coping (no lit end face)
                dense = (list(dense) + ext) if at_end else (ext[::-1] + list(dense))
                fit.append(("end" if at_end else "start", "quay", "rail", len(ext)))
            dense, _ = self.resample(dense, 100.0)
            # trenches / ditches the lane crosses (ground > 45 cm below the running median): the road is cut there
            zs = np.array([self.gz(x, y) for x, y in dense])
            med = np.array([np.median(zs[max(0, i - 12):i + 13]) for i in range(len(zs))])
            cut = zs < med - 45.0
            cut = np.convolve(cut.astype(float), np.ones(5), "same") > 0       # +-2 m margin
            pieces, cur = [], []
            for i, pt in enumerate(dense):
                if cut[i]:
                    if cur:
                        pieces.append(cur)
                    cur = []
                else:
                    cur.append(pt)
            if cur:
                pieces.append(cur)
            pieces = [q for q in pieces if len(q) >= 10]
            for pi, piece in enumerate(pieces):
                self._lane_piece(name if len(pieces) == 1 else "%s_%s" % (name, "abc"[pi]), kind, half,
                                 np.asarray(piece, float), depth[name], fit, report, len(pieces) > 1)
        return report

    def _lane_piece(self, name, kind, half, dense, depth, fit, report, split):
        if True:
            # clearance against standing obstacles
            hits = {}
            for (x, y) in dense[::3]:
                for lab, ox0, ox1, oy0, oy1 in self.obst:
                    dx = max(ox0 - x, 0.0, x - ox1)
                    dy = max(oy0 - y, 0.0, y - oy1)
                    d = math.hypot(dx, dy)
                    if d < half + 60.0:
                        hits[lab] = min(hits.get(lab, 1e9), d)
            zs = [self.gz(x, y) for x, y in dense]
            grade = max(abs(zs[i + 1] - zs[i]) / 100.0 for i in range(len(zs) - 1)) if len(zs) > 1 else 0.0
            ctrl, L = self.resample(dense, 1400.0 if kind != "path" else 700.0)
            self.push += [{"label": k, "lane": name, "clear": half + 90.0} for k, v in hits.items()
                          if not k.startswith("BKU_Ruin_") and not any(t in k for t in NO_PUSH)]
            self.lanes.append({"name": name, "kind": kind, "bp": LANE_BP[kind], "width": G.WIDTH[kind],
                               "points": [[round(float(x), 1), round(float(y), 1)] for x, y in ctrl],
                               "offset": 20.0 + 3.0 * depth, "joins": fit})
            report.append({"lane": name, "len_m": round(L / 100.0), "ctrl": len(ctrl), "joins": fit, "split": split,
                           "max_grade_pct": round(grade * 100.0, 1), "obstacles": {k: round(v) for k, v in hits.items()}})

    def lane_decals(self):
        """verges: rubble spills; setts: one shell hole (crater + soot + brick spill) per ~60 m, no pale torn-setts or
        manhole stickers (they read as washed-out polygons, r5 critique 2); tracks: tyre prints. Junctions: a mud
        spill across the mouth breaks the parent's kerb line, and a track carries mud 3-4 m onto the setts / road."""
        for ln in self.lanes:
            pts = np.asarray(ln["points"], float)
            dense, L = self.resample(pts, 100.0)
            half = ln["width"] / 2.0
            n = len(dense)
            next_hole = self.rng.randint(15, 35)
            for k in range(9, n - 9, 7):
                x, y = dense[k]
                nxt = dense[min(k + 1, n - 1)]
                hd = math.degrees(math.atan2(nxt[1] - y, nxt[0] - x))
                r = self.rng.random()
                if ln["kind"] == "sett" and k >= next_hole:
                    ox, oy = self.rng.uniform(-0.3, 0.3) * half, self.rng.uniform(-0.3, 0.3) * half
                    self.decal(self.rng.choice(CRATER), x + ox, y + oy, 130.0, kind="r5lane", sort=4)
                    self.rubble(9, x + ox, y + oy, self.rng.uniform(0, 360), 1.5, "r5lane", g=0.4, a=0.95)
                    self.rubble(0, x + ox + self.rng.uniform(-120, 120), y + oy + self.rng.uniform(-120, 120),
                                self.rng.uniform(0, 360), 0.8, "r5lane")
                    next_hole = k + self.rng.randint(50, 75)
                elif r < 0.40:
                    side = self.rng.choice((-1, 1))
                    off = half + self.rng.uniform(-40, 180)
                    px = x - math.sin(math.radians(hd)) * off * side
                    py = y + math.cos(math.radians(hd)) * off * side
                    self.rubble(self.rng.choice([0, 1, 9]), px, py,
                                hd + 90 * side + self.rng.uniform(-30, 30), self.rng.uniform(0.5, 0.9), "r5lane")
                elif r < 0.55 and ln["kind"] != "sett":
                    self.decal(self.rng.choice(TRACKS), x, y, half * 0.9, yaw=hd + 90.0, kind="r5lane", sort=2)
            # junction mouths
            quay_ends = {j[0] for j in ln.get("joins", []) if j[1] in ("quay", "ballast", "crossing")}
            crossing_ends = {j[0] for j in ln.get("joins", []) if j[1] == "crossing"}
            for at in quay_ends:                  # worn dirt fan / apron beyond a quay or level-crossing end
                e = dense[-1] if at == "end" else dense[0]
                q = dense[-6] if at == "end" else dense[5]
                t = (e - q) / (np.linalg.norm(e - q) + 1e-9)
                hd = math.degrees(math.atan2(t[1], t[0]))
                # a crossing's fan lies past the far sleepers (on the rails it would read as mud on the steel)
                for d, f in (((60.0, 0.95), (240.0, 0.7)) if at in crossing_ends
                             else ((-150.0, 1.0), (-20.0, 0.8), (70.0, 0.9))):     # +70: over the cut end
                    m = e + t * d
                    self.decal(self.rng.choice(DIRT), m[0], m[1], half * f, yaw=hd + 90.0 + self.rng.uniform(-12, 12),
                               kind="r5lane", sort=5)
            # free ends (trench splits, map edge): a mud / rubble fan so the ribbon does not end in a square cut
            others = [np.asarray(o["points"], float) for o in self.lanes if o is not ln]
            for at in ("start", "end"):
                e = dense[-1] if at == "end" else dense[0]
                q = dense[-6] if at == "end" else dense[5]
                near_road = any(self.dline(tuple(e), self.roads[k][0]) < self.roads[k][1] + half + 300.0
                                for k in ("main", "branch", "rail"))
                near_lane = any(self.dline(tuple(e), o) < 700.0 for o in others)
                if near_road or near_lane:
                    continue
                t = (e - q) / (np.linalg.norm(e - q) + 1e-9)
                hd = math.degrees(math.atan2(t[1], t[0]))
                for d, f in ((-100.0, 0.95), (120.0, 0.8), (320.0, 0.6)):
                    m = e + t * d + np.array([-t[1], t[0]]) * self.rng.uniform(-50, 50)
                    self.decal(self.rng.choice(DIRT), m[0], m[1], half * f, yaw=hd + 90.0 + self.rng.uniform(-15, 15),
                               kind="r5lane", sort=5)
                self.rubble(self.rng.choice([0, 1]), e[0] + t[0] * 60, e[1] + t[1] * 60, hd + 90.0, 0.7, "r5lane")
            for at, jkind, target, _miss in ln.get("joins", []):
                if jkind == "quay" or at in quay_ends:
                    continue
                e = dense[-1] if at == "end" else dense[0]
                q = dense[-6] if at == "end" else dense[5]
                t = (e - q) / (np.linalg.norm(e - q) + 1e-9)          # pointing into the parent
                hd = math.degrees(math.atan2(t[1], t[0]))
                if jkind == "lane":
                    pw = G.WIDTH[[k_ for n_, k_, p_ in G.LANES if n_ == target][0]] / 2.0
                else:
                    pw = self.roads[target][1]
                    if target == "rail":       # a worn foot path fan climbing the embankment
                        for d in (150.0, 380.0, 620.0):
                            m = e + t * d + np.array([-t[1], t[0]]) * self.rng.uniform(-60, 60)
                            self.decal(self.rng.choice(DIRT), m[0], m[1], half * (0.9 - d / 1500.0), yaw=hd + 90.0,
                                       kind="r5lane", sort=2)
                        continue
                mouth = e - t * (pw if jkind == "lane" else 0.0)       # the parent's edge
                for f in (-0.6, 0.0, 0.6):
                    m = mouth + np.array([-t[1], t[0]]) * f * half
                    self.decal(self.rng.choice(DIRT), m[0], m[1], half * 0.75, yaw=hd + self.rng.uniform(-20, 20),
                               kind="r5lane", sort=5)
                if ln["kind"] != "sett":       # mud carried onto the stone
                    for d in (150.0, 300.0):
                        m = mouth + t * d
                        self.decal(self.rng.choice(TRACKS), m[0], m[1], half * 0.8, yaw=hd + 90.0, kind="r5lane", sort=5)

    # ---------------------------------------------------------------------------------------------- open ground fill
    def _open_ok(self, px, py, lanes):
        if self.dline((px, py), self.main) < 950.0 or self.dline((px, py), self.canal) < 1800.0:
            return False
        if any(self.dline((px, py), l) < 500.0 for l in lanes):
            return False
        x0, x1, y0, y1 = G.SITE
        if x0 - 300 < px < x1 + 300 and y0 - 300 < py < y1 + 300:
            return False
        if self.gz(px, py) - self.base(px, py) > 30.0:        # the hill has its own dressing
            return False
        return not any(ox0 - 100 < px < ox1 + 100 and oy0 - 100 < py < oy1 + 100 for _, ox0, ox1, oy0, oy1 in self.obst)

    def fill_open(self):
        """clustered spills instead of an even scatter: ~45% of the ruins throw a 6-12 m dark cluster (soot fan +
        brick spill + grit / charred timber) out of their pad; elsewhere bare ground stays bare (10-20 m gaps)."""
        b = self.lay["bounds"]
        lanes = [np.asarray(l["points"], float) for l in self.lanes]
        ruins = [e for e in self.dump if e["label"].startswith("BKU_Ruin_") and "be" in e
                 and b["xmin"] + 1500 < e["bo"][0] < b["xmax"] - 1500 and b["ymin"] + 1500 < e["bo"][1] < b["ymax"] - 1500
                 and max(e["be"][0], e["be"][1]) < 2500.0]
        added = clusters = 0
        centres = []
        for e in ruins:
            if self.rng.random() > 0.45:
                continue
            ox, oy = e["bo"][0], e["bo"][1]
            ex, ey = e["be"][0], e["be"][1]
            a = self.rng.uniform(0, 2 * math.pi)
            reach = max(ex, ey) + self.rng.uniform(250, 700)
            cx, cy = ox + math.cos(a) * reach, oy + math.sin(a) * reach
            if not self._open_ok(cx, cy, lanes) or any(math.hypot(cx - p, cy - q) < 1500.0 for p, q in centres):
                continue
            centres.append((cx, cy))
            hd = math.degrees(a)
            self.rubble(9, cx, cy, hd + self.rng.uniform(-20, 20), self.rng.uniform(1.6, 2.6), "r5fill", g=0.55, a=0.95)
            self.rubble(self.rng.choice([0, 1, 2]), cx - math.cos(a) * 180, cy - math.sin(a) * 180, hd + 90.0,
                        self.rng.uniform(0.9, 1.3), "r5fill")
            for _ in range(self.rng.randint(1, 3)):
                q = self.rng.uniform(0, 2 * math.pi)
                r = self.rng.uniform(200, 450)
                px, py = cx + math.cos(q) * r, cy + math.sin(q) * r
                if self._open_ok(px, py, lanes):
                    self.rubble(self.rng.choice([15, 8, 13, 4]), px, py, self.rng.uniform(0, 360),
                                self.rng.uniform(0.6, 1.1), "r5fill")
                    added += 1
            added += 2
            clusters += 1
        self.log.append("open-ground clusters %d (%d decals)" % (clusters, added))


def build(Z, data, craters, Z0=None):
    dump = json.load(open(G.OUT + "dump_pre.json"))
    lay = json.load(open(G.TERRAIN + "BKU_layout.json"))
    p = Placer(Z, dump, lay)
    p.Z0 = Z0
    p.church()
    p.graveyard()
    p.church_decals()
    p.hill(craters)
    lane_report = p.lanes_build()
    p.lane_decals()
    p.fill_open()
    data["actors"] = p.actors
    data["decals"] = p.decals
    data["lanes"] = p.lanes
    data["lane_report"] = lane_report
    data["push"] = p.push
    data["place_log"] = p.log
    return data
