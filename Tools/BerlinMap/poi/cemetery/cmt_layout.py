"""Ger_Berlin cemetery POI ("Friedhof", owner's pick 2026-12-01, replaces the removed gasometer): the layout as data.
Pure python, shared by cmt_place.py / cmt_check.py / cmt_plot.py.

Frame (as gasometer_layout): Unreal cm, +X north, +Y east, relative to the old gasometer centre C. Unreal yaw: 0 = +X.
Kit pivots are footprint centres; +X of a piece is its front (stones face east = yaw 90; the chapel door faces north).

Plan (82 x 74 m inside the wall centre lines):
- brick wall (church kit SM_Church_GraveWall_A/B, 2.66 m) all round; north main gate and west gate (post centres 4 m,
  305 cm clear: Character + Light), east and south shell breaches (8 m: every class), two infantry gaps (~1.8 m);
- main avenue north gate -> chapel (y -300), cross avenue west gate -> east breach (x 200), war-memorial obelisk on the
  roundel where they cross; chapel ruin at the south end of the main avenue, door north;
- two mausoleums flanking the main avenue in the north half, a collapsed one in the SE field, two walled family plots;
- family steles lining the main avenue; four grave fields of headstone rows (stones face east), broken by five shallow
  shell craters with toppled stones on their rims.
Nothing taller than 3.75 m (obelisk); the wall is 2.66 m, gate posts 3.55 m.
"""
import math
import random

C = (4300.0, 35000.0)
PFX = "CMT_"
FOLDER = "Berlin/POI_Cemetery"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Cemetery"
CHURCH = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Church"
SOVIET = 2

# ------------------------------------------------------------------ wall (centre lines)
X0, X1, Y0, Y1 = -4600.0, 3600.0, -4000.0, 3400.0
WALL_HALF = 44.0                 # SM_Church_GraveWall_A is 88 cm thick
POST_GAP = 400.0                 # gate post centres (church: 305 cm clear between the 95 cm post hulls)
# side: (p0, p1); openings along the side as (s_from_p0 start, end, kind); s in cm from p0
SIDES = {
    "N": ((X1, Y0), (X1, Y1)),
    "E": ((X1, Y1), (X0, Y1)),
    "S": ((X0, Y1), (X0, Y0)),
    "W": ((X0, Y0), (X1, Y0)),
}
OPENINGS = {
    # north: main gate centred y -300, infantry gap at y -2900
    "N": [(-300 - Y0 - POST_GAP / 2, -300 - Y0 + POST_GAP / 2, "gate"), (-2900 - Y0 - 110, -2900 - Y0 + 110, "infantry")],
    # east: breach x 600 .. -200 (8 m), s runs from x X1 down
    "E": [(X1 - 600, X1 + 200, "breach")],
    # south: breach y 2000 .. 1200 (8 m), infantry gap at y -2300; s runs from y Y1 down
    "S": [(Y1 - 2000, Y1 - 1200, "breach"), (Y1 + 2300 - 110, Y1 + 2300 + 110, "infantry")],
    # west: gate centred x 200; s runs from x X0 up
    "W": [(200 - X0 - POST_GAP / 2, 200 - X0 + POST_GAP / 2, "gate")],
}

# ------------------------------------------------------------------ avenues, set pieces
MAIN_AVE = dict(y=-300.0, x0=-2350.0, x1=X1, half=250.0)
CROSS_AVE = dict(x=200.0, y0=Y0, y1=Y1, half=200.0)
ROUNDEL = ((200.0, -300.0), 450.0)
CHAPEL = ((-3200.0, -300.0), 0.0)                     # door north on the main avenue
OBELISK = ((200.0, -300.0), 45.0)
MAUSOLEUMS = [  # (piece, (x, y), yaw)
    ("07_MausoleumGable", (2200.0, -1060.0), 90.0),    # door east, on the avenue
    ("08_MausoleumFlat", (2200.0, 460.0), -90.0),      # door west, on the avenue
    ("09_MausoleumRuin", (-1500.0, 2450.0), 180.0),
]
PLOTS = [("04_WalledPlot", (2550.0, 2450.0), 0.0), ("04_WalledPlot", (-1650.0, -2950.0), 90.0)]
STELES = [((x, -830.0), 90.0) for x in (-900.0, -1500.0, -2050.0, 1100.0, 3000.0)] + \
         [((x, 230.0), -90.0) for x in (-900.0, -1500.0, -2050.0, 1100.0, 3000.0)]
CRATERS = [  # (centre, radius, depth) cm
    ((1300.0, -2250.0), 420.0, 80.0), ((-2000.0, 1500.0), 480.0, 90.0), ((2750.0, 1250.0), 380.0, 70.0),
    ((-3700.0, -2600.0), 450.0, 80.0), ((900.0, 1950.0), 380.0, 70.0),
]
FIRE_CRATER = 1                                       # the smoulder fire (ATM_Fire_3) moves into this crater

