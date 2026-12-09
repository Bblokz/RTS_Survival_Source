"""Heights, Berlin landscape layers and dressing for SK_Spreeinsel, the 1v1 Berlin skirmish map (owner pick A
"Spreeinsel", round 2 adds a church + Friedhof and a U-Bahn mine per side, 2026-12-08).

Design source: MapDesigner/Skirmish/Berlin/sk_berlin_A.layout.json (600 x 600 m, exact 180 degree rotation about the
centre). Writes Saved/SkirmishMaps/Spreeinsel/terrain/{SPI_height.raw, SPI_layer_<name>.raw, SPI_layout.json,
SPI_dress.json, preview*.png, check.txt}; spi_map_build.py builds the map from them in a throwaway editor.

    python Source/Tools/SkirmishMaps/spi_terrain_gen.py

Terrain: flat ruined city on MI_RTS_Landscape_Berlin. A 22 m canal (four centre lines: west canal, south arm, north
arm, east canal) in a 4.2 m deep channel with quay walls past the 44 deg nav slope. Every crossing is an earth dam flush
with the banks (decks and parapets are meshes on top), so crossings are plain landscape navmesh; the two footbridges
carry a tank blocker (infantry only).

Symmetry: every height, paint and noise field is made exactly 180 degree symmetric; the dressing is generated for the
south half (and one half of the centre pieces) and turned round (x, y) -> (-x, -y), yaw + 180. Every dressing group
draws from its own random.Random(seed), so a round's fix never re-rolls the rest of the map.
"""
import json
import math
import os
import random
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
from shapely.geometry import LineString, Point, Polygon, box
from shapely.ops import substring, unary_union
from shapely import affinity

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "MapDesigner"))
from mapdesigner.grid import Raster, Terrain  # noqa: E402
from mapdesigner.spec import Path as SpecPath, Spec, dist_to_polyline, polyline_cum  # noqa: E402

SPEC_FILE = os.path.join(ROOT, "MapDesigner", "Skirmish", "Berlin", "sk_berlin_A.layout.json")
OUT = os.path.join(ROOT, "Saved", "SkirmishMaps", "Spreeinsel", "terrain")
MAP_PATH = "/Game/RTS_Survival/Maps/Skirmish/SK_Spreeinsel"
FOOT_TABLE = os.path.join(ROOT, "Source", "Tools", "BerlinMap", "ruinkit", "footprint_table.json")

COMPONENTS = 13                         # 819 m: the 600 m play area plus 109 m of camera margin a side
QUADS = 63
QUAD_CM = 100.0
V = COMPONENTS * QUADS + 1              # 820 vertices a side (even: vertex i and V-1-i are point mirrors)
SIZE = COMPONENTS * QUADS * QUAD_CM     # 81 900 cm
SHAPE = (V, V)                          # work arrays: row = north..south, col = west..east

LAYERS = ["BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud"]
NAV_MAX_SLOPE_DEG = 44.0

CANAL_HALF = 1100.0                     # water 22 m
QUAY_FOOT = 960.0                       # the quay wall face runs from 11 m to 9.6 m off the axis
CANAL_BED_Z = -420.0
WATER_Z = -150.0
RELIEF_CM = 20.0
MARGIN_RISE = 380.0
BRIDGE_HALF = {"bridge_road": 800.0, "bridge_rail": 600.0, "bridge_foot": 210.0}

# the round-2 additions (MapDesigner gen_berlin_skirmish.variant_a): church + Friedhof, U-Bahn mine (south half)
CHURCH_SCALE = 0.65
YARD_ROAD_CLEAR = 650.0                 # r7: the Friedhof chamfer keeps 6.5 m from the flank road centre
YARD = (-14300.0, -9700.0, -18000.0, -11600.0)          # Friedhof wall box x0, x1, y0, y1
TOWER_AT = (-11100.0, -16500.0)                         # tower west, door north (kit convention: nave yaw 0 = +Y)
NAVE_AT = (TOWER_AT[0], TOWER_AT[1] + 3000.0 * CHURCH_SCALE)
GY_CRATERS = [(-13300.0, -16200.0, 300.0), (-12800.0, -13000.0, 260.0)]
MINE_C = (-20000.0, 20500.0)
MINE_FLOOR_R, MINE_WALL_R, MINE_DEPTH = 1050.0, 1500.0, 480.0
MINE_RAMP_BEARING = 20.0                                # the ramp climbs out toward the mine track (north-north-east)
MINE_RAMP_W = 1000.0
# r3: the tube sits in the NORTH-WEST wall so its mouth faces the RTS camera (it looked north into the wall from the
# south and read as a tin can); only its mouth shows, in a short cut in a rim-high block (headwall)
MINE_TUBE_BEARING = 315.0
MINE_TUBE_MOUTH, MINE_TUBE_HEAD = 1100.0, 1230.0       # tube mouth / cut headwall, distance from the pit centre

KIT = {
    "E1_CornerTower": (928.0, 1078.0, 147.0, -147.0), "E2_Courtyard": (1322.0, 930.0, 91.0, 0.0),
    "E4_StubRing_A": (475.0, 528.0, 0.0, 0.0), "E4_StubRing_B": (475.0, 528.0, 0.0, 0.0),
    "E5_Shell1St_A": (528.0, 630.0, 0.0, 0.0), "E5_Shell1St_B": (529.0, 628.0, 0.0, 0.0),
    "E6_HeapFin_A": (476.0, 530.0, 0.0, 0.0), "E6_HeapFin_B": (477.0, 530.0, 0.0, 0.0),
    "E7_HalfHouse_A": (331.0, 425.0, 0.0, 0.0), "E7_HalfHouse_B": (324.0, 425.0, 0.0, 0.0),
    "B5_CornerL": (422.0, 431.0, 0.0, 0.0),
}
B_DIMS = {"B1_Facade1St_A": (60.0, 450.0, 0.0, 0.0), "B1_Facade1St_B": (60.0, 450.0, 0.0, 0.0),
          "B2_Facade2St_A": (60.0, 600.0, 0.0, 0.0), "B2_Facade2St_B": (60.0, 600.0, 0.0, 0.0),
          "B3_Facade4St": (60.0, 600.0, 0.0, 0.0), "B4_Firewall": (60.0, 600.0, 0.0, 0.0),
          "B6_Stub_A": (60.0, 450.0, 0.0, 0.0), "B6_Stub_B": (60.0, 450.0, 0.0, 0.0),
          "B7_WallCore": (60.0, 300.0, 0.0, 0.0), "B8_DebrisBed": (400.0, 600.0, 0.0, 0.0)}
PLOT_FRONTAGE, PLOT_DEPTH = 1200.0, 900.0
# r2: the vehicle corridor past the Dom on the west of the island (its turn is the east one); nothing stands within
# ISLAND_LANE_CLEAR of it. Smoke r1b lost every tank route over the island when the Dom towers + bridgehead heaps shut it
ISLAND_LANE = [(-4300.0, -3300.0), (-3350.0, -1100.0), (-3350.0, 1200.0), (-2600.0, 3300.0), (-1300.0, 5000.0)]
ISLAND_LANE_CLEAR = 650.0
VEHICLE_R = 250.0                                         # footprint reach check: blockers grown by this
CLEAR = {"main": 1250.0, "road": 760.0, "track": 520.0, "lane": 380.0, "rail": 650.0, "prom": 720.0}

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
DEST = ENV + "DestructableEnvActor/"
RUIN = ENV + "Berlin/RuinKit/"
COVER = RUIN + "Cover/BP_BerlinCover_"
HEAP = RUIN + "Cover/BP_BerlinCoverHeap_"
CH = ENV + "Berlin/Church/"
ADIT = ENV + "OreMountains/AditPortals/Meshes/"
DEC = "/Game/RTS_Survival/Materials/Decals/"
RUB = ENV + "Berlin/RubbleDecals/MI_BerlinRubbleDecal_"
RUBN = ["00_BrickSpillFan", "01_BrickHeapSpread", "02_MasonryStrip", "03_CornerPile", "04_PlasterDust",
        "05_ConcreteRebar", "06_RoofTiles", "07_SlateShards", "08_CharredTimber", "09_AshSoot", "10_GlassShards",
        "11_SettsTornUp", "12_PavingSlabs", "13_SteelScrap", "14_SandstoneBlocks", "15_GritSpill"]
CRATER_DECALS = [DEC + "CraterDirt/MI_Decal_Crater_Dirt_%02d" % k for k in (1, 2, 3, 4, 5, 6)]
DEBRIS_DECALS = [DEC + "Concrete/MI_RTS_Decal_Concrete_Debris_0%d" % k for k in (1, 2, 3, 5)]
DIRT_DECALS = [DEC + "DirtTracks/MI_Decal_Dirt_0%d" % k for k in (1, 2, 3, 4)]
DEAD_TREE = DEST + "BP_Scorch_Dest_DeadTree"
DEAD_WILLOW = DEST + "BP_Scorch_Dest_DeadWillow"
WRECKS = ["Military/DestTanks/BP_Env_DestroyedPzIII", "Military/DestTanks/BP_Env_DestroyedT34",
          "Military/DestTanks/BP_Env_DestroyedPzII", "Military/DestTanks/BP_Env_Destroyed_KV1E",
          "Military/DestTanks/BP_Env_DestroyedPz38T"]
CRATES = DEST + "Airport/BP_Airport_Dest_CrateStack01"
HEADFRAME = ENV + "OreMountains/Sites/BaseB/BP_OreBaseB_Headframe"
SANDBAGS = "/Game/MilitaryBaseCamp/Meshes/SM_SandbagBig"
MINE_CART = "/Game/Megascans/3D_Assets/Mine_Cart_ufmodhpfa/S_Mine_Cart_ufmodhpfa_lod5_Var1"
COLUMNS = ("/Game/Modular_MedievalTown_WI/Meshes/Buildings/SM_Column_Stone_1",
           "/Game/Modular_MedievalTown_WI/Meshes/Buildings/SM_Column_Stone_2")
PIER_MAT = CH + "MI_Church_PierBrick"
STONE_MAT = CH + "MI_Church_GraveStone"

# ---- r5: ruin decals, the brewery, road junctions -----------------------------------------------------------------
PACK = "/Game/Crater_Decals/Decals/"                     # matte map-local copies are made by spi_map_build
PATH_DECAL = ENV + "Splines/GroundPath/Decals/MI_PathDecal_"
FURN_DEBRIS = ENV + "Berlin/Furniture/Materials/MI_BerlinFurnitureDebris_Decal"
# footprint pad meshes (ruin kit "feet"): local bounds min x, min y, max x, max y (cm, from the editor)
FOOT_BOX = {"SM_BerlinFoot_CornerL": (-548, -300, 496, 591), "SM_BerlinFoot_CornerTenement": (-1332, -1412, 1000, 1430),
            "SM_BerlinFoot_HalfHouse_A": (-570, -677, 483, 559), "SM_BerlinFoot_HalfHouse_B": (-587, -767, 503, 547),
            "SM_BerlinFoot_Shell_A": (-823, -910, 706, 1022), "SM_BerlinFoot_Shell_B": (-829, -936, 697, 917),
            "SM_BerlinFoot_SlabPlot_A": (-820, -894, 723, 996), "SM_BerlinFoot_SlabPlot_B": (-820, -894, 723, 996),
            "SM_BerlinFoot_StubHeap": (-834, -847, 671, 923)}
CHUNKS = ["/Game/DBK/Models/Rubble/Concrete/DBK_Concrete_Rubble_Small_%s" % c for c in "ABCD"] + \
         ["/Game/DBK/Models/Rubble/Brick/DBK_Brick_Rubble_%s" % c for c in "CD"]
PLANKS = ["/Game/DBK/Models/WoodFrame/DBK_WoodFrame_Plank_%s" % c for c in "EFG"]
BREW = ENV + "Berlin/BreweryEnclave/Blueprints/BP_Berlin_Brewery"
# ---- r6: garden walls (owner: "low to medium cover walls around parts of the ruins to give them gardens and organize
# them better; medium tank crushable and procedurally destructible"): Tools/BerlinMap/garden/garden_walls_build.py
GARDEN = ENV + "Berlin/GardenWalls/BP_BerlinGarden_"
GARDEN_RUN = 400.0                                        # one run piece: x -200..+200, pilaster on the +X end
GARDEN_BLOCK = {"run": (218.0, 34.0, 18.0), "long": (418.0, 34.0, 18.0), "pier": (36.0, 36.0, 0.0)}  # half x/y, x off
GARDEN_BENCH = "/Game/Windmills/Meshes/SM_GardenBench"
GARDEN_ROWS, GARDEN_SINGLES = 9, 14                       # per half
BREW_SITE = ("blk_20_s", "blk_21_s")                     # the ruin blocks the brewery replaces (and their twins)
BARRELS = ["/Game/Modular_MedievalTown_WI/Meshes/Props/SM_Barrel_Close_1",
           "/Game/Modular_MedievalTown_WI/Meshes/Props/SM_Barrel_Close_2",
           "/Game/Modular_MedievalTown_WI/Meshes/Props/SM_Barrel_Open"]
FERM_TANK = "/Game/Hangar/Meshes/SM_tank_vertical"       # 5.2 m across, 13 m tall, pivot at the base centre
# r5c: the brewery copper MI read pale grey on the Hangar tank's UVs, the plain worn steel caught the sky
BREW_STEEL = MAP_PATH + "/MI_SPI_TankSteel"       # spi_map_build LOCAL_MESH_MIS: the cranes' worn steel, darker, matte
DBK_WALL = "/Game/DBK/Models/Brick/DBK_Brick_Wall_Full"  # 3 x 3 m brick panel, pivot at a bottom corner, x along
# lane splines: GroundOffset per part, so a side road's end always lies under the road it joins (higher wins)
LANE_Z = {"top": 26.0, "main": 23.0, "ufer": 20.0, "side": 17.0, "track": 14.0}
HQ_SPLIT = (-15000.0, 3500.0)        # the HQ fork's through road (flank + east) splits here (the cross track joins)

# ---- r7 (owner 2026-12-09): road crossings like Field_BerlinKanal, depot switches, a larger Friedhof, the SE town ----
# The flank road lay on the S-Bahn from the Uferstrasse to the rail dam (hq_a's setts half over the rails). It now runs
# beside the track (R7_ROAD_OFF, road side = +y of rail_s) and the rail dam is wider, its centre moved to the road side,
# so rail and road cross the canal side by side. Lanes that cross a rail get a timber level-crossing deck, lifted rails
# and St Andrew's crosses (bku_rail_r15). The tram depot's three stubs crossed the main line at 90 degrees: they are now
# sidings parallel to it, west of it, off a switch ladder (one rigid mesh, spi_rail_meshes.py).
R7_RAIL_DAM_SHIFT = 380.0
R7_ROAD_OFF = 740.0
BRIDGE_HALF["bridge_rail"] = 900.0
YARD = (-14300.0, -8300.0, -20000.0, -11600.0)          # r7: Friedhof grown north and west (was 46 x 64 m, now 60 x 84)
GY_CRATERS = [(-13300.0, -16200.0, 300.0), (-12800.0, -13000.0, 260.0), (-9300.0, -18600.0, 300.0),
              (-13400.0, -19000.0, 250.0)]
# depot ladder (frame: s along rail_s toward the south, n to the west of it): lead -> siding 3, branches -> 1, 2
DEPOT_T1_X = -6400.0
DEPOT = dict(phi=18.0, R=5000.0, n=(900.0, 1800.0, 2700.0), hall=(10300.0, 15300.0))   # switch timbers reach 4.9 m: tracks >= 6.5 m apart at every switch
RAIL_HEAD = 24.0                      # a rail panel's head above the ground (pivot 35 cm under the ground, top +59)
ANDREAS = "/Game/RTS_Survival/Meshes/Civilian/Rails/Field_BerlinKanal/SM_BKU_Andreaskreuz"
RAIL_MESH_DIR = "/Game/RTS_Survival/Maps/Skirmish/SK_Spreeinsel/Rails"
# SE town (owner: "remove a few, building orientations that make sense, paths between them, their own fences with
# little gardens, crushable poles, some with lights"): the blocks east of the south HQ become terraces on a back-street
# grid, square to the streets, each house with a fenced back garden
TERRACE_BLOCKS = ("blk_4_s", "blk_5_s", "blk_6_s", "blk_7_s", "blk_12_s", "blk_13_s", "blk_14_s", "blk_16_s")
BACKSTREET_W = 600.0
# (id, points, GroundOffset); the cross streets (along y) yield to the long ones (along x) and to the HQ roads
BACKSTREETS = [
    ("bs_a", [(-26125.0, 1950.0), (-26125.0, 17900.0)], 16.0),          # between rows A and B
    ("bs_b", [(-21400.0, 1950.0), (-21400.0, 14200.0)], 16.0),          # between rows B and C
    ("bs_q0", [(-30000.0, 1950.0), (-15700.0, 1950.0)], 18.0),           # south cross street to the HQ road
    ("bs_q1", [(-30000.0, 5900.0), (-14650.0, 5900.0)], 13.0),
    ("bs_q2", [(-30000.0, 9950.0), (-21250.0, 9950.0)], 13.0),
    ("bs_q3", [(-30000.0, 13900.0), (-21250.0, 13900.0)], 13.0),
]
FENCE = ENV + "CrushableInstancedActor/FarmCrops/BP_DestSpline_FarmFence"
FENCE_STEP = 255.0                    # SM_FarmFence_Piece is 2.55 m long: one spline point per piece
CLEAR["backstreet"] = 380.0
POLES = [(DEST + "Civilian/Poles/BP_Civilian_Dest_CrushablePoleLight", 0.42),
         (DEST + "Civilian/Poles/BP_Civilian_Dest_CrushablePole_2", 0.2),
         (DEST + "Civilian/Poles/BP_Civilian_Dest_CrushablePole_3", 0.13),
         (DEST + "Civilian/Poles/BP_Civilian_Dest_CrushablePole_Electric1", 0.25)]


# ---- array helpers --------------------------------------------------------------------------------------------------
def box_blur(a, r):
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


def soft(mask, r):
    return box_blur(box_blur(mask.astype(np.float64), r), r)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def sym(a):
    """The 180 degree symmetric part of a field (vertex i and V-1-i are point mirrors)."""
    return 0.5 * (a + a[::-1, ::-1])


def noise(seed, wavelength_cells):
    """Smooth value noise, made point symmetric and renormalised to about -1..1."""
    rng = np.random.default_rng(seed)
    n = max(2, int(math.ceil(V / wavelength_cells)) + 3)
    small = rng.random((n, n)).astype(np.float32)
    img = Image.fromarray(small, mode="F").resize((int(n * wavelength_cells), int(n * wavelength_cells)), Image.BICUBIC)
    big = sym(np.asarray(img, dtype=np.float64)[:V, :V])
    big = (big - big.mean()) / (big.std() + 1e-9)
    return np.clip(big / 2.2, -1.0, 1.0)


def fbm(seed, wavelength_cells, octaves=3):
    total, amp, norm = 0.0, 1.0, 0.0
    for k in range(octaves):
        total = total + amp * noise(seed + 17 * k, max(2.0, wavelength_cells / (2 ** k)))
        norm += amp
        amp *= 0.5
    return total / norm


def slope_deg(Z):
    gx = np.gradient(Z, axis=1) / QUAD_CM
    gy = np.gradient(Z, axis=0) / QUAD_CM
    return np.degrees(np.arctan(np.hypot(gx, gy)))


def bearing_dir(b):
    return math.cos(math.radians(b)), math.sin(math.radians(b))


def extend_start(pts, reach):
    pts = np.asarray(pts, float)
    d = pts[0] - pts[1]
    return np.vstack([pts[0] + d / np.linalg.norm(d) * reach, pts])


def extend_end(pts, reach):
    pts = np.asarray(pts, float)
    d = pts[-1] - pts[-2]
    return np.vstack([pts, pts[-1] + d / np.linalg.norm(d) * reach])


def rot_pt(x, y):
    return -x, -y


# ---- dressing entries (south half) and their turn round ---------------------------------------------------------------
def turn(entry):
    """The same dressing entry turned 180 degrees about the centre."""
    e = dict(entry)
    e["x"], e["y"] = -entry["x"], -entry["y"]
    e["yaw"] = round((entry["yaw"] + 180.0) % 360.0, 2)
    if "label" in e:
        e["label"] = e["label"].replace("_S_", "_N_").replace("_S", "_N") if "_S" in e["label"] else e["label"] + "_N"
    return e


