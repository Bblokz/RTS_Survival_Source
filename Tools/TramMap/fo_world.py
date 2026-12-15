"""Ger_FrankfurtOder round 1+ geometry (desktop Python, numpy + shapely). Shared by fo_terrain.py and fo_dress.py.

World: cm, +X north, +Y east (the RTS camera looks north). Play area x +-21250, y +-40800 (layout B Bahnhofsberg).
The design source stays MapDesigner/FrankfurtOder/tram_city_B.layout.json (via Saved/TramMap/round0/layout.json);
this module only adds the build geometry that the layout leaves implicit:

- streets and the tram line as filleted centrelines (the layout's polylines have hard kinks);
- the station hill: a wavy scarp in plan with a mid-height bench (two steps of 9 m), the plateau at 18 m;
- the two graded ramps (tram street 18 m wide, back lane 10 m) cut into the plateau and carried on fill below it;
- the Oder as a meandering channel of varying width, crossing x = 9000 at y = 33800 (bridge + charges fixed);
- keep-clear zones (objectives, spawns, HQ build area, ramps, rails).
"""
import json
import math
from pathlib import Path

import numpy as np
from shapely.geometry import LineString, Point, Polygon
from shapely.ops import unary_union

ROOT = Path(__file__).resolve().parents[3]
SAVED = ROOT / 'Saved/TramMap'
LAYOUT0 = SAVED / 'round0/layout.json'

PLAY = dict(xmin=-21250, xmax=21250, ymin=-40800, ymax=40800)
PLATEAU_Z = 1800.0
BENCH_Z = 900.0
WATER_Z = -185.0
BED_Z = -720.0

# landscape after round 1: the original 16 x 16 components plus EXT_Y components east and west (map edge, issue 7)
QUADS = 63
COMP = QUADS * 100
EXT_Y = 0
LAND = dict(corner=[-50400, -50400 - EXT_Y * COMP], comps_x=16, comps_y=16 + 2 * EXT_Y, quad_cm=100)
LAND['verts_x'] = LAND['comps_x'] * QUADS + 1
LAND['verts_y'] = LAND['comps_y'] * QUADS + 1


def load_layout():
    return json.loads(LAYOUT0.read_text(encoding='utf8'))


L0 = load_layout()
FEAT = {f['id']: f for f in L0['features']}
REG = {r['id']: r for r in L0['regions']}
PATH = {p['id']: p for p in L0['paths']}


# ------------------------------------------------------------------------------------------------ polylines
def fillet(points, radius, step=250.0):
    """Polyline with every inner corner replaced by a circular arc of `radius` (clamped to 45% of the shorter
    neighbouring leg). Returns a dense list of (x, y)."""
    P = [np.asarray(p, float) for p in points]
    if len(P) < 3:
        return [tuple(p) for p in P]
    out = [P[0]]
    for i in range(1, len(P) - 1):
        a, b, c = P[i - 1], P[i], P[i + 1]
        u, v = (a - b), (c - b)
        lu, lv = np.linalg.norm(u), np.linalg.norm(v)
        u, v = u / lu, v / lv
        ang = math.acos(float(np.clip(u @ v, -1.0, 1.0)))
        if ang > math.radians(176):
            out.append(b)
            continue
        t = math.tan(ang / 2.0)
        r = min(radius, 0.45 * min(lu, lv) * t)
        d = r / t
        p0, p1 = b + u * d, b + v * d
        bis = (u + v) / np.linalg.norm(u + v)
        centre = b + bis * (r / math.sin(ang / 2.0))
        a0 = math.atan2(*(p0 - centre)[::-1])
        a1 = math.atan2(*(p1 - centre)[::-1])
        da = (a1 - a0 + math.pi) % (2 * math.pi) - math.pi
        n = max(2, int(abs(da) * r / step) + 1)
        for k in range(n + 1):
            ak = a0 + da * k / n
            out.append(centre + r * np.array([math.cos(ak), math.sin(ak)]))
    out.append(P[-1])
    # drop near-duplicates
    clean = [out[0]]
    for p in out[1:]:
        if np.linalg.norm(p - clean[-1]) > 20.0:
            clean.append(p)
    return [tuple(map(float, p)) for p in clean]


def resample(points, step):
    ls = LineString(points)
    n = max(1, int(math.ceil(ls.length / step)))
    return [tuple(ls.interpolate(ls.length * k / n).coords[0]) for k in range(n + 1)]


def dist_to_line(X, Y, pts):
    """Distance field (arrays X, Y) to a polyline and the arc length of the nearest point."""
    pts = np.asarray(pts, float)
    best = np.full(X.shape, np.inf)
    along = np.zeros(X.shape)
    acc = 0.0
    for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
        ux, uy = bx - ax, by - ay
        L2 = ux * ux + uy * uy
        L = math.sqrt(L2)
        t = np.clip(((X - ax) * ux + (Y - ay) * uy) / max(L2, 1e-9), 0.0, 1.0)
        d = np.hypot(X - ax - ux * t, Y - ay - uy * t)
        m = d < best
        along = np.where(m, acc + L * t, along)
        best = np.where(m, d, best)
        acc += L
    return best, along