# piece footprints (half extents cm at yaw 0: x = depth, y = width) from build_report.json bounds
HALF = {"01_HeadstoneRow": (119, 179), "02_HeadstonePair": (120, 179), "03_FamilyStele": (164, 128),
        "04_WalledPlot": (185, 195), "05_ToppledStones": (130, 200), "06_Obelisk": (133, 113),
        "07_MausoleumGable": (260, 173), "08_MausoleumFlat": (196, 195), "09_MausoleumRuin": (220, 190),
        "10_Chapel": (826, 460)}

# ------------------------------------------------------------------ grave fields
FIELDS = {  # x range, y range of piece centres (cm)
    "NW": ((700.0, 3250.0), (-3700.0, -1250.0)),
    "NE": ((700.0, 3250.0), (950.0, 3100.0)),
    "SW": ((-4150.0, -300.0), (-3700.0, -1250.0)),
    "SE": ((-4150.0, -300.0), (650.0, 3100.0)),
}
COL_PITCH = 420.0       # between columns (east-west): 2.4 m deep pieces leave a 1.8 m walk
ROW_PITCH = 480.0       # along a column (north-south): 3.58 m long pieces leave a 1.2 m gap
MISSING = 0.16
PAIR_SHARE = 0.35

# ------------------------------------------------------------------ garrison (placeholder strength, as the other POIs)
STRONGPOINT_AT = (0.0, -300.0)
POSTS = (  # post id, (x, y, yaw), squad subtype
    ("ChapelSquad", (-3050.0, -300.0, 0.0), "SQUAD_RUS_MOSIN"),
    ("GateMG", (2500.0, -720.0, 0.0), "SQUAD_RUS_MAXIM"),     # beside the avenue, off the light-vehicle lane
    ("PlotSentry", (2550.0, 2450.0, 0.0), "SQUAD_RUS_MOSIN"),
)


def world(p):
    return (C[0] + p[0], C[1] + p[1])


def rel(x, y):
    return (x - C[0], y - C[1])


def seg_dist(p, a, b):
    ax, ay = b[0] - a[0], b[1] - a[1]
    t = max(0.0, min(1.0, ((p[0] - a[0]) * ax + (p[1] - a[1]) * ay) / (ax * ax + ay * ay or 1.0)))
    return math.hypot(p[0] - a[0] - ax * t, p[1] - a[1] - ay * t)


def rect_of(piece, c, yaw, pad=0.0):
    """Axis-aligned box (x0, x1, y0, y1) of a piece at yaw (multiples of 90 or 45 approximated by the circumscribed box)."""
    hx, hy = HALF[piece]
    a = math.radians(yaw)
    ex = abs(hx * math.cos(a)) + abs(hy * math.sin(a))
    ey = abs(hx * math.sin(a)) + abs(hy * math.cos(a))
    return (c[0] - ex - pad, c[0] + ex + pad, c[1] - ey - pad, c[1] + ey + pad)


def in_rect(p, r):
    return r[0] <= p[0] <= r[1] and r[2] <= p[1] <= r[3]


def rects_overlap(a, b):
    return a[0] < b[1] and b[0] < a[1] and a[2] < b[3] and b[2] < a[3]


def fixed_rects(pad=0.0):
    out = [rect_of("10_Chapel", CHAPEL[0], CHAPEL[1], pad), rect_of("06_Obelisk", OBELISK[0], 90, pad)]
    out += [rect_of(p, c, y, pad) for p, c, y in MAUSOLEUMS]
    out += [rect_of(p, c, y, pad) for p, c, y in PLOTS]
    out += [rect_of("03_FamilyStele", c, y, pad) for c, y in STELES]
    return out


def avenue_dist(p):
    """Distance from the nearest avenue centre line minus its half width (negative = on the avenue)."""
    m = MAIN_AVE
    c = CROSS_AVE
    d1 = seg_dist(p, (m["x0"], m["y"]), (m["x1"], m["y"])) - m["half"]
    d2 = seg_dist(p, (c["x"], c["y0"]), (c["x"], c["y1"])) - c["half"]
    d3 = math.hypot(p[0] - ROUNDEL[0][0], p[1] - ROUNDEL[0][1]) - ROUNDEL[1]
    return min(d1, d2, d3)


def openings_world():
    """[(side, kind, centre (x, y), width)] of every opening."""
    out = []
    for side, ops in OPENINGS.items():
        p0, p1 = SIDES[side]
        ln = math.dist(p0, p1)
        for s0, s1, kind in ops:
            sc = (s0 + s1) / 2.0
            out.append((side, kind, (p0[0] + (p1[0] - p0[0]) * sc / ln, p0[1] + (p1[1] - p0[1]) * sc / ln), s1 - s0))
    return out


