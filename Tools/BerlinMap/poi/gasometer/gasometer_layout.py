"""Gasometer POI B "Halbes Geruest" (owner's pick 2026-12-01): the layout as data, shared by the Unreal scripts
(gasometer_place.py / gasometer_check.py) and the Blender kit (BerlinGasometer/Model/gso_kit.py). Pure python.

Frame: Unreal cm, +X north, +Y east, relative to the site centre C; bearings 0 = north (+X), 90 = east (+Y), so an
Unreal yaw equals the bearing. Source: concept data gso_versions.py version B (D:/Blender/.../BerlinGasometer/Concepts).

Deviations from the concept data (see BerlinGasometer.md "Built"):
- column 8 (191.25 deg) is a 4 m stub whose upper 32 m lie toward 250 deg: the third thrown-down column of the brief
  ("the west three columns thrown down"); the data only had it as a stub.
- breaches follow the column bays (the openings are the 9.1 m between two footings): S = bay 7 (col 7-8, centre 180),
  ESE = bay 4 (col 4-5, centre 112.5), WSW = bays 9 + 10 (col 9-11, under the fallen columns, closed to vehicles).
"""
import math

C = (4300.0, 35000.0)            # site centre, world cm
PFX = "GSO_"
FOLDER = "Berlin/POI_Gasometer"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Gasometer"

# ------------------------------------------------------------------ frame (16 lattice columns)
R_COL = 3000.0
N_COL = 16
A0 = 11.25
H_COL = 3600.0                   # concept H 36 m, rings 12 / 24 / 36 m (the OP walkway sits on the 24 m ring)
RINGS = (1200.0, 2400.0, 3600.0)
COL_W = 170.0                    # lattice shaft width
FOOT = 260.0                     # concrete footing (square), 100 cm high: the only frame part that blocks nav
FOOT_H = 100.0
# per column: ("stand",) | ("kink", z_cm, lean_deg, dir_deg) | ("stub", z_cm, fall_dir_deg) | ("fall", dir_deg)
COLS = {7: ("kink", 2000.0, 40.0, 165.0), 8: ("stub", 400.0, 250.0), 9: ("kink", 1200.0, 55.0, 225.0),
        10: ("fall", 238.0), 11: ("fall", 258.0), 12: ("kink", 1600.0, 50.0, 285.0)}

# ------------------------------------------------------------------ basin (brick ring)
R_WALL = 2860.0
WALL_T = 110.0
WALL_H = 180.0
BAY_S, BAY_ESE, BAYS_WSW = 7, 4, (9, 10)
BREACH_BAYS = (BAY_ESE, BAY_S) + BAYS_WSW

# ------------------------------------------------------------------ bell (torn in half)
BELL_R = 2600.0
BELL_WALL_H = 500.0              # side wall above the basin floor (concept top 5 m)
BELL_RISE = 350.0                # crown rise over the rim
BELL_TILT = (180.0, 6.0)         # crown sags 6 deg toward the south (torn side)
BELL_OPEN = (85.0, 275.0)        # the south arc 85 -> 275 deg is torn away; the north half stands = the cave
TEAR_X = 227.0                   # cos(85 deg) * 26 m: the tear chord (the cave mouth), rel x

# ------------------------------------------------------------------ ground
FLAT_R, FLAT_BLEND = 3300.0, 600.0   # levelled under the frame, cosine blend out to 39 m
FILL_H = 100.0                   # rubble fill of the collapsed south half (landscape hump)
FILL_TOP_X, FILL_TOE_X = -300.0, 200.0   # the fill falls 1:5 toward the cave floor between these rel x
RAMP_OUT = 500.0                 # 1:5 ramps out of the breach bays (wall line -> 5 m outside)
ROAD_HALF = 450.0                # cobble paint half width of the approach / exit roads

# through road (concept "road"): S approach -> S breach -> south half -> ESE breach -> exit toward the south lane
ROAD = [(-7600.0, -300.0), (-3000.0, 0.0), (-1600.0, 1500.0), (-1150.0, 2800.0), (-2400.0, 6500.0)]

