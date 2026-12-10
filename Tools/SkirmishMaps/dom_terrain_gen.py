"""Heights, Berlin landscape layers and dressing for SK_Domruine, the cathedral-ruin 1v1 skirmish map (round 2 design,
2026-12-09).

Design source: MapDesigner/Skirmish/Domruine/sk_domruine.layout.json (612 x 612 m, exact north / south mirror about the
church's long axis: the north twin of (x, y) is (-x, y)). Writes Saved/SkirmishMaps/Domruine/terrain/{DOM_height.raw,
DOM_layer_<name>.raw, DOM_layout.json, DOM_dress.json, preview.png, check.txt}; dom_map_build.py builds the map from
them in a throwaway editor.

    python Source/Tools/SkirmishMaps/dom_terrain_gen.py

The church is built from the Dom kit (D:/Blender/.../Environment/BerlinDom/Model/gen_dom.py): 5 m wall modules by
standing height, arcade piers with choke walls, rubble banks, fallen-vault masses. Every wall of the design becomes
runs of modules between its openings. What blocks whom:
  infantry gaps (4.5 / 5 m in the design)  -> 2.20 m clear: wide for men, under the 2.6 m a light tank needs
  8 m gaps (medium, no heavy)              -> 3.75 m clear: over the 3.4 m of a medium tank, under the 4.2 m of a heavy
(the navmesh widens every null box by the agent radius - 35 / 120 / 160 / 200 cm - and needs about one 19 cm cell left)
  12 / 14 m gaps                           -> as drawn
Each run also gets a null-area nav box (no navmesh through or on top of a wall), each fallen-vault mass one too.
The kit meshes follow the project's ruin collision (they stop weapons and clicks, not units or the camera), so the
navmesh is shaped by those nav boxes alone - piers, buttresses and set pieces have their own. Only the choir stairs
are walked on (ramp hull). The offline check at the end rasterises every blocker (25 cm cells) and floods from HQ 1 per unit class; it must agree with the
design's room table (MapDesigner/Skirmish/Domruine/out/routes.md) before any editor build.
"""
import importlib.util
import json
import math
import os
import random
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
DESIGN = os.path.join(ROOT, "MapDesigner", "Skirmish", "Domruine")
SPEC_FILE = os.path.join(DESIGN, "sk_domruine.layout.json")
OUT = os.environ.get("DOM_TERRAIN_OUT") or os.path.join(ROOT, "Saved", "SkirmishMaps", "Domruine", "terrain")   # override: compare runs
MAP_PATH = "/Game/RTS_Survival/Maps/Skirmish/SK_Domruine"

_spec = importlib.util.spec_from_file_location("gen_domruine", os.path.join(DESIGN, "gen_domruine.py"))
gen = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(gen)

COMPONENTS = 13                         # 819 m: the 612 m play area plus 103 m of camera margin a side
QUADS = 63
QUAD_CM = 100.0
V = COMPONENTS * QUADS + 1
SIZE = COMPONENTS * QUADS * QUAD_CM
SHAPE = (V, V)                          # work arrays: row = north..south, col = west..east
HALF = 30600.0
LAYERS = ["BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud"]

CHOIR_Z = 240.0
STAIR_RUN, STAIR_HALF, STAIR_CLEAR = 650.0, 200.0, 110.0
INF_CLEAR, MED_CLEAR = 220.0, 375.0     # clear width of an infantry gap / an 8 m (medium) gap
MOD = 500.0                             # kit module length
# the radixite blight shader draws 8 circles (URadixiteBlightSubsystem MaxBlobs); a 9th field makes it merge the two
# nearest fields into one 60 m disc. The axis crater therefore stays a plain bomb crater: 4 fields per side.
SKIP_NODES = ("nave_rdx",)

ENV = "/Game/RTS_Survival/Blueprints/Environment/"
DOM = ENV + "Berlin/Dom/SM_Dom_"
CH = ENV + "Berlin/Church/"
RUIN = ENV + "Berlin/RuinKit/"
HEAP = RUIN + "Cover/BP_BerlinCoverHeap_"
DEST = ENV + "DestructableEnvActor/"
DEC = "/Game/RTS_Survival/Materials/Decals/"
RUB = ENV + "Berlin/RubbleDecals/MI_BerlinRubbleDecal_"
RUBN = ["00_BrickSpillFan", "01_BrickHeapSpread", "02_MasonryStrip", "03_CornerPile", "04_PlasterDust",
        "05_ConcreteRebar", "06_RoofTiles", "07_SlateShards", "08_CharredTimber", "09_AshSoot", "10_GlassShards",
        "11_SettsTornUp", "12_PavingSlabs", "13_SteelScrap", "14_SandstoneBlocks", "15_GritSpill"]
CRATER_DECALS = [DEC + "CraterDirt/MI_Decal_Crater_Dirt_%02d" % k for k in (1, 2, 3, 4, 5, 6)]
CHUNKS = ["/Game/DBK/Models/Rubble/Concrete/DBK_Concrete_Rubble_Small_%s" % c for c in "ABCD"] + \
         ["/Game/DBK/Models/Rubble/Brick/DBK_Brick_Rubble_%s" % c for c in "CD"]
WRECKS = ["Military/DestTanks/BP_Env_DestroyedPzIII", "Military/DestTanks/BP_Env_DestroyedT34",
          "Military/DestTanks/BP_Env_DestroyedPzII", "Military/DestTanks/BP_Env_Destroyed_KV1E"]
BACKDROP = ["E5_Shell1St_A", "E5_Shell1St_B", "E7_HalfHouse_A", "E7_HalfHouse_B", "E4_StubRing_A", "E6_HeapFin_A",
            "B2_Facade2St_A", "B3_Facade4St", "B4_Firewall"]
SLAB = CH + "SM_Church_FloorSlab"
RIT = DOM.replace("SM_Dom_", "Ritual/SM_Dom_")          # round 3 ritual props (gen_dom_ritual.py, dom_ritual_build.py)
BONES = ["/Game/Megascans/Decals/Scattered_Bones_uk1ceb1h/MI_Scattered_Bones_uk1ceb1h_4K",
         "/Game/Megascans/Decals/Scattered_Bones_uk1cdj1h/MI_Scattered_Bones_uk1cdj1h_8K"]
STONES = [CH + "SM_Church_Gravestone_%s" % c for c in "ABCD"]

TIERS = ["H03", "H06", "H09", "H14", "H16", "H24"]
PIECES = {"H03": ["Wall_H03_A", "Wall_H03_B"], "H06": ["Wall_H06_A", "Wall_H06_B"], "H09": ["Wall_H09_A", "Wall_H09_B"],
          "H14": ["Wall_H14_A", "Wall_H14_B"], "H16": ["Wall_H16_A", "Wall_H16_B"],
          "H24": ["Wall_H24_A", "Wall_H24_B", "Wall_H24_A"]}
SOLID = {"H03": ["Wall_H03_A", "Wall_H03_B"], "H06": ["Wall_H06_B"], "H09": ["Wall_H09_B"], "H14": ["Wall_H09_B"],
         "H16": ["Wall_H09_B"], "H24": ["Wall_H09_B"]}

# unit classes of the offline reach check: navmesh agent radius plus half a 19 cm cell
CLASSES = (("infantry", 45.0), ("light", 130.0), ("medium", 170.0), ("heavy", 210.0))
ROOMS = [  # the design's room table (routes.md): probe (m), reached by infantry / light / medium / heavy
    ("vessel", (-8, -120), "1111"), ("cross road", (-71, -45), "1111"), ("west crossing", (0, -230), "1111"),
    ("east crossing", (0, 110), "1111"), ("Vorhalle", (10, -285), "1111"), ("west transept road", (-150, -222), "1111"),
    ("east transept road", (-150, 128), "1111"), ("outer aisle", (-71, -100), "1110"),
    ("inner aisle west room", (-41, -150), "1000"), ("inner aisle middle room", (-41, -80), "1000"),
    ("inner aisle east room", (-41, 60), "1000"), ("nave chapel", (-108, -95), "1000"),
    ("west transept, east aisle", (-150, -185), "1000"), ("west transept, side aisle", (-150, -275), "1000"),
    ("east transept, west aisle", (-150, 92), "1000"), ("east transept, altar aisle", (-150, 166), "1000"),
    ("arm end chapel west", (-281, -270), "1000"), ("arm end chapel east", (-281, 130), "1000"),
    ("tower stump", (-62, -283), "1000"), ("ambulatory", (-41, 200), "1110"), ("choir chapel", (-75, 195), "1000"),
    ("radial choir chapel", (-44, 271), "1110"), ("raised choir", (0, 190), "1000"),
    ("altar gallery", (-140, 168), "1000"), ("triforium", (-41, -81), "1000"), ("west gallery", (-175, -290), "1000"),
    ("end chapel tier", (-280, 106), "1000"), ("end chapel upper tier", (-294, 130), "1000"),
    ("tower tier", (-52, -292), "1000"), ("tower upper tier", (-78, -297), "1000"),
    ("crypt west", (-41, -139), "1000"), ("crypt east", (-41, 60), "1000"), ("crypt arm", (-284, -206), "1000"),
]
# ---- round 4 (owner 2026-12-09): room identity, great columns, fallen roof, raised ground, stained-glass windows ----
R4 = DOM.replace("SM_Dom_", "R4/SM_Dom_")                # gen_dom_r4.py / dom_r4_build.py: window walls, roof wreckage
COLBP = ENV + "Berlin/Dom/Pillars/BP_DomColumn_"         # gen_dom_pillars.py / dom_pillars_build.py: damageable columns
R4_KIT_FILE = os.path.join(os.path.dirname(__file__), "dom_r4_kit.json")
LIGHT_YAW = 58.0            # where the low evening light travels to (= EVENING sun yaw in dom_map_build): north-east
BEAM_EL = 33.0              # a shaft falls steeper than the real sun, or it would run 35 m across the floor
COLUMN_R = 232.0            # blocked radius of a great column (plinth corners at 227 cm; dom_pillars_kit.json)
COLUMN_EVERY = {"w_arcade_a": 4, "w_armarc_w0": 5, "w_armarc_w1": 5, "w_armarc_e0": 5, "w_armarc_e1": 5}
TERRACE_Z = 240.0
# Infantry terraces (south half, metres; the north half mirrors). rect = x0, x1, y0, y1. Each stands behind a low
# arcade (infill under 3 m): men on it fire over the infill onto the lane beyond. "notch": a stair cut into the edge
# in front of a gate of that arcade; "stairs": top x, top y, way down; "open": edges that end at a tall wall instead
# of a retaining wall (the ground outside that wall climbs to the terrace).
TERRACES = [
    {"id": "altarempore", "rect": (-185.0, -100.0, 155.5, 181.0), "notch": [("y0", -172.0), ("y0", -120.0)],
     "stairs": [(-185.0, 166.0, (-1.0, 0.0)), (-100.0, 166.0, (1.0, 0.0))], "open": ("y1",)},
    {"id": "triforium", "rect": (-51.0, -31.0, -98.0, -64.0), "notch": [],
     "stairs": [(-41.0, -98.0, (0.0, -1.0)), (-41.0, -64.0, (0.0, 1.0))], "open": ()},
    {"id": "westempore", "rect": (-250.0, -98.0, -304.5, -276.0), "notch": [],
     "stairs": [(-225.0, -276.0, (0.0, 1.0)), (-175.0, -276.0, (0.0, 1.0)), (-125.0, -276.0, (0.0, 1.0))],
     "open": ("y0",)},
    # ---- round 5 (owner 2026-12-09): "a few more rooms that also use the different heights, and some even have like
    # 2 levels"; "in some rooms add some crypts". The landscape is one height field, so two levels are two stacked
    # tiers (+2.4 m, then +4.8 m on top of it) and a crypt is a sunken, roofless room (-2.8 m), all with stairs.
    # "z" = floor height, "base" = the floor the stairs come from; a tier is listed after the one it stands on.
    {"id": "endchor_lo", "rect": (-302.0, -272.0, 100.0, 160.0), "notch": [],
     "stairs": [(-287.0, 100.0, (0.0, -1.0)), (-287.0, 160.0, (0.0, 1.0))], "open": ("x0",)},
    {"id": "endchor_hi", "rect": (-302.0, -286.0, 114.0, 146.0), "notch": [], "z": 480.0, "base": 240.0,
     "stairs": [(-294.0, 114.0, (0.0, -1.0)), (-294.0, 146.0, (0.0, 1.0))], "open": ("x0",)},
    {"id": "turm_lo", "rect": (-88.0, -46.0, -304.5, -278.0), "notch": [],
     "stairs": [(-76.0, -278.0, (0.0, 1.0)), (-56.0, -278.0, (0.0, 1.0))], "open": ("y0",)},
    {"id": "turm_hi", "rect": (-88.0, -66.0, -304.5, -288.0), "notch": [], "z": 480.0, "base": 240.0,
     "stairs": [(-66.0, -296.0, (1.0, 0.0))], "open": ("y0",)},
    {"id": "gruft_w", "rect": (-50.0, -32.0, -152.0, -126.0), "notch": [], "z": -280.0,
     "stairs": [(-41.0, -152.0, (0.0, 1.0)), (-41.0, -126.0, (0.0, -1.0))], "open": ()},
    {"id": "gruft_e", "rect": (-50.0, -32.0, 48.0, 72.0), "notch": [], "z": -280.0,
     "stairs": [(-41.0, 48.0, (0.0, 1.0)), (-41.0, 72.0, (0.0, -1.0))], "open": ()},
    {"id": "gruft_arm", "rect": (-296.0, -272.0, -224.0, -188.0), "notch": [], "z": -280.0,
     "stairs": [(-284.0, -224.0, (0.0, 1.0)), (-284.0, -188.0, (0.0, -1.0))], "open": ()},
]
# The arcade a terrace fires over is broken down to a parapet there (no piers, infill under 2 m): wall id stem ->
# axis the wall runs along, and the stretch (|x| or y, metres). Without this the 4 m piers hide the lane.
PARAPETS = {"w_armarc_e1": ("x", 98.0, 187.0), "w_arcade_a": ("y", -100.0, -62.0), "w_armarc_w0": ("x", 96.0, 252.0)}
# soft raised floors (south half, metres): rect, height in cm. A gentle swell every class could climb; the rooms
# themselves stay infantry rooms because of their gates.
SOFT_FLOORS = [((-126.0, -90.0, -116.0, -74.0), 120.0), ((-126.0, -90.0, -16.0, 26.0), 120.0)]     # two nave chapels
# (round 5: the arm end chapels and the tower stump became tiers and a crypt, see TERRACES)
CROSSING_DAIS = 85.0
# fallen roof (round 4): name -> length, width (cm) of the blocked footprint; None = decor a unit may walk through
ROOF = {"RoofVault_A": (760.0, 420.0), "RoofVault_B": (760.0, 420.0), "RoofTruss_A": (900.0, 300.0),
        "RoofTruss_B": (900.0, 300.0), "RoofSlab_A": (560.0, 380.0), "RoofSlab_B": (560.0, 380.0),
        "RoofRib_A": (600.0, 140.0), "RoofRib_B": (600.0, 140.0), "RoofBoss": None}
