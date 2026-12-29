"""Where everything stands at the three fire baskets and the dead canister. Unreal axes, cm, relative to the canister: north, east, yaw; z from the map's ground.
Read by dth_scenes.py (preview), build_sites.py (Blueprints) and make_placement_r6.py (own actors)."""
import ast
import struct

SPOTS = {0: (-24300, 35200), 1: (22400, -12400), 2: (22400, 8200), 3: (24600, 30800)}
NAMES = {1: "Wagon", 2: "Orchard", 3: "Shelter"}
with open("V:/RR_Velbert/terrain/gen/height.npy", "rb") as _f:         # by hand: Unreal's Python has no numpy
    _raw = _f.read()
_size = struct.unpack("<H", _raw[8:10])[0]
_head = ast.literal_eval(_raw[10:10 + _size].decode("latin1"))
if _raw[6] != 1 or _head["descr"] != "<f4" or _head["fortran_order"]:
    raise RuntimeError("height.npy has another form: %s" % _head)
_W = _head["shape"][1]


def _h(i, j):
    return struct.unpack_from("<f", _raw, 10 + _size + 4 * (i * _W + j))[0]


def height(x, y):
    fi, fj = (50400 - x) / 100, (y + 50400) / 100
    i, j = int(fi), int(fj)
    a, b = fi - i, fj - j
    return float((_h(i, j) * (1 - b) + _h(i, j + 1) * b) * (1 - a) + (_h(i + 1, j) * (1 - b) + _h(i + 1, j + 1) * b) * a)


def z(site, north, east):
    x, y = SPOTS[site]
    return round(height(x + north, y + east) - height(x, y), 1)


# part: (mesh, north, east, yaw, tilt forward, solid)
PARTS = {
    1: {"basket": (90, -512, 25), "sign": (-360, 250, 180, 0)},
    2: {"basket": (-150, 480, 40), "sign": (-340, -270, 205, 9)},
    3: {"basket": (-70, -660, 10), "sign": (-430, 40, 165, 38)},
}
FIRE = {1: (0, 0, 320), 2: (0, 0, 195), 3: (62, 8, 312)}           # north, east (before the basket's yaw), height of the flame
# own actors, so that tanks and shells can break them: name, mesh, north, east, yaw, scale
ACTORS = {
    1: [("Wagon", "S1_Wagon", 590, -430, 0, 1.0)],
    2: [("Tree_1", "S2_Tree_A", 390, -700, 40, 1.05), ("Tree_2", "S2_Tree_C", 470, -110, -25, 1.0), ("Tree_3", "S2_Tree_B", 360, 520, 200, 1.0),
        ("Tree_4", "S2_Tree_B", 960, -740, 80, 1.1), ("Tree_5", "S2_Tree_A", 980, -140, 170, 1.0), ("Tree_6", "S2_Tree_A", 930, 470, 285, .92),
        ("Tree_7", "S2_Tree_B", -190, -690, 310, .95)],
    3: [],
}


SLUMP = .6                                                         # S0: direction (radians, +X north, +Y west) in which the old mound slid away


def old_crest(x, y):
    """S0, the mound round the empty canister: distance to the crest, height of the crest, how far this side has slumped (0 to 1). Metres, numbers or arrays."""
    import numpy as np                                             # here: Unreal's Python, which reads the rest, has none
    r, a = np.hypot(x, y), np.arctan2(y, x)
    low = (.5 + .5 * np.cos(a - SLUMP)) ** 1.5
    ring = 1.95 + .24 * np.sin(2 * a + .7) + .13 * np.sin(5 * a + 2) + .35 * low
    notch = 1 - .55 * np.clip(np.sin(3 * a + 2.6), 0, 1) ** 4
    return r - ring, (.60 * (1 - low) * notch + .08), low