# ------------------------------------------------------------------------------------------------ streets
TRAM_RADIUS = 2600.0
_tram_raw = PATH['tram_line']['points']
TRAM = fillet(_tram_raw, TRAM_RADIUS, 200.0)
# the main street shares the tram line from the Bahnhof down to the bridge; its west end climbs to the HQ yard
MAIN = fillet([PATH['main_street']['points'][0]] + _tram_raw + [PATH['main_street']['points'][-1]], TRAM_RADIUS, 200.0)
# the plateau road, the back lane ramp and the northern back road are one street (the vehicles' second way down)
BACK_LANE = fillet(PATH['plateau_road']['points'] + FEAT['lane_ramp_f']['path'][1:-1] + PATH['back_n']['points'],
                   2400.0, 200.0)
STREETS = {
    # id: (points, full width cm, kind) - kind: main (tram street), road, track
    'main': (MAIN, 1600.0, 'main'),
    'back_n': (BACK_LANE, 1000.0, 'road'),
    'back_s': (fillet(PATH['back_s']['points'], 2600.0), 900.0, 'road'),
    'far_road': (fillet(PATH['far_road']['points'], 2600.0), 900.0, 'road'),
    'cross_1': (PATH['cross_1']['points'], 700.0, 'track'),
    'cross_2': (PATH['cross_2']['points'], 700.0, 'track'),
    'cross_3': (PATH['cross_3']['points'], 700.0, 'track'),
}


def _snap_street(a, b, bend=None):
    """a side street (Gasse) from the street nearest a to the street nearest b, through an optional bend point"""
    def snap(p):
        best = None
        for pts, _, _ in STREETS.values():
            ls = LineString(pts)
            q = ls.interpolate(ls.project(Point(p)))
            d = q.distance(Point(p))
            if best is None or d < best[0]:
                best = (d, (q.x, q.y))
        return best[1]
    pts = [snap(a)] + ([bend] if bend else []) + [snap(b)]
    return resample(pts if bend is None else fillet(pts, 2000.0), 400.0)


# round 2 (owner: "the town is thin"): side streets through the four largest blocks, lined by terraces
GASSEN = {'gasse_1': ((-4500.0, -13000.0), (15500.0, -13500.0), None),
          'gasse_2': ((-500.0, 9000.0), (16000.0, 9500.0), None),
          'gasse_4': ((5500.0, -3500.0), (11500.0, -9500.0), None)}
for _gid, (_a, _b, _bend) in GASSEN.items():
    STREETS[_gid] = (_snap_street(_a, _b, _bend), 900.0, 'road')
RAIL_MAIN = PATH['rail_main']['points']          # the main-line railway along the south edge of the plateau


# ------------------------------------------------------------------------------------------------ hill
def scarp_mid(x):
    """y of the scarp's centre line for world x (wavy in plan)."""
    x = np.asarray(x, float)
    return (-22300.0 + 750.0 * np.sin(2 * np.pi * x / 15500.0 + 0.7) + 380.0 * np.sin(2 * np.pi * x / 5600.0 + 2.1)
            + 160.0 * np.sin(2 * np.pi * x / 2300.0 + 0.3))


STEP_RUN = 1650.0          # horizontal run of each 9 m step (max grade ~86 %, under the 96 % nav limit: infantry climb)
BENCH_W = 750.0            # the terrace path between the two steps


def scarp_profile(d):
    """Height for signed distance d (cm) from the scarp centre line, + = east (downhill). Two cosine steps of 9 m
    with a bench between them: the bench and the two crisp breaks are what make the 18 m read from above."""
    d = np.asarray(d, float)
    half = STEP_RUN + BENCH_W / 2.0

    def step(t):
        t = np.clip(t, 0.0, 1.0)
        return 0.5 - 0.5 * np.cos(np.pi * t)

    upper = step((d + half) / STEP_RUN)                       # 0 at the top edge, 1 at the bench
    lower = step((d - BENCH_W / 2.0) / STEP_RUN)              # 0 at the bench, 1 at the foot
    return PLATEAU_Z - BENCH_Z * upper - BENCH_Z * lower


def arc_at(points, p):
    """arc length along a polyline of the point nearest to p"""
    ls = LineString(points)
    return ls.project(Point(p))


RAMP_LEN = 7200.0          # 18 m over 72 m: 25 % (nav limit 96 %); the ramp ends 3 m past the foot of the face


def _face_crossing(pts):
    """arc lengths where a street centre line enters and leaves the hill face band"""
    ls = LineString(pts)
    half = STEP_RUN + BENCH_W / 2.0
    s_top = s_foot = None
    for s in np.arange(0.0, ls.length, 25.0):
        p = ls.interpolate(s)
        d = p.y - float(scarp_mid(p.x))
        if s_top is None and d >= -half:
            s_top = s
        if s_top is not None and d > half:
            s_foot = s
            break
    return s_top, s_foot