# where it lies (south half, metres): rect x0, x1, y0, y1; pieces; how many
ROOF_ROOMS = [
    ((-23.0, -8.0, -160.0, 70.0), ("RoofVault_A", "RoofVault_B", "RoofRib_A", "RoofRib_B", "RoofBoss"), 9),    # vessel
    ((-23.0, -6.0, -255.0, -178.0), ("RoofRib_A", "RoofBoss", "RoofRib_B", "RoofVault_A"), 4),      # west crossing
    ((-23.0, -6.0, 86.0, 146.0), ("RoofRib_B", "RoofBoss", "RoofRib_A"), 3),                        # east crossing
    ((-255.0, -40.0, -240.0, -203.0), ("RoofTruss_A", "RoofSlab_A", "RoofTruss_B", "RoofSlab_B"), 7),   # west transept
    ((-255.0, -40.0, 107.0, 149.0), ("RoofTruss_B", "RoofSlab_B", "RoofRib_A", "RoofSlab_A"), 7),       # east transept
    ((-245.0, -100.0, -274.0, -248.0), ("RoofTruss_A", "RoofSlab_B"), 3),                           # under the Westempore
    ((-296.0, -140.0, -160.0, 70.0), ("RoofSlab_A", "RoofTruss_B", "RoofSlab_B"), 4),               # blown into the court
    ((-296.0, -110.0, 190.0, 296.0), ("RoofSlab_B", "RoofTruss_A"), 3),                             # and the graveyard
]
TILE_LANES = ("langhaus", "langhaus_e", "crater_lane")      # the nave axis: surviving floor-tile strip
# ---- round 5 (owner 2026-12-09): altars with candles, crypt furniture, statues, room fog, scatter crows ----------------
R5 = ENV + "Berlin/Dom/R5/"                                 # gen_dom_r5.py / dom_r5_build.py
R5_KIT_FILE = os.path.join(os.path.dirname(__file__), "dom_r5_kit.json")
APSE_C = (0.0, 21000.0)                                     # centre of the apse (gen_domruine Y_APSE)
# the split choir tower (gen_dom_clocktower.py, owner pick C 2026-12-09): centre on the axis in the apse's east end,
# and the rectangle (x0, x1, y0, y1) inside its walls where dress instances give way
CLOCKTOWER_AT = (0.0, 30000.0)
CLOCKTOWER_KEEP_OUT = (-480.0, 480.0, 29500.0, 30470.0)
CLOCKTOWER_BP = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/ClockTower/BP_DOM_ClockTower"
INF_ONLY = ("hochaltar", "altar_cap_s", "altar_cap_n", "tower_cap_s", "tower_cap_n")
# resource fields that are not for every hull: the apse metal is for harvesters (light and medium hulls), no heavy tanks
NODE_WANT = {"apse_metal_s": "1110", "apse_metal_n": "1110"}
# ---- round 6 (owner 2026-12-09): "add around 16 pieces of debris and pieces of wall that can be used as cover, but that
# are also procedurally destructible, as well as crushable by medium vehicles, where light vehicles have to drive around
# them. Also make some very large pieces that are only crushable by heavy vehicles. ... place these artistically around
# those rooms so that there's a bit more cover in there as well for the infantry to use."
R6 = ENV + "Berlin/Dom/R6/"                                 # gen_dom_r6.py / dom_r6_build.py
R6_KIT_FILE = os.path.join(os.path.dirname(__file__), "dom_r6_kit.json")
R6_DOOR = 235.0             # a gap between two pieces of one group that men walk through (breach nav pads each end 40 cm)
R6_JOIN = 12.0              # two pieces that read as one broken wall
R6_CLEAR = 215.0            # a free-standing piece keeps this far from walls and props: men pass on both sides
# Broken partition walls: pieces in one line (names, and the gaps between them). A wall starts against a wall of its room
# and ends free, so a room keeps its width for men; its doorways are R6_DOOR wide. Tall walls only where they run
# north - south (a tall wall that runs west - east hides the ground behind it from the camera).
R6_WALLS = {
    "tall_a": ("Cover_Window_A", R6_JOIN, "Cover_Pier_A", R6_DOOR, "Cover_Stub_C"),
    "tall_b": ("Cover_Stub_A", R6_DOOR, "Cover_Tracery_A", R6_DOOR, "Cover_Corner_B"),
    "tall_c": ("Cover_Pier_A", R6_JOIN, "Cover_Stub_B", R6_DOOR, "Cover_Window_A"),
    "low_a": ("Cover_Stub_A", R6_DOOR, "Cover_Arch_A", R6_JOIN, "Cover_Stub_B"),
    "low_b": ("Cover_Stub_C", R6_DOOR, "Cover_Corner_A"),
    "low_c": ("Cover_Stub_B", R6_DOOR, "Cover_Stub_C", R6_JOIN, "Cover_Bank_A"),
    "low_s": ("Cover_Stub_A", R6_DOOR, "Cover_Stub_B"),
}
# Debris groups: the first piece is the anchor; the others stand at (across, along, turn) in its frame (a piece runs
# along its local Y). Pieces of one group either join or leave a doorway.
R6_GROUPS = {
    "column": (("Cover_Drums_B", 0, 0, 0), ("Cover_Drums_A", 25, 137 + 150 + 20, 7), ("Cover_Pinnacle_A", -535, 40, 68)),
    "corner": (("Cover_Corner_B", 0, 0, 0), ("Cover_Stub_B", -85, -(100 + 125 + R6_DOOR + 15), 0), ("Cover_Drums_A", 455, -120, 28)),
    "window": (("Cover_Window_A", 0, 0, 0), ("Cover_Blocks_A", 445, -30, 62)),
    "tracery": (("Cover_Tracery_A", 0, 0, 0), ("Cover_Slab_A", -440, 90, 78)),
    "bank": (("Cover_Bank_A", 0, 0, 0), ("Cover_Blocks_B", 40, 585, 22)),
    "pier": (("Cover_Pier_A", 0, 0, 0), ("Cover_Slab_A", 450, 30, 74)),
    "drums": (("Cover_Drums_A", 0, 0, 0), ("Cover_Pinnacle_A", 60, 585, -14)),
    "blocks": (("Cover_Blocks_A", 0, 0, 0), ("Cover_Blocks_B", 160, 150, 40)),
    "corner_low": (("Cover_Corner_A", 0, 0, 0), ("Cover_Blocks_A", 505, -60, 50)),
    "stub_a": (("Cover_Stub_A", 0, 0, 0),), "stub_b": (("Cover_Stub_B", 0, 0, 0),), "stub_c": (("Cover_Stub_C", 0, 0, 0),),
    "slab": (("Cover_Slab_A", 0, 0, 0),), "pinnacle": (("Cover_Pinnacle_A", 0, 0, 0),), "low_l": (("Cover_Corner_A", 0, 0, 0),),
    "lowarch": (("Cover_Arch_A", 0, 0, 0),), "lowbank": (("Cover_Bank_A", 0, 0, 0),), "lowblocks": (("Cover_Blocks_A", 0, 0, 0),),
    "lowdrums": (("Cover_Drums_A", 0, 0, 0),),
    "gable": (("Block_Gable_A", 0, 0, 0),), "tower": (("Block_Tower_A", 0, 0, 0),), "pierfall": (("Block_PierFall_A", 0, 0, 0),),
    "vault": (("Block_Vault_A", 0, 0, 0),),
}
R6_MIXED = ("column", "corner", "bank", "tracery", "drums", "window", "blocks", "pier", "corner_low")
R6_SMALL = ("drums", "corner_low", "blocks", "pier", "stub_a", "lowarch", "slab", "lowbank", "stub_c", "pinnacle")
R6_LOW = ("stub_c", "low_l", "lowdrums", "stub_a", "lowarch", "lowbank", "pinnacle", "slab", "stub_b", "lowblocks")
# Rooms of the south half (metres; the north half mirrors): label, x0, x1, y0, y1, the axis the room runs along, its
# partition walls (station along that axis, wall), debris groups wanted, their pool, vehicle ground, least distance
# between two groups (m). On vehicle ground light vehicles go round the pieces: they stand off the roads and well
# off the walls, and no partition walls are built there.
R6_ROOMS = (
    ("inner aisle, middle room", -53, -29, -38, 27, "y", ((-22, "tall_a"), (8, "low_a")), 2, R6_MIXED, False, 13),
    ("inner aisle, west room", -53, -29, -124, -104, "y", (), 1, R6_SMALL, False, 12),
    ("inner aisle, west end", -53, -29, -168, -154, "y", (), 1, R6_SMALL, False, 12),
    ("nave chapel 0", -127, -89, -168, -121, "y", ((-146, "tall_b"),), 1, R6_MIXED, False, 13),
    ("nave chapel 1", -127, -89, -119, -71, "y", ((-93, "low_b"),), 1, R6_MIXED, False, 13),
    ("nave chapel 3", -127, -89, -28, 22, "y", ((-4, "tall_c"),), 1, R6_MIXED, False, 13),
    ("nave chapel 4", -127, -89, 24, 77, "y", ((52, "low_a"),), 1, R6_MIXED, False, 13),
    ("west transept, east aisle", -257, -30, -197, -173, "x",
     ((-62, "low_a"), (-104, "low_b"), (-150, "low_c"), (-196, "low_b"), (-238, "low_a")), 4, R6_MIXED, False, 15),
    ("west transept, side aisle", -257, -37, -275, -246, "x", ((-70, "low_s"), (-150, "low_b"), (-232, "low_s")), 3, R6_LOW, False, 18),
    ("west gallery", -249, -99, -304, -278, "x", (), 3, R6_LOW, False, 30),
    ("west end chapel", -299, -263, -299, -173, "y", ((-281, "tall_a"), (-242, "low_a")), 2, R6_MIXED, False, 13),
    ("tower stump", -87, -37, -303, -265, "x", (), 3, R6_SMALL, False, 12),
    ("east transept, west aisle", -257, -30, 83, 101, "x", ((-68, "low_s"), (-128, "low_b"), (-188, "low_s"), (-240, "low_b")), 4,
     R6_SMALL, False, 15),
    ("east transept, altar aisle", -257, -30, 155, 179, "x", ((-58, "low_a"), (-222, "low_c")), 4, R6_MIXED, False, 15),
    ("east end chapel", -299, -263, 83, 177, "y", (), 4, R6_SMALL, False, 13),
    ("choir chapel", -89, -58, 183, 207, "y", (), 2, R6_SMALL, False, 11),
    ("raised choir", -27, -5, 153, 232, "y", (), 2, R6_LOW, False, 16),
    ("crypt west", -49, -33, -151, -127, "y", (), 1, R6_LOW, False, 8), ("crypt east", -49, -33, 49, 71, "y", (), 1, R6_LOW, False, 8),
    ("crypt arm", -295, -273, -223, -189, "y", (), 1, R6_LOW, False, 8),
    ("apse", -94, -4, 210, 304, "y", (), 4, R6_SMALL, True, 22),
    ("outer aisle", -83, -59, -167, 77, "y", (), 5, R6_MIXED, True, 26),
    ("vessel", -27, -5, -168, 78, "y", (), 4, R6_MIXED, True, 30),
    ("west transept road", -257, -37, -243, -200, "x", (), 3, R6_MIXED, True, 32),
    ("east transept road", -257, -37, 104, 152, "x", (), 3, R6_MIXED, True, 32),
    ("cloister court", -298, -132, -166, 76, "y", (), 7, R6_MIXED, True, 38),
    ("graveyard", -298, -100, 184, 304, "x", (), 4, R6_MIXED, True, 38),
)
# The very large pieces: group, x, y (m), yaw. Heavy ground only, beside the roads; where they stand upright they run
# north - south. Each takes the free spot nearest to its mark.
R6_BLOCKS = (("pierfall", -17, -135, 0), ("gable", -110, -236, 90), ("vault", -205, -211, 80), ("vault", -200, 141, 95),
             ("tower", -246, -104, 90), ("gable", -196, 18, 96), ("pierfall", -172, 238, 82), ("tower", -122, 216, 0))
# No tall piece here (south half, metres): the lanes the galleries fire onto, and the galleries themselves.
R6_NO_TALL = ((-30, -6, -106, -56), (-190, -95, 134, 182), (-255, -93, -306, -224))


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def sym(a):
    """Exact north / south mirror (x -> -x = rows reversed)."""
    return 0.5 * (a + a[::-1, :])


def fbm(seed, wavelength, octaves=3):
    rs = np.random.RandomState(seed)
    out = np.zeros(SHAPE)
    amp, tot = 1.0, 0.0
    for o in range(octaves):
        n = max(3, int(V / (wavelength / (2 ** o))) + 2)
        g = rs.rand(n, n)
        z = ndimage.zoom(g, (V / n, V / n), order=3)[:V, :V]
        if z.shape != SHAPE:
            z = np.pad(z, ((0, V - z.shape[0]), (0, V - z.shape[1])), mode="edge")
        out += amp * z
        tot += amp
        amp *= 0.5
    return sym(out / tot)


def poly_of(region):
    if "polygon" in region:
        return [tuple(p) for p in region["polygon"]]
    r = region["rect"]
    (cx, cy), (sx, sy) = r["at"], r["size"]
    return [(cx - sx / 2, cy - sy / 2), (cx - sx / 2, cy + sy / 2), (cx + sx / 2, cy + sy / 2), (cx + sx / 2, cy - sy / 2)]


def centroid(poly):
    return (sum(p[0] for p in poly) / len(poly), sum(p[1] for p in poly) / len(poly))


def mx(e):
    """North twin of a south entry: x -> -x, yaw -> 180 - yaw, roll flipped."""
    t = dict(e)
    t["x"] = -e["x"]
    t["yaw"] = round((180.0 - e["yaw"]) % 360.0, 2)
    if "roll" in e:
        t["roll"] = -e["roll"]
    if "label" in e:
        t["label"] = e["label"].replace("_S", "_N") if "_S" in e["label"] else e["label"] + "_N"
    return t