# ------------------------------------------------------------------ yard (concept B)
RETORT = dict(c=(-500.0, -6300.0), yaw=0.0, L=3000.0, W=1400.0, H=1000.0)
CHIMNEY = dict(c=(-2600.0, -7200.0), H=3000.0)
COAL = (-5200.0, -3800.0)
T34 = ((-5300.0, 900.0), 10.0)

# ------------------------------------------------------------------ garrison (placeholder strength, Soviets = player 2)
SOVIET = 2
SQUAD_POST = (900.0, 300.0, 160.0)       # rel x, y, yaw: inside the cave, facing the S breach
MG_POST = (300.0, 900.0, 160.0)
STRONGPOINT_AT = (600.0, 600.0)

# ------------------------------------------------------------------ OP walkway (set piece only; no vision bonus)
OP_LEVEL = 2400.0
OP_ARC = (330.0, 30.0)
OP_LADDER_COLS = (15, 0)                 # columns 348.75 and 11.25 carry the ladders


def pol(a_deg, r, c=(0.0, 0.0)):
    a = math.radians(a_deg)
    return (c[0] + math.cos(a) * r, c[1] + math.sin(a) * r)


def world(p):
    return (C[0] + p[0], C[1] + p[1])


def rel(x, y):
    return (x - C[0], y - C[1])


def col_angle(i):
    return A0 + 360.0 * i / N_COL


def bay_centre(k):
    """Bay k lies between column k and k + 1."""
    return col_angle(k) + 180.0 / N_COL


def col_status(i):
    return COLS.get(i, ("stand",))


def col_stand_height(i):
    st = col_status(i)
    if st[0] == "stand":
        return H_COL
    if st[0] in ("kink", "stub"):
        return st[1]
    return 0.0


def fallen():
    """[(column, base rel (x, y), base z above grade, dir deg, length cm)] of the thrown-down columns."""
    out = []
    for i, st in sorted(COLS.items()):
        if st[0] == "fall":
            out.append((i, pol(col_angle(i), R_COL), 0.0, st[1], H_COL))
        elif st[0] == "stub":
            out.append((i, pol(col_angle(i), R_COL), st[1], st[2], H_COL - st[1]))
    return out


def ang_diff(a, b):
    return abs(((a - b + 180.0) % 360.0) - 180.0)


def seg_dist(p, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = max(0.0, min(1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / (dx * dx + dy * dy or 1.0)))
    return math.hypot(p[0] - a[0] - t * dx, p[1] - a[1] - t * dy)


def poly_dist(p, pts):
    return min(seg_dist(p, a, b) for a, b in zip(pts, pts[1:]))


def smooth(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3 - 2 * t)


def fill_cm(x, y):
    """Landscape rise (cm) over the levelled grade at rel (x, y): the rubble fill of the south half and the 1:5 ramps out
    of the breach bays."""
    r = math.hypot(x, y)
    a = math.degrees(math.atan2(y, x)) % 360.0
    toward_cave = max(0.0, min(1.0, (FILL_TOE_X - x) / (FILL_TOE_X - FILL_TOP_X)))
    if r <= R_WALL:
        return FILL_H * toward_cave
    if r >= R_WALL + RAMP_OUT + 60.0:
        return 0.0
    win = 0.0
    for k in BREACH_BAYS:
        # full height inside the bay between the footings, eased to 0 over 2.5 deg past the column centres
        d = ang_diff(a, bay_centre(k)) - 180.0 / N_COL
        win = max(win, 1.0 - smooth(d / 2.5) if d > 0 else 1.0)
    out = max(0.0, min(1.0, (R_WALL + RAMP_OUT - r) / RAMP_OUT))
    return FILL_H * toward_cave * win * out


def flat_weight(x, y):
    """1 inside FLAT_R, cosine to 0 at FLAT_R + FLAT_BLEND."""
    r = math.hypot(x, y)
    if r <= FLAT_R:
        return 1.0
    if r >= FLAT_R + FLAT_BLEND:
        return 0.0
    return 0.5 * (1 + math.cos(math.pi * (r - FLAT_R) / FLAT_BLEND))
