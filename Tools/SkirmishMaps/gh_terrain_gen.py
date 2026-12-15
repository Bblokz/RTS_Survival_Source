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
from shapely.geometry import LineString, Point, Polygon, box, MultiPoint
from shapely import affinity as shapely_affinity
from shapely.ops import unary_union

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
DESIGN = os.path.join(ROOT, "MapDesigner", "Skirmish", "Greenhouse")
OUT = os.environ.get("GH_TERRAIN_OUT") or os.path.join(ROOT, "Saved", "SkirmishMaps", "Greenhouse", "terrain")
KIT_JSON = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Greenhouse/Model/gh_kit.json"
MAP_PATH = "/Game/RTS_Survival/Maps/Skirmish/SK_Greenhouse"
sys.path.insert(0, DESIGN)
sys.dont_write_bytecode = True
import gen_greenhouse as GG  # noqa: E402
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gh_hex_groups as HG  # noqa: E402
import gh_paths as GP  # noqa: E402

COMPONENTS = 13                         # 819 m: the 612 m play area plus 103 m of camera margin a side
QUADS = 63
QUAD_CM = 100.0
V = COMPONENTS * QUADS + 1
SIZE = COMPONENTS * QUADS * QUAD_CM
SHAPE = (V, V)                          # work arrays: row = north..south, col = west..east
HALF = 30600.0
LAYERS = ["BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud",
          "GHMoss", "GHLeaf", "GHGravel", "GHPeat"]          # landscape pass 12-13: M_RTS_Landscape_Greenhouse
MAX_LAYERS = 10                         # per landscape component; 8 cut straight seams at component borders (12-13 read 2): 99 of 169 need 9-10
LAYER_ALIKE = {                         # nearest look (value, hue) first: where the cap drops a layer its weight goes there
    "GHPeat": ("BerlinMud", "GHLeaf", "BerlinScrub", "GHMoss"), "GHMoss": ("BerlinScrub", "GHLeaf", "BerlinMud", "GHPeat"),
    "GHLeaf": ("BerlinScrub", "GHPeat", "BerlinMud", "GHMoss"), "BerlinMud": ("GHPeat", "BerlinScrub", "GHLeaf", "GHMoss"),
    "BerlinScrub": ("GHLeaf", "GHMoss", "BerlinMud", "GHPeat"), "GHGravel": ("BerlinAsh", "BerlinCobble", "BerlinRubble"),
    "BerlinAsh": ("GHGravel", "BerlinCobble", "BerlinRubble"), "BerlinCobble": ("BerlinAsh", "GHGravel", "BerlinRubble"),
    "BerlinRubble": ("GHGravel", "BerlinAsh", "BerlinCobble", "BerlinGlass"), "BerlinGlass": ("BerlinRubble", "BerlinAsh", "GHGravel")}
MOD = 500.0                             # kit module length
INF_CLEAR = 220.0                       # built clear width of every infantry-only opening
STAIR_SHALLOW_CUT = 120.0               # a stair whose floor beside lies at most this far above it keeps its walls on its slope
INF_MAX = 600.0                         # design openings up to this width are infantry-only
CLASSES = (("infantry", 45.0), ("light", 130.0), ("medium", 170.0), ("heavy", 210.0))
SPEED = {"infantry": 300.0, "heavy": 400.0}          # MapDesigner's guesses, for the comparison with routes.md only

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
KIT = ENV + "Greenhouse/Kit/SM_GH_"
# round 2 (owner 2026-12-10): tall curtain walls, pylons, low walls that break, fallen roof glass (gh_r2_build.py)
R2_KIT_JSON = os.environ.get("GH_R2_KIT") or "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Greenhouse/Model/gh_r2_kit.json"
ROUND2 = os.environ.get("GH_ROUND2", "1") != "0"
HEX_SHARE = float(os.environ.get("GH_HEX_SHARE", "0.55"))       # share of the curtain wall runs that are honeycomb (0 = none)
COVER = ENV + "Greenhouse/Cover/BP_GH_"
GLASS_SPACING = float(os.environ.get("GH_GLASS_SPACING", "2500"))   # grid of the fallen roof glass clusters, cm
# Round 2d (2026-12-11, owner: hexagon like walls, larger hexagon tiles of broken glass, a few decals):
HEXCOVER_SHARE = float(os.environ.get("GH_HEXCOVER_SHARE", "0.45"))  # cover wall groups laid out on hexagon lines
HEXTILE_SHARE = float(os.environ.get("GH_HEXTILE_SHARE", "0.4"))     # fallen roof pieces that are whole hexagon cells
DECALS = os.environ.get("GH_DECALS", "1") != "0"                     # broken-glass ground decals (gh_decal_build.py)
GLASS_DECAL = ENV + "Greenhouse/Decals/MI_GH_GlassDecal_%02d_%s"
DECAL_NAMES = ["HexPaneShatter", "HexPaneBroken", "HoneycombPrint", "HexShardField", "CrumbFan", "GlassDust", "TwinHex",
               "SmallTiles"]
PATHS = os.environ.get("GH_PATHS", "1") != "0"                       # round 3: paved aisles and footpaths (gh_paths.py)
PATH_DECAL = ENV + "Greenhouse/Decals/MI_GH_PathDecal_%s"            # Aisle (large hexagon slabs), Foot (small pavers)
KERB_LEN = 250.0                                                     # SM_GH_Kerb: one kerb stone run, x 0..2.5 m
THIN = float(os.environ.get("GH_PLANT_THIN", "1.0"))                 # round 3 plant spacing factor (1 = as tuned)
ROOMS = ("dome", "potting_hall", "shipping_hall", "nursery_gallery", "fern_ravine", "propagation_lab", "orchid_court",
         "boiler_wing")
# round 3: the room's name painted on its floor (gh_floor_marks.py rows, gh_path_decal_build.py instances)
MARK_DECAL = ENV + "Greenhouse/Decals/MI_GH_FloorMark_%02d_%s"
MARKS = {"dome": (0, "Schauhaus"), "potting_hall": (1, "Topfhalle"), "shipping_hall": (2, "Versand"),
         "nursery_gallery": (3, "Anzucht"), "fern_ravine": (4, "Farnschlucht"), "propagation_lab": (5, "Labor"),
         "orchid_court": (6, "Orchideen"), "boiler_wing": (7, "Kesselhaus")}
# round 3 room pieces that collide (gh_r3_props.py): hull centre x, y and size x, y in the piece's frame, height (cm).
# A piece stands with its back (-y) to a wall and faces the room.
PROPS = {"Trolley": (0, 0, 210, 130, 140), "Rack": (0, 0, 400, 95, 250), "Crates": (0, 0, 190, 120, 110),
         "Hopper": (0, 0, 270, 270, 390), "Hopper_Fallen": (20, 0, 420, 260, 240), "SoilBay": (0, -10, 420, 300, 150),
         "PotStack": (0, 0, 150, 130, 100), "TrayTable": (0, 0, 300, 100, 94), "GlassTank": (0, 0, 190, 190, 240),
         "Staging": (0, 0, 400, 170, 132), "Chimney": (0, 95, 240, 430, 880), "Manifold": (0, 20, 350, 160, 160)}
# Round 3, second pass (2026-12-11): single pieces at the foot of the 20 m walls did not show from the game camera
# (shadow, lattice, the wall plants). Each room gets one massed group on open ground that nobody builds on instead:
# room -> (scale, rows of pieces laid end to end, lane between the rows in cm).
ROOM_BLOCKS = {
    "propagation_lab": (1.3, [[["GlassTank"] * 4, ["TrayTable"] * 3, ["TrayTable"] * 3], [["GlassTank"] * 3, ["TrayTable"] * 2, ["TrayTable"] * 2],
                              [["GlassTank"] * 3, ["TrayTable"] * 2]], 370.0),
    "potting_hall": (1.25, [[["Hopper", "SoilBay", "SoilBay", "SoilBay", "SoilBay", "Hopper"], ["PotStack"] * 8],
                            [["Hopper", "SoilBay", "SoilBay", "SoilBay", "Hopper"], ["PotStack"] * 6],
                            [["Hopper", "SoilBay", "SoilBay", "Hopper"]]], 480.0),
    "shipping_hall": (1.3, [[["Rack"] * 4, ["Rack"] * 4, ["Crates"] * 6], [["Rack"] * 3, ["Rack"] * 3, ["Crates"] * 4],
                            [["Rack"] * 3, ["Crates"] * 4]], 390.0),
}
# round 3b (three readers of the pictures: the potting hall known from its painted name only, its terrace taken for
# another room; the lab "benches and vessels"). The lab: one row of specimen tanks drawn large, tray benches in front,
# rows east-west so the name fits on the deck south of them. The potting hall: the same trade a second time on the
# hall's own floor, outside the start's 100 m, and flat traces of it on the floor the base is built on.
LAB_ROWS = (1.7, [[["GlassTank"] * 2]],
            1.6, [[["TrayTable"] * 6], [["TrayTable"] * 5], [["TrayTable"] * 4], [["TrayTable"] * 3], [["TrayTable"] * 2]])
# (r3 fifteenth: two tanks, larger benches - with four tanks "the pedestal plants dominate ... specimen display more
#  than a lab", three of three readers, 2026-12-12)
# (r3 thirteenth: the benches outweigh the tanks - "five pedestals with caged plants ... I would not say lab", three of
#  three readers, 2026-12-12; the jars only read at 3x on 1.3 m benches)
# the orchid court's display block (round 3b ninth-pass reader): scale, rows of staging end to end, largest first
ORCHID_ROWS = (1.2, [[["Staging"] * 4] * 4, [["Staging"] * 3] * 4, [["Staging"] * 3] * 3, [["Staging"] * 2] * 3])
HALL_FLOOR_BLOCKS = {
    "potting_hall": (1.25, [[["Hopper", "SoilBay", "SoilBay", "SoilBay", "Hopper"], ["PotStack"] * 8],
                            [["Hopper", "SoilBay", "SoilBay", "Hopper"], ["PotStack"] * 6],
                            [["SoilBay", "SoilBay", "Hopper"], ["PotStack"] * 5], [["SoilBay", "Hopper"], ["PotStack"] * 4],
                            [["PotStack"] * 6]], 480.0),
}
TRADE_DECAL = ENV + "Greenhouse/Decals/MI_GH_TradeDecal_%02d_%s"
TRADE_NAMES = ["PotRows", "PotsFallen", "SoilHeap", "BarrowTrail", "ShardField", "SackRows", "PalletRows", "StrawSpill", "FernBeds", "BedRows", "BedHex", "BedBorder", "BedHexPlain"]
# round 3b: the owner asked for fewer special plants ("certain areas are too crowded"). A later change to the paths
# or the rooms moves the shared plant stream and with it every count, so the counts of the save of 2026-12-11 18:29
# are a ceiling: no room may hold more small special plants than it did, no 20 m cell more than the fullest did,
# and no more cells may pass 15 than did (cap_plants).
PLANT_CAP = {"dome": 937, "potting_hall": 62, "shipping_hall": 53, "nursery_gallery": 293, "fern_ravine": 231,
             "propagation_lab": 16, "orchid_court": 373, "boiler_wing": 68, "outside": 590}
CELL_MOST, CELLS_OVER_15, CELLS_OVER_10 = 15, 0, 33          # (2026-12-12: 15 a 20 m cell, as the ninth pass reached by chance)
# planting beds (2026-12-13, owner: "de clutter the plants placements inside the green house ... decals as well to
# help organize them"): type -> (atlas cell, decal size cm, bed outline and plant spots in cell cm; gh_trade_decals.BED_SPOTS)
BED_TYPES = {
    "rows": (9, 1000.0, [(20, 110), (380, 110), (380, 290), (20, 290)],
             [(u, v) for v in (155.0, 245.0) for u in (65.0, 155.0, 245.0, 335.0)]),
    "hex": (10, 900.0, [(200 + 182 * math.cos(math.radians(a)), 200 + 182 * math.sin(math.radians(a))) for a in range(0, 360, 60)],
            [(200.0, 200.0)] + [(200 + 110 * math.cos(math.radians(a)), 200 + 110 * math.sin(math.radians(a))) for a in (30, 90, 150, 210, 270, 330)]),
    "border": (11, 1000.0, [(14, 150), (386, 150), (386, 250), (14, 250)], [(u, 200.0) for u in (50.0, 150.0, 250.0, 350.0)]),
}
# room -> (bed type, most beds, kinds (one per bed, alternating over the grid), grid pitch along the beds' yaw cm,
#          across cm, yaw: 90 = the rows run east-west, as the game camera sees them, most beds per block: one block
#          beside each painted room name)
BED_PLAN = {
    "dome": ("hex", 26, ["rosette", "creeper", "bramble", "strangler", "succulent"], 1250.0, 1080.0, 0.0, 26),
    "nursery_gallery": ("rows", 12, ["seedling", "succulent"], 1250.0, 750.0, 90.0, 4),
    "orchid_court": ("rows", 16, ["orchid", "rosette"], 1250.0, 750.0, 90.0, 4),
    "fern_ravine": ("rows", 15, ["fern", "fern", "reed"], 1250.0, 750.0, 90.0, 3),
}
# room -> (most border beds, kinds, offset of the bed's middle from the wall line cm)
BORDER_PLAN = {"dome": (18, ["moss", "rosette"], 420.0), "nursery_gallery": (10, ["succulent"], 420.0),
               "orchid_court": (10, ["orchid"], 420.0), "fern_ravine": (14, ["fern", "reed"], 420.0)}