class Gen:
    def __init__(self):
        os.makedirs(OUT, exist_ok=True)
        self.spec = json.load(open(SPEC_FILE, encoding="utf-8"))
        self.regions = {r["id"]: r for r in self.spec["regions"]}
        self.feats = {f["id"]: f for f in self.spec["features"]}
        self.paths = {p["id"]: p for p in self.spec["paths"]}
        self.X = (SIZE / 2.0 - np.arange(V) * QUAD_CM)[:, None] * np.ones((1, V))
        self.Y = np.ones((V, 1)) * (-SIZE / 2.0 + np.arange(V) * QUAD_CM)[None, :]
        self.inside = (np.abs(self.X) <= HALF) & (np.abs(self.Y) <= HALF)
        self.inst, self.navboxes, self.actors, self.meshes, self.decals, self.lanes = [], [], [], [], [], []
        self.runs = []            # blocking wall runs: x0, y0, x1, y1, half thickness (cm)
        self.masses = []          # blocking polygons
        self.discs = []           # blocking props: x, y, r
        self.buttress_discs = []  # outside the church; the design's wall heights differ north / south, so do these
        self.claims = []          # dressing keep-outs: x, y, r
        self.issues = []
        self.stairs = []
        self.run_h = {}           # index in self.runs -> standing height (cm) of that run, for the light beams
        self.windows, self.terraces, self.columns = [], [], []
        self.lights, self.crows, self.mist, self.shafts = [], [], [], []
        self.r4 = json.load(open(R4_KIT_FILE)) if os.path.exists(R4_KIT_FILE) else {}
        self.church = self.mask(gen.PS(gen.church_outline_m()))

    # ---- helpers ------------------------------------------------------------------------------------------------
    def mask(self, poly):
        img = Image.new("L", (V, V), 0)
        ImageDraw.Draw(img).polygon([((y + SIZE / 2.0) / QUAD_CM, (SIZE / 2.0 - x) / QUAD_CM) for x, y in poly], fill=1)
        return np.asarray(img, dtype=bool)

    def rmask(self, *ids):
        m = np.zeros(SHAPE, dtype=bool)
        for rid in ids:
            m |= self.mask(poly_of(self.regions[rid]))
        return m

    def look_mask(self, *looks):
        m = np.zeros(SHAPE, dtype=bool)
        for r in self.spec["regions"]:
            if r.get("look") in looks:
                m |= self.mask(poly_of(r))
        return m

    def dist_line(self, pts):
        img = Image.new("L", (V, V), 0)
        ImageDraw.Draw(img).line([((y + SIZE / 2.0) / QUAD_CM, (SIZE / 2.0 - x) / QUAD_CM) for x, y in pts], fill=1, width=1)
        return ndimage.distance_transform_edt(np.asarray(img) == 0) * QUAD_CM

    def z(self, x, y):
        fr = (SIZE / 2.0 - x) / QUAD_CM
        fc = (y + SIZE / 2.0) / QUAD_CM
        r = int(min(max(math.floor(fr), 0), V - 2))
        c = int(min(max(math.floor(fc), 0), V - 2))
        tr, tc = fr - r, fc - c
        Z = self.Z
        return float(Z[r, c] * (1 - tr) * (1 - tc) + Z[r, c + 1] * (1 - tr) * tc + Z[r + 1, c] * tr * (1 - tc) +
                     Z[r + 1, c + 1] * tr * tc)

    def at(self, fid):
        return tuple(float(v) for v in self.feats[fid]["at"])

    def in_poly(self, x, y, poly):
        hit = False
        for (x0, y0), (x1, y1) in zip(poly, poly[1:] + poly[:1]):
            if (y0 > y) != (y1 > y) and x < x0 + (x1 - x0) * (y - y0) / (y1 - y0):
                hit = not hit
        return hit

    # ---- emitters -----------------------------------------------------------------------------------------------
    def add(self, mesh, x, y, yaw, sx=1.0, sy=1.0, sz=1.0, z=None, dz=0.0, pitch=0.0, roll=0.0, collision=True,
            mat=None):
        self.inst.append({"mesh": mesh, "x": round(float(x), 1), "y": round(float(y), 1),
                          "z": round(float(self.z(x, y) if z is None else z) + dz, 1), "yaw": round(float(yaw) % 360.0, 2),
                          "pitch": round(pitch, 2), "roll": round(roll, 2),
                          "s": [round(sx, 4), round(sy, 4), round(sz, 4)], "collision": collision, "mat": mat})

    def navbox(self, x0, y0, x1, y1, hy, z0=-250.0, z1=2600.0):
        ln = math.hypot(x1 - x0, y1 - y0)
        self.navboxes.append([round((x0 + x1) / 2, 1), round((y0 + y1) / 2, 1), round(ln / 2, 1), round(hy, 1),
                              round(math.degrees(math.atan2(y1 - y0, x1 - x0)), 3), z0, z1])

    def actor(self, label, folder, bp, x, y, yaw, scale=1.0, dz=0.0, z=None, extra=None):
        sc = list(scale) if isinstance(scale, (list, tuple)) else [scale, scale, scale]
        e = {"label": label, "folder": folder, "bp": bp, "x": round(float(x), 1), "y": round(float(y), 1),
             "z": round(float(self.z(x, y) if z is None else z) + dz, 1), "yaw": round(float(yaw) % 360.0, 2),
             "scale": [round(float(v), 3) for v in sc]}
        if extra:
            e.update(extra)
        self.actors.append(e)
        return e

    def decal(self, rng, mat, x, y, size, kind, yaw=None, sort=1, color=None, size2=None):
        e = {"mat": mat, "x": round(float(x), 1), "y": round(float(y), 1), "z": round(self.z(x, y), 1),
             "yaw": round(rng.uniform(0, 360) if yaw is None else yaw % 360.0, 1), "size": round(float(size), 1),
             "kind": kind, "sort": sort}
        if color:
            e["color"] = color
        if size2:
            e["size2"] = round(float(size2), 1)
        self.decals.append(e)

    @staticmethod
    def rub_color(rng):
        return [1.0, round(rng.uniform(0.62, 0.85), 3), 0.0 if rng.random() < 0.5 else 1.0, round(rng.uniform(0.8, 1.0), 3)]

    # ---- heights ------------------------------------------------------------------------------------------------
    def stair_frames(self):
        """Top point on the choir edge and the way down for each choir stair of the design."""
        choir = poly_of(self.regions["choir"])
        out = []
        for f in self.spec["features"]:
            if f["kind"] != "ramp":
                continue
            b = math.radians(f["bearing"])
            d = (math.cos(b), math.sin(b))                 # bearing: clockwise from north (+X)
            x, y = f["at"]
            inside0 = self.in_poly(x - d[0] * 700, y - d[1] * 700, choir)
            sgn = 1.0 if inside0 else -1.0                 # walk from the plateau side outward
            px, py = x - sgn * d[0] * 700, y - sgn * d[1] * 700
            top = None
            if not self.in_poly(px, py, choir):
                self.issues.append("stair %s: start point is not on the choir" % f["id"])
                continue
            for k in range(0, 1500, 5):
                qx, qy = px + sgn * d[0] * k, py + sgn * d[1] * k
                if not self.in_poly(qx, qy, choir):
                    top = (qx, qy)
                    break
            if top is None:
                self.issues.append("stair %s: no choir edge found" % f["id"])
                continue
            out.append({"id": f["id"], "top": top, "dir": (sgn * d[0], sgn * d[1]), "z": CHOIR_Z, "base": 0.0})
        return out

    @staticmethod
    def both(mask):
        """A south-half mask and its north twin."""
        return mask | mask[::-1, :]

    def terrace_polys(self):
        """Outline (cm), retained edges and stairs of every terrace, south and north."""
        out = []
        for t in TERRACES:
            x0, x1, y0, y1 = [v * 100.0 for v in t["rect"]]
            notches = {}
            for side, at in t["notch"]:
                notches.setdefault(side, []).append(at * 100.0)
            pts, stairs = [], [(sx * 100.0, sy * 100.0, d) for sx, sy, d in t["stairs"]]
            pts.append(((x0, y0), "y0"))
            for at in sorted(notches.get("y0", [])):
                pts += [((at - 165.0, y0), "notch"), ((at - 165.0, y0 + STAIR_RUN), "stair"),
                        ((at + 165.0, y0 + STAIR_RUN), "notch"), ((at + 165.0, y0), "y0")]
                stairs.append((at, y0 + STAIR_RUN, (0.0, -1.0)))
            pts += [((x1, y0), "x1"), ((x1, y1), "y1"), ((x0, y1), "x0")]
            for sgn in (1.0, -1.0):
                poly = [(p[0] * sgn, p[1]) for p, _ in pts]
                edges = [(poly[i], poly[(i + 1) % len(poly)], pts[i][1] not in t["open"]) for i in range(len(poly))]
                tz, tb = float(t.get("z", TERRACE_Z)), float(t.get("base", 0.0))
                lo, hi = min(tz, tb), max(tz, tb)
                edges = [e + (lo, hi) for e in edges]
                st = [{"id": "%s_%d_%s" % (t["id"], k, "s" if sgn > 0 else "n"), "top": (sx * sgn, sy),
                       "dir": (d[0] * sgn, d[1]), "z": hi, "base": lo, "pit": tz < tb} for k, (sx, sy, d) in enumerate(stairs)]
                out.append({"id": t["id"] + ("_s" if sgn > 0 else "_n"), "poly": poly, "edges": edges, "stairs": st,
                            "rect": (x0 * sgn, x1 * sgn, y0, y1), "open": t["open"], "z": tz, "base": tb})
        return out

    def rect_dist(self, x0, x1, y0, y1):
        """Distance (cm) of every landscape vertex to a rectangle; 0 inside."""
        x0, x1 = min(x0, x1), max(x0, x1)
        dx = np.maximum(np.maximum(x0 - self.X, self.X - x1), 0.0)
        dy = np.maximum(np.maximum(y0 - self.Y, self.Y - y1), 0.0)
        return np.hypot(dx, dy)

    def build_heights(self):
        relief = (fbm(11, 9000.0) - 0.5) * 36.0 + (fbm(12, 2200.0, 2) - 0.5) * 14.0
        Z = np.where(self.church, relief * 0.35, relief)
        # the courts: cleared and level
        for rid in ("start_yard_s", "start_yard_n"):
            m = ndimage.gaussian_filter(self.rmask(rid).astype(float), 6.0)
            Z = Z * (1.0 - m)
        # craters
        self.craters = []
        for r in self.spec["regions"]:
            if r.get("look") != "crater":
                continue
            poly = poly_of(r)
            cx, cy = centroid(poly)
            rad = sum(math.hypot(px - cx, py - cy) for px, py in poly) / len(poly)
            depth = min(170.0, rad * 0.2)
            d = np.hypot(self.X - cx, self.Y - cy)
            Z = Z - depth * 0.5 * (np.cos(np.pi * np.clip(d / rad, 0.0, 1.0)) + 1.0)
            Z = Z + 22.0 * np.exp(-((d - rad * 1.08) / (rad * 0.16)) ** 2)
            self.craters.append((cx, cy, rad, r["id"]))
        # trenches in the courts: shallow, every class crosses them
        self.trench_d = np.full(SHAPE, 1e9)
        for p in self.spec["paths"]:
            if p["kind"] == "trench":
                self.trench_d = np.minimum(self.trench_d, self.dist_line(p["points"]))
        Z = Z - 85.0 * (1.0 - smoothstep(60.0, 260.0, self.trench_d))
        # ---- round 4: the floor is no longer one level ----
        lane_d = np.full(SHAPE, 1e9)
        for p in self.spec["paths"]:
            if p["kind"] in ("road", "track"):
                lane_d = np.minimum(lane_d, self.dist_line(p["points"]) - float(p["width"]) / 2.0)
        node_d = np.full(SHAPE, 1e9)
        for f in self.spec["features"]:
            if f["kind"] in ("resource", "capture", "player_start"):
                node_d = np.minimum(node_d, np.hypot(self.X - f["at"][0], self.Y - f["at"][1]))
        # both crossings stand on a low dais every class drives over
        for rid in ("vierung_w", "vierung_e"):
            xs, ys = zip(*poly_of(self.regions[rid]))
            d = self.rect_dist(min(xs) + 500.0, max(xs) - 500.0, min(ys) + 900.0, max(ys) - 900.0)
            Z = Z + CROSSING_DAIS * (1.0 - smoothstep(0.0, 700.0, d))
        # raised chapel floors and the tower stump: a swell inside the room, flat again at its gates
        for (x0, x1, y0, y1), h in SOFT_FLOORS:
            for sgn in (1.0, -1.0):
                d = self.rect_dist(x0 * 100.0 * sgn + 350.0 * sgn, x1 * 100.0 * sgn - 350.0 * sgn, y0 * 100.0 + 350.0,
                                   y1 * 100.0 - 350.0)
                Z = Z + h * (1.0 - smoothstep(0.0, 420.0, d))
        # the graveyards climb towards the east edge
        fried = self.both(self.rmask("friedhof_s")) & ~self.church
        Z = Z + 260.0 * ndimage.gaussian_filter(fried.astype(float), 9.0) * smoothstep(19000.0, 29500.0, self.Y)
        # every fallen vault lies in its own scree apron (off the lanes and the nodes)
        for r in self.spec["regions"]:
            if r["kind"] == "rock" and r.get("look") == "vault":
                xs, ys = zip(*poly_of(r))
                d = self.rect_dist(min(xs), max(xs), min(ys), max(ys))
                Z = Z + 115.0 * np.exp(-(d / 430.0) ** 2) * smoothstep(120.0, 650.0, lane_d) * smoothstep(800.0, 1500.0, node_d)
        # the raised choir, the infantry terraces and their stairs
        choir = self.rmask("choir")
        Z = np.where(choir, CHOIR_Z + relief * 0.1, Z)
        self.stairs = self.stair_frames()
        self.terraces = self.terrace_polys()
        for t in self.terraces:
            x0, x1, y0, y1 = t["rect"]
            for side in t["open"]:                          # outside the wall the ground climbs to the terrace
                if side == "x0":                            # the arm's end wall (round 5)
                    out_side = (self.X < x0) if x0 < 0.0 else (self.X > x0)
                    d = self.rect_dist(x0, x0, y0, y1)
                else:
                    edge = y1 if side == "y1" else y0
                    out_side = (self.Y > edge) if side == "y1" else (self.Y < edge)
                    d = self.rect_dist(x0, x1, edge, edge)
                Z = np.where(out_side, np.maximum(Z, t["z"] * (1.0 - smoothstep(0.0, 1700.0, d))), Z)
            Z = np.where(self.mask(t["poly"]), t["z"] + relief * 0.1, Z)
            self.stairs += t["stairs"]
        for s in self.stairs:
            (tx, ty), (dx, dy) = s["top"], s["dir"]
            k = (s["z"] - s["base"]) / CHOIR_Z
            along = (self.X - tx) * dx + (self.Y - ty) * dy
            across = np.abs(-(self.X - tx) * dy + (self.Y - ty) * dx)
            # a crypt stair starts one quad before the rim, or the rim's own quad stays a ditch at the crypt floor
            m = (along >= (-QUAD_CM * 1.2 if s.get("pit") else 0.0)) & (along <= STAIR_RUN + 60.0) & (across <= STAIR_HALF)
            Z = np.where(m, np.maximum(s["z"] - 60.0 * k - 0.385 * k * np.maximum(along, 0.0), s["base"] - 10.0), Z)   # 60 cm under the treads
        # camera margin: the ground climbs a little into broken ruin land
        out = np.maximum(np.abs(self.X), np.abs(self.Y)) - HALF
        Z = Z + smoothstep(300.0, 6000.0, out) * (220.0 + 160.0 * (fbm(13, 5000.0) - 0.5))
        self.choir = choir
        self.Z = sym(Z)

    # ---- the church walls ---------------------------------------------------------------------------------------
    def gate_table(self):
        gates = []
        for f in self.spec["features"]:
            if f["kind"] != "gate":
                continue
            w = float(f["width"])
            clear = INF_CLEAR if w <= 500 else (MED_CLEAR if w <= 800 else w)
            if f.get("clear"):                              # the design names the built clear width itself
                clear = float(f["clear"])
            if f.get("collapse"):                           # a collapsed portal: the wall keeps its wide opening,
                clear = float(f["collapse"])                # build_collapses() fills it down to an infantry slot
            gates.append((f["id"], f["at"][0], f["at"][1], clear / 2.0, w))
        return gates

    def cut_segment(self, p, q, gates, used):
        """Solid intervals (s0, s1) of the segment p -> q after its openings are cut out; also the cut list."""
        ln = math.hypot(q[0] - p[0], q[1] - p[1])
        ux, uy = (q[0] - p[0]) / ln, (q[1] - p[1]) / ln
        cuts = []
        for gid, gx, gy, half, w in gates:
            s = (gx - p[0]) * ux + (gy - p[1]) * uy
            d = abs(-(gx - p[0]) * uy + (gy - p[1]) * ux)
            if d > 150.0 or s < -half + 1.0 or s > ln + half - 1.0:
                continue
            cuts.append((max(0.0, s - half), min(ln, s + half), w))
            used.add(gid)
        cuts.sort()
        solid, s0 = [], 0.0
        for a, b, _ in cuts:
            if a - s0 > 40.0:
                solid.append((s0, a))
            s0 = max(s0, b)
        if ln - s0 > 40.0:
            solid.append((s0, ln))
        return ln, (ux, uy), solid, cuts

    def tier(self, h):
        return "H03" if h <= 4 else "H06" if h <= 6 else "H09" if h <= 10 else "H14" if h <= 14 else "H16" if h <= 16 else "H24"

    def parapet(self, wid, x, y):
        spec = PARAPETS.get(wid.rsplit("_", 1)[0])
        if not spec:
            return False
        v = abs(x) / 100.0 if spec[0] == "x" else y / 100.0
        return spec[1] <= v <= spec[2]

    def modules(self, rng, p, u, s0, s1, style, h, flank_gap, windows=False, wid=""):
        """Lay kit modules on the run s0..s1 of a wall line (start p, unit direction u). windows: every third
        module of a tall wall is a stained-glass window bay (round 4)."""
        ln = s1 - s0
        n = max(1, int(round(ln / MOD)))
        step = ln / n
        yaw = math.degrees(math.atan2(u[1], u[0]))
        for k in range(n):
            a = s0 + k * step
            sx = step / MOD
            edge = (k == 0 and flank_gap[0]) or (k == n - 1 and flank_gap[1])
            sy = sz = 1.0
            if windows and n > 2 and 0 < k < n - 1 and k % 4 == 1 and not edge:
                big = h >= 20
                name = rng.choice(("Window_H24_A", "Window_H24_B") if big else ("Window_H16_A", "Window_H16_B", "Window_H16_C"))
                sy = 1.45 if style == "tower" else 1.0
                sz = h / (24.0 if big else 16.0)
                x, y = p[0] + u[0] * a, p[1] + u[1] * a
                self.add(R4 + name, x, y, yaw, sx, sy, sz)
                self.windows.append({"name": name, "x": x, "y": y, "u": u, "sx": sx, "sz": sz, "idx": len(self.inst) - 1})
                continue
            if style == "rubble":
                name = rng.choice(("Bank_A", "Bank_B"))
                sz = rng.uniform(0.9, 1.15)
            elif style == "arcade":
                name = rng.choice(("Infill_A", "Infill_B"))
                sz = rng.uniform(0.9, 1.2)
                if self.parapet(wid, p[0] + u[0] * (a + step / 2), p[1] + u[1] * (a + step / 2)):
                    sz = rng.uniform(0.68, 0.78)
            elif style == "tower" and h >= 20:
                name = rng.choice(("Tower_H26_A", "Tower_H26_B", "Tower_H26_A"))
                if edge and n > 2:
                    name, sy = "Wall_H16_B", 1.4
                sz = h / 25.0
            else:
                t = TIERS.index(self.tier(h))
                if n > 2 and (edge or rng.random() < 0.14):
                    t = max(0, t - 1)                       # broken down beside a breach, and at random
                tier = TIERS[t]
                solid = style in ("divider", "tower") or sx < 0.72 or (style == "screen")
                name = rng.choice(SOLID[tier] if (solid and rng.random() < 0.75) else PIECES[tier])
                if style == "screen" and rng.random() < 0.3:
                    name = "Wall_H04_W"
                sy = 0.6 if style == "screen" else (1.45 if style == "tower" else 1.0)
                sz = rng.uniform(0.94, 1.06)
            x, y = p[0] + u[0] * a, p[1] + u[1] * a
            if rng.random() < 0.5:                          # turned end for end: the ragged top slopes the other way
                self.add(DOM + name, x + u[0] * step, y + u[1] * step, yaw + 180.0, sx, sy, sz)
            else:
                self.add(DOM + name, x, y, yaw, sx, sy, sz)

    def walls(self):
        gates = self.gate_table()
        used = set()
        piers = {}
        thick = {"rubble": 150.0, "arcade": 125.0, "screen": 50.0, "tower": 100.0}
        rdec = random.Random("walldecals")
        for w in self.spec["paths"]:
            if w["kind"] != "wall":
                continue
            style, h = w["style"], w["height_m"]
            rng = random.Random("wall:" + w["id"].rsplit("_", 1)[0])
            pts = w["points"]
            for p, q in zip(pts, pts[1:]):
                ln, u, solid, cuts = self.cut_segment(p, q, gates, used)
                tall = style in ("outer", "tower") and h >= 14 and abs(u[0]) > 0.95      # runs north-south: may stand tall
                for s0, s1 in solid:
                    flank = (any(abs(c[1] - s0) < 1.0 for c in cuts), any(abs(c[0] - s1) < 1.0 for c in cuts))
                    self.modules(rng, p, u, s0, s1, style, h, flank, windows=tall, wid=w["id"])
                    self.run_h[len(self.runs)] = h * 100.0
                    a = (p[0] + u[0] * s0, p[1] + u[1] * s0)
                    b = (p[0] + u[0] * s1, p[1] + u[1] * s1)
                    hy = thick.get(style, 75.0)
                    self.runs.append((a[0], a[1], b[0], b[1], hy))
                    self.navbox(a[0], a[1], b[0], b[1], hy + 10.0)
                    # rubble spill at the wall foot (decals only), every ~9 m, alternating sides
                    k = 0
                    s = s0 + 300.0
                    while s < s1 - 200.0:
                        side = 1.0 if k % 2 else -1.0
                        off = hy + rdec.uniform(120.0, 260.0)
                        self.decal(rdec, RUB + RUBN[rdec.choice((0, 1, 2, 3, 14, 15))], p[0] + u[0] * s - u[1] * side * off,
                                   p[1] + u[1] * s + u[0] * side * off, rdec.uniform(420.0, 760.0), "wallfoot", sort=3,
                                   color=self.rub_color(rdec))
                        s += rdec.uniform(700.0, 1100.0)
                        k += 1
                if style == "arcade":
                    self.arcade(rng, p, u, ln, cuts, h, piers, w["id"])
                if style in ("outer", "tower") and h >= 14:
                    self.buttresses(p, u, ln, cuts, h, thick.get(style, 75.0))
        missing = [g[0] for g in gates if g[0] not in used]
        if missing:
            self.issues.append("openings on no wall: %s" % missing)
        self.pier_count = len(piers)

    def column(self, x, y, variant, scale=(1.0, 1.0, 1.0), yaw=0.0, wide=False):
        """A great roof column (damageable actor, never destroyed) and what it blocks."""
        # C has fallen stones at its foot; a nave bay holds a different variant in each half, so it blocks alike
        r = (285.0 if (variant == "C" or wide) else COLUMN_R) * max(scale[0], scale[1])
        self.actor("Column_%03d" % len(self.columns), "Church/Columns", COLBP + variant, x, y, yaw, scale=scale)
        self.columns.append((x, y, variant))
        self.discs.append((x, y, r))
        self.navbox(x - r, y, x + r, y, r, z1=2600.0)
        self.claims.append((x, y, r + 120.0))

    def arcade(self, rng, p, u, ln, cuts, h, piers, wid=""):
        every = COLUMN_EVERY.get(wid.rsplit("_", 1)[0], 0)
        north_south = abs(u[0]) > 0.9
        n = max(1, int(round(ln / MOD)))
        step = ln / n
        name = "Pier_H04" if h <= 4 else "Pier_H06" if h <= 6 else "Pier_H08"
        yaw = math.degrees(math.atan2(u[1], u[0]))
        kept = []
        for k in range(n + 1):
            s = k * step
            if any(a - 135.0 < s < b + 135.0 for a, b, _ in cuts):
                kept.append(False)
                continue
            x, y = p[0] + u[0] * s, p[1] + u[1] * s
            key = (round(x / 100.0), round(y / 100.0))
            kept.append(True)
            if key in piers:
                continue
            is_column = every and 0 < k < n and k % every == every // 2 and \
                not any(a - 400.0 < s < b + 400.0 for a, b, _ in cuts)
            if not is_column and self.parapet(wid, x, y):
                kept[-1] = False                            # a parapet stretch: the piers are down
                continue
            if every and 0 < k < n and k % every == every // 2 and \
                    not any(a - 400.0 < s < b + 400.0 for a, b, _ in cuts):
                # round 4: here the roof stood on a great column. A row that runs north-south hides only itself
                # from the game camera and stands tall; along the nave the south row is broken lower than the north.
                j = k // every
                if north_south:
                    variant = "ABAC"[j % 4]
                else:
                    variant = "BC"[j % 2] if x < 0 else "AB"[j % 2]
                piers[key] = "Column"
                self.column(x, y, variant, yaw=rng.choice((0.0, 90.0, 180.0, 270.0)), wide=not north_south)
                continue
            nm = name
            if nm != "Pier_H04" and rng.random() < 0.25:
                nm = "Pier_H04" if nm == "Pier_H06" else "Pier_H06"
            piers[key] = nm
            self.add(DOM + nm, x, y, yaw + rng.choice((0.0, 90.0, 180.0, 270.0)), 1.0, 1.0, rng.uniform(0.92, 1.1))
            self.discs.append((x, y, 115.0))
            self.navbox(x - u[0] * 110.0, y - u[1] * 110.0, x + u[0] * 110.0, y + u[1] * 110.0, 110.0)
        if h < 5:
            return

        def carries(k):
            x, y = p[0] + u[0] * k * step, p[1] + u[1] * k * step
            return piers.get((round(x / 100.0), round(y / 100.0)), "Pier_H04") != "Pier_H04"

        for k in range(n):
            if not (kept[k] and kept[k + 1] and carries(k) and carries(k + 1)):
                continue
            a, b = k * step, (k + 1) * step
            if any(c[0] < b and c[1] > a for c in cuts):
                continue
            roll = rng.random()
            nm = "Arch_A" if (roll < 0.3 and h >= 7) else ("Arch_B" if roll < 0.55 else None)
            if nm:
                flip = rng.random() < 0.5
                x, y = p[0] + u[0] * (b if flip else a), p[1] + u[1] * (b if flip else a)
                self.add(DOM + nm, x, y, yaw + (180.0 if flip else 0.0), step / MOD, 1.0, 1.0, collision=False)

    def buttresses(self, p, u, ln, cuts, h, hy):
        nx, ny = -u[1], u[0]
        mid = (p[0] + u[0] * ln / 2, p[1] + u[1] * ln / 2)
        side_a = gen.inside_church((mid[0] + nx * 400.0, mid[1] + ny * 400.0))
        side_b = gen.inside_church((mid[0] - nx * 400.0, mid[1] - ny * 400.0))
        if side_a == side_b:
            return                                          # a wall inside the church: no buttresses
        if side_a:
            nx, ny = -nx, -ny                               # buttresses stand on the outside
        n = max(1, int(round(ln / (2 * MOD))))
        step = ln / n
        name = "Buttress_H10" if h <= 14 else "Buttress_H16"
        for k in range(n + 1):
            s = k * step
            if any(a - 220.0 < s < b + 220.0 for a, b, _ in cuts):
                continue
            x, y = p[0] + u[0] * s + nx * hy * 0.8, p[1] + u[1] * s + ny * hy * 0.8
            if abs(x) > HALF + 250.0 or abs(y) > HALF + 250.0:
                continue
            self.add(DOM + name, x, y, math.degrees(math.atan2(-nx, ny)), 1.0, 1.0, min(1.5, h / (10.0 if h <= 14 else 16.0)))
            self.buttress_discs.append((x + nx * 85.0, y + ny * 85.0, 95.0))
            self.navbox(x, y, x + nx * 175.0, y + ny * 175.0, 70.0)

    # ---- masses -------------------------------------------------------------------------------------------------
    def box_room(self, rng, x0, x1, y0, y1, tall, low, label):
        """A small walled ruin (Kapitelsaal, Dormitorium, mausoleum): solid to every unit."""
        for (a, b, h) in (((x0, y0), (x1, y0), tall), ((x0, y1), (x1, y1), tall), ((x0, y0), (x0, y1), low),
                          ((x1, y0), (x1, y1), low)):
            ln = math.hypot(b[0] - a[0], b[1] - a[1])
            u = ((b[0] - a[0]) / ln, (b[1] - a[1]) / ln)
            self.modules(rng, a, u, 0.0, ln, "outer", h, (False, False))
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        self.add(DOM + rng.choice(("VaultHeap_A", "VaultHeap_B")), cx, cy, rng.choice((0.0, 90.0, 180.0, 270.0)),
                 (x1 - x0) / 1500.0, (y1 - y0) / 1300.0, 0.9, dz=-20.0)
        self.masses.append([(x0 - 70, y0 - 70), (x0 - 70, y1 + 70), (x1 + 70, y1 + 70), (x1 + 70, y0 - 70)])
        self.navbox(x0 - 80, cy, x1 + 80, cy, (y1 - y0) / 2 + 80)

    def build_collapses(self):
        """Collapsed portals (round 3): the fallen arch fills the opening as two rubble masses with one infantry slot
        (INF_CLEAR) between them. The masses carry the nav boxes; the destructible heaps are never used as blockers."""
        self.collapse_ids = []
        for f in self.spec["features"]:
            if f["kind"] != "gate" or not f.get("collapse") or not f["id"].endswith("_s"):
                continue
            stem = f["id"][:-2]
            self.collapse_ids += [stem + "_s", stem + "_n"]
            gx, gy = (float(v) for v in f["at"])
            b = math.radians(f["bearing"])
            d = (math.cos(b), math.sin(b))                  # travel through the opening
            u = (-d[1], d[0])                               # along the wall
            half, slot, depth = float(f["collapse"]) / 2.0, INF_CLEAR / 2.0, 520.0
            rng = random.Random("collapse:" + stem)
            yaw = math.degrees(math.atan2(d[1], d[0]))
            for side in (-1.0, 1.0):
                a0, a1 = slot, half + 90.0                  # from the slot to just inside the standing wall
                mid, ln = (a0 + a1) / 2.0, a1 - a0
                cx, cy = gx + u[0] * side * mid, gy + u[1] * side * mid
                hz = rng.uniform(1.15, 1.4)
                piece = "VaultHeap_A" if side < 0 else "VaultHeap_B"
                # decoration (mesh, along wall, along travel, yaw, scale, dz, roll): the fallen arch as two springers
                # leaning into the heap, rubble banks spilling out of both faces, bell-tower debris on one flank
                extras = [
                    ("Arch_A", side * (half - 60.0), -230.0, yaw + 90.0 * side, 1.0, -470.0, 38.0 * side),
                    ("Arch_B", side * (slot + 330.0), 260.0, yaw + 90.0 * side + 8.0, 1.0, -455.0, -52.0 * side),
                    ("Bank_A" if side < 0 else "Bank_B", side * (slot + 190.0), -depth - 120.0, yaw + 90.0 + 18.0 * side,
                     0.9, -20.0, 0.0),
                    ("Bank_B" if side < 0 else "Bank_A", side * (slot + 200.0), depth + 120.0, yaw + 90.0 - 14.0 * side,
                     0.85, -25.0, 0.0),
                ]
                if side > 0:
                    extras.append(("Bell", side * (half + 330.0), -depth - 420.0, yaw + 140.0, 0.9, -10.0, 0.0))
                for sgn in (1.0, -1.0):                     # the south copy and its north twin
                    self.add(DOM + piece, cx * sgn, cy, yaw if sgn > 0 else 180.0 - yaw, 2.0 * depth / 1010.0,
                             ln / 830.0, hz, dz=-15.0)
                    for mesh, al, tr, eyaw, sc, dz, roll in extras:
                        ex, ey = gx + u[0] * al + d[0] * tr, gy + u[1] * al + d[1] * tr
                        self.add(DOM + mesh, ex * sgn, ey, eyaw if sgn > 0 else 180.0 - eyaw, sc, sc, sc, dz=dz,
                                 roll=roll * sgn, collision=False)
                    lo = (gx + u[0] * side * a0, gy + u[1] * side * a0)
                    hi = (gx + u[0] * side * a1, gy + u[1] * side * a1)
                    poly = [(lo[0] - d[0] * depth, lo[1] - d[1] * depth), (lo[0] + d[0] * depth, lo[1] + d[1] * depth),
                            (hi[0] + d[0] * depth, hi[1] + d[1] * depth), (hi[0] - d[0] * depth, hi[1] - d[1] * depth)]
                    self.masses.append([(px * sgn, py) for px, py in poly])
                    # nav box: long axis = the travel direction, half width = half the mass along the wall
                    self.navbox((cx - d[0] * depth) * sgn, cy - d[1] * depth, (cx + d[0] * depth) * sgn,
                                cy + d[1] * depth, ln / 2.0)
                    self.claims.append((cx * sgn, cy, max(depth, ln) + 150.0))
            # loose rubble over and round the heap (no collision), and spill decals on both faces
            for k in range(46):
                al, tr = rng.uniform(-half - 250.0, half + 250.0), rng.gauss(0.0, depth * 0.9)
                sc, yw, mesh = rng.uniform(1.2, 2.6), rng.uniform(0, 360), rng.choice(CHUNKS)
                if abs(al) < slot + 25.0:
                    continue                                # the slot floor stays clean
                for sgn in (1.0, -1.0):
                    self.add(mesh, (gx + u[0] * al + d[0] * tr) * sgn, gy + u[1] * al + d[1] * tr,
                             yw if sgn > 0 else 180.0 - yw, sc, sc, sc, dz=-6.0, collision=False)
            for k in range(6):
                al, tr = rng.uniform(-half, half), rng.choice((-1.0, 1.0)) * rng.uniform(depth, depth + 380.0)
                mat, size, yw = RUB + RUBN[rng.choice((0, 1, 3, 14))], rng.uniform(620.0, 980.0), rng.uniform(0, 360)
                col = self.rub_color(rng)
                for sgn in (1.0, -1.0):
                    self.decal(rng, mat, (gx + u[0] * al + d[0] * tr) * sgn, gy + u[1] * al + d[1] * tr, size,
                               "collapse", yaw=yw if sgn > 0 else 180.0 - yw, sort=4, color=col)

    def breach_dressing(self):
        """Every infantry breach to the outside (court, graveyard) reads as a rubble chokepoint: spill decals and
        loose chunks beside the 2.2 m gap. Decoration only: nothing here has collision or touches the navmesh."""
        n = 0
        for f in self.spec["features"]:
            if f["kind"] != "gate" or not f["id"].endswith("_s") or f.get("collapse"):
                continue
            if not f["id"].startswith(("br_court_", "br_end_", "br_fried", "br_chap_")):
                continue
            gx, gy = (float(v) for v in f["at"])
            b = math.radians(f["bearing"])
            d = (math.cos(b), math.sin(b))
            u = (-d[1], d[0])
            rng = random.Random("breach:" + f["id"][:-2])
            for k in range(14):
                al = rng.choice((-1.0, 1.0)) * rng.uniform(INF_CLEAR / 2.0 + 40.0, 420.0)
                tr = rng.gauss(0.0, 230.0)
                sc, yw, mesh = rng.uniform(1.0, 2.2), rng.uniform(0, 360), rng.choice(CHUNKS)
                for sgn in (1.0, -1.0):
                    self.add(mesh, (gx + u[0] * al + d[0] * tr) * sgn, gy + u[1] * al + d[1] * tr,
                             yw if sgn > 0 else 180.0 - yw, sc, sc, sc, dz=-6.0, collision=False)
            for side in (-1.0, 1.0):
                mat, size, yw = RUB + RUBN[rng.choice((0, 1, 3))], rng.uniform(520.0, 760.0), rng.uniform(0, 360)
                col = self.rub_color(rng)
                tr = side * rng.uniform(180.0, 320.0)
                for sgn in (1.0, -1.0):
                    self.decal(rng, mat, (gx + d[0] * tr) * sgn, gy + d[1] * tr, size, "collapse",
                               yaw=yw if sgn > 0 else 180.0 - yw, sort=4, color=col)
            n += 2
        self.breach_count = n

    # ---- round 3: bone and ritual dressing ----------------------------------------------------------------------
    def solid_near(self, x, y, r):
        """True when a wall run, a mass or a blocking prop lies within r of the point."""
        for x0, y0, x1, y1, hy in self.runs:
            ln2 = (x1 - x0) ** 2 + (y1 - y0) ** 2
            t = max(0.0, min(1.0, ((x - x0) * (x1 - x0) + (y - y0) * (y1 - y0)) / ln2)) if ln2 else 0.0
            if math.hypot(x - x0 - t * (x1 - x0), y - y0 - t * (y1 - y0)) < r + hy:
                return True
        for poly in self.masses:
            xs, ys = [p[0] for p in poly], [p[1] for p in poly]
            if min(xs) - r < x < max(xs) + r and min(ys) - r < y < max(ys) + r:
                return True
        return any((x - cx) ** 2 + (y - cy) ** 2 < (r + cr) ** 2 for cx, cy, cr in self.discs)

    def rit(self, name, x, y, yaw, s=1.0, dz=0.0, z=None, pitch=0.0, roll=0.0, light=None):
        """A ritual prop of the south half and its north twin. No collision, no navmesh. light = kind of the local
        light dom_scare.py puts there (candle / halo / brazier)."""
        for sgn in (1.0, -1.0):
            if sgn < 0 and abs(x) < 1.0:
                continue                                    # on the axis: its own twin
            self.add(RIT + name, x * sgn, y, yaw if sgn > 0 else 180.0 - yaw, s, s, s, z=z, dz=dz, pitch=pitch,
                     roll=roll * sgn, collision=False)
            if light:
                zz = self.inst[-1]["z"]
                self.lights.append({"kind": light, "x": round(x * sgn, 1), "y": round(y, 1), "z": round(zz, 1)})

    def ritual(self):
        m = 100.0
        rng = random.Random("ritual")
        gate_keep = [(g[1], g[2], g[3] + 160.0) for g in self.gate_table()]

        def off_gate(x, y, r=0.0):
            return all((x - gx) ** 2 + (y - gy) ** 2 > (r + gr) ** 2 for gx, gy, gr in gate_keep)

        def roost(x, y, n, r):
            """A ground roost: n crows in a loose group. They scatter at runtime (dom_scare BP_DOM_CrowRoost)."""
            for sgn in (1.0, -1.0):
                self.crows.append({"x": round(x * sgn, 1), "y": round(y, 1), "z": round(self.z(x * sgn, y), 1), "n": n,
                                   "r": r, "seed": int(abs(x) * 7 + abs(y) * 3) % 9973, "flip": sgn < 0})

        # candles (or a crow) on every tomb lid
        tombs = [e for e in self.inst if e["mesh"].endswith("SM_Dom_Tomb") and e["x"] < -1.0]
        tombs = [e for e in tombs if not any(self.in_poly(e["x"], e["y"], poly) for poly in self.masses)]   # not under a heap
        for k, e in enumerate(tombs):
            top = e["z"] + 162.0 * e["s"][2] - 2.0
            if k % 3 == 2:
                self.rit("CrowPerched", e["x"], e["y"], rng.uniform(0, 360), 1.0, z=top)
            else:
                self.rit("Candles_B", e["x"], e["y"], e["yaw"] + 90.0, 1.0, z=top, light="candle")

        # a candle halo round every capture point
        ring = {"supply_point": (1750.0, 7), "hochaltar": (700.0, 5), "gunpit": (1150.0, 6), "altar_cap": (850.0, 5),
                "tower_cap": (700.0, 5)}
        for f in self.spec["features"]:
            if f["kind"] != "capture" or f["id"].endswith("_n"):
                continue
            stem = f["id"][:-2] if f["id"].endswith("_s") else f["id"]
            rad, n = ring[stem]
            fx, fy = f["at"]
            axis = abs(fx) < 1.0
            placed = 0
            for k in range(n):
                a = math.radians(360.0 * k / n + (0.0 if axis else 25.0) + (180.0 / n if axis else 0.0))
                x, y = fx + rad * math.cos(a), fy + rad * math.sin(a)
                if axis and x > -20.0:
                    continue                                # the axis points: the south half is placed, its twin follows
                if self.solid_near(x, y, 60.0) or not self.road_clear(x, y, -150.0) or not off_gate(x, y, 60.0):
                    continue
                self.rit("Candles_A", x, y, rng.uniform(0, 360), rng.uniform(1.1, 1.4))
                placed += 1
            for sgn in ((1.0,) if axis else (1.0, -1.0)):
                self.lights.append({"kind": "halo", "x": fx * sgn, "y": fy, "z": round(self.z(fx * sgn, fy), 1),
                                    "r": rad})

        # braziers: the four crossing piers, both flanks of every transept portal, the collapsed centre portal
        spots = []
        for rid in ("pier_w_s", "pier_e_s"):
            cx, cy = centroid(poly_of(self.regions[rid]))
            spots.append((cx + 640.0, cy + (640.0 if "pier_w" in rid else -640.0)))
        for gid, court in (("portal_w_s", 1.0), ("portal_e_s", -1.0)):
            gx, gy = self.at(gid)
            for side in (-1.0, 1.0):
                spots.append((gx + side * 900.0, gy + court * 420.0))
        gx, gy = self.at("portal_c_s")
        for side in (-1.0, 1.0):
            spots.append((gx - 900.0, gy + side * 520.0))    # court side of the collapse, flanking the slot
        for x, y in spots:
            self.rit("Brazier", x, y, rng.uniform(0, 360), 1.25, light="brazier")

        # bones: round the bomb crater that opened the crypt, in the graveyard craters, stacked in the choir chapels
        cx, cy = 0.0, 2000.0
        for k in range(9):
            a = math.radians(200.0 + 16.0 * k + rng.uniform(-5, 5))      # the south rim; the twin gives the north rim
            r = rng.uniform(520.0, 760.0)
            x, y = cx + r * math.cos(a), cy + r * math.sin(a)
            if x > -60.0 or not self.road_clear(x, y, 40.0):
                continue
            self.rit("BonePile_A" if k % 3 == 0 else "BonePile_B", x, y, rng.uniform(0, 360), rng.uniform(0.9, 1.25))
        roost(-760.0, 1500.0, 6, 260.0)
        for (hx, hy), rad in (((-250, 215), 5), ((-130, 280), 6), ((-282, 196), 4)):
            for k in range(3):
                a = rng.uniform(0, 6.283)
                x, y = hx * m + rad * 70.0 * math.cos(a), hy * m + rad * 70.0 * math.sin(a)
                self.rit("BonePile_B" if k else "BonePile_A", x, y, rng.uniform(0, 360), rng.uniform(0.9, 1.2))
            self.decal(rng, BONES[0], hx * m, hy * m, rad * 230.0, "bones", sort=5)
            self.decal(rng, BONES[0], -hx * m, hy * m, rad * 230.0, "bones", sort=5)
            roost(hx * m + 420.0, hy * m - 380.0, 5, 220.0)
        for cx_, cy_ in ((-75.0, 195.0), gen.apse(75, 24), gen.apse(75, 54)):       # the choir chapels: the ossuary
            placed = 0
            for k in range(14):
                x, y = cx_ * m + rng.uniform(-650, 650), cy_ * m + rng.uniform(-650, 650)
                if self.solid_near(x, y, 190.0) or not off_gate(x, y, 150.0) or not self.free(x, y, 120.0, road=100.0):
                    continue
                name = ("BonePile_C", "BonePile_A", "BonePile_C", "BonePile_B")[placed % 4]
                self.rit(name, x, y, rng.choice((0.0, 90.0)) + rng.uniform(-12, 12), rng.uniform(0.95, 1.2))
                self.claims.append((x, y, 170.0))
                self.claims.append((-x, y, 170.0))
                placed += 1
                if placed == 5:
                    break
            self.rit("Candles_A", cx_ * m, cy_ * m, rng.uniform(0, 360), 1.2, light="candle")
            for sgn in (1.0, -1.0):
                self.decal(rng, BONES[1], cx_ * m * sgn, cy_ * m, 900.0, "bones", sort=5)

        # crucifixes: standing in the graveyard, toppled before the side altars, the high altar and in the west crossing
        for x, y, yaw in ((-180, 208, 95), (-95, 258, 80), (-262, 244, 100)):
            if self.free(x * m, y * m, 160.0, road=200.0):
                self.rit("Crucifix", x * m, y * m, yaw, rng.uniform(0.95, 1.1))
                self.rit("CrowPerched", x * m, y * m, yaw + 90.0, 1.0, dz=318.0 * 1.0)
        ax, ay = centroid(poly_of(self.regions["altar_s"]))
        self.rit("CrucifixFallen", ax + 120.0, ay - 620.0, 200.0, 1.0)
        self.rit("CrucifixFallen", -700.0, 22050.0, 255.0, 1.15)
        self.rit("CrucifixFallen", -1500.0, -20300.0, 310.0, 1.3)
        self.rit("Candles_A", -330.0, 22130.0, 0.0, 1.3, light="candle")

        # burnt pews: only where no vehicle gets (the nave chapels, the inner aisle rooms, hard against arcade A)
        def pew_block(x0, y0, rows, cols, yaw):
            for r_ in range(rows):
                for c_ in range(cols):
                    x, y = x0 + c_ * 330.0, y0 + r_ * 150.0
                    roll = rng.random()
                    if roll < 0.28 or not self.free(x, y, 150.0, road=120.0):
                        continue
                    if roll < 0.5:
                        self.rit("Pew_B", x + rng.uniform(-40, 40), y + rng.uniform(-40, 40), yaw + rng.uniform(-70, 70), 1.0)
                    else:
                        self.rit("Pew_A", x, y + rng.uniform(-12, 12), yaw + rng.uniform(-6, 6), 1.0)
        for i in range(5):                                  # nave chapels: pews face the chapel's east wall
            pew_block(-12300.0, (gen.chap_c(i) - 9.0) * m, 6, 2, 90.0)
        for y0 in (-158.0, -92.0, -30.0, 48.0):             # inner aisle rooms
            pew_block(-5050.0, y0 * m, 5, 2, 90.0)
        for k in range(10):                                 # toppled, against arcade A on the vessel side
            y = (-160.0 + 23.0 * k + rng.uniform(-4, 4)) * m
            x = -2600.0 + 250.0
            if self.free(x, y, 110.0, road=60.0) and off_gate(x, y, 120.0):
                self.rit("Pew_B", x, y, rng.uniform(0, 360), 1.0)

        # scorched gravestones with crows on them, between the rows of the graveyard
        poly = poly_of(self.regions["friedhof_s"])
        n = 0
        for k in range(400):
            x, y = rng.uniform(-30000.0, -600.0), rng.uniform(18600.0, 30200.0)
            if not self.in_poly(x, y, poly) or gen.inside_church((x, y)) or not self.free(x, y, 90.0, road=160.0):
                continue
            yaw = 90.0 + rng.gauss(0.0, 14.0)
            self.rit("GravestoneScorched", x, y, yaw, rng.uniform(0.95, 1.2), dz=-4.0, roll=rng.gauss(0.0, 7.0))
            if n % 2 == 0:
                self.rit("CrowPerched", x, y, rng.uniform(0, 360), 1.0, dz=105.0)
            if n % 6 == 0:
                roost(x + 260.0, y + 180.0, 5, 230.0)
            self.claims.append((x, y, 380.0))
            self.claims.append((-x, y, 380.0))
            n += 1
            if n == 18:
                break
        self.scorched = n * 2

        # ground mist: sheets that pool in the cloister walks, at the foot of the choir stairs, in the crypt crater,
        # along the outer aisles and over the graveyards (x, y, half length x, half length y, yaw); mirrored
        sheets = [(-13800, -4500, 900, 12300, 0), (-22000, -16300, 7600, 900, 0), (-22000, 7300, 7600, 900, 0),
                  (-7100, -9500, 1500, 6500, 0), (-7100, 3800, 1500, 3800, 0), (-4100, -14000, 1400, 2600, 0),
                  (-4100, 5800, 1400, 1900, 0), (-19000, 23500, 9000, 4800, 0), (-7000, 27300, 5200, 2600, 20),
                  (-10800, -9500, 2000, 2300, 0), (-10800, 5500, 2000, 2300, 0), (-15000, -27300, 9500, 2300, 0),
                  (-15000, 16600, 9500, 1300, 0), (-28100, -20500, 2000, 3200, 0), (-28100, 13000, 2000, 4600, 0),
                  (-4100, 20000, 1400, 2400, 0), (-6800, 21500, 2600, 3400, 30), (-6200, -28300, 2600, 1900, 0)]
        for x, y, hx, hy, yaw in sheets:
            for sgn in (1.0, -1.0):
                self.mist.append([x * sgn, y, hx, hy, yaw * sgn, round(self.z(x * sgn, y), 1)])
        for s in self.stairs:                               # the crypt breathes at every choir stair foot
            if not s["id"].startswith("st_"):
                continue
            (tx, ty), (dx, dy) = s["top"], s["dir"]
            fx, fy = tx + dx * (STAIR_RUN + 350.0), ty + dy * (STAIR_RUN + 350.0)
            self.mist.append([fx, fy, 900.0, 900.0, 0.0, round(self.z(fx, fy), 1)])
        self.mist.append([0.0, 2000.0, 1300.0, 1300.0, 0.0, round(self.z(0.0, 2000.0), 1) + 60.0])

        # the stained-glass shafts come from the windows now: window_light() (round 4)

    # ---- round 5: altars, candles, crypts, statues, room fog, crow roosts ------------------------------------------
    def round5(self):
        """Round 5 dressing (south half; the north half mirrors): side altars with candles (most of them in the
        apse), votive racks, crypt furniture, statues (Blueprints: vehicles break them, shells hole them), fog sheets
        for single rooms and the crow roosts. Everything that blocks goes into the reach raster (masses, discs, runs)
        and gets a nav box, so check() proves that every room is still reached."""
        m = 100.0
        rng = random.Random("round5")
        kit = json.load(open(R5_KIT_FILE))["meshes"]
        self.fog, self.roosts = [], []
        counts = {"altars": 0, "apse altars": 0, "racks": 0, "candle groups": 0, "statues": 0, "vehicle-ground statues": 0,
                  "fallen statues": 0, "crypt pieces": 0, "fog sheets": 0, "roosts": 0}
        why, skipped = [""], []                             # why ok() said no; the pieces that found no place
        own = []                                            # x, y, r of what this round placed (south half)
        rects = []                                          # blocked rectangles of this round (south half)
        keep = [(f["at"][0], f["at"][1], 1050.0 if f["kind"] == "resource" else 800.0)
                for f in self.spec["features"] if f["kind"] in ("resource", "capture")]
        keep += [(-3850.0, 22570.0, 900.0)]                 # the second apse metal node (dom_map_build NODES)

        def ok(x, y, r, road=60.0):
            """A piece of radius r may stand here: off the roads, gates, stairs, nodes and other blocking props."""
            why[0] = "axis/road"
            if x > -r - 30.0 or not self.road_clear(x, y, road + r):
                return False                                # the south half only; the twin follows
            why[0] = "gate"
            for gx, gy, gr in self.gate_pts:
                if (x - gx) ** 2 + (y - gy) ** 2 < (r + gr) ** 2:
                    return False
            why[0] = "node/own"
            for kx, ky, kr in keep + own:
                if (x - kx) ** 2 + (y - ky) ** 2 < (r + kr) ** 2:
                    return False
            why[0] = "prop"
            for cx, cy, cr in self.discs:
                if (x - cx) ** 2 + (y - cy) ** 2 < (r + cr + 40.0) ** 2:
                    return False
            why[0] = "stair"
            for s in self.stairs:
                (tx, ty), (dx, dy) = s["top"], s["dir"]
                t = max(-350.0, min(STAIR_RUN + 450.0, (x - tx) * dx + (y - ty) * dy))
                if math.hypot(x - tx - dx * t, y - ty - dy * t) < r + 260.0:
                    return False
            return True

        def ok_rect(x, y, yaw, hx, hy):
            c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            n = max(1, int(math.ceil(hy / max(hx, 1.0))))
            return all(ok(x - s_ * hy * k / n, y + c * hy * k / n, hx) for k in range(-n, n + 1))

        def to_wall(x, y, dx, dy, reach=2600.0):
            """Walk from a point of a room along a direction: the first point on a wall run, a mass or a prop."""
            for k in range(0, int(reach), 10):
                if self.solid_near(x + dx * k, y + dy * k, 0.0):
                    return x + dx * k, y + dy * k
            return None

        def put(name, x, y, yaw, s=1.0, z=None, dz=0.0, collision=True, roll=0.0):
            for sgn in (1.0, -1.0):
                self.add(R5 + name, x * sgn, y, yaw if sgn > 0 else 180.0 - yaw, s, s, s, z=z, dz=dz, roll=roll * sgn,
                         collision=collision)

        def light(x, y, z):
            for sgn in (1.0, -1.0):
                self.lights.append({"kind": "candle", "x": round(x * sgn, 1), "y": round(y, 1), "z": round(z, 1)})

        def block(x, y, yaw, hx, hy, top, cx=0.0, cy=0.0):
            """A blocked rectangle (local half extents and centre offset): raster mass and nav box, both halves."""
            c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            ox, oy = x + cx * c - cy * s_, y + cx * s_ + cy * c
            pts = [(ox + ax * c - ay * s_, oy + ax * s_ + ay * c) for ax, ay in ((-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy))]
            z0 = self.z(ox, oy)
            if hy >= hx:
                a, b, w = (ox + hy * s_, oy - hy * c), (ox - hy * s_, oy + hy * c), hx
            else:
                a, b, w = (ox - hx * c, oy - hx * s_), (ox + hx * c, oy + hx * s_), hy
            for sgn in (1.0, -1.0):
                self.masses.append([(px * sgn, py) for px, py in pts])
                self.navbox(a[0] * sgn, a[1], b[0] * sgn, b[1], w, z0=z0 - 250.0, z1=z0 + top + 200.0)
                self.claims.append((ox * sgn, oy, max(hx, hy) + 120.0))
            own.append((ox, oy, max(hx, hy) * 0.9))
            rects.append(pts)

        def disc(x, y, r, top):
            z0 = self.z(x, y)
            for sgn in (1.0, -1.0):
                self.discs.append((x * sgn, y, r))
                self.navbox(x * sgn - r * 0.85, y, x * sgn + r * 0.85, y, r * 0.85, z0=z0 - 250.0, z1=z0 + top + 200.0)
                self.claims.append((x * sgn, y, r + 150.0))
            own.append((x, y, r))

        def candles(x, y, fx, fy, half, depth, n):
            """Candle groups on the floor in a strip before a piece (front direction fx, fy)."""
            rx, ry = -fy, fx
            for _ in range(n):
                ax, ay = rng.uniform(25.0, depth), rng.uniform(-half - 70.0, half + 70.0)
                name = rng.choice(("CandleCluster_A", "CandleCluster_A", "CandleCluster_B", "CandleCluster_B", "CandleCluster_C"))
                put("SM_DomR5_" + name, x + fx * ax + rx * ay, y + fy * ax + ry * ay, rng.uniform(0, 360),
                    rng.uniform(0.9, 1.3), collision=False)
                counts["candle groups"] += 1

        def altar(x, y, dx, dy, origin=None, lo=0.0, hi=1e9, apse_room=False):
            """A side altar against the wall found from (x, y) along (dx, dy); it faces back into the room. origin, lo,
            hi: the wall must lie this far from a point (the apse walls are rings)."""
            hit = to_wall(x, y, dx, dy)
            if hit is None or (origin and not lo <= math.hypot(hit[0] - origin[0], hit[1] - origin[1]) <= hi):
                skipped.append("altar %.0f,%.0f: %s" % (x / m, y / m, "no wall" if hit is None else "wall at %.0f m" % (
                    math.hypot(hit[0] - origin[0], hit[1] - origin[1]) / m)))
                return False
            name = "SM_DomR5_SideAltar_" + "AB"[counts["altars"] % 2]
            k = kit[name]
            back, front, half = -k["min_cm"][0], k["max_cm"][0], k["footprint_cm"][1] / 2.0
            px, py = hit[0] - dx * (back + 14.0), hit[1] - dy * (back + 14.0)
            fx, fy = -dx, -dy
            yaw = math.degrees(math.atan2(fy, fx))
            mid, hx, hy = (front - back) / 2.0, (front + back) / 2.0, half + 105.0     # the candelabras stand at its ends
            if not ok_rect(px + fx * mid, py + fy * mid, yaw, hx, hy):
                skipped.append("altar %.0f,%.0f: %s" % (x / m, y / m, why[0]))
                return False
            put(name, px, py, yaw)
            block(px, py, yaw, hx, hy, k["height_cm"], cx=mid)
            for side in (-1.0, 1.0):
                put("SM_DomR5_Candelabra", px + fx * (front - 45.0) - fy * side * (half + 52.0),
                    py + fy * (front - 45.0) + fx * side * (half + 52.0), yaw + rng.uniform(-10, 10), rng.uniform(0.95, 1.08))
            candles(px + fx * front, py + fy * front, fx, fy, half, 190.0, rng.randint(6, 9))
            light(px + fx * 60.0, py + fy * 60.0, self.z(px, py) + k["top_z_cm"])
            counts["altars"] += 1
            counts["apse altars"] += 1 if apse_room else 0
            return True

        def rack(x, y, dx, dy):
            """A votive candle rack against the wall found from (x, y) along (dx, dy)."""
            hit = to_wall(x, y, dx, dy)
            if hit is None:
                return False
            name = "SM_DomR5_VotiveRack_" + "AB"[counts["racks"] % 2]
            k = kit[name]
            back, front, half = -k["min_cm"][0], k["max_cm"][0], k["footprint_cm"][1] / 2.0
            px, py = hit[0] - dx * (back + 12.0), hit[1] - dy * (back + 12.0)
            fx, fy = -dx, -dy
            yaw = math.degrees(math.atan2(fy, fx))
            if not ok_rect(px, py, yaw, back + 6.0, half + 10.0):
                skipped.append("rack %.0f,%.0f: %s" % (x / m, y / m, why[0]))
                return False
            put(name, px, py, yaw)
            block(px, py, yaw, back + 6.0, half + 10.0, k["height_cm"])
            candles(px + fx * front, py + fy * front, fx, fy, half, 110.0, rng.randint(2, 4))
            if counts["racks"] % 2 == 0:
                light(px + fx * 40.0, py + fy * 40.0, self.z(px, py) + 60.0)
            counts["racks"] += 1
            return True

        def statue(x, y, yaw, vehicle=False):
            """A standing statue (Blueprint): blocks men, breaks under a vehicle. On vehicle ground it stands well
            off the road, and the raster counts it as solid, so no route depends on breaking it."""
            v = "ABCDEF"[counts["statues"] % 6]
            r = kit["SM_DomStatue_" + v]["block_radius_cm"]
            if not ok(x, y, r + 40.0, road=260.0 if vehicle else 60.0) or self.solid_near(x, y, r + (190.0 if vehicle else 110.0)):
                skipped.append("statue %.0f,%.0f: %s" % (x / m, y / m, why[0] if not ok(x, y, r + 40.0, road=260.0 if vehicle else 60.0) else "wall"))
                return False
            for sgn in (1.0, -1.0):
                self.actor("Statue_%03d_%s" % (counts["statues"], "s" if sgn > 0 else "n"), "Statues",
                           R5 + "BP_DomStatue_" + v, x * sgn, y, yaw if sgn > 0 else 180.0 - yaw)
                self.discs.append((x * sgn, y, r))
                self.claims.append((x * sgn, y, r + 150.0))
            own.append((x, y, r + 120.0))
            counts["statues"] += 1
            counts["vehicle-ground statues"] += 1 if vehicle else 0
            return True

        def fallen(x, y, yaw):
            """A statue that already fell: its stump, the figure beside it and chips. No collision; men go round."""
            v = "AB"[counts["fallen statues"] % 2]
            c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            mx_, my_ = x + c * 110.0, y + s_ * 110.0
            if not ok(mx_, my_, 240.0) or self.solid_near(mx_, my_, 300.0):
                return False
            put("SM_DomStatue_Stump_" + v, x, y, yaw + rng.uniform(-20, 20), collision=False)
            put("SM_DomStatue_Wreck_" + v, x + c * 215.0, y + s_ * 215.0, yaw + rng.uniform(-20, 20), collision=False)
            for k in range(5):
                a, d = rng.uniform(0, 6.283), rng.uniform(120.0, 330.0)
                put("SM_DomStatue_Debris_%d" % (k % 5), x + c * 110.0 + d * math.cos(a), y + s_ * 110.0 + d * math.sin(a),
                    rng.uniform(0, 360), rng.uniform(0.9, 1.5), dz=6.0, collision=False)
            disc(mx_, my_, 215.0, 90.0)
            counts["fallen statues"] += 1
            return True

        def fog(x, y, hx, hy, yaw, kind="cold", z=None):
            for sgn in (1.0, -1.0):
                self.fog.append([round(x * sgn, 1), round(y, 1), hx, hy, yaw * sgn,
                                 round(self.z(x * sgn, y) if z is None else z, 1), kind])
            counts["fog sheets"] += 1

        # ---- the apse: "the large circular rear room ... add a lot of altars there" ------------------------------------
        def ap(r, t):
            return gen.apse(r, t)[0] * m, gen.apse(r, t)[1] * m

        def radial(t):
            return -math.cos(math.radians(t)), math.sin(math.radians(t))     # outward from the apse centre

        for t in (6, 17, 28, 39, 50, 61, 72, 83):           # ambulatory, against the screen of the chapels
            ox, oy = radial(t)
            altar(*ap(44.0, t), ox, oy, APSE_C, 5000.0, 6000.0, apse_room=True)
        for t in (11, 22, 33, 45, 56, 67, 78):              # ambulatory, against the wall of the raised choir
            ox, oy = radial(t)
            altar(*ap(40.0, t), -ox, -oy, APSE_C, 2300.0, 3200.0, apse_room=True)
        for t in (5, 15, 25, 35, 45, 62, 72, 82):           # radial chapels, against the outer wall
            ox, oy = radial(t)
            altar(*ap(76.0, t), ox, oy, APSE_C, 8600.0, 9800.0, apse_room=True)
        for t in (10, 20, 30, 40, 66, 77):                  # racks in the chapels, against the screen
            ox, oy = radial(t)
            rack(*ap(72.0, t), -ox, -oy)
        def first(fn, tries):
            """The first of several places (x, y, dx, dy in metres) that takes the piece."""
            return any(fn(x * m, y * m, float(dx), float(dy)) for x, y, dx, dy in tries)

        for tries in (((-75, 195, 0, -1), (-75, 195, -1, 0), (-70, 190, 0, -1)),      # the south choir chapel (the ossuary)
                      ((-88, 186, -1, 0), (-84, 200, -1, 0), (-80, 204, 0, 1))):
            if first(altar, tries):
                counts["apse altars"] += 1
        # ---- the nave chapels, the transept aisles, the tiers ----------------------------------------------------------
        for i in range(5):
            c = gen.chap_c(i)                                           # against each chapel's east wall (its west one
            first(altar, ((-117, c + 8, 0, 1), (-100, c + 8, 0, 1), (-121, c + 8, 0, 1), (-117, c - 8, 0, -1),     # if not)
                          (-100, c - 8, 0, -1)))
            first(rack, ((-112, c - 9, -1, 0), (-112, c - 15, -1, 0), (-112, c + 14, -1, 0)))    # a rack on the outer wall
        altar(-294.0 * m, 130.0 * m, -1.0, 0.0)                         # top tier of the east arm's end chapel
        rack(-294.0 * m, 121.0 * m, -1.0, 0.0)
        rack(-294.0 * m, 139.0 * m, -1.0, 0.0)
        altar(-77.0 * m, -297.0 * m, 0.0, -1.0)                         # top tier of the tower stump
        rack(-52.0 * m, -292.0 * m, 0.0, -1.0)
        altar(-150.0 * m, -268.0 * m, 0.0, -1.0)                        # west transept, side aisle
        altar(-205.0 * m, -268.0 * m, 0.0, -1.0)
        altar(-150.0 * m, 92.0 * m, 0.0, -1.0)                          # east transept, west aisle
        first(altar, ((-215, 92, 0, -1), (-232, 92, 0, -1), (-190, 92, 0, -1)))
        first(altar, ((-266, -262, -1, 0), (-266, -250, 0, -1), (-262, -284, 0, -1), (-266, -290, 0, -1)))     # west arm end chapel
        for y in (-108.0, -20.0, 20.0):                                 # inner aisle rooms, against arcade B
            first(altar, [(-41, y + o, -1, 0) for o in (0, -6, 6, -11, 11)])
        # candles round the altars that stood already (the Hochaltar, the altar gallery)
        for e in [e for e in self.inst if e["mesh"].endswith("SM_Dom_Altar") and e["x"] < 1.0]:
            for k in range(14 if abs(e["x"]) < 1.0 else 8):
                a, d = rng.uniform(0, 6.283), rng.uniform(260.0, 560.0) * e["s"][0] / 1.5
                x, y = e["x"] + d * math.cos(a), e["y"] + d * math.sin(a)
                if x > -25.0 or self.solid_near(x, y, 60.0) or not ok(x, y, 50.0):
                    continue
                put("SM_DomR5_CandleCluster_" + rng.choice("ABBC"), x, y, rng.uniform(0, 360), rng.uniform(1.0, 1.4),
                    collision=False)
                counts["candle groups"] += 1

        # ---- crypts: niche walls down both long sides, sarcophagi, vault piers, a fallen vault, a grate, candles --------
        for t in TERRACES:
            zf = float(t.get("z", TERRACE_Z))
            if zf >= 0.0:
                continue
            x0, x1, y0, y1 = [v * m for v in t["rect"]]
            xc, ym = t["stairs"][0][0] * m, (y0 + y1) / 2.0
            # burnt pews of round 3 do not lie in a crypt
            self.inst = [e for e in self.inst if not ("/Ritual/SM_Dom_Pew" in e["mesh"] and x0 - 100.0 < abs(e["x"]) * -1.0 < x1 + 100.0
                                                      and y0 - 100.0 < e["y"] < y1 + 100.0)]
            n = int((y1 - y0 - 40.0) // MOD)
            ya = ym - n * MOD / 2.0
            for k in range(n):
                # a kit wall piece runs along its local +X with its niches on local -Y, so the twin turns the other way
                for sgn in (1.0, -1.0):
                    self.add(R5 + "SM_DomR5_CryptNiche_" + "AB"[k % 2], (x0 + 62.0) * sgn, ya + (k if sgn > 0 else k + 1) * MOD,
                             90.0 * sgn, z=zf - 4.0)
                    self.add(R5 + "SM_DomR5_CryptNiche_" + "BA"[k % 2], (x1 - 62.0) * sgn, ya + (k + 1 if sgn > 0 else k) * MOD,
                             -90.0 * sgn, z=zf - 4.0)
                counts["crypt pieces"] += 2
            for xs in (x0 + 60.0, x1 - 60.0):
                for sgn in (1.0, -1.0):
                    self.runs.append((xs * sgn, ya, xs * sgn, ya + n * MOD, 64.0))
                    self.navbox(xs * sgn, ya, xs * sgn, ya + n * MOD, 66.0, z0=zf - 250.0, z1=420.0)
            inner0, inner1 = x0 + 125.0, x1 - 125.0
            lids = []
            for name, sx, sy, yaw, hx, hy, cx, cy in (
                    ("Sarcophagus_A", xc - 360.0, ym - 60.0, 0.0, 62.0, 218.0, 0.0, 90.0),
                    ("Sarcophagus_B", xc + 360.0, ym, 180.0, 84.0, 138.0, 25.0, 8.0),
                    ("Sarcophagus_C", inner0 + 75.0, y0 + 330.0, 0.0, 95.0, 128.0, 30.0, 0.0),
                    ("Sarcophagus_B", inner1 - 75.0, y0 + 330.0, 180.0, 84.0, 138.0, 25.0, 8.0),
                    ("Sarcophagus_A", inner0 + 70.0, y1 - 520.0, 0.0, 62.0, 218.0, 0.0, 90.0),
                    ("Sarcophagus_C", inner1 - 75.0, y1 - 330.0, 180.0, 95.0, 128.0, 30.0, 0.0)):
                k = kit["SM_DomR5_" + name]
                put("SM_DomR5_" + name, sx, sy, yaw + rng.uniform(-3, 3), z=zf)
                block(sx, sy, yaw, hx, hy, k["height_cm"], cx=cx, cy=cy)
                lids.append((sx, sy, zf + k["top_z_cm"]))
                put("SM_DomR5_CandleCluster_" + rng.choice("AAB"), sx, sy + rng.uniform(-60, 60), rng.uniform(0, 360), 1.0,
                    z=zf + k["top_z_cm"] - 2.0, collision=False)
                counts["crypt pieces"] += 1
                counts["candle groups"] += 1
            for px_, py_ in ((inner0 + 62.0, ym - 400.0), (inner0 + 62.0, ym + 420.0), (inner1 - 62.0, ym - 400.0),
                             (inner1 - 62.0, ym + 420.0)):
                put("SM_DomR5_CryptPier", px_, py_, rng.choice((0.0, 90.0)), z=zf)
                disc(px_, py_, 80.0, 300.0)
                counts["crypt pieces"] += 1
            put("SM_DomR5_VaultRubble_" + "AB"[counts["crypt pieces"] % 2], inner1 - 178.0, ym, rng.uniform(0, 360), 0.95,
                z=zf, collision=False)
            disc(inner1 - 178.0, ym, 160.0, 90.0)
            put("SM_DomR5_CryptGrate", xc, ym, 0.0, z=zf - 24.0, collision=False)
            counts["crypt pieces"] += 2
            for k in range(6):                              # bones at the foot of the niches, candles on the floor
                side = inner0 + 40.0 if k % 2 == 0 else inner1 - 40.0
                self.rit("BonePile_" + "BC"[k % 2], side, ya + 250.0 + (n * MOD - 500.0) * k / 5.0, rng.uniform(0, 360),
                         rng.uniform(0.8, 1.05), z=zf)
                put("SM_DomR5_CandleCluster_" + rng.choice("ABC"), xc + rng.uniform(-240, 240), ym + rng.uniform(-380, 380),
                    rng.uniform(0, 360), rng.uniform(0.9, 1.3), z=zf, collision=False)
                counts["candle groups"] += 1
            light(xc - 200.0, ym - 150.0, zf + 60.0)
            light(xc + 200.0, ym + 150.0, zf + 60.0)
            fog(xc if abs(xc - (x0 + x1) / 2.0) < 1.0 else (x0 + x1) / 2.0, ym, (x1 - x0) / 2.0 - 90.0, (y1 - y0) / 2.0 - 60.0,
                0.0, "crypt", z=zf + 135.0)
            for sgn in (1.0, -1.0):                         # crows on the lids
                self.roosts.append({"x": xc * sgn, "y": ym, "z": zf, "n": 3, "r": 250.0, "seed": int(abs(xc) + abs(ym)) % 9973,
                                    "perches": [[lx * sgn, ly, lz + 2.0] for lx, ly, lz in lids[:3]]})

        # ---- statues: "throughout", some on vehicle ground ------------------------------------------------------------
        for k in (1, 3, 5, 7, 9):                           # the vessel, before arcade A (every class drives here)
            statue(-(gen.X_V - 4.6) * m, (gen.Y_WT + gen.BAY * k) * m, 0.0, vehicle=True)
        for j in range(5):                                  # the outer aisle, before arcade C (light and medium)
            statue(-(gen.X_C - 4.6) * m, (gen.Y_WT + 12.5 + 50.0 * j) * m, 0.0, vehicle=True)
        for x, y, yaw in ((-120, -236, 90), (-200, -236, 90), (-120, 142, 270), (-200, 142, 270),     # the transept roads
                          (-14, -272, 90), (-22, -248, 0), (-22, 96, 0),                                # Vorhalle, crossings
                          (-170, -120, 0), (-270, -112, 0), (-170, 30, 0), (-270, 22, 0),                # the cloister court
                          (-150, 222, 270), (-215, 262, 270), (-64, 293, 270), (-250, 290, 270)):        # the graveyard
            statue(x * m, y * m, float(yaw), vehicle=True)
        for i in range(5):                                  # nave chapels
            statue(-124.0 * m, (gen.chap_c(i) - 16.0) * m, 0.0)
        for t in (10, 20, 30, 40, 67, 77):                  # the radial chapels, between the altars
            statue(*ap(88.0, t), -float(t))
        for t in (17, 39, 61, 73):                          # the ambulatory, between the altars of the choir wall
            statue(*ap(31.5, t), 180.0 - t)
        for x, y, yaw in ((-298, 106, 0), (-298, 154, 0), (-276, 124, 0), (-50, -300, 90), (-84, -282, 0),     # the tiers
                          (-20, 164, 0), (-20, 186, 0), (-18, 206, 0),                                         # the raised choir
                          (-48, -112, 0), (-48, 32, 0), (-34, -58, 180), (-34, 4, 180),                        # inner aisle rooms
                          (-150, -262, 90), (-238, -262, 90), (-180, 96, 90), (-240, 96, 90),                  # transept aisles
                          (-266, -280, 90), (-292, -240, 0), (-264, 110, 0), (-150, 176, 270), (-112, 176, 270)):
            statue(x * m, y * m, float(yaw))
        for x, y, yaw in ((-45, -112, 40), (-110, 22, 200), (-232, 250, 120), (-282, -150, 300), (-108, -150, 80),
                          (-70, 262, 250), (-150, -190, 20)):
            fallen(x * m, y * m, float(yaw))

        # ---- fog for single rooms (flat sheets like Berlin's haze, dom_map_build step_fog) ------------------------------
        fog(-75.0 * m, 195.0 * m, 1000.0, 1000.0, 0.0)                              # the ossuary chapel
        for t in (24, 54, 84):
            fog(*ap(75.0, t), 1000.0, 900.0, float(-t))                             # radial chapels
        for t in (14, 44, 70):
            fog(*ap(41.0, t), 1250.0, 900.0, float(90 - t))                         # the ambulatory
        for i in (0, 2, 4):
            fog(-108.0 * m, gen.chap_c(i) * m, 1750.0, 2100.0, 0.0)                 # three nave chapels
        fog(-67.0 * m, -291.0 * m, 1900.0, 1150.0, 0.0)                             # the tower stump (over its tiers)
        fog(-287.0 * m, 130.0 * m, 1300.0, 2700.0, 0.0)                             # east arm end chapel (over its tiers)
        fog(-284.0 * m, -262.0 * m, 1500.0, 1300.0, 0.0)                            # west arm end chapel
        fog(-142.0 * m, 168.0 * m, 3900.0, 1100.0, 0.0)                             # the altar gallery
        fog(-41.0 * m, -20.0 * m, 800.0, 2400.0, 0.0)                               # inner aisle, east of the triforium
        fog(-150.0 * m, -268.0 * m, 4200.0, 800.0, 0.0)                             # west transept, side aisle

        # ---- crows: every perched crow of round 3 joins a roost, so all of them scatter ---------------------------------
        perched = [e for e in self.inst if e["mesh"].endswith("Ritual/SM_Dom_CrowPerched")]
        self.inst = [e for e in self.inst if not e["mesh"].endswith("Ritual/SM_Dom_CrowPerched")]
        south = sorted([e for e in perched if e["x"] < 0.0], key=lambda e: (e["y"], e["x"]))
        groups = []
        for e in south:
            for g in groups:
                if len(g) < 6 and math.hypot(g[0]["x"] - e["x"], g[0]["y"] - e["y"]) < 1500.0:
                    g.append(e)
                    break
            else:
                groups.append([e])
        for g in groups:
            cx_, cy_ = sum(e["x"] for e in g) / len(g), sum(e["y"] for e in g) / len(g)
            for sgn in (1.0, -1.0):
                self.roosts.append({"x": round(cx_ * sgn, 1), "y": round(cy_, 1), "z": round(self.z(cx_ * sgn, cy_), 1),
                                    "n": len(g) + 2, "r": 260.0, "seed": int(abs(cx_) * 3 + abs(cy_)) % 9973,
                                    "perches": [[e["x"] * sgn, e["y"], e["z"]] for e in g]})
        for c in self.crows:                                # the ground roosts of round 3
            self.roosts.append({"x": c["x"], "y": c["y"], "z": c["z"], "n": c["n"], "r": c["r"], "seed": c["seed"], "perches": []})
        for x, y, n_ in ((-296.0, 121.0, 4), (-41.0, 232.0, 5), (-210.0, -60.0, 6), (-108.0, -45.0, 4), (-60.0, -262.0, 5),
                         (-230.0, 215.0, 5)):
            for sgn in (1.0, -1.0):
                self.roosts.append({"x": x * m * sgn, "y": y * m, "z": round(self.z(x * m * sgn, y * m), 1), "n": n_, "r": 280.0,
                                    "seed": int(abs(x) * 11 + abs(y) * 5) % 9973, "perches": []})
        counts["roosts"] = len(self.roosts)

        # round 3 decor that ended up inside a blocked piece of this round
        def inside_any(x, y):
            return any(self.in_poly(-abs(x), y, [tuple(p) for p in r]) for r in rects)
        self.inst = [e for e in self.inst if not ("/Ritual/SM_Dom_" in e["mesh"] and e["collision"] is False
                                                  and inside_any(e["x"], e["y"]))]
        self.r5_counts, self.r5_skipped = counts, skipped

    # ---- round 6: cover debris and wall pieces that vehicles crush ------------------------------------------------
    def round6(self):
        """Cover pieces (Blueprints on the fence breach system, dom_r6_build.py): BP_DomCover_* break under medium and
        heavy vehicles, BP_DomBlock_* under heavy vehicles only; shells hole all of them. The reach raster counts every
        piece as solid, so check() proves that no route of any class depends on breaking one. South half; the north
        half mirrors. A Blueprint brings its own nav area, so no nav box."""
        m = 100.0
        kit = json.load(open(R6_KIT_FILE))["meshes"]
        counts, skipped, rooms = {}, [], {}
        anchors = []                                        # x, y of the groups placed (south half)
        serial = [0]
        jit = random.Random("round6:jitter")

        def shape(name, x, y, yaw):
            """Blocked rectangles (one per leg of the wall line) and sample points of a piece, south half."""
            k = kit["SM_Dom" + name]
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
                polys.append([w(a0[0] + nx, a0[1] + ny), w(b0[0] + nx, b0[1] + ny), w(b0[0] - nx, b0[1] - ny),
                              w(a0[0] - nx, a0[1] - ny)])
                n = max(1, int(ln / 55.0))
                pts += [w(ax + (bx - ax) * i / n, ay + (by - ay) * i / n) for i in range(n + 1)]
            return polys, pts, hw

        def rim(polys):
            out = []
            for poly in polys:
                for (x0, y0), (x1, y1) in zip(poly, poly[1:] + poly[:1]):
                    n = max(1, int(math.hypot(x1 - x0, y1 - y0) / 30.0))
                    out += [(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n) for i in range(n)]
            return out

        def gap(pa, pb):
            """Least distance between two pieces (0 when they overlap)."""
            ra, rb = rim(pa), rim(pb)
            if any(self.in_poly(x, y, q) for x, y in ra for q in pb) or any(self.in_poly(x, y, q) for x, y in rb for q in pa):
                return 0.0
            return min(math.hypot(ax - bx, ay - by) for ax, ay in ra for bx, by in rb)

        def fits(name, x, y, yaw, vehicle, attach=None):
            """'' when the piece may stand here, else the reason. attach: the point where its line meets a wall."""
            k = kit["SM_Dom" + name]
            polys, pts, hw = shape(name, x, y, yaw)
            heavy = k["group"] == "coverH"
            zs = [self.z(px, py) for px, py in pts + [p for poly in polys for p in poly]]
            if max(zs) - min(zs) > (40.0 if heavy else 24.0):
                return "step"
            road = (190.0 if heavy else 240.0) if vehicle else 60.0
            clear = R6_CLEAR + ((20.0 if heavy else 120.0) if vehicle else 0.0)
            for px, py in pts:
                if px > -(hw + 80.0):
                    return "axis"
                if not self.road_clear(px, py, road + hw):
                    return "road"
                if any((px - cx) ** 2 + (py - cy) ** 2 < (hw + 30.0 + cr) ** 2 for cx, cy, cr in self.claims):
                    return "claim"
                if any((px - g[0]) ** 2 + (py - g[1]) ** 2 < (hw + 30.0 + g[2]) ** 2 for g in self.gate_pts):
                    return "gate"
                if not (attach and math.hypot(px - attach[0], py - attach[1]) < 330.0) and self.solid_near(px, py, hw + clear):
                    return "wall"
                if k["cover"] == "high" and any(x0 * m < px < x1 * m and y0 * m < py < y1 * m for x0, x1, y0, y1 in R6_NO_TALL):
                    return "gallery"
                for st in self.stairs:
                    (tx, ty), (dx, dy) = st["top"], st["dir"]
                    if tx > 0.0:
                        continue
                    t = max(-350.0, min(STAIR_RUN + 450.0, (px - tx) * dx + (py - ty) * dy))
                    if math.hypot(px - tx - dx * t, py - ty - dy * t) < hw + 270.0:
                        return "stair"
            return ""

        def emit(name, x, y, yaw, polys):
            k = kit["SM_Dom" + name]
            z = min(self.z(px, py) for poly in polys for px, py in poly) - 3.0
            path = k["path_cm"]
            for sgn in (1.0, -1.0):
                ax, ay, ayaw = x, y, yaw
                if sgn < 0:
                    ax, ayaw = -x, 180.0 - yaw
                    if len(path) > 2:
                        # An L does not mirror by turning: turned a quarter further and shifted it fills the mirror
                        # image of its footprint (its two legs are about as long as each other).
                        off = path[1][0] + path[1][1]
                        c, s_ = math.cos(math.radians(ayaw)), math.sin(math.radians(ayaw))
                        ax, ay = ax + off * c + off * s_, ay + off * s_ - off * c
                        ayaw += 90.0
                self.actor("R6_%s_%03d_%s" % (name, serial[0], "s" if sgn > 0 else "n"),
                           "Cover/DomBlocks" if k["group"] == "coverH" else "Cover/DomCover", R6 + "BP_Dom" + name, ax, ay, ayaw, z=z)
                for poly in polys:
                    self.masses.append([(px * sgn, py) for px, py in poly])
                    cx, cy = centroid(poly)
                    self.claims.append((cx * sgn, cy, max(math.hypot(px - cx, py - cy) for px, py in poly) + 60.0))
            serial[0] += 1
            counts[name] = counts.get(name, 0) + 2

        def group(entries, x, y, yaw, vehicle, need=1, attach=None, sway=0.0):
            """Place a group: its first piece must fit; another that does not fit, or that neither joins its mates nor
            leaves a doorway, is left out. Returns the number of pieces placed (south half) and the reason if none."""
            c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            done = []
            for i, (name, lx, ly, turn) in enumerate(entries):
                lx, turn = lx + jit.uniform(-sway, sway) * 3.0, turn + jit.uniform(-sway, sway)
                px, py, pyaw = x + lx * c - ly * s_, y + lx * s_ + ly * c, yaw + turn
                why = fits(name, px, py, pyaw, vehicle, attach if i == 0 else None)
                polys = shape(name, px, py, pyaw)[0]
                if not why and any(40.0 < gap(polys, q[4]) < R6_DOOR - 85.0 for q in done):
                    why = "mate"
                if why:
                    if i == 0:
                        return 0, why
                    continue
                done.append((name, px, py, pyaw, polys))
            if len(done) < need:
                return 0, "alone"
            for name, px, py, pyaw, polys in done:
                emit(name, px, py, pyaw, polys)
            anchors.append((x, y))
            return len(done), ""

        def line(seq):
            """Pieces in one line along the frame's Y, from 0 on: names and the gaps between them."""
            items, pos = [], 0.0
            for e in seq:
                if not isinstance(e, str):
                    pos += e
                    continue
                path = kit["SM_Dom" + e]["path_cm"]
                lo, hi = path[0][1], path[1][1]
                items.append((e, -path[0][0], pos - lo, 0.0))           # its first leg lies on the line
                pos += hi - lo
            return items

        def to_wall(x, y, dx, dy, reach=4000.0):
            for k in range(0, int(reach), 10):
                if self.solid_near(x + dx * k, y + dy * k, 0.0):
                    return x + dx * k, y + dy * k
            return None

        def partition(rect, axis, station, key, flip):
            """A broken partition wall across a room: it starts in the wall on one side and ends free."""
            x0, x1, y0, y1 = [v * m for v in rect]
            why = "no wall"
            for shift in (0.0, 150.0, -150.0, 300.0, -300.0, 450.0, -450.0, 600.0, -600.0):
                for side in ((1.0, -1.0) if flip else (-1.0, 1.0)):
                    if axis == "y":                         # the room runs west - east: the wall runs north - south
                        px, py, d = (x0 + x1) / 2.0, station * m + shift, (side, 0.0)
                    else:
                        px, py, d = station * m + shift, (y0 + y1) / 2.0, (0.0, side)
                    hit = to_wall(px, py, -d[0], -d[1])
                    if hit is None or math.hypot(hit[0] - px, hit[1] - py) > max(x1 - x0, y1 - y0):
                        continue
                    yaw = math.degrees(math.atan2(-d[0], d[1]))         # the frame's Y points along d
                    n, why = group(line(R6_WALLS[key]), hit[0] - d[0] * 8.0, hit[1] - d[1] * 8.0, yaw, False, need=2, attach=hit,
                                   sway=3.0)
                    if n:
                        return n, ""
            return 0, why

        # ---- the very large pieces first: they need the most room; each takes the free spot nearest its mark ----------
        for key, bx, by, byaw in R6_BLOCKS:
            spots = sorted(((i * 200.0, j * 200.0) for i in range(-20, 21) for j in range(-20, 21)), key=lambda p: math.hypot(*p))
            why = ""
            for ox, oy in spots:
                n, why = group(R6_GROUPS[key], bx * m + ox, by * m + oy, byaw, True)
                if n:
                    break
            else:
                skipped.append("%s %d,%d: %s" % (key, bx, by, why))
        # ---- the rooms: partition walls, then debris between them ---------------------------------------------------------
        order = 0
        for label, x0, x1, y0, y1, axis, walls, want, pool, vehicle, apart in R6_ROOMS:
            rng = random.Random("round6:" + label)
            got, pieces, reasons = 0, 0, {}
            for i, (station, key) in enumerate(walls):
                n, why = partition((x0, x1, y0, y1), axis, station, key, i % 2 == 1)
                pieces += n
                if not n:
                    skipped.append("%s: wall at %d (%s)" % (label, station, why))
            n_walls = sum(1 for _ in walls)
            cand = [(x0 * m + 200.0 + 300.0 * i + rng.uniform(-110, 110), y0 * m + 200.0 + 300.0 * j + rng.uniform(-110, 110))
                    for i in range(int(((x1 - x0) * m - 400.0) // 300.0) + 1) for j in range(int(((y1 - y0) * m - 400.0) // 300.0) + 1)]
            rng.shuffle(cand)
            for x, y in cand:
                if got >= want:
                    break
                if any(math.hypot(x - ax, y - ay) < apart * m for ax, ay in anchors):
                    continue
                key = pool[(order + got) % len(pool)]
                tall = kit["SM_Dom" + R6_GROUPS[key][0][0]]["cover"] == "high"
                # tall pieces run north - south (they hide least from the camera); low ones lie any way, mostly with the walls
                yaws = [rng.choice((90.0, 270.0)) + rng.uniform(-12, 12)] if tall else \
                    [rng.choice((0.0, 90.0, 180.0, 270.0)) + rng.uniform(-14, 14), rng.uniform(0, 360)]
                for yaw in yaws:
                    n, why = group(R6_GROUPS[key], x, y, yaw, vehicle, need=min(2, len(R6_GROUPS[key])), sway=2.0)
                    if n:
                        got, pieces = got + 1, pieces + n
                        break
                    reasons[why] = reasons.get(why, 0) + 1
            order += got
            rooms[label] = (n_walls, got, pieces)
            if got < want:
                skipped.append("%s: %d of %d groups (%s)" % (label, got, want, ", ".join("%s %d" % kv for kv in sorted(reasons.items()))))
        self.r6_counts, self.r6_rooms, self.r6_skipped = counts, rooms, skipped

    def build_masses(self):
        for r in self.spec["regions"]:
            if r["kind"] != "rock":
                continue
            poly = poly_of(r)
            xs, ys = [p[0] for p in poly], [p[1] for p in poly]
            x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
            cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
            box = [(x0, y0), (x0, y1), (x1, y1), (x1, y0)]
            rng = random.Random("mass:" + r["id"].rsplit("_", 1)[0])
            look = r.get("look")
            if look == "vault":
                long_x = (x1 - x0) >= (y1 - y0)
                long_, short = (x1 - x0, y1 - y0) if long_x else (y1 - y0, x1 - x0)
                n = max(1, int(round(long_ / 1150.0)))
                seg = long_ / n
                for k in range(n):
                    c = -long_ / 2 + seg * (k + 0.5)
                    px, py = (cx + c, cy) if long_x else (cx, cy + c)
                    self.add(DOM + rng.choice(("VaultHeap_A", "VaultHeap_B")), px, py,
                             (0.0 if long_x else 90.0) + rng.choice((0.0, 180.0)), seg / 1010.0, short / 830.0,
                             rng.uniform(0.85, 1.2), dz=-15.0)
                self.masses.append(box)
                self.navbox(x0, cy, x1, cy, (y1 - y0) / 2)
            elif look == "pier":
                # round 4: the crossing piers are great columns on the old pier footing
                s = (x1 - x0)
                self.add(DOM + "Pier_H04", cx, cy, 0.0, s / 400.0, s / 400.0, 0.45)
                self.actor("CrossingColumn_%s" % r["id"], "Church/Columns", COLBP + ("A" if cx > 0 or s > 700 else "B"),
                           cx, cy, 0.0, scale=[1.0, 1.0, 1.1 if s > 700 else 1.0], dz=120.0)
                self.columns.append((cx, cy, "A"))
                self.masses.append(box)
                self.navbox(x0, cy, x1, cy, (y1 - y0) / 2)
            elif look == "ruin_hard":
                self.box_room(rng, x0 + 60, x1 - 60, y0 + 60, y1 - 60, 9, 4, r["id"])
            elif look == "chapel":
                self.box_room(rng, x0 + 60, x1 - 60, y0 + 60, y1 - 60, 6, 3, r["id"])
                self.add(DOM + "Tomb", cx, cy, 90.0, 1.2, 1.2, 1.2)
            elif look == "altar":
                self.add(DOM + "Altar", cx, cy + 20.0, 90.0, 1.5, 1.5, 1.5)
                self.masses.append(box)
                self.navbox(x0, cy, x1, cy, (y1 - y0) / 2)
            elif look == "rubble":
                a, b = (x0, cy), (x1, cy)
                rr = random.Random("tip")
                self.modules(rr, a, (1.0, 0.0), 0.0, x1 - x0, "rubble", 2, (False, False))
                self.runs.append((a[0], a[1], b[0], b[1], 150.0))
                self.navbox(a[0], a[1], b[0], b[1], 160.0)
            else:
                self.issues.append("rock region %s has no builder (look %s)" % (r["id"], look))

    def choir_edge(self):
        """Retaining wall round the raised choir and the round 4 terraces, open at the stairs; the stairs."""
        poly = poly_of(self.regions["choir"])
        edges = [(p, q, True, 0.0, CHOIR_Z) for p, q in zip(poly, poly[1:] + poly[:1])]
        for t in self.terraces:
            edges += t["edges"]
        for p, q, retained, lo, hi in edges:
            ln = math.hypot(q[0] - p[0], q[1] - p[1])
            if ln < 30.0 or not retained:
                continue
            u = ((q[0] - p[0]) / ln, (q[1] - p[1]) / ln)
            cuts = []
            for s in self.stairs:
                t = (s["top"][0] - p[0]) * u[0] + (s["top"][1] - p[1]) * u[1]
                d = abs(-(s["top"][0] - p[0]) * u[1] + (s["top"][1] - p[1]) * u[0])
                if d < 60.0 and -165.0 < t < ln + 165.0:
                    cuts.append((max(0.0, t - 165.0), min(ln, t + 165.0)))
            cuts.sort()
            s0, solid = 0.0, []
            for a, b in cuts:
                if a - s0 > 30.0:
                    solid.append((s0, a))
                s0 = max(s0, b)
            if ln - s0 > 30.0:
                solid.append((s0, ln))
            yaw = math.degrees(math.atan2(u[1], u[0]))
            for a, b in solid:
                n = max(1, int(round((b - a) / MOD)))
                step = (b - a) / n
                for k in range(n):
                    x, y = p[0] + u[0] * (a + k * step), p[1] + u[1] * (a + k * step)
                    self.add(DOM + "Retain", x, y, yaw, step / MOD, 1.0, (hi - lo) / CHOIR_Z, z=lo)
                pa = (p[0] + u[0] * a, p[1] + u[1] * a)
                pb = (p[0] + u[0] * b, p[1] + u[1] * b)
                self.runs.append((pa[0], pa[1], pb[0], pb[1], 45.0))
                self.navbox(pa[0], pa[1], pb[0], pb[1], 55.0, z0=lo - 250.0, z1=hi + 360.0)
        for s in self.stairs:
            (tx, ty), (dx, dy) = s["top"], s["dir"]
            self.add(DOM + "Stair", tx, ty, math.degrees(math.atan2(dy, dx)), 1.0, 1.0,
                     (s["z"] - s["base"]) / CHOIR_Z, z=s["z"])
            for side in (-1.0, 1.0):                        # the cheeks: the stair is 2.2 m clear
                ax, ay = tx - dy * side * 135.0, ty + dx * side * 135.0
                bx, by = ax + dx * (STAIR_RUN + 90.0), ay + dy * (STAIR_RUN + 90.0)
                self.runs.append((ax, ay, bx, by, 25.0))
                self.navbox(ax - dx * 40.0, ay - dy * 40.0, bx, by, 30.0, z0=s["base"] - 250.0, z1=s["z"] + 360.0)

    # ---- roads --------------------------------------------------------------------------------------------------
    @staticmethod
    def smooth_line(pts, radius=1400.0, step=1200.0):
        pts = [tuple(map(float, p)) for p in pts]
        out = [pts[0]]
        for i in range(1, len(pts) - 1):
            a, b, c = pts[i - 1], pts[i], pts[i + 1]
            l1, l2 = math.hypot(b[0] - a[0], b[1] - a[1]), math.hypot(c[0] - b[0], c[1] - b[1])
            t = min(radius, 0.45 * l1, 0.45 * l2)
            p1 = (b[0] + (a[0] - b[0]) * t / l1, b[1] + (a[1] - b[1]) * t / l1)
            p2 = (b[0] + (c[0] - b[0]) * t / l2, b[1] + (c[1] - b[1]) * t / l2)
            for k in range(6):
                s = k / 5.0
                out.append(((1 - s) ** 2 * p1[0] + 2 * s * (1 - s) * b[0] + s * s * p2[0],
                            (1 - s) ** 2 * p1[1] + 2 * s * (1 - s) * b[1] + s * s * p2[1]))
        out.append(pts[-1])
        dense = [out[0]]
        for a, b in zip(out, out[1:]):
            ln = math.hypot(b[0] - a[0], b[1] - a[1])
            n = max(1, int(round(ln / step)))
            for k in range(1, n + 1):
                dense.append((a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n))
        return dense

    def build_lanes(self):
        self.road_d = np.full(SHAPE, 1e9)
        self.road_lines = []
        sx, sy = self.at("supply_point")
        for p in self.spec["paths"]:
            if p["kind"] not in ("road", "track"):
                continue
            pts = [tuple(q) for q in p["points"]]
            if p["id"].startswith("braut"):                 # the supply road ends at the crane's loading side
                ex, ey = pts[-1]
                px, py = pts[-2]
                ln = math.hypot(ex - px, ey - py)
                pts[-1] = (ex - (ex - px) / ln * 1500.0, ey - (ey - py) / ln * 1500.0)
            line = self.smooth_line(pts)
            width = float(p["width"])
            self.road_lines.append((line, width, p["kind"]))
            self.road_d = np.minimum(self.road_d, self.dist_line(line) - width / 2.0)
            # round 3 (owner, 2026-12-09): no sett roads inside a church. The nave axis keeps a strip of the old
            # tile floor; every other lane is a trampled rubble path (same routes). The rubble atlas fades out over
            # its outer third, so its ribbon is laid wider than the old sett lane.
            road = p["kind"] == "road"
            stem = p["id"].rsplit("_", 1)[0] if p["id"].endswith(("_s", "_n")) else p["id"]
            if stem in TILE_LANES or p["id"] in TILE_LANES:
                kind, lane_w = "tile", width - 100.0
            elif stem == "braut":                           # a footpath now: it runs through the collapsed portal
                kind, lane_w = "rubble", 850.0
            else:
                kind, lane_w = "rubble", (width + 150.0 if road else width)
            offset = 23.0 if width >= 1400 else 20.0 if width >= 1200 else 17.0 if road else 14.0
            if kind == "tile":
                offset += 4.0                               # the tile strip lies over the rubble paths that meet it
            self.lanes.append({"name": p["id"], "kind": kind, "width": lane_w,
                               "offset": offset, "points": [[round(a, 1), round(b, 1)] for a, b in line]})

    def road_clear(self, x, y, extra=0.0):
        r = int(round((SIZE / 2.0 - x) / QUAD_CM))
        c = int(round((y + SIZE / 2.0) / QUAD_CM))
        if not (0 <= r < V and 0 <= c < V):
            return True
        return self.road_d[r, c] > extra

    # ---- dressing -----------------------------------------------------------------------------------------------
    def free(self, x, y, r, road=300.0, gates=True):
        """A prop of radius r may stand here: off the roads, the openings, the nodes and the other props."""
        if not self.road_clear(x, y, road + r):
            return False
        for cx, cy, cr in self.claims:
            if (x - cx) ** 2 + (y - cy) ** 2 < (r + cr) ** 2:
                return False
        if gates:
            for g in self.gate_pts:
                if (x - g[0]) ** 2 + (y - g[1]) ** 2 < (r + g[2]) ** 2:
                    return False
        for x0, y0, x1, y1, hy in self.runs:
            ln2 = (x1 - x0) ** 2 + (y1 - y0) ** 2
            t = max(0.0, min(1.0, ((x - x0) * (x1 - x0) + (y - y0) * (y1 - y0)) / ln2)) if ln2 else 0.0
            if math.hypot(x - x0 - t * (x1 - x0), y - y0 - t * (y1 - y0)) < r + hy + 40.0:
                return False
        for poly in self.masses:
            cx, cy = centroid(poly)
            rad = max(math.hypot(px - cx, py - cy) for px, py in poly)
            if math.hypot(x - cx, y - cy) < rad + r:
                return False
        return True

    def prop(self, mesh, x, y, yaw, scale, r, twin_mesh=None, dz=0.0, block=True):
        """A set piece of the south half and its north twin (optionally another mesh)."""
        for sgn, m in ((1.0, mesh), (-1.0, twin_mesh or mesh)):
            px = x * sgn
            self.add(DOM + m if not m.startswith("/") else m, px, y, yaw if sgn > 0 else 180.0 - yaw, scale, scale, scale,
                     dz=dz)
            if block:
                self.discs.append((px, y, r))
                self.navbox(px - r * 0.85, y, px + r * 0.85, y, r * 0.85, z1=1200.0)
            self.claims.append((px, y, r + 150.0))

    def set_pieces(self):
        m = 100.0
        kx, ky = self.at("kanzel_s")
        self.prop("Kanzel", kx, ky, 0.0, 1.0, 150.0, twin_mesh="Tomb")
        for k in range(4):
            self.prop("Tomb", -60.0 * m, (-157.0 + 4.6 * k) * m, 90.0 + (7.0 if k == 2 else 0.0), 1.0, 160.0)
        self.prop("Rose", -150.0 * m, -208.5 * m, 20.0, 1.0, 340.0)
        self.prop("Kanzel", -118.0 * m, (gen.chap_c(0) + 12.0) * m, 0.0, 0.7, 120.0)          # Taufkapelle: the font
        self.prop("Tomb", -118.0 * m, (gen.chap_c(4) + 12.0) * m, 90.0, 1.1, 170.0)           # Sakristei
        self.prop("Bell", -56.0 * m, -240.0 * m, 35.0, 1.0, 190.0)
        self.prop("Bell", -67.5 * m, -227.5 * m, 200.0, 0.8, 160.0)
        # on the axis: one piece each side of it, so the mirror holds
        self.prop("OrganPipes", -9.5 * m, -293.0 * m, 80.0, 1.0, 380.0)
        self.prop("Altar", -0.01, 226.0 * m, 90.0, 2.0, 0.0, block=False)                     # the Hochaltar (twin = itself)
        self.inst.pop()                                                                       # drop the twin copy
        self.masses.append([(-720.0, 22180.0), (-720.0, 23380.0), (720.0, 23380.0), (720.0, 22180.0)])
        self.navbox(-720.0, 22780.0, 720.0, 22780.0, 600.0, z1=1400.0)

    def roof_debris(self):
        """Round 4: recognisable pieces of the fallen roof. A big piece blocks like a wall run; none lies within
        4.5 m of anything else that blocks, so every class still gets round it."""
        kit = self.r4.get("meshes", {})
        self.roof_count = 0
        for ri, (rect, names, count) in enumerate(ROOF_ROOMS):
            rng = random.Random("roof:%d" % ri)
            x0, x1, y0, y1 = [v * 100.0 for v in rect]
            placed = 0
            for attempt in range(count * 40):
                if placed == count:
                    break
                name = names[placed % len(names)]
                size = ROOF[name]
                k = kit.get("SM_Dom_" + name, {})
                if size and "footprint_cm" in k:
                    size = (float(k["footprint_cm"][0]), float(k["footprint_cm"][1]))
                x, y, yaw = rng.uniform(x0, x1), rng.uniform(y0, y1), rng.uniform(0.0, 360.0)
                rad = (size[0] / 2.0) if size else 90.0
                if size:                                    # a big piece lies roughly along its room
                    yaw = (90.0 if (y1 - y0) > (x1 - x0) else 0.0) + rng.uniform(-28.0, 28.0) + rng.choice((0.0, 180.0))
                    ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
                    half = max(size[0] / 2.0 - size[1] / 2.0, 10.0)
                    pts = [(x + ca * half * f, y + sa * half * f) for f in (-1.0, -0.5, 0.0, 0.5, 1.0)]
                    if not all(self.free(qx, qy, size[1] / 2.0 + 330.0, road=-180.0) for qx, qy in pts):
                        continue
                elif not self.free(x, y, rad + 60.0, road=40.0):
                    continue
                if any(self.in_poly(x, y, t["poly"]) != self.in_poly(x + ox, y + oy, t["poly"]) for t in self.terraces
                       for ox, oy in ((rad, 0), (-rad, 0), (0, rad), (0, -rad))):
                    continue                                # not across a terrace edge
                sc = rng.uniform(0.92, 1.1)
                for sgn in (1.0, -1.0):
                    px, pyaw = x * sgn, (yaw if sgn > 0 else 180.0 - yaw)
                    self.add(R4 + name, px, y, pyaw, sc, sc, sc, dz=-6.0, collision=bool(size))
                    if size:
                        a = math.radians(pyaw)
                        hl, hy = size[0] * sc / 2.0 - size[1] * sc / 2.0, size[1] * sc / 2.0 * 0.85
                        hl = max(hl, 10.0)
                        ax, ay = px - math.cos(a) * hl, y - math.sin(a) * hl
                        bx, by = px + math.cos(a) * hl, y + math.sin(a) * hl
                        self.run_h[len(self.runs)] = 220.0
                        self.runs.append((ax, ay, bx, by, hy))
                        self.navbox(ax, ay, bx, by, hy + 10.0, z1=900.0)
                    self.claims.append((px, y, rad + 200.0))
                    self.decal(rng, RUB + RUBN[6 if "Slab" in name else 8 if "Truss" in name else 14], px + rng.uniform(-200, 200),
                               y + rng.uniform(-200, 200), rad * 2.6, "roof", sort=3, color=self.rub_color(rng))
                placed += 1
                self.roof_count += 2
            if placed < count:
                print("roof room %d: %d of %d pieces fit" % (ri, placed, count))

    def window_light(self):
        """Round 4: every shaft of coloured light starts at a stained-glass window. Only a window whose outer face
        looks into the low evening light throws one; the others stand dark."""
        kit = self.r4.get("meshes", {})
        a = math.radians(LIGHT_YAW)
        el = math.radians(BEAM_EL)
        d = (math.cos(a), math.sin(a))
        rng = random.Random("windows")
        lit = 0
        for wdw in self.windows:
            k = kit.get("SM_Dom_" + wdw["name"], {})
            g = k.get("window", {})
            big = "H24" in wdw["name"]
            centre = g.get("glass_centre_cm", (250.0, 1100.0 if big else 780.0))
            along = float(centre[0]) * wdw["sx"]
            gz_ = float(centre[1]) * wdw["sz"]
            gw = float(g.get("glass_width_cm", 320.0)) * wdw["sx"]
            gh = float(g.get("glass_height_cm", 1500.0 if big else 900.0)) * wdw["sz"]
            col = [float(c) for c in g.get("dominant_rgb_linear", (1.0, 0.1, 0.1))]
            top = max(col) or 1.0
            col = [min(1.0, c / top * 0.92 + 0.08) for c in col]       # the glass colour, at full strength for light
            u = wdw["u"]
            cx, cy = wdw["x"] + u[0] * along, wdw["y"] + u[1] * along
            base = self.z(cx, cy)
            outside_up = not gen.inside_church((cx - d[0] * 450.0, cy - d[1] * 450.0))
            inside_down = gen.inside_church((cx + d[0] * 450.0, cy + d[1] * 450.0))
            for side in (-1.0, 1.0):                        # fallen glass at the wall foot, both faces
                sx_, sy_ = cx - u[1] * side * rng.uniform(150.0, 260.0), cy + u[0] * side * rng.uniform(150.0, 260.0)
                self.add(R4 + rng.choice(("GlassShards_A", "GlassShards_B")), sx_, sy_, rng.uniform(0, 360), 1.0, 1.0, 1.0,
                         dz=3.0, collision=False)
            if not (outside_up and inside_down):
                self.inst[wdw["idx"]]["mat"] = "slot:Glass=" + MAP_PATH + "/MI_DOM_GlassDark"
                continue
            # walk the beam down from the middle of the glass until it meets the floor or a standing wall
            z0 = base + gz_
            t, foot = 0.0, None
            while t < 4000.0:
                t += 25.0
                x, y = cx + d[0] * math.cos(el) * t, cy + d[1] * math.cos(el) * t
                z = z0 - math.sin(el) * t
                if z <= self.z(x, y) + 8.0:
                    foot = (x, y, self.z(x, y) + 8.0)
                    break
                hit = False
                if t > 200.0:
                    for i, (x0, y0, x1, y1, hy) in enumerate(self.runs):
                        ln2 = (x1 - x0) ** 2 + (y1 - y0) ** 2
                        tt = max(0.0, min(1.0, ((x - x0) * (x1 - x0) + (y - y0) * (y1 - y0)) / ln2)) if ln2 else 0.0
                        if math.hypot(x - x0 - tt * (x1 - x0), y - y0 - tt * (y1 - y0)) < hy and \
                                z < self.z(x, y) + self.run_h.get(i, 280.0):
                            hit = True
                            break
                if hit:
                    foot = (x, y, z)
                    break
            if foot is None or t < 450.0:
                self.inst[wdw["idx"]]["mat"] = "slot:Glass=" + MAP_PATH + "/MI_DOM_GlassDark"
                continue
            self.shafts.append({"g": [round(cx, 1), round(cy, 1), round(z0, 1)], "f": [round(v, 1) for v in foot],
                                "w": round(gw, 1), "h": round(gh, 1), "col": [round(c, 3) for c in col],
                                "floor": bool(foot[2] <= self.z(foot[0], foot[1]) + 9.0)})
            lit += 1
        self.lit_windows = lit

    def gameplay_claims(self):
        self.gate_pts = [(g[1], g[2], max(260.0, g[3] + 200.0)) for g in self.gate_table()]
        self.game_claims = []
        for f in self.spec["features"]:
            if f["kind"] == "resource":
                self.claims.append((f["at"][0], f["at"][1], 2300.0))
            elif f["kind"] == "capture":
                self.claims.append((f["at"][0], f["at"][1], 1500.0 if f["id"] != "supply_point" else 2600.0))
            elif f["kind"] == "player_start":
                self.claims.append((f["at"][0], f["at"][1], 7000.0))
        for s in self.stairs:
            (tx, ty), (dx, dy) = s["top"], s["dir"]
            self.claims.append((tx + dx * 500.0, ty + dy * 500.0, 700.0))
            self.claims.append((tx - dx * 300.0, ty - dy * 300.0, 400.0))
        self.game_claims = list(self.claims)

    def scatter(self, seed, poly, spacing, jitter=0.4):
        """Jittered grid points inside a polygon, south half only (x < 0)."""
        rng = random.Random(seed)
        xs, ys = [p[0] for p in poly], [p[1] for p in poly]
        out = []
        x = min(xs) + spacing / 2
        while x < max(xs):
            y = min(ys) + spacing / 2
            while y < max(ys):
                px, py = x + rng.uniform(-jitter, jitter) * spacing, y + rng.uniform(-jitter, jitter) * spacing
                if px < -150.0 and self.in_poly(px, py, poly):
                    out.append((px, py))
                y += spacing
            x += spacing
        return out, rng

    def heaps(self):
        """Destructible rubble heaps as cover in the infantry rooms (aisles, chapels, transept aisles)."""
        n = 0
        for r in self.spec["regions"]:
            if r.get("look") != "aisle" or not r["id"].endswith("_s"):
                continue
            pts, rng = self.scatter("heaps:" + r["id"], poly_of(r), 1700.0)
            for x, y in pts:
                if rng.random() < 0.3 or not self.free(x, y, 330.0, road=350.0):
                    continue
                key = rng.choice(["Brick", "Block", "Concrete_A", "Concrete_B", "Concrete_C", "Collapse_S", "Collapse_S"])
                yaw, s, tint = rng.uniform(0, 360), rng.uniform(0.85, 1.15), rng.randrange(4)
                for sgn in (1.0, -1.0):
                    self.actor("Heap_%s_%03d_%s" % (key, n, "S" if sgn > 0 else "N"), "Cover/Heaps", HEAP + key, x * sgn, y,
                               yaw if sgn > 0 else 180.0 - yaw, scale=s, dz=-5.0, extra={"tint": tint})
                    self.discs.append((x * sgn, y, 300.0))
                    self.claims.append((x * sgn, y, 420.0))
                n += 1
        self.heap_count = n * 2

    def chunks(self):
        rng = random.Random("chunks")
        m = self.look_mask("aisle", "graves") & self.church
        rows, cols = np.nonzero(m[V // 2:, :])                 # the south half (x < 0) only: the north half is its mirror
        idx = rng.sample(range(len(rows)), min(len(rows), 2600))
        for i in idx:
            x = SIZE / 2.0 - (rows[i] + V // 2) * QUAD_CM + rng.uniform(-50, 50)
            y = -SIZE / 2.0 + cols[i] * QUAD_CM + rng.uniform(-50, 50)
            if x > -30.0 or not self.road_clear(x, y, 80.0):
                continue
            mesh, yaw, sc = rng.choice(CHUNKS), rng.uniform(0, 360), rng.uniform(0.8, 1.9)
            for sgn in (1.0, -1.0):
                self.add(mesh, x * sgn, y, yaw if sgn > 0 else 180.0 - yaw, sc, sc, sc, dz=-6.0, collision=False)

    def slabs(self):
        """Flagstone floor where the church is cleared: the crossings, the choir, the cross hall, with slabs missing."""
        rng = random.Random("slabs")
        best = self.look_mask("floor_crossing", "choir")
        m = best | (self.church & ~self.look_mask("aisle", "crater"))
        gone = fbm(31, 1800.0, 2)
        n = 0
        x = -201.0 - 402.0 * 73                               # the last column ends on the axis: no overlap with its twin
        while x < 0.0:
            y = -30200.0
            while y < 30400.0:
                r, c = int(round((SIZE / 2.0 - x) / QUAD_CM)), int(round((y + SIZE / 2.0) / QUAD_CM))
                if m[r, c] and gone[r, c] < (0.56 if best[r, c] else 0.47) and self.road_clear(x, y, 230.0) and                         rng.random() < 0.93:
                    ok = all((x - cx) ** 2 + (y - cy) ** 2 > (cr * 0.5) ** 2 for cx, cy, cr in self.game_claims)
                    if ok and self.slab_ok(x, y):
                        yaw = rng.choice((0.0, 180.0)) + rng.uniform(-1.5, 1.5)
                        for sgn in (1.0, -1.0):
                            self.add(SLAB, x * sgn, y, yaw if sgn > 0 else 180.0 - yaw, 1.0, 1.0, 1.0, dz=-3.0, collision=False)
                        n += 2
                y += 462.0
            x += 402.0
        self.slab_count = n

    def slab_ok(self, x, y):
        """A slab's four corners stand on level ground of one height (not on a stair, a crater or the choir edge)."""
        zs = [self.z(x + dx, y + dy) for dx in (-200.0, 200.0) for dy in (-230.0, 230.0)]
        return max(zs) - min(zs) < 14.0

    def graves(self):
        rng = random.Random("graves")
        poly = poly_of(self.regions["friedhof_s"])
        n = 0
        x = -30200.0
        while x < -300.0:
            if int((x + 30200.0) / 360.0) % 6 == 5:          # a path between every five rows
                x += 360.0
                continue
            y = 18500.0
            while y < 30300.0:
                if int((y - 18500.0) / 210.0) % 9 != 8 and rng.random() < 0.72 and self.in_poly(x, y, poly) and \
                        not gen.inside_church((x + 200.0, y - 250.0)) and not gen.inside_church((x, y)) and \
                        self.free(x, y, 60.0, road=150.0, gates=True):
                    mesh = rng.choice(STONES)
                    yaw = 90.0 + rng.gauss(0.0, 9.0)
                    pitch, roll = rng.gauss(0.0, 5.0), rng.gauss(0.0, 5.0)
                    if rng.random() < 0.08:
                        pitch = rng.choice((-70.0, 75.0))
                    for sgn in (1.0, -1.0):
                        self.add(mesh, x * sgn, y, yaw if sgn > 0 else 180.0 - yaw, 1.0, 1.0, 1.0, dz=-4.0, pitch=pitch,
                                 roll=roll * sgn, collision=False, mat=CH + "MI_Church_GraveStone")
                    n += 2
                y += 210.0
            x += 360.0
        self.grave_count = n

    def trees(self):
        n = 0
        for rid, spacing in (("court_s", 2600.0), ("friedhof_s", 3000.0)):
            pts, rng = self.scatter("trees:" + rid, poly_of(self.regions[rid]), spacing)
            for x, y in pts:
                if rng.random() < 0.35 or gen.inside_church((x, y)) or not self.free(x, y, 160.0, road=350.0):
                    continue
                bp = DEST + ("BP_Scorch_Dest_DeadWillow" if rng.random() < 0.25 else "BP_Scorch_Dest_DeadTree")
                yaw, s = rng.uniform(0, 360), rng.uniform(0.58, 0.85)
                for sgn in (1.0, -1.0):
                    self.actor("Tree_%03d_%s" % (n, "S" if sgn > 0 else "N"), "Trees", bp, x * sgn, y,
                               yaw if sgn > 0 else 180.0 - yaw, scale=s, dz=-10.0)
                    self.claims.append((x * sgn, y, 200.0))
                n += 1
        self.tree_count = n * 2

    def wrecks(self):
        rng = random.Random("wrecks")
        spots = [(-18000.0, -23400.0, 0), (-19000.0, 2200.0, 1), (-2100.0, -19500.0, 2), (-1900.0, 9500.0, 3),
                 (-19600.0, 21200.0, 1), (-14400.0, -12000.0, 0)]
        self.wreck_count = 0
        for k, (x0, y0, w) in enumerate(spots):
            spot = None
            for ring in range(0, 1300, 100):                  # nearest free place within 12 m
                for a in range(0, 360, 30):
                    x, y = x0 + ring * math.cos(math.radians(a)), y0 + ring * math.sin(math.radians(a))
                    if x < -500.0 and self.free(x, y, 380.0, road=150.0):
                        spot = (x, y)
                        break
                if spot:
                    break
            if not spot:
                continue
            yaw = rng.uniform(0, 360)
            for sgn in (1.0, -1.0):
                self.actor("Wreck_%d_%s" % (k, "S" if sgn > 0 else "N"), "Wrecks", DEST + WRECKS[w], spot[0] * sgn, spot[1],
                           yaw if sgn > 0 else 180.0 - yaw)
                self.discs.append((spot[0] * sgn, spot[1], 330.0))
                self.claims.append((spot[0] * sgn, spot[1], 520.0))
            self.wreck_count += 2

    def crater_decals(self):
        rng = random.Random("craters")
        for cx, cy, rad, rid in self.craters:
            self.decal(rng, rng.choice(CRATER_DECALS), cx, cy, rad * 2.5, "crater", sort=2)
        pts, rng = self.scatter("scorch", [(-30600, -30600), (-30600, 30600), (0, 30600), (0, -30600)], 3300.0)
        for x, y in pts:
            if rng.random() < 0.55:
                continue
            mat = rng.choice(CRATER_DECALS) if rng.random() < 0.5 else RUB + RUBN[rng.choice((4, 9, 8, 15, 6, 7))]
            size, yaw = rng.uniform(450.0, 900.0), rng.uniform(0, 360)
            color = self.rub_color(rng) if mat.startswith(RUB) else None
            for sgn in (1.0, -1.0):
                self.decal(rng, mat, x * sgn, y, size, "scatter", yaw=yaw if sgn > 0 else 180.0 - yaw, sort=2, color=color)

    def backdrop(self):
        """Ruins in the camera margin (instanced, no collision)."""
        rng = random.Random("backdrop")
        self.backdrop_list = []
        v = -39500.0
        while v <= 39500.0:
            for edge in range(4):
                for depth in (1500.0, 4300.0, 7000.0):
                    if rng.random() < 0.3:
                        continue
                    d = HALF + depth + rng.uniform(-500.0, 500.0)
                    t = v + rng.uniform(-700.0, 700.0)
                    x, y = ((-d, t), (d, t), (t, -d), (t, d))[edge]
                    if abs(x) > SIZE / 2 - 600.0 or abs(y) > SIZE / 2 - 600.0:
                        continue
                    self.backdrop_list.append({"piece": rng.choice(BACKDROP), "x": round(x, 1), "y": round(y, 1),
                                               "z": round(self.z(x, y) - 30.0, 1),
                                               "yaw": rng.choice((0.0, 90.0, 180.0, 270.0)) + rng.uniform(-8.0, 8.0)})
            v += 2400.0

    def build_dress(self):
        self.build_lanes()
        self.walls()
        self.build_masses()
        self.build_collapses()
        self.choir_edge()
        self.gameplay_claims()
        self.breach_dressing()
        self.set_pieces()
        self.roof_debris()
        self.window_light()
        self.wrecks()
        self.heaps()
        self.trees()
        self.graves()
        self.slabs()
        self.chunks()
        self.crater_decals()
        self.ritual()
        self.round5()
        self.round6()
        self.clocktower()
        self.backdrop()

    def clocktower(self):
        """The split choir tower (BP_DOM_ClockTower, Source/Docs/Environment/BellTower.md) in the east end of the apse,
        on the map axis. The two axial ring-wall modules, the axial buttress and the litter inside its walls give way;
        the next wall modules end inside its masonry. Floor slabs and the border bank stay. The tower's own null boxes
        shape the navmesh (symmetric north / south)."""
        x0, x1, y0, y1 = CLOCKTOWER_KEEP_OUT
        keep = ("FloorSlab", "Dom_Bank_")
        before = len(self.inst)
        self.inst = [e for e in self.inst if not (x0 <= e["x"] <= x1 and y0 <= e["y"] <= y1)
                     or any(k in e["mesh"] for k in keep)]
        cx, cy = CLOCKTOWER_AT
        ground = min(self.z(cx + dx, cy + dy) for dx in (-450.0, 0.0, 450.0) for dy in (-450.0, 0.0, 450.0))
        self.actor("ClockTower", "Church/ClockTower", CLOCKTOWER_BP, cx, cy, 0.0, z=ground - 10.0)
        self.clocktower_removed = before - len(self.inst)

    # ---- paint --------------------------------------------------------------------------------------------------
    def build_layers(self):
        n1, n2, n3 = fbm(21, 2600.0), fbm(22, 900.0, 2), fbm(23, 5200.0)
        W = {k: np.zeros(SHAPE) for k in LAYERS}
        # open rubble land and the margin
        W["BerlinRubble"] += 0.55 + 0.3 * (n1 - 0.5)
        W["BerlinAsh"] += 0.3 + 0.3 * (n2 - 0.5)
        W["BerlinScrub"] += 0.12 * smoothstep(0.5, 0.7, n3)

        def lay(mask, weights, soft=1.5):
            m = ndimage.gaussian_filter(mask.astype(float), soft)
            for k in LAYERS:
                W[k] *= (1.0 - m)
            for k, v in weights.items():
                W[k] += m * v

        lay(self.look_mask("park"), {"BerlinScrub": 0.5 + 0.3 * (n1 - 0.5), "BerlinMud": 0.22, "BerlinAsh": 0.28}, 3.0)
        lay(self.look_mask("graves"), {"BerlinScrub": 0.45 + 0.3 * (n2 - 0.5), "BerlinMud": 0.3, "BerlinAsh": 0.25}, 3.0)
        lay(self.look_mask("cobble"), {"BerlinCobble": 0.5, "BerlinAsh": 0.3, "BerlinRubble": 0.2})
        lay(self.look_mask("shelf"), {"BerlinAsh": 0.5, "BerlinCobble": 0.25, "BerlinRubble": 0.25}, 4.0)
        floor = self.church
        lay(floor, {"BerlinAsh": 0.42 + 0.25 * (n2 - 0.5), "BerlinCobble": 0.33 + 0.3 * (n1 - 0.5), "BerlinRubble": 0.25})
        lay(self.look_mask("aisle"), {"BerlinRubble": 0.58 + 0.25 * (n2 - 0.5), "BerlinAsh": 0.42})
        lay(self.look_mask("floor_crossing", "choir"), {"BerlinCobble": 0.55 + 0.2 * (n1 - 0.5), "BerlinAsh": 0.45})
        lay(self.road_d < 0.0, {"BerlinCobble": 0.6, "BerlinAsh": 0.4}, 1.0)
        lay(self.trench_d < 200.0, {"BerlinMud": 0.85, "BerlinAsh": 0.15}, 1.0)
        for cx, cy, rad, rid in self.craters:
            d = np.hypot(self.X - cx, self.Y - cy)
            lay(d < rad * 1.05, {"BerlinMud": 0.7, "BerlinAsh": 0.3}, 1.5)
        for f in self.spec["features"]:
            if f["kind"] == "resource" and f.get("resource") == "radixite" and f["id"] not in SKIP_NODES:
                d = np.hypot(self.X - f["at"][0], self.Y - f["at"][1])
                lay(d < 900.0, {"BerlinGlass": 0.6, "BerlinMud": 0.4}, 3.0)
        # rubble at the wall feet
        img = Image.new("L", (V, V), 0)
        dr = ImageDraw.Draw(img)
        for x0, y0, x1, y1, hy in self.runs:
            dr.line([((y0 + SIZE / 2.0) / QUAD_CM, (SIZE / 2.0 - x0) / QUAD_CM),
                     ((y1 + SIZE / 2.0) / QUAD_CM, (SIZE / 2.0 - x1) / QUAD_CM)], fill=1, width=3)
        foot = ndimage.gaussian_filter((np.asarray(img) > 0).astype(float), 2.2)
        foot = np.clip(foot * 2.2, 0.0, 0.75)
        for k in LAYERS:
            W[k] *= (1.0 - foot)
        W["BerlinRubble"] += foot
        tot = sum(np.clip(W[k], 0.0, None) for k in LAYERS)
        self.W = {}
        acc = np.zeros(SHAPE)
        for k in LAYERS[:-1]:
            w = np.round(sym(np.clip(W[k], 0.0, None) / tot) * 255.0)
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

        img = Image.new("L", (N, N), 0)
        dr = ImageDraw.Draw(img)
        for x0, y0, x1, y1, hy in self.runs:
            ln = math.hypot(x1 - x0, y1 - y0) or 1.0
            nx, ny = -(y1 - y0) / ln * hy, (x1 - x0) / ln * hy
            dr.polygon([px(x0 + nx, y0 + ny), px(x1 + nx, y1 + ny), px(x1 - nx, y1 - ny), px(x0 - nx, y0 - ny)], fill=1)
        for poly in self.masses:
            dr.polygon([px(x, y) for x, y in poly], fill=1)
        for x, y, r in self.discs:
            dr.ellipse([px(x + r, y - r), px(x - r, y + r)], fill=1)
        twin = np.asarray(img) > 0                            # everything that must mirror exactly
        for x, y, r in self.buttress_discs:
            dr.ellipse([px(x + r, y - r), px(x - r, y + r)], fill=1)
        blocked = np.asarray(img) > 0
        # slopes over the navmesh limit (the choir step, stair sides)
        lim = math.tan(math.radians(44.0)) * QUAD_CM
        ex = np.abs(self.Z[1:, :] - self.Z[:-1, :]) > lim       # per landscape quad: any edge over the nav slope
        ey = np.abs(self.Z[:, 1:] - self.Z[:, :-1]) > lim
        steep = ex[:, 1:] | ex[:, :-1] | ey[1:, :] | ey[:-1, :]
        qi = np.clip(((SIZE / 2.0 - (HALF - (np.arange(N) + 0.5) * C)) / QUAD_CM).astype(int), 0, V - 2)
        qj = np.clip((((-HALF + (np.arange(N) + 0.5) * C) + SIZE / 2.0) / QUAD_CM).astype(int), 0, V - 2)
        blocked |= steep[np.ix_(qi, qj)]
        r0 = int((SIZE / 2 - HALF) / QUAD_CM)
        blocked[0, :] = blocked[-1, :] = blocked[:, 0] = blocked[:, -1] = True
        dist = ndimage.distance_transform_edt(~blocked) * C
        self.dbg = dict(blocked=blocked, walls=twin, steep=steep[np.ix_(qi, qj)], dist=dist, C=C, N=N)   # for dom_reach_debug.py
        lines, ok = [], True

        def cell(x, y):
            return int(min(N - 1, max(0, (HALF - x) / C))), int(min(N - 1, max(0, (y + HALF) / C)))

        hq = self.at("hq_s")
        reach = {}
        for name, rad in CLASSES:
            lab, _ = ndimage.label(dist > rad)
            reach[name] = lab == lab[cell(*hq)]

        def near(name, x, y, r):
            rr, cc = cell(x, y)
            k = int(r / C)
            return bool(reach[name][max(0, rr - k):rr + k + 1, max(0, cc - k):cc + k + 1].any())

        lines.append("room | infantry light medium heavy | design")
        for label, (mx_, my_), want in ROOMS:
            for sgn in (1.0, -1.0):
                got = "".join("1" if near(n, mx_ * 100.0 * sgn, my_ * 100.0, 300.0) else "0" for n, _ in CLASSES)
                flag = "ok" if got == want else "DIFFERS"
                ok &= got == want
                lines.append("%-28s %s | %s | %s %s" % (label, "S" if sgn > 0 else "N", got, want, flag))
        for f in self.spec["features"]:
            if f["kind"] not in ("resource", "capture", "player_start") or f["id"] in SKIP_NODES:
                continue
            x, y = f["at"]
            got = "".join("1" if near(n, x, y, 900.0) else "0" for n, _ in CLASSES)
            want = "1000" if f["id"] in INF_ONLY else NODE_WANT.get(f["id"], "1111")
            flag = "ok" if got == want else "DIFFERS"
            ok &= got == want
            lines.append("%-30s | %s | %s %s" % (f["id"], got, want, flag))
        for f in self.spec["features"]:                        # collapsed portals: the slot is infantry ground only
            if f["kind"] == "gate" and f.get("collapse"):
                x, y = f["at"]
                got = "".join("1" if near(n, x, y, 100.0) else "0" for n, _ in CLASSES)
                flag = "ok" if got == "1000" else "DIFFERS"
                ok &= got == "1000"
                lines.append("%-30s | %s | 1000 %s (collapsed portal slot)" % (f["id"], got, flag))
        ins = self.church[r0:r0 + int(2 * HALF / QUAD_CM), r0:r0 + int(2 * HALF / QUAD_CM)]
        ins = np.kron(ins, np.ones((int(QUAD_CM / C), int(QUAD_CM / C)), dtype=bool))[:N, :N]
        base = (reach["infantry"] & ins).sum()
        for name, _ in CLASSES:
            lines.append("church floor reached by %-8s %5.1f%%" % (name, 100.0 * (reach[name] & ins).sum() / max(1, base)))
        # mirror: the blocker raster must be its own north / south mirror
        fat = ndimage.binary_dilation(twin, iterations=2)
        diff = int((twin & ~fat[::-1, :])[8:-8, 8:-8].sum())           # blocked cells with no blocked cell within one cell of the twin
        lines.append("mirror: %d blocker cells have no north / south twin within 50 cm" % diff)
        ok &= diff == 0
        lines.append("issues: %s" % (self.issues or "none"))
        ok &= not self.issues
        lines.append("RESULT %s" % ("PASS" if ok else "FAIL"))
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
        files = {"height": os.path.join(OUT, "DOM_height.raw").replace("\\", "/"), "layers": {}}
        heights = np.clip(np.round(32768.0 + self.to_grid(self.Z) * 128.0 / 100.0), 0, 65535).astype("<u2")
        heights.tofile(files["height"])
        for name in LAYERS:
            path = os.path.join(OUT, "DOM_layer_%s.raw" % name).replace("\\", "/")
            self.to_grid(self.W[name]).tofile(path)
            files["layers"][name] = path
        regions = [{"id": r["id"], "kind": r["kind"], "label": r.get("label", ""), "look": r.get("look"),
                    "points": [[float(a), float(b)] for a, b in poly_of(r)]} for r in self.spec["regions"]]
        features = [{"id": f["id"], "kind": f["kind"], "label": f.get("label", ""), "points": [[float(f["at"][0]), float(f["at"][1])]],
                     "raw": f} for f in self.spec["features"]]
        paths = [{"id": p["id"], "kind": p["kind"], "width": p.get("width"), "points": p["points"]}
                 for p in self.spec["paths"]]
        layout = {
            "map": MAP_PATH, "spec": SPEC_FILE.replace("\\", "/"),
            "landscape": {"components_x": COMPONENTS, "components_y": COMPONENTS, "quads_per_component": QUADS,
                          "quad_cm": QUAD_CM, "verts_x": V, "verts_y": V, "size_x": SIZE, "size_y": SIZE,
                          "corner": [-SIZE / 2.0, -SIZE / 2.0]},
            "bounds": {"xmin": -HALF, "xmax": HALF, "ymin": -HALF, "ymax": HALF},
            "z_range": [float(self.Z.min()), float(self.Z.max())],
            "lanes": self.lanes, "skip_nodes": list(SKIP_NODES), "choir_z": CHOIR_Z,
            "stairs": [{"id": s["id"], "top": list(s["top"]), "dir": list(s["dir"]), "z": s["z"], "base": s["base"]} for s in self.stairs],
            "terraces": [{"id": t["id"], "poly": [list(p) for p in t["poly"]], "z": t["z"], "base": t["base"]} for t in self.terraces],
            "rooms": [[label, [pm[0] * 100.0, pm[1] * 100.0], want] for label, pm, want in ROOMS],
            "inf_only": list(INF_ONLY), "node_want": NODE_WANT,
            "gates": [{"id": g[0], "x": g[1], "y": g[2], "clear": INF_CLEAR if g[0] in self.collapse_ids else g[3] * 2.0,
                       "design": g[4]} for g in self.gate_table()],
            "layers": LAYERS, "files": files, "regions": regions, "features": features, "paths": paths,
        }
        with open(os.path.join(OUT, "DOM_layout.json"), "w") as handle:
            json.dump(layout, handle, indent=1)
        with open(os.path.join(OUT, "DOM_dress.json"), "w") as handle:
            json.dump({"inst": self.inst, "navboxes": self.navboxes, "actors": self.actors, "meshes": self.meshes, "lights": self.lights, "crows": self.crows,
                       "fog": self.fog, "roosts": self.roosts, "mist": self.mist, "shafts": self.shafts, "beam": {"yaw": LIGHT_YAW, "elevation": BEAM_EL},
                       "decals": self.decals, "backdrop": self.backdrop_list}, handle)
        self.preview()
        counts = {}
        for e in self.inst:
            k = e["mesh"].rsplit("/", 1)[1]
            counts[k] = counts.get(k, 0) + 1
        print("instances %d in %d meshes; nav boxes %d; actors %d; decals %d; lanes %d; backdrop %d" % (
            len(self.inst), len(counts), len(self.navboxes), len(self.actors), len(self.decals), len(self.lanes),
            len(self.backdrop_list)))
        print("  " + ", ".join("%s %d" % (k.replace("SM_Dom_", ""), v) for k, v in sorted(counts.items())))
        print("round 4: windows %d (%d lit), columns %d, roof pieces %d, terraces %d, stairs %d" % (
            len(self.windows), self.lit_windows, len(self.columns), self.roof_count, len(self.terraces), len(self.stairs)))
        print("round 5: " + ", ".join("%s %d" % kv for kv in self.r5_counts.items()))
        print("round 5 found no place for: " + "; ".join(self.r5_skipped))
        print("round 6: %d cover pieces, %d very large pieces" % (
            sum(v for k, v in self.r6_counts.items() if k.startswith("Cover_")), sum(v for k, v in self.r6_counts.items() if k.startswith("Block_"))))
        print("  per model: " + ", ".join("%s %d" % kv for kv in sorted(self.r6_counts.items())))
        print("  per room (partition walls, debris groups, pieces; south half): " + ", ".join("%s %d/%d/%d" % ((k,) + v) for k, v in self.r6_rooms.items()))
        print("round 6 found no place for: " + "; ".join(self.r6_skipped))
        print("piers %d, heaps %d, trees %d, graves %d, slabs %d, wrecks %d" % (
            self.pier_count, self.heap_count, self.tree_count, self.grave_count, self.slab_count, self.wreck_count))
        for name in LAYERS:
            print("layer %-13s mean %.3f (inside)" % (name, self.W[name][self.inside].mean() / 255.0))
        print("z range %.0f .. %.0f cm; wrote %s" % (self.Z.min(), self.Z.max(), OUT))

    def preview(self):
        colours = {"BerlinRubble": (178, 172, 163), "BerlinAsh": (104, 101, 98), "BerlinCobble": (146, 144, 141),
                   "BerlinGlass": (120, 150, 120), "BerlinScrub": (120, 124, 92), "BerlinMud": (96, 84, 70)}
        rgb = np.zeros(SHAPE + (3,))
        for k in LAYERS:
            rgb += (self.W[k].astype(float) / 255.0)[:, :, None] * np.array(colours[k])[None, None, :]
        gx, gy = np.gradient(self.Z, QUAD_CM)
        rgb *= (1.0 + np.clip(gx * 1.2, -0.4, 0.4))[:, :, None]
        img = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).resize((V * 2, V * 2), Image.BILINEAR)
        dr = ImageDraw.Draw(img)

        def px(x, y):
            return ((y + SIZE / 2.0) / QUAD_CM * 2.0, (SIZE / 2.0 - x) / QUAD_CM * 2.0)

        for x0, y0, x1, y1, hy in self.runs:
            dr.line([px(x0, y0), px(x1, y1)], fill=(40, 30, 28), width=max(2, int(hy / 25)))
        for poly in self.masses:
            dr.polygon([px(x, y) for x, y in poly], fill=(70, 62, 58))
        for x, y, r in self.discs + self.buttress_discs:
            dr.ellipse([px(x + r, y - r), px(x - r, y + r)], fill=(150, 60, 40))
        for f in self.spec["features"]:
            x, y = f["at"]
            col = {"resource": (60, 200, 90), "capture": (240, 200, 40), "player_start": (60, 120, 255)}.get(f["kind"])
            if col:
                dr.ellipse([px(x + 500, y - 500), px(x - 500, y + 500)], outline=col, width=4)
        dr.rectangle([px(HALF, -HALF), px(-HALF, HALF)], outline=(255, 255, 255), width=2)
        img.save(os.path.join(OUT, "preview.png"))
        if hasattr(self, "reach"):
            N = self.blocked.shape[0]
            rgb = np.zeros((N, N, 3), dtype=np.uint8)
            rgb[self.reach["infantry"]] = (90, 110, 150)
            rgb[self.reach["medium"]] = (190, 170, 90)
            rgb[self.reach["heavy"]] = (200, 110, 70)
            rgb[self.blocked] = (25, 22, 20)
            Image.fromarray(rgb).save(os.path.join(OUT, "preview_reach.png"))


def main():
    g = Gen()
    g.build_heights()
    g.build_dress()
    g.build_layers()
    ok = g.check()
    g.write()
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
