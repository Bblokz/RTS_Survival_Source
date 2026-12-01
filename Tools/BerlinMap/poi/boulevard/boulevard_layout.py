"""Tiergarten boulevard airstrip, version C "Behelfspiste" (owner pick 2026-12-01): shared geometry for
boulevard_place.py and boulevard_check.py. Pure python (no unreal import).

Frame: Unreal cm, +X north, +Y east. Copied from the concept data
D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinBoulevard/Concepts/blvd_versions.py (VERSIONS[2])
so the Unreal tools do not depend on the Blender folder.
"""
import math

PFX = "BLV_"
FOLDER = "Berlin/POI_Boulevard"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Boulevard"
SAVED = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/boulevard/"
SOVIET = 2

# ---------------------------------------------------------------- footprint (blvd_versions module constants)
AX = -2200.0                       # axis line (X), 22 m south of the Gate's centre line
Y_EAST = -9950.0                   # strip starts at the Gate's west face
STERN = (-2200.0, -32000.0)        # star centre
R_ISLAND = 2000.0
R_RING = 3800.0
HALF_PAVED = 2200.0                # 44 m paved: 2 x 20 m carriageway + 4 m median
HALF_CLEAR = 3000.0                # 60 m corridor
HALF_FELL = 4500.0                 # trees felled out to 45 m
ARM_HALF = 1000.0                  # arms 20 m paved
ARM_CLEAR = 1700.0
ARMS = {
    "E": (AX, Y_EAST),
    "NE": (7300.0, -28600.0),
    "NW": (6300.0, -38700.0),
    "WSW": (-7600.0, -41600.0),
    "S": (-11800.0, -29400.0),
}
LAMP_STEP = 3000.0

# Keep-outs (no clearing, no height change, no paint). The Reichstag forecourt from the brief, plus margin.
REICHSTAG_KEEPOUT = (900.0, 3500.0, -19300.0, -11700.0)
KEEPOUT_MARGIN = 300.0
# Mission actors that must never be touched (label prefixes / folders).
PROTECT_PREFIXES = ("RT_", "POI_", "AIRPAD_", "AirPatrol_", "FORGE_", "RY_", "LTR_", "GZC_", "SPOI_", "FCRATER_",
                    "RES_", "CHU_", "GSO_", "HBR_")
PROTECT_FOLDERS = ("Mission/", "Berlin/POI", "Berlin/LeitturmRelay", "Berlin/ForgeStation", "Berlin/DetectionZones")


def arm_dir(name):
    ex, ey = ARMS[name]
    dx, dy = ex - STERN[0], ey - STERN[1]
    n = math.hypot(dx, dy)
    return dx / n, dy / n, n