class Gen:
    def __init__(self):
        os.makedirs(OUT, exist_ok=True)
        self.spec = Spec(SPEC_FILE)
        if self.spec.errors():
            raise RuntimeError("spec errors: %s" % [str(i.msg) for i in self.spec.errors()])
        self.r7_patch_spec()
        raster = Raster(self.spec, QUAD_CM)
        raster.xmax = SIZE / 2.0 + QUAD_CM / 2.0
        raster.ymin = -SIZE / 2.0 - QUAD_CM / 2.0
        raster.rows, raster.cols = V, V
        self.raster = raster
        self.terrain = Terrain(self.spec, raster)
        self.masks = self.terrain.region_masks
        self.X = (SIZE / 2.0 - np.arange(V) * QUAD_CM)[:, None] * np.ones((1, V))
        self.Y = np.ones((V, 1)) * (-SIZE / 2.0 + np.arange(V) * QUAD_CM)[None, :]
        self.inside = (np.abs(self.X) <= self.spec.xmax) & (np.abs(self.Y) <= self.spec.ymax)
        reach = SIZE / 2.0
        self.canal_lines = {
            "canal_w": extend_start(self.spec.by_id["canal_w"].geom.pts, reach),
            "arm_s": np.asarray(self.spec.by_id["arm_s"].geom.pts, float),
            "arm_n": np.asarray(self.spec.by_id["arm_n"].geom.pts, float),
            "canal_e": extend_end(self.spec.by_id["canal_e"].geom.pts, reach),
        }
        self.water_poly = unary_union([LineString(p).buffer(CANAL_HALF, cap_style=2, join_style=1)
                                       for p in self.canal_lines.values()])
        self.half = lambda x, y: x < 0.0 or (x == 0.0 and y < 0.0)
        self.actors, self.meshes, self.decals, self.ruins, self.feet, self.rects = [], [], [], [], [], []
        self.stones, self.chunks, self.mouths = [], [], []
        self.plot_list, self.garden_rects = [], []
        self.crossings, self.terrace_rects = [], []

    # ---- r7: spec patches (applied before the rasters, so heights, paint, clearance and the layout all see them) ----
    def r7_patch_spec(self):
        sp = self.spec
        P = sp.by_id
        rail = np.asarray(P["rail_s"].pts, float)
        self.rail_y = lambda x: float(np.interp(x, rail[:, 0], rail[:, 1]))

        def set_pts(pid, pts):
            p = P[pid]
            p.pts = np.asarray(pts, float)
            p.cum = polyline_cum(p.pts)

        # the rail dams: wider, centre toward the road side (+y of rail_s; the north twin is the turn)
        for fid, sg in (("bridge_rail_s", 1.0), ("bridge_rail_n", -1.0)):
            f = P[fid]
            f.points[0] = np.array([float(f.points[0][0]), float(f.points[0][1]) + sg * R7_RAIL_DAM_SHIFT])
        # the flank road beside the track from 60 m before the dam on (it lay on the rails), the north half's east
        # road ends beside it too
        ry = self.rail_y
        flank = [q for q in np.asarray(P["flank_w_s"].pts, float).tolist() if q[0] <= -10000.0]
        flank += [[-4500.0, ry(-4500.0) + R7_ROAD_OFF], [2350.0, ry(2350.0) + R7_ROAD_OFF],
                  [4700.0, ry(4700.0) + R7_ROAD_OFF]]
        east_n = np.asarray(P["east_n"].pts, float).tolist()[:-1] + [[5000.0, ry(5000.0) + R7_ROAD_OFF]]
        set_pts("flank_w_s", flank)
        set_pts("flank_w_n", [[-a, -b] for a, b in flank])
        set_pts("east_n", east_n)
        set_pts("east_s", [[-a, -b] for a, b in east_n])
        # the Friedhof region follows YARD; the tram depot pad covers the new hall west of the main line and the node
        x0, x1, y0, y1 = YARD
        g = sp.by_id["friedhof_s"].geom
        g.pts = np.array([[x1, y1], [x1, y0], [x0, y0], [x0, y1]], float)
        g.centre = g.pts.mean(axis=0)
        g2 = sp.by_id["friedhof_n"].geom
        g2.pts, g2.centre = -g.pts, -g.centre
        self.depot_geometry()
        hall = self.depot["hall_box"]
        g = sp.by_id["tram_depot_s"].geom
        g.pts = np.asarray(hall, float)
        g.centre = g.pts.mean(axis=0)
        g2 = sp.by_id["tram_depot_n"].geom
        g2.pts, g2.centre = -g.pts, -g.centre
        # the SE town's back streets (both halves); kind "backstreet": flat street ground, own clearance, sett lanes
        for sid, pts, _z in BACKSTREETS:
            for suffix, sg in (("_s", 1.0), ("_n", -1.0)):
                p = SpecPath(sid + suffix, "backstreet", [[sg * a, sg * b] for a, b in pts],
                             {"width": BACKSTREET_W, "label": "back street"})
                sp.paths.append(p)
                sp.by_id[p.id] = p

    def depot_lines(self):
        """r7: every depot track centreline (ladder curves + sidings), south half, as (x, y) lists."""
        d = self.depot
        return [[p[:2] for p in d[k]] for k in ("lead", "b1", "b2")] + [list(t) for t in d["sidings"]]

    def depot_geometry(self):
        """The switch ladder off rail_s into the depot sidings (south half). Frame: origin T1 on the main line, s along
        it toward the south, n to its west. lead: main -> arc -> diagonal -> arc -> siding 3; branch k leaves the
        diagonal and curves onto siding k. Centrelines every ~50 cm as (x, y, z=0, yaw deg); the ground under the
        ladder is flat (rail flat zone), so the rigid throat mesh sits at z 0."""
        phi, R = math.radians(DEPOT["phi"]), DEPOT["R"]
        n1, n2, n3 = DEPOT["n"]
        x0 = DEPOT_T1_X
        o = np.array([x0, self.rail_y(x0)])
        far = np.array([x0 - 20000.0, self.rail_y(x0 - 20000.0)])
        U = (far - o) / np.linalg.norm(far - o)
        N = np.array([-U[1], U[0]])
        if N[1] > 0:                         # n must point west (-y)
            N = -N

        def world(s, n):
            return o + U * s + N * n

        def arc(p, h, dh, step=50.0):
            out, L = [], abs(dh) * R
            k = max(1, int(L / step))
            sgn = 1.0 if dh > 0 else -1.0
            cx, cy = p[0] - sgn * R * math.sin(h), p[1] + sgn * R * math.cos(h)
            for i in range(1, k + 1):
                hh = h + dh * i / k
                out.append((cx + sgn * R * math.sin(hh), cy - sgn * R * math.cos(hh), hh))
            return out

        def straight(p, h, L, step=50.0):
            k = max(1, int(L / step))
            return [(p[0] + math.cos(h) * L * i / k, p[1] + math.sin(h) * L * i / k, h) for i in range(1, k + 1)]

        rs, rn = R * math.sin(phi), R * (1.0 - math.cos(phi))
        s_on_diag = lambda n: rs + (n - rn) / math.tan(phi)           # s where the diagonal reaches lateral n
        lead = [(0.0, 0.0, 0.0)]
        lead += arc(lead[-1], 0.0, phi)
        lead += straight(lead[-1], phi, (s_on_diag(n3 - rn) - rs) / math.cos(phi))
        lead += arc(lead[-1], phi, -phi)
        branches = []
        for nk in (n1, n2):
            s0 = s_on_diag(nk - rn)
            b = [(s0, nk - rn, phi)]
            b += arc(b[-1], phi, -phi)
            branches.append(b)
        # local -> world; the frame is left-handed in the map (n is west), so a turn toward +n is a turn to the west
        yaw_u = math.degrees(math.atan2(U[1], U[0]))
        hand = 1.0 if (U[0] * N[1] - U[1] * N[0]) > 0 else -1.0

        def to_world(line):
            out = []
            for s, n, h in line:
                p = world(s, n)
                out.append([round(float(p[0]), 2), round(float(p[1]), 2), 0.0,
                            round(yaw_u + hand * math.degrees(h), 4)])
            return out

        s_end = DEPOT["hall"][1]
        sidings = []
        for nk, start in ((n1, branches[0][-1]), (n2, branches[1][-1]), (n3, lead[-1])):
            a, b = world(start[0], nk), world(s_end, nk)
            sidings.append([[float(a[0]), float(a[1])], [float(b[0]), float(b[1])]])
        hs0, hs1 = DEPOT["hall"]
        hall_box = [world(hs0 - 300.0, -2400.0), world(hs0 - 300.0, n3 + 900.0), world(hs1 + 900.0, n3 + 900.0),
                    world(hs1 + 900.0, -2400.0)]
        self.depot = {"T1": [float(o[0]), float(o[1])], "U": U.tolist(), "N": N.tolist(), "world": world,
                      "lead": to_world(lead), "b1": to_world(branches[0]), "b2": to_world(branches[1]),
                      "T2": [float(v) for v in world(*branches[0][0][:2])],
                      "T3": [float(v) for v in world(*branches[1][0][:2])],
                      "sidings": sidings, "hall_box": [[float(p[0]), float(p[1])] for p in hall_box],
                      "yaw_u": yaw_u}

    def depot_throat_layout(self):
        """r7: the switch ladder for spi_rail_meshes (one rigid mesh per half) and spi_map_build: centrelines with yaw,
        the switch points (T1 on the main line, T2/T3 on the diagonal), the twin turned 180 degrees."""
        d = self.depot
        south = {"T1": d["T1"], "T2": d["T2"], "T3": d["T3"], "lead": d["lead"], "b1": d["b1"], "b2": d["b2"],
                 "yaw_u": d["yaw_u"]}
        turn_pt = lambda p: [-p[0], -p[1]]
        turn_line = lambda L: [[-p[0], -p[1], p[2], round((p[3] + 180.0) % 360.0, 4)] for p in L]
        north = {"T1": turn_pt(d["T1"]), "T2": turn_pt(d["T2"]), "T3": turn_pt(d["T3"]), "lead": turn_line(d["lead"]),
                 "b1": turn_line(d["b1"]), "b2": turn_line(d["b2"]), "yaw_u": (d["yaw_u"] + 180.0) % 360.0}
        return {"s": south, "n": north}

    # ---- helpers ------------------------------------------------------------------------------------------------
    def region(self, *ids):
        m = np.zeros(SHAPE, dtype=bool)
        for rid in ids:
            m |= self.masks[rid]
        return m

    def both(self, stem):
        return self.region(stem + "_s", stem + "_n")

    def pt(self, fid):
        return tuple(float(v) for v in self.spec.by_id[fid].points[0])

    def dist_line(self, pts, reach=9000.0):
        pts = np.asarray(pts, float)
        flat = np.c_[self.X.ravel(), self.Y.ravel()]
        lo = pts.min(axis=0) - reach
        hi = pts.max(axis=0) + reach
        near = (flat[:, 0] >= lo[0]) & (flat[:, 0] <= hi[0]) & (flat[:, 1] >= lo[1]) & (flat[:, 1] <= hi[1])
        d = np.full(flat.shape[0], 1e9)
        d[near] = dist_to_polyline(flat[near], pts)
        return d.reshape(SHAPE)

    def dist_point(self, p):
        return np.hypot(self.X - p[0], self.Y - p[1])

    def rc(self, x, y):
        return self.raster.to_rc((x, y))

    def z(self, x, y):
        """Bilinear ground height (cm)."""
        fr = (SIZE / 2.0 - x) / QUAD_CM
        fc = (y + SIZE / 2.0) / QUAD_CM
        r = int(min(max(math.floor(fr), 0), V - 2))
        c = int(min(max(math.floor(fc), 0), V - 2))
        tr, tc = fr - r, fc - c
        Z = self.Z
        return float(Z[r, c] * (1 - tr) * (1 - tc) + Z[r, c + 1] * (1 - tr) * tc + Z[r + 1, c] * tr * (1 - tc) +
                     Z[r + 1, c + 1] * tr * tc)

    def bridge(self, fid):
        f = self.spec.by_id[fid]
        p = np.asarray(f.points[0], float)
        d = np.array(bearing_dir(float(f.raw.get("bearing", 0.0))))
        return p, d

    # ---- heights ------------------------------------------------------------------------------------------------
    def build_heights(self):
        sp = self.spec
        self.canal_d = np.minimum.reduce([self.dist_line(p, CANAL_HALF + 6000.0) for p in self.canal_lines.values()])
        self.main_d = np.minimum(self.dist_line(sp.by_id["main_s"].pts), self.dist_line(sp.by_id["main_n"].pts))
        street = np.full(SHAPE, 1e9)
        track = np.full(SHAPE, 1e9)
        lane = np.full(SHAPE, 1e9)
        rail = np.full(SHAPE, 1e9)
        for p in sp.paths:
            if p.id.startswith("main_"):
                continue
            d = self.dist_line(p.pts)
            if p.kind == "road":
                street = np.minimum(street, d)
            elif p.kind == "track":
                track = np.minimum(track, d)
            elif p.kind == "lane":
                lane = np.minimum(lane, d)
            elif p.kind == "rail":
                rail = np.minimum(rail, d)
            elif p.kind == "backstreet":                 # r7: the SE town's back streets
                street = np.minimum(street, d)
        # r7: the depot ladder and sidings (both halves) lie on flat rail ground
        for line in self.depot_lines():
            for sg in (1.0, -1.0):
                rail = np.minimum(rail, self.dist_line(sg * np.asarray(line, float)))
        self.street_d, self.track_d, self.lane_d, self.rail_d = street, track, lane, rail
        flat_zone = soft(self.both("start_yard") | self.both("tram_depot") | self.both("quay") | self.both("friedhof") |
                         self.region("island") | (self.main_d < 1200.0) | (street < 800.0) | (track < 500.0) |
                         (rail < 600.0) | (lane < 400.0), 4)
        relief = fbm(11, 70) * RELIEF_CM + fbm(23, 22) * 8.0
        Z = relief * (1.0 - np.clip(flat_zone, 0.0, 1.0))
        # rubble plateaus under the standing blocks, the open rubble lots a low mound
        keep_low = soft((self.main_d < 1150.0) | (street < 650.0) | (track < 450.0) | (rail < 700.0) |
                        (self.canal_d < CANAL_HALF + 900.0), 3)
        plateau = np.zeros(SHAPE)
        prng = random.Random(77)
        self.block_mask = np.zeros(SHAPE, dtype=bool)
        for r in sp.regions:
            if not r.id.startswith("blk_") or not r.id.endswith("_s"):
                continue
            h = prng.uniform(110.0, 170.0) if r.kind in ("town", "rock") else prng.uniform(40.0, 70.0)
            if r.id in TERRACE_BLOCKS:       # r7: terraces with gardens stand on a low rubble bed, not a mound
                h = 22.0
            for rid in (r.id, r.id[:-2] + "_n"):
                m = self.masks[rid]
                self.block_mask |= m
                plateau = np.maximum(plateau, h * soft(m, 2))
        plateau *= (0.85 + 0.15 * fbm(33, 10)) * (1.0 - np.clip(keep_low, 0.0, 1.0))
        self.plateau = plateau
        Z += plateau
        # craters: the spec's crater regions (both halves) and the bomb crater field's own scatter
        self.craters = []
        for r in sp.regions:
            if r.raw.get("look") == "crater":
                c = r.geom.centre
                rad = math.sqrt(abs(r.geom.area_cm2()) / math.pi)
                self.craters.append((float(c[0]), float(c[1]), rad, 110.0))
        crng = random.Random(1944)
        c0 = self.pt("crater_rdx_s")
        node = np.asarray(c0)
        for _ in range(60):
            a, rr = crng.uniform(0, 2 * math.pi), crng.uniform(900.0, 3900.0)
            p = node + rr * np.array([math.cos(a), math.sin(a)])
            if min(math.hypot(p[0] - q[0], p[1] - q[1]) - q[2] for q in self.craters + [(c0[0], c0[1], 600.0)]) < 250:
                continue
            rad = crng.uniform(350.0, 750.0)
            self.craters.append((float(p[0]), float(p[1]), rad, crng.uniform(90.0, 150.0)))
            self.craters.append((-float(p[0]), -float(p[1]), rad, self.craters[-1][3]))
            if sum(1 for q in self.craters if math.hypot(q[0] - c0[0], q[1] - c0[1]) < 4500) >= 9:
                break
        for x, y, rad, depth in self.craters:
            dd = self.dist_point((x, y)) / rad
            Z += -depth * (1.0 - smoothstep(0.0, 0.88, dd)) + 0.35 * depth * np.exp(-((dd - 1.05) / 0.22) ** 2)
        # graveyard craters (shell holes in the grave rows) and the church pad
        for x, y, rad in GY_CRATERS:
            for (px, py) in ((x, y), rot_pt(x, y)):
                dd = self.dist_point((px, py)) / rad
                Z += -70.0 * (1.0 - smoothstep(0.0, 0.85, dd)) + 18.0 * np.exp(-((dd - 1.05) / 0.25) ** 2)
        hx = 1080.0 * CHURCH_SCALE
        for sgn in (1, -1):
            nave = (np.abs(self.X - sgn * NAVE_AT[0]) < hx + 300) & \
                   (sgn * self.Y > TOWER_AT[1] - 1155 * CHURCH_SCALE - 300) & \
                   (sgn * self.Y < NAVE_AT[1] + 3604 * CHURCH_SCALE + 300)
            w = soft(nave, 2)
            Z = Z * (1 - w)
        # the U-Bahn mine: a dug-out pit with a steep shored wall, one ramp up toward the mine track
        self.mine_floor = np.zeros(SHAPE, dtype=bool)
        for sgn in (1, -1):
            c = (sgn * MINE_C[0], sgn * MINE_C[1])
            d = self.dist_point(c)
            brg = math.radians(MINE_RAMP_BEARING + (180.0 if sgn < 0 else 0.0))
            ux, uy = math.cos(brg), math.sin(brg)
            along = (self.X - c[0]) * ux + (self.Y - c[1]) * uy
            across = -(self.X - c[0]) * uy + (self.Y - c[1]) * ux
            # r1: two terraces read as a dug mine (floor -4.8 m, a 2.5 m bench at -2.4 m, then the rim)
            bench_in, bench_out = MINE_FLOOR_R + 200.0, MINE_WALL_R + 150.0
            pit = -MINE_DEPTH * (1.0 - 0.5 * smoothstep(MINE_FLOOR_R, bench_in, d))                 + (MINE_DEPTH * 0.5) * smoothstep(bench_out, bench_out + 200.0, d)
            pit = np.where(d < bench_out, -MINE_DEPTH * (1.0 - 0.5 * smoothstep(MINE_FLOOR_R, bench_in, d)), pit)
            ramp_t = np.clip((along - MINE_FLOOR_R + 300.0) / (3300.0 - MINE_FLOOR_R + 300.0), 0.0, 1.0)
            ramp_z = -MINE_DEPTH * (1.0 - ramp_t)
            on_ramp = (np.abs(across) < MINE_RAMP_W / 2.0) & (along > 0.0) & (along < 3300.0)
            # the tube wall: a rim-high block with a short cut to the floor ending in the headwall (MINE_TUBE_*)
            tb = math.radians(MINE_TUBE_BEARING + (180.0 if sgn < 0 else 0.0))
            back = (self.X - c[0]) * math.cos(tb) + (self.Y - c[1]) * math.sin(tb)
            t_across = -(self.X - c[0]) * math.sin(tb) + (self.Y - c[1]) * math.cos(tb)
            # r4: feathered sides (the hard 1 m steps read as black boxes from the camera)
            shoulder = smoothstep(1250.0, 700.0, np.abs(t_across)) *                 smoothstep(MINE_TUBE_HEAD - 450.0, MINE_TUBE_HEAD - 120.0, back) *                 smoothstep(MINE_TUBE_HEAD + 2000.0, MINE_TUBE_HEAD + 1250.0, back)
            cut = (np.abs(t_across) < 400.0) & (back > MINE_FLOOR_R - 300.0) & (back < MINE_TUBE_HEAD)
            pit = pit * (1.0 - shoulder)
            pit = np.where(cut, -MINE_DEPTH, pit)
            pit = np.where(on_ramp, np.minimum(pit, ramp_z), pit)     # the ramp wins (it is the only way out)
            Z = np.where(d < 3400.0, Z * smoothstep(MINE_WALL_R + 300, MINE_WALL_R + 600, d) + pit, Z)
            self.mine_floor |= d < MINE_FLOOR_R - 100
        # r4 (critique 2): the 1 m landscape steps on the pit rim cast saw-tooth shadows: soften the ring (not the
        # tube cut, which must keep its floor and headwall)
        soft_z = ndimage.gaussian_filter(Z, 1.7)
        for sgn in (1, -1):
            c = (sgn * MINE_C[0], sgn * MINE_C[1])
            d = self.dist_point(c)
            tb = math.radians(MINE_TUBE_BEARING + (180.0 if sgn < 0 else 0.0))
            back = (self.X - c[0]) * math.cos(tb) + (self.Y - c[1]) * math.sin(tb)
            t_across = -(self.X - c[0]) * math.sin(tb) + (self.Y - c[1]) * math.cos(tb)
            near_cut = (np.abs(t_across) < 700.0) & (back > MINE_FLOOR_R - 400.0) & (back < MINE_TUBE_HEAD + 300.0)
            w = smoothstep(MINE_FLOOR_R - 300.0, MINE_FLOOR_R, d) * smoothstep(MINE_WALL_R + 1400.0, MINE_WALL_R + 900.0, d)
            w = w * (1.0 - near_cut)
            Z = Z * (1.0 - w) + soft_z * w
        # canal: quay walls past the nav slope, flat bed under the water
        d = self.canal_d
        wall_t = np.clip((CANAL_HALF - d) / (CANAL_HALF - QUAY_FOOT), 0.0, 1.0)
        canal_z = CANAL_BED_Z * wall_t
        canal_z = np.where(d < QUAY_FOOT, CANAL_BED_Z + fbm(41, 12) * 10.0, canal_z)
        in_canal = d < CANAL_HALF
        dam = np.zeros(SHAPE, dtype=bool)
        self.dams = {}
        for f in sp.features:
            if f.kind != "bridge":
                continue
            p, dv = self.bridge(f.id)
            half = BRIDGE_HALF[f.id.rsplit("_", 1)[0]]
            along = (self.X - p[0]) * dv[0] + (self.Y - p[1]) * dv[1]
            across = -(self.X - p[0]) * dv[1] + (self.Y - p[1]) * dv[0]
            m = (np.abs(across) <= half) & (np.abs(along) <= CANAL_HALF + 2500.0) & (d < CANAL_HALF + 50.0)
            dam |= m
            self.dams[f.id] = {"centre": [float(p[0]), float(p[1])], "dir": [float(dv[0]), float(dv[1])],
                               "half_width_cm": half, "bearing": float(f.raw.get("bearing", 0.0)),
                               "kind": f.id.rsplit("_", 1)[0].split("_")[1]}
        self.dam = dam
        Z = np.where(in_canal & ~dam, canal_z, Z)
        Z = np.where(dam, 0.0, Z)
        self.in_canal = in_canal & ~dam
        # camera margin: a low rubble rise past the play edge; the canal runs on out
        dx = np.maximum(np.abs(self.X) - sp.xmax, 0.0)
        dy = np.maximum(np.abs(self.Y) - sp.ymax, 0.0)
        d_edge = np.hypot(dx, dy) / 100.0
        keep_open = 1.0 - smoothstep(CANAL_HALF + 400.0, CANAL_HALF + 3000.0, d)
        margin = MARGIN_RISE * smoothstep(8.0, 70.0, d_edge) * (0.6 + 0.4 * fbm(61, 50)) * (1.0 - keep_open)
        Z = Z + margin * (~in_canal | dam)
        self.Z = sym(Z)
        self.slope = slope_deg(self.Z)

    # ---- canal geometry (quay wall runs, water tiles, bridge decks) ---------------------------------------------------
    def build_canal(self):
        lim = SIZE / 2.0 - 200.0
        clip = box(-lim, -lim, lim, lim)
        dam_polys = []
        for fid, dd in self.dams.items():
            p, dv = np.asarray(dd["centre"]), np.asarray(dd["dir"])
            half = dd["half_width_cm"]
            rect = Polygon([(-5000, -half - 10), (5000, -half - 10), (5000, half + 10), (-5000, half + 10)])
            ang = math.degrees(math.atan2(dv[1], dv[0]))
            rect = affinity.translate(affinity.rotate(rect, ang, origin=(0, 0)), p[0], p[1])
            dam_polys.append(rect)
            # deck span: the water under the dam, in the bridge frame
            local = affinity.rotate(affinity.translate(self.water_poly.intersection(rect), -p[0], -p[1]), -ang,
                                    origin=(0, 0))
            b = local.bounds
            dd["span"] = [float(b[0]), float(b[2])]
        outer = self.water_poly.buffer(10.0, join_style=1)
        edges = outer.boundary.intersection(clip).difference(unary_union(dam_polys))
        runs = []
        geoms = getattr(edges, "geoms", [edges])
        for g in geoms:
            parts = getattr(g, "geoms", [g])
            for ls in parts:
                if ls.length < 300.0:
                    continue
                pts = [(float(x), float(y)) for x, y in ls.coords]
                # the side of the run the water is on: +1 = left of the walking direction
                mid = ls.interpolate(0.5, normalized=True)
                a = ls.interpolate(max(0.0, ls.project(mid) - 50.0))
                b = ls.interpolate(min(ls.length, ls.project(mid) + 50.0))
                tx, ty = b.x - a.x, b.y - a.y
                n = math.hypot(tx, ty) or 1.0
                left = (mid.x - ty / n * 120.0, mid.y + tx / n * 120.0)
                runs.append({"pts": pts, "water_left": bool(self.water_poly.contains(Point(left)))})
        self.quay_runs = runs
        tiles = []
        for name, line in self.canal_lines.items():
            ls = LineString(line).intersection(box(-lim, -lim, lim, lim))
            if ls.is_empty:
                continue
            L = ls.length
            s = 0.0
            while s < L:
                a, b = ls.interpolate(s), ls.interpolate(min(L, s + 800.0))
                seg = math.hypot(b.x - a.x, b.y - a.y)
                if seg > 50.0:
                    tiles.append({"x": (a.x + b.x) / 2.0, "y": (a.y + b.y) / 2.0,
                                  "yaw": math.degrees(math.atan2(b.y - a.y, b.x - a.x)), "len": seg + 140.0,
                                  "width": 2 * CANAL_HALF + 320.0})
                s += 800.0
        self.water_tiles = tiles
        # one layer of water: the canal polygon (grown under the quay walls) cut into non-overlapping axis-aligned
        # rectangles (4 m rows, runs merged down while their span repeats), so the forks never stack two translucent
        # planes. The plane hides under the banks (ground ~0 > water -150) wherever the 4 m steps overshoot.
        grown = self.water_poly.buffer(160.0, join_style=1).intersection(box(-lim, -lim, lim, lim))
        cell = 400.0
        rows = {}
        xs = np.arange(-lim, lim, cell)
        for x0 in xs:
            band = grown.intersection(box(x0, -lim, x0 + cell, lim))
            spans = []
            for g in getattr(band, "geoms", [band]):
                if g.is_empty or g.area < 1.0:
                    continue
                b = g.bounds
                spans.append((math.floor(b[1] / cell) * cell, math.ceil(b[3] / cell) * cell))
            spans.sort()
            merged = []
            for a, b in spans:
                if merged and a <= merged[-1][1]:
                    merged[-1] = (merged[-1][0], max(merged[-1][1], b))
                else:
                    merged.append((a, b))
            rows[x0] = merged
        rects, open_ = [], {}
        for x0 in xs:
            cur = {sp: None for sp in rows[x0]}
            nxt = {}
            for sp in rows[x0]:
                if sp in open_:
                    nxt[sp] = open_.pop(sp)
                else:
                    nxt[sp] = x0
            for sp, start in open_.items():
                rects.append((start, x0, sp[0], sp[1]))
            open_ = nxt
        for sp, start in open_.items():
            rects.append((start, xs[-1] + cell, sp[0], sp[1]))
        self.water_rects = [[(a + b) / 2.0, (c + d) / 2.0, b - a, d - c] for a, b, c, d in rects]

    # ---- dressing helpers ---------------------------------------------------------------------------------------------
    def setup_clearance(self):
        sp = self.spec
        lines = []
        for p in sp.paths:
            pts = np.asarray(p.pts, float)
            if p.id.startswith("main_"):
                lines.append((pts, CLEAR["main"]))
            elif p.id == "prom":
                lines.append((pts, CLEAR["prom"]))
            else:
                lines.append((pts, CLEAR.get(p.kind, 600.0)))
        lane = np.asarray(ISLAND_LANE, float)
        lines += [(lane, ISLAND_LANE_CLEAR), (-lane, ISLAND_LANE_CLEAR)]
        for line in self.depot_lines():                       # r7: the depot ladder and sidings stay clear
            arr = np.asarray(line, float)
            lines += [(arr, CLEAR["rail"]), (-arr, CLEAR["rail"])]
        self.clear_lines = lines
        keep = []
        for f in sp.features:
            if not f.points:
                continue
            p = tuple(float(v) for v in f.points[0])
            if f.kind == "player_start":
                keep.append((p, 6900.0))
            elif f.kind == "resource":
                keep.append((p, 2300.0))
            elif f.kind == "capture":
                keep.append((p, 1800.0))
            elif f.kind == "bridge":
                keep.append((p, 2600.0))
        for sgn in (1, -1):
            keep.append(((sgn * MINE_C[0], sgn * MINE_C[1]), 3300.0))
        self.keep = keep
        # AI refinery boxes: a refinery stands ~18 m from a node toward its owner's HQ; keep a 16 m disc there clear
        hq = {"s": self.pt("hq_s"), "n": self.pt("hq_n")}
        for f in sp.features:
            if f.kind != "resource":
                continue
            p = np.asarray(f.points[0], float)
            for side in ("s", "n"):
                h = np.asarray(hq[side])
                v = h - p
                n = np.linalg.norm(v)
                if n < 1.0:
                    continue
                q = p + v / n * 1800.0
                keep.append(((float(q[0]), float(q[1])), 1600.0))
        yards = []
        for sgn in (1, -1):
            x0, x1, y0, y1 = YARD
            if sgn < 0:
                x0, x1, y0, y1 = -x1, -x0, -y1, -y0
            yards.append((x0 - 300, x1 + 300, y0 - 300, y1 + 300))
        self.no_build_boxes = yards
        no_poly = []
        for rid in ("tram_depot_s", "tram_depot_n", "quay_s", "quay_n", "craters_s", "craters_n", "island",
                    "friedhof_s", "friedhof_n", "mine_s", "mine_n", "start_yard_s", "start_yard_n"):
            no_poly.append(Polygon(self.spec.by_id[rid].geom.pts))
        self.no_poly = unary_union(no_poly)

    def rect_points(self, cx, cy, hx, hy, yaw):
        ca, sa = math.cos(yaw), math.sin(yaw)
        out = []
        for u, v in ((0, 0), (1, 1), (1, -1), (-1, 1), (-1, -1), (1, 0), (-1, 0), (0, 1), (0, -1)):
            lx, ly = u * hx, v * hy
            out.append((cx + lx * ca - ly * sa, cy + lx * sa + ly * ca))
        return out

    def rect_ok(self, cx, cy, hx, hy, yaw, backdrop=False, allow_special=False):
        pts = self.rect_points(cx, cy, hx, hy, yaw)
        arr = np.asarray(pts)
        if not backdrop:
            if np.any(np.abs(arr[:, 0]) > self.spec.xmax + 2500.0) or np.any(np.abs(arr[:, 1]) > self.spec.ymax + 2500.0):
                return False
        else:
            lim = SIZE / 2.0 - 800.0
            if np.any(np.abs(arr[:, 0]) > lim) or np.any(np.abs(arr[:, 1]) > lim):
                return False
        poly = Polygon(self.rect_points(cx, cy, hx, hy, yaw)[1:5][::1])
        poly = Polygon([pts[1], pts[2], pts[4], pts[3]])
        if self.water_poly.buffer(450.0).intersects(poly):
            return False
        if backdrop:
            return self._rects_free(cx, cy, hx, hy, yaw)
        for line, clear in self.clear_lines:
            if dist_to_polyline(arr, line).min() < clear:
                return False
        for (q, rad) in self.keep:
            if np.min(np.hypot(arr[:, 0] - q[0], arr[:, 1] - q[1])) < rad:
                return False
        for (x0, x1, y0, y1) in self.no_build_boxes:
            if np.any((arr[:, 0] > x0) & (arr[:, 0] < x1) & (arr[:, 1] > y0) & (arr[:, 1] < y1)):
                return False
        if not allow_special and self.no_poly.intersects(poly):
            return False
        return self._rects_free(cx, cy, hx, hy, yaw)

    def _rects_free(self, cx, cy, hx, hy, yaw):
        r_me = math.hypot(hx, hy)
        for (ox, oy, orad, ohx, ohy, oyaw) in self.rects:
            if math.hypot(cx - ox, cy - oy) > r_me + orad + 50.0:
                continue
            if self.rects_overlap((cx, cy, hx + 60.0, hy + 60.0, yaw), (ox, oy, ohx, ohy, oyaw)):
                return False
        return True

    @staticmethod
    def rects_overlap(a, b):
        def axes(r):
            return [(math.cos(r[4]), math.sin(r[4])), (-math.sin(r[4]), math.cos(r[4]))]

        def corners(r):
            ca, sa = math.cos(r[4]), math.sin(r[4])
            return [(r[0] + u * r[2] * ca - v * r[3] * sa, r[1] + u * r[2] * sa + v * r[3] * ca)
                    for u, v in ((1, 1), (1, -1), (-1, -1), (-1, 1))]

        ca_, cb_ = corners(a), corners(b)
        for ax in axes(a) + axes(b):
            pa = [p[0] * ax[0] + p[1] * ax[1] for p in ca_]
            pb = [p[0] * ax[0] + p[1] * ax[1] for p in cb_]
            if max(pa) < min(pb) or max(pb) < min(pa):
                return False
        return True

    def claim(self, cx, cy, hx, hy, yaw):
        """Reserve a rectangle in both halves (the turned twin too)."""
        self.rects.append((cx, cy, math.hypot(hx, hy), hx, hy, yaw))
        self.rects.append((-cx, -cy, math.hypot(hx, hy), hx, hy, yaw + math.pi))

    def ruin_entry(self, rng, piece, x, y, yaw_rad, kind):
        shade = rng.uniform(0.82, 1.08)
        warm = rng.uniform(-0.035, 0.035)
        e = {"piece": piece, "x": round(x, 1), "y": round(y, 1), "z": round(self.z(x, y), 1),
             "yaw": round(math.degrees(yaw_rad) % 360.0, 2), "kind": kind,
             "tint": [round(shade + warm, 3), round(shade, 3), round(shade - warm, 3)],
             "soot": round(rng.uniform(0.55, 1.35), 3)}
        if piece == "B7_WallCore":     # r5: a darker wall core next to its darkened rubble base (spi_map_build)
            e["tint"] = [round(v * 0.66, 3) for v in e["tint"]]
            e["soot"] = round(max(e["soot"], 1.25), 3)
        self.ruins.append(e)
        return e

    def ruin(self, rng, piece, fx, fy, yaw, kind, allow_special=False):
        hx, hy, ox, oy = KIT[piece]
        backdrop = kind == "backdrop"
        if not self.rect_ok(fx, fy, hx, hy, yaw, backdrop, allow_special):
            return False
        ca, sa = math.cos(yaw), math.sin(yaw)
        px, py = fx - (ox * ca - oy * sa), fy - (ox * sa + oy * ca)
        self.ruin_entry(rng, piece, px, py, yaw, kind)
        self.claim(fx, fy, hx, hy, yaw)
        if piece in self.foot_table and not backdrop:
            bucket = rng.randrange(4)
            yaw_deg = math.degrees(yaw)
            for it in self.foot_table[piece]["footprints"]:
                self.feet.append([it["mesh"], round(px + it["x"] * ca - it["y"] * sa, 1),
                                  round(py + it["x"] * sa + it["y"] * ca, 1), round(self.z(px, py), 1),
                                  round((yaw_deg + it["yaw"]) % 360.0, 2), 1.0, bucket])
        return True

    def ab(self, rng):
        return "A" if rng.random() < 0.5 else "B"

    def plot(self, rng, cx, cy, yaw, kind, top=3):
        hu, hv = PLOT_DEPTH / 2.0 + 280.0, PLOT_FRONTAGE / 2.0 + 120.0
        if not self.rect_ok(cx, cy, hu, hv, yaw, kind == "backdrop"):
            return False
        cu, su = math.cos(yaw), math.sin(yaw)

        def world(u, v):
            return cx + u * cu - v * su, cy + u * su + v * cu

        if top <= 1:
            front, back = "B6_Stub_" + self.ab(rng), "B6_Stub_" + self.ab(rng)
        elif top == 2:
            front = "B2_Facade2St_" + self.ab(rng)
            back = "B2_Facade2St_" + self.ab(rng) if rng.random() < 0.5 else "B6_Stub_" + self.ab(rng)
        else:
            front = "B3_Facade4St" if rng.random() < 0.45 else "B2_Facade2St_" + self.ab(rng)
            back = "B4_Firewall" if rng.random() < 0.55 else "B2_Facade2St_" + self.ab(rng)
        self.ruin_entry(rng, front, *world(PLOT_DEPTH / 2.0, 0.0), yaw, kind)
        if rng.random() < 0.85:
            self.ruin_entry(rng, back, *world(-PLOT_DEPTH / 2.0, 0.0), yaw + math.pi, kind)
        if rng.random() < 0.5:
            side = 1.0 if rng.random() < 0.5 else -1.0
            self.ruin_entry(rng, "B1_Facade1St_" + self.ab(rng), *world(0.0, side * (PLOT_FRONTAGE / 2.0 - 30.0)),
                            yaw + side * math.pi / 2, kind)
        e = self.ruin_entry(rng, "B8_DebrisBed", cx, cy, yaw, kind)
        key = "B_PLOT" if top > 1 else "B_PLOT_STUB"
        if key in self.foot_table and kind != "backdrop":
            bucket = rng.randrange(4)
            for it in self.foot_table[key]["footprints"]:
                self.feet.append([it["mesh"], round(cx + it["x"] * cu - it["y"] * su, 1),
                                  round(cy + it["x"] * su + it["y"] * cu, 1), e["z"],
                                  round((math.degrees(yaw) + it["yaw"]) % 360.0, 2), 1.0, bucket])
        self.claim(cx, cy, hu, hv, yaw)
        if kind != "backdrop":
            self.plot_list.append((cx, cy, yaw, hu, hv))
        return True

    def pick(self, rng, kind):
        ab = self.ab(rng)
        r = rng.random()
        if kind == "rough":
            return ("E6_HeapFin_" if r < 0.55 else "E4_StubRing_") + ab
        if kind == "rock":
            return "E2_Courtyard" if r < 0.5 else "E5_Shell1St_" + ab
        if kind == "fields":
            return "E7_HalfHouse_" + ab
        if r < 0.08:
            return "E2_Courtyard"
        if r < 0.38:
            return "E5_Shell1St_" + ab
        if r < 0.70:
            return "E7_HalfHouse_" + ab
        if r < 0.86:
            return "E6_HeapFin_" + ab
        return "E4_StubRing_" + ab

    def fill_block(self, rng, poly, kind, backdrop=False):
        poly = np.asarray(poly, float)
        cen = poly.mean(axis=0)
        n = len(poly)
        placed = 0
        tag = "backdrop" if backdrop else kind
        e1_left = 1
        if kind in ("town", "rock"):
            for i in range(n):
                if rng.random() > (0.5 if kind == "town" else 0.8):
                    continue
                p = poly[i]
                inward = cen - p
                inward /= np.linalg.norm(inward)
                piece = "E1_CornerTower" if (e1_left > 0 and (kind == "rock" or rng.random() < 0.5)) else "B5_CornerL"
                if piece == "E1_CornerTower":
                    e1_left -= 1
                hx, hy, _, _ = KIT[piece]
                f = p + inward * (math.hypot(hx, hy) * 0.95)
                yaw = math.atan2(-inward[1], -inward[0])
                if self.ruin(rng, piece, f[0], f[1], yaw, tag):
                    placed += 1
        for i in range(n):
            a, b = poly[i], poly[(i + 1) % n]
            t = b - a
            L = float(np.linalg.norm(t))
            t /= L
            nrm = np.array([t[1], -t[0]])
            if np.dot(nrm, (a + b) / 2.0 - cen) < 0:
                nrm = -nrm
            yaw = math.atan2(nrm[1], nrm[0])
            s = rng.uniform(100.0, 600.0)
            fails = 0
            while s < L - 300.0 and fails < 10:
                if kind in ("town", "rock") and rng.random() < (0.45 if kind == "town" else 0.6) and \
                        s + PLOT_FRONTAGE + 240.0 < L - 100.0:
                    hu, hv = PLOT_DEPTH / 2.0 + 280.0, PLOT_FRONTAGE / 2.0 + 120.0
                    f = a + t * (s + hv) - nrm * (hu + 60.0)
                    top = rng.choice([1, 2, 2, 3, 3, 3])
                    if self.plot(rng, f[0], f[1], yaw, tag, top=top):
                        placed += 1
                        s += 2 * hv + rng.uniform(80.0, 400.0)
                        continue
                piece = self.pick(rng, kind)
                hx, hy, _, _ = KIT[piece]
                if s + 2 * hy > L - 100.0:
                    piece = "E7_HalfHouse_" + self.ab(rng)
                    hx, hy, _, _ = KIT[piece]
                    if s + 2 * hy > L - 100.0:
                        break
                f = a + t * (s + hy) - nrm * (hx + 60.0)
                if self.ruin(rng, piece, f[0], f[1], yaw, tag):
                    placed += 1
                    s += 2 * hy + rng.uniform(80.0, 450.0)
                else:
                    fails += 1
                    s += 220.0
        # the block's inside: more shells and heaps where the ring left room
        lo, hi = poly.min(axis=0), poly.max(axis=0)
        path = Polygon(poly)
        for _ in range(14 if kind in ("town", "rock") else 6):
            q = (rng.uniform(lo[0], hi[0]), rng.uniform(lo[1], hi[1]))
            if not path.contains(Point(q)):
                continue
            piece = self.pick(rng, kind) if kind in ("town", "rock") else "E6_HeapFin_" + self.ab(rng)
            hx, hy, _, _ = KIT[piece]
            if self.ruin(rng, piece, q[0], q[1], rng.choice([0, 0.5, 1, 1.5]) * math.pi + rng.uniform(-0.1, 0.1),
                         tag):
                placed += 1
        if backdrop:
            return placed
        heaps = {"town": 2, "rough": 5, "rock": 1, "fields": 1}[kind]
        for _ in range(heaps):
            q = cen + np.array([rng.uniform(-0.3, 0.3), rng.uniform(-0.3, 0.3)]) * (poly.max(axis=0) - poly.min(axis=0))
            self.heap(rng, q[0], q[1], large=kind == "rough")
        if kind == "fields":
            for _ in range(4):
                q = cen + np.array([rng.uniform(-0.4, 0.4), rng.uniform(-0.4, 0.4)]) * (poly.max(axis=0) - poly.min(axis=0))
                self.tree(rng, q[0], q[1])
        return placed

    def actor(self, rng, label, folder, x, y, yaw, bp, scale=1.0, tint=False, dz=0.0, z=None, extra=None):
        sc = list(scale) if isinstance(scale, (list, tuple)) else [scale, scale, scale]
        e = {"label": label, "folder": folder, "x": round(float(x), 1), "y": round(float(y), 1),
             "z": round(float(self.z(x, y) if z is None else z) + dz, 1), "yaw": round(float(yaw) % 360.0, 2),
             "scale": [round(float(v), 3) for v in sc], "bp": bp}
        if tint:
            e["tint"] = rng.randrange(4)
        if extra:
            e.update(extra)
        self.actors.append(e)
        return e

    def mesh(self, label, folder, path, x, y, yaw, scale=1.0, z=None, dz=0.0, pitch=0.0, roll=0.0, collision=True,
             nav=True, seat="pivot", fit=None, mat=None, cpd=None):
        sc = list(scale) if isinstance(scale, (list, tuple)) else [scale, scale, scale]
        e = {"label": label, "folder": folder, "mesh": path, "x": round(float(x), 1), "y": round(float(y), 1),
             "z": round(float(self.z(x, y) if z is None else z) + dz, 1), "yaw": round(float(yaw) % 360.0, 2),
             "pitch": round(pitch, 2), "roll": round(roll, 2), "scale": [round(float(v), 4) for v in sc],
             "collision": collision, "nav": nav, "seat": seat}
        if fit:
            e["fit"] = fit
        if mat:
            e["mat"] = mat
        if cpd:
            e["cpd"] = cpd
        self.meshes.append(e)
        return e

    def heap(self, rng, x, y, large=False, check=True):
        key = rng.choice(["Collapse_L", "Collapse_S"] if large else ["Brick", "Block", "Concrete_A", "Concrete_B",
                                                                    "Concrete_C", "Collapse_S"])
        if check and not self.rect_ok(x, y, 450.0, 450.0, 0.0):
            return False
        s = rng.uniform(0.85, 1.15)
        self.actor(rng, "Heap_%s_%04d" % (key, len(self.actors)), "Cover/Heaps", x, y, rng.uniform(0, 360),
                   HEAP + key, scale=s, tint=True, dz=-5.0)
        self.claim(x, y, 320.0, 320.0, 0.0)
        return True

    def tree(self, rng, x, y, willow=None, check=True):
        if check and not self.rect_ok(x, y, 120.0, 120.0, 0.0, allow_special=True):
            return False
        willow = (rng.random() < 0.25) if willow is None else willow
        s = rng.uniform(0.58, 0.85)                       # r2: at 0.85-1.25 they splayed 15 m wide
        self.actor(rng, "Tree_%04d" % len(self.actors), "Trees", x, y, rng.uniform(0, 360),
                   DEAD_WILLOW if willow else DEAD_TREE, scale=s, dz=-10.0)
        self.claim(x, y, 120.0, 120.0, 0.0)
        return True

    def decal(self, rng, mat, x, y, size, kind, yaw=None, sort=1, color=None, size2=None, depth=None):
        if self.water_poly.buffer(150.0).contains(Point(x, y)):
            return
        e = {"mat": mat, "x": round(float(x), 1), "y": round(float(y), 1), "z": round(self.z(x, y), 1),
             "yaw": round(rng.uniform(0, 360) if yaw is None else yaw % 360.0, 1), "size": round(float(size), 1),
             "kind": kind, "sort": sort}
        if color:
            e["color"] = color
        if size2:
            e["size2"] = round(float(size2), 1)
        if depth:
            e["depth"] = float(depth)
        self.decals.append(e)

    @staticmethod
    def rub_color(rng, g=None, a=None):
        """The rubble decals' tint vector: grey level in G, a mirror flip in B, opacity in A."""
        return [1.0, round(g if g is not None else rng.uniform(0.7, 0.9), 3), 0.0 if rng.random() < 0.5 else 1.0,
                round(a if a is not None else rng.uniform(0.8, 1.0), 3)]

    def strip(self, rng, mat, x, y, along, long_, short, kind, sort=3, depth=None, jitter=10.0):
        """r5: a long decal laid along a world direction (deg from +X): the decal's 'size' axis lies at yaw + 90."""
        self.decal(rng, mat, x, y, long_, kind, yaw=along - 90.0 + rng.gauss(0.0, jitter), sort=sort,
                   color=self.rub_color(rng) if mat.startswith(RUB) else None, size2=short, depth=depth)

    def chunk(self, rng, mesh, x, y, yaw, scale, dz=0.0, pitch=0.0, roll=0.0):
        """r5: a small instanced prop (no collision, no navigation): rubble chunks, planks, casks."""
        if self.water_poly.buffer(200.0).contains(Point(x, y)):
            return False
        self.chunks.append({"mesh": mesh, "x": round(float(x), 1), "y": round(float(y), 1),
                            "z": round(self.z(x, y) + dz, 1), "yaw": round(float(yaw) % 360.0, 1),
                            "pitch": round(float(pitch), 1), "roll": round(float(roll), 1), "scale": round(float(scale), 3)})
        return True

    def rubble(self, rng, cell, x, y, yaw, s, kind, g=None, a=None):
        self.decal(rng, RUB + RUBN[cell], x, y, 400.0 * s, kind, yaw, sort=3, color=self.rub_color(rng, g, a))

    # ---- dressing ------------------------------------------------------------------------------------------------------
    def build_dress(self):
        self.foot_table = json.load(open(FOOT_TABLE))["pieces"]
        self.setup_clearance()
        # the designed pieces first (they claim their ground), then the generic city
        self.church()
        self.graveyard()
        self.mine()
        self.dom()
        self.museum()
        self.island_cover()
        self.brewery()
        self.quay()
        self.tram_depot()
        self.wrecks()
        self.bunker()
        self.blocks()
        self.terraces()
        self.bridgeheads()
        self.street_fronts()
        self.gardens()
        self.backdrop()
        self.trees()
        self.crater_decals()
        self.street_decals()
        self.lots()
        self.ruin_decals()
        self.lane_list = self.lanes()         # r5: trimmed at junctions; fills self.mouths for the junction decals
        self.junction_decals()
        self.rail_crossings()
        # the south half (and half of the centre) is done: turn it round
        self.actors += [turn(e) for e in list(self.actors)]
        self.meshes += [turn(e) for e in list(self.meshes)]
        self.decals += [turn(e) for e in list(self.decals)]
        self.stones += [turn(e) for e in list(self.stones)]
        self.chunks += [turn(e) for e in list(self.chunks)]
        self.ruins += [turn(e) for e in list(self.ruins)]
        self.feet += [[f[0], -f[1], -f[2], f[3], round((f[4] + 180.0) % 360.0, 2), f[5], f[6]] for f in list(self.feet)]
        for coll in (self.actors, self.meshes, self.decals, self.stones, self.chunks, self.ruins):
            for e in coll:
                if "z" in e and not e.get("z_fixed"):
                    e["z"] = round(self.z(e["x"], e["y"]) + e.get("dz_keep", 0.0), 1) if e.get("rez") else e["z"]
        print("dress: ruins %d, feet %d, actors %d, meshes %d, stones %d, chunks %d, decals %d" % (
            len(self.ruins), len(self.feet), len(self.actors), len(self.meshes), len(self.stones), len(self.chunks),
            len(self.decals)))

    def blocks(self):
        for r in self.spec.regions:
            if not r.id.startswith("blk_") or not r.id.endswith("_s") or r.id in BREW_SITE or r.id in TERRACE_BLOCKS:
                continue
            rng = random.Random("blk:" + r.id)
            self.fill_block(rng, r.geom.pts, r.kind)

    # ---- r7: the SE town as terraces on a back-street grid ------------------------------------------------------
    TERRACE_ROWS = {"A": (-30300.0, -26575.0), "B": (-25675.0, -21850.0), "C": (-20950.0, -17100.0)}
    TERRACE_COLS = {1: (2400.0, 5450.0), 2: (6350.0, 9500.0), 3: (10400.0, 13450.0), 4: (14350.0, 17250.0)}
    TERRACE_CELLS = {"blk_4_s": ("A", 1), "blk_5_s": ("A", 2), "blk_6_s": ("A", 3), "blk_7_s": ("A", 4),
                     "blk_12_s": ("B", 1), "blk_13_s": ("B", 2), "blk_14_s": ("B", 3), "blk_16_s": ("C", 1)}

    def house_plot(self, rng, cx, cy, yaw, top):
        """plot() without its street margins and checks (the terrace places and claims its own exact rects)."""
        cu, su = math.cos(yaw), math.sin(yaw)

        def world(u, v):
            return cx + u * cu - v * su, cy + u * su + v * cu

        if top <= 1:
            front, back = "B6_Stub_" + self.ab(rng), "B6_Stub_" + self.ab(rng)
        elif top == 2:
            front = "B2_Facade2St_" + self.ab(rng)
            back = "B2_Facade2St_" + self.ab(rng) if rng.random() < 0.5 else "B6_Stub_" + self.ab(rng)
        else:
            front = "B3_Facade4St" if rng.random() < 0.45 else "B2_Facade2St_" + self.ab(rng)
            back = "B4_Firewall" if rng.random() < 0.55 else "B2_Facade2St_" + self.ab(rng)
        self.ruin_entry(rng, front, *world(PLOT_DEPTH / 2.0, 0.0), yaw, "terrace")
        if rng.random() < 0.85:
            self.ruin_entry(rng, back, *world(-PLOT_DEPTH / 2.0, 0.0), yaw + math.pi, "terrace")
        side = 1.0 if rng.random() < 0.5 else -1.0                       # a party wall on one side, sometimes both
        for sd in ((side,) if rng.random() < 0.6 else (side, -side)):
            self.ruin_entry(rng, "B1_Facade1St_" + self.ab(rng), *world(0.0, sd * (PLOT_FRONTAGE / 2.0 - 30.0)),
                            yaw + sd * math.pi / 2, "terrace")
        e = self.ruin_entry(rng, "B8_DebrisBed", cx, cy, yaw, "terrace")
        key = "B_PLOT" if top > 1 else "B_PLOT_STUB"
        if key in self.foot_table:
            bucket = rng.randrange(4)
            for it in self.foot_table[key]["footprints"]:
                self.feet.append([it["mesh"], round(cx + it["x"] * cu - it["y"] * su, 1),
                                  round(cy + it["x"] * su + it["y"] * cu, 1), e["z"],
                                  round((math.degrees(yaw) + it["yaw"]) % 360.0, 2), 1.0, bucket])

    def kit_house(self, rng, piece, cx, cy, yaw):
        """an E-kit house whose footprint centre is (cx, cy), front (local +x) facing the street."""
        hx, hy, ox, oy = KIT[piece]
        ca, sa = math.cos(yaw), math.sin(yaw)
        px, py = cx - (ox * ca - oy * sa), cy - (ox * sa + oy * ca)
        self.ruin_entry(rng, piece, px, py, yaw, "terrace")
        if piece in self.foot_table:
            bucket = rng.randrange(4)
            for it in self.foot_table[piece]["footprints"]:
                self.feet.append([it["mesh"], round(px + it["x"] * ca - it["y"] * sa, 1),
                                  round(py + it["x"] * sa + it["y"] * ca, 1), round(self.z(px, py), 1),
                                  round((math.degrees(yaw) + it["yaw"]) % 360.0, 2), 1.0, bucket])

    def fence(self, rng, label, pts, gaps=()):
        """crushable wooden fence (BP_DestSpline_FarmFence) along a polyline, one spline point per 2.55 m piece;
        `gaps`: piece indices left out (gates, shell damage) - the line is split into separate fence actors there."""
        pts = [np.asarray(p, float) for p in pts]
        dense = [pts[0]]
        for a, b in zip(pts[:-1], pts[1:]):
            L = float(np.linalg.norm(b - a))
            k = max(1, int(round(L / FENCE_STEP)))
            dense += [a + (b - a) * (i / k) for i in range(1, k + 1)]
        runs, cur = [], [dense[0]]
        for i in range(1, len(dense)):
            if (i - 1) in gaps:
                if len(cur) >= 2:
                    runs.append(cur)
                cur = [dense[i]]
                continue
            cur.append(dense[i])
        if len(cur) >= 2:
            runs.append(cur)
        for k, run in enumerate(runs):
            self.actor(rng, "%s_%d_%04d" % (label, k, len(self.actors)), "Terraces/Fences", run[0][0], run[0][1], 0.0,
                       FENCE, extra={"pts": [[round(float(p[0]), 1), round(float(p[1]), 1)] for p in run]})
        return sum(len(r) - 1 for r in runs)

    def terraces(self):
        """r7 (owner): the SE town blocks (blk_4-7, 12-14, 16) were E1 corner towers turned 40 degrees with loose
        corner pieces round them. Now each block is two terraces facing the cross streets (along y), houses square to
        the street with alleys between them (4 m) and now and then an empty plot; behind each house a fenced back
        garden runs to the block's middle line (crushable farm fence, a gate into the alley or the next garden), with
        a dead tree, a bench, planks, dug-over dirt. Crushable poles line the back streets, about half of them lamps."""
        rng = random.Random(707)
        n = dict(houses=0, lots=0, gardens=0, fence_pieces=0, poles=0)
        for rid, (row, col) in self.TERRACE_CELLS.items():
            cx0, cx1 = self.TERRACE_ROWS[row]
            cy0, cy1 = self.TERRACE_COLS[col]
            mid = (cy0 + cy1) / 2.0
            self.terrace_rects.append((cx0, cx1, cy0, cy1))
            alleys = []
            for side in (-1.0, 1.0):                      # -1: the row on the south street (y0), facing -y
                front = cy0 if side < 0 else cy1
                inward = -side                            # +y for the y0 row
                yaw = math.atan2(side, 0.0)               # facing the street: -y or +y
                depth_mid = abs(mid - front)
                # slots along x: frontage widths and alley gaps; 2 or 3 houses, else an empty garden plot
                L = cx1 - cx0
                slots, a = [], cx0
                while a < cx1 - 600.0:
                    left = cx1 - a
                    r = rng.random()
                    if left >= 1250.0 and r < 0.5:
                        w, kind = 1200.0, rng.choice(["plot3", "plot2", "plot2", "shell", "plot1"])
                    elif left >= 900.0 and r < 0.8:
                        w, kind = 850.0, "half"
                    elif left >= 900.0:
                        w, kind = min(left, rng.choice([900.0, 1200.0])), "lot"
                    else:
                        w, kind = left, "lot"
                    slots.append((a, a + w, kind))
                    a += w + rng.choice([350.0, 400.0, 450.0])
                # never two empty plots side by side; at least two houses per row
                for i in range(1, len(slots)):
                    if slots[i][2] == "lot" and slots[i - 1][2] == "lot":
                        slots[i] = (slots[i][0], slots[i][1], "half" if slots[i][1] - slots[i][0] >= 850.0 else "lot")
                alleys += [(slots[i][1] + slots[i + 1][0]) / 2.0 for i in range(len(slots) - 1)]
                for i, (a0, a1, kind) in enumerate(slots):
                    w = a1 - a0
                    xc = (a0 + a1) / 2.0
                    if kind == "lot":
                        depth = 0.0
                    elif kind == "half":
                        depth = 2 * KIT["E7_HalfHouse_A"][0]
                        piece = "E7_HalfHouse_" + self.ab(rng)
                        self.kit_house(rng, piece, xc, front + inward * depth / 2.0, yaw)
                    elif kind == "shell":
                        depth = 2 * KIT["E5_Shell1St_A"][0]
                        self.kit_house(rng, "E5_Shell1St_" + self.ab(rng), xc, front + inward * depth / 2.0, yaw)
                    else:
                        depth = PLOT_DEPTH + 60.0
                        self.house_plot(rng, xc, front + inward * depth / 2.0, yaw, int(kind[-1]))
                    if kind != "lot":
                        n["houses"] += 1
                        self.claim(xc, front + inward * depth / 2.0, w / 2.0 + 20.0, depth / 2.0 + 20.0, 0.0)
                    else:
                        n["lots"] += 1
                    # the garden behind (or the whole plot for a lot): fences on both sides and, for a lot, the street
                    g0 = front + inward * (depth + 60.0)
                    g1 = mid - inward * 30.0
                    gd = abs(g1 - g0)
                    if gd < 250.0:
                        continue
                    lab = "Fence_%s_%s%d" % (rid[:-2], "s" if side < 0 else "n", i)
                    xa, xb = a0 - 40.0, a1 + 40.0
                    gate_side = rng.choice([0, 1])
                    for k, xx in enumerate((xa, xb)):
                        pts = [(xx, g0), (xx, g1)]
                        m = max(1, int(round(gd / FENCE_STEP)))
                        gaps = {rng.randrange(m)} if (k == gate_side and m >= 2) else set()
                        if rng.random() < 0.12 and m >= 3:            # a piece knocked out
                            gaps.add(rng.randrange(m))
                        n["fence_pieces"] += self.fence(rng, lab + "_%d" % k, pts, gaps)
                    if kind == "lot":                                 # the street side of an empty plot, with a gate
                        m = max(1, int(round((xb - xa) / FENCE_STEP)))
                        n["fence_pieces"] += self.fence(rng, lab + "_f", [(xa, g0), (xb, g0)],
                                                        {m // 2} if m >= 2 else set())
                    gc = ((xa + xb) / 2.0, (g0 + g1) / 2.0)
                    self.garden_rects.append((gc[0], gc[1], (xb - xa) / 2.0, gd / 2.0, 0.0))
                    self.claim(gc[0], gc[1], (xb - xa) / 2.0, gd / 2.0, 0.0)
                    n["gardens"] += 1
                    # inside: a dead tree, a bench, planks, dug-over ground
                    if rng.random() < 0.5 and w >= 700.0 and gd >= 450.0:
                        self.tree(rng, gc[0] + rng.uniform(-0.25, 0.25) * w, gc[1] + rng.uniform(-0.2, 0.2) * gd,
                                  check=False)
                    if rng.random() < 0.3:
                        q = (gc[0] + rng.uniform(-0.3, 0.3) * w, g1 + inward * -110.0)
                        self.mesh(lab + "_Bench", "Terraces/Props", GARDEN_BENCH, q[0], q[1],
                                  rng.uniform(-20, 20) + (0.0 if side < 0 else 180.0), collision=False, nav=False,
                                  seat="base", pitch=rng.choice([0.0, 0.0, 75.0]))
                    for _ in range(rng.randint(0, 2)):
                        q = (gc[0] + rng.uniform(-0.4, 0.4) * w, gc[1] + rng.uniform(-0.4, 0.4) * gd)
                        self.chunk(rng, rng.choice(PLANKS), q[0], q[1], rng.uniform(0, 360), 1.0, dz=4.0, pitch=90.0)
                    self.decal(rng, rng.choice(DIRT_DECALS), gc[0], gc[1], min(w, gd) * 0.85, "garden", sort=1)
            # the middle line: one shared back fence along the block, a gate opposite each alley now and then
            m = max(1, int(round((cx1 - cx0 + 80.0) / FENCE_STEP)))          # as fence() splits the line
            gaps = {g for g in range(m) if rng.random() < 0.08}
            for ax in alleys:                      # a gate where every alley meets the back fence: alleys go through
                gaps.add(min(m - 1, max(0, int((ax - (cx0 - 40.0)) / ((cx1 - cx0 + 80.0) / m)))))
            n["fence_pieces"] += self.fence(rng, "Fence_%s_mid" % rid[:-2], [(cx0 - 40.0, mid), (cx1 + 40.0, mid)], gaps)
            self.claim((cx0 + cx1) / 2.0, mid, (cx1 - cx0) / 2.0, 60.0, 0.0)
        # poles along the back streets (both sides, staggered), off the junctions and the house fronts
        streets = [(sid, np.asarray(pts, float)) for sid, pts, _ in BACKSTREETS]
        prng = random.Random(709)
        for sid, pts in streets:
            a, b = pts[0], pts[-1]
            L = float(np.linalg.norm(b - a))
            t = (b - a) / L
            nrm = np.array([-t[1], t[0]])
            s = prng.uniform(600.0, 1200.0)
            side = 1.0
            while s < L - 400.0:
                p = a + t * s
                near_junction = any(dist_to_polyline(p[None, :], o)[0] < 900.0 for oid, o in streets if oid != sid) or \
                    any(dist_to_polyline(p[None, :], np.asarray(self.spec.by_id[r].pts, float))[0] < 1500.0
                        for r in ("east_s", "flank_w_s"))
                if not near_junction:
                    q = p + nrm * side * (BACKSTREET_W / 2.0 + 70.0)
                    r = prng.random()
                    acc = 0.0
                    for bp, w in POLES:
                        acc += w
                        if r <= acc:
                            break
                    self.actor(prng, "Pole_%s_%03d" % (sid, n["poles"]), "Terraces/Poles", q[0], q[1],
                               math.degrees(math.atan2(-nrm[1] * side, -nrm[0] * side)), bp)
                    n["poles"] += 1
                    side = -side
                s += prng.uniform(1800.0, 2500.0)
        print("terraces (half): %s" % n)

    # ---- r6: walled gardens -------------------------------------------------------------------------------------
    def pad_union(self):
        polys = []
        for f in self.feet:
            box_ = FOOT_BOX.get(f[0])
            if not box_:
                continue
            x0, y0, x1, y1 = box_
            ca, sa = math.cos(math.radians(f[4])), math.sin(math.radians(f[4]))
            polys.append(Polygon([(f[1] + x * ca - y * sa, f[2] + x * sa + y * ca)
                                  for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]))
        return unary_union(polys) if polys else Polygon()

    def garden_piece(self, rng, label, piece, c, yaw_deg):
        kind = "pier" if piece.startswith("Pier") else "long" if "Long" in piece else "run"
        hx, hy, ox = GARDEN_BLOCK[kind]
        ca, sa = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
        shade = rng.uniform(0.6, 0.78)                     # r6 look check: 0.72-0.9 read paler than the ruins
        warm = rng.uniform(0.0, 0.05)
        self.actor(rng, "%s_%04d" % (label, len(self.actors)), "Gardens/Walls", c[0], c[1], yaw_deg, GARDEN + piece,
                   extra={"cpd": [round(shade + warm, 3), round(shade, 3), round(shade - warm, 3),
                                  round(rng.uniform(0.8, 1.3), 3)],
                          "block": [hx, hy, round(float(c[0] + ox * ca), 1), round(float(c[1] + ox * sa), 1)],
                          "garden": kind})

    def garden_run(self, rng, label, p0, p1, height, gaps=(), pier_start=False):
        """Wall from p0 to p1 (a multiple of 4 m). Every piece's pilaster lands on the next 4 m mark, so a 4 m mark
        always has a pilaster (T-walls join there). Two whole 4 m slots become one 8 m piece now and then. `gaps`:
        slot indices left open (gates, missing pieces); the far jamb of a gap gets a pier."""
        p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
        L = float(np.linalg.norm(p1 - p0))
        t = (p1 - p0) / L
        yaw = math.degrees(math.atan2(t[1], t[0]))
        n = int(round(L / GARDEN_RUN))
        count = 0
        if pier_start:
            self.garden_piece(rng, label, "Pier_" + height, p0, yaw)
            count += 1
        k = 0
        while k < n:
            if k in gaps:
                if k + 1 < n and (k + 1) not in gaps:
                    self.garden_piece(rng, label, "Pier_" + height, p0 + t * GARDEN_RUN * (k + 1), yaw)
                    count += 1
                k += 1
                continue
            if k + 1 < n and (k + 1) not in gaps and rng.random() < 0.6:
                self.garden_piece(rng, label, height + "Long_A", p0 + t * GARDEN_RUN * (k + 1), yaw)
                k += 2
            else:
                self.garden_piece(rng, label, "%s_%s" % (height, "B" if rng.random() < 0.3 else "A"),
                                  p0 + t * GARDEN_RUN * (k + 0.5), yaw)
                k += 1
            count += 1
        return count

    def garden_yard(self, rng, label, base, out, along, D, W, height, n, dividers=(), gate_rule="one"):
        """A walled yard: base = the middle of its open side (toward the ruin), out = away from the ruin. Side walls
        c0->c1 and c2->c3, the back wall c1->c2 with a gate per section; `dividers`: 4 m marks on the back wall where
        a low cross wall runs back toward the ruin (row yards)."""
        c0 = base - along * (W / 2.0)
        c1 = c0 + out * D
        c2 = c1 + along * W
        c3 = base + along * (W / 2.0)
        m, nb = int(round(D / GARDEN_RUN)), int(round(W / GARDEN_RUN))
        side_gap = lambda: {rng.randrange(m)} if (m > 1 and rng.random() < 0.15) else set()
        n["pieces"] += self.garden_run(rng, label + "_A", c0, c1, height, gaps=side_gap(), pier_start=True)
        marks = sorted(set(dividers))
        bounds = [0] + marks + [nb]
        gates = set()
        for a, b in zip(bounds[:-1], bounds[1:]):
            slots = [g for g in range(a, b) if g not in (a, b - 1) or b - a <= 2]
            slots = [g for g in slots if g not in marks and g + 1 not in marks] or ([] if b - a < 2 else [a])
            if slots and (gate_rule == "one" or rng.random() < 0.8):
                gates.add(rng.choice(slots))
            if b - a >= 4 and rng.random() < 0.2:          # now and then a shell has taken a piece out
                gates.add(rng.randrange(a, b))
        n["pieces"] += self.garden_run(rng, label + "_B", c1, c2, height, gaps=gates)
        n["pieces"] += self.garden_run(rng, label + "_C", c2, c3, height, gaps=side_gap())
        for k in marks:
            start = c1 + along * GARDEN_RUN * k
            n["pieces"] += self.garden_run(rng, label + "_D%d" % k, start, start - out * D,
                                           "Low" if (height == "Low" or rng.random() < 0.5) else "Med")
        n["low" if height == "Low" else "court"] += 1
        gyaw = math.atan2(out[1], out[0])
        mid = base + out * (D / 2.0)
        self.claim(mid[0], mid[1], D / 2.0 + 40.0, W / 2.0 + 40.0, gyaw)
        self.garden_rects.append((float(mid[0]), float(mid[1]), D / 2.0, W / 2.0, gyaw))
        # inside each section: a tree, a bench, planks, garden dirt
        edges = [0] + marks + [nb]
        for a, b in zip(edges[:-1], edges[1:]):
            sm = (a + b) / 2.0 * GARDEN_RUN - W / 2.0
            sw = (b - a) * GARDEN_RUN
            q0 = mid + along * sm
            if rng.random() < 0.55 and sw >= 600.0:
                q = q0 + out * rng.uniform(-0.2, 0.2) * D + along * rng.uniform(-0.25, 0.25) * sw
                self.tree(rng, q[0], q[1], check=False)
                n["trees"] += 1
            if rng.random() < 0.25:
                q = q0 + out * (D / 2.0 - 110.0) + along * rng.uniform(-0.3, 0.3) * sw
                self.mesh(label + "_Bench%d" % a, "Gardens/Props", GARDEN_BENCH, q[0], q[1],
                          math.degrees(gyaw) + 90.0 + rng.uniform(-20, 20), collision=False, nav=False, seat="base",
                          pitch=rng.choice([0.0, 0.0, 75.0]))
                n["benches"] += 1
            for _ in range(rng.randint(0, 2)):
                q = q0 + out * rng.uniform(-0.4, 0.4) * D + along * rng.uniform(-0.4, 0.4) * sw
                self.chunk(rng, rng.choice(PLANKS), q[0], q[1], rng.uniform(0, 360), 1.0, dz=4.0, pitch=90.0)
            self.decal(rng, rng.choice(DIRT_DECALS), q0[0], q0[1], min(D, sw) * 0.85, "garden", sort=1)

    def garden_fits(self, base, out, along, D, W, pads):
        mid = base + out * (D / 2.0)
        if not self.rect_ok(mid[0], mid[1], D / 2.0 + 70.0, W / 2.0 + 70.0, math.atan2(out[1], out[0])):
            return False
        c0 = base - along * (W / 2.0)
        ring = Polygon([tuple(c0), tuple(c0 + out * D), tuple(c0 + out * D + along * W), tuple(base + along * (W / 2.0))])
        return not ring.exterior.buffer(60.0).intersects(pads)

    def plot_rows(self):
        """Street-front / block-edge plots side by side (same facing, frontages within 7 m) grouped into rows."""
        plots = [p for p in self.plot_list if self.half(p[0], p[1])]
        parent = list(range(len(plots)))

        def find(i):
            while parent[i] != i:
                parent[i] = parent[parent[i]]
                i = parent[i]
            return i
        for i, a in enumerate(plots):
            fa, la = np.array([math.cos(a[2]), math.sin(a[2])]), np.array([-math.sin(a[2]), math.cos(a[2])])
            for j in range(i + 1, len(plots)):
                b = plots[j]
                if abs((a[2] - b[2] + math.pi) % (2 * math.pi) - math.pi) > 0.06:
                    continue
                d = np.array([b[0] - a[0], b[1] - a[1]])
                if abs(d @ fa) < 250.0 and abs(d @ la) < PLOT_FRONTAGE + 700.0:
                    parent[find(i)] = find(j)
        groups = {}
        for i in range(len(plots)):
            groups.setdefault(find(i), []).append(plots[i])
        return list(groups.values())

    def gardens(self):
        """r6 (owner: low to medium cover walls round parts of the ruins, gardens that organise them; medium-tank
        crushable, procedurally destructible): walled yards behind the ruins, built from 4 m / 8 m garden wall pieces
        (Berlin/GardenWalls, fence breach system: medium + heavy tanks of any side cut through, shells hole them,
        killed pieces crumble in place).
        - Rows: plots side by side along a street share one yard strip behind them: back wall along the whole row,
          low cross walls between the plots, a gate per yard. The street side stays open (the ruins close it).
        - Singles: a three-sided yard behind or beside a shell or a lone plot.
        Low walls (1.2 m, crouch cover) or courtyard walls (1.9 m, standing cover at ends and gates). Inside:
        scrub ground (build_layers), dead trees, benches, planks."""
        rng = random.Random(601)
        pads = self.pad_union().buffer(60.0)
        n = dict(rows=0, row_plots=0, singles=0, pieces=0, low=0, court=0, trees=0, benches=0)
        used = set()
        rows = sorted(self.plot_rows(), key=len, reverse=True)
        for full_row in rows:
            if len(full_row) < 2:
                continue
            yaw = full_row[0][2]
            fwd, left = np.array([math.cos(yaw), math.sin(yaw)]), np.array([-math.sin(yaw), math.cos(yaw)])
            ref = np.array(full_row[0][:2])
            full_row = sorted(full_row, key=lambda p: float((np.array(p[:2]) - ref) @ left))
            # the whole row first, then shorter runs of neighbours where a claim or the canal is in the way
            windows = [full_row[i:i + k] for k in range(len(full_row), 1, -1) for i in range(len(full_row) - k + 1)]
            for row in windows:
                if n["rows"] >= GARDEN_ROWS or any((p[0], p[1]) in used for p in row):
                    continue
                s = [float((np.array(p[:2]) - ref) @ left) for p in row]
                u0 = float(np.mean([(np.array(p[:2]) - ref) @ fwd for p in row]))
                lo, hi = s[0] - PLOT_FRONTAGE / 2.0, s[-1] + PLOT_FRONTAGE / 2.0
                W = math.ceil((hi - lo - 100.0) / GARDEN_RUN) * GARDEN_RUN
                smid = (lo + hi) / 2.0
                placed = False
                for D in ((1200.0, 800.0) if rng.random() < 0.6 else (800.0,)):
                    for gap0 in (140.0, 320.0):
                        base = ref + fwd * (u0 - PLOT_DEPTH / 2.0 - 280.0 - gap0) + left * smid
                        if not self.garden_fits(base, -fwd, left, D, W, pads):
                            continue
                        marks = []
                        for a, b in zip(s[:-1], s[1:]):
                            k = int(round(((a + b) / 2.0 - (smid - W / 2.0)) / GARDEN_RUN))
                            if 0 < k < int(round(W / GARDEN_RUN)) and rng.random() < 0.8:
                                marks.append(k)
                        self.garden_yard(rng, "GardenRow_%02d" % n["rows"], base, -fwd, left, D, W,
                                         "Med" if rng.random() < 0.5 else "Low", n, dividers=marks, gate_rule="each")
                        n["rows"] += 1
                        n["row_plots"] += len(row)
                        used.update((p[0], p[1]) for p in row)
                        placed = True
                        break
                    if placed:
                        break
        cands = [(cx, cy, yaw, hu - 280.0, hv - 120.0) for cx, cy, yaw, hu, hv in self.plot_list
                 if (cx, cy) not in used and self.half(cx, cy)]
        for e in self.ruins:
            if e["kind"] == "backdrop" or e["piece"] not in KIT or e["piece"].startswith(("E1", "E6")):
                continue
            hx, hy, ox, oy = KIT[e["piece"]]
            yaw = math.radians(e["yaw"])
            ca, sa = math.cos(yaw), math.sin(yaw)
            cands.append((e["x"] + ox * ca - oy * sa, e["y"] + ox * sa + oy * ca, yaw, hx, hy))
        rng.shuffle(cands)
        for cx, cy, yaw, hx, hy in cands:
            if n["singles"] >= GARDEN_SINGLES:
                break
            if not self.half(cx, cy):
                continue
            fwd, left = np.array([math.cos(yaw), math.sin(yaw)]), np.array([-math.sin(yaw), math.cos(yaw)])
            sides = [(-fwd, left, hx, hy)] + [(left * sg, fwd * sg, hy, hx) for sg in ((1, -1) if rng.random() < .5 else (-1, 1))]
            done = False
            for out, along, depth_half, width_half in sides:
                D = rng.choice([800.0, 1200.0, 1200.0])
                W = max(800.0, min(2000.0, round((2.0 * width_half + rng.uniform(0.0, 500.0)) / GARDEN_RUN) * GARDEN_RUN))
                for gap0 in (140.0, 280.0, 440.0):
                    base = np.array([cx, cy]) + out * (depth_half + gap0)
                    if self.garden_fits(base, out, along, D, W, pads):
                        self.garden_yard(rng, "Garden_%02d" % n["singles"], base, out, along, D, W,
                                         "Low" if rng.random() < 0.55 else "Med", n)
                        n["singles"] += 1
                        done = True
                        break
                if done:
                    break
        print("gardens (half): %s" % n)

    def backdrop(self):
        rng = random.Random(4100)
        sp = self.spec
        step_x, step_y = 4600.0 + 1300.0, 3600.0 + 1300.0
        lim = SIZE / 2.0 - 900.0
        count = 0
        x = -lim
        while x <= 0.0:
            y = -lim
            while y <= lim:
                cx, cy = x + rng.uniform(-300, 300), y + rng.uniform(-300, 300)
                y += step_y
                if cx >= -100.0 or max(abs(cx) - sp.xmax, abs(cy) - sp.ymax) < 2800.0:
                    continue
                poly = [[cx + 2300, cy + 1800], [cx + 2300, cy - 1800], [cx - 2300, cy - 1800], [cx - 2300, cy + 1800]]
                count += self.fill_block(rng, poly, "town" if rng.random() < 0.7 else "rough", backdrop=True)
            x += step_x
        print("backdrop ruins %d (half)" % count)

    def church(self):
        rng = random.Random(15)
        S = CHURCH_SCALE
        nx, ny = NAVE_AT
        tx, ty = TOWER_AT
        cpd = [1.0, 0.9, 0.8, 0.7]
        self.actor(rng, "Church_Nave_S", "Church", nx, ny, 0.0, CH + "BP_Church_Nave", scale=S, extra={"cpd": cpd})
        self.actor(rng, "Church_Tower_S", "Church", tx, ty, 0.0, CH + "BP_Church_Tower", scale=S, extra={"cpd": cpd})
        hx = 1080.0 * S
        self.claim(nx, (TOWER_AT[1] - 1155 * S + NAVE_AT[1] + 3604 * S) / 2.0, hx + 200.0,
                   (NAVE_AT[1] + 3604 * S - TOWER_AT[1] + 1155 * S) / 2.0 + 200.0, 0.0)
        wall_h = 1229.0 * S
        k = 0
        pier_cpd = [0.8, 0.66, 0.58, 0.6]
        for xo in (-0.42 * hx, 0.42 * hx):
            for i in range(6):
                x = nx + xo
                y = ny - 1100.0 * S + 520.0 * S * i * 1.6
                if y > ny + 3000.0 * S:
                    break
                if k in (2, 7):
                    self.mesh("Church_PierStump_S_%02d" % k, "Church/Piers", COLUMNS[k % 2], x, y, 90.0,
                              fit={"xy": 100.0, "z": rng.uniform(100, 160)}, seat="base", mat=PIER_MAT, cpd=pier_cpd)
                    self.mesh("Church_PierFallen_S_%02d" % k, "Church/Piers", COLUMNS[k % 2], x, y + 180.0,
                              90.0 + rng.uniform(-8, 8), fit={"xy": 100.0, "z": rng.uniform(220, 260)}, pitch=-90.0,
                              dz=45.0, collision=False, nav=False, mat=PIER_MAT, cpd=pier_cpd)
                else:
                    f = rng.uniform(0.55, 0.7) if rng.random() < 0.75 else rng.uniform(0.3, 0.42)
                    self.mesh("Church_Pier_S_%02d" % k, "Church/Piers", COLUMNS[k % 2], x, y, 90.0,
                              fit={"xy": 100.0, "z": wall_h * f}, seat="base", roll=rng.uniform(-1.5, 1.5),
                              mat=PIER_MAT, cpd=pier_cpd)
                k += 1
        b8 = RUIN + "Blueprints/BP_BerlinRuin_B8_DebrisBed"
        for i, (rx, ry, yaw, sc) in enumerate(((-850.0, -800.0, 110.0, 0.45), (1100.0, -950.0, 250.0, 0.4))):
            self.actor(rng, "Church_SpireCone_S_%d" % i, "Church", tx + rx * S, ty + ry * S, yaw, b8, scale=sc, dz=-70.0)
        self.actor(rng, "Church_NaveRubble_S_0", "Church", nx - 300.0 * S, ny - 500.0 * S, 100.0, b8, scale=0.55,
                   dz=-30.0)
        inner = 289.0 * S / 0.85 - 30.0
        for i, yaw in enumerate((0.0, 90.0)):
            self.actor(rng, "Church_TowerFill_S_%d" % i, "Church", tx, ty, yaw, b8,
                       scale=[inner / 573.0, inner / 450.0, 1.4 - 0.3 * i], z=self.z(tx, ty) + 900.0 * S - 40.0 * i,
                       extra={"collision": False})
        for i, (path, rx, ry, yaw) in enumerate(((COVER + "10_MasonryBlock", 500.0, -1400.0, 0.0),
                                                 (COVER + "03_HeapChunk", -500.0, 600.0, 50.0),
                                                 (COVER + "10_MasonryBlock", 520.0, 1500.0, 100.0))):
            self.actor(rng, "Church_NaveCover_S_%d" % i, "Church", nx + rx * S, ny + ry * S, yaw, path, tint=True)
        for k in range(12):
            x = nx + rng.uniform(-0.8, 0.8) * hx
            y = ny + rng.uniform(-1700.0, 2800.0) * S
            cell = (8, 9, 12, 9, 8, 5, 12, 2)[k % 8]
            self.rubble(rng, cell, x, y, rng.uniform(0, 360), rng.uniform(0.9, 1.4), "church",
                        g=0.6 if cell in (8, 9) else None, a=0.95)
        for k in range(10):
            y = ny + (-2168.0 + (3063.0 + 2168.0) * (k + 0.5) / 10) * S
            side = 1 if k % 2 == 0 else -1
            self.rubble(rng, rng.choice([0, 1, 14, 7]), nx + side * (hx + rng.uniform(90, 220)), y,
                        (90.0 if side > 0 else 270.0) + rng.uniform(-25, 25), rng.uniform(0.7, 1.0), "church")

    def yard_gates(self):
        """r7: the larger yard has two long walks (south and north of the nave, along y) and two cross walks (along x,
        west of the tower and at the old cross walk); every wall has two gates, 7-9 m wide (they were 4.2 m, one per
        wall), so squads can walk in from any side."""
        x0, x1, y0, y1 = YARD
        hx = 1080.0 * CHURCH_SCALE
        walk_x = NAVE_AT[0] - hx - 300.0
        walk_x2 = NAVE_AT[0] + hx + 450.0
        cross_y, cross_y2 = -14800.0, -17800.0
        # the flank road (hq_a) cuts the yard's SW corner: a chamfer wall parallel to it, 6.5 m off its centreline
        road = LineString(self.smooth(np.asarray(self.spec.by_id["flank_w_s"].pts, float)))
        cut = road.buffer(YARD_ROAD_CLEAR, join_style=2)
        a_pt = LineString([(x0, y0), (x0, y1)]).difference(cut)
        b_pt = LineString([(x0, y0), (x1, y0)]).difference(cut)
        A = min((g for g in getattr(a_pt, "geoms", [a_pt])), key=lambda g: g.coords[0][1]).coords[0]
        B = min((g for g in getattr(b_pt, "geoms", [b_pt])), key=lambda g: g.coords[0][0]).coords[0]
        self.yard_poly = box(x0, y0, x1, y1).difference(cut)
        return (walk_x, walk_x2), (cross_y, cross_y2), {
            "N": ((x1, y0), (x1, y1), (TOWER_AT[1], -12900.0)),     # street side (north): the tower door, the east end
            "S": ((x0, A[1]), (x0, y1), (cross_y, cross_y2)),       # south wall: both cross walks
            "W": ((B[0], y0), (x1, y0), (walk_x, walk_x2)),         # west wall: both long walks
            "E": ((x0, y1), (x1, y1), (walk_x, walk_x2)),           # east wall
            "C": ((A[0], A[1]), (B[0], B[1]), ()),                  # chamfer along the flank road
        }

    def graveyard(self):
        rng = random.Random(41)
        walks_x, walks_y, sides = self.yard_gates()
        POST = 80.0
        n_wall = 0
        x0, x1, y0, y1 = YARD
        for key, (p0, p1, gates_at) in sides.items():
            yaw = math.degrees(math.atan2(p1[1] - p0[1], p1[0] - p0[0]))
            ln = math.dist(p0, p1)
            along_x = abs(p1[0] - p0[0]) > abs(p1[1] - p0[1])
            cuts = []
            for k, g_at in enumerate(gates_at):
                c = (g_at - p0[0]) if along_x else (g_at - p0[1])
                g = 900.0 if k == 0 else 720.0
                cuts.append((c - g / 2.0 - POST / 2.0, c + g / 2.0 + POST / 2.0))
            cuts.sort()
            spans, s0 = [], 0.0
            for a, b in cuts:
                spans.append((s0, a))
                s0 = b
            spans.append((s0, ln))
            for s0, s1 in spans:
                if s1 - s0 < 150.0:
                    continue
                n = max(1, int(round((s1 - s0) / 400.0)))
                seg = (s1 - s0) / n
                for k in range(n):
                    t = (s0 + (k + 0.5) * seg) / ln
                    x, y = p0[0] + (p1[0] - p0[0]) * t, p0[1] + (p1[1] - p0[1]) * t
                    broken = rng.random() < 0.3
                    if rng.random() < 0.08:          # a shell took this piece: a gap
                        continue
                    self.mesh("GY_Wall_S_%s_%02d" % (key, n_wall), "Church/Graveyard",
                              CH + ("SM_Church_GraveWall_B" if broken else "SM_Church_GraveWall_A"), x, y, yaw,
                              scale=[seg / 400.0, 1.0, 1.0], seat="base")
                    n_wall += 1
            for a, b in cuts:
                for s_ in (a, b):
                    t = s_ / ln
                    x, y = p0[0] + (p1[0] - p0[0]) * t, p0[1] + (p1[1] - p0[1]) * t
                    self.mesh("GY_GatePost_S_%s_%d" % (key, int(s_)), "Church/Graveyard", CH + "SM_Church_GatePost",
                              x, y, yaw, seat="base")
        corners = [sides["S"][0], sides["W"][0], (x1, y0), (x0, y1), (x1, y1)]
        for k, (x, y) in enumerate(corners):
            self.mesh("GY_CornerPost_S_%d" % k, "Church/Graveyard", CH + "SM_Church_GatePost", x, y, 0.0, seat="base")

        def outside(px, py, pad):
            return not self.yard_poly.buffer(-pad).contains(Point(px, py))

        def in_church(px, py, pad):
            return abs(px - NAVE_AT[0]) < 1080 * CHURCH_SCALE + pad and \
                TOWER_AT[1] - 1155 * CHURCH_SCALE - pad < py < NAVE_AT[1] + 3604 * CHURCH_SCALE + pad

        def on_walk(px, py, pad):
            return any(abs(px - w) < pad for w in walks_x) or any(abs(py - w) < pad for w in walks_y) or \
                (abs(py - TOWER_AT[1]) < pad and px > NAVE_AT[0])              # tower door to the north gate

        trees = []
        for k in range(12):
            for _ in range(40):
                x, y = rng.uniform(x0 + 350, x1 - 350), rng.uniform(y0 + 350, y1 - 350)
                if not in_church(x, y, 300.0) and not on_walk(x, y, 380.0) and not outside(x, y, 350.0) and \
                        all(math.hypot(x - a, y - b) > 800 for a, b in trees):
                    trees.append((x, y))
                    break
        for k, (x, y) in enumerate(trees):
            self.actor(rng, "GY_DeadTree_S_%d" % k, "Church/Graveyard", x, y, rng.uniform(0, 360), DEAD_TREE,
                       scale=rng.uniform(0.55, 0.72), dz=-10.0)
        # r7: stones on a wide grid (rows 4.6 m apart, 3.4 m within a row: >= 2.5 m clear between neighbours for a
        # squad to spread through; they were 2.55 x 1.25 m), the whole yard round the church and the walks
        stones = [CH + "SM_Church_Gravestone_%s" % c for c in "ABCD"]
        n = 0
        x = x0 + 380.0
        while x < x1 - 300.0:
            y = y0 + 450.0 + rng.uniform(0.0, 300.0)
            while y < y1 - 300.0:
                px, py = x + rng.uniform(-60, 60), y + rng.uniform(-50, 50)
                keep_free = in_church(px, py, 300.0) or on_walk(px, py, 360.0) or outside(px, py, 300.0) or \
                    any(math.hypot(px - a, py - b) < 380 for a, b in trees)
                crater = min(math.hypot(px - cx_, py - cy_) / cr for cx_, cy_, cr in GY_CRATERS)
                keep_free = keep_free or crater < 0.85
                if rng.random() < 0.72 and not keep_free:
                    r = rng.random()
                    kind = 0 if r < 0.42 else 1 if r < 0.66 else 2 if r < 0.86 else 3
                    q = rng.random()
                    if crater < 1.6:
                        q = min(q, rng.random() * 0.45)
                    flat = q < 0.10
                    lean = (rng.choice((-1, 1)) * rng.uniform(8, 18)) if q < 0.30 else rng.uniform(-2, 2)
                    self.stones.append({"mesh": stones[kind], "x": round(px, 1), "y": round(py, 1),
                                        "z": round(self.z(px, py), 1),
                                        "yaw": round(rng.uniform(-8, 8) + (rng.uniform(-40, 40) if flat else 0.0), 2),
                                        "pitch": -82.0 if flat else 0.0, "roll": 0.0 if flat else round(lean, 2)})
                    n += 1
                y += 340.0
            x += 460.0
        for cx_, cy_, cr in GY_CRATERS:
            self.decal(rng, rng.choice(CRATER_DECALS), cx_, cy_, cr * 2.3, "graveyard", sort=4)
            self.rubble(rng, 9, cx_, cy_, rng.uniform(0, 360), cr / 200.0 * 0.6, "graveyard", g=0.55, a=0.95)
        walks = [((x0 + 100, w), (x1 - 100, w)) for w in walks_y] + [((w, y0 + 100), (w, y1 - 100)) for w in walks_x]
        for (ax, ay), (bx, by) in walks:
            L = math.hypot(bx - ax, by - ay)
            for t in np.arange(250.0, L - 100.0, 520.0):
                px, py = ax + (bx - ax) * t / L, ay + (by - ay) * t / L
                if not in_church(px, py, 0.0) and not outside(px, py, 150.0):
                    self.decal(rng, rng.choice(DIRT_DECALS), px, py, 560.0, "graveyard", sort=1)
        self.claim((x0 + x1) / 2.0, (y0 + y1) / 2.0, (x1 - x0) / 2.0 + 150.0, (y1 - y0) / 2.0 + 150.0, 0.0)
        print("graveyard: wall pieces %d, stones %d (half)" % (n_wall, n))

    def mine(self):
        """The U-Bahn mine (south half): the old station entrance dug out into a terraced pit, a shored steel-arch tube
        in its west wall, a headframe over a new shaft on the east rim, a cart line up the ramp, spoil heaps."""
        rng = random.Random(61)
        cx, cy = MINE_C
        brg = math.radians(MINE_RAMP_BEARING)
        ux, uy = math.cos(brg), math.sin(brg)
        floor_z = self.z(cx, cy)
        # tube mouth: set into the pit wall opposite the ramp, looking along the ramp (out of the tunnel); r1: no pale
        # concrete stair / drift rubble on the floor (they read as white slabs), a dark heap at the mouth instead
        # the MainTube mesh runs 17 m along +X from its mouth (8.5 m high): at 0.45 it is a 3.8 m vault whose mouth
        # stands on the floor and whose back runs into the terrace (r1: at 0.71 it stood 2 m out of the ground)
        tbr = math.radians(MINE_TUBE_BEARING)
        bx, by = math.cos(tbr), math.sin(tbr)
        tx, ty = cx + bx * MINE_TUBE_MOUTH, cy + by * MINE_TUBE_MOUTH
        self.mesh("Mine_Tube_S", "Mine", ADIT + "SM_OreAdit_MainTube", tx, ty, MINE_TUBE_BEARING,
                  z=floor_z - 55.0, fit={"xy_max": 990.0}, nav=False)        # r4: 1.3x, sunk
        self.actor(rng, "Mine_MouthHeap_S", "Mine", tx - bx * 380.0 + by * 420.0, ty - by * 380.0 - bx * 420.0,
                   rng.uniform(0, 360), HEAP + "Collapse_S", scale=0.6, tint=True, z=floor_z, dz=-10.0)
        # timber jib crane over a new shaft on the bench beside the ramp head (r1: the brick headframe BP read as a
        # tower with a soldier on it)
        hx, hy = cx - uy * (MINE_WALL_R + 900.0) + ux * 600.0, cy + ux * (MINE_WALL_R + 900.0) + uy * 600.0
        self.mesh("Mine_JibCrane_S", "Mine", ADIT + "SM_OreAdit_JibCrane", hx, hy, MINE_RAMP_BEARING + 90.0,
                  fit={"xy_max": 900.0}, seat="base")
        self.claim(hx, hy, 600.0, 600.0, 0.0)
        self.decal(rng, CRATER_DECALS[3], cx, cy, 2 * MINE_FLOOR_R + 300.0, "mine_floor", sort=0)
        # cart line from the tube mouth up the ramp to the mine track, carts on it
        self.mine_rail = [(tx - bx * 150.0, ty - by * 150.0), (cx + ux * 300.0, cy + uy * 300.0),
                          (cx + ux * 3300.0, cy + uy * 3300.0),
                          (cx + ux * 4000.0 + uy * 250.0, cy + uy * 4000.0 - ux * 250.0)]
        for k, s in enumerate((600.0, 1700.0)):
            px, py = cx + ux * s, cy + uy * s
            self.mesh("Mine_Cart_S_%d" % k, "Mine", MINE_CART, px, py, MINE_RAMP_BEARING + rng.uniform(-4, 4),
                      fit={"xy_max": 190.0}, seat="base", collision=False, nav=False)
        tipped = (cx + ux * 2500.0 + uy * 350.0, cy + uy * 2500.0 - ux * 350.0)
        self.mesh("Mine_CartTipped_S", "Mine", MINE_CART, tipped[0], tipped[1], MINE_RAMP_BEARING + 70.0,
                  fit={"xy_max": 190.0}, seat="base", roll=95.0, dz=60.0, collision=False, nav=False)
        # spoil heaps round the rim (not on the ramp, not on the nodes)
        nodes = [self.pt("mine_rdx_a_s"), self.pt("mine_rdx_b_s"), self.pt("mine_metal_s")]
        for k in range(20):
            a = 2 * math.pi * k / 20 + rng.uniform(-0.15, 0.15)
            if abs(math.degrees(a) - MINE_RAMP_BEARING) % 360 < 28 or abs(math.degrees(a) - MINE_RAMP_BEARING) % 360 > 332:
                continue
            if abs((math.degrees(a) - MINE_TUBE_BEARING + 180.0) % 360 - 180.0) < 30:
                continue
            r = MINE_WALL_R + rng.uniform(650.0, 1100.0)
            px, py = cx + math.cos(a) * r, cy + math.sin(a) * r
            if min(math.hypot(px - nx, py - ny) for nx, ny in nodes) < 900.0 or math.hypot(px - hx, py - hy) < 900:
                continue
            key = rng.choice(["Collapse_L", "Collapse_S", "Brick", "Concrete_A"])
            self.actor(rng, "Mine_Spoil_S_%02d" % k, "Mine", px, py, rng.uniform(0, 360), HEAP + key,
                       scale=rng.uniform(0.8, 1.15), tint=True, dz=-15.0)
        for k in range(6):
            a = rng.uniform(0, 2 * math.pi)
            r = rng.uniform(0, MINE_FLOOR_R * 0.8)
            self.rubble(rng, rng.choice([15, 13, 9]), cx + math.cos(a) * r, cy + math.sin(a) * r, rng.uniform(0, 360),
                        rng.uniform(0.9, 1.3), "mine", g=0.6)
        for i, (nx, ny) in enumerate(nodes[:2]):
            self.rubble(rng, 10, nx, ny, rng.uniform(0, 360), 1.6, "mine_glass", g=0.7, a=0.9)

    def dom(self):
        """The Dom on the island: a ring of heavy ruin walls (corner shells, tall facades) round the nave where the 88
        stands; open on the east and west so both bridgeheads can reach it. Half of it, the turn gives the rest."""
        rng = random.Random(23)
        # r1 (critique 9): four identical boxes read as a tile pattern -> corner pieces on the diagonals.
        # r2: the 19 x 22 m E1 towers choked the 10 m left beside them (smoke r1b: tanks could not pass the Dom), so
        # the diagonals are L corners (8.5 m); the island corridors (ISLAND_LANE) stay clear either side
        # r2 (critique 5): the corners are the church kit's tower at half scale (8.6 x 8.4 m, 12 m tall): the Dom
        # reads as a cathedral with its towers, the footprint stays that of the L corners
        ts = 0.5
        for k, (x, y, yaw_d) in enumerate(((-1700.0, -1750.0, 180.0), (1700.0, -1750.0, 270.0))):
            yaw = math.radians(yaw_d)
            ca, sa = math.cos(yaw), math.sin(yaw)
            ox, oy = -219.5 * ts, -317.3 * ts          # SM_Church_Tower bounds centre (x -1079..640, y -1155..520)
            px, py = x - (ox * ca - oy * sa), y - (ox * sa + oy * ca)
            self.actor(rng, "Dom_Tower_S_%d" % k, "Dom", px, py, yaw_d, CH + "BP_Church_Tower", scale=ts,
                       extra={"cpd": [1.0, 0.9, 0.8, 0.7], "block": [430.0, 420.0, x, y]})   # r3: the church's tint
            self.claim(x, y, 430.0, 420.0, yaw)
        for k, (x, y, yaw) in enumerate(((-2250.0, -300.0, 180.0), (2250.0, -300.0, 0.0))):
            self.ruin_entry(rng, "B3_Facade4St", x, y, math.radians(yaw), "dom")
            self.claim(x, y, 60.0, 600.0, math.radians(yaw))
        # r4 (critique 3): the B8 debris bed read flat-shaded at the centrepiece: a textured collapse heap instead
        self.actor(rng, "Dom_Heap_S", "Dom", -1250.0, 650.0, 30.0, HEAP + "Collapse_S", scale=0.85, tint=True, dz=-5.0)
        for k in range(8):
            a = rng.uniform(math.pi, 2 * math.pi)
            r = rng.uniform(600.0, 2100.0)
            self.rubble(rng, rng.choice([0, 1, 2, 14]), math.cos(a) * r, math.sin(a) * r, rng.uniform(0, 360),
                        rng.uniform(0.8, 1.3), "dom")
        # Lustgarten: burnt trees, the old paths
        lg = self.spec.by_id["lustgarten"].geom
        pts = np.asarray(lg.pts)
        lo, hi = pts.min(axis=0), pts.max(axis=0)
        count = 0
        for _ in range(400):
            x, y = rng.uniform(lo[0], hi[0]), rng.uniform(lo[1], 0.0)
            if not lg.contains((x, y)) or math.hypot(x, y) < 900 or abs(y) < 200:
                continue
            if any(math.hypot(x - q[0], y - q[1]) < 1700 for q in (self.pt("glasherz_s"), self.pt("glasherz_n"),
                                                                   self.pt("island_rdx_s"), self.pt("island_rdx_n"))):
                continue
            if self.tree(rng, x, y, willow=rng.random() < 0.3):
                count += 1
            if count >= 16:
                break
        # r2 (critique 5): shell craters in the Lustgarten lawn
        for k in range(4):
            a = rng.uniform(math.pi * 1.05, math.pi * 1.95)
            r = rng.uniform(1100.0, 1900.0)
            self.decal(rng, rng.choice(CRATER_DECALS), math.cos(a) * r, math.sin(a) * r, rng.uniform(380, 600),
                       "lustgarten", sort=2)

    def island_cover(self):
        """r3 (critique 2): the island halves between the Dom and the tips gave no cover. Sandbag rings (three bags in
        a U, open to the rear: the own bank) on spots that keep the nodes, refinery discs and the lanes clear."""
        rng = random.Random(41)
        hq = self.pt("hq_s")
        nodes = [self.pt(f) for f in ("island_rdx_s", "glasherz_s", "dom_capture")]
        crystals = [(357.0, -7991.0), (-441.0, -919.0)]       # the twin crystals (spi_map_build RADIXITE offsets)
        ref = [(q, r) for (q, r) in self.keep if r == 1600.0]  # AI refinery discs stay clear
        island = self.spec.by_id["island"].geom
        wet = self.water_poly.buffer(700.0)

        def ok(x, y):
            if not island.contains((x, y)) or wet.contains(Point(x, y)):
                return False
            if any(math.hypot(x - a, y - b) < 1300.0 for a, b in nodes) or                     any(math.hypot(x - a, y - b) < 900.0 for a, b in crystals):
                return False
            if any(math.hypot(x - q[0], y - q[1]) < r + 330.0 for q, r in ref):
                return False
            arr = np.asarray(self.rect_points(x, y, 330.0, 330.0, 0.0))
            if any(dist_to_polyline(arr, line).min() < clear for line, clear in self.clear_lines):
                return False
            return self._rects_free(x, y, 330.0, 330.0, 0.0)

        cands = [(float(x), float(y)) for x in np.arange(-4000.0, 4001.0, 200.0)
                 for y in np.arange(-9400.0, -3399.0, 200.0) if ok(float(x), float(y))]
        placed = []
        while cands and len(placed) < 3:
            # farthest-point pick: spread the rings over the half
            if not placed:
                x, y = min(cands, key=lambda c: abs(c[1] + 5600.0) + abs(c[0]) * 0.3)
            else:
                x, y = max(cands, key=lambda c: min(math.hypot(c[0] - a, c[1] - b) for a, b in placed))
                if min(math.hypot(x - a, y - b) for a, b in placed) < 1800.0:
                    break
            cands = [c for c in cands if math.hypot(c[0] - x, c[1] - y) > 900.0]
            rear = math.atan2(hq[1] - y, hq[0] - x)
            for k, da in enumerate((-120.0, -60.0, 0.0, 60.0, 120.0)):     # r4: a 3/4 ring ~7 m across
                a = rear + math.pi + math.radians(da)          # the front faces away from the own HQ
                qx, qy = x + math.cos(a) * 330.0, y + math.sin(a) * 330.0
                self.mesh("Island_Sandbags_S_%d_%d" % (len(placed), k), "Island/Cover", SANDBAGS, qx, qy,
                          math.degrees(a) + 90.0, fit={"xy_max": 400.0}, seat="base")
            self.rubble(rng, rng.choice([2, 5, 12]), x, y, rng.uniform(0, 360), 0.9, "island_cover")
            self.claim(x, y, 330.0, 330.0, 0.0)
            placed.append((x, y))
        print("island cover (half): %d sandbag rings" % len(placed))

    def museum(self):
        """r2: the E2 courtyard did not fit the island tip without covering the island radixite (smoke r1b), so the
        museum is the Altes-Museum read instead: a colonnade along the tip, a tall facade behind it, debris."""
        rng = random.Random(29)
        a, b = np.array([150.0, -9250.0]), np.array([480.0, -10300.0])      # mid-line of the island tip (r2: inland)
        tv = (b - a) / np.linalg.norm(b - a)
        nv = np.array([tv[1], -tv[0]])
        yaw_t = math.degrees(math.atan2(tv[1], tv[0]))
        n_cols = 6  # r3: the row faces the camera (south, +nv); the facade stands behind it (it hid the row)
        col_h = 700.0
        for k in range(n_cols):
            q = a + tv * (k * np.linalg.norm(b - a) / (n_cols - 1)) + nv * 230.0
            if k in (0, 1, 2):        # r2: an architrave still lies on the first three (Altes Museum read)
                self.mesh("Museum_Col_S_%d" % k, "Museum", COLUMNS[k % 2], q[0], q[1], yaw_t,
                          fit={"xy": 110.0, "z": col_h}, seat="base", cpd=[1.0, 0.95, 0.9, 0.85])
                continue
            if k in (4,):
                self.mesh("Museum_ColStump_S_%d" % k, "Museum", COLUMNS[k % 2], q[0], q[1], yaw_t,
                          fit={"xy": 110.0, "z": rng.uniform(140, 220)}, seat="base", cpd=[1.0, 0.95, 0.9, 0.85])
                self.mesh("Museum_ColFallen_S_%d" % k, "Museum", COLUMNS[k % 2], q[0] + nv[0] * 380.0,
                          q[1] + nv[1] * 380.0, yaw_t + rng.uniform(-20, 20), fit={"xy": 110.0, "z": 520.0},
                          pitch=-90.0, dz=50.0, collision=False, nav=False, cpd=[1.0, 0.95, 0.9, 0.85])
            else:
                self.mesh("Museum_Col_S_%d" % k, "Museum", COLUMNS[k % 2], q[0], q[1], yaw_t,
                          fit={"xy": 110.0, "z": rng.uniform(620, 760)}, seat="base", roll=rng.uniform(-1.0, 1.0),
                          cpd=[1.0, 0.95, 0.9, 0.85])
        q0 = a + nv * 230.0
        q2 = a + tv * (2 * np.linalg.norm(b - a) / (n_cols - 1)) + nv * 230.0
        qm = (q0 + q2) / 2.0
        span = float(np.linalg.norm(q2 - q0)) + 160.0
        self.mesh("Museum_Architrave_S", "Museum", COLUMNS[0], qm[0], qm[1], yaw_t, z=self.z(qm[0], qm[1]) + col_h + 45.0,
                  fit={"xy": 95.0, "z": span}, pitch=-90.0, collision=False, nav=False, cpd=[1.0, 0.95, 0.9, 0.85])
        mid = (a + b) / 2.0 - nv * 200.0
        self.ruin_entry(rng, "B3_Facade4St", mid[0], mid[1], math.atan2(tv[1], tv[0]) + math.pi / 2.0, "museum")
        self.claim(mid[0], mid[1], 600.0, 60.0, math.atan2(tv[1], tv[0]))
        for k in range(6):
            q = a + tv * rng.uniform(0, 1500) + nv * rng.uniform(-500, 600)
            self.rubble(rng, rng.choice([14, 2, 0, 5]), q[0], q[1], rng.uniform(0, 360), rng.uniform(0.8, 1.2), "museum")

    def brewery(self):
        """r5 (owner: 'add a destroyed brewery at the place of a collection of ruins'): ruin blocks 20 + 21 on the south
        bank (between the canal road and the east road) are now the Berlin brewery enclave
        (Docs/Environment/BerlinBreweryEnclave.md): the brewhouse hall (copper kettles under a half roof) and the
        lager-vault field, both destructible kit pieces, turned so the kettles and the vault mouth face the camera
        (actor +Y = world -X, yaw 90). Between them a cobbled yard with a toppled fermentation tank and casks; west
        of the hall a broken square brick chimney, its fallen shaft, a standing tank; scorch, rubble and craters."""
        rng = random.Random(601)
        yaw = 90.0
        ya = math.radians(yaw)
        ca, sa = math.cos(ya), math.sin(ya)
        # (name, bbox centre in the world, bbox centre offset from the pivot (local), bbox half extents (local))
        pieces = (("Hall", (-9500.0, 11700.0), (-187.0, 192.5), (1257.0, 1242.5)),
                  ("Vaults", (-9300.0, 15350.0), (-45.5, 111.0), (1665.5, 1731.0)))   # 7.7 m off the east road
        for name, c, off, half in pieces:
            if not self.rect_ok(c[0], c[1], half[0], half[1], ya):
                print("brewery: %s box fails rect_ok (placed anyway; check the dress reach line)" % name)
            px, py = c[0] - (off[0] * ca - off[1] * sa), c[1] - (off[0] * sa + off[1] * ca)
            self.actor(rng, "Brewery_%s_S" % name, "Brewery", px, py, yaw, BREW + name,
                       extra={"block": [half[0], half[1], c[0], c[1]]})
            self.claim(c[0], c[1], half[0] + 150.0, half[1] + 150.0, ya)
        hall_x0, yard = -9500.0 - 1242.5, (11700.0 + 1257.0, 15350.0 - 1665.5)   # hall south face; the yard (y)
        vault_x0 = -9300.0 - 1731.0
        ym = (yard[0] + yard[1]) / 2.0
        # the yard: brick paving, a crater, a toppled fermentation tank along it, casks
        for k in range(3):
            self.decal(rng, PACK + "Concrete_Bricks/MI_Decal_Bricks_Area_01", -10650.0 + 1150.0 * k,
                       (yard[0] + yard[1]) / 2.0, 1000.0, "brewery", yaw=rng.choice([0, 90, 180, 270]), sort=1)
        self.decal(rng, PACK + "Concrete_Bricks/MI_Decal_Crater_Bricks_03", -8900.0, ym, 600.0, "brewery", sort=2)
        ts = 0.7                                                      # tank 3.7 m across, 9.1 m long
        r_t, l_t = 262.0 * ts, 1301.0 * ts
        foot = (-10650.0, ym - 20.0)                                  # its base, inside the gate; it lies north
        ax_yaw = 180.0                                                # pitch 90 lays local Z along yaw + 180
        self.mesh("Brewery_TankDown_S", "Brewery", FERM_TANK, foot[0], foot[1], ax_yaw, scale=ts,
                  z=self.z(*foot) + r_t - 35.0, pitch=90.0, seat="pivot", mat=BREW_STEEL)
        self.meshes[-1]["block"] = [l_t / 2.0, r_t, foot[0] + l_t / 2.0, foot[1]]
        self.strip(rng, RUB + "13_SteelScrap", foot[0] + l_t * 0.5, foot[1] + 250.0, 0.0, 700.0, 420.0, "brewery")
        # west of the hall: a standing tank, the chimney stump, its fallen shaft, a collapse heap on the wall
        tank = (-10450.0, 9350.0)
        if self.rect_ok(tank[0], tank[1], r_t + 60.0, r_t + 60.0, 0.0):
            self.mesh("Brewery_TankUp_S", "Brewery", FERM_TANK, tank[0], tank[1], rng.uniform(0, 360), scale=ts,
                      dz=-20.0, seat="pivot", fit=None, mat=BREW_STEEL)
            self.meshes[-1]["block"] = [r_t, r_t, tank[0], tank[1]]
            self.claim(tank[0], tank[1], r_t + 60.0, r_t + 60.0, 0.0)
        else:
            print("brewery: standing tank spot fails rect_ok, skipped")
        self.chimney(rng, (-8150.0, 9750.0))
        self.heap(rng, -9150.0, 10250.0, large=True, check=False)
        # gate piers at the yard mouth
        for sd, gy in ((-1.0, yard[0] - 120.0), (1.0, yard[1] + 120.0)):
            self.actor(rng, "Brewery_GatePier_%d_S" % int(sd), "Brewery", vault_x0 - 260.0, gy, 90.0 + rng.uniform(-6, 6),
                       COVER + "10_MasonryBlock", scale=0.7, tint=True)
        # the hall burnt out: scorch under it, charred timber, roof tiles and scrap along its camera face
        self.decal(rng, PACK + "Scorched/MI_Decal_Scorch_03", -9500.0, 11700.0, 2700.0, "brewery", sort=0)
        for k in range(4):
            yy = rng.uniform(10600.0, 12800.0)
            self.strip(rng, rng.choice([RUB + "08_CharredTimber", RUB + "06_RoofTiles", RUB + "13_SteelScrap",
                                        RUB + "00_BrickSpillFan"]),
                       hall_x0 - rng.uniform(120.0, 320.0), yy, 90.0, rng.uniform(560, 720), rng.uniform(360, 460), "brewery")
        for k in range(4):
            yy = rng.uniform(13950.0, 16750.0)
            self.strip(rng, rng.choice([RUB + "01_BrickHeapSpread", RUB + "04_PlasterDust", RUB + "02_MasonryStrip"]),
                       vault_x0 - rng.uniform(150.0, 350.0), yy, 90.0, rng.uniform(600, 780), rng.uniform(380, 480), "brewery")
        for (cx, cy, sz, mat) in ((-12000.0, 11300.0, 820.0, "05"), (-11900.0, 15100.0, 700.0, "02")):
            self.decal(rng, PACK + "Concrete_Bricks/MI_Decal_Crater_Bricks_%s" % mat, cx, cy, sz, "brewery", sort=2)
        # casks: a spill in the yard, one before the hall, one by the standing tank (half of them on their side)
        for (cx, cy, nb, rad) in ((-8450.0, ym, 11, 300.0), (-11300.0, 11100.0, 8, 420.0), (-10000.0, 9050.0, 6, 300.0)):
            spots = []
            for _ in range(nb * 4):
                if len(spots) >= nb:
                    break
                q = (cx + rng.uniform(-rad, rad), cy + rng.uniform(-rad, rad))
                if any(math.hypot(q[0] - a, q[1] - b) < 95.0 for a, b in spots):
                    continue
                spots.append(q)
                lying = rng.random() < 0.5
                self.chunk(rng, rng.choice(BARRELS), q[0], q[1], rng.uniform(0, 360), 0.6,
                           dz=(65.0 * 0.6 - 4.0) if lying else -3.0, pitch=90.0 if lying else 0.0)
        print("brewery: hall + vaults, %d tank meshes, casks and chimney placed" %
              sum(1 for m in self.meshes if m["label"].startswith("Brewery_Tank")))

    def chimney(self, rng, at, fall_yaw=215.0):
        """r5: the brewery chimney: an 11.5 m brick stump (the church's pier column in pier brick, 2.6 m across) and
        two shaft sections lying where it fell, toward `fall_yaw` (deg). r5c: DBK wall panels read as a striped post."""
        cpd = [0.62, 0.5, 0.44, 0.6]
        self.mesh("Brewery_Chimney_S", "Brewery/Chimney", COLUMNS[0], at[0], at[1], rng.uniform(0, 90),
                  fit={"xy": 260.0, "z": 1150.0}, seat="base", dz=-30.0, mat=PIER_MAT, cpd=cpd)
        self.claim(at[0], at[1], 280.0, 280.0, 0.0)
        fv = (math.cos(math.radians(fall_yaw)), math.sin(math.radians(fall_yaw)))
        d = 330.0
        for k, ln in enumerate((420.0, 360.0)):
            q = (at[0] + fv[0] * d, at[1] + fv[1] * d)
            self.mesh("Brewery_ChimneyFallen_%d_S" % k, "Brewery/Chimney", COLUMNS[k % 2], q[0], q[1],
                      fall_yaw + rng.uniform(-7, 7), fit={"xy": 235.0, "z": ln}, pitch=-90.0, dz=95.0, mat=PIER_MAT,
                      cpd=cpd)
            self.meshes[-1]["block"] = [ln / 2.0, 120.0, q[0] + fv[0] * ln / 2.0, q[1] + fv[1] * ln / 2.0]
            self.claim(q[0] + fv[0] * ln / 2.0, q[1] + fv[1] * ln / 2.0, ln / 2.0 + 60.0, 180.0, math.radians(fall_yaw))
            self.rubble(rng, rng.choice([0, 2]), q[0] + fv[0] * ln / 2.0, q[1] + fv[1] * ln / 2.0, fall_yaw, 1.3,
                        "brewery")
            d += ln + rng.uniform(60.0, 140.0)
        self.rubble(rng, 3, at[0], at[1], rng.uniform(0, 360), 1.5, "brewery")

    def ruin_decals(self):
        """r5 (owner: 'improve the decals around the ruined buildings; we have many decals for those'): the Ger_Berlin
        recipe (BerlinMap/detail/detail_gen.py) on this map's south-half ruins, before the turn:
        - pad edges: the footprint pads' hard outlines dissolved by big dark strips half on / half off each edge
          (charred timber, brick heap spread, concrete scatter, scorched or brick debris) plus DBK rubble chunks
          along the rim; the edge facing the camera (south) nearly always;
        - wall bases: 2-3 overlapping strips along a wall's foot (masonry, roof tiles, slate, scrap, grit);
        - soot: ash inside the shells (thin, depth 60 cm, so it stays on the floor);
        - house spills: before a dozen facades, furniture debris + plaster dust + brick fan + planks."""
        rng = random.Random(501)
        n = dict(pad=0, chunk=0, base=0, soot=0, scene=0)
        pad_mats = [RUB + "08_CharredTimber", RUB + "01_BrickHeapSpread", RUB + "01_BrickHeapSpread",
                    PACK + "Concrete/MI_Decal_Concrete_Scatter_01", PACK + "Concrete/MI_Decal_Concrete_Scatter_02",
                    PACK + "Scorched/MI_Decal_Scorched_Dirt_Debris_01", PACK + "Scorched/MI_Decal_Scorched_Dirt_Debris_02",
                    PACK + "Concrete_Bricks/MI_Decal_Crater_Bricks_Debris_01",
                    PACK + "Concrete_Bricks/MI_Decal_Crater_Bricks_Debris_02"]
        base_mats = [RUB + "02_MasonryStrip", RUB + "02_MasonryStrip", RUB + "06_RoofTiles", RUB + "07_SlateShards",
                     RUB + "13_SteelScrap", RUB + "15_GritSpill", RUB + "08_CharredTimber",
                     PACK + "Concrete/MI_Decal_Concrete_Debris_04"]
        feet = list(self.feet)
        rng.shuffle(feet)
        for f in feet:
            box_ = FOOT_BOX.get(f[0])
            if not box_ or n["pad"] >= 330:      # r5b: 160 left about half the pads bare with a hard pale outline
                continue
            x0, y0, x1, y1 = box_
            fyaw = f[4]
            ca, sa = math.cos(math.radians(fyaw)), math.sin(math.radians(fyaw))
            for lx, ly, out, span in ((x1, (y0 + y1) / 2.0, 0.0, y1 - y0), (x0, (y0 + y1) / 2.0, 180.0, y1 - y0),
                                      ((x0 + x1) / 2.0, y1, 90.0, x1 - x0), ((x0 + x1) / 2.0, y0, -90.0, x1 - x0)):
                out_w = fyaw + out
                cs = math.cos(math.radians(out_w))
                if rng.random() < (0.05 if cs < -0.5 else 0.65 if cs > 0.5 else 0.2):   # hidden north edges thin
                    continue
                wx, wy = f[1] + lx * ca - ly * sa, f[2] + lx * sa + ly * ca
                along = out_w + 90.0
                av, ov = (math.cos(math.radians(along)), math.sin(math.radians(along))), \
                         (math.cos(math.radians(out_w)), math.sin(math.radians(out_w)))
                L = min(rng.uniform(1000.0, 1300.0), span * 1.15)
                t = rng.uniform(-0.2, 0.2) * span
                self.strip(rng, rng.choice(pad_mats), wx + av[0] * t, wy + av[1] * t, along, L, L * rng.uniform(0.4, 0.5),
                           "pad_edge", sort=2)
                n["pad"] += 1
                for _ in range(rng.randint(1, 3)):
                    tt = rng.uniform(-0.45, 0.45) * span
                    o = rng.uniform(-40.0, 140.0)
                    if self.chunk(rng, rng.choice(CHUNKS), wx + av[0] * tt + ov[0] * o, wy + av[1] * tt + ov[1] * o,
                                  rng.uniform(0, 360), rng.uniform(0.45, 0.75), dz=-rng.uniform(3.0, 9.0)):
                        n["chunk"] += 1
        ruins = [e for e in self.ruins if e["kind"] != "backdrop" and e["piece"] != "B8_DebrisBed"]
        rng.shuffle(ruins)
        scenes = []
        for e in ruins:
            dims = KIT.get(e["piece"]) or B_DIMS.get(e["piece"])
            if not dims:
                continue
            hx, hy, ox, oy = dims
            yaw = e["yaw"]
            ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            cx, cy = e["x"] + ox * ca - oy * sa, e["y"] + ox * sa + oy * ca
            if e["piece"].startswith("B"):
                sides = [(hx, 0.0, 0.0, hy)] + ([(-hx, 0.0, 180.0, hy)] if rng.random() < 0.4 else [])
                if e["piece"][:2] in ("B2", "B3") and math.cos(math.radians(yaw)) < -0.3:
                    scenes.append((cx, cy, yaw, hx, hy))
            else:
                sides = [(hx, 0.0, 0.0, hy), (-hx, 0.0, 180.0, hy), (0.0, hy, 90.0, hx), (0.0, -hy, -90.0, hx)]
            for lx, ly, out, hs in sides:
                if n["base"] >= 160:
                    break
                out_w = yaw + out
                if math.cos(math.radians(out_w)) > -0.3 and rng.random() < 0.55:
                    continue
                along = out_w + 90.0
                av, ov = (math.cos(math.radians(along)), math.sin(math.radians(along))), \
                         (math.cos(math.radians(out_w)), math.sin(math.radians(out_w)))
                bx, by = cx + lx * ca - ly * sa, cy + lx * sa + ly * ca
                for _ in range(rng.randint(2, 3)):
                    d, t = rng.uniform(40.0, 240.0), rng.uniform(-0.85, 0.85) * hs
                    L = rng.uniform(380.0, 580.0)
                    self.strip(rng, rng.choice(base_mats), bx + ov[0] * d + av[0] * t, by + ov[1] * d + av[1] * t, along,
                               L, L * rng.uniform(0.55, 0.9), "wall_base", sort=3, jitter=15.0)
                    n["base"] += 1
            if e["piece"][0] == "E" and "HeapFin" not in e["piece"] and n["soot"] < 45:
                self.strip(rng, RUB + "09_AshSoot", cx, cy, yaw + 90.0 + rng.uniform(-15, 15), 2.0 * hy * 0.8,
                           2.0 * hx * 0.7, "soot", sort=2, depth=60.0)
                n["soot"] += 1
        for cx, cy, yaw, hx, hy in scenes[:12]:
            fx, fy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            side = rng.uniform(-0.5, 0.5) * hy
            sx, sy = cx + fx * (hx + rng.uniform(260.0, 420.0)) - fy * side, cy + fy * (hx + rng.uniform(260.0, 420.0)) + fx * side
            self.decal(rng, FURN_DEBRIS, sx, sy, rng.uniform(840.0, 1000.0), "house_spill", sort=3,
                       color=[(rng.randrange(16) + 0.5) / 16.0, 1.0, 1.0, 1.0])
            self.strip(rng, RUB + "04_PlasterDust", sx + rng.gauss(0, 120), sy + rng.gauss(0, 120), yaw + 90.0,
                       rng.uniform(600.0, 760.0), rng.uniform(440.0, 600.0), "house_spill", sort=2, depth=60.0)
            self.strip(rng, RUB + "00_BrickSpillFan", cx + fx * (hx + 150.0), cy + fy * (hx + 150.0), yaw + 90.0, 560.0,
                       420.0, "house_spill", sort=3)
            for _ in range(3):
                self.chunk(rng, rng.choice(PLANKS), sx + rng.gauss(0, 200), sy + rng.gauss(0, 200), rng.uniform(0, 360),
                           1.0, dz=4.0, pitch=90.0)
            n["scene"] += 1
        print("ruin decals (south): %s" % n)

    def quay(self):
        """Quay warehouses (r1, critique 5): a row of one-storey warehouse shells on the water's edge facing the canal,
        a row of tall facades behind the yard, barrel stacks."""
        rng = random.Random(31)
        r = self.spec.by_id["quay_s"].geom
        pts = np.asarray(r.pts, float)
        x0, y0 = pts.min(axis=0)
        x1, y1 = pts.max(axis=0)
        hx, hy, _, _ = KIT["E5_Shell1St_A"]
        y = y0 + hy + 100.0
        while y < y1 - hy:
            x = x1
            while x < x1 + 4000.0 and not self.water_poly.buffer(450.0 + hx).contains(Point(x + hx, y)):
                x += 100.0
            if rng.random() < 0.8:
                self.ruin_entry(rng, "E5_Shell1St_" + self.ab(rng), x, y, 0.0, "quay")
                self.claim(x, y, hx, hy, 0.0)
            y += 2 * hy + rng.uniform(150.0, 500.0)
        y = y0 + 700.0
        while y + 600.0 < y1 - 300.0:
            piece = "B3_Facade4St" if rng.random() < 0.6 else "B2_Facade2St_" + self.ab(rng)
            self.ruin_entry(rng, piece, x0 - 80.0, y + 600.0, math.pi, "quay")
            y += 1250.0 + (900.0 if rng.random() < 0.25 else 0.0)
        self.claim((x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2 + 200, (y1 - y0) / 2, 0.0)
        node = self.pt("quay_metal_s")
        for k, (dx, dy) in enumerate(((0.0, -2000.0), (300.0, 2100.0), (-600.0, 1500.0), (-900.0, -1300.0))):
            self.actor(rng, "Quay_Barrels_S_%d" % k, "Quay", node[0] + dx, node[1] + dy, rng.uniform(0, 360),
                       DEST + "Airport/BP_Airport_Dest_BarrelStack%s" % ("", "2", "3")[k % 3])

    def tram_depot(self):
        """r7: the tram depot's three sidings run parallel to the S-Bahn, west of it, off a switch ladder (they used to
        cross the main line at 90 degrees). The ladder curves and switches are one mesh (spi_rail_meshes.py from
        depot_throat in the layout); the straight sidings are ordinary panels (depot_tracks). The hall: a broken west
        wall along the outer siding and an end wall behind the buffer stops; the main-line side stays open. The metal
        node keeps its place across the main line, with its barrel stacks round it."""
        rng = random.Random(37)
        d = self.depot
        world, yaw_u = d["world"], d["yaw_u"]
        n1, n2, n3 = DEPOT["n"]
        hs0, hs1 = DEPOT["hall"]
        self.depot_tracks = [[tuple(a), tuple(b)] for a, b in d["sidings"]]
        node = self.pt("tram_metal_s")
        for k, (dx, dy) in enumerate(((1800.0, 1800.0), (-1900.0, 2300.0), (2100.0, -500.0))):
            self.actor(rng, "Depot_Barrels_S_%d" % k, "TramDepot", node[0] + dx, node[1] + dy, rng.uniform(0, 360),
                       DEST + "Airport/BP_Airport_Dest_BarrelStack%s" % ("", "2", "3")[k % 3])
        # west wall: facades along the outer siding facing the tracks (east); the B pieces run along local y
        face_in = math.radians(yaw_u + 90.0 + 180.0)          # +n is west: the wall faces -n (east, into the hall)
        s = hs0 + 300.0
        while s < hs1 + 200.0:
            if rng.random() < 0.8:
                p = world(s, n3 + 520.0)
                piece = rng.choice(["B2_Facade2St_A", "B2_Facade2St_B", "B4_Firewall", "B6_Stub_A", "B1_Facade1St_B"])
                self.ruin_entry(rng, piece, p[0], p[1], face_in, "depot")
            s += 1250.0
        # end wall behind the buffer stops, facing back up the tracks (north)
        for n in np.arange(n1 - 400.0, n3 + 520.0, 1250.0):
            p = world(hs1 + 700.0, n)
            self.ruin_entry(rng, rng.choice(["B4_Firewall", "B2_Facade2St_A"]), p[0], p[1], math.radians(yaw_u + 180.0),
                            "depot")
        for k, nk in enumerate((n1, n2, n3)):
            p = world(hs1 + 120.0, nk)
            self.actor(rng, "Depot_Buffer_S_%d" % k, "TramDepot", p[0], p[1], yaw_u, COVER + "10_MasonryBlock",
                       scale=0.7, tint=True)
        # rolling stock on the sidings: two wagons standing, one derailed beside siding 2 lying on its side
        car = "/Game/Hangar/Meshes/SM_TrainBoxCar%s"
        for k, (nk, s_, roll, kind) in enumerate(((n1, hs0 + 1400.0, 0.0, "Green"), (n3, hs0 + 3300.0, 0.0, "Rad"),
                                                  (n2, hs0 + 4100.0, 84.0, "Green"))):
            p = world(s_, nk + (240.0 if roll else 0.0))
            self.mesh("Depot_Wagon_S_%d" % k, "TramDepot", car % kind, p[0], p[1], yaw_u + rng.uniform(-1.5, 1.5),
                      z=self.z(p[0], p[1]) + (170.0 if roll else -60.0), roll=roll, seat="pivot")
        # claims: the hall, and a strip along the whole ladder (the clearance lines keep ruins off it too)
        c = world((hs0 + hs1) / 2.0, n3 / 2.0)
        self.claim(c[0], c[1], (hs1 - hs0) / 2.0 + 900.0, n3 / 2.0 + 900.0, math.radians(yaw_u))
        c = world(hs0 / 2.0, n3 / 2.0)
        self.claim(c[0], c[1], hs0 / 2.0 + 200.0, n3 / 2.0 + 500.0, math.radians(yaw_u))

    def trees(self):
        rng = random.Random(53)
        for name in ("canal_w", "arm_s"):
            line = self.canal_lines[name]
            ls = LineString(line)
            L = ls.length
            s = 0.0
            while s < L:
                p = ls.interpolate(s)
                a, b = ls.interpolate(max(0.0, s - 50.0)), ls.interpolate(min(L, s + 50.0))
                tx, ty = b.x - a.x, b.y - a.y
                n = math.hypot(tx, ty) or 1.0
                nv = (ty / n, -tx / n)
                for side in (-1, 1):
                    if rng.random() < 0.5:
                        off = rng.uniform(CANAL_HALF + 500.0, CANAL_HALF + 1200.0)
                        qx, qy = p.x + nv[0] * side * off, p.y + nv[1] * side * off
                        if abs(qx) < self.spec.xmax - 300 and abs(qy) < self.spec.ymax - 300:
                            self.tree(rng, qx, qy, willow=rng.random() < 0.6)
                s += rng.uniform(1500.0, 2700.0)
        for p in self.spec.paths:
            if p.kind != "road" or not p.id.endswith("_s"):
                continue
            pts = np.asarray(p.pts, float)
            for a, b in zip(pts[:-1], pts[1:]):
                L = float(np.linalg.norm(b - a))
                tv = (b - a) / L
                nv = np.array([tv[1], -tv[0]])
                s = 700.0
                clear = (CLEAR["main"] if p.id.startswith("main_") else CLEAR["road"]) - 450.0
                while s < L:
                    if rng.random() < 0.4:
                        q = a + tv * s + nv * rng.choice([-1, 1]) * (clear + 250.0)
                        self.tree(rng, q[0], q[1], willow=False)
                    s += rng.uniform(1800.0, 2800.0)

    def wrecks(self):
        rng = random.Random(67)
        spots = [(-15800.0, -2500.0), (-8200.0, 9500.0), (-12500.0, -9000.0), (-4500.0, -18000.0),
                 (-24500.0, 6500.0)]
        k = 0
        for x, y in spots:
            if self.rect_ok(x, y, 450.0, 250.0, 0.0):
                self.actor(rng, "Wreck_S_%d" % k, "Wrecks", x, y, rng.uniform(0, 360), DEST + WRECKS[k % len(WRECKS)])
                self.claim(x, y, 450.0, 250.0, 0.0)
                k += 1
        print("wrecks %d (half)" % k)

    def crater_decals(self):
        rng = random.Random(71)
        for x, y, rad, _ in self.craters:
            if not self.half(x, y):
                continue
            self.decal(rng, rng.choice(CRATER_DECALS), x, y, rad * 2.4, "crater")

    def street_decals(self):
        rng = random.Random(73)
        for p in self.spec.paths:
            if p.kind != "road" or not p.id.endswith("_s"):
                continue
            pts = np.asarray(p.pts, float)
            hw = (1600.0 if p.id.startswith("main_") else 1000.0) / 2.0
            for a, b in zip(pts[:-1], pts[1:]):
                L = float(np.linalg.norm(b - a))
                tv = (b - a) / L
                nv = np.array([tv[1], -tv[0]])
                s = 500.0
                while s < L:
                    q = a + tv * s + nv * rng.choice([-1, 1]) * rng.uniform(hw * 0.6, hw + 300.0)
                    self.decal(rng, rng.choice(DEBRIS_DECALS), q[0], q[1], rng.uniform(600.0, 1000.0), "debris")
                    if rng.random() < 0.5:
                        q2 = a + tv * (s + 400) + nv * rng.choice([-1, 1]) * rng.uniform(hw + 100.0, hw + 500.0)
                        self.rubble(rng, rng.choice([0, 1, 4, 11, 12]), q2[0], q2[1], rng.uniform(0, 360),
                                    rng.uniform(0.7, 1.1), "street")
                    s += rng.uniform(1400.0, 2600.0)

    def bunker(self):
        """r1 (critique 8): sandbag wings and rubble at the 37 mm bunker, which now stands at its rail bridgehead."""
        rng = random.Random(91)
        bx, by = self.pt("bunker_s")
        rx, ry = self.dams["bridge_rail_s"]["centre"]
        yaw = math.atan2(ry - by, rx - bx)
        fx, fy = math.cos(yaw), math.sin(yaw)
        for k, sd in enumerate((-1.0, 1.0)):
            q = (bx + fx * 300.0 - fy * sd * 650.0, by + fy * 300.0 + fx * sd * 650.0)
            self.mesh("Bunker_Sandbags_S_%d" % k, "Bunker", SANDBAGS, q[0], q[1], math.degrees(yaw) + sd * 25.0,
                      fit={"xy_max": 520.0}, seat="base")
            self.rubble(rng, rng.choice([0, 3]), q[0] - fx * 300.0, q[1] - fy * 300.0, rng.uniform(0, 360), 1.2, "bunker")
        self.claim(bx, by, 1100.0, 1100.0, yaw)

    def street_fronts(self):
        """r1 (critique 2): the 150 m belts either side of the canal were bare: ruin plots front every street (both
        sides, ragged, ~40 % gaps so vehicles can leave the street), their facades to the street."""
        rng = random.Random(83)
        n = 0
        for p in self.spec.paths:
            if p.kind != "road" or not p.id.endswith("_s"):
                continue
            clear = CLEAR["main"] if p.id.startswith("main_") else CLEAR["road"]
            hu = PLOT_DEPTH / 2.0 + 280.0
            pts = np.asarray(p.pts, float)
            for a, b in zip(pts[:-1], pts[1:]):
                L = float(np.linalg.norm(b - a))
                tv = (b - a) / L
                nv = np.array([tv[1], -tv[0]])
                for sd in (-1.0, 1.0):
                    t = rng.uniform(300.0, 1500.0)
                    while t < L - 600.0:
                        if rng.random() < 0.86:                 # r2 critique 1: frontages, not islands
                            c = a + tv * t + nv * sd * (clear + hu + 120.0)
                            yaw = math.atan2(-nv[1] * sd, -nv[0] * sd)
                            if self.plot(rng, c[0], c[1], yaw, "town", top=rng.choice([1, 2, 2, 3])):
                                n += 1
                        t += PLOT_FRONTAGE + 160.0 + rng.uniform(0.0, 420.0)
        print("street fronts (half): %d plots" % n)

    def bridgeheads(self):
        """r1 (critique 4): rubble heaps and a hedgehog at each bridge abutment (beside the roadway, both banks)."""
        rng = random.Random(89)
        for fid, d in self.dams.items():
            if not fid.endswith("_s"):
                continue
            c, dv = np.asarray(d["centre"]), np.asarray(d["dir"])
            nv = np.array([-dv[1], dv[0]])
            half = d["half_width_cm"]
            lo, hi = d["span"]
            isl = self.spec.by_id["island"].geom
            for end in (lo - 700.0, hi + 700.0):
                if isl.contains(tuple(c + dv * end)):      # r2: the island ends choked the Dom corridors (smoke r1b)
                    continue
                for sd in (-1.0, 1.0):
                    q = c + dv * end + nv * sd * (half + 450.0 + rng.uniform(0, 250))
                    self.heap(rng, q[0], q[1], large=False, check=False)
                    self.rubble(rng, rng.choice([0, 1, 3]), q[0], q[1], rng.uniform(0, 360), 1.4, "bridgehead")
                if d["kind"] != "foot":
                    sd = rng.choice([-1.0, 1.0])
                    q = c + dv * (end + math.copysign(900.0, end)) + nv * sd * (half + 900.0)
                    if not self.rect_ok(q[0], q[1], 200.0, 200.0, 0.0):
                        continue
                    self.claim(q[0], q[1], 200.0, 200.0, 0.0)
                    self.actor(rng, "Hedgehog_%s_%d" % (fid, int(end)), "Barricades", q[0], q[1], rng.uniform(0, 90),
                               DEST + "Military/Barricades/BP_Military_Dest_Hedgehog")
            # tyre tracks over the deck and onto both banks
            if d["kind"] != "foot":
                for k in range(3):
                    t = lo - 900.0 + (hi - lo + 1800.0) * (k + 0.5) / 3.0
                    q = c + dv * t + nv * rng.uniform(-0.3, 0.3) * half
                    self.decal(rng, DEC + "DirtTracks/MI_Decal_Dirt_Tracks_0%d" % rng.randint(1, 4), q[0], q[1], 900.0,
                               "bridge_tracks", yaw=math.degrees(math.atan2(dv[1], dv[0])) + 90.0, sort=2)

    def lots(self):
        """Mid-scale dressing on the open rubble lots between blocks (round 1: 50 m game views showed bare ground):
        a jittered 16 m grid; each spot is a heap, a cover piece, a wall stub or only a rubble spill, never on a street,
        a node, a build yard or a set piece. Cover pieces stand square to the nearest street."""
        rng = random.Random(97)
        sp = self.spec
        covers = ["01_WallRun", "03_HeapChunk", "04_ToppledSlab", "05_FallenChimney", "07_Doorway", "09_CellarLip",
                  "10_MasonryBlock"]
        n = {"heap": 0, "cover": 0, "stub": 0, "spill": 0}
        step = 1600.0
        x = -sp.xmax + 400.0
        while x < 300.0:
            y = -sp.ymax + 400.0
            while y < sp.ymax - 400.0:
                px, py = x + rng.uniform(-500, 500), y + rng.uniform(-500, 500)
                y += step
                if not self.half(px, py) or abs(px) < 1500.0:
                    continue
                r = rng.random()
                if r < 0.22:
                    if self.heap(rng, px, py, large=rng.random() < 0.25):
                        n["heap"] += 1
                        self.rubble(rng, rng.choice([0, 1, 3, 14]), px, py, rng.uniform(0, 360), rng.uniform(1.1, 1.6),
                                    "lot")
                elif r < 0.44:
                    if not self.rect_ok(px, py, 380.0, 380.0, 0.0):
                        continue
                    d_main = dist_to_polyline(np.array([[px, py]]), np.asarray(sp.by_id["main_s"].pts, float))[0]
                    yaw = rng.choice([0.0, 90.0, 180.0, 270.0]) + rng.uniform(-12, 12)
                    self.actor(rng, "Cover_%s_%04d" % (covers[0], len(self.actors)), "Cover/Lots", px, py, yaw,
                               COVER + rng.choice(covers), tint=True)
                    self.actors[-1]["label"] = "Cover_%04d" % len(self.actors)
                    self.claim(px, py, 300.0, 300.0, 0.0)
                    self.rubble(rng, rng.choice([2, 5, 12, 6]), px, py, yaw, rng.uniform(0.9, 1.3), "lot")
                    n["cover"] += 1
                elif r < 0.56:
                    piece = rng.choice(["B6_Stub_A", "B6_Stub_B", "B7_WallCore", "B1_Facade1St_A", "B1_Facade1St_B"])
                    hx, hy = B_DIMS[piece][0] + 40.0, B_DIMS[piece][1] / 2.0 + 40.0
                    yaw = math.radians(rng.choice([0.0, 90.0]) + rng.uniform(-8, 8))
                    if self.rect_ok(px, py, hx, hy, yaw):
                        self.ruin_entry(rng, piece, px, py, yaw, "lot")
                        self.claim(px, py, hx, hy, yaw)
                        self.rubble(rng, rng.choice([0, 2, 3]), px + 200.0 * math.cos(yaw), py + 200.0 * math.sin(yaw),
                                    math.degrees(yaw), rng.uniform(0.9, 1.3), "lot")
                        n["stub"] += 1
                else:
                    if self.rect_ok(px, py, 250.0, 250.0, 0.0):
                        self.rubble(rng, rng.choice([0, 1, 4, 6, 7, 8, 9, 13, 15]), px, py, rng.uniform(0, 360),
                                    rng.uniform(1.0, 1.8), "lot")
                        if rng.random() < 0.35:
                            self.decal(rng, rng.choice(CRATER_DECALS), px + rng.uniform(-300, 300),
                                       py + rng.uniform(-300, 300), rng.uniform(300, 650), "lotcrater", sort=2)
                        n["spill"] += 1
            x += step
        print("lots (half): %s" % n)

    @staticmethod
    def fillet(pts, at, radius, n=9):
        """The polyline with its corner at vertex index `at` replaced by an arc of `radius` (cm)."""
        pts = [np.asarray(q, float) for q in pts]
        v = pts[at]
        u1, u2 = pts[at - 1] - v, pts[at + 1] - v
        u1, u2 = u1 / np.linalg.norm(u1), u2 / np.linalg.norm(u2)
        phi = math.acos(max(-1.0, min(1.0, float(np.dot(u1, u2)))))
        d = radius / math.tan(phi / 2.0)
        bis = (u1 + u2) / np.linalg.norm(u1 + u2)
        c = v + bis * radius / math.sin(phi / 2.0)
        a0, a1 = v + u1 * d, v + u2 * d
        t0, t1 = math.atan2(*(a0 - c)[::-1]), math.atan2(*(a1 - c)[::-1])
        dt = (t1 - t0 + math.pi) % (2.0 * math.pi) - math.pi
        arc = [c + radius * np.array([math.cos(t0 + dt * k / (n - 1)), math.sin(t0 + dt * k / (n - 1))]) for k in range(n)]
        return pts[:at] + arc + pts[at + 1:]

    def smooth(self, pts, radius=1500.0, min_tangent=900.0):
        """r5: every interior bend of a polyline filleted (radius capped so a fillet never takes more than 45 % of a
        segment), so the splines bend in curves instead of the sharp corners the fine resampling would keep."""
        pts = [np.asarray(q, float) for q in pts]
        i = 1
        while i < len(pts) - 1:
            u1, u2 = pts[i - 1] - pts[i], pts[i + 1] - pts[i]
            l1, l2 = np.linalg.norm(u1), np.linalg.norm(u2)
            phi = math.acos(max(-1.0, min(1.0, float(np.dot(u1, u2) / (l1 * l2)))))
            if phi > math.radians(175.0):
                i += 1
                continue
            # r5: shallow bends got a ~2.6 m fillet from the radius alone and still read as kinks -> at least 9 m
            d = min(max(radius / math.tan(phi / 2.0), min_tangent), 0.45 * min(l1, l2))
            n = 5 if phi > math.radians(150.0) else 9
            arc = self.fillet(pts, i, d * math.tan(phi / 2.0), n)
            pts = [np.asarray(q, float) for q in arc]
            i += n
        return pts

    @staticmethod
    def resample(g, step=1400.0, fine=350.0, turn_deg=8.0):
        """Spline control points along a line: ~step apart on straight runs, closer where it bends (r5: corners and
        the HQ fillet kept their shape instead of being cut by a 14 m chord)."""
        L = g.length
        n = max(2, int(math.ceil(L / fine)) + 1)
        dense = [np.array(g.interpolate(L * i / (n - 1)).coords[0]) for i in range(n)]
        keep = [dense[0]]
        last_dir = None
        for i in range(1, n - 1):
            d = dense[i + 1] - dense[i]
            d = d / (np.linalg.norm(d) or 1.0)
            since = np.linalg.norm(dense[i] - keep[-1])
            if last_dir is None:
                last_dir = d
            bend = math.degrees(math.acos(max(-1.0, min(1.0, float(np.dot(d, last_dir))))))
            if since >= step - 1.0 or (bend > turn_deg and since > fine * 0.9):
                keep.append(dense[i])
                last_dir = d
        if np.linalg.norm(dense[-1] - keep[-1]) < fine * 0.5 and len(keep) > 1:
            keep[-1] = dense[-1]
        else:
            keep.append(dense[-1])
        return [[round(float(q[0]), 1), round(float(q[1]), 1)] for q in keep]

    def lane_sources(self):
        """r5: the lane lines before cutting, as (id, kind, visual width, line, base GroundOffset, yields).
        - The HQ fork: flank + east are one through road round a 12 m fillet ('hq_a', on top), split at HQ_SPLIT so
          its east end ('hq_b') can lie under the canal road (else the order of layers would be a cycle).
        - A side road / track ends at the edge of every road in its yields and lies 3 cm lower there.
        - The promenade loop's seam moved from the SW corner (where the island track crossed it) to mid west side."""
        sp = self.spec
        P = {p.id: np.asarray(p.pts, float) for p in sp.paths}
        flank, east = P["flank_w_s"][::-1].tolist(), P["east_s"].tolist()
        k = next(i for i, q in enumerate(east) if math.hypot(q[0] - HQ_SPLIT[0], q[1] - HQ_SPLIT[1]) < 1.0)
        fork = LineString(self.smooth(flank + east[1:]))
        e0, e1 = np.asarray(east[k], float), np.asarray(east[k + 1], float)
        cut_at = fork.project(Point(e0 + (e1 - e0) / np.linalg.norm(e1 - e0) * 2500.0))   # 25 m past the bend
        hq_a = list(substring(fork, 0.0, cut_at + 60.0).coords)                           # 60 cm over hq_b's start
        hq_b = list(substring(fork, cut_at, fork.length).coords)
        prom = [[0.0, -3400.0]] + P["prom"].tolist()[:4] + [[0.0, -3400.0]]       # the seam at mid west side
        road_w = lambda pid: 1300.0 if pid.startswith("main_") else (sp.by_id[pid].width or 1000.0) * 0.8
        sm = self.smooth
        src = [("hq_a", "sett", road_w("east_s"), hq_a, LANE_Z["top"], ["ufer_s~N"]),
               ("hq_b", "sett", road_w("east_s"), hq_b, LANE_Z["side"], ["ufer_s"]),
               ("main_s", "sett", 1300.0, sm(P["main_s"]), LANE_Z["main"], ["hq_a", "prom"]),
               ("ufer_s", "sett", road_w("ufer_s"), sm(P["ufer_s"]), LANE_Z["ufer"], ["main_s", "hq_a"]),
               ("prom", "sett", (sp.by_id["prom"].width or 1000.0) * 0.8, sm(prom), LANE_Z["top"], [])]
        for pid in ("cross_s", "foot_s", "tram_s", "mine_track_s", "island_track_s"):
            w = 520.0 if sp.by_id[pid].kind == "track" else 320.0
            src.append((pid, "track", w, sm(P[pid]), LANE_Z["track"], ["hq_a", "hq_b", "ufer_s", "prom"]))
        # r7: the SE town's back streets (straight, square to the terraces); the long ones (along y) stop at the
        # cross streets, the cross streets at the HQ road
        # who stops at whom: a street that ends on another yields to it (T); where both run through, the long one
        # (along y) yields. bs_q2/q3 end on bs_b, bs_b passes q0/q1 and ends on q3's corner.
        roads = ["hq_a", "hq_b", "main_s", "ufer_s"]
        ylds = {"bs_a": ["bs_q0", "bs_q1", "bs_q2", "bs_q3"] + roads, "bs_b": ["bs_q0", "bs_q1"] + roads,
                "bs_q0": roads, "bs_q1": roads, "bs_q2": ["bs_b"] + roads, "bs_q3": ["bs_b"] + roads}
        for bid, pts, _ in BACKSTREETS:
            y = ylds[bid]
            src.append((bid, "sett", BACKSTREET_W, [list(p) for p in pts],
                        LANE_Z["side"] - (0.0 if bid.startswith("bs_q") else 2.0), y))
        return src

    def rail_crossings(self):
        """r7 (owner: 'make sure the road crossings are fixed, as on the Berlin convoy map'): every lane part over
        rail_s / rail_n gets a level crossing: the rail panels there are lifted so the head sits 5 cm over the lane
        (spi_map_build), a plank deck (spi_rail_meshes) and a St Andrew's cross at both approaches. The south lane
        parts against both rails; the twins are the turned copies."""
        rails = {}
        for pid in ("rail_s", "rail_n"):
            pts = np.asarray(self.spec.by_id[pid].pts, float)
            rails[pid] = LineString(extend_end(extend_start(pts, 6000.0), 6000.0))
        south = []
        for ln in self.lane_list:
            if ln["name"].endswith("_N"):
                continue
            line = LineString(ln["points"])
            for pid, rl in rails.items():
                hit = line.intersection(rl)
                for p in getattr(hit, "geoms", [hit]):
                    if p.is_empty or p.geom_type != "Point":
                        continue
                    sl, sr = line.project(p), rl.project(p)
                    a0, a1 = line.interpolate(max(sl - 100, 0)), line.interpolate(min(sl + 100, line.length))
                    r0, r1 = rl.interpolate(max(sr - 100, 0)), rl.interpolate(min(sr + 100, rl.length))
                    lyaw = math.degrees(math.atan2(a1.y - a0.y, a1.x - a0.x))
                    ryaw = math.degrees(math.atan2(r1.y - r0.y, r1.x - r0.x))
                    south.append({"lane": ln["name"], "rail": pid, "x": round(p.x, 1), "y": round(p.y, 1),
                                  "lane_yaw": round(lyaw, 2), "rail_yaw": round(ryaw, 2), "width": ln["width"],
                                  "offset": ln["offset"], "kind": ln["kind"]})
        rng = random.Random(713)
        for c in south:
            h = math.radians(c["lane_yaw"])
            dx, dy, rx, ry_ = math.cos(h), math.sin(h), math.sin(h), -math.cos(h)
            sa = abs(math.sin(math.radians(c["lane_yaw"] - c["rail_yaw"])))
            along, side = 520.0 / max(sa, 0.5), c["width"] / 2.0 + 90.0
            others = [LineString(l["points"]).buffer(l["width"] / 2.0 + 80.0) for l in self.lane_list
                      if l["name"] != c["lane"] and not l["name"].endswith("_N")]
            for k, sg in enumerate((-1, 1)):
                a_ = along
                while True:                       # past a road that runs beside the rail (the flank road at ufer_s)
                    x, y = c["x"] + sg * dx * a_ - sg * rx * side, c["y"] + sg * dy * a_ - sg * ry_ * side
                    if a_ > 2600.0 or not any(o.contains(Point(x, y)) for o in others):
                        break
                    a_ += 100.0
                self.mesh("Andreaskreuz_%s_%s_%d" % (c["lane"], c["rail"], k), "Rails/Crossings", ANDREAS, x, y,
                          c["lane_yaw"] - 90.0 + (180.0 if sg > 0 else 0.0), dz=-8.0, collision=False, nav=False)
            self.claim(c["x"], c["y"], 700.0, 700.0, 0.0)
        twins = []
        for c in south:
            t = dict(c, lane=c["lane"] + "_N", rail="rail_n" if c["rail"] == "rail_s" else "rail_s",
                     x=-c["x"], y=-c["y"], lane_yaw=round((c["lane_yaw"] + 180.0) % 360.0, 2),
                     rail_yaw=round((c["rail_yaw"] + 180.0) % 360.0, 2))
            twins.append(t)
        for i, c in enumerate(south + twins):
            c["id"] = "X%02d" % i
        self.crossings = south + twins
        print("rail crossings (south): %s" % [(c["lane"], c["rail"], c["x"], c["y"],
                                                round((c["lane_yaw"] - c["rail_yaw"]) % 180.0, 1)) for c in south])

    def lanes(self):
        """Street surfaces: Berlin sett lane splines on the roads, track splines on the tracks (bku_r5 LANE_BP), cut
        where they meet the canal (the bridge decks carry the road over). r5 (owner: 'improve the roads connections
        where roads come together'): every side road / track stops at the edge of the road it joins and lies under it
        (lower GroundOffset), the HQ fork is one curved road with main joining it, and each mouth is recorded in
        self.mouths for junction_decals()."""
        out = []
        cut = self.water_poly.buffer(250.0)
        lim = SIZE / 2.0 - 300.0
        src = self.lane_sources()
        through = {}
        for sid, kind, w, pts, z, _ in src:
            line = LineString(np.asarray(pts, float))
            through[sid] = (line, w, z)
            if sid != "prom":
                through[sid + "~N"] = (affinity.scale(line, -1.0, -1.0, origin=(0, 0)), w, z)
        self.mouths = []
        for sid, kind, w, pts, z, yields in src:
            line = LineString(np.asarray(pts, float))
            bufs = [through[t][0].buffer(through[t][1] / 2.0 - 40.0) for t in yields if t in through and t != sid]
            body = line.difference(cut).intersection(box(-lim, -lim, lim, lim))
            if bufs:
                body = body.difference(unary_union(bufs))
            parts = [g for g in getattr(body, "geoms", [body]) if not g.is_empty and g.length > 1500.0]
            parts.sort(key=lambda g: line.project(Point(g.coords[0])))
            for k, g in enumerate(parts):
                ctrl = self.resample(g)
                zz = z
                for end, nxt in ((ctrl[0], ctrl[1]), (ctrl[-1], ctrl[-2])):
                    for t in yields:
                        if t not in through or t == sid:
                            continue
                        tl, tw, tz = through[t]
                        if tl.distance(Point(end)) < tw / 2.0 + 120.0:
                            zz = min(zz, tz - 3.0)
                            self.mouths.append({"at": end, "inward": (end[0] - nxt[0], end[1] - nxt[1]), "side": sid,
                                                "kind": kind, "w": w, "through": t})
                            break               # one mouth per end (the cross track ends where hq_a meets hq_b)
                name = "%s_%d" % (sid, k)
                out.append({"name": name, "kind": kind, "width": w, "points": ctrl, "offset": zz})
                if sid != "prom":
                    out.append({"name": name + "_N", "kind": kind, "width": w, "offset": zz,
                                "points": [[-a, -b] for a, b in ctrl]})
        print("lanes: %d parts, %d mouths (south)" % (len(out), len(self.mouths)))
        return out

    def junction_decals(self):
        """r5: dress each mouth where a side road / track meets a road: torn setts and paving rubble across a road
        mouth (they hide the through road's kerb line there), a dust spill onto the road and fading ruts at a track."""
        rng = random.Random(611)
        P = {}
        for sid, kind, w, pts, z, _ in self.lane_sources():
            P[sid] = (LineString(np.asarray(pts, float)), w)
            if sid != "prom":
                P[sid + "~N"] = (LineString(-np.asarray(pts, float)), w)
        n = 0
        for m in self.mouths:
            tl, tw = P[m["through"]]
            at = np.asarray(m["at"], float)
            s = tl.project(Point(at))
            q = np.asarray(tl.interpolate(s).coords[0])
            q2 = np.asarray(tl.interpolate(min(s + 50.0, tl.length)).coords[0])
            q1 = np.asarray(tl.interpolate(max(s - 50.0, 0.0)).coords[0])
            tv = (q2 - q1) / (np.linalg.norm(q2 - q1) or 1.0)
            nv = (at - q) / (np.linalg.norm(at - q) or 1.0)
            along_t = math.degrees(math.atan2(tv[1], tv[0]))
            sv = np.asarray(m["inward"], float)
            sv = sv / (np.linalg.norm(sv) or 1.0)
            along_s = math.degrees(math.atan2(sv[1], sv[0]))
            edge = q + nv * (tw / 2.0 - 60.0)
            # r7 (owner: the pale torn-sett strips and the beige dust blob at the mouths): as the convoy map, a dark
            # mud wash where the side road runs in, grit at the corners, and only now and then a little scrap
            d = q + nv * (tw / 2.0 - 40.0)
            self.decal(rng, rng.choice(DIRT_DECALS), d[0], d[1], m["w"] * 1.25, "junction",
                       yaw=along_t + rng.uniform(-12, 12), sort=4, size2=m["w"] * 0.7)
            f = at - sv * rng.uniform(150, 260)
            self.decal(rng, rng.choice(DIRT_DECALS), f[0], f[1], m["w"] * 0.9, "junction",
                       yaw=along_s + rng.uniform(-12, 12), sort=4, size2=m["w"] * 0.6)
            n += 2
            for sd in (-1.0, 1.0):
                if rng.random() < (0.55 if m["kind"] == "sett" else 0.3):
                    c = edge + tv * sd * (m["w"] / 2.0 + rng.uniform(60, 180)) + nv * rng.uniform(60, 200)
                    self.strip(rng, RUB + rng.choice(["15_GritSpill", "13_SteelScrap", "02_MasonryStrip"]),
                               c[0], c[1], along_t + rng.uniform(-30, 30), rng.uniform(300, 420), rng.uniform(200, 300),
                               "junction", sort=4)
                    n += 1
        print("junction decals (south): %d at %d mouths" % (n, len(self.mouths)))

    # ---- paint --------------------------------------------------------------------------------------------------
    def build_layers(self):
        sp = self.spec
        n_big, n_mid, n_fine = fbm(81, 60.0, 3), fbm(82, 18.0, 2), noise(83, 5.0)
        ruin_mask = np.zeros(SHAPE, dtype=bool)
        for e in self.ruins:
            r, c = self.rc(e["x"], e["y"])
            if 0 <= r < V and 0 <= c < V:
                ruin_mask[max(r - 6, 0):r + 7, max(c - 6, 0):c + 7] = True
        stain = soft(ndimage.binary_dilation(ruin_mask, iterations=4), 4)
        W = {name: np.zeros(SHAPE) for name in LAYERS}
        W["BerlinRubble"] += 1.0
        ash = np.clip(0.3 + 0.22 * n_big + 0.12 * n_mid, 0.0, 1.0)
        rough = np.zeros(SHAPE, dtype=bool)
        lots = np.zeros(SHAPE, dtype=bool)
        for r in sp.regions:
            if r.id.startswith("blk_"):
                if r.kind == "rough":
                    rough |= self.masks[r.id]
                elif r.kind == "fields":
                    lots |= self.masks[r.id]
        ash = np.maximum(ash, 0.75 * soft(rough | self.both("craters"), 6))
        ash = np.clip(ash - 0.5 * stain, 0.0, 1.0)
        W["BerlinAsh"] += 1.4 * ash
        patch = smoothstep(-0.75, -0.15, 0.7 * fbm(84, 4.0, 2) + 0.5 * n_mid)
        main = smoothstep(880.0, 700.0, self.main_d + 60.0 * n_fine)
        gutter = smoothstep(780.0, 880.0, self.main_d) * smoothstep(1080.0, 960.0, self.main_d) * \
            np.clip(0.55 + 0.7 * n_fine + 0.3 * n_mid, 0.0, 1.0)
        side = 0.55 * smoothstep(560.0, 420.0, self.street_d) * np.clip(patch + 0.3, 0.0, 1.0)
        yard_soft = soft(self.both("quay") | self.both("tram_depot"), 9)
        yards = smoothstep(0.35, 0.75, yard_soft + 0.45 * n_mid + 0.15 * n_fine)
        island = soft(self.region("island"), 4) * (1.0 - soft(self.region("lustgarten"), 3)) * \
            np.clip(0.7 + 0.4 * n_fine + 0.3 * n_mid, 0.0, 1.0)
        cobble = np.maximum.reduce([side, 0.85 * yards * patch, 0.75 * island])
        W["BerlinCobble"] += 3.0 * cobble
        # r4: r2's solid cobble over the whole 69 m start yard read as a pale bald disc in the top view: patchy again
        start = soft(self.both("start_yard"), 5) * smoothstep(0.05, 0.45, fbm(88, 10.0, 2) + 0.35)
        W["BerlinCobble"] += 1.8 * start
        glass = soft(self.both("craters"), 6) * np.clip(0.4 + 0.5 * n_mid + 0.3 * n_fine, 0.0, 1.0)
        gr, gc = np.gradient(self.plateau)
        shoulder = smoothstep(4.0, 16.0, np.hypot(gr, gc))
        top = smoothstep(40.0, 100.0, self.plateau) * (1.0 - shoulder)
        W["BerlinAsh"] += 0.9 * shoulder * np.clip(0.5 + 0.6 * n_fine, 0.0, 1.0) + 0.6 * gutter
        W["BerlinAsh"] *= 1.0 - 0.6 * top
        glass = np.maximum(glass, 0.35 * shoulder * (n_fine > 0.25))
        for x, y, rad, _ in self.craters:
            glass = np.maximum(glass, 0.5 * smoothstep(1.4, 0.6, self.dist_point((x, y)) / rad))
        W["BerlinGlass"] += 1.6 * glass
        street_band = np.maximum.reduce([main, smoothstep(700.0, 450.0, self.street_d)])
        green = soft(self.region("lustgarten") | self.both("friedhof"), 4) * smoothstep(-0.25, 0.25, n_mid + 0.5 * n_fine)
        scrub = np.maximum.reduce([green * (1.0 - street_band) * (1.0 - 0.7 * top),
                                   0.8 * soft(lots, 3) * smoothstep(-0.3, 0.2, n_fine + 0.3),
                                   0.4 * smoothstep(0.25, 0.6, fbm(86, 16.0, 2)) * (1.0 - cobble) * stain])
        W["BerlinScrub"] += 1.6 * scrub
        # r6: the walled gardens are overgrown (the rects are the south ones: both halves stamped, sym() averages)
        gmask = np.zeros(SHAPE, dtype=bool)
        for gx, gy, ghx, ghy, gyaw in self.garden_rects + [(-a, -b, c, d, e + math.pi) for a, b, c, d, e in
                                                           self.garden_rects]:
            ca, sa = math.cos(gyaw), math.sin(gyaw)
            lx = (self.X - gx) * ca + (self.Y - gy) * sa
            ly = -(self.X - gx) * sa + (self.Y - gy) * ca
            gmask |= (np.abs(lx) <= ghx - 60.0) & (np.abs(ly) <= ghy - 60.0)
        garden = soft(gmask, 2) * np.clip(0.75 + 0.5 * n_fine + 0.3 * n_mid, 0.0, 1.0)
        W["BerlinScrub"] += 3.0 * garden
        W["BerlinAsh"] *= 1.0 - 0.6 * garden
        mud = smoothstep(CANAL_HALF + 400.0, CANAL_HALF + 100.0, self.canal_d) * (1.0 - cobble)
        mud = np.maximum(mud, 0.55 * smoothstep(340.0, 150.0, self.track_d) *
                         smoothstep(-0.35, 0.25, n_mid + 0.6 * n_fine))
        mud = np.maximum(mud, 0.45 * smoothstep(220.0, 100.0, self.lane_d))
        mud = np.maximum(mud, 0.75 * gutter * np.clip(0.6 + 0.6 * n_fine, 0.0, 1.0))
        for x, y, rad, _ in self.craters:
            mud = np.maximum(mud, 0.9 * smoothstep(0.8, 0.25, self.dist_point((x, y)) / rad))
        for sgn in (1, -1):
            dm = self.dist_point((sgn * MINE_C[0], sgn * MINE_C[1]))
            mud = np.maximum(mud, smoothstep(MINE_WALL_R + 500.0, MINE_WALL_R - 300.0, dm) *
                             np.clip(0.45 + 0.5 * n_fine + 0.3 * n_mid, 0.0, 1.0))   # r2: read as a brush ring
        mud = np.maximum(mud, 0.3 * stain * np.clip(0.6 + 0.8 * n_fine, 0.0, 1.0))
        mud = np.maximum(mud, 1.0 * self.in_canal)
        W["BerlinMud"] += 1.6 * mud
        mottle = smoothstep(0.1, 0.45, fbm(91, 9.0, 2) + 0.25 * n_fine) * (1.0 - cobble)
        W["BerlinAsh"] += 0.45 * mottle
        ballast = smoothstep(300.0, 200.0, self.rail_d)
        W["BerlinGlass"] += 1.4 * ballast
        W["BerlinAsh"] += 0.8 * ballast
        for name in LAYERS:
            W[name] *= (1.0 - main)
        W["BerlinCobble"] += 8.0 * main
        W["BerlinMud"] += 4.0 * gutter
        W["BerlinAsh"] += 1.2 * gutter
        W = {k: sym(v) for k, v in W.items()}
        total = sum(W.values()) + 1e-9
        out, acc = {}, np.zeros(SHAPE)
        for name in LAYERS:
            out[name] = np.floor(W[name] / total * 255.0)
            acc += out[name]
        out["BerlinRubble"] += 255.0 - acc
        self.W = {name: np.clip(out[name], 0, 255).astype(np.uint8) for name in LAYERS}

    # ---- checks -------------------------------------------------------------------------------------------------
    def reach(self, start, blocked):
        lab, _ = ndimage.label(~blocked)
        r, c = self.rc(*start)
        return lab == lab[r, c]

    def check(self):
        steep = self.slope > NAV_MAX_SLOPE_DEG
        blocked = steep | ~self.inside
        lines = []
        z = self.Z[self.inside]
        lines.append("heights inside: %.0f..%.0f cm; landscape %.0f..%.0f cm" % (z.min(), z.max(), self.Z.min(),
                                                                                 self.Z.max()))
        lines.append("height field symmetric: max |Z - turned Z| = %.3f cm" % np.abs(self.Z - self.Z[::-1, ::-1]).max())
        full = self.reach(self.pt("hq_s"), blocked)
        for f in self.spec.features:
            if not f.points or f.kind in ("bridge", "landmark"):
                continue
            r, c = self.rc(*f.points[0])
            lines.append("reach from hq_s %-16s %s  z %5.0f" % (f.id, bool(full[r, c]), self.Z[r, c]))
        for fid, d in self.dams.items():
            r, c = self.rc(*d["centre"])
            lines.append("dam %-14s on reach %s, z %.0f, slope %.1f, deck span %.0f..%.0f" % (
                fid, bool(full[r, c]), self.Z[r, c], self.slope[r, c], d["span"][0], d["span"][1]))
        quay = (self.canal_d > QUAY_FOOT + 30.0) & (self.canal_d < CANAL_HALF - 30.0) & self.inside & \
            ~ndimage.binary_dilation(self.dam, iterations=2)
        lines.append("quay wall slope deg p5 %.1f p50 %.1f (must stay > %.0f)" % (
            np.percentile(self.slope[quay], 5), np.percentile(self.slope[quay], 50), NAV_MAX_SLOPE_DEG))
        bed = (self.canal_d < QUAY_FOOT - 100.0) & self.inside & ~ndimage.binary_dilation(self.dam, iterations=3)
        lines.append("canal bed cells reachable from hq_s: %d (must be 0)" % int((full & bed).sum()))

        def shut(ids):
            b = blocked.copy()
            for fid in ids:
                p = self.dams[fid]["centre"]
                rr, cc = self.rc(*p)
                b[max(rr - 18, 0):rr + 19, max(cc - 18, 0):cc + 19] = True
            return b
        all_ids = list(self.dams)
        lines.append("all six crossings shut: hq_n reachable from hq_s %s (must be False)" %
                     bool(self.reach(self.pt("hq_s"), shut(all_ids))[self.rc(*self.pt("hq_n"))]))
        for fid in all_ids:
            rr = self.reach(self.pt("hq_s"), shut([k for k in all_ids if k != fid]))
            lines.append("only %-14s open: from hq_s reach island %s, north bank (hq_n) %s" % (
                fid, bool(rr[self.rc(0.0, 3000.0)]), bool(rr[self.rc(*self.pt("hq_n"))])))
        mine_ok = []
        for sgn, tag in ((1, "s"), (-1, "n")):
            r, c = self.rc(sgn * MINE_C[0], sgn * MINE_C[1])
            mine_ok.append("%s floor z %.0f reach %s" % (tag, self.Z[r, c], bool(full[r, c])))
        lines.append("mine pit: %s" % "; ".join(mine_ok))
        lines.append("walkable share of play area: %.1f %%" % (100.0 * (full & self.inside).sum() / self.inside.sum()))
        # r2: the dressing too (smoke r1b: a heap + hedgehog + tower shut the island to tanks and nothing caught it)
        occ = self.dress_blockers()
        grow = int(math.ceil(VEHICLE_R / 100.0))
        veh_blocked = blocked | ndimage.binary_dilation(occ, iterations=grow)
        inf_blocked = blocked | ndimage.binary_dilation(occ, iterations=1)
        for tag, b in (("vehicle", veh_blocked), ("infantry", inf_blocked)):
            rr = self.reach(self.pt("hq_s"), b)
            miss = []
            targets = [(f.id, f.points[0]) for f in self.spec.features if f.points and f.kind in ("resource", "capture")]
            targets += [("hq_n", self.pt("hq_n")), ("lane_w", ISLAND_LANE[2]), ("lane_e", (-ISLAND_LANE[2][0], -ISLAND_LANE[2][1]))]
            for fid, pt in targets:
                # a node is a blocker itself in game: test a ring 9 m round it
                ok = False
                for ang in range(0, 360, 20):
                    x, y = pt[0] + 900.0 * math.cos(math.radians(ang)), pt[1] + 900.0 * math.sin(math.radians(ang))
                    r_, c_ = self.rc(x, y)
                    if 0 <= r_ < rr.shape[0] and 0 <= c_ < rr.shape[1] and rr[r_, c_]:
                        ok = True
                        break
                if not ok and fid not in ("dom_capture",):
                    miss.append(fid)
            lines.append("dress reach (%s, blockers +%d cm): unreachable from hq_s: %s" % (
                tag, grow * 100 if tag == "vehicle" else 100, miss or "none"))
        self.dress_occ = occ
        self.reach_full = full
        text = "\n".join(lines)
        with open(os.path.join(OUT, "check.txt"), "w") as handle:
            handle.write(text)
        print(text)

    def dress_blockers(self):
        """Grid of cells a nav-blocking dress piece covers: ruin pieces, nav meshes, heaps / hedgehogs / trees."""
        occ = np.zeros(self.Z.shape, bool)

        def stamp(cx, cy, hx, hy, yaw):
            ca, sa = math.cos(yaw), math.sin(yaw)
            ex, ey = abs(hx * ca) + abs(hy * sa), abs(hx * sa) + abs(hy * ca)
            r0, c0 = self.rc(cx - ex, cy - ey)
            r1, c1 = self.rc(cx + ex, cy + ey)
            ra, rb = sorted((r0, r1))
            ca_, cb_ = sorted((c0, c1))
            ra, ca_ = max(ra, 0), max(ca_, 0)
            rb, cb_ = min(rb, occ.shape[0] - 1), min(cb_, occ.shape[1] - 1)
            if rb < ra or cb_ < ca_:
                return
            rs, cs = np.mgrid[ra:rb + 1, ca_:cb_ + 1]
            wx, wy = self.X[rs, cs], self.Y[rs, cs]
            lx, ly = (wx - cx) * ca + (wy - cy) * sa, -(wx - cx) * sa + (wy - cy) * ca
            occ[ra:rb + 1, ca_:cb_ + 1] |= (np.abs(lx) <= hx) & (np.abs(ly) <= hy)

        # (claims are not stamped: set pieces claim whole yards to keep generic dress out, not as walls)
        for e in self.ruins:
            if e["kind"] == "backdrop":
                continue
            dims = KIT.get(e["piece"]) or B_DIMS.get(e["piece"])
            if not dims:
                continue
            hx, hy, ox, oy = dims
            yaw = math.radians(e["yaw"])
            ca, sa = math.cos(yaw), math.sin(yaw)
            stamp(e["x"] + ox * ca - oy * sa, e["y"] + ox * sa + oy * ca, hx, hy, yaw)
        for e in self.meshes:
            if not e.get("nav") or not e.get("collision", True):
                continue
            if "block" in e:                  # r5: long pieces (toppled tanks) give their own rectangle
                hx, hy, bx, by = e["block"]
                if e["label"].endswith("_N") or "_N_" in e["label"]:
                    bx, by = -bx, -by
                stamp(bx, by, hx, hy, math.radians(e["block_yaw"] if "block_yaw" in e else e["yaw"]))
                continue
            fit = e.get("fit") or {}
            r = 0.5 * (fit.get("xy") or fit.get("xy_max") or 200.0)
            stamp(e["x"], e["y"], r, r, 0.0)
        for e in self.actors:
            lab = e["label"]
            if "block" in e:
                hx, hy, bx, by = e["block"]
                if lab.endswith("_N") or "_N_" in lab:
                    bx, by = -bx, -by
                stamp(bx, by, hx, hy, math.radians(e["yaw"]))
                continue
            r = 320.0 if lab.startswith("Heap") else 200.0 if lab.startswith("Hedgehog") else                 120.0 if lab.startswith("Tree") else 0.0
            if r:
                stamp(e["x"], e["y"], r, r, 0.0)
        return occ

    # ---- output -------------------------------------------------------------------------------------------------
    @staticmethod
    def to_grid(a):
        return np.ascontiguousarray(a[::-1, :].T)

    def write(self):
        files = {"height": os.path.join(OUT, "SPI_height.raw").replace("\\", "/"), "layers": {}}
        heights = np.clip(np.round(32768.0 + self.to_grid(self.Z) * 128.0 / 100.0), 0, 65535).astype("<u2")
        heights.tofile(files["height"])
        for name in LAYERS:
            path = os.path.join(OUT, "SPI_layer_%s.raw" % name).replace("\\", "/")
            self.to_grid(self.W[name]).tofile(path)
            files["layers"][name] = path
        spec = self.spec
        regions = [{"id": r.id, "kind": r.kind, "label": r.label, "centre": [float(v) for v in r.geom.centre],
                    "points": [[float(a), float(b)] for a, b in r.geom.pts], "raw": r.raw} for r in spec.regions]
        features = [{"id": f.id, "kind": f.kind, "label": f.label, "radius": f.radius, "width": f.width,
                     "points": [[float(a), float(b)] for a, b in f.points], "raw": f.raw} for f in spec.features]
        paths = [{"id": p.id, "kind": p.kind, "label": p.label, "width": p.width,
                  "points": [[float(a), float(b)] for a, b in p.pts]} for p in spec.paths]
        rails = []
        for pid in ("rail_s", "rail_n"):
            pts = np.asarray(spec.by_id[pid].pts, float)
            pts = extend_end(extend_start(pts, 6000.0), 6000.0)
            rails.append([[float(a), float(b)] for a, b in pts])
        mine_rails = [[list(p) for p in self.mine_rail], [[-p[0], -p[1]] for p in self.mine_rail]]
        depot = self.depot_tracks + [[(-a[0], -a[1]) for a in t] for t in self.depot_tracks]
        layout = {
            "map": MAP_PATH, "spec": SPEC_FILE.replace("\\", "/"),
            "landscape": {"components_x": COMPONENTS, "components_y": COMPONENTS, "quads_per_component": QUADS,
                          "quad_cm": QUAD_CM, "verts_x": V, "verts_y": V, "size_x": SIZE, "size_y": SIZE,
                          "corner": [-SIZE / 2.0, -SIZE / 2.0]},
            "bounds": {"xmin": spec.xmin, "xmax": spec.xmax, "ymin": spec.ymin, "ymax": spec.ymax},
            "z_range": [float(self.Z.min()), float(self.Z.max())],
            "canal": {"lines": {k: [[float(a), float(b)] for a, b in v] for k, v in self.canal_lines.items()},
                      "half_cm": CANAL_HALF, "quay_foot_cm": QUAY_FOOT, "bed_z": CANAL_BED_Z, "water_z": WATER_Z,
                      "quay_runs": self.quay_runs, "water_tiles": self.water_tiles,
                      "water_rects": self.water_rects},
            "dams": self.dams, "rail_lines": rails, "mine_rails": mine_rails,
            "depot_tracks": [[list(map(float, p)) for p in t] for t in depot],
            "lanes": self.lane_list,
            "crossings": self.crossings,
            "depot_throat": self.depot_throat_layout(),
            "church": {"scale": CHURCH_SCALE, "nave_at": NAVE_AT, "tower_at": TOWER_AT, "yard": YARD},
            "mine": {"centre": MINE_C, "floor_r": MINE_FLOOR_R, "wall_r": MINE_WALL_R, "depth": MINE_DEPTH,
                     "ramp_bearing": MINE_RAMP_BEARING},
            "layers": LAYERS, "files": files, "regions": regions, "features": features, "paths": paths,
        }
        with open(os.path.join(OUT, "SPI_layout.json"), "w") as handle:
            json.dump(layout, handle, indent=1)
        with open(os.path.join(OUT, "SPI_dress.json"), "w") as handle:
            json.dump({"ruins": self.ruins, "feet": self.feet, "actors": self.actors, "meshes": self.meshes,
                       "stones": self.stones, "chunks": self.chunks, "decals": self.decals}, handle)
        self.preview()
        for name in LAYERS:
            print("layer %-13s mean %.3f (inside)" % (name, self.W[name][self.inside].mean() / 255.0))
        print("wrote %s" % OUT)

    def preview(self):
        colours = {"BerlinRubble": (178, 172, 163), "BerlinAsh": (104, 101, 98), "BerlinCobble": (146, 144, 141),
                   "BerlinGlass": (112, 120, 128), "BerlinScrub": (134, 124, 92), "BerlinMud": (96, 86, 74)}
        rgb = np.zeros((V, V, 3))
        for name, col in colours.items():
            rgb += (self.W[name].astype(np.float64) / 255.0)[:, :, None] * np.array(col)[None, None, :]
        gx = np.gradient(self.Z, axis=1) / QUAD_CM
        gy = np.gradient(self.Z, axis=0) / QUAD_CM
        shade = np.clip(0.9 + 1.2 * (gy - gx), 0.45, 1.3)
        rgb = np.clip(rgb * shade[:, :, None], 0, 255)
        rgb[self.in_canal] = (60, 72, 76)
        img = Image.fromarray(rgb.astype(np.uint8))
        d = ImageDraw.Draw(img)

        def px(x, y):
            r, c = self.rc(x, y)
            return (c, r)
        for e in self.ruins:
            hx, hy, ox, oy = KIT.get(e["piece"]) or B_DIMS[e["piece"]]
            yaw = math.radians(e["yaw"])
            ca, sa = math.cos(yaw), math.sin(yaw)
            cx, cy = e["x"] + ox * ca - oy * sa, e["y"] + ox * sa + oy * ca
            poly = [px(cx + u * hx * ca - v * hy * sa, cy + u * hx * sa + v * hy * ca)
                    for u, v in ((1, 1), (1, -1), (-1, -1), (-1, 1))]
            d.polygon(poly, outline=(70, 62, 58), fill=(120, 112, 106) if e["kind"] != "backdrop" else (100, 96, 92))
        for run in self.quay_runs:
            d.line([px(*p) for p in run["pts"]], fill=(200, 200, 190), width=1)
        for fid, dd in self.dams.items():
            c = px(*dd["centre"])
            d.ellipse([c[0] - 3, c[1] - 3, c[0] + 3, c[1] + 3], fill=(255, 200, 0))
        for a in self.actors:
            c = px(a["x"], a["y"])
            col = (40, 60, 30) if "Tree" in a["label"] else (90, 70, 60)
            d.ellipse([c[0] - 2, c[1] - 2, c[0] + 2, c[1] + 2], fill=col)
        for s in self.stones:
            c = px(s["x"], s["y"])
            d.point(c, fill=(200, 200, 200))
        for f in self.spec.features:
            if f.kind in ("resource", "capture", "player_start"):
                c = px(*f.points[0])
                col = {"resource": (0, 230, 200), "capture": (200, 120, 255), "player_start": (255, 80, 60)}[f.kind]
                d.rectangle([c[0] - 3, c[1] - 3, c[0] + 3, c[1] + 3], fill=col)
        r0, c0 = self.rc(self.spec.xmax, self.spec.ymin)
        r1, c1 = self.rc(self.spec.xmin, self.spec.ymax)
        d.rectangle([c0, r0, c1, r1], outline=(255, 220, 0))
        img.save(os.path.join(OUT, "preview.png"))
        sl = np.zeros((V, V, 3), dtype=np.uint8)
        sl[..., 1] = np.clip((self.Z + 500.0) / 1200.0 * 255, 0, 255)
        sl[..., 2] = np.where(self.reach_full, 90, 0)
        sl[..., 0] = np.clip(self.slope * 4, 0, 255)
        sl[self.slope > NAV_MAX_SLOPE_DEG] = (255, 0, 255)
        Image.fromarray(sl).save(os.path.join(OUT, "preview_slope.png"))


def main():
    gen = Gen()
    gen.build_heights()
    gen.build_canal()
    gen.build_dress()
    gen.build_layers()
    gen.check()
    gen.write()


if __name__ == "__main__":
    main()