BED_SCALE = {"creeper": 0.7, "strangler": 0.75, "fern": 0.85, "moss": 0.7}     # x the kind's mid scale (default 0.85)
BED_CELL_MOST = 15
BED_REACH = 4000.0                     # a block's beds lie within this of the name they grow from
BED_FLAT_CM = 12.0                     # a bed decal (32 cm deep) clipped where its ground fell more (read 46: "a skewed planter")
TERRACE_BEDS = 8                       # the dome's planting terrace: a block of row beds (read 46: "an empty walled bed, unfinished")
BED_REACH_DOME = 6500.0                # the dome's beds: within this of the specimen
RAISED_PITCH = 620.0                   # cm between the plants of the raised planters' rows
TRENCH_BORDER_OFF = 520.0              # the ravine's fern borders: the bed's middle this far out from the trench floor's edge                     # plants in a 20 m cell after the beds (the ceiling of cap_plants)
FERN_LOOSE = 560.0                     # cm between the ravine's loose ferns over the trench (390 before the beds)
FERN_BEDS = (3, 2, 1000.0)             # the fern ravine: most blocks, bed decals per block, decal size (two beds each)
TRACK = 1.45                # the 60 cm track and its wagons drawn at 87 cm: thin rails vanish from the game camera
PIPE_ROOMS = {"boiler_wing": 44, "fern_ravine": 22, "propagation_lab": 8}       # room -> most 5 m pipe modules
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
        self.decals = []               # ground decals: {mat, x, y, z, yaw, size, kind, color}
        self.hex_mods = []             # honeycomb curtain modules: (x, y, yaw, sx)
        self.hex_marks = []            # hexagon cover groups: (kind, x, y, bearing) spots for decals
        self.runs = []                 # (x0, y0, x1, y1, hy): everything long and thin that blocks
        self.areas = []                # shapely polygons that block
        self.discs = []                # (x, y, r) that block
        self.issues = []
        self.counts = {}
        self.plant_spots = []          # (x, y, r) of placed plants, to keep them apart
        self.path_net = []             # round 3: gh_paths.network()
        self.placed_net = []           # the network the room pieces and the cover are placed against (gh_paths_placed.json)
        self.prop_inst, self.cover_shapes, self.path_pads, self.prop_nav = [], [], [], {}
        self.ground_pylons = []        # (instance, disc, nav box) of the pylons between the halls
        self.statics = []              # blocked polygons before any cover piece stands
        self.props = []                # round 3: (name, room, polygon) of every colliding room piece
        self.soft = []                 # round 3: footprints of room pieces without collision (plants keep off)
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
        hex_rng = random.Random("gh:hex")                               # own stream: the round 2 walls stay where they were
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
                    # Honeycomb curtains (2026-12-10, owner: larger hexagon walls, not everything 90 degrees): whole
                    # runs of curtain wall, about half of them, drawn with the hexagonal modules instead.
                    honey = curtain and "SM_GH_Curtain_Hex_A" in self.r2 and hex_rng.random() < HEX_SHARE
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
                        if honey:
                            roll = hex_rng.random()
                            ctier = "Hex_A" if roll < 0.45 else ("Hex_B" if roll < 0.8 else "Hex_C")
                            self.hex_mods.append((x, y, yaw, sx))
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
            # an infantry stair's retaining walls stand at its 2 m flight, not at the drawn 5 m edge: there they showed
            # as two more plank rows beside the flight, on opposite sides above and below a rim wall ("two offset plank
            # rows ... the path steps 47 px sideways", three of three blind readers at the lab, 2026-12-12). The nav
            # boxes stay at the drawn edge (no nav change).
            # (the wall is SIDE_HY thick each side of its line: the line stands 5 cm outside the planks' edge plus that,
            # flush with the flight; at INF_CLEAR / 2 + 15 the walls covered half a metre of planks each side and read
            # as "wall end caps and extra planks pile onto the stair", two of three readers at the lab, 2026-12-12)
            vis = (INF_CLEAR - 20.0) / 2.0 + SIDE_HY + 5.0 if r["inf"] else half
            n = max(1, int(round(ln / MOD)))
            step = ln / n
            yaw = math.degrees(math.atan2(uy, ux))
            grade = (r["z1"] - r["z0"]) / ln
            def floor_beside(k, side):
                s0, s1 = k * step, (k + 1) * step
                ex0, ey0 = ax + ux * s0 + nx * side * half, ay + uy * s0 + ny * side * half
                ex1, ey1 = ax + ux * s1 + nx * side * half, ay + uy * s1 + ny * side * half
                off = 230.0
                return (self.z(ex0 + nx * side * off, ey0 + ny * side * off, self.Zpads),
                        self.z(ex1 + nx * side * off, ey1 + ny * side * off, self.Zpads))

            # an infantry stair whose two sides take different walls at one module (a deck rim crossing it at a slant:
            # a flat wall up to the deck on one side, a sloped one on the other) gets the flat one on both sides, up to
            # the higher floor: "the plank walkway is laid in two runs 25 px apart in height", two readers at the lab's
            # west stair, 2026-12-12
            mixed = {}
            if r["inf"]:
                for k in range(n):
                    zr0, zr1 = r["z0"] + grade * k * step, r["z0"] + grade * (k + 1) * step
                    kinds, tops = set(), []
                    for side in (1.0, -1.0):
                        zo0, zo1 = floor_beside(k, side)
                        if max(abs(zr0 - zo0), abs(zr1 - zo1)) >= 60.0:
                            kinds.add((zr0 - zo0) + (zr1 - zo1) < 0.0)
                        tops += [zo0, zo1]
                    if len(kinds) == 2:
                        mixed[k] = max(tops + [zr0, zr1])
            def stands_above(kk, side):
                """The flight's piece kk stands above the floor beside it (its side walls follow the slope)."""
                if not 0 <= kk < n:
                    return False
                za, zb = floor_beside(kk, side)
                da, db = r["z0"] + grade * kk * step - za, r["z0"] + grade * (kk + 1) * step - zb
                return kk not in mixed and max(abs(da), abs(db)) >= 60.0 and da + db >= 0.0

            for side in (1.0, -1.0):
                for k in range(n):
                    s0, s1 = k * step, (k + 1) * step
                    zr0, zr1 = r["z0"] + grade * s0, r["z0"] + grade * s1
                    ex0, ey0 = ax + ux * s0 + nx * side * half, ay + uy * s0 + ny * side * half
                    ex1, ey1 = ax + ux * s1 + nx * side * half, ay + uy * s1 + ny * side * half
                    zo0, zo1 = floor_beside(k, side)
                    d0, d1 = zr0 - zo0, zr1 - zo1
                    if max(abs(d0), abs(d1)) < 60.0 and k not in mixed:
                        continue
                    zmin, zmax = min(zr0, zr1, zo0, zo1), max(zr0, zr1, zo0, zo1)
                    self.navbox(ex0, ey0, ex1, ey1, SIDE_HY, zmin - 300.0, zmax + 600.0)
                    self.runs.append((ex0, ey0, ex1, ey1, SIDE_HY))
                    ex0, ey0 = ax + ux * s0 + nx * side * vis, ay + uy * s0 + ny * side * vis
                    sx = step / MOD
                    if r["inf"] and nx * side < -0.3 and (k in mixed or (d0 + d1) < 0.0):
                        # an infantry stair in a cut: its wall on the camera's side (south of the flight) stands 20 cm
                        # above the planks, not up to the floor beside: the game camera looks north 58 degrees down, and a
                        # wall top 1-3 m above the planks fell across them ("the path stops dead against a long diagonal
                        # wall", the trench-side stair, two of three readers, sixteenth pass 2026-12-12; the lab and orchid
                        # stairs read as "two plank runs at different heights" before). The landscape's 3 m blend is the
                        # bank behind it; the nav boxes stay at the drawn edge.
                        h = 180.0
                        self.add(KIT + "Retain", ex0, ey0, yaw, sx=sx, sy=3.0, sz=h / 100.0, z=zr0 + 20.0 - h,
                                 pitch=math.degrees(math.atan(grade)))
                        self.cut_low = getattr(self, "cut_low", 0) + 1
                    elif r["inf"] and k not in mixed and (d0 + d1) < 0.0 and min(d0, d1) >= -STAIR_SHALLOW_CUT and (stands_above(k - 1, side) or stands_above(k + 1, side)):
                        # an infantry stair's last metre into a terrace: its side walls keep to the planks' slope like
                        # the pieces before them, the terrace's bank behind. Built up flat to the floor they stood a full
                        # step above the treads where the pieces before had none, and from the game camera the flight read
                        # as "two pieces shifted sideways at the wall line" (potting north stair, three of three readers,
                        # read 44, 2026-12-12)
                        h = 180.0
                        self.add(KIT + "Retain", ex0, ey0, yaw, sx=sx, sy=3.0, sz=h / 100.0, z=zr0 - h,
                                 pitch=math.degrees(math.atan(grade)))
                        self.shallow_cut = getattr(self, "shallow_cut", 0) + 1
                    elif k in mixed or (d0 + d1) < 0.0:          # the ramp runs below the floor: wall up to the floor
                        top = mixed.get(k, max(zo0, zo1))
                        base = min(zr0, zr1) - 60.0
                        self.add(KIT + "Retain", ex0, ey0, yaw, sx=sx, sy=3.0, sz=(top - base) / 100.0, z=base)
                    else:                                       # the ramp stands above the floor: wall follows its slope
                        h = max(d0, d1) + 160.0
                        self.add(KIT + "Retain", ex0, ey0, yaw, sx=sx, sy=3.0, sz=h / 100.0, z=zr0 - h,
                                 pitch=math.degrees(math.atan(grade)))
            if r["inf"]:
                lo_end, up = (r["a"], 1.0) if r["z1"] > r["z0"] else (r["b"], -1.0)
                rise = abs(r["z1"] - r["z0"])
                # the flight is as wide as the doorway it climbs through (INF_CLEAR, 20 cm to spare), not the drawn 5 m:
                # at 4.4 m the rim walls' pieces either side of the 2.2 m doorway lay across the planks (fourteenth
                # reader, 2026-12-12: "diagonal wall pieces stand on the walkway"); the ramp's ground stays as drawn
                self.add(KIT + "Stair", lo_end[0], lo_end[1], yaw if up > 0 else yaw + 180.0, sx=ln / 100.0, sy=(INF_CLEAR - 20.0) / 220.0,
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


    # ---- round 3: paths -----------------------------------------------------------------------------------------
    def build_paths(self):
        """Paved aisles and footpaths (gh_paths.py) as ground decals with a kerb line along every free edge. Drawing
        only: no collision, no nav. The paved middle of a design road is 10 m, a footpath 3.6 m."""
        self.statics = list(self.areas)
        if not PATHS:
            return
        net = self.path_net = GP.network(self)
        for pid, what in GP.check(self, net):
            self.issues.append("path %s: %s" % (pid, what))
        counts = {}

        def strip(kind, a, b, width, sort):
            # the strips overlap by 0.35 x their width: on the outside of a bend 70 cm left a wedge open between two
            # strips of an aisle, and a footpath lying under the aisle showed through it as a red point
            ln = math.hypot(b[0] - a[0], b[1] - a[1])
            if ln < 5.0:
                return
            za, zb = self.z(a[0], a[1]), self.z(b[0], b[1])
            mx, my = (a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0
            zs = [self.z(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t) for t in (0.0, 0.25, 0.5, 0.75, 1.0)]
            self.decals.append({"mat": PATH_DECAL % kind, "x": round(mx, 1), "y": round(my, 1),
                                "z": round((max(zs) + min(zs)) / 2.0, 1),
                                "yaw": round(math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])) % 360.0, 2),
                                "size": round(width, 1), "size_xy": [round(ln + max(70.0, 0.35 * width), 1), round(width + 36.0, 1)],
                                "kind": "Path" + kind, "sort": sort, "depth": round(max(32.0, (max(zs) - min(zs)) / 2.0 + 34.0), 1),
                                "lift": 5.0, "color": [round(width / 1000.0, 4), 1.0, 1.0, 1.0]})
            counts[kind] = counts.get(kind, 0) + 1

        # no footpath paving on an infantry stair: the plank flight is the path there (with 2 m flights the 3.6 m brick
        # walk showed either side of the planks: "red paving shows in strips between and beside the planks",
        # sixteenth reader, 2026-12-12); the walk stops 30 cm onto each end of the flight
        # ... but a walk that crosses a flight's end (more than 35 degrees off its axis) keeps its paving, and the
        # planks start at the walk's edge: the trench walk passing the foot of the stair to the lab was cut in two
        # halves round the planks ("the two ends visibly don't line up", three of three blind readers, 2026-12-12)
        inf_ramps = [r for r in self.ramps() if r["inf"]]
        flight_of = [(r, LineString([r["a"], r["b"]]).buffer(r["w"] / 2.0 + 40.0, cap_style=2)) for r in inf_ramps]
        flights = unary_union([g_ for _r, g_ in flight_of])
        crossing = []                                                 # (ramp, crossing walk piece, walk width)
        pieces_ = []
        for p in net:
            if p["kind"] == "rail":
                continue
            for l_, w_ in GP.pieces(p):
                if p["kind"] != "foot" or not l_.intersects(flights):
                    pieces_.append((p, l_, w_))
                    continue
                across = False
                for r, g_ in flight_of:
                    inside = l_.intersection(g_)
                    for part in getattr(inside, "geoms", [inside]):
                        if part.geom_type != "LineString" or part.length < 40.0:
                            continue
                        c0, c1 = part.coords[0], part.coords[-1]
                        pl = math.hypot(c1[0] - c0[0], c1[1] - c0[1]) or 1.0
                        cosang = abs(((c1[0] - c0[0]) * r["u"][0] + (c1[1] - c0[1]) * r["u"][1]) / pl)
                        if cosang < math.cos(math.radians(35.0)):
                            across = True
                            crossing.append((r, l_, w_))
                if across:
                    pieces_.append((p, l_, w_))
                    continue
                rest = l_.difference(flights.buffer(-30.0))
                for part in getattr(rest, "geoms", [rest]):
                    if part.geom_type == "LineString" and part.length > 60.0:
                        pieces_.append((p, part, w_))
        self.trim_flights(crossing)
        self.clear_flights()
        self.seat_flights()
        for p, line_, width_ in pieces_:
            p = dict(p, width=width_)                 # (a neck: the paving wall to wall in a gap narrower than the lane)
            kind = "Aisle" if p["kind"] == "aisle" else "Foot"
            pts = list(line_.simplify(18.0).coords)
            run = [pts[0]]
            for q in pts[1:]:                     # one decal per straight piece, cut where the ground changes slope
                run.append(q)
                a, b = run[0], run[-1]
                ln = math.hypot(b[0] - a[0], b[1] - a[1])
                zs = [self.z(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t) for t in (0.0, 0.5, 1.0)]
                bent = abs(zs[1] - (zs[0] + zs[2]) / 2.0) > 14.0
                if len(run) > 2 or ln > 2400.0 or bent or abs(zs[2] - zs[0]) > 130.0:
                    if len(run) > 2:
                        strip(kind, run[0], run[-2], p["width"], 1 if kind == "Aisle" else 0)
                        run = [run[-2], run[-1]]
                    while True:
                        a, b = run[0], run[-1]
                        ln = math.hypot(b[0] - a[0], b[1] - a[1])
                        za, zb = self.z(a[0], a[1]), self.z(b[0], b[1])
                        zm = self.z((a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0)
                        steep = abs(zb - za) > 130.0 or abs(zm - (za + zb) / 2.0) > 14.0
                        if ln <= (600.0 if steep else 2400.0) or ln < 300.0:
                            break
                        cut = 500.0 if steep else 2400.0
                        m = (a[0] + (b[0] - a[0]) * cut / ln, a[1] + (b[1] - a[1]) * cut / ln)
                        strip(kind, a, m, p["width"], 1 if kind == "Aisle" else 0)
                        run = [m, b]
            if len(run) > 1:
                strip(kind, run[0], run[-1], p["width"], 1 if kind == "Aisle" else 0)
        # kerbs: along the free edge of everything paved, not through walls and not up the infantry stairs
        pads = GP.aprons(net, [self.at("hq_potting"), self.at("hq_shipping")])
        fills = GP.wedge_fills(self, net, pads)
        print("  lane wedges filled: %d %s; width tapers: %s" % (len(fills), [(round((a[0] + b[0]) / 200.0), round((a[1] + b[1]) / 200.0), round(w / 100.0, 1)) for a, b, w in fills],
                                                                [(t[0], t[1], round(t[2] / 100.0), round(t[3] / 100.0)) for t in GP.TAPER_NOTES]))
        pads = pads + fills + self.stair_landings(net, pads + fills)
        for a, b, width in pads:
            strip("Aisle", a, b, width, 1)
        for sx, sy, pid, off, beside_ in GP.APRON_NOTES:
            print("  start yard (%.0f, %.0f): %s leaves its face %.1f degrees off square, %.0f cm beside the face's middle" % (sx / 100, sy / 100, pid, off, beside_))
            if off > 10.0 or beside_ > 100.0:
                self.issues.append("path %s: meets the start yard %.0f degrees off square, %.0f cm beside the face's middle" % (pid, off, beside_))
        paved = GP.kerb_surface(net, pads)
        self.path_pads = pads
        self.path_paved = GP.surface(net, ("aisle", "foot"))
        self.placed_net = (None if os.environ.get("GH_PLACED_NET", "1") == "0" else GP.placed_net()) or net
        solid = unary_union([LineString([(a, b), (c, d)]).buffer(hy + 45.0) for a, b, c, d, hy in self.runs] + self.statics)
        stairs = unary_union([drawn.buffer(60.0) for _built, drawn, _oid, inf in self.openings() if inf])
        if getattr(self, "landing_polys", None):                       # (a stair's apron keeps its kerbs)
            stairs = stairs.difference(unary_union(self.landing_polys).buffer(40.0))
        nodes = unary_union([Point(n["x"], n["y"]).buffer(2100.0 if n["pool"] else 420.0) for n in self.nodes])
        edge = paved.boundary.difference(unary_union([solid, stairs, nodes]))
        kerbs = 0
        for g in getattr(edge, "geoms", [edge]):
            if g.geom_type != "LineString" or g.length < 60.0:
                continue
            c = list(g.simplify(14.0).coords)
            for a, b in zip(c[:-1], c[1:]):
                ln = math.hypot(b[0] - a[0], b[1] - a[1])
                if ln < 25.0:
                    continue
                n = max(1, int(round(ln / KERB_LEN)))
                sx = ln / (n * KERB_LEN)
                ux, uy = (b[0] - a[0]) / ln, (b[1] - a[1]) / ln
                yaw = math.degrees(math.atan2(uy, ux))
                for k in range(n):
                    x0, y0 = a[0] + ux * k * KERB_LEN * sx, a[1] + uy * k * KERB_LEN * sx
                    x1, y1 = x0 + ux * KERB_LEN * sx, y0 + uy * KERB_LEN * sx
                    z0, z1 = self.z(x0, y0), self.z(x1, y1)
                    self.add(KIT + "Kerb", x0, y0, yaw, sx=sx, z=z0,
                             pitch=math.degrees(math.atan2(z1 - z0, KERB_LEN * sx)), collision=False)
                    kerbs += 1
        tot = {}
        for p in net:
            tot[p["kind"]] = tot.get(p["kind"], 0.0) + p["line"].length / 100.0
        print("paths: %d (%s m); decals %s; kerb stones %d" % (
            len(net), ", ".join("%s %.0f" % kv for kv in sorted(tot.items())), counts, kerbs))
        lanes = unary_union([ln.buffer(w / 2.0, cap_style=2) for p in net if p["kind"] == "aisle" for ln, w in GP.pieces(p)]
                            + [LineString([a, b]).buffer(w / 2.0, cap_style=2) for a, b, w in pads])
        self.foot_surface = unary_union([ln.buffer(w / 2.0, cap_style=2) for p in net if p["kind"] == "foot" for ln, w in GP.pieces(p)])
        self.lower_curtains(lanes)
        self.lower_walk_walls(lanes)

    def lower_walk_walls(self, lanes=None):
        """A tall or mid glazed wall module (and its pier) whose top shows over a footpath from the game camera becomes the
        low module: the camera looks north 58 to 72 degrees down from 70 m, so a 3 m top shows up to 1.6 m north and 1 m
        sideways of its foot ("the fence rail lies across the brick path", three rounds at the boiler wing's south walk,
        2026-12-12). Nav boxes stay."""
        walk = self.foot_surface.buffer(20.0)
        low, posts = [], []
        for e in self.inst:
            name = e["mesh"].rsplit("/", 1)[1]
            if not (name.startswith("SM_GH_Wall_Tall_") or name.startswith("SM_GH_Wall_Mid_")):
                continue
            yaw = math.radians(e["yaw"])
            ln = 500.0 * e["s"][0]
            seg = LineString([(e["x"], e["y"]), (e["x"] + math.cos(yaw) * ln, e["y"] + math.sin(yaw) * ln)])
            top = shapely_affinity.translate(seg, xoff=160.0).buffer(100.0)
            if top.intersects(walk) and not seg.buffer(30.0).intersects(walk):
                e["mesh"] = KIT + "Wall_Low_" + name[-1]
                low.append((round(e["x"] / 100.0), round(e["y"] / 100.0)))
                posts += [seg.coords[0], seg.coords[-1]]
        for e in self.inst:
            if e["mesh"].endswith("SM_GH_Post_Tall") and any(math.hypot(e["x"] - px, e["y"] - py) < 60.0 for px, py in posts):
                e["mesh"] = KIT + "Post"
        # a tall pier standing at a lane's kerb leans over the lane from the camera ("a post leans out over the lane",
        # the nursery mouth, two readers, sixteenth pass 2026-12-12): within 2.5 m of a lane it becomes the short post
        short = []
        if lanes is not None:
            for e in self.inst:
                if e["mesh"].endswith("SM_GH_Post_Tall") and lanes.distance(Point(e["x"], e["y"])) < 250.0:
                    e["mesh"] = KIT + "Post"
                    short.append((round(e["x"] / 100.0), round(e["y"] / 100.0)))
        print("  walls lowered where their top shows over a walk: %d %s; tall posts at a lane made short: %d %s" % (len(low), low, len(short), short))

    def seat_flights(self):
        """SM_GH_Stair is a unit flight of six steps scaled to the whole rise: on a 4 m rise each riser was 67 cm, and
        the first stood that high above the floor at the foot ("the end plank stands above the lane ... casts a dark
        block shadow", two of three readers at the gallery stair, sixteenth pass 2026-12-12). Each flight becomes N
        shorter flights end to end, risers about 22 cm; every tread's back edge still lies on the ramp's slope line.
        (The seventeenth pass sank whole flights one step instead: the ramp ground then covered the lower treads, "the
        walkway ends short of the lane, one plank lies loose on the paving", 2026-12-12.)"""
        out, n = [], 0
        for e in self.inst:
            if not e["mesh"].endswith("SM_GH_Stair"):
                out.append(e)
                continue
            rise, run = e["s"][2] * 100.0, e["s"][0] * 100.0
            k = max(1, int(math.ceil(rise / (6.0 * 22.0))))
            c, s_ = math.cos(math.radians(e["yaw"])), math.sin(math.radians(e["yaw"]))
            for i in range(k):
                f = dict(e)
                f["s"] = [round(run / k / 100.0, 4), e["s"][1], round(rise / k / 100.0, 4)]
                f["x"] = round(e["x"] + c * run * i / k, 1)
                f["y"] = round(e["y"] + s_ * run * i / k, 1)
                f["z"] = round(e["z"] + rise * i / k, 1)
                out.append(f)
            n += 1
        self.inst[:] = out
        print("  stair flights split into shorter flights (risers <= 22 cm): %d" % n)

    def trim_flights(self, crossing):
        """The plank flight of a stair whose end a walk crosses starts at the walk's far kerb, 20 cm clear of it."""
        for r, walk, width in crossing:
            band = walk.buffer(width / 2.0 + 20.0, cap_style=2)
            lo, up = (r["a"], 1.0) if r["z1"] > r["z0"] else (r["b"], -1.0)
            ux, uy = r["u"][0] * up, r["u"][1] * up                     # from the low end up the flight
            ln, zlo, zhi = r["ln"], min(r["z0"], r["z1"]), max(r["z0"], r["z1"])
            ins = [k * 10.0 for k in range(int(ln / 10.0) + 1) if band.contains(Point(lo[0] + ux * k * 10.0, lo[1] + uy * k * 10.0))]
            if not ins:
                continue
            for e in self.inst:
                if not e["mesh"].endswith("SM_GH_Stair") or math.hypot(e["x"] - lo[0], e["y"] - lo[1]) > 5.0:
                    continue
                if min(ins) < ln / 2.0:                                   # at the low end: the flight starts past the walk
                    s0 = max(ins) + 10.0
                    if s0 >= ln - 150.0:
                        continue
                    e["x"], e["y"] = round(lo[0] + ux * s0, 1), round(lo[1] + uy * s0, 1)
                    e["z"] = round(zlo + (zhi - zlo) * s0 / ln + 6.0, 1)
                    e["s"][0] = round((ln - s0) / 100.0, 4)
                    e["s"][2] = round((zhi - zlo) * (ln - s0) / ln / 100.0, 4)
                else:                                                     # at the top: it ends short of the walk
                    s1 = min(ins) - 10.0
                    if s1 <= 150.0:
                        continue
                    e["s"][0] = round(s1 / 100.0, 4)
                    e["s"][2] = round((zhi - zlo) * s1 / ln / 100.0, 4)
                print("  stair flight trimmed at a crossing walk: %s (%.1f m of %.1f m kept)" % (r["id"], e["s"][0], ln / 100.0))
            # its own side walls stop at the walk too ("the ravine path is cut by the long ramp ... the lower piece
            # restarts 20 px to the right", the walls ran on across the walk after the planks were trimmed, 2026-12-12)
            axis = LineString([r["a"], r["b"]])
            drop, cut = set(), 0
            for i, e in enumerate(self.inst):
                if not e["mesh"].endswith("SM_GH_Retain"):
                    continue
                yaw = math.radians(e["yaw"])
                if abs(math.cos(yaw) * r["u"][0] + math.sin(yaw) * r["u"][1]) < math.cos(math.radians(5.0)):
                    continue
                if axis.distance(Point(e["x"], e["y"])) > 260.0:
                    continue
                got = self.cut_module(e, band)
                if got == "left out":
                    drop.add(i)
                if got is not None:
                    cut += 1
            self.inst = [e for i, e in enumerate(self.inst) if i not in drop]
            print("  ... its side walls stopped at the walk: %d modules (%d left out)" % (cut, len(drop)))

    WALL_KIT = {"SM_GH_Retain": (500.0, 25.0), "SM_GH_Parapet_A": (500.0, 21.5), "SM_GH_Parapet_B": (500.0, 21.5)}

    def cut_module(self, e, region):
        """Shorten a straight wall module at the end that reaches into region, to 10 cm off it. Returns "left out" (the
        module should go: under 50 cm would stay, or both ends reach in), "crosses" (only its middle reaches in), a
        length kept in m, or None when it does not reach in."""
        name = e["mesh"].rsplit("/", 1)[1]
        mlen, hy = self.WALL_KIT[name]
        yaw = math.radians(e["yaw"])
        ux, uy = math.cos(yaw), math.sin(yaw)
        ln, half = mlen * e["s"][0], hy * e["s"][1]
        body = LineString([(e["x"], e["y"]), (e["x"] + ux * ln, e["y"] + uy * ln)])
        if body.buffer(half, cap_style=2).intersection(region).area < 400.0:
            return None
        inside = [k * 10.0 for k in range(int(ln / 10.0) + 1)
                  if Point(e["x"] + ux * k * 10.0, e["y"] + uy * k * 10.0).buffer(half).intersects(region)]
        if not inside:
            return None
        lo_, hi_ = min(inside), max(inside)
        if lo_ <= 10.0 and hi_ < ln - 50.0:                               # reaches in at its start
            keep = ln - hi_ - 10.0
            if keep < 50.0:
                return "left out"
            e["x"], e["y"] = round(e["x"] + ux * (hi_ + 10.0), 1), round(e["y"] + uy * (hi_ + 10.0), 1)
            e["s"][0] = round(keep / mlen, 4)
        elif hi_ >= ln - 10.0 and lo_ > 50.0:                              # ... at its end
            e["s"][0] = round((lo_ - 10.0) / mlen, 4)
        elif lo_ <= 10.0 and hi_ >= ln - 10.0:
            return "left out"
        else:
            return "crosses"
        return "%.1f m kept" % (e["s"][0] * mlen / 100.0)

    def clear_flights(self):
        """Rim and partition wall modules that cross a stair's line obliquely reached over its 2 m of planks (the doorway
        is 2.2 m along the wall line, less across the flight): each such module is shortened at the end that reaches
        over, to 10 cm off the planks, or left out under 50 cm. Its nav box stays (the nav probe passes as built).
        A module is tested where its top shows: the game camera looks north 58 to 72 degrees down, so a wall's top shows
        its height above the planks x cot 58 further north ("a wall chunk lies on the east plank", the lab's 4.4 m deck
        rim south of its stair, 2026-12-12)."""
        cot = 1.0 / math.tan(math.radians(58.0))
        done, drop = [], set()
        for r in self.ramps():
            if not r["inf"]:
                continue
            strip = LineString([r["a"], r["b"]]).buffer((INF_CLEAR - 20.0) / 2.0 + 10.0, cap_style=2)
            for i, e in enumerate(self.inst):
                name = e["mesh"].rsplit("/", 1)[1]
                if name not in self.WALL_KIT or i in drop:
                    continue
                yaw = math.radians(e["yaw"])
                if abs(math.cos(yaw) * r["u"][0] + math.sin(yaw) * r["u"][1]) > math.cos(math.radians(20.0)):
                    continue                                                  # the flight's own side walls
                top = e.get("z", 0.0) + 100.0 * e["s"][2]                    # (kit modules are 1 m tall at scale 1)
                along = (e["x"] - r["a"][0]) * r["u"][0] + (e["y"] - r["a"][1]) * r["u"][1]
                zf = r["z0"] + (r["z1"] - r["z0"]) * min(1.0, max(0.0, along / r["ln"]))
                lean = max(0.0, top - zf) * cot
                region = strip if lean < 10.0 else unary_union([strip, shapely_affinity.translate(strip, xoff=-lean)]).convex_hull
                got = self.cut_module(e, region)
                if got is None:
                    continue
                if got == "left out":
                    drop.add(i)
                done.append((r["id"], name, "crosses mid-module, kept" if got == "crosses" else got))
        self.inst = [e for i, e in enumerate(self.inst) if i not in drop]
        print("  wall modules cleared off stair flights: %d %s" % (len(done), done))

    def stair_landings(self, net, pads):
        """A stair whose end stands 0.4 to 4 m off a lane's kerb with no footpath at it gets a paved apron on the
        stair's own line, from 60 cm under the planks into the lane, 2.8 m wide (the flight and 40 cm each side), kerbed
        along its sides. ("a raised plank stops in mid-air next to the lane", three readers at the potting terrace stair;
        then a strip square to the lane read as "a pale rotated paving patch ... no curb", two of three, 2026-12-12.)"""
        lanes = unary_union([ln.buffer(w / 2.0, cap_style=2) for p in net if p["kind"] == "aisle" for ln, w in GP.pieces(p)]
                            + [LineString([a, b]).buffer(w / 2.0, cap_style=2) for a, b, w in pads])
        feet = unary_union([ln.buffer(w / 2.0, cap_style=2) for p in net if p["kind"] == "foot" for ln, w in GP.pieces(p)])
        out, self.landing_polys = [], []
        for r in self.ramps():
            if not r["inf"]:
                continue
            for e, sgn in ((r["a"], -1.0), (r["b"], 1.0)):
                q = Point(e)
                gap = q.distance(lanes)
                if not 40.0 <= gap <= 1600.0 or q.distance(feet) < 150.0:
                    continue
                ox, oy = r["u"][0] * sgn, r["u"][1] * sgn                  # out of the stair at this end
                k = 0.0
                while k < 1900.0 and not lanes.buffer(-150.0).contains(Point(e[0] + ox * k, e[1] + oy * k)):
                    k += 10.0
                if k >= 1900.0:
                    print("  stair landing: %s end (%.0f, %.0f) - the lane is not on its line" % (r["id"], e[0] / 100, e[1] / 100))
                    continue
                # as wide as the stair's walls (their ends stand on the apron: at the flight's width a dirt spike was left
                # between a wall end and the slanting kerb, "a raised step with nothing leading up to it", 2026-12-12)
                # (eighteenth pass, 2026-12-12: 40 cm wider than the walls and starting 1 m under the planks, it showed
                # paving beside the walls behind the head, and met a slanting kerb as "a V-shaped paving neck ... the
                # stair dropped onto the lane, not built into it", three of three at the ravine stair. Now: exactly the
                # walls' width from the head line. A wider mouth at the kerb was tried and stuck out into the floor as a
                # T: paving is laid in rectangles, the dirt wedges of a slanting kerb can't be filled exactly)
                wide = INF_CLEAR - 20.0 + 2.0 * (SIDE_HY * 2.0 + 5.0)
                a_ = (e[0] - ox * 20.0, e[1] - oy * 20.0)
                b_ = (e[0] + ox * k, e[1] + oy * k)
                out.append((a_, b_, wide))
                self.landing_polys.append(LineString([a_, b_]).buffer(wide / 2.0, cap_style=2))

                print("  stair landing: %s end (%.0f, %.0f) was %.1f m off the lane; apron %.1f m on its line" % (r["id"], e[0] / 100, e[1] / 100, gap / 100, (k + 60.0) / 100))
        return out

    # The game camera looks north, 65 degrees down: a wall hides the ground north of it for its height / tan(65).
    CAMERA_TAN = math.tan(math.radians(65.0))
    LOWER_STEPS = (("Wall_Tall_", 950.0), ("Wall_Mid_", 450.0))

    def lower_curtains(self, lanes, least=5000.0):
        """A curtain wall (19 to 26 m) standing south of a lane hid the lane from the camera: a blind reader saw "a
        standing wall across the lane" at the bay service lane and a fence end on the nursery approach's turn
        (2026-12-12). Each curtain module whose camera shadow covers 0.5 m2 or more of lane paving becomes the tallest plain
        wall module whose shadow does not (Wall_Tall, else Wall_Mid; same line, same 5 m module, same collision run)."""
        self.lowered = []
        for e in self.inst:
            name = e["mesh"].rsplit("/", 1)[1]
            if not name.startswith("SM_GH_Curtain_"):
                continue
            yaw = math.radians(e["yaw"])
            ux, uy = math.cos(yaw), math.sin(yaw)
            ln = MOD * e["s"][0]
            (lo, hi) = self.r2[name]["bounds_m_unreal"] if name in self.r2 else ((0.0, -0.3, 0.0), (5.0, 0.3, 22.0))

            def shadow(height, lean):
                # the foot (30 cm either side of the line) and the top edge, which leans `lean` cm to the module's local
                # +Y (its inside), cast north by the camera: the ground between is hidden too
                base = [(e["x"] - uy * s_ + ux * t, e["y"] + ux * s_ + uy * t) for t in (0.0, ln) for s_ in (-30.0, 30.0)]
                reach = height / self.CAMERA_TAN
                top = [(e["x"] - uy * lean + ux * t + reach, e["y"] + ux * lean + uy * t) for t in (0.0, ln)]
                return Polygon(base + top).convex_hull

            if shadow(hi[2] * 100.0, hi[1] * 100.0).intersection(lanes).area < least:
                continue
            ab = "AB"[len(self.lowered) % 2]
            for stem, height in self.LOWER_STEPS:
                if shadow(height, {"Wall_Tall_": 260.0, "Wall_Mid_": 80.0}[stem]).buffer(150.0).intersection(lanes).area < least or stem == self.LOWER_STEPS[-1][0]:
                    break
            new = KIT + stem + ab
            self.counts[name] -= 1
            self.counts[new.rsplit("/", 1)[1]] = self.counts.get(new.rsplit("/", 1)[1], 0) + 1
            self.lowered.append((round(e["x"] / 100.0), round(e["y"] / 100.0), name[6:], stem + ab))
            e["mesh"] = new
        gone = {(round(x / 100.0), round(y / 100.0)) for x, y, _a, _b in self.lowered}
        self.hex_mods = [m for m in self.hex_mods if (round(m[0] / 100.0), round(m[1] / 100.0)) not in gone]
        print("  curtain modules lowered where their camera shadow fell on a lane: %d %s" % (len(self.lowered), self.lowered))
        self.lane_surface = lanes                                     # (cut_pylons, after the pylons are placed)

    def cut_pylons(self):
        """Roof pylons leaning over a lane (see lower_curtains)."""
        lanes = getattr(self, "lane_surface", None)
        if lanes is None:
            return
        # and pylons on a footpath or an infantry stair ("a pylon standing in the middle of the plank crossing", three
        # of three readers at the lab; "pylons stand on paths", 2026-12-12): foot within 2 m of either
        walks = unary_union([getattr(self, "foot_surface", Polygon())] +
                            [LineString([r["a"], r["b"]]).buffer(r["w"] / 2.0, cap_style=2) for r in self.ramps() if r["inf"]])
        # roof pylons as the curtains: a 24 m lattice column 3 to 5 m south of a lane leans over it in the game camera,
        # and two of three blind readers saw "a cross-armed pole standing on the paving" at the nursery mouth
        # (2026-12-12). A pylon whose foot is within 3 m of lane paving, or whose camera shadow covers 1 m2 of it, goes.
        self.pylons_cut = []
        ground = {id(q[0]): q for q in self.ground_pylons}
        for e in list(self.inst):
            name = e["mesh"].rsplit("/", 1)[1]
            if not name.startswith("SM_GH_Pylon_"):
                continue
            h = (self.r2[name]["bounds_m_unreal"][1][2] * 100.0) if name in self.r2 else 2400.0
            foot = Point(e["x"], e["y"])
            lean = LineString([(e["x"], e["y"]), (e["x"] + h / self.CAMERA_TAN, e["y"])]).buffer(70.0)
            # the broken pylon's cross-arms reach 3-5 m out from its column (bounds -3.3..4.8 x -4.2..1.9 m): a 70 cm
            # line missed one whose arms lean over the ravine lane (twenty-second pass, read 41: "a telegraph pole
            # leans over the lane, cross-arms over half its width"). Sweep the mesh's turned footprint instead.
            if name in self.r2:
                (bx0, by0, _bz0), (bx1, by1, _bz1) = self.r2[name]["bounds_m_unreal"]
                ca, sa = math.cos(math.radians(e["yaw"])), math.sin(math.radians(e["yaw"]))
                rect = [(e["x"] + (u * ca - v * sa) * 100.0, e["y"] + (u * sa + v * ca) * 100.0)
                        for u, v in ((bx0, by0), (bx1, by0), (bx1, by1), (bx0, by1))]
                top = [(x + h / self.CAMERA_TAN, y) for x, y in rect]
                lean = MultiPoint(rect + top).convex_hull
            lean_wide = LineString([(e["x"], e["y"]), (e["x"] + h / math.tan(math.radians(55.0)), e["y"])]).buffer(70.0)   # (a flatter view)
            on_walk = foot.distance(walks) < 200.0 or lean_wide.intersection(walks).area >= 10000.0
            if foot.distance(lanes) >= 300.0 and lean.intersection(lanes).area < 10000.0 and not on_walk:
                continue
            self.inst[:] = [q for q in self.inst if q is not e]
            self.counts[name] = self.counts.get(name, 1) - 1
            if id(e) in ground:
                _i, disc, box = ground.pop(id(e))
                self.discs[:] = [q for q in self.discs if q is not disc]
                self.navboxes[:] = [q for q in self.navboxes if q is not box]
            self.pylons_cut.append((round(e["x"] / 100.0), round(e["y"] / 100.0)))
        self.ground_pylons = list(ground.values())
        # the dome's ribs lean 8 to 13.5 m over the ring's inside: the two hall gates' lanes run under them, and blind
        # readers saw "a lane threaded under three broken arches ... rib ends poking into the lane" at both gates
        # (two and three of three, 2026-12-12). A rib whose leaning top covers 5 m2 of lane paving becomes a low ring
        # piece (same line, module, collision run).
        RIB_LEAN = {"SM_GH_DomeRib_Tall": 1355.0, "SM_GH_DomeRib_A": 897.0, "SM_GH_DomeRib_B": 829.0}
        self.ribs_lowered = []
        for e in self.inst:
            name = e["mesh"].rsplit("/", 1)[1]
            if name not in RIB_LEAN:
                continue
            yaw = math.radians(e["yaw"])
            ux, uy = math.cos(yaw), math.sin(yaw)
            ln = MOD * e["s"][0]
            lean = RIB_LEAN[name]
            top = Polygon([(e["x"], e["y"]), (e["x"] + ux * ln, e["y"] + uy * ln),
                           (e["x"] + ux * ln - uy * lean, e["y"] + uy * ln + ux * lean), (e["x"] - uy * lean, e["y"] + ux * lean)])
            if top.intersection(lanes).area < 50000.0:
                continue
            new = KIT + "DomeRing_" + "AB"[len(self.ribs_lowered) % 2]
            self.counts[name] = self.counts.get(name, 1) - 1
            self.counts[new.rsplit("/", 1)[1]] = self.counts.get(new.rsplit("/", 1)[1], 0) + 1
            self.ribs_lowered.append((round(e["x"] / 100.0), round(e["y"] / 100.0), name[6:]))
            e["mesh"] = new
        print("  dome ribs lowered where they leaned over a lane: %d %s" % (len(self.ribs_lowered), self.ribs_lowered))
        print("  pylons taken out where they leaned over a lane: %d %s" % (len(self.pylons_cut), self.pylons_cut))

    def sweep_paving(self):
        """The room pieces and the cover are placed against the network of gh_paths_placed.json (see there). Where
        today's paths differ from it, a piece may stand on new paving: taken out here, by its footprint."""
        if not self.path_net or self.placed_net is self.path_net:
            return
        from shapely.prepared import prep
        paved = prep(GP.kerb_surface(self.path_net, self.path_pads).buffer(30.0))   # (not the track: the wagons stand on it)
        gone = []
        for (name, room, rect), inst in list(zip(self.props, self.prop_inst)):
            if paved.intersects(rect):
                gone.append("%s %s (%.0f, %.0f)" % (room, name, rect.centroid.x / 100.0, rect.centroid.y / 100.0))
                i = next(k for k, q in enumerate(self.props) if q[2] is rect)
                del self.props[i], self.prop_inst[i]
                self.inst[:] = [e for e in self.inst if e is not inst]
                box = self.prop_nav.pop(id(rect), None)
                self.navboxes[:] = [b for b in self.navboxes if b is not box]
                self.areas[:] = [q for q in self.areas if q is not rect]
                self.groups[:] = [(r_, [q for q in qs if q is not rect]) for r_, qs in self.groups]
                key = inst["mesh"].rsplit("/", 1)[1]
                self.counts[key] = self.counts.get(key, 1) - 1
        for actor, polys in list(self.cover_shapes):
            if any(paved.intersects(q) for q in polys):
                gone.append("%s (%.0f, %.0f)" % (actor["bp"].rsplit("/", 1)[1], actor["x"] / 100.0, actor["y"] / 100.0))
                self.actors[:] = [a for a in self.actors if a is not actor]
                self.areas[:] = [q for q in self.areas if not any(q is w for w in polys)]
                self.cover_polys[:] = [c for c in self.cover_polys if not any(c[0] is w for w in polys)]
                self.cover_shapes[:] = [c for c in self.cover_shapes if c[0] is not actor]
                name = actor["bp"].rsplit("/", 1)[1]
                self.cover_counts[name] = self.cover_counts.get(name, 1) - 1
        for inst, disc, box in self.ground_pylons:      # (placed off the paths of that day: one stood in a moved lane)
            if paved.intersects(Point(disc[0], disc[1]).buffer(disc[2])):
                gone.append("pylon (%.0f, %.0f)" % (disc[0] / 100.0, disc[1] / 100.0))
                self.inst[:] = [e for e in self.inst if e is not inst]
                self.discs[:] = [q for q in self.discs if q is not disc]
                self.navboxes[:] = [q for q in self.navboxes if q is not box]
                key = inst["mesh"].rsplit("/", 1)[1]
                self.counts[key] = self.counts.get(key, 1) - 1
        self.groups[:] = [g_ for g_ in self.groups if g_[1]]
        print("pieces under new paving taken out: %d%s" % (len(gone), (" - " + "; ".join(gone)) if gone else ""))

    # ---- round 3: what each room is for -------------------------------------------------------------------------
    def prop_block(self, start=4500.0, areas=True):
        """Ground no room piece may stand on: paths, openings with 4.5 m round them, resource nodes, pads, the supply
        point, the two HQ spots, and 3.3 m round every bed, coping end and pylon (a tank still passes)."""
        shapes = [o[1].buffer(450.0) for o in self.openings()]
        if self.placed_net:
            shapes.append(GP.surface(self.placed_net, ("aisle", "foot", "rail"), 60.0))
        for f in self.spec["features"]:
            if f["kind"] == "player_start":
                shapes.append(Point(f["at"]).buffer(start))
            elif f["kind"] == "capture":
                shapes.append(Point(f["at"]).buffer(1500.0))
        for n in self.nodes:
            shapes.append(Point(n["x"], n["y"]).buffer(2500.0 if n["pool"] else 900.0))
        for r in self.spec["regions"]:
            if r.get("kind") == "pad":
                shapes.append(self.poly(r["id"]).buffer(300.0))
        if areas:
            shapes += [a.buffer(330.0) for a in self.areas]
        shapes += [Point(x, y).buffer(r + 330.0) for x, y, r in self.discs]
        return unary_union(shapes)

    def room_of(self, x, y, reach=4500.0):
        """The room a point belongs to: the one whose outline holds it, else the nearest within 45 m (the design
        outlines stop short of the campus wall)."""
        p, best = Point(x, y), None
        for rid in ROOMS:
            q = self.poly(rid)
            d = 0.0 if q.contains(p) else q.distance(p)
            if d <= reach and (best is None or d < best[0]):
                best = (d, rid)
        return best[1] if best else None

    def wall_sides(self):
        """Every straight piece of a standing wall with the side(s) that face a room: (a, b, n, room), a -> b with
        the unit normal n pointing into that room."""
        out = []
        inside = self.campus.buffer(-100.0)
        for pid, line in self.wall_line.items():
            if pid.endswith("_rim") or pid in ("terrace_planters", "west_root", "east_root"):
                continue
            c = list(line.coords)
            for a, b in zip(c[:-1], c[1:]):
                ln = math.hypot(b[0] - a[0], b[1] - a[1])
                if ln < 300.0:
                    continue
                ux, uy = (b[0] - a[0]) / ln, (b[1] - a[1]) / ln
                mid = ((a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0)
                for sgn in (1.0, -1.0):
                    nx, ny = -uy * sgn, ux * sgn
                    q = Point(mid[0] + nx * 320.0, mid[1] + ny * 320.0)
                    if not inside.contains(q):
                        continue
                    room = self.room_of(q.x, q.y)
                    if room is not None:
                        out.append((a, b, (nx, ny), room, ln))
        return out

    def built_wall(self, x, y):
        """True where a wall module really stands on the wall line (not a gate, not a breach)."""
        for x0, y0, x1, y1, _hy in self._wall_runs:
            if min(x0, x1) - 60.0 <= x <= max(x0, x1) + 60.0 and min(y0, y1) - 60.0 <= y <= max(y0, y1) + 60.0:
                ln2 = (x1 - x0) ** 2 + (y1 - y0) ** 2 or 1.0
                t = max(0.0, min(1.0, ((x - x0) * (x1 - x0) + (y - y0) * (y1 - y0)) / ln2))
                if math.hypot(x - x0 - t * (x1 - x0), y - y0 - t * (y1 - y0)) < 45.0:
                    return True
        return False

    def piece_rect(self, name, x, y, yaw, sc):
        """World footprint of a colliding room piece (its hull) standing at x, y with yaw in radians."""
        hx, hy_, w, d, _h = PROPS[name]
        c, s_ = math.cos(yaw), math.sin(yaw)
        return Polygon([(x + (lx * c - ly * s_) * sc, y + (lx * s_ + ly * c) * sc)
                        for lx, ly in ((hx - w / 2, hy_ - d / 2), (hx + w / 2, hy_ - d / 2), (hx + w / 2, hy_ + d / 2), (hx - w / 2, hy_ + d / 2))])

    def put_piece(self, name, room, x, y, yaw, sc, nav=True):
        rect = self.piece_rect(name, x, y, yaw, sc)
        zs = [self.z(a, b) for a, b in rect.exterior.coords] + [self.z(x, y)]
        z = min(zs)
        self.add(KIT + name, x, y, math.degrees(yaw), sx=sc, sy=sc, sz=sc, z=z)
        self.props.append((name, room, rect))
        self.prop_inst.append(self.inst[-1])
        self.areas.append(rect)
        for a, b in list(rect.exterior.coords)[:-1] + [(rect.centroid.x, rect.centroid.y)]:
            self.plant_spots.append((a, b, 150.0))
        if nav:
            hx, hy_, w, d, h = PROPS[name]
            c, s_ = math.cos(yaw), math.sin(yaw)
            cx, cy = x + (hx * c - hy_ * s_) * sc, y + (hx * s_ + hy_ * c) * sc
            self.navbox(cx - c * w / 2 * sc, cy - s_ * w / 2 * sc, cx + c * w / 2 * sc, cy + s_ * w / 2 * sc, d / 2.0 * sc, z - 300.0, z + h * sc + 150.0)
            self.prop_nav[id(rect)] = self.navboxes[-1]
        return rect, z

    def fits(self, rect, block, walls, own=None, slope=12.0, gap=330.0):
        """A piece's footprint on level, free ground: off the keep-out, 3.3 m from every wall, bed, coping and
        other group (own = the blocked ground it leans on; gap = less on a deck only infantry reaches)."""
        if not self.campus.buffer(-60.0).contains(rect) or block.intersects(rect):
            return False
        if walls.distance(rect) < gap:
            return False
        for a in self.areas:
            if a is not own and a.distance(rect) < gap:
                return False
        zs = [self.z(a, b) for a, b in rect.exterior.coords]
        return max(zs) - min(zs) <= slope

    def lay_block(self, room, field, ang, variants, sc, lane, block, walls, target=None, gap=330.0, step=150.0):
        """The first variant (rows of pieces end to end, a lane between the rows) that fits somewhere in `field`,
        nearest `target`. The rows run along `ang`. Returns the pieces placed."""
        c, s_ = math.cos(ang), math.sin(ang)
        target = target or (field.centroid.x, field.centroid.y)
        x0, y0, x1, y1 = field.bounds
        cands = sorted(((x, y) for x in np.arange(x0, x1, step) for y in np.arange(y0, y1, step) if field.contains(Point(x, y))),
                       key=lambda q: (q[0] - target[0]) ** 2 + (q[1] - target[1]) ** 2)
        for rows in variants:
            depth = [max(PROPS[n][3] for n in row) * sc for row in rows]
            total = sum(depth) + lane * (len(rows) - 1)
            for bx, by in cands:
                pieces, ok = [], True
                off = -total / 2.0
                for row, dp in zip(rows, depth):
                    ln = sum(PROPS[n][2] * sc for n in row) + 14.0 * (len(row) - 1)
                    u = -ln / 2.0
                    v = off + dp / 2.0
                    for n in row:
                        w = PROPS[n][2] * sc
                        lx, ly = u + w / 2.0 - PROPS[n][0] * sc, v - PROPS[n][1] * sc
                        px_, py_ = bx + lx * c - ly * s_, by + lx * s_ + ly * c
                        rect = self.piece_rect(n, px_, py_, ang, sc)
                        if not field.contains(rect) or not self.fits(rect, block, walls, gap=gap):
                            ok = False
                            break
                        pieces.append((n, px_, py_))
                        u += w + 14.0
                    if not ok:
                        break
                    off += dp + lane
                if ok:
                    k = 0
                    for row in rows:                                  # one nav box per row: the pieces stand end to end
                        rects = []
                        for n in row:
                            r_, z = self.put_piece(n, room, pieces[k][1], pieces[k][2], ang, sc, nav=False)
                            rects.append(r_)
                            k += 1
                        u_ = unary_union(rects)
                        along = [(a * c + b * s_, -a * s_ + b * c) for q in rects for a, b in q.exterior.coords]
                        a0, a1 = min(t for t, _ in along), max(t for t, _ in along)
                        w0, w1 = min(t for _, t in along), max(t for _, t in along)
                        mid = (w0 + w1) / 2.0
                        h = max(PROPS[n][4] for n in row) * sc
                        self.navbox(a0 * c - mid * s_, a0 * s_ + mid * c, a1 * c - mid * s_, a1 * s_ + mid * c, (w1 - w0) / 2.0, z - 300.0, z + h + 150.0)
                        del u_
                    return [n for n, _x, _y in pieces]
        return []

    def build_rooms(self):
        """Round 3 (owner: "make sure the purpose of each room is clear"): one massed group of its trade per room, on
        ground nobody builds on (decks, the far end of the track) or leaning on ground that is blocked already (the
        boiler plinths, the orchid beds). Nothing collides inside the two start halls' 100 m. Every piece is solid
        for the reach check; a row shares one nav box."""
        if not PATHS or "SM_GH_Hopper" not in self.r2:
            return
        self._wall_runs = [r for r in self.runs if r[4] <= 80.0]
        walls = unary_union([LineString([(a, b), (c, d)]).buffer(hy) for a, b, c, d, hy in self.runs])
        block = self.prop_block(START_CLEAR, areas=False)          # beds and copings: fits() keeps 3.3 m from them
        placed = {}
        self.groups = []                                              # (room, footprints): one name is painted beside each

        def note(room, names, first=None, lean=None):
            for n in names:
                placed[(room.split("_")[0], n)] = placed.get((room.split("_")[0], n), 0) + 1
            if first is not None and len(self.props) > first:
                self.groups.append((room, [q for _n, _r, q in self.props[first:]] + ([lean] if lean is not None else [])))

        def axis(poly):
            c = list(poly.minimum_rotated_rectangle.exterior.coords)
            e = max(zip(c[:-1], c[1:]), key=lambda ab: math.hypot(ab[1][0] - ab[0][0], ab[1][1] - ab[0][1]))
            return math.atan2(e[1][1] - e[0][1], e[1][0] - e[0][0])

        # the lab: specimen tanks and tray benches in rows on the raised lab wing
        deck = self.deck["lab_wing_level"][0]
        field = deck.buffer(-330.0).difference(block)
        if field.geom_type != "Polygon":                              # the footpath cuts the deck in two: the larger part
            field = max(field.geoms, key=lambda q: q.area)
        x0, y0, x1, y1 = field.bounds
        sc_t, tanks, sc_b, benches = LAB_ROWS
        first = len(self.props)
        # the tall tanks at the back (north) for the game camera, the benches in front, the name south of them
        # (the deck is reached by two stairs, infantry only: 2.4 m between the rows is a lane)
        # (4.5 m clear of the lab walk's paving: a tank with its specimen stands 5.4 m, and from the camera its top
        # leans 3.4 m north, plus the specimen's spread - "two specimen vats stand directly on the brick path", three of
        # three readers, sixteenth pass 2026-12-12)
        walk_pave = unary_union([ln.buffer(w / 2.0 + 450.0, cap_style=2) for p in self.path_net if p["kind"] == "foot"
                                 for ln, w in GP.pieces(p)]) if self.path_net else Polygon()
        tank_field = field.difference(walk_pave)
        if tank_field.geom_type != "Polygon":
            tank_field = max(tank_field.geoms, key=lambda q: q.area)
        got = self.lay_block("propagation_lab", tank_field, math.pi / 2.0, tanks, sc_t, 370.0, block, walls, target=(x1 + 2000.0, (y0 + y1) / 2.0),
                             step=50.0)
        tank_x = min(q.bounds[0] for _n, _r, q in self.props[first:]) if got else x1
        bench_x = tank_x - 305.0
        for _row in range(3):                                         # three bench rows, 2.4 m apart: the work room
            n0 = len(self.props)
            got += self.lay_block("propagation_lab", field, math.pi / 2.0, benches, sc_b, 240.0, block, walls,
                                  target=(bench_x, (y0 + y1) / 2.0), gap=240.0, step=50.0)
            if len(self.props) == n0:
                break
            bench_x = min(q.bounds[0] for _n, _r, q in self.props[n0:]) - 240.0 - 100.0 * sc_b
        # what the tanks held has grown out through their caps: from the game camera a tank shows its steel cap, and
        # five capped cylinders read as boilers; a glowing specimen on each says what they are
        trng = random.Random("gh:labtanks")
        for k, (n_, _r, q) in enumerate(self.props[first:]):
            if n_ == "GlassTank":
                mesh, _rad, _sc = P[("strangler", "creeper")[k % 2]]
                s_ = trng.uniform(1.0, 1.3)
                self.add(VEG + mesh, q.centroid.x, q.centroid.y, trng.uniform(0, 360), sx=s_, sy=s_, sz=s_,
                         z=self.z(q.centroid.x, q.centroid.y) + 228.0 * sc_t, collision=False)
        note("propagation_lab", got, first)
        # the potting hall: soil bays between two hoppers, and the pot stacks, on the potting terrace
        deck = self.deck["potting_terrace_level"][0]
        sc, variants, lane = ROOM_BLOCKS["potting_hall"]
        field = deck.buffer(-420.0).difference(block)
        first = len(self.props)
        got = self.lay_block("potting_hall", field, axis(deck), variants, sc, lane, block, walls)
        note("potting_hall", got, first)
        if got:                                                       # and one hopper thrown over beside them
            note("potting_hall", self.lay_block("potting_hall", field, axis(deck) + 0.4, [[["Hopper_Fallen"]]], sc, lane, block, walls))
        # the shipping hall: racks and crate stacks beside the far end of the track, the wagons coupled on it
        sc, variants, lane = ROOM_BLOCKS["shipping_hall"]
        rails = [p["line"] for p in self.path_net if p["kind"] == "rail"]
        if rails:
            main = max(rails, key=lambda q: q.length)
            hq = Point(self.at("hq_shipping"))
            end = max((Point(main.coords[0]), Point(main.coords[-1])), key=lambda q: q.distance(hq))
            field = end.buffer(4200.0).intersection(self.campus.buffer(-400.0)).difference(unary_union([block] + [q.buffer(330.0) for q in rails]))
            if field.geom_type != "Polygon" and not field.is_empty:
                field = max(field.geoms, key=lambda q: q.area)
            if not field.is_empty:
                first = len(self.props)
                note("shipping_hall", self.lay_block("shipping_hall", field, math.pi / 2.0, variants, sc, lane, block, walls,
                                                     target=(end.x, end.y + 1700.0)), first)
            d_end = main.project(end)
            step_ = 216.0 * TRACK + 16.0
            rects, zs = [], []
            for k in range(4):
                # 4.3 m in from the rail's end: the wagons hide the rail under them, and at 1.3 m the last one stood
                # past its end ("three carts sit on bare floor past the end of the track", two readers, 2026-12-12)
                d = d_end - (430.0 + k * step_) if d_end > main.length / 2 else d_end + 430.0 + k * step_
                pt, p2 = main.interpolate(d), main.interpolate(d + 20.0)
                if pt.distance(hq) < START_CLEAR + 150.0:
                    break
                yaw = math.atan2(p2.y - pt.y, p2.x - pt.x)
                rect = self.piece_rect("Trolley", pt.x, pt.y, yaw, TRACK)
                if any(a.distance(rect) < 330.0 for a in self.areas if all(a is not q for q in rects)) or walls.distance(rect) < 330.0:
                    break
                r_, z = self.put_piece("Trolley", "shipping_hall", pt.x, pt.y, yaw, TRACK, nav=(k % 2 == 0))
                rects.append(r_)
            note("shipping_hall", ["Trolley"] * len(rects))
            # a wagon parked at the siding's dead end ("one rail branch just ends in the open floor, with no buffer
            # stop and no wagon", two of three blind readers, 2026-12-12)
            for q in rails:
                if q is main:
                    continue
                e0, e1 = Point(q.coords[0]), Point(q.coords[-1])
                free_end = e0 if e0.distance(main) > e1.distance(main) else e1
                d = q.project(free_end)
                d = d - 130.0 if d > q.length / 2 else d + 130.0
                pt, p2 = q.interpolate(d), q.interpolate(d + 20.0 if d + 20.0 <= q.length else d - 20.0)
                yaw = math.atan2(p2.y - pt.y, p2.x - pt.x)
                rect = self.piece_rect("Trolley", pt.x, pt.y, yaw, TRACK)
                if any(a.distance(rect) < 100.0 for a in self.areas) or walls.distance(rect) < 200.0:
                    print("  siding end: no room for a wagon at (%.0f, %.0f)" % (pt.x / 100, pt.y / 100))
                    continue
                self.put_piece("Trolley", "shipping_hall", pt.x, pt.y, yaw, TRACK)
                note("shipping_hall", ["Trolley"])
                print("  siding end: a wagon parked at (%.0f, %.0f)" % (pt.x / 100, pt.y / 100))
        # the boiler wing: a flue and steam headers against each tank plinth
        for bid in ("boiler_tanks", "boiler_tank_partition"):
            bed = self.beds[bid]
            cen = bed.centroid
            c = list(bed.exterior.coords)
            edges = sorted(zip(c[:-1], c[1:]), key=lambda ab: -math.hypot(ab[1][0] - ab[0][0], ab[1][1] - ab[0][1]))
            flue, heads = False, 0
            first = len(self.props)
            for a, b in edges:
                ln = math.hypot(b[0] - a[0], b[1] - a[1])
                ux, uy = (b[0] - a[0]) / ln, (b[1] - a[1]) / ln
                ox, oy = uy, -ux
                mid = ((a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0)
                if (mid[0] - cen.x) * ox + (mid[1] - cen.y) * oy < 0:
                    ox, oy = -ox, -oy
                if not flue:                                          # the breech duct (+y) runs onto the plinth
                    sc = 1.3
                    x, y = mid[0] + ox * 175.0 * sc, mid[1] + oy * 175.0 * sc
                    yaw = math.atan2(ox, -oy)
                    base = Point(x, y).buffer(125.0 * sc, cap_style=3)
                    if self.fits(base, block, walls, own=bed):
                        self.put_piece("Chimney", "boiler_wing", x, y, yaw, sc)
                        note("boiler_wing", ["Chimney"])
                        flue = True
                        continue
                if heads < 2 and ln > 520.0:
                    sc = 1.2
                    x, y = mid[0] + ox * (62.0 * sc + 12.0), mid[1] + oy * (62.0 * sc + 12.0)
                    yaw = math.atan2(-ox, oy)
                    rect = self.piece_rect("Manifold", x, y, yaw, sc)
                    if self.fits(rect, block, walls, own=bed) and all(q.distance(rect) > 60.0 for _n, _r, q in self.props):
                        self.put_piece("Manifold", "boiler_wing", x, y, yaw, sc)
                        note("boiler_wing", ["Manifold"])
                        heads += 1
            note("boiler_wing", [], first, lean=bed)
        # the orchid court: display staging round the two orchid beds, backs to the bed
        self.bench_plants = set()                                     # potted orchids on the staging: the plant cap keeps them
        for bid in ("orchid_beds", "orchid_south_beds"):
            bed = self.beds[bid]
            cen = bed.centroid
            c = list(bed.exterior.coords)
            sc = 1.2
            for a, b in zip(c[:-1], c[1:]):
                ln = math.hypot(b[0] - a[0], b[1] - a[1])
                n = int((ln - 40.0) / (400.0 * sc + 14.0))
                if n < 1:
                    continue
                ux, uy = (b[0] - a[0]) / ln, (b[1] - a[1]) / ln
                ox, oy = uy, -ux
                mid = ((a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0)
                if (mid[0] - cen.x) * ox + (mid[1] - cen.y) * oy < 0:
                    ox, oy = -ox, -oy
                yaw = math.atan2(-ox, oy)
                row = []
                for i in range(n):
                    t = (i - (n - 1) / 2.0) * (400.0 * sc + 14.0)
                    x, y = mid[0] + ux * t + ox * (85.0 * sc + 12.0), mid[1] + uy * t + oy * (85.0 * sc + 12.0)
                    rect = self.piece_rect("Staging", x, y, yaw, sc)
                    mine = [q for _n, r_, q in self.props if r_ == "orchid_court"]
                    if block.intersects(rect) or walls.distance(rect) < 330.0:
                        continue
                    if any(a_.distance(rect) < 330.0 for a_ in self.areas if a_ is not bed and all(a_ is not q for q in mine)):
                        continue
                    if any(q.intersects(rect.buffer(-8.0)) for q in mine):
                        continue
                    r_, z = self.put_piece("Staging", "orchid_court", x, y, yaw, sc, nav=False)
                    # three potted orchids on each bench (fourteenth reader, 2026-12-12: "the props say flowers, not
                    # orchids": the empty staging read as the bed's border); no collision, not part of the plant cap
                    o_mesh, _o_r, _o_sc = P["orchid"]
                    for k, t in enumerate((-125.0, 0.0, 125.0)):
                        self.bench_plants.add((round(x + ux * t * sc, 1), round(y + uy * t * sc, 1)))
                        self.add(VEG + o_mesh, x + ux * t * sc, y + uy * t * sc, (math.degrees(yaw) + 70.0 * k) % 360.0,
                                 sx=0.9, sy=0.9, sz=0.9, z=z + PROPS["Staging"][4] * sc * 0.72, collision=False)
                    row.append(r_)
                    note("orchid_court", ["Staging"])
                if row:                                               # one nav box for the edge's row, not one a piece
                    pts = [(a_ * ux + b_ * uy, a_ * ox + b_ * oy) for q in row for a_, b_ in q.exterior.coords]
                    a0, a1 = min(t for t, _ in pts), max(t for t, _ in pts)
                    w0, w1 = min(t for _, t in pts), max(t for _, t in pts)
                    m = (w0 + w1) / 2.0
                    self.navbox(a0 * ux + m * ox, a0 * uy + m * oy, a1 * ux + m * ox, a1 * uy + m * oy, (w1 - w0) / 2.0,
                                z - 300.0, z + PROPS["Staging"][4] * sc + 150.0)
        # and a display block on the court's open floor: rows of staging, end to end, each loaded with orchids
        # (sixteenth reader, 2026-12-12: the staging round the beds read as "pink flowers along its edges", the
        # room WORD ONLY; the massed group of the other rooms is what made them read without their names)
        court = self.poly("orchid_court").intersection(self.campus).buffer(-420.0)
        field = court.difference(unary_union([block] + [b_.buffer(420.0) for b_ in self.areas]))
        # beside the main bed, on its camera side (north), where the name is: the first variant that fitted anywhere
        # went to the court's far south-west corner, out of every view (tenth pass, 2026-12-12)
        bc = self.beds["orchid_beds"].centroid
        near = (bc.x + 1800.0, bc.y)
        field = field.intersection(Point(near).buffer(3000.0))
        if not field.is_empty:
            if field.geom_type != "Polygon":
                field = max(field.geoms, key=lambda q: q.area)
            first = len(self.props)
            got = self.lay_block("orchid_court", field, axis(court if court.geom_type == "Polygon" else field), ORCHID_ROWS[1],
                                 ORCHID_ROWS[0], 300.0, block, walls, target=near, step=100.0)
            o_mesh, _o_r, _o_sc = P["orchid"]
            orng = random.Random("gh:orchidrows")
            for n_, _r, q in self.props[first:]:
                cc = list(q.minimum_rotated_rectangle.exterior.coords)
                e = max(zip(cc[:-1], cc[1:]), key=lambda ab: math.hypot(ab[1][0] - ab[0][0], ab[1][1] - ab[0][1]))
                ln = math.hypot(e[1][0] - e[0][0], e[1][1] - e[0][1])
                ux, uy = (e[1][0] - e[0][0]) / ln, (e[1][1] - e[0][1]) / ln
                zt = self.z(q.centroid.x, q.centroid.y) + PROPS["Staging"][4] * ORCHID_ROWS[0] * 0.72
                for t in (0.0,):                                     # one a bench, large (two a bench put 18 in one 20 m cell, five 84)
                    for d in (0.0,):
                        px, py = q.centroid.x + ux * t * ln - uy * d, q.centroid.y + uy * t * ln + ux * d
                        self.bench_plants.add((round(px, 1), round(py, 1)))
                        s_ = orng.uniform(1.55, 1.85)
                        self.add(VEG + o_mesh, px, py, orng.uniform(0, 360), sx=s_, sy=s_, sz=s_, z=zt, collision=False)
            note("orchid_court", got, first)
            print("orchid display rows: %d staging, %d orchids" % (len(got), len(got)))
        orch = [q for n_, r_, q in self.props if r_ == "orchid_court" and n_ == "Staging"]
        if orch:                                                      # ORCHIDEEN beside the bed: the seventh reader saw "a flower bed, nothing more specific"
            self.groups.append(("orchid_court", orch))
        print("room pieces: %d  %s" % (len(self.props), ", ".join("%s %s %d" % (r, n, c) for (r, n), c in sorted(placed.items()))))

    def build_hall_groups(self):
        """Round 3b: the start halls' trade a second time on the hall's own floor (readers of the pictures took the
        potting terrace, behind its coping wall and stairs, for a room of its own). Outside the start's 100 m plus a
        margin, off the design's roads and route points, 7 m from the hall's walls (pieces at a tall wall's foot
        are not seen from the game camera). Laid after the cover, so no cover piece moves for it."""
        if not PATHS or "SM_GH_Hopper" not in self.r2:
            return
        walls = unary_union([LineString([(a, b), (c, d)]).buffer(hy) for a, b, c, d, hy in self.runs])
        block = unary_union([self.prop_block(START_CLEAR + 150.0, areas=False)] +
                            [LineString(p["points"]).buffer(p["width"] / 2.0 + 200.0) for p in self.spec["paths"] if p["kind"] in ("road", "lane")] +
                            [Point(x, y).buffer(500.0) for _label, (x, y), _veh in self.probes()])
        decks = unary_union([v[0].buffer(450.0) for v in self.deck.values()])
        dome = self.poly("dome")
        got_all = {}
        for room, (sc, variants, lane) in HALL_FLOOR_BLOCKS.items():
            floor = self.poly(room).difference(dome.buffer(300.0)).buffer(-700.0).difference(unary_union([block, decks]))
            parts = sorted(getattr(floor, "geoms", [floor]), key=lambda q: -q.area)
            groups = 0
            for part in parts[:5]:
                if groups >= 2 or part.area < 120.0e4:
                    continue
                first = len(self.props)
                got = []
                for variant in variants[groups:]:                     # rows square to the hall: east-west first
                    for ang in (math.pi / 2.0, 0.0):
                        got = got or self.lay_block(room, part, ang, [variant], sc, lane, block, walls)
                    if got:
                        break
                if got:
                    groups += 1
                    self.groups.append((room, [q for _n, _r, q in self.props[first:]]))
                    for n in got:
                        got_all[(room.split("_")[0], n)] = got_all.get((room.split("_")[0], n), 0) + 1
        for name, room, rect in self.props:                           # the gate: no room piece inside a start's 100 m
            for f in self.spec["features"]:
                if f["kind"] == "player_start" and rect.distance(Point(f["at"])) < START_CLEAR:
                    self.issues.append("room piece %s stands %.0f m from the start %s" % (name, rect.distance(Point(f["at"])) / 100.0, f["id"]))
        print("hall floor groups: %s" % (", ".join("%s %s %d" % (k[0], k[1], v) for k, v in sorted(got_all.items())) or "none"))

    def build_fern_beds(self):
        """Round 3b, after the fourth reader: the fern ravine was the one room known from its painted name only ("an
        earth floor with wild-looking plants ... the only hint is that the plants are ferns"). The ferns that stood
        singly now stand in order: peat beds edged with boards (a flat decal, gh_trade_decals.py cell 8: no collision,
        no nav change), four large ferns down each bed, a standpipe at the block's head. Each block is a group, so
        the room's name is painted beside it. On flat open ground of the room, off the roads, the paths, the cover
        and every piece."""
        self.fern_spots = []
        if not PATHS:
            return
        most, per, size = FERN_BEDS
        rng = random.Random("gh:fernbeds")
        room = self.poly("fern_ravine")
        walls = unary_union([LineString([(a, b), (c, d)]).buffer(hy + 60.0) for a, b, c, d, hy in self.runs])
        keep = unary_union([unary_union(self.areas).buffer(80.0), walls, self.keep_out(), unary_union(self.soft) if self.soft else Point(0, 0).buffer(1.0),
                            unary_union([Point(n["x"], n["y"]).buffer(450.0) for n in self.nodes]),
                            GP.surface(self.path_net, ("aisle", "foot", "rail"), 90.0),
                            unary_union([o[1].buffer(150.0) for o in self.openings()])])
        from shapely.prepared import prep
        keep_p = prep(keep)
        inner = room.buffer(-150.0)
        trench = self.deck["trench_level"][0]

        def rect(x, y, along, across):                                # the beds run east-west: as the game camera sees them
            return Polygon([(x - across / 2, y - along / 2), (x + across / 2, y - along / 2), (x + across / 2, y + along / 2), (x - across / 2, y + along / 2)])

        pitch = size * 0.97
        x0, y0, x1, y1 = room.bounds
        spots = []
        for x in np.arange(x0, x1, 250.0):
            for y in np.arange(y0, y1, 250.0):
                q = rect(x, y, pitch * per + 40.0, size * 0.84)
                if not inner.contains(q) or keep_p.intersects(q):
                    continue
                zs = [self.z(px_, py_) for px_, py_ in q.exterior.coords] + [self.z(x, y)]
                if max(zs) - min(zs) > 15.0:
                    continue
                spots.append((trench.distance(Point(x, y)), x, y, q))
        spots.sort(key=lambda t: t[0])
        blocks = []
        for _d, x, y, q in spots:
            if len(blocks) >= most:
                break
            if any(math.hypot(x - bx, y - by) < 3200.0 for bx, by, _q in blocks):
                continue
            blocks.append((x, y, q))
        count = 0
        for x, y, q in blocks:
            for i in range(per):
                cy = y + (i - (per - 1) / 2.0) * pitch
                self.decals.append({"mat": TRADE_DECAL % (8, "FernBeds"), "x": round(x, 1), "y": round(cy, 1), "z": round(self.z(x, cy), 1),
                                    "yaw": 90.0, "size": size, "kind": "Trade", "sort": 1, "depth": 32.0, "lift": 5.0,
                                    "color": [1.0, round(rng.uniform(1.0, 1.15), 3), 0.0 if rng.random() < 0.5 else 1.0, 1.0]})
                count += 1
                for dx in (-0.2125 * size, 0.2125 * size):            # the two beds of one decal, four plots each
                    for dy in (-0.3525, -0.1175, 0.1175, 0.3525):
                        self.fern_spots.append((x + dx + rng.uniform(-20, 20), cy + dy * size + rng.uniform(-25, 25), rng.uniform(1.7, 2.1)))
            self.soft.append(q)
            hx, hy_ = x, y - pitch * per / 2.0 - 60.0                 # the tap at the block's west head
            if not keep_p.intersects(Point(hx, hy_).buffer(60.0)):
                self.add(KIT + "Standpipe", hx, hy_, 90.0, sx=1.6, sy=1.6, sz=1.6, collision=False)
            self.groups.append(("fern_ravine", [q]))
        self.fern_blocks = [(x, y) for x, y, _q in blocks]
        if len(blocks) < 2:
            self.issues.append("fern ravine: %d bed blocks fit (2 wanted)" % len(blocks))
        print("fern beds: %d blocks, %d decals, %d ferns in rows at %s" % (len(blocks), count, len(self.fern_spots),
                                                                           [(round(x / 100.0), round(y / 100.0)) for x, y, _q in blocks]))

    def build_room_dress(self):
        """Round 3 pieces without collision, after the cover stands: the shipping track, wall pipes, standpipes in
        the ravine, seed beds on the nursery plateau, exhibit plaques, and every room's name painted on its floor."""
        if not PATHS or "SM_GH_Hopper" not in self.r2:
            return
        rng = random.Random("gh:roomdress")
        solid = unary_union(self.areas)
        open_cut = unary_union([o[1].buffer(250.0) for o in self.openings()])
        paved = GP.surface(self.path_net, ("aisle", "foot", "rail"), 30.0)
        counts = {}

        def count(key, n=1):
            counts[key] = counts.get(key, 0) + n

        # 1. the 60 cm track through the shipping hall
        for p in self.path_net:
            if p["kind"] != "rail":
                continue
            line = p["line"]
            n = max(1, int(round(line.length / 500.0)))
            pts = [line.interpolate(i / n, normalized=True) for i in range(n + 1)]
            for a, b in zip(pts[:-1], pts[1:]):
                ln = math.hypot(b.x - a.x, b.y - a.y)
                za, zb = self.z(a.x, a.y), self.z(b.x, b.y)
                self.add(KIT + "Rail", a.x, a.y, math.degrees(math.atan2(b.y - a.y, b.x - a.x)), sx=ln / 500.0, sy=TRACK, z=za,
                         pitch=math.degrees(math.atan2(zb - za, ln)), collision=False)
                count("Rail")
            self.soft.append(line.buffer(95.0))
        # 2. wall pipes: steam in the boiler wing, water in the ravine and the lab
        placed = {room: 0 for room in PIPE_ROOMS}
        for a, b, (nx, ny), room, ln in self.wall_sides():
            if room not in PIPE_ROOMS or ln < 1100.0:
                continue
            ux, uy = (b[0] - a[0]) / ln, (b[1] - a[1]) / ln
            if (-uy * nx + ux * ny) < 0:                                  # a module's +y is (-uy, ux): into the room
                a, b, ux, uy = b, a, -ux, -uy
            k = int((ln - 200.0) / 500.0)
            s0 = (ln - k * 500.0) / 2.0
            for i in range(k):
                if placed[room] >= PIPE_ROOMS[room]:
                    break
                x0, y0 = a[0] + ux * (s0 + i * 500.0), a[1] + uy * (s0 + i * 500.0)
                x1, y1 = x0 + ux * 500.0, y0 + uy * 500.0
                strip = Polygon([(x0 + nx * 30, y0 + ny * 30), (x1 + nx * 30, y1 + ny * 30), (x1 + nx * 115, y1 + ny * 115),
                                 (x0 + nx * 115, y0 + ny * 115)])
                if solid.intersects(strip) or open_cut.intersects(strip) or paved.intersects(strip):
                    continue                                              # (pipes laid on a footpath: "the fence's rail
                                                                          # lies across the brick path", two rounds of readers)
                if not (self.built_wall(x0, y0) and self.built_wall(x1, y1) and self.built_wall((x0 + x1) / 2.0, (y0 + y1) / 2.0)):
                    continue
                za, zb = self.z(x0 + nx * 80, y0 + ny * 80), self.z(x1 + nx * 80, y1 + ny * 80)
                if abs(zb - za) > 60.0:
                    continue
                self.add(KIT + "PipeRun", x0, y0, math.degrees(math.atan2(uy, ux)), z=za,
                         pitch=math.degrees(math.atan2(zb - za, 500.0)), collision=False)
                self.soft.append(strip)
                placed[room] += 1
        for room, n in placed.items():
            count("PipeRun " + room.split("_")[0], n)
        # 3. standpipes beside the ravine's walks; plaques beside the dome's and the orchid court's
        def beside(ids, mesh, pitch_cm, off, most, face, rad=75.0):
            placed, side = 0, 1
            for p in self.path_net:
                if p["id"] not in ids and p["room"] not in ids:
                    continue
                if p["kind"] != "foot":
                    continue
                d = pitch_cm * 0.5
                while d < p["line"].length - 200.0 and placed < most:
                    pt, p2 = p["line"].interpolate(d), p["line"].interpolate(d + 30.0)
                    ux, uy = p2.x - pt.x, p2.y - pt.y
                    ln = math.hypot(ux, uy) or 1.0
                    nx, ny = -uy / ln * side, ux / ln * side
                    x, y = pt.x + nx * (p["width"] / 2.0 + off), pt.y + ny * (p["width"] / 2.0 + off)
                    spot = Point(x, y).buffer(rad)
                    d += pitch_cm
                    if solid.intersects(spot.buffer(60.0)) or paved.intersects(spot) or open_cut.intersects(spot):
                        continue
                    if any(q.intersects(spot) for q in self.soft[-40:]):
                        continue
                    yaw = math.degrees(math.atan2(-(-nx), -ny)) if face else math.degrees(math.atan2(uy, ux))
                    self.add(KIT + mesh, x, y, yaw, collision=False)
                    self.soft.append(spot)
                    placed += 1
                    side = -side
            count(mesh, placed)

        beside(("fern_ravine",), "Standpipe", 1700.0, 170.0, 26, False)
        beside(("specimen_loop", "specimen_north", "specimen_east", "specimen_south", "terrace_walk",
                "dome_ring"), "Plaque", 2600.0, 95.0, 34, True, 40.0)
        beside(("orchid_court",), "Plaque", 2400.0, 95.0, 12, True, 40.0)
        # 4. the room's name on its floor: once large where the room is widest, once on every aisle that enters it
        marks, mark_boxes = 0, []
        self.mark_list, self.mark_boxes, self.main_mark = [], mark_boxes, {}

        def mark(room, x, y, length, alpha, apart=3000.0, free=False):
            nonlocal marks
            h = length / 8.0
            box = Polygon([(x - h / 2, y - length / 2), (x + h / 2, y - length / 2), (x + h / 2, y + length / 2), (x - h / 2, y + length / 2)])
            if not (self.campus if free else own[room]).contains(box) or solid.intersects(box.buffer(40.0)) or open_cut.intersects(box):
                return False
            if any(q.distance(box) < (apart if r_ == room else 900.0) for r_, q in mark_boxes):
                return False
            zs = [self.z(px_, py_) for px_, py_ in box.exterior.coords] + [self.z(x, y)]
            if max(zs) - min(zs) > 25.0:
                return False
            row, nm = MARKS[room]
            self.decals.append({"mat": MARK_DECAL % (row, nm), "x": round(x, 1), "y": round(y, 1), "z": round(sum(zs) / len(zs), 1),
                                "yaw": 90.0, "size": round(length, 1), "size_xy": [round(length, 1), round(h, 1)],
                                "kind": "FloorMark", "sort": 2, "depth": 40.0, "lift": 5.0, "color": [1.0, 1.0, 1.0, alpha]})
            marks += 1
            self.mark_list.append((room, x, y, length, alpha))
            mark_boxes.append((room, box.buffer(60.0)))
            self.soft.append(box.buffer(90.0))                        # no plant on the lettering
            return True

        dist = self.clear_dist()
        dome = self.poly("dome")
        own = {room: (self.poly(room) if room == "dome" else self.poly(room).difference(dome.buffer(300.0))) for room in ROOMS}
        # first beside every trade group, so the pieces and the name are seen together (readers of the pictures took
        # the soil bays and the rack stacks for rooms of their own, and a name beyond a wall for the room next door):
        # on the group's own floor level, no wall between them, inside the room where that fits
        wall_cut = unary_union([LineString([(a, b), (c, d)]).buffer(hy) for a, b, c, d, hy in self.runs])
        for room, rects in getattr(self, "groups", []):
            u = unary_union(rects)
            x0, y0, x1, y1 = u.bounds
            cy_ = (y0 + y1) / 2.0
            zg = min(self.z(px_, py_) for q in rects for px_, py_ in q.exterior.coords)

            def beside(x, y, length):
                box = Polygon([(x - length / 16.0, y - length / 2.0), (x + length / 16.0, y - length / 2.0),
                               (x + length / 16.0, y + length / 2.0), (x - length / 16.0, y + length / 2.0)])
                if paved.intersects(box.buffer(30.0)) or abs(self.z(x, y) - zg) > 30.0:
                    return False
                near = u.exterior.interpolate(u.exterior.project(Point(x, y))) if u.geom_type == "Polygon" else u.representative_point()
                return not wall_cut.intersects(LineString([(x, y), (near.x, near.y)]))

            # south of the group first: in front of it for the game camera, which looks north
            spots = [(x0 - d, cy_ + dy) for d in (140.0, 230.0, 330.0, 480.0, 650.0) for dy in (0.0, -400.0, 400.0, -800.0, 800.0)]
            spots += [(x1 + d, cy_ + dy) for d in (330.0, 480.0, 650.0) for dy in (0.0, -400.0, 400.0, -800.0, 800.0)]
            done = any(r_ == room and u.distance(Point(x, y)) < 700.0 and beside(x, y, 0.0) for r_, x, y, _l, _a in self.mark_list)
            for free in (False, True):
                if done:
                    break
                for length in (1400.0, 1100.0, 900.0, 700.0):
                    if any(beside(x, y, length) and mark(room, x, y, length, 1.0, apart=1200.0, free=free) for x, y in spots):
                        done = True
                        break
                if done:
                    break
            if done:
                self.group_marks = getattr(self, "group_marks", 0) + 1
            else:
                self.issues.append("no name fits beside the %s group at (%.0f, %.0f) m" % (room, u.centroid.x / 100.0, u.centroid.y / 100.0))
        for room in ROOMS:
            poly = own[room]
            if poly.geom_type != "Polygon":
                poly = max(poly.geoms, key=lambda q: q.area)
            spots = []
            for x, y in self.scatter(random.Random("gh:mark:" + room), poly.buffer(-700.0), 600.0, 0.2):
                score = min(dist(x, y - 1100.0), dist(x, y), dist(x, y + 1100.0), 2500.0)
                score -= 0.02 * math.hypot(x - poly.centroid.x, y - poly.centroid.y)
                spots.append((score, x, y))
            spots.sort(reverse=True)
            for length in (2800.0, 2200.0, 1700.0, 1400.0):               # the widest name that fits, at the best spot it fits
                if any(not paved.intersects(LineString([(x, y - length / 2.0 - 100.0), (x, y + length / 2.0 + 100.0)]).buffer(length / 16.0 + 30.0))
                       and mark(room, x, y, length, 1.0) for _s, x, y in spots[:40]):
                    self.main_mark[room] = self.mark_list[-1][1:4]
                    break
            edge = LineString(poly.exterior.coords)
            done = []
            for p in self.path_net:
                if p["kind"] != "aisle":
                    continue
                hit = p["line"].intersection(edge)
                for g in getattr(hit, "geoms", [hit]):
                    if g.is_empty or g.geom_type != "Point":
                        continue
                    d0 = p["line"].project(g)
                    for sgn in (1.0, -1.0):
                        q = p["line"].interpolate(d0 + sgn * 1500.0)
                        if poly.buffer(-600.0).contains(q) and all(math.hypot(q.x - a, q.y - b) > 3500.0 for a, b in done):
                            if mark(room, q.x, q.y, 1400.0, 0.9):
                                done.append((q.x, q.y))
        # 5. seed beds on the nursery plateau: blocks of cold frames in rows, a few seedlings left in each
        deck = self.deck["nursery_deck_level"][0]
        c = list(deck.exterior.coords)
        e = max(zip(c[:-1], c[1:]), key=lambda ab: math.hypot(ab[1][0] - ab[0][0], ab[1][1] - ab[0][1]))
        ang = math.atan2(e[1][1] - e[0][1], e[1][0] - e[0][0])
        ca, sa = math.cos(ang), math.sin(ang)
        cen = deck.centroid
        # the nursery's name on its plateau, among the beds (r3 nineteenth read, 2026-12-12: the nursery has no trade
        # group, so its large name went to the low ground north of the plateau, out of the room's picture; three of three
        # readers found no word there, two called the beds "crates or graves"). Laid before the beds, which keep off it.
        aim = (cen.x - 1500.0, cen.y)
        bx0, by0, bx1, by1 = deck.bounds
        cand = sorted(((bx0 + i * 300.0, by0 + j * 300.0) for i in range(int((bx1 - bx0) / 300.0) + 1) for j in range(int((by1 - by0) / 300.0) + 1)
                       if deck.buffer(-400.0).contains(Point(bx0 + i * 300.0, by0 + j * 300.0))), key=lambda q: math.hypot(q[0] - aim[0], q[1] - aim[1]))
        for length in (2200.0, 1700.0, 1400.0):
            if any(not paved.intersects(LineString([(x, y - length / 2.0 - 100.0), (x, y + length / 2.0 + 100.0)]).buffer(length / 16.0 + 30.0))
                   and mark("nursery_gallery", x, y, length, 1.0, apart=1200.0) for x, y in cand[:60]):
                break
        else:
            self.issues.append("no nursery name fits on its plateau")
        field = deck.buffer(-420.0).difference(unary_union([solid.buffer(170.0), paved.buffer(60.0), open_cut.buffer(200.0)] + [q for _r, q in mark_boxes] +
                                                           [Point(n["x"], n["y"]).buffer(900.0) for n in self.nodes]))
        blocks = {}
        for i in range(-14, 15):
            for j in range(-16, 17):
                if i % 4 == 3 or j % 4 == 3:                              # blocks of 3 x 3 beds with a lane between
                    continue
                lx, ly = i * 560.0, j * 300.0
                x, y = cen.x + lx * ca - ly * sa, cen.y + lx * sa + ly * ca
                rect = Polygon([(x + ax * ca - ay * sa, y + ax * sa + ay * ca) for ax, ay in ((-250, -100), (250, -100), (250, 100), (-250, 100))])
                if not field.contains(rect):
                    continue
                zs = [self.z(px_, py_) for px_, py_ in rect.exterior.coords]
                if max(zs) - min(zs) > 8.0:
                    continue
                blocks.setdefault((i // 4, j // 4), []).append((x, y, rect, min(zs)))
        beds = 0
        order = sorted(blocks, key=lambda k_: (-len(blocks[k_]), k_))
        for key in order:
            if beds >= 46 or len(blocks[key]) < 3:
                break
            for x, y, rect, z in blocks[key]:
                if rng.random() < 0.12:
                    continue
                yaw = ang + (math.pi if rng.random() < 0.5 else 0.0)
                self.add(KIT + "SeedBed", x, y, math.degrees(yaw), z=z, collision=False)
                self.soft.append(rect)
                beds += 1
                cy_, sy_ = math.cos(yaw), math.sin(yaw)
                for row in rng.sample(range(5), rng.choice((0, 1, 1))):      # a row of survivors in two beds of three
                    ry = -68.0 + row * 34.0
                    for kx in range(5):
                        if rng.random() < 0.35:
                            continue
                        ax = 25.0 + kx * 45.0 + rng.uniform(-8, 8)            # the open half of the bed (+x)
                        self.plant("seedling", x + ax * cy_ - ry * sy_, y + ax * sy_ + ry * cy_, rng, scale=rng.uniform(0.7, 1.1),
                                   z=z + 16.0, gap=0.3)
        count("SeedBed", beds)
        count("FloorMark", marks)
        print("room dress: %s" % ", ".join("%s %d" % kv for kv in sorted(counts.items())))

    def build_trade_traces(self):
        """Round 3b: what the two start halls were used for, flat on the floor the base is built on (decals of
        gh_trade_decals.py: no collision, nothing for a building or a unit to meet). The potting hall: pots standing
        in rows and peat sacks round its name, soil heaps at the feet of the terrace stairs, and the barrow trail from
        each stair to the pots, which ties the soil bays on the terrace to the hall's floor. The shipping hall: pallet
        rows with what the crates left, and packing straw. Off the paths, the lettering, the pools and every piece;
        its own random stream."""
        if not PATHS or not getattr(self, "mark_list", None):
            return
        rng = random.Random("gh:trade")
        walls = unary_union([LineString([(a, b), (c, d)]).buffer(hy + 40.0) for a, b, c, d, hy in self.runs])
        hard = unary_union([unary_union(self.areas).buffer(50.0), walls, unary_union([q.buffer(70.0) for _r, q in self.mark_boxes]),
                            unary_union([Point(n["x"], n["y"]).buffer(450.0) for n in self.nodes])])      # (a pool's basin is in areas)
        keep = unary_union([hard, GP.surface(self.path_net, ("aisle", "foot", "rail"), 70.0),
                            unary_union([o[1].buffer(120.0) for o in self.openings()])]
                           + [LineString([a, b]).buffer(w / 2.0 + 120.0, cap_style=2) for a, b, w in self.path_pads])   # (the start yards)
        from shapely.prepared import prep
        keep_p, hard_p = prep(keep), prep(hard)
        decks = unary_union([v[0].buffer(300.0) for v in self.deck.values()])
        dome = self.poly("dome")
        placed, counts = [], {}

        def shape(x, y, yaw, along, across):
            c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            return Polygon([(x + ax * c - ay * s_, y + ax * s_ + ay * c)
                            for ax, ay in ((-along / 2, -across / 2), (along / 2, -across / 2), (along / 2, across / 2), (-along / 2, across / 2))])

        def can(hall, x, y, yaw, size, along=0.84, across=0.84, gap=0.4):
            q = shape(x, y, yaw, size * along, size * across)
            if keep_p.intersects(q) or not hall.contains(q):
                return False
            zs = [self.z(px_, py_) for px_, py_ in q.exterior.coords] + [self.z(x, y)]
            if max(zs) - min(zs) > 15.0:
                return False
            return all((x - ox) ** 2 + (y - oy) ** 2 >= ((size + osize) * gap) ** 2 for ox, oy, osize, g_ in placed if g_ and gap)

        def put(cell, x, y, yaw, size, along=0.84, across=0.84, gap=0.4, alpha=1.0):
            placed.append((x, y, size, gap > 0.0))
            counts[TRADE_NAMES[cell]] = counts.get(TRADE_NAMES[cell], 0) + 1
            self.decals.append({"mat": TRADE_DECAL % (cell, TRADE_NAMES[cell]), "x": round(x, 1), "y": round(y, 1),
                                "z": round(self.z(x, y), 1), "yaw": round(yaw % 360.0, 1), "size": round(size, 1), "kind": "Trade",
                                "sort": 1, "depth": 32.0, "lift": 5.0,
                                "color": [1.0, round(rng.uniform(1.0, 1.2), 3), 0.0 if rng.random() < 0.5 else 1.0, round(alpha, 3)]})
            self.soft.append(shape(x, y, yaw, size * along, size * across))      # no plant in the pots

        def rows(hall, cells, cols, lines, size, around, reach=4200.0, least=0.0, yaw=90.0):
            """cols x lines decals edge to edge (pots in rows, sacks, pallets), the block nearest `around` where every
            one fits. yaw 90: the atlas rows run east-west, as the game camera sees them. Returns the block's centre."""
            pitch = size * 0.86
            spots = sorted(((x, y) for x in np.arange(around[0] - reach, around[0] + reach, 250.0)
                            for y in np.arange(around[1] - reach, around[1] + reach, 250.0)
                            if least <= math.hypot(x - around[0], y - around[1]) <= reach),
                           key=lambda q: (q[0] - around[0]) ** 2 + (q[1] - around[1]) ** 2)
            for bx, by in spots:
                at = [(bx + (j - (lines - 1) / 2.0) * pitch, by + (i - (cols - 1) / 2.0) * pitch) for j in range(lines) for i in range(cols)]
                if all(can(hall, x, y, yaw, size) for x, y in at):
                    for x, y in at:
                        put(rng.choice(cells), x, y, yaw + rng.choice((0.0, 180.0)), size)
                    return unary_union([shape(x, y, yaw, size * 0.84, size * 0.84) for x, y in at]).convex_hull
            return None

        def single(hall, cell, around, size, reach=1800.0):
            for _ in range(60):
                a, d = rng.uniform(0, 2 * math.pi), rng.uniform(0.0, reach)
                x, y = around[0] + math.cos(a) * d, around[1] + math.sin(a) * d
                if can(hall, x, y, 0.0, size, 0.8, 0.8, 0.36):
                    put(cell, x, y, rng.uniform(0, 360), size, 0.8, 0.8, 0.36)
                    return x, y
            return None

        def trail(hall, a, b, size=800.0):
            """The barrow trail a -> b: the trail cell end to end (its ruts run along the decal's yaw)."""
            ln = math.hypot(b[0] - a[0], b[1] - a[1])
            n = int(ln / (size * 0.8))
            yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
            laid = 0
            for i in range(n):
                t = (i + 0.5) / max(n, 1)
                x, y = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
                if can(hall, x, y, yaw, size, 0.95, 0.3, 0.0):
                    put(3, x, y, yaw + rng.choice((0.0, 180.0)), size, 0.95, 0.3, 0.0)
                    laid += 1
            return laid

        main = self.main_mark
        # the potting hall
        if "potting_hall" in main:
            room = "potting_hall"
            hall = self.poly(room).difference(dome.buffer(300.0)).buffer(-250.0).difference(decks)
            mx, my, ml = main[room]
            north = rows(hall, (0, 0, 0, 1), 3, 2, 1000.0, (mx + 1500.0, my), least=0.0)
            south = rows(hall, (0, 1, 1), 2, 2, 1000.0, (mx - 1700.0, my - 600.0))
            rows(hall, (5,), 3, 1, 820.0, (mx + 400.0, my + ml / 2.0 + 1500.0), reach=3000.0)
            for _ in range(3):
                single(hall, 4, (mx + rng.uniform(-2500, 2500), my + rng.uniform(-2500, 2500)), rng.uniform(700.0, 900.0), 1500.0)
            ends = [c for c in (north, south) if c]
            for built, drawn, oid, _inf in self.openings():
                if not oid.startswith("potting_stair") or not ends:
                    continue
                c = list(drawn.minimum_rotated_rectangle.exterior.coords)
                mids = sorted((((c[i][0] + c[i + 1][0]) / 2.0, (c[i][1] + c[i + 1][1]) / 2.0) for i in range(4)),
                              key=lambda q: -math.hypot(q[0] - drawn.centroid.x, q[1] - drawn.centroid.y))[:2]
                foot = min(mids, key=lambda q: self.z(q[0], q[1]))
                ux, uy = foot[0] - drawn.centroid.x, foot[1] - drawn.centroid.y
                ul = math.hypot(ux, uy) or 1.0
                foot = (foot[0] + ux / ul * 350.0, foot[1] + uy / ul * 350.0)
                # to the nearest edge of the nearest pot block, straight unless the pool or a piece lies between
                goal = min(ends, key=lambda q: q.distance(Point(foot)))
                near = goal.exterior.interpolate(goal.exterior.project(Point(foot)))
                ln = math.hypot(near.x - foot[0], near.y - foot[1]) or 1.0
                to = (near.x - (near.x - foot[0]) / ln * 150.0, near.y - (near.y - foot[1]) / ln * 150.0)
                def blocked(a, b):                                    # (the first metres lie in the stair's own cut)
                    n = max(4, int(math.hypot(b[0] - a[0], b[1] - a[1]) / 150.0))
                    return sum(1 for i in range(n) if math.hypot((b[0] - a[0]) * (i + 0.5) / n, (b[1] - a[1]) * (i + 0.5) / n) > 500.0
                               and hard_p.intersects(Point(a[0] + (b[0] - a[0]) * (i + 0.5) / n, a[1] + (b[1] - a[1]) * (i + 0.5) / n).buffer(170.0)))

                best = (blocked(foot, to) * 1.0e6 + ln, [(foot, to)])
                if blocked(foot, to):                                 # round the pool and its crystals: the shortest clear dog-leg
                    for vx in np.arange(min(foot[0], to[0]) - 2500.0, max(foot[0], to[0]) + 2500.0, 400.0):
                        for vy in np.arange(min(foot[1], to[1]) - 2500.0, max(foot[1], to[1]) + 2500.0, 400.0):
                            cost = math.hypot(vx - foot[0], vy - foot[1]) + math.hypot(to[0] - vx, to[1] - vy)
                            if cost < best[0] and not blocked(foot, (vx, vy)) and not blocked((vx, vy), to):
                                best = (cost, [(foot, (vx, vy)), ((vx, vy), to)])
                a, b = best[1][0]
                la = math.hypot(b[0] - a[0], b[1] - a[1]) or 1.0
                heap = (single(hall, 2, (a[0] + (b[0] - a[0]) / la * 800.0, a[1] + (b[1] - a[1]) / la * 800.0), 950.0, 900.0)
                        or single(hall, 2, to, 950.0, 1600.0))               # at the stair's foot, else where the barrow tipped
                laid = sum(trail(hall, a, b) for a, b in best[1])
                print("  trail %s: foot (%.0f, %.0f) -> (%.0f, %.0f) m, %d legs, cost %.0f, %d pieces, heap %s" % (
                    oid, foot[0] / 100, foot[1] / 100, to[0] / 100, to[1] / 100, len(best[1]), best[0], laid, bool(heap)))
            # sixth pass (2026-12-11): one reader of the pictures took the pot rows for "grids of small red-brown dots"
            # and named the hall mostly by its painted word. More of the trade, in masses a picture of the whole hall
            # shows: a soil heap row beside each pot block (dark earth beside red pots), a third and a fourth pot
            # block, and more sacks. Decals only, own random stream (the shipping hall's traces stay as they were).
            rng_main, rng = rng, random.Random("gh:trade:potting2")
            more = []
            first_ = len(self.decals)
            for cells, cols, lines, size, around in (
                    ((2,), 3, 1, 950.0, (mx + 1500.0, my - 2700.0)), ((2,), 2, 1, 950.0, (mx - 1700.0, my + 1900.0)),
                    ((0, 0, 1), 3, 2, 1000.0, (mx + 500.0, my - 4600.0)), ((0, 0, 0, 1), 2, 2, 1000.0, (mx - 3900.0, my - 2600.0)),
                    ((2,), 2, 1, 950.0, (mx + 500.0, my - 6900.0)), ((5,), 3, 1, 820.0, (mx - 3900.0, my - 4700.0))):
                got = rows(hall, cells, cols, lines, size, around, reach=3200.0)
                more.append("%s %dx%d %s" % (TRADE_NAMES[cells[0]], cols, lines, "at (%.0f, %.0f)" % (got.centroid.x / 100, got.centroid.y / 100) if got else "no room"))
            # (2026-12-13, read 48, 3 of 3: the heap rows read as "loose dark soil mounds dropped all over", "dark holes"):
            # the rows are lifted again after laying, so the stream and the pot blocks stay as they were; the two heaps
            # at the stairs' feet, where the barrow trails end, stay
            heaps_ = [i for i in range(first_, len(self.decals)) if self.decals[i]["mat"] == TRADE_DECAL % (2, TRADE_NAMES[2])]
            self.decals = [d_ for i, d_ in enumerate(self.decals) if i not in set(heaps_)]
            counts[TRADE_NAMES[2]] = counts.get(TRADE_NAMES[2], 0) - len(heaps_)
            print("  potting hall, sixth pass: " + "; ".join(more) + "; %d heap-row decals lifted again" % len(heaps_))
            rng = rng_main
        # the shipping hall
        if "shipping_hall" in main:
            room = "shipping_hall"
            hall = self.poly(room).difference(dome.buffer(300.0)).buffer(-250.0).difference(decks)
            mx, my, ml = main[room]
            rows(hall, (6,), 3, 2, 900.0, (mx + 1500.0, my))
            rows(hall, (6,), 2, 2, 900.0, (mx - 1700.0, my + 600.0))
            for _ in range(5):
                single(hall, 7, (mx + rng.uniform(-3000, 3000), my + rng.uniform(-3000, 3000)), rng.uniform(750.0, 1000.0), 1500.0)
        print("trade traces: %s" % (", ".join("%s %d" % kv for kv in sorted(counts.items())) or "none"))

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

    def cover_keep_out(self, road_pad, start, paths=False):
        """Ground no round 2 piece may stand on: roads, every opening and ramp with 4.5 m round it, the starts, the
        supply point, resource nodes with their approach, build pads; with `paths` also the round 3 footpaths (a wall
        or a column across a path reads as a mistake; fallen roof glass may lie on one)."""
        shapes = []
        if paths and self.placed_net:
            shapes.append(GP.surface(self.placed_net, ("aisle", "foot", "rail"), 70.0))
            # round 3: and 5 m round every point of the design's route table. A fallen roof cell lay 1 m from the
            # planting terrace's point, in its own nav hole, and the smoke test's one-shot searches to it failed.
            shapes += [Point(x, y).buffer(500.0) for _label, (x, y), _veh in self.probes()]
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
        ko = self.cover_keep_out(250.0, 6000.0, paths=True)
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
                    self.ground_pylons.append((self.inst[-1], self.discs[-1], self.navboxes[-1]))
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
            if abs(x) > HALF or abs(y) > HALF:
                return False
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
            self.cover_shapes.append((self.actors[-1], polys))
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
        ko = prep(self.cover_keep_out(250.0, START_CLEAR, paths=True))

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

        # Round 2d: walls on hexagon lines (gh_hex_groups.py). Own random stream, and the right-angled group is
        # still drawn first, so the round 2 layout changes only where a hexagon group takes a spot.
        hexes = "SM_GH_Cover_HexCorner_A" in self.r2 and HEXCOVER_SHARE > 0
        hrng = random.Random("gh:hexcover")

        def hex_group(x, y, a):
            def corner():
                return "Cover_HexCorner_A" if hrng.random() < 0.62 else "Cover_HexCorner_B"

            def side():
                return "Cover_Hex_A" if hrng.random() < 0.55 else "Cover_Hex_B"

            kind = hrng.choice(("zig", "zig", "arc", "arc", "arc", "wye"))
            if kind == "zig":
                pieces = HG.zig(self.r2, x, y, a, [corner() for _ in range(hrng.choice((2, 3, 3, 4)))])
            elif kind == "arc":
                pieces = HG.arc(self.r2, x, y, a, [corner() for _ in range(hrng.choice((2, 3, 3)))], hrng.random() < 0.5)
            else:
                pieces = HG.wye(self.r2, x, y, a, [side() for _ in range(3)])
            return kind, pieces

        def hex_attempt(x0, y0, a):
            # round 3: the paths take ground and a hexagon group is the widest kind, so it also tries 5 m
            # to three sides before the spot falls back to a right-angled group (owner asked for the hexagon walls)
            shifts = [(0.0, 0.0)] + ([(math.cos(math.radians(b)) * r, math.sin(math.radians(b)) * r)
                                      for r in (500.0,) for b in range(0, 360, 120)] if self.path_net else [])
            for (dx, dy), k in ((sh, k) for sh in shifts for k in hrng.sample(range(6), 4 if sh == (0.0, 0.0) else 1)):
                x, y = x0 + dx, y0 + dy
                kind, pieces = hex_group(x, y, a + 60.0 * k)
                if not self.try_cover(pieces, "HexCover", 300.0, 520.0, ko, inside, dist):
                    continue
                if kind == "arc":
                    cx, cy = HG.arc_centre(self.r2, pieces)
                    self.hex_marks.append(("arc", cx, cy, 0.0))
                elif kind == "wye":
                    for i in hrng.sample(range(3), 2):
                        b = math.radians(a + 60.0 * k + 60.0 + 120.0 * i)
                        self.hex_marks.append(("wye", x + math.cos(b) * 270.0, y + math.sin(b) * 270.0, math.degrees(b)))
                else:
                    for px_, py_, b in HG.corners_of(self.r2, pieces):
                        self.hex_marks.append(("zig", px_ + math.cos(math.radians(b)) * 190.0,
                                               py_ + math.sin(math.radians(b)) * 190.0, b))
                return True
            return False

        def attempt(kind, x, y, a, folder="Cover"):
            first = group(kind, x, y, a)
            if hexes and kind != "bench" and hrng.random() < HEXCOVER_SHARE and hex_attempt(x, y, a):
                return True
            for da in (0.0, 90.0):
                if self.try_cover(first if da == 0.0 else group(kind, x, y, a + da), folder, 300.0, 520.0, ko, inside, dist):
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
        # Round 3: its own stream (the count no longer moves with what happened to the walls) and off the paths
        ko_glass = prep(self.cover_keep_out(100.0, START_CLEAR - 1500.0, paths=True))
        grng = random.Random("gh:roofglass") if self.path_net else rng
        weights = ["RoofFall_A"] * 5 + ["RoofFall_B"] * 3 + ["RoofFall_C"] * 5 + ["RoofFall_D"] * 2 + ["RoofFall_E"] * 5
        # Round 2d: a share of the fallen roof is whole cells of the honeycomb roof (2.5 m hexagons); swapped in on
        # an own stream, never added: the count of pieces that cut the infantry navmesh stays about what it was.
        trng = random.Random("gh:hextile")
        hex_weights = ["RoofFall_Hex_A"] * 4 + ["RoofFall_Hex_B"] * 3 + ["RoofFall_Hex_C"] * 2
        hex_tiles = "SM_GH_RoofFall_Hex_A" in self.r2 and HEXTILE_SHARE > 0
        # 2500, not 1900: 263 pieces cut the infantry navmesh so fine that the longest cross-map searches ran out of
        # the path search's node budget (4096); see Rounds.md round 2.
        for x, y in self.scatter(grng, self.campus, GLASS_SPACING):
            if grng.random() > (0.93 if self.path_net else 0.72):     # the paths take ground: keep the count near 164
                continue
            n = grng.choice((1, 1, 1, 2, 2, 3))
            for i in range(n):
                px_, py_ = (x, y) if i == 0 else (x + grng.uniform(-900, 900), y + grng.uniform(-900, 900))
                name, yaw = grng.choice(weights), grng.uniform(0, 360)
                # round 3: the whole cells are the widest pieces and lose more spots to the paths; 1.25 x the share
                # keeps about as many of them lying about as round 2d had
                if hex_tiles and trng.random() < HEXTILE_SHARE * (1.25 if self.path_net else 1.0):
                    name = trng.choice(hex_weights)
                self.try_cover([(name, px_, py_, yaw)], "RoofGlass", 250.0, 330.0, ko_glass, inside, dist)
        # 5a. round 2d: loose hexagon panes (1.25 to 2.1 m) beside the fallen hexagon cells and at the foot of the
        # honeycomb walls. Dressing only. They are see-through, so nothing else of glass may lie on or under one.
        fallen = [a for a in self.actors if a["folder"] == "RoofGlass"]

        def reach(a):                                # how far a fallen piece reaches from its origin
            k = self.r2["SM_GH_" + a["bp"].rsplit("BP_GH_", 1)[1]]
            return math.hypot(max(-k["min_cm"][0], k["max_cm"][0]), max(-k["min_cm"][1], k["max_cm"][1]))

        prng = random.Random("gh:hexpanes")
        panes = []                                   # (x, y, radius)

        def pane(px_, py_, ground):
            s_ = prng.uniform(1.0, 1.7)
            rad = 78.0 * s_
            if abs(px_) > HALF - 300.0 or abs(py_) > HALF - 300.0 or dist(px_, py_) < rad + 40.0:
                return False
            if any(abs(self.z(px_ + dx, py_ + dy) - ground) > 6.0 for dx, dy in ((rad, 0), (-rad, 0), (0, rad), (0, -rad), (0, 0))):
                return False
            if any((px_ - ox) ** 2 + (py_ - oy) ** 2 < (rad + orad + 25.0) ** 2 for ox, oy, orad in panes):
                return False
            if any((px_ - f["x"]) ** 2 + (py_ - f["y"]) ** 2 < (rad + reach(f) + 15.0) ** 2 for f in fallen
                   if abs(px_ - f["x"]) < 800.0 and abs(py_ - f["y"]) < 800.0):
                return False
            self.add(ENV + "Greenhouse/Cover/SM_GH_GlassTile_" + prng.choice("ABC"), px_, py_, prng.uniform(0.0, 360.0),
                     sx=s_, sy=s_, sz=s_, dz=2.5, collision=False)
            panes.append((px_, py_, rad))
            return True

        if "SM_GH_GlassTile_A" in self.r2:
            for a in fallen:
                if "RoofFall_Hex" not in a["bp"]:
                    continue
                for _ in range(prng.randint(2, 4)):
                    r, b = reach(a) + prng.uniform(110.0, 420.0), prng.uniform(0.0, 2.0 * math.pi)
                    pane(a["x"] + r * math.cos(b), a["y"] + r * math.sin(b), a["z"])
            for x, y, yaw, sx in self.hex_mods:      # panes that dropped out of the honeycomb walls, on their inside
                if prng.random() > 0.3:
                    continue
                c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
                along, inward = prng.uniform(60.0, 440.0) * sx, prng.uniform(200.0, 520.0)
                px_, py_ = x + c * along - s_ * inward, y + s_ * along + c * inward
                pane(px_, py_, self.z(px_, py_))
        # 5b. loose shards round every fallen piece: dressing only (no collision, no nav), so a fall reads larger
        lrng = random.Random("gh:glasslitter")
        litter = 0
        for a in fallen:
            near = reach(a) * 0.72 if "RoofFall_Hex" in a["bp"] else 150.0
            for _ in range(lrng.randint(5, 9)):
                r, b = lrng.uniform(near, near + 370.0), lrng.uniform(0.0, 2.0 * math.pi)
                px_, py_ = a["x"] + r * math.cos(b), a["y"] + r * math.sin(b)
                s_ = lrng.uniform(1.6, 3.6)
                if abs(self.z(px_, py_) - a["z"]) > 12.0:
                    continue
                if any((px_ - ox) ** 2 + (py_ - oy) ** 2 < (orad + 60.0) ** 2 for ox, oy, orad in panes):
                    continue
                # the shard mesh stands in its XZ plane: roll 90 lays it flat
                self.add(ENV + "Greenhouse/Cover/SM_GH_Debris_Glass_%d" % lrng.randrange(4), px_, py_,
                         lrng.uniform(0.0, 360.0), sx=s_, sz=s_, dz=3.0, roll=90.0, collision=False)
                litter += 1
        print("cover: %d wall pieces, %d roof glass pieces, %d loose shards, %d loose hexagon panes" % (
            walls, sum(self.cover_counts.values()) - walls, litter, len(panes)))
        if DECALS:
            self.build_decals(fallen, dist)
        print("  " + ", ".join("%s %d" % kv for kv in sorted(self.cover_counts.items())))

    # ---- round 2d: broken-glass ground decals -------------------------------------------------------------------
    def build_decals(self, fallen, dist):
        """A few kinds of broken-glass decal (gh_glass_decals.py, cells of one atlas) where glass came down: beside
        fallen roof pieces, inside the hexagon cover groups, at the foot of the honeycomb walls, and as whole panes
        starred on open floor. Decals draw on the landscape only (kit meshes take none), block nothing, cost no nav."""
        rng = random.Random("gh:decals")
        placed = []                                  # (x, y, size)
        counts = {}
        keep = unary_union([self.pool.buffer(250.0)] + [b.buffer(120.0) for b in self.beds.values()])
        play = HALF - 250.0

        # the honeycomb frame print (cell 2: black hexagon outlines) keeps off the paving: lying on a lane it read as
        # "a wireframe or debug outline", two of three readers at the ravine stair, sixteenth pass 2026-12-12
        net_ = getattr(self, "path_net", None) or []
        paving = unary_union([ln.buffer(w / 2.0, cap_style=2) for p_ in net_ if p_["kind"] in ("aisle", "foot")
                              for ln, w in GP.pieces(p_)]) if net_ else Polygon()
        self.prints_off_paving = 0

        def put(cell, x, y, size, kind, yaw=None, alpha=1.0, gap=0.42):
            half = size / 2.0
            if abs(x) > play - half or abs(y) > play - half or keep.contains(Point(x, y)):
                return False
            if cell == 2 and not paving.is_empty and paving.distance(Point(x, y)) < half * 0.85:
                self.prints_off_paving += 1
                return False
            zs = [self.z(x + dx * half * 0.8, y + dy * half * 0.8) for dx, dy in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1))]
            if max(zs) - min(zs) > 22.0:
                return False
            for ox, oy, osize in placed:
                if (x - ox) ** 2 + (y - oy) ** 2 < ((size + osize) * gap) ** 2:
                    return False
            placed.append((x, y, size))
            counts[kind] = counts.get(kind, 0) + 1
            # decal colour: G brightness, B < 0.5 mirrors the cell, A opacity (M_BerlinRubbleDecal)
            self.decals.append({"mat": GLASS_DECAL % (cell, DECAL_NAMES[cell]), "x": round(x, 1), "y": round(y, 1),
                                "z": round(zs[0], 1), "yaw": round((rng.uniform(0, 360) if yaw is None else yaw) % 360.0, 1),
                                "size": round(size, 1), "kind": kind, "sort": 3,
                                # a shallow box (z - 27 .. z + 37; the ground under one decal varies 22 cm at most):
                                # track meshes receive decals, a deep box paints glass up a tank's running gear
                                "depth": 32.0, "lift": 5.0,
                                "color": [1.0, round(rng.uniform(1.0, 1.3), 3), 0.0 if rng.random() < 0.5 else 1.0,
                                          round(alpha, 3)]})
            return True

        # 1. inside the hexagon cover groups: the pane or the frame that lay between the walls
        for kind, x, y, b in self.hex_marks:
            if kind == "arc":
                put(rng.choice((0, 0, 6, 1)), x, y, rng.uniform(520.0, 600.0), "HexCover")
            elif kind == "wye":
                put(rng.choice((2, 3, 1)), x, y, rng.uniform(400.0, 470.0), "HexCover")
            elif rng.random() < 0.6:
                put(rng.choice((7, 3, 5)), x, y, rng.uniform(300.0, 380.0), "HexCover")
        # 2. beside what fell: every hexagon cell, a third of the other roof pieces
        for a in fallen:
            hexa = "RoofFall_Hex" in a["bp"]
            if not hexa and rng.random() > 0.34:
                continue
            for _ in range(4):
                r, b = rng.uniform(230.0, 380.0) if hexa else rng.uniform(170.0, 320.0), rng.uniform(0, 2 * math.pi)
                if put(rng.choice((3, 3, 5, 1) if hexa else (3, 5, 5, 7)), a["x"] + r * math.cos(b), a["y"] + r * math.sin(b),
                       rng.uniform(380.0, 520.0) if hexa else rng.uniform(320.0, 440.0), "RoofGlass"):
                    break
        # 3. the foot of the honeycomb walls, inside: crumbs against the plinth, prints of the frame, panes that
        # dropped out whole (2.5 m, the wall's own cell: size 400 is the atlas at true scale)
        for x, y, yaw, sx in self.hex_mods:
            c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))

            def inside_at(along, inward):
                return x + c * along * sx - s_ * inward, y + s_ * along * sx + c * inward

            roll = rng.random()
            if roll < 0.4:
                size = rng.uniform(430.0, 560.0)
                px_, py_ = inside_at(rng.uniform(150.0, 350.0), size / 2.0 + 35.0)
                # the fan's source side (atlas top, bearing decal yaw - 90) lies against the wall
                put(4, px_, py_, size, "WallFoot", yaw=yaw, gap=0.3)
            elif roll < 0.52:
                px_, py_ = inside_at(rng.uniform(100.0, 400.0), rng.uniform(420.0, 620.0))
                put(2, px_, py_, rng.uniform(720.0, 840.0), "WallFoot")
            elif roll < 0.64:
                px_, py_ = inside_at(rng.uniform(100.0, 400.0), rng.uniform(330.0, 700.0))
                put(rng.choice((0, 1)), px_, py_, rng.uniform(400.0, 430.0), "WallFoot")
        # 4. open floor: whole panes that dropped from the roof and starred where no frame came down
        for x, y in self.scatter(rng, self.campus.buffer(-600.0), 4300.0):
            if rng.random() > 0.5 or dist(x, y) < 330.0:
                continue
            put(rng.choice((0, 0, 1, 6, 3)), x, y, rng.uniform(400.0, 440.0), "Floor", alpha=rng.uniform(0.8, 1.0))
        print("decals: %d (%s)" % (len(self.decals), ", ".join("%s %d" % kv for kv in sorted(counts.items()))))

    # ---- planting beds (2026-12-13) -------------------------------------------------------------------------------
    def build_plant_beds(self):
        """Owner 2026-12-13: "de clutter the plants placements inside the green house. Make sure there are decals as
        well to help organize them. They need to be organised better."

        A post-pass on build_plants: its loose small plants inside the campus (wall bands, open-floor drifts, deck
        pepper, the trench, the specimen's ring, the pool rim) leave, and the rooms are planted again in beds - a
        flat bed decal (gh_trade_decals.py cells 9-11: no collision, no nav) with its plants on the decal's mulch
        spots, one kind to a bed. The plants that already stood in order stay: the fern beds, the orchid staging, the
        nursery frames, the raised specimen and orchid planters, the crowns, the lilies on the pool. Runs after
        build_plants and on its own random stream, so the outside trees, the reactive plants and every other piece
        stay exactly where they were."""
        self.bed_plants = set()
        if not PATHS:
            return
        start = getattr(self, "plants_from", None)
        if start is None:
            return
        from shapely.prepared import prep
        rng = random.Random("gh:plantbeds")
        campus = self.campus
        campus_p = prep(campus.buffer(-200.0))
        campus_all = prep(campus)          # the 2 m at the wall's foot too (read 48: "small shrubs loose against the fence")
        fixed = {(round(x, 1), round(y, 1)) for x, y, _s in getattr(self, "fern_spots", [])} | getattr(self, "bench_plants", set())
        raised = unary_union(list(self.beds.values())).buffer(60.0) if self.beds else Polygon()
        raised_p = prep(raised)
        keep_mesh = ("SM_Greenhouse_01_GlasshouseCrown", "SM_Greenhouse_07_MirrorLily")
        # 1. the loose plants leave
        gone, spots_gone = set(), set()
        for i in range(start, len(self.inst)):
            e = self.inst[i]
            name = e["mesh"].rsplit("/", 1)[1]
            if not name.startswith("SM_Greenhouse_") or name in keep_mesh:
                continue
            pt = Point(e["x"], e["y"])
            if not campus_all.contains(pt) or (round(e["x"], 1), round(e["y"], 1)) in fixed:
                continue
            if not raised_p.contains(pt) and e["z"] - self.z(e["x"], e["y"]) > 60.0:
                continue
            gone.add(i)
            spots_gone.add((round(e["x"], 1), round(e["y"], 1)))
        for i in gone:
            self.counts[self.inst[i]["mesh"].rsplit("/", 1)[1]] -= 1
        self.inst = [e for i, e in enumerate(self.inst) if i not in gone]
        self.plant_spots = [s for s in self.plant_spots if (round(s[0], 1), round(s[1], 1)) not in spots_gone]
        # 2. where a bed may lie: flat open ground of a room, off the paths, the roads, the openings, every piece and
        # its keep-out, the lettering, the trade traces and the glass decals, the pool and the raised planters
        walls = unary_union([LineString([(a, b), (c, d)]).buffer(hy + 80.0) for a, b, c, d, hy in self.runs])
        decal_ko = [Point(d["x"], d["y"]).buffer(d["size"] * 0.42) for d in self.decals if d.get("kind") not in ("PathAisle", "PathFoot")]
        # the dome's planting terrace may lie under fallen glazing (its shards drawn over the peat, sort 3 over 1):
        # there every keep-out holds but the glass decals'
        decal_ko_t = [Point(d["x"], d["y"]).buffer(d["size"] * 0.42) for d in self.decals
                      if d.get("kind") not in ("PathAisle", "PathFoot")
                      and not (d.get("kind") in ("Floor", "RoofGlass", "HexCover") and "GlassDecal" in d.get("mat", ""))]
        keep_parts = [unary_union([unary_union(self.areas).buffer(100.0), walls, self.keep_out(), raised.buffer(120.0),
                            self.pool.buffer(400.0),
                            unary_union([q.buffer(120.0) for _r, q in getattr(self, "mark_boxes", [])]) if getattr(self, "mark_boxes", None) else Polygon(),
                            unary_union([Point(n["x"], n["y"]).buffer(500.0) for n in self.nodes]),
                            GP.surface(self.path_net, ("aisle", "foot", "rail"), 110.0),
                            unary_union([o[1].buffer(200.0) for o in self.openings()])]
                           + [LineString([a, b]).buffer(w / 2.0 + 150.0, cap_style=2) for a, b, w in self.path_pads])]
        keep = unary_union(keep_parts + [unary_union(decal_ko)])
        # the roof masts lean over the floor in the camera (read 46, 3 of 3: "a mast stands in the planter"): no bed
        # under a mast's camera shadow, swept as cut_pylons sweeps it (a flatter view, 55 degrees)
        leans = []
        for e in self.inst:
            name = e["mesh"].rsplit("/", 1)[1]
            if not (name.startswith("SM_GH_Pylon_") or name == "SM_GH_Post_Tall"):
                continue
            h = (self.r2[name]["bounds_m_unreal"][1][2] * 100.0) if name in self.r2 else 2400.0
            rect = [(e["x"] - 300.0, e["y"] - 300.0), (e["x"] + 300.0, e["y"] - 300.0), (e["x"] + 300.0, e["y"] + 300.0),
                    (e["x"] - 300.0, e["y"] + 300.0)]
            if name in self.r2:
                (bx0, by0, _bz0), (bx1, by1, _bz1) = self.r2[name]["bounds_m_unreal"]
                ca, sa = math.cos(math.radians(e["yaw"])), math.sin(math.radians(e["yaw"]))
                rect = [(e["x"] + (u * ca - v * sa) * 100.0, e["y"] + (u * sa + v * ca) * 100.0)
                        for u, v in ((bx0, by0), (bx1, by0), (bx1, by1), (bx0, by1))]
            top = [(x_ + h / math.tan(math.radians(55.0)), y_) for x_, y_ in rect]
            leans.append(MultiPoint(rect + top).convex_hull.buffer(150.0))
        mast_p = prep(unary_union(leans)) if leans else None
        why = {}
        keep_p = prep(keep)
        # the dome's planting terrace: fallen glazing may lie over a bed there (shards drawn over its peat, sort 3 over
        # 1); everything else keeps out as everywhere
        keep_t = unary_union(keep_parts + [unary_union(decal_ko_t)])
        keep_tp = prep(keep_t)
        # plants of every kind per 20 m cell and per room, after the loose ones left: the beds keep to the ceilings
        cells, rooms = {}, {}
        for e in self.inst:
            if e["mesh"].rsplit("/", 1)[1].startswith("SM_Greenhouse_"):
                c_ = (int(e["x"] // 2000), int(e["y"] // 2000))
                cells[c_] = cells.get(c_, 0) + 1
                r_ = next((rid for rid in ROOMS if self.poly(rid).contains(Point(e["x"], e["y"]))), "outside")
                rooms[r_] = rooms.get(r_, 0) + 1
        placed_beds, counts = [], {}

        def frame(x, y, yaw, size):
            c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))

            def w(u, v):                                              # cell cm -> world (u along yaw, v across)
                du, dv = (u - 200.0) / 400.0 * size, (v - 200.0) / 400.0 * size
                return x + du * c + dv * s_, y + du * s_ - dv * c
            return w

        def try_bed(btype, x, y, yaw, room, kind, commit=True, ko=None):
            cell, size, outline, spots_uv = BED_TYPES[btype]
            w = frame(x, y, yaw, size)
            q = Polygon([w(u, v) for u, v in outline])
            def no(r_):
                why[(room, r_)] = why.get((room, r_), 0) + 1
                return False
            if not campus_p.contains(q) or (ko or keep_p).intersects(q.buffer(40.0)):
                return no("keep-out")
            if mast_p is not None and mast_p.intersects(q):
                return no("mast")
            if self.room_of(x, y) != room or not self.poly(room).buffer(600.0).contains(q):
                return no("room")
            # flat over the whole footprint (a grid, not only the corners): the decal box clips where it is not
            qb = q.buffer(50.0)
            bx0, by0, bx1, by1 = qb.bounds
            zs = [self.z(bx0 + (bx1 - bx0) * a_ / 6.0, by0 + (by1 - by0) * b_ / 6.0) for a_ in range(7) for b_ in range(7)
                  if qb.contains(Point(bx0 + (bx1 - bx0) * a_ / 6.0, by0 + (by1 - by0) * b_ / 6.0))]
            if max(zs) - min(zs) > BED_FLAT_CM:
                return no("not flat")
            if any(q.distance(o) < (-1.0 if (btype == "border" and t_ == "border") else 250.0) for o, t_ in placed_beds
                   if abs(o.centroid.x - x) < 2500.0 and abs(o.centroid.y - y) < 2500.0):
                return no("spacing")
            mesh, r, (s0, s1) = P[kind]
            sc = (s0 + s1) / 2.0 * BED_SCALE.get(kind, 0.85)
            pts = [w(u, v) for u, v in spots_uv]
            add = {}
            for px_, py_ in pts:
                c_ = (int(px_ // 2000), int(py_ // 2000))
                add[c_] = add.get(c_, 0) + 1
            if any(cells.get(c_, 0) + n > BED_CELL_MOST for c_, n in add.items()):
                return no("cell ceiling")
            over10 = sum(1 for c_ in set(cells) | set(add) if cells.get(c_, 0) + add.get(c_, 0) > 10)
            if over10 > CELLS_OVER_10:
                return no("cells over 10")
            if rooms.get(room, 0) + len(pts) > PLANT_CAP.get(room, 0):
                return no("room cap")
            for px_, py_ in pts:
                if any((px_ - a) ** 2 + (py_ - b) ** 2 < (r * sc * 0.3 + pr) ** 2 * 0.55 for a, b, pr in self.plant_spots
                       if abs(px_ - a) < 1500.0 and abs(py_ - b) < 1500.0):
                    return no("plant near")
            if not commit:
                return True
            for c_, n in add.items():
                cells[c_] = cells.get(c_, 0) + n
            rooms[room] = rooms.get(room, 0) + len(pts)
            for px_, py_ in pts:
                self.plant_spots.append((px_, py_, r * sc * 0.3))
                self.add(VEG + mesh, px_, py_, rng.uniform(0, 360), sx=sc * rng.uniform(0.95, 1.05), sy=sc, sz=sc, collision=False)
                self.bed_plants.add((round(self.inst[-1]["x"], 1), round(self.inst[-1]["y"], 1)))
            self.decals.append({"mat": TRADE_DECAL % (cell, TRADE_NAMES[cell]), "x": round(x, 1), "y": round(y, 1),
                                "z": round(self.z(x, y), 1), "yaw": round(yaw % 360.0, 1), "size": float(size), "kind": "Bed",
                                "sort": 1, "depth": 32.0, "lift": 5.0,
                                "color": [1.0, round(rng.uniform(1.0, 1.1), 3), 0.0 if rng.random() < 0.5 else 1.0, 1.0]})
            placed_beds.append((q, btype))
            self.soft.append(q)
            counts[(room, btype)] = counts.get((room, btype), 0) + 1
            return True

        # 2b. the reactive plants (skeletal, placed by build_plants on its own stream, left where they stand): a bed
        # decal under each group inside the campus, so they too stand in a marked bed (read 46, 3 of 3: "four orange pod
        # plants on plain floor with no planter"). Decal only: no plant added, nothing moved.
        groups = []
        for e in self.skeletal:
            if not e["label"].startswith("React_") or not campus_p.contains(Point(e["x"], e["y"])):
                continue
            for g_ in groups:
                if any(math.hypot(e["x"] - o["x"], e["y"] - o["y"]) < 1500.0 for o in g_):
                    g_.append(e)
                    break
            else:
                groups.append([e])
        react_beds, react_moved, react_later = 0, [], []
        # what a reactive bed may not cross (read 48 checks: two of them ran over a path, a piece, the plank wall):
        # the pieces, walls, paths, pads, openings, pools and the rooms' keep-out; debris decals may lie over it
        react_hard = unary_union([unary_union(self.areas).buffer(60.0), walls, self.keep_out(),
                                  GP.surface(self.path_net, ("aisle", "foot", "rail"), 60.0),
                                  unary_union([o[1].buffer(150.0) for o in self.openings()]),
                                  unary_union([Point(n["x"], n["y"]).buffer(500.0) for n in self.nodes]),
                                  raised.buffer(120.0), self.pool.buffer(400.0),
                                  unary_union([v[0].buffer(150.0) for v in self.deck.values()])]
                                 + [LineString([a, b]).buffer(w / 2.0 + 60.0, cap_style=2) for a, b, w in self.path_pads])
        react_hard_p = prep(react_hard)

        def react_fits(cx, cy, reach):
            q_ = Point(cx, cy).buffer(reach * 1.08)
            zs_ = [self.z(cx + reach * math.cos(a_), cy + reach * math.sin(a_)) for a_ in [k * math.pi / 4.0 for k in range(8)]]
            return (max(zs_ + [self.z(cx, cy)]) - min(zs_ + [self.z(cx, cy)]) <= 40.0 and campus_p.contains(q_)
                    and not react_hard_p.intersects(q_) and all(q_.distance(o) >= 250.0 for o, _k in placed_beds))
        for g_ in groups:
            gx = sum(o["x"] for o in g_) / len(g_)
            gy = sum(o["y"] for o in g_) / len(g_)
            reach = max(math.hypot(o["x"] - gx, o["y"] - gy) for o in g_) + 260.0
            size = max(BED_TYPES["hex"][1], reach * 400.0 / 182.0 * 1.05)
            q = Point(gx, gy).buffer(reach)
            zs = [self.z(gx + reach * math.cos(a_), gy + reach * math.sin(a_)) for a_ in [k * math.pi / 4.0 for k in range(8)]]
            spread_ = max(zs + [self.z(gx, gy)]) - min(zs + [self.z(gx, gy)])
            # the beds that stood before keep their draws on the main stream (the gardens' layout stays); one that is new
            # (its group stood on a slope) draws on a stream of its own
            r_ = rng if spread_ <= 40.0 else random.Random("gh:plantbeds:react:%d" % len(placed_beds))
            yaw_ = round(r_.uniform(0, 60), 1)
            col_ = [1.0, round(r_.uniform(1.0, 1.1), 3), 0.0 if r_.random() < 0.5 else 1.0, 1.0]
            if not react_fits(gx, gy, reach):
                # its bed would cross a path, a wall or a piece (read 48 checks): the group moves to clear ground once
                # the gardens are laid (3c); a group that had its bed here holds the spot until then, so the gardens
                # are laid as they were
                hold_ = None
                if spread_ <= 40.0:
                    hold_ = (q, "react")
                    self.soft.append(q)
                    placed_beds.append(hold_)
                react_later.append((g_, gx, gy, reach, size, yaw_, col_, hold_))
                continue
            self.decals.append({"mat": TRADE_DECAL % (12, TRADE_NAMES[12]), "x": round(gx, 1),
                                "y": round(gy, 1), "z": round(self.z(gx, gy), 1), "yaw": yaw_,
                                "size": round(size, 1), "kind": "Bed", "sort": 1, "depth": 80.0, "lift": 5.0, "color": col_})
            self.soft.append(q)
            placed_beds.append((q, "react"))          # the gardens keep their spacing from it
            react_beds += 1

        # 3. the rooms' gardens: blocks of beds on a grid beside each of the room's painted names (where the room is
        # read), the dome's round its specimen; each block grows from the bed nearest its name, neighbour by neighbour
        for room, (btype, most, palette, pitch_u, pitch_v, yaw, per_block) in BED_PLAN.items():
            if btype is None:
                continue
            origins = [self.specimen] if room == "dome" else [(x_, y_) for r_, x_, y_, _l, _a in getattr(self, "mark_list", []) if r_ == room]
            c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            x0, y0, x1, y1 = self.poly(room).bounds
            n_u, n_v = int((x1 - x0 + y1 - y0) / pitch_u) + 2, int((x1 - x0 + y1 - y0) / pitch_v) + 2
            room_zone = self.poly(room).buffer(600.0)
            n = 0
            for ox, oy in origins:
                if n >= most:
                    break
                grid = []
                for i in range(-n_u, n_u + 1):
                    for j in range(-n_v, n_v + 1):
                        du = i * pitch_u + (pitch_u / 2.0 if (btype == "hex" and j % 2) else 0.0)
                        dv = j * pitch_v
                        x, y = ox + du * c + dv * s_, oy + du * s_ - dv * c
                        dd = math.hypot(x - ox, y - oy)
                        if dd < (BED_REACH_DOME if room == "dome" else BED_REACH) and room_zone.contains(Point(x, y)):
                            grid.append((dd, i, j, x, y))
                grid.sort()
                laid, left, here = set(), list(grid), 0
                while n < most and here < per_block and left:
                    near = [g_ for g_ in left if any((g_[1] + di, g_[2] + dj) in laid for di in (-1, 0, 1) for dj in (-1, 0, 1))]
                    done = False
                    for pool_ in ([near] if near else []) + [left]:
                        for g_ in list(pool_):
                            _d, i, j, x, y = g_
                            left.remove(g_)
                            if try_bed(btype, x, y, yaw, room, palette[(i + j + len(laid)) % len(palette)]):
                                laid.add((i, j))
                                n += 1
                                here += 1
                                done = True
                                break
                        if done:
                            break
                    if not done:
                        break
        # 3b. the dome's planting terrace (the raised soil deck, walled, with its ramp): a block of row beds across it, in
        # line with the deck's long side; three of three readers took it, emptied, for "an unfinished, empty walled bed"
        td = self.deck.get("planting_terrace_level")
        if td is not None:
            tpoly = td[0]
            tc = tpoly.centroid
            troom = self.room_of(tc.x, tc.y)
            # in straight lines parallel to the terrace's longest wall (read 47, 2 of 3: beds on a diagonal grid read
            # as "rectangular beds at random angles, scattered")
            ring = list(tpoly.simplify(100.0).exterior.coords)
            ea, eb = max(zip(ring[:-1], ring[1:]), key=lambda ab: math.hypot(ab[1][0] - ab[0][0], ab[1][1] - ab[0][1]))
            el = math.hypot(eb[0] - ea[0], eb[1] - ea[1])
            ux, uy = (eb[0] - ea[0]) / el, (eb[1] - ea[1]) / el
            nx, ny = -uy, ux
            if not tpoly.contains(Point((ea[0] + eb[0]) / 2.0 + nx * 400.0, (ea[1] + eb[1]) / 2.0 + ny * 400.0)):
                nx, ny = -nx, -ny
            tyaw = math.degrees(math.atan2(uy, ux))
            inner_t = tpoly.buffer(-150.0)
            palette_t = ["rosette", "succulent", "creeper", "bramble"]
            t_n = 0
            lines_t = []
            for line_k, off in enumerate((600.0, 1350.0, 2100.0, 2850.0, 975.0, 1725.0, 2475.0)):
                fit = []
                for k in range(-8, 9):
                    along = el / 2.0 + k * 1200.0
                    x = ea[0] + ux * along + nx * off
                    y = ea[1] + uy * along + ny * off
                    w_ = frame(x, y, tyaw, BED_TYPES["rows"][1])
                    if inner_t.contains(Polygon([w_(u, v) for u, v in BED_TYPES["rows"][2]])) and \
                            try_bed("rows", x, y, tyaw, troom, "rosette", commit=False, ko=keep_tp):
                        fit.append((k, x, y))
                # the longest run of neighbouring spots on this line
                best, run = [], []
                for f_ in fit:
                    run = run + [f_] if run and f_[0] == run[-1][0] + 1 else [f_]
                    if len(run) > len(best):
                        best = list(run)
                lines_t.append((len(best), line_k, best))
            for nb, line_k, best in sorted(lines_t, reverse=True):
                if nb < 2 or t_n >= TERRACE_BEDS:
                    continue
                for k, x, y in best[:TERRACE_BEDS - t_n]:
                    if try_bed("rows", x, y, tyaw, troom, palette_t[(line_k + abs(k)) % len(palette_t)], ko=keep_tp):
                        t_n += 1
            print("  planting terrace (%s): %d row beds" % (troom, t_n))
        # 4. borders: narrow beds laid end to end along a wall (and the ravine's trench edge), only in runs of three
        # or more: a single bed against a wall read as a leftover
        def border_line(a, b, n_, room, off, palette):
            spec = BORDER_PLAN.get(room)
            ln = math.hypot(b[0] - a[0], b[1] - a[1])
            if spec is None or ln < 800.0:
                return
            ux, uy = (b[0] - a[0]) / ln, (b[1] - a[1]) / ln
            yaw = math.degrees(math.atan2(uy, ux))
            step = BED_TYPES["border"][1] * 0.93
            n = int((ln - 600.0) // step)
            if n < 3:
                return
            first = (ln - n * step) / 2.0 + step / 2.0
            at = [(a[0] + ux * (first + k * step) + n_[0] * off, a[1] + uy * (first + k * step) + n_[1] * off) for k in range(n)]
            kind = palette[sum(1 for (r_, t_) in counts if t_ == "border") % len(palette)]
            run = []
            for pt_ in at + [None]:
                if pt_ is not None and try_bed("border", pt_[0], pt_[1], yaw, room, kind, commit=False):
                    run.append(pt_)
                    continue
                if len(run) >= 3:
                    for rx, ry in run[:max(0, spec[0] - counts.get((room, "border"), 0))]:
                        try_bed("border", rx, ry, yaw, room, kind)
                run = []

        for a, b, n_, room, ln in self.wall_sides():
            if room in BORDER_PLAN:
                border_line(a, b, n_, room, BORDER_PLAN[room][2], BORDER_PLAN[room][1])
        tr = self.deck.get("trench_level")
        if tr is not None:
            edge = tr[0].buffer(TRENCH_BORDER_OFF).simplify(150.0)
            c_ = list(edge.exterior.coords)
            for a, b in zip(c_[:-1], c_[1:]):
                mx, my = (a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0
                ln = math.hypot(b[0] - a[0], b[1] - a[1]) or 1.0
                n_ = (-(b[1] - a[1]) / ln, (b[0] - a[0]) / ln)
                if tr[0].contains(Point(mx + n_[0] * 300.0, my + n_[1] * 300.0)):
                    n_ = (-n_[0], -n_[1])
                border_line(a, b, (0.0, 0.0), "fern_ravine", 0.0, BORDER_PLAN["fern_ravine"][1])
        # 5. the raised planters (kit beds, a decal would not show on them): their plants in rows across the bed, one
        # kind to a row, the crown or tree in the middle kept
        tall = {"west_specimen_beds": ["strangler", "rosette", "bramble"], "east_specimen_beds": ["rosette", "strangler", "bramble"],
                "orchid_beds": ["orchid", "orchid", "creeper"], "orchid_south_beds": ["orchid", "rosette"]}
        rows_n = 0
        for rid, kinds in tall.items():
            poly = self.beds.get(rid)
            if poly is None:
                continue
            c0 = poly.centroid
            top = self.z(c0.x, c0.y) + 95.0
            rr = poly.minimum_rotated_rectangle
            co = list(rr.exterior.coords)
            e1 = (co[1][0] - co[0][0], co[1][1] - co[0][1])
            e2 = (co[2][0] - co[1][0], co[2][1] - co[1][1])
            ax = e1 if math.hypot(*e1) >= math.hypot(*e2) else e2
            la = math.hypot(*ax)
            ux, uy = ax[0] / la, ax[1] / la
            inner = poly.buffer(-140.0)
            for j in range(-8, 9):
                kind = kinds[abs(j) % len(kinds)]
                mesh, r, (s0, s1) = P[kind]
                sc = (s0 + s1) / 2.0 * BED_SCALE.get(kind, 0.85)
                for i in range(-8, 9):
                    x = c0.x + ux * i * RAISED_PITCH - uy * j * RAISED_PITCH
                    y = c0.y + uy * i * RAISED_PITCH + ux * j * RAISED_PITCH
                    if not inner.contains(Point(x, y)) or math.hypot(x - c0.x, y - c0.y) < 420.0:
                        continue
                    c_ = (int(x // 2000), int(y // 2000))
                    if cells.get(c_, 0) + 1 > BED_CELL_MOST:
                        continue
                    cells[c_] = cells.get(c_, 0) + 1
                    self.add(VEG + mesh, x, y, rng.uniform(0, 360), sx=sc, sy=sc, sz=sc, z=top, collision=False)
                    self.plant_spots.append((x, y, r * sc * 0.3))
                    self.bed_plants.add((round(self.inst[-1]["x"], 1), round(self.inst[-1]["y"], 1)))
                    rows_n += 1
        # 6. the pool's rim: reeds at an even pitch round the water
        rim = self.pool.buffer(330.0).exterior if self.pool.geom_type == "Polygon" else None
        reeds = 0
        if rim is not None:
            for k in range(int(rim.length // 680.0)):
                p = rim.interpolate(k * 680.0)
                if keep_p.contains(p) and not self.pool.buffer(420.0).contains(p):
                    continue
                if GP.surface(self.path_net, ("aisle", "foot", "rail"), 60.0).contains(p):
                    continue
                if self.plant("reed", p.x, p.y, rng, scale=1.6, gap=0.4):
                    self.bed_plants.add((round(self.inst[-1]["x"], 1), round(self.inst[-1]["y"], 1)))
                    reeds += 1
        # 3c. the reactive groups held back in 2b: each moves, whole, to the nearest clear flat ground within 30 m (off
        # the paths, walls, pieces, pools and every bed now laid) and gets its bed there. A reactive plant in the 2 m at
        # the campus wall's foot (2b groups only the plants inside that strip) moves too, a group of its own with its own
        # bed and stream (read 49 check: a pitcher stood loose 1.1 m from the wall)
        for e in self.skeletal:
            pt_ = Point(e["x"], e["y"])
            if not e["label"].startswith("React_") or not campus_all.contains(pt_) or campus_p.contains(pt_):
                continue
            r_w = random.Random("gh:plantbeds:react:wall:" + e["label"])
            react_later.append(([e], e["x"], e["y"], 0.0, 0.0, round(r_w.uniform(0, 60), 1),
                                [1.0, round(r_w.uniform(1.0, 1.1), 3), 0.0 if r_w.random() < 0.5 else 1.0, 1.0], None))
        for g_, gx, gy, reach, size, yaw_, col_, hold_ in react_later:
            gx = sum(o["x"] for o in g_) / len(g_)
            gy = sum(o["y"] for o in g_) / len(g_)
            reach = max(math.hypot(o["x"] - gx, o["y"] - gy) for o in g_) + 260.0
            size = max(BED_TYPES["hex"][1], reach * 400.0 / 182.0 * 1.05)
            if hold_ is not None:
                placed_beds.remove(hold_)
            to_ = next(((gx + d_ * math.cos(k * math.pi / 12.0), gy + d_ * math.sin(k * math.pi / 12.0))
                        for d_ in np.arange(250.0, 3001.0, 250.0) for k in range(24)
                        if react_fits(gx + d_ * math.cos(k * math.pi / 12.0), gy + d_ * math.sin(k * math.pi / 12.0), reach)), None)
            if to_ is None:
                print("  reactive group at (%.0f, %.0f): no clear flat ground within 30 m, no bed" % (gx, gy))
                continue
            for o in g_:
                o["x"], o["y"] = round(o["x"] + to_[0] - gx, 1), round(o["y"] + to_[1] - gy, 1)
            react_moved.append("%s %.1f m" % ("+".join(o["label"] for o in g_), math.hypot(to_[0] - gx, to_[1] - gy) / 100.0))
            q = Point(to_[0], to_[1]).buffer(reach)
            self.decals.append({"mat": TRADE_DECAL % (12, TRADE_NAMES[12]), "x": round(to_[0], 1),
                                "y": round(to_[1], 1), "z": round(self.z(to_[0], to_[1]), 1), "yaw": yaw_,
                                "size": round(size, 1), "kind": "Bed", "sort": 1, "depth": 80.0, "lift": 5.0, "color": col_})
            self.soft.append(q)
            placed_beds.append((q, "react"))
            react_beds += 1
        print("  reactive plants: %d groups inside the campus, %d under a bed decal; moved to clear ground: %s" % (
            len(groups), react_beds, "; ".join(react_moved) or "none"))
        print("plant beds: %d loose plants inside the campus taken out; %d beds (%s), %d bed plants, %d in the raised planters' rows, %d rim reeds" % (
            len(gone), len(placed_beds), ", ".join("%s %s %d" % (r_, t_, n_) for (r_, t_), n_ in sorted(counts.items())),
            len(self.bed_plants) - reeds - rows_n, rows_n, reeds))
        self.bed_count = len(placed_beds)
        print("  beds refused (room, why): %s" % dict(sorted(why.items())))
        # what stands inside the campus now, and where (the report's count: nothing loose on open floor)
        kinds_ = {}
        fern_ = {(round(x, 1), round(y, 1)) for x, y, _s in getattr(self, "fern_spots", [])}
        bench_ = getattr(self, "bench_plants", set())
        for i, e in enumerate(self.inst):
            name = e["mesh"].rsplit("/", 1)[1]
            if not name.startswith("SM_Greenhouse_") or not campus_all.contains(Point(e["x"], e["y"])):
                continue
            k_ = (round(e["x"], 1), round(e["y"], 1))
            what = ("bed or row" if k_ in self.bed_plants else "fern bed" if k_ in fern_ else "staging" if k_ in bench_
                    else "lily" if name.endswith("MirrorLily") else "crown" if name.endswith("GlasshouseCrown")
                    else "room dress (frames, tanks)" if i < start else "loose")
            kinds_[what] = kinds_.get(what, 0) + 1
        print("plants inside the campus by where they stand: %s" % kinds_)
        self.bed_where = kinds_

    # ---- plants -------------------------------------------------------------------------------------------------
    def cap_plants(self):
        """Hold the small special plants to PLANT_CAP per room and to the cell limits: where a room or a cell is
        over, loose plants leave the fullest 20 m cells first. The fern beds' rows and the lab tanks' specimens stay."""
        if not PATHS:
            return
        rng = random.Random("gh:plantcap")
        polys = {rid: self.poly(rid) for rid in ROOMS}
        fixed = ({(round(x, 1), round(y, 1)) for x, y, _s in getattr(self, "fern_spots", [])} | getattr(self, "bench_plants", set())
                 | getattr(self, "bed_plants", set()))
        room, cell, loose = {}, {}, {}
        cells = {}
        for i, e in enumerate(self.inst):
            if not e["mesh"].rsplit("/", 1)[1].startswith("SM_Greenhouse_"):
                continue
            pt = Point(e["x"], e["y"])
            room[i] = next((rid for rid in ROOMS if polys[rid].contains(pt)), "outside")
            cell[i] = (int(e["x"] // 2000), int(e["y"] // 2000))
            cells[cell[i]] = cells.get(cell[i], 0) + 1
            loose[i] = (e["x"], e["y"]) not in fixed and e["z"] - self.z(e["x"], e["y"]) < 150.0
        gone = set()

        def drop(pick):
            cands = [i for i in room if i not in gone and loose[i] and pick(i)]
            if not cands:
                return False
            top = max(cells[cell[i]] for i in cands)
            i = rng.choice(sorted(i for i in cands if cells[cell[i]] == top))
            gone.add(i)
            cells[cell[i]] -= 1
            return True

        taken = {}
        for rid, cap in PLANT_CAP.items():
            n = sum(1 for i in room if room[i] == rid)
            while n > cap and drop(lambda i, rid=rid: room[i] == rid):
                n -= 1
                taken[rid] = taken.get(rid, 0) + 1
        while max(cells.values()) > CELL_MOST and drop(lambda i: cells[cell[i]] > CELL_MOST):
            taken["cell"] = taken.get("cell", 0) + 1
        while sum(1 for v in cells.values() if v > 15) > CELLS_OVER_15:
            low = min(v for v in cells.values() if v > 15)
            if not drop(lambda i, low=low: cells[cell[i]] == low):
                break
            taken["cell"] = taken.get("cell", 0) + 1
        while sum(1 for v in cells.values() if v > 10) > CELLS_OVER_10:
            low = min(v for v in cells.values() if v > 10)
            if not drop(lambda i, low=low: cells[cell[i]] == low):
                break
            taken["cell"] = taken.get("cell", 0) + 1
        for i in gone:
            key = self.inst[i]["mesh"].rsplit("/", 1)[1]
            self.counts[key] -= 1
        self.inst = [e for i, e in enumerate(self.inst) if i not in gone]
        left = {}
        for i in room:
            if i not in gone:
                left[room[i]] = left.get(room[i], 0) + 1
        over = ["%s %d > %d" % (rid, left.get(rid, 0), cap) for rid, cap in PLANT_CAP.items() if left.get(rid, 0) > cap]
        n15, n10 = sum(1 for v in cells.values() if v > 15), sum(1 for v in cells.values() if v > 10)
        if over or max(cells.values()) > CELL_MOST or n15 > CELLS_OVER_15 or n10 > CELLS_OVER_10:
            self.issues.append("plants over the 18:29 ceiling: %s; fullest cell %d; cells over 15: %d, over 10: %d" % (over or "no room", max(cells.values()), n15, n10))
        print("plant ceiling: %d small special plants (%d taken out: %s); fullest 20 m cell %d, cells over 15: %d, over 10: %d" % (
            sum(left.values()), len(gone), taken or "none", max(cells.values()), n15, n10))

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
        if self.path_net:
            shapes.append(GP.surface(self.path_net, ("aisle", "foot", "rail"), 45.0))
        shapes += [q.buffer(25.0) for q in self.soft]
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
        # round 3 (owner: "make sure the purpose of each room is clear"): a room's growth is its own kind. Ferns stand
        # in the fern ravine only, orchids in the orchid court only, seedlings in the nursery and the lab.
        tall = {"west_specimen_beds": ["crown", "strangler", "creeper", "bramble", "rosette"],
                "east_specimen_beds": ["banyan", "strangler", "creeper", "bramble", "rosette"],
                "orchid_beds": ["lantern", "orchid", "orchid", "orchid", "creeper"],
                "orchid_south_beds": ["orchid", "orchid", "orchid", "rosette"]}
        own_kinds = {"fern_ravine": ["fern", "fern", "fern", "reed", "moss"], "orchid_court": ["orchid", "orchid", "rosette", "moss"],
                     "nursery_gallery": ["seedling", "succulent", "seedling", "rosette"]}
        work_halls = ("potting_hall", "shipping_hall", "boiler_wing", "propagation_lab")

        def kinds_at(x, y, other):
            return own_kinds.get(self.room_of(x, y), other)
        bed_rng = random.Random("gh:fernbeds:plants")                # the fern beds' rows: their own stream, placed first
        for x, y, sc in getattr(self, "fern_spots", []):
            self.plant("fern", x, y, bed_rng, scale=sc, gap=0.3)
        for rid, kinds in tall.items():
            poly = self.beds[rid]
            c = poly.centroid
            top = self.z(c.x, c.y) + 95.0
            first = kinds[0]
            if first in ("crown", "banyan", "lantern"):
                self.plant(first, c.x, c.y, rng, scale=0.6 if first != "lantern" else 0.7, z=top, gap=0.25)
            # round 3 (owner: "certain areas are too crowded"): the beds were the densest ground of the map, 44
            # plants on 20 m x 20 m; 260 -> 350 cm and a wider gap leaves about half
            for x, y in self.scatter(rng, poly.buffer(-110.0), 350.0 * THIN):
                self.plant(rng.choice(kinds[1:]), x, y, rng, z=top, gap=0.8)
        # 2. the specimen: creepers and stranglers round the trunk's foot
        cx, cy = self.specimen
        ground = self.z(cx, cy)
        for dx, dy, dz, sc in ((-450.0, 0.0, 1700.0, 0.6), (-800.0, 520.0, 1300.0, 0.46), (-300.0, -600.0, 1400.0, 0.48)):   # small and south of the axis: their camera shadow stays on the root mass
            self.add(VEG + P["crown"][0], cx + dx, cy + dy, rng.uniform(0, 360), sx=sc, sy=sc, sz=sc, z=ground + dz, collision=False)
        for k in range(64):
            a = rng.uniform(0, 2 * math.pi)
            f = rng.uniform(0.55, 1.3)
            x, y = cx + math.cos(a) * 1900.0 * f, cy + math.sin(a) * 2300.0 * f
            if not keep.contains(Point(x, y)):
                self.plant(rng.choice(["creeper", "strangler", "strangler", "rosette", "bramble", "creeper"]), x, y, rng, gap=0.7)
        # 3. along the walls, inside: medium growth where no door is
        band = unary_union([LineString(self.paths[k]["points"]).buffer(800.0) for k in ("campus_wall", "dome_ribs")])
        wall_band = band.intersection(free)
        for x, y in self.scatter(rng, wall_band, 460.0 * THIN):
            room = self.room_of(x, y)
            if room in work_halls:                                    # a work floor: a weed in one crack out of four
                if rng.random() < 0.25:
                    self.plant(rng.choice(["moss", "bramble"]), x, y, rng, gap=0.75)
                continue
            self.plant(rng.choice(own_kinds.get(room, ["reed", "bramble", "strangler", "creeper", "rosette", "strangler"])), x, y, rng, gap=0.75)
        # 4. the fern ravine: ferns over the trench
        # round 3b: the bed ferns are planted before anything else (see below); the loose ferns over the trench
        # stand wider (390 -> FERN_LOOSE cm) so that the room holds no more plants than it did
        ravine = self.poly("fern_ravine").difference(unary_union([keep, blockers, ramps]))
        trench = self.deck["trench_level"][0]
        for x, y in self.scatter(rng, ravine.intersection(trench.buffer(900.0)).difference(trench.buffer(130.0)), FERN_LOOSE * THIN):
            self.plant(rng.choice(["fern", "fern", "fern", "reed", "moss"]), x, y, rng)
        for x, y in self.scatter(rng, trench.buffer(-250.0).difference(keep), 800.0 * THIN):
            self.plant(rng.choice(["moss", "reed"]), x, y, rng)
        # 5. the pool: lilies on the water, reeds on the rim
        for x, y in self.scatter(rng, self.pool.buffer(-250.0), 580.0 * THIN):
            self.plant("lily", x, y, rng, z=self.water_z)
        for x, y in self.scatter(rng, self.pool.buffer(420.0).difference(self.pool.buffer(190.0)).difference(unary_union([keep, ramps])), 540.0 * THIN):
            self.plant(rng.choice(["reed", "reed", "rosette", "moss"]), x, y, rng)
        # 6. decks with their own growth
        # round 3: wider everywhere (the planting terrace and the nursery plateau were peppered at 2.3 to 2.6 plants
        # per 100 m2), and the nursery plateau's seedlings stand in the frames' rows instead (build_rooms)
        by_deck = {"orchid_bowl_level": (["orchid", "orchid", "rosette", "moss", "orchid"], 740.0),
                   "nursery_deck_level": (["succulent", "rosette", "moss"], 1500.0),
                   "planting_terrace_level": (["bramble", "succulent", "rosette", "creeper", "strangler"], 660.0),
                   "potting_terrace_level": (["moss", "bramble", "succulent"], 1500.0),
                   "lab_wing_level": (["seedling", "moss", "seedling"], 900.0),
                   "boiler_platform_level": (["moss", "bramble", "succulent"], 1900.0),
                   "lower_dome_aisle_level": (["moss", "reed", "rosette"], 1300.0)}
        for did, (kinds, spacing) in by_deck.items():
            poly = self.deck[did][0].buffer(-300.0).difference(unary_union([keep, blockers, ramps]))
            for x, y in self.scatter(rng, poly, spacing * THIN):
                self.plant(rng.choice(kinds), x, y, rng)
        # 7. open floors: low, sparse; denser inside the dome
        def clumps(area, spacing, kinds, lo=3, hi=7, reach=380.0):
            for x, y in self.scatter(rng, area, spacing):
                for _ in range(rng.randint(lo, hi)):
                    a, d = rng.uniform(0, 2 * math.pi), rng.uniform(0.0, reach)
                    px, py = x + math.cos(a) * d, y + math.sin(a) * d
                    if area.contains(Point(px, py)):
                        self.plant(rng.choice(kinds_at(px, py, kinds)), px, py, rng, gap=0.7)

        open_dome = free.intersection(dome).difference(decks.buffer(300.0))
        open_halls = free.difference(dome).difference(decks.buffer(300.0))
        # round 3: growth in drifts with bare ground between them, not an even pepper; and the working halls
        # (potting, shipping, boilers, lab) keep a hard floor: weeds in a few cracks only, so they read as work floors
        hard = unary_union([self.poly(k) for k in ("potting_hall", "shipping_hall", "boiler_wing", "propagation_lab")])
        soft_halls = open_halls.difference(hard)
        hard_halls = open_halls.intersection(hard)
        clumps(open_dome, 1850.0 * THIN, ["strangler", "rosette", "bramble", "reed", "creeper", "moss"], 4, 8, 420.0)
        clumps(soft_halls, 2250.0 * THIN, ["bramble", "succulent", "moss", "reed"], 3, 6)
        clumps(hard_halls, 3600.0 * THIN, ["bramble", "moss", "succulent"], 2, 3, 260.0)
        for x, y in self.scatter(rng, open_dome, 1350.0 * THIN):
            self.plant(rng.choice(["moss", "moss", "rosette", "succulent", "reed"]), x, y, rng)
        for x, y in self.scatter(rng, soft_halls, 1650.0 * THIN):
            self.plant(rng.choice(kinds_at(x, y, ["moss", "moss", "succulent", "bramble"])), x, y, rng)
        # 8. outside: trees in the grounds (trunk blocked), brush along the outer wall
        play = Polygon([(-HALF, -HALF), (-HALF, HALF), (HALF, HALF), (HALF, -HALF)])
        grounds = play.buffer(-700.0).difference(unary_union([campus.buffer(900.0), keep.buffer(900.0)]))
        for x, y in self.scatter(rng, grounds, 2300.0):
            kind = rng.choice(["spire", "lantern", "willow", "spire"])
            if self.plant(kind, x, y, rng, gap=0.5):
                self.discs.append((x, y, 110.0))
                self.navboxes.append([round(x, 1), round(y, 1), 110.0, 110.0, 0.0, self.z(x, y) - 200.0, self.z(x, y) + 800.0])
        outer = play.buffer(-300.0).difference(unary_union([campus.buffer(120.0), keep, blockers]))
        for x, y in self.scatter(rng, outer.intersection(campus.buffer(700.0)), 640.0 * THIN):
            self.plant(rng.choice(["bramble", "reed", "creeper", "strangler"]), x, y, rng)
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
        most = {"jaw": 6, "pod": 10, "fan": 6, "pitcher": 3}     # what round 2d placed: round 3 never adds one

        def react(kind, x, y, n, spread):
            placed = 0
            n = min(n, most[kind] - sum(1 for e in self.skeletal if e["label"].startswith("React_" + kind)))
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
        """Landscape paint. Pass 12-13 (landscape detail): the six Berlin layers plus GHMoss, GHLeaf, GHGravel and GHPeat
        (M_RTS_Landscape_Greenhouse). Each area gets its base recipe (work floors grey, planted rooms dark soil, grounds
        scrub), then overlays driven by what stands there: peat around beds and plants, leaf litter under the trees and
        drifted against the walls, moss in hollows, at wall feet and round the pool, gravel spilling off the path edges.
        Every overlay edge is a noisy threshold at two scales, so borders wander instead of following the 1 m raster."""
        n1, n2, n3 = fbm(21, 2600.0), fbm(22, 900.0, 2), fbm(23, 5200.0)
        b1, b2, b3 = fbm(31, 700.0, 3), fbm(32, 1600.0, 3), fbm(33, 350.0, 2)
        z1, z2, z3 = [(f - f.mean()) / max(f.std(), 1e-6) for f in (b1, b2, b3)]   # the same fields at std 1

        def patch(z, cover):
            """0/1-ish patches covering about `cover` of the ground, soft over ~a third of a noise feature."""
            q = {0.15: 1.04, 0.25: 0.67, 0.35: 0.39, 0.5: 0.0}.get(cover, 0.0)
            return smoothstep(q - 0.5, q + 0.5, z)          # 12-13: +-0.35 read as camouflage, +-0.9 as one flat smear
        W = {k: np.zeros(SHAPE) for k in LAYERS}
        W["BerlinScrub"] += 0.5 + 0.3 * (n1 - 0.5)                 # the grounds outside
        W["BerlinMud"] += 0.3 + 0.3 * (n2 - 0.5)
        W["BerlinRubble"] += 0.2 * smoothstep(0.45, 0.7, n3)

        def lay(mask, weights, soft=1.5):
            m = ndimage.gaussian_filter(mask.astype(float), soft)
            lay_soft(m, weights)

        def lay_soft(m, weights):
            m = np.clip(m, 0.0, 1.0)
            for k in LAYERS:
                W[k] *= (1.0 - m)
            for k, v in weights.items():
                W[k] += m * v

        def wander(field, lo, hi, amount=0.35):
            """A soft edge on a 0..1 field that wanders with two noise scales."""
            return smoothstep(lo, hi, field + amount * 0.25 * (z1 + 0.35 * z3)) * smoothstep(0.02, 0.15, field)

        def density(points, sigma):
            img = np.zeros(SHAPE)
            for x, y in points:
                c, r = self.vpx(x, y)
                if 0 <= int(r) < V and 0 <= int(c) < V:
                    img[int(r), int(c)] += 1.0
            return ndimage.gaussian_filter(img, sigma)

        campus = self.mask(self.campus)
        dome = Polygon([GG.cm(c) for c in GG.DOME.exterior.coords])
        dome_m = self.mask(dome)
        soil_rooms = ("fern_ravine", "nursery_gallery", "orchid_court")
        # 12-13 read 3: ash/cobble/gravel patches read as "dark stains on the pale yard"; the yards stay one even floor
        # (variation only from the textures and a faint large-scale drift)
        lay(campus, {"BerlinAsh": 0.46 + 0.06 * (b2 - 0.5), "BerlinCobble": 0.24, "BerlinRubble": 0.08, "GHGravel": 0.2 - 0.06 * (b2 - 0.5)}, 2.0)
        # 12-13 read: pale cobble/glass patches in the dome read as white blobs next to the walkways; the variety is
        # now in hue at one value (scrub, peat, moss, leaf, mud)
        lay(dome_m, {"BerlinScrub": 0.2 + 0.3 * patch(z2, 0.35), "GHPeat": 0.14 + 0.3 * patch(-z2, 0.35),
                     "GHMoss": 0.06 + 0.4 * patch(z1, 0.25), "GHLeaf": 0.06 + 0.35 * patch(z1 + z2, 0.25),
                     "BerlinMud": 0.08 + 0.2 * patch(z3, 0.25), "BerlinGlass": 0.04}, 2.0)
        # 12-13 read 3: seen from the whole-map camera the 3.5 m leaf term and the full-contrast patches read as camouflage
        # that competes with the beds; larger patches (7 and 16 m fields only) at about two-thirds contrast
        soil = {"GHPeat": 0.23 + 0.32 * patch(z2, 0.5), "BerlinScrub": 0.15 + 0.26 * patch(-z2, 0.35), "BerlinMud": 0.12,
                "GHMoss": 0.06 + 0.36 * patch(z1, 0.25), "GHLeaf": 0.06 + 0.32 * patch((z2 - z1) / 1.4, 0.25)}
        for rid in soil_rooms:
            lay(self.mask(self.poly(rid).intersection(self.campus)), soil, 3.0)
        # round 3: the potting terrace is the potting hall's raised work floor, so it gets the hall's floor (a reader
        # of the pictures took the soil-brown terrace for another room)
        work_decks = ("boiler_platform_level", "lab_wing_level", "shipping_bay_level", "lower_dome_aisle_level") + \
            (("potting_terrace_level",) if self.path_net else ())
        for did in [k for k in ("planting_terrace_level", "potting_terrace_level", "orchid_bowl_level", "nursery_deck_level")
                    if k not in work_decks]:
            lay(self.mask(self.deck[did][0]), {"GHPeat": 0.25 + 0.4 * patch(z2, 0.5), "BerlinMud": 0.12, "BerlinScrub": 0.1 + 0.3 * patch(-z2, 0.35),
                                               "GHLeaf": 0.03 + 0.4 * patch(z3, 0.15), "BerlinAsh": 0.06}, 1.5)
        lay(self.mask(self.deck["trench_level"][0]), {"BerlinMud": 0.6, "GHMoss": 0.25 + 0.3 * (b1 - 0.5), "BerlinScrub": 0.15}, 1.0)
        for did in work_decks:
            lay(self.mask(self.deck[did][0]), {"BerlinAsh": 0.46 + 0.06 * (b2 - 0.5), "BerlinRubble": 0.08, "BerlinCobble": 0.22,
                                               "GHGravel": 0.2 - 0.06 * (b2 - 0.5)}, 1.5)
        roads = unary_union([LineString(p["points"]).buffer(p["width"] / 2.0) for p in self.spec["paths"]
                             if p["kind"] in ("road", "lane")])
        road_m = self.mask(roads)
        # grounds: gravel and grit thrown off the roads, worn verges
        road_d = ndimage.distance_transform_edt(~road_m)
        lay_soft(wander(1.0 - road_d / 4.0, 0.35, 0.8) * (~road_m) * (~campus) * 0.6, {"GHGravel": 0.4, "BerlinMud": 0.4, "BerlinAsh": 0.2})
        lay(road_m, {"BerlinCobble": 0.55, "BerlinAsh": 0.3, "GHGravel": 0.15}, 1.5)
        lay(self.mask(unary_union([o[1] for o in self.openings() if not o[3]])), {"BerlinCobble": 0.5, "BerlinAsh": 0.35,
                                                                                  "GHGravel": 0.15}, 1.0)
        if self.path_net:                                         # under the paving decals: what shows where a slab is gone
            path_m = self.mask(GP.surface(self.path_net, ("aisle", "foot")))
            # worn verges either side of the paths: gravel and ash trodden out over the soil, fading over ~2.5 m
            path_d = ndimage.distance_transform_edt(~path_m)
            verge = wander(1.0 - path_d / 2.0, 0.3, 0.8) * (~path_m)
            lay_soft(verge * 0.45, {"GHGravel": 0.4, "BerlinMud": 0.35, "BerlinAsh": 0.25})   # 12-13 read: grey verges blurred path edges
            lay(path_m, {"BerlinCobble": 0.62, "BerlinAsh": 0.2, "GHGravel": 0.18}, 0.7)
        for f in self.spec["features"]:
            if f["kind"] == "player_start":
                lay(self.mask(Point(f["at"]).buffer(4900.0)), {"BerlinAsh": 0.5, "BerlinCobble": 0.3, "GHGravel": 0.2}, 3.0)

        work_m = np.zeros(SHAPE, bool)
        for did in work_decks:
            work_m |= self.mask(self.deck[did][0])
        planted_m = dome_m | np.any([self.mask(self.poly(r).intersection(self.campus)) for r in soil_rooms], axis=0)
        for did in ("planting_terrace_level", "potting_terrace_level", "orchid_bowl_level", "nursery_deck_level", "trench_level"):
            if did not in work_decks:
                planted_m |= self.mask(self.deck[did][0])
        hard = (campus & ~planted_m) | work_m
        soft_ground = 1.0 - ndimage.gaussian_filter(hard.astype(float), 2.0)    # 12-13 read: moss read as stains on work floors
        # what stands there: plants and beds put peat round themselves, trees drop leaves
        trees = [(i["x"], i["y"]) for i in self.inst if "/SM_GreenhouseTree_" in i["mesh"]]
        plants = [(i["x"], i["y"]) for i in self.inst if "/SM_Greenhouse_" in i["mesh"]]
        beds = [(d["x"], d["y"], max(d.get("size_xy") or [d.get("size", 200.0)] * 2)) for d in self.decals
                if "TradeDecal" in d["mat"] and any(k in d["mat"] for k in ("Bed", "FernBeds"))]
        bed_m = np.zeros(SHAPE, bool)
        for x, y, size in beds:
            bed_m |= np.hypot(self.X - x, self.Y - y) < size * 0.5
        bed_d = ndimage.distance_transform_edt(~bed_m)              # metres from a bed's edge
        plant_d = density(plants, 2.0)
        peat = np.clip(np.maximum(1.0 - bed_d / 6.0, plant_d * 6.0), 0.0, 1.0)
        lay_soft(wander(peat, 0.2, 0.9, 0.8) * 0.6 * soft_ground, {"GHPeat": 0.5, "GHLeaf": 0.2, "BerlinScrub": 0.2, "GHMoss": 0.1})
        canopy = np.clip(density(trees, 7.0) * 60.0, 0.0, 1.0)
        litter = wander(canopy * 0.8 + 0.15 * z2, 0.3, 0.65, 0.8) * smoothstep(0.03, 0.25, canopy)   # only under trees
        lay_soft(litter * (0.85 + 0.15 * (~campus)) * (0.25 + 0.75 * soft_ground), {"GHLeaf": 0.72 + 0.1 * (~campus), "GHPeat": 0.1, "BerlinScrub": 0.18 - 0.1 * (~campus)})
        # the grounds outside: drifts of leaves, moss in the damp, bare mud and gravel patches at a 10-20 m scale
        out = (~campus).astype(float)
        # 12-13 outside-only read: under the crimson light every outside patch read as the same red-brown ("no visible
        # moss, gravel or litter"); the grounds get fewer but surer material changes: green moss hollows, grey gravel
        # clearings (kept 4-10 m off the roads so they never read as path), leaf drifts. Campus weights unchanged.
        far_road = smoothstep(400.0 / 100.0, 1000.0 / 100.0, road_d)
        # outside read r7: the patches' edges read "crisp, cut-out" (camouflage); feather every outside patch over ~4 m
        def feather(m):
            return np.clip(ndimage.gaussian_filter(m, 2.5) * 1.25, 0.0, 1.0)   # soft edge, patch cores keep full weight
        # r7 also: pale tan gravel clearings sat in the path tone (paths "slightly harder" 3/3), so the clearings are bare
        # mud now, and every outside patch keeps 4-10 m off the roads and paths
        if self.path_net:
            far_road = far_road * smoothstep(4.0, 10.0, path_d)
        lay_soft(out * far_road * feather(patch(z2, 0.25)) * 0.7, {"GHLeaf": 0.6, "BerlinScrub": 0.25, "GHPeat": 0.15})
        lay_soft(out * far_road * feather(patch(z1 - 0.5 * z2, 0.15)) * 0.75, {"GHMoss": 0.62, "BerlinMud": 0.18, "BerlinScrub": 0.2})
        lay_soft(out * far_road * feather(patch(-z2 - 0.5 * z1, 0.15)) * 0.6, {"BerlinMud": 0.6, "GHPeat": 0.2, "BerlinScrub": 0.2})

        # damp: hollows, the low rooms, the pool shore; moss and wet mud there
        hollow = np.clip((ndimage.gaussian_filter(self.Z, 6.0) - self.Z) / 60.0, 0.0, 1.0)
        low = smoothstep(-150.0, -500.0, self.Z) * campus
        pool_m = self.mask(self.pool) if not self.pool.is_empty else np.zeros(SHAPE, bool)
        shore = np.clip(1.0 - ndimage.distance_transform_edt(~pool_m) / 6.0, 0.0, 1.0) * (~pool_m)
        damp = np.clip(0.8 * hollow + 0.35 * low + shore, 0.0, 1.0) * soft_ground
        lay_soft(wander(damp, 0.3, 0.8) * 0.7, {"GHMoss": 0.5, "BerlinMud": 0.3, "GHPeat": 0.2})

        for cx, cy, rad in self.craters:
            lay(np.hypot(self.X - cx, self.Y - cy) < rad, {"BerlinMud": 0.5, "BerlinGlass": 0.35, "GHMoss": 0.15}, 2.0)
        for n in self.nodes:
            if n["kind"] == "Radixite" and not n["pool"]:
                lay(np.hypot(self.X - n["x"], self.Y - n["y"]) < 500.0, {"BerlinGlass": 0.6, "BerlinMud": 0.4}, 2.5)
        # wall feet: broken glazing right at the foot, then moss in its shade and leaves blown into the corners
        img = Image.new("L", (V, V), 0)
        dr = ImageDraw.Draw(img)
        for x0, y0, x1, y1, hy in self.runs:
            dr.line([self.vpx(x0, y0), self.vpx(x1, y1)], fill=1, width=3)
        wall_px = np.asarray(img) > 0
        # moss and leaf drifts follow the design's walls only (self.runs also holds every kerb and retaining edge)
        img2 = Image.new("L", (V, V), 0)
        dr2 = ImageDraw.Draw(img2)
        for line in self.wall_line.values():
            dr2.line([self.vpx(x, y) for x, y in line.coords], fill=1, width=2)
        design_wall = np.asarray(img2) > 0
        wall_d = ndimage.distance_transform_edt(~design_wall)
        corner = np.clip(ndimage.gaussian_filter(design_wall.astype(float), 4.0) * 6.0 - 0.6, 0.0, 1.0)
        shade = wander(1.0 - wall_d / 5.0, 0.35, 0.7) * (~design_wall)
        lay_soft(shade * 0.45 * soft_ground, {"GHMoss": 0.45, "BerlinMud": 0.25, "GHLeaf": 0.3})
        lay_soft(wander(corner, 0.3, 0.7) * 0.6 * (0.3 + 0.7 * soft_ground), {"GHLeaf": 0.6, "GHPeat": 0.15, "BerlinRubble": 0.25})
        # 12-13 read 2: soil overlays (bed peat, litter, wall drifts) crept past the planted rooms onto the plazas as
        # ragged "spilled stain" lobes; on hard floors the soil layers are pulled back to a light dusting, so a planted
        # room ends at its own (1-2 m soft) edge again
        hard_s = ndimage.gaussian_filter(hard.astype(float), 1.0)
        moved = np.zeros(SHAPE)
        for k in ("GHPeat", "GHMoss", "GHLeaf", "BerlinMud", "BerlinScrub"):
            cut = W[k] * 0.85 * hard_s
            W[k] -= cut
            moved += cut
        for k, v in (("BerlinAsh", 0.46), ("BerlinCobble", 0.24), ("GHGravel", 0.2), ("BerlinRubble", 0.1)):
            W[k] += moved * v
        # paths and roads last: the overlays above may only dust them, never cover them
        if self.path_net:
            lay_soft(ndimage.gaussian_filter(path_m.astype(float), 0.7) * 0.85,
                     {"BerlinCobble": 0.62, "BerlinAsh": 0.2, "GHGravel": 0.18})
        lay_soft(ndimage.gaussian_filter(road_m.astype(float), 1.5) * 0.85, {"BerlinCobble": 0.55, "BerlinAsh": 0.3, "GHGravel": 0.15})
        foot = np.clip(ndimage.gaussian_filter(wall_px.astype(float), 2.2) * 2.2, 0.0, 0.7)
        for k in LAYERS:
            W[k] *= (1.0 - foot)
        W["BerlinGlass"] += foot * 0.6
        W["BerlinRubble"] += foot * 0.4

        # weights -> 0..255, small ones dropped, then at most MAX_LAYERS per landscape component (a fifth and a ninth
        # layer cost a component another weight map each)
        tot = sum(np.clip(W[k], 0.0, None) for k in LAYERS) + 1e-9
        F = {k: np.clip(W[k], 0.0, None) / tot for k in LAYERS}
        for k in LAYERS:
            F[k] = np.where(F[k] < 0.035, 0.0, F[k])
        allowed = {k: np.ones(SHAPE, bool) for k in LAYERS}
        self.layer_counts = []
        for ci in range(COMPONENTS):
            for cj in range(COMPONENTS):
                sl = (slice(ci * QUADS, ci * QUADS + QUADS + 1), slice(cj * QUADS, cj * QUADS + QUADS + 1))
                sums = sorted(((F[k][sl].sum(), k) for k in LAYERS), reverse=True)
                keep = [k for s, k in sums[:MAX_LAYERS] if s > 0.0]
                self.layer_counts.append(len(keep))
                for k in LAYERS:
                    if k not in keep:
                        # 12-13 read 2: renormalising a dropped layer away made the rest jump at the component border
                        # (straight seams, soil "spilling" in rectangles); its weight goes to its closest kept look-alike
                        tgt = next((t for t in LAYER_ALIKE[k] if t in keep), None)
                        if tgt is not None:
                            F[tgt][sl] += F[k][sl]
                        F[k][sl] = 0.0
                        allowed[k][sl] = False
        for k in LAYERS:
            F[k] = np.where(allowed[k], F[k], 0.0)
        tot = sum(F[k] for k in LAYERS)
        best = np.argmax(np.stack([np.where(allowed[k], 1.0, 0.0) * (1.0 + W[k]) for k in LAYERS]), axis=0)
        empty = tot <= 0.0
        for idx, k in enumerate(LAYERS):
            F[k] = np.where(empty, (best == idx).astype(float), F[k] / np.maximum(tot, 1e-9))
        self.W = {}
        acc = np.zeros(SHAPE)
        for k in LAYERS[:-1]:
            w = np.round(F[k] * 255.0)
            self.W[k] = w
            acc += w
        self.W[LAYERS[-1]] = np.where(F[LAYERS[-1]] > 0.0, np.clip(255.0 - acc, 0.0, 255.0), 0.0)
        rest = 255.0 - acc - self.W[LAYERS[-1]]                 # rounding left-over goes to the vertex's largest layer
        big = np.argmax(np.stack([self.W[k] for k in LAYERS]), axis=0)
        for idx, k in enumerate(LAYERS):
            self.W[k] = np.where(big == idx, self.W[k] + rest, self.W[k])
        for k in LAYERS:
            self.W[k] = np.clip(self.W[k], 0, 255).astype(np.uint8)
        print("landscape layers per component: max %d, mean %.1f; vertex sums %d..%d" % (
            max(self.layer_counts), sum(self.layer_counts) / len(self.layer_counts),
            int(sum(self.W[k].astype(int) for k in LAYERS).min()), int(sum(self.W[k].astype(int) for k in LAYERS).max())))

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
            "footpaths": [{"id": q["id"], "room": q["room"], "kind": q["kind"], "width": q["width"],
                           "points": [[round(x, 1), round(y, 1)] for x, y in q["line"].coords]} for q in self.path_net],
        }
        with open(os.path.join(OUT, "GH_layout.json"), "w") as handle:
            json.dump(layout, handle, indent=1)
        with open(os.path.join(OUT, "GH_dress.json"), "w") as handle:
            json.dump({"inst": self.inst, "navboxes": self.navboxes, "actors": self.actors, "skeletal": self.skeletal,
                       "decals": self.decals}, handle)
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
                   "BerlinGlass": (120, 160, 150), "BerlinScrub": (104, 124, 82), "BerlinMud": (96, 84, 70),
                   "GHMoss": (64, 82, 36), "GHLeaf": (110, 74, 38), "GHGravel": (140, 132, 120), "GHPeat": (48, 38, 32)}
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
    g.build_paths()
    g.build_pylons()
    g.cut_pylons()
    g.build_rooms()
    g.build_cover()
    g.build_hall_groups()
    g.sweep_paving()
    g.build_fern_beds()
    g.build_room_dress()
    g.build_trade_traces()
    g.plants_from = len(g.inst)
    g.build_plants()
    g.build_plant_beds()
    g.cap_plants()
    g.build_layers()
    ok = g.check()
    g.write()
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