def seg_dist(p, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    L2 = dx * dx + dy * dy
    t = max(0.0, min(1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / L2))
    return math.hypot(p[0] - (a[0] + t * dx), p[1] - (a[1] + t * dy)), t


def axis_dist(p):
    return seg_dist(p, (AX, Y_EAST), STERN)


def arm_dist(p, name):
    return seg_dist(p, STERN, ARMS[name])


def arm_point(name, t):
    ex, ey = ARMS[name]
    return (STERN[0] + (ex - STERN[0]) * t, STERN[1] + (ey - STERN[1]) * t)


def paved_dist(p):
    """Signed-ish distance outside the paved shape (<= 0 inside): axis strip, ring, the four arms."""
    d = axis_dist(p)[0] - HALF_PAVED
    r = math.hypot(p[0] - STERN[0], p[1] - STERN[1])
    d = min(d, max(R_ISLAND - r, r - R_RING))
    for a in ARMS:
        if a != "E":
            d = min(d, arm_dist(p, a)[0] - ARM_HALF)
    return d


def paved(p):
    return paved_dist(p) <= 0.0


def corridor(p):
    """The 60 m corridor (and the arm clear zones and ring + 9 m): nothing stands here but the strip furniture."""
    if axis_dist(p)[0] <= HALF_CLEAR:
        return True
    if math.hypot(p[0] - STERN[0], p[1] - STERN[1]) <= R_RING + 900.0:
        return True
    return any(arm_dist(p, a)[0] <= ARM_CLEAR for a in ARMS if a != "E")


def felled(p):
    """Trees are felled (become stumps) out to 45 m from the axis, and in the arm/ring clear zones."""
    if axis_dist(p)[0] <= HALF_FELL:
        return True
    if math.hypot(p[0] - STERN[0], p[1] - STERN[1]) <= R_RING + 900.0:
        return True
    return any(arm_dist(p, a)[0] <= ARM_CLEAR for a in ARMS if a != "E")


def in_keepout(p, margin=KEEPOUT_MARGIN):
    x0, x1, y0, y1 = REICHSTAG_KEEPOUT
    return x0 - margin <= p[0] <= x1 + margin and y0 - margin <= p[1] <= y1 + margin


def lamp_points():
    pts = []
    y = Y_EAST - 1500.0
    while y > STERN[1] + R_RING + 500.0:
        pts.append((AX, y))
        y -= LAMP_STEP
    return pts


def edge_lamp_points():
    pts = []
    y = Y_EAST - 3000.0
    while y > STERN[1] + R_RING + 800.0:
        pts += [(AX + HALF_PAVED + 150.0, y), (AX - HALF_PAVED - 150.0, y)]
        y -= LAMP_STEP
    return pts


def dash_points():
    """Runway edge dashes (9 m, every 20 m) 2.5 m inside each paved edge (concept overlay)."""
    pts = []
    y = Y_EAST - 600.0
    while y > STERN[1] + R_RING + 600.0 + 900.0:
        for off in (HALF_PAVED - 250.0, -HALF_PAVED + 250.0):
            pts.append((AX + off, y - 450.0))
        y -= 2000.0
    return pts


# ---------------------------------------------------------------- C pieces (VERSIONS[2])
REVETMENTS = [  # (x, y, yaw): yaw = the opening direction; the Il-2 stands 150 cm toward the opening, nose out
    (3400.0, -21600.0, 180.0),
    (3400.0, -26100.0, 180.0),
    (-7900.0, -22800.0, 0.0),
]
IL2_OFFSET = 150.0
# Bays whose revetment and Il-2 are the destructible Blueprints (owner, 2026-12-01: BLV_Revetment_2 + BLV_Il2_2).
DESTRUCTIBLE_BAYS = {2}
LANDING_T = (AX, -12300.0)
FUEL_DUMP = (-6600.0, -28200.0)
FUEL_TRUCK = (-6200.0, -26900.0, 90.0)
WINDSOCK = (STERN[0] + 1400.0, STERN[1] + 1400.0)
FLAK = [  # (x, y, sandbag-ring opening direction in degrees)
    (3600.0, -23850.0, 200.0),
    (-7400.0, -16600.0, 20.0),
]
FLAK_RING_R = 450.0
STORCH = (-8700.0, -24600.0, 300.0)
LOGROW = (-1, -12000.0, -15000.0)        # south verge
# The one rifle squad (placeholder strength): by the fuel dump, covering the strip, > 25 m from any wall gate.
SQUAD_POST = (-5600.0, -27500.0, 90.0)

# ---------------------------------------------------------------- route points for check()
GATE_W = (AX, -10700.0)                # on the strip, just west of the Gate's west face (Y -9610)
GATE_E = (0.0, -5600.0)                # east of the Gate (central lane start)
STAR_RING = {                          # on the paved ring
    "E": (STERN[0], STERN[1] + 2900.0),
    "N": (STERN[0] + 2900.0, STERN[1]),
    "S": (STERN[0] - 2900.0, STERN[1]),
    "W": (STERN[0], STERN[1] - 2900.0),
}
# The arm ends used to lie inside ruins (NE RUIN_B3_Facade4St_0103, NW RUIN_E7_HalfHouse_B_0523, WSW between
# RUIN_E6_HeapFin_B_0399/_0415). Resume 2026-12-01: place() clears every ruin in the cleared footprint, so the routes
# run to the designed arm ends.
ARM_T = {"NE": 1.0, "NW": 1.0, "WSW": 1.0, "S": 1.0}
LANE_POINTS = {
    "central_1": (542.0, -22222.0),
    "central_2": (-4333.0, -34444.0),
    "north_1": (7042.0, -24444.0),
    "north_2": (2167.0, -35556.0),
}
ONWARD = {"NE": "north_1", "NW": "north_2", "WSW": "central_2"}


def arm_mouths():
    return {a: arm_point(a, t) for a, t in ARM_T.items()}


# ---------------------------------------------------------------- the cleared footprint (one definition for place + check)
# SM_BLV_Revetment (opening +X local): local X -11.4..+8.1 m, Y -12.9..+12.9 m (Boulevard_Report.txt).
REV_U = (-1140.0, 810.0)
REV_V = 1290.0
PIECE_MARGIN = 200.0


def piece_rects():
    """(kind, (cx, cy, half_u, half_v, yaw)) of every set piece outside the corridor, with PIECE_MARGIN."""
    out = []
    for x, y, yaw in REVETMENTS:
        a = math.radians(yaw)
        cu = (REV_U[0] + REV_U[1]) / 2
        out.append(("revetment", (x + cu * math.cos(a), y + cu * math.sin(a),
                                  (REV_U[1] - REV_U[0]) / 2 + PIECE_MARGIN, REV_V + PIECE_MARGIN, yaw)))
    for x, y, _o in FLAK:
        out.append(("flak", (x, y, FLAK_RING_R + 50.0 + PIECE_MARGIN, FLAK_RING_R + 50.0 + PIECE_MARGIN, 0.0)))
    out.append(("dump", (FUEL_DUMP[0], FUEL_DUMP[1], 450.0 + PIECE_MARGIN, 550.0 + PIECE_MARGIN, 0.0)))
    out.append(("truck", (FUEL_TRUCK[0], FUEL_TRUCK[1], 350.0 + PIECE_MARGIN, 150.0 + PIECE_MARGIN, FUEL_TRUCK[2])))
    out.append(("storch", (STORCH[0], STORCH[1], 600.0 + PIECE_MARGIN, 750.0 + PIECE_MARGIN, STORCH[2])))
    out.append(("squad", (SQUAD_POST[0], SQUAD_POST[1], 400.0, 400.0, 0.0)))
    out.append(("windsock", (WINDSOCK[0], WINDSOCK[1], 250.0, 250.0, 0.0)))
    return out


def rect_dist(r, x, y):
    cx, cy, hu, hv, yaw = r
    a = math.radians(yaw)
    dx, dy = x - cx, y - cy
    u = dx * math.cos(a) + dy * math.sin(a)
    v = -dx * math.sin(a) + dy * math.cos(a)
    qu, qv = abs(u) - hu, abs(v) - hv
    return math.hypot(max(qu, 0.0), max(qv, 0.0)) + min(max(qu, qv), 0.0)


_RECTS = []


def in_cleared(p):
    """The cleared footprint: the 60 m corridor, the ring + 9 m, the arm clear zones (17 m) and the set-piece
    rectangles. Every ruin / dress actor and every instanced-mesh instance whose bounds touch it is removed."""
    if in_keepout(p) or p[1] > Y_EAST:          # nothing east of the Gate's west face (the Gate stays)
        return False
    if corridor(p):
        return True
    if not _RECTS:
        _RECTS.extend(r for _k, r in piece_rects())
    return any(rect_dist(r, p[0], p[1]) <= 0.0 for r in _RECTS)


# coarse box around everything in_cleared() can return True for (cm): x0, x1, y0, y1
CLEARED_BOX = (-13800.0, 9200.0, -43600.0, -9300.0)


def box_points(lo, hi, step=150.0):
    """Grid of local (x, y) points over a local box footprint (edges included)."""
    nx = max(1, int(math.ceil((hi[0] - lo[0]) / step)))
    ny = max(1, int(math.ceil((hi[1] - lo[1]) / step)))
    return [(lo[0] + (hi[0] - lo[0]) * i / nx, lo[1] + (hi[1] - lo[1]) * j / ny)
            for i in range(nx + 1) for j in range(ny + 1)]


def touches_cleared(world_pts):
    return any(in_cleared(p) for p in world_pts)