def corridor_blocked(p, pad):
    """Keep the approaches behind the breaches and gaps free of stones (6 m deep corridors)."""
    for side, kind, (cx, cy), w in openings_world():
        half = w / 2.0 + 150.0
        if side in ("N", "S"):
            inward = -1.0 if side == "N" else 1.0
            if abs(p[1] - cy) < half + pad and 0 <= (p[0] - cx) * inward < 700 + pad:
                return True
        else:
            inward = -1.0 if side == "E" else 1.0
            if abs(p[0] - cx) < half + pad and 0 <= (p[1] - cy) * inward < 700 + pad:
                return True
    return False


def fields(seed=1945):
    """[(piece, (x, y), yaw)] of the headstone rows; deterministic."""
    rng = random.Random(seed)
    fixed = fixed_rects(pad=60.0)
    out = []
    for name in sorted(FIELDS):
        (fx0, fx1), (fy0, fy1) = FIELDS[name]
        ny = int((fy1 - fy0) // COL_PITCH) + 1
        nx = int((fx1 - fx0) // ROW_PITCH) + 1
        for j in range(ny):
            y = fy0 + j * COL_PITCH
            for i in range(nx):
                x = fx0 + i * ROW_PITCH + (120.0 if j % 2 else 0.0)
                if x > fx1:
                    continue
                miss = rng.random()
                pair = rng.random()
                jx, jy, jyaw = rng.uniform(-15, 15), rng.uniform(-12, 12), rng.uniform(-2.5, 2.5)
                piece = "02_HeadstonePair" if pair < PAIR_SHARE else "01_HeadstoneRow"
                p = (x + jx, y + jy)
                r = rect_of(piece, p, 90.0)
                if miss < MISSING:
                    continue
                if any(rects_overlap(r, f) for f in fixed):
                    continue
                if any(math.hypot(p[0] - c[0], p[1] - c[1]) < rad + 260.0 for c, rad, _ in CRATERS):
                    continue
                if avenue_dist(p) < 179.0 + 80.0 or corridor_blocked(p, 0.0):
                    continue
                if any(math.hypot(p[0] - x_, p[1] - y_) < 380.0 for _, (x_, y_, _), _ in POSTS):
                    continue
                out.append((piece, p, 90.0 + jyaw))
    return out


def all_pieces():
    """[(piece, (x, y), yaw)] of every placed natural-cover piece."""
    out = [("10_Chapel", CHAPEL[0], CHAPEL[1]), ("06_Obelisk", OBELISK[0], OBELISK[1])]
    out += list(MAUSOLEUMS) + list(PLOTS) + [("03_FamilyStele", c, y) for c, y in STELES]
    return out + toppled() + fields()


def corners(piece, c, yaw, pad=0.0):
    hx, hy = HALF[piece]
    hx, hy = hx + pad, hy + pad
    a = math.radians(yaw)
    return [(c[0] + sx * hx * math.cos(a) - sy * hy * math.sin(a), c[1] + sx * hx * math.sin(a) + sy * hy * math.cos(a))
            for sx, sy in ((1, 1), (1, -1), (-1, -1), (-1, 1))]


def obb_overlap(pa, pb):
    """Separating-axis test of two convex quads."""
    for poly in (pa, pb):
        for i in range(4):
            x0, y0 = poly[i]
            x1, y1 = poly[(i + 1) % 4]
            nx, ny = y1 - y0, x0 - x1
            a = [nx * x + ny * y for x, y in pa]
            b = [nx * x + ny * y for x, y in pb]
            if max(a) <= min(b) or max(b) <= min(a):
                return False
    return True


def overlaps(pad=-10.0):
    """Pairs of pieces whose footprints (bounds, shrunk by -pad) overlap."""
    items = all_pieces()
    quads = [corners(p, c, y, pad) for p, c, y in items]
    out = []
    for i in range(len(items)):
        for j in range(i + 1, len(items)):
            if math.dist(items[i][1], items[j][1]) > 1800:
                continue
            if obb_overlap(quads[i], quads[j]):
                out.append((i, j, items[i][0], items[j][0]))
    return out


def toppled():
    """One toppled-stones heap on the rim of every crater, on the side away from the cemetery centre."""
    out = []
    for k, (c, rad, _) in enumerate(CRATERS):
        a = math.atan2(c[1] - 0.0, c[0] - 0.0) + (0.6 if k % 2 else -0.6)
        p = (c[0] + math.cos(a) * (rad + 170.0), c[1] + math.sin(a) * (rad + 170.0))
        out.append(("05_ToppledStones", p, math.degrees(a) + 180.0))
    return out


def crater_delta(p):
    """Landscape offset (cm) of the shell craters at rel p: a bowl with a low thrown-up rim."""
    dz = 0.0
    for c, rad, depth in CRATERS:
        r = math.hypot(p[0] - c[0], p[1] - c[1]) / rad
        if r < 1.0:
            dz += -depth * (1.0 - r * r) ** 1.3 + 22.0 * r ** 6
        elif r < 1.6:
            dz += 22.0 * (1.0 - (r - 1.0) / 0.6) ** 2
    return dz


def inside_wall(p, inset=0.0):
    return X0 + inset <= p[0] <= X1 - inset and Y0 + inset <= p[1] <= Y1 - inset