def _ramp(street, width):
    pts = STREETS[street][0]
    s_top, s_foot = _face_crossing(pts)
    s1 = s_foot + 300.0
    return dict(street=street, s0=s1 - RAMP_LEN, s1=s1, width=width, z0=PLATEAU_Z, z1=0.0, s_top=s_top, s_foot=s_foot)


# graded ramps as arc-length ranges of their street's centre line (the road surface is linear in arc length): cut into
# the plateau above the face, never on an embankment in the town below (the junctions at the foot stay at grade)
RAMPS = {'tram_ramp': _ramp('main', 1800.0), 'lane_ramp_f': _ramp('back_n', 1000.0)}


# ------------------------------------------------------------------------------------------------ river
BRIDGE_AT = (8808.0, 33800.0)
BRIDGE_ANGLE = math.atan2(7800.0, 500.0)          # deck axis (from the layout's charge line), ~86.3 deg from +X
BRIDGE_LEN = 7200.0
BRIDGE_DAM_HALF = 700.0                           # landscape dam under the deck (driving surface, hidden by the deck)
_river_ctrl = [(-82000, 31400), (-50400, 31800), (-34000, 32700), (-21000, 34300), (-9000, 34900), (2000, 34300),
               (9000, 33800), (16000, 33000), (24000, 32600), (36000, 33400), (50400, 35100), (82000, 36000)]


def river_centre(x):
    xs, ys = zip(*_river_ctrl)
    return np.interp(x, xs, ys)


def river_half(x):
    """half width (cm): 26-34 m, narrowest at the bridge (28 m), widening in the bends."""
    x = np.asarray(x, float)
    base = 3000.0 + 380.0 * np.sin(2 * np.pi * x / 21000.0 + 1.3) + 200.0 * np.sin(2 * np.pi * x / 7300.0)
    near = np.exp(-((x - BRIDGE_AT[0]) / 5000.0) ** 2)
    return base * (1 - near) + 2800.0 * near


QUAY_X = (-2000.0, 16500.0)          # round 2: stone quays on both town banks either side of the bridge
QUAY_GAP = 1500.0                     # clear of the bridge abutments (|x - bridge x| < gap)


def quay_weight(x):
    """1 on the quay stretch, easing to 0 over 15 m at its ends and at the bridge"""
    x = np.asarray(x, float)
    a = np.clip((x - QUAY_X[0]) / 1500.0, 0, 1) * np.clip((QUAY_X[1] - x) / 1500.0, 0, 1)
    return a * np.clip((np.abs(x - BRIDGE_AT[0]) - QUAY_GAP) / 300.0, 0, 1)


def river_polyline(step=400.0):
    xs = np.arange(-82000.0, 82001.0, step)
    return list(zip(xs, river_centre(xs)))


# ------------------------------------------------------------------------------------------------ keep zones
def keep_zones():
    """(shapely geometry, label) that dressing must keep clear of."""
    z = []
    f = FEAT
    z.append((Point(f['hq']['at']).buffer(7600), 'hq build area'))
    z.append((Point(f['depot']['at']).buffer(1400), 'depot capture'))
    for k in range(1, 5):
        z.append((Point(f['charge_%d' % k]['at']).buffer(500), 'charge'))
    z.append((Point(f['forge_spawn']['at']).buffer(1600), 'forge spawn'))
    z.append((LineString(f['forge_spawn']['approach']).buffer(900), 'forge approach'))
    z.append((Point(f['shield_entry']['at']).buffer(1500), 'shield entry'))
    for gid in ('g_depot', 'g_lane', 'g_markt', 'g_head_n', 'g_head_s', 'g_far'):
        z.append((Point(f[gid]['at']).buffer(700), 'garrison ' + gid))
    for sid in ('sub_1', 'sub_2'):
        z.append((Point(f[sid]['at']).buffer(1100), 'substation'))
    z.append((Point(f['res_radix']['at']).buffer(3200), 'radixite'))
    z.append((Point(f['res_metal']['at']).buffer(1500), 'metal'))
    z.append((Polygon(rect_pts(REG['forge_meadow']['rect'])).buffer(600), 'forge field'))
    return z


def rect_pts(r, grow=0.0):
    cx, cy = r['at']
    sx, sy = r['size'][0] / 2 + grow, r['size'][1] / 2 + grow
    a = math.radians(r['yaw'])
    ca, sa = math.cos(a), math.sin(a)
    return [(cx + ca * u - sa * v, cy + sa * u + ca * v) for u, v in ((-sx, -sy), (sx, -sy), (sx, sy), (-sx, sy))]


def street_union(extra=0.0, kinds=('main', 'road', 'track')):
    return unary_union([LineString(p).buffer(w / 2 + extra) for p, w, k in STREETS.values() if k in kinds])
