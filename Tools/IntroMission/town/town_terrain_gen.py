"""Offline generator for the Ger_IntroMission ridge town on the south (-Y, screen left) map edge (plain python + numpy).

User 2026-11-27: "make a small ridge (can be quite a long ridge going up along the edge of the map) on which a small
German town is created of these destroyed houses [the sanded ruins]. Also add one sanded in stug ... decals, stones and
craters, as well as paths ... the composition needs to make sense."

Reads Saved/IntroTown/terrain/townR_orig_* (untouched export of RECT, written by town_survey/rear_lib.export_region)
and writes
  terrain/townR_height.r16 + townR_<layer>.r8   the import rectangle RECT (vertex indices)
  town_plan.json                                 houses, StuG, lanes, streets, footpaths, craters, gullies, stones
  town_plan.png                                  top-down check picture (up = +X, right = +Y, as the game camera)

Layout (world cm, plain z 144; the playable south edge is LeftBlocker, inner face y -23787; landscape ends y -25201):
  The ridge runs along the south edge in two halves either side of the convoy road, which enters the map at
  (-5780, -24760) and runs north: the corridor x -7300..-4300 keeps its ground (asserted) because the T-26 flank
  group spawns there and the fuel convoy's timing is tuned on that road. The gap is the town gate.
  West half  x -14200..-7300, flat top x -12400..-9000; a lane runs down its west end to the farm (POIW_*).
  East half  x -4200..7600, flat top from -2600; it rises into the depot ridge at x ~7000.
  Top        y -19000..-22600 (36 m), 6.5 m above the plain; south face down to the plain by y -24700 (the rim and
             the horizon skirt beyond stay as they are); north slope down to the plain by y -16800.
  Ramps      two graded lanes branch off the convoy road just north of the gap and climb to each half (~10 deg).
Only raises ground (max with the original), so the depot ridge is never cut.
"""
import json
import math
import os

import numpy as np

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/IntroTown/'
T = ROOT + 'terrain/'
LAYERS = ['Sand', 'DesertRockDark', 'Weedy', 'DesertGravel', 'ScorchSandyStone', 'ScorchConcrete']
RECT = (350, 75, 600, 215)            # vertex x 350..600 (world -16600..8400), y 75..215 (world -25201..-11201)
ORIGIN = (-51600.0, -32701.0)
PLAIN = 144.0
HEIGHT = 650.0
TOP_S, TOP_N = -22600.0, -19000.0     # flat top band (y)
SOUTH_FOOT = -24700.0                 # south face back at the plain (y)
NORTH_FOOT = -17400.0                 # north slope back at the plain (y): steep enough to read as a ridge
CORRIDOR = (-7300.0, -4300.0)         # convoy road + T-26 spawns: ground never changes
WEST = {'x0': -14300.0, 'x1': -12900.0, 'x2': -9000.0, 'x3': -7400.0}     # foot, top start, top end, foot
EAST = {'x0': -4200.0, 'x1': -2600.0, 'x2': 6400.0, 'x3': 7700.0}
ROAD_X = -5780.0
LANE_HALF = 350.0                     # flat half width of a graded lane
LANE_BLEND = 450.0

# Lanes: (name, points, kind). 'ramp' lanes are graded from the plain at their first point to the top at the last.
LANES = [
    ('RampEast', [(ROAD_X, -17000.0), (-4500.0, -17350.0), (-3400.0, -18050.0), (-2500.0, -19000.0),
                  (-1900.0, -20000.0)], 'ramp'),
    ('RampWest', [(ROAD_X, -16700.0), (-6900.0, -17150.0), (-7900.0, -17950.0), (-8700.0, -19000.0),
                  (-9300.0, -20000.0)], 'ramp'),
    ('FarmLane', [(-15000.0, -18000.0), (-14300.0, -18500.0), (-13500.0, -19350.0), (-12800.0, -20200.0),
                  (-12200.0, -20700.0)], 'ramp'),
]
# Streets on the top (no grading, the top is flat): the ramps run into them.
STREETS = [
    ('StreetEast', [(-1900.0, -20000.0), (-1200.0, -20800.0), (600.0, -20950.0), (2600.0, -20800.0),
                    (4600.0, -20950.0), (6300.0, -20800.0)]),
    ('StreetWest', [(-9300.0, -20000.0), (-9900.0, -20750.0), (-11000.0, -20900.0), (-12200.0, -20700.0)]),
]
# Houses: the six sanded ruins, moved/added onto the ridge. Front (local +X of the shell?) set by yaw; rows face the
# street: south row looks north (+Y), north row looks south (-Y).
HOUSES = [
    # east half: pairs across the street (y -20900); the square opens north between the pairs (x 900..2300)
    ('Wehe',        -100.0, -21950.0,  95.0),
    ('Gerippe',     -100.0, -19850.0, -88.0),
    ('Sattelbruch', 2900.0, -21950.0,  84.0),
    ('Kakteenhaus', 5300.0, -21950.0,  98.0),
    ('Schieflage',  5300.0, -19850.0, -95.0),
    # west half (the edge of town towards the farm); the repeated models turned round so another side shows
    ('Mauergarten', -12050.0, -21950.0, 92.0),
    ('Schieflage',  -10050.0, -21950.0, 266.0),
    ('Kakteenhaus', -11050.0, -19850.0, 88.0),
]
SQUARE = {'x': 1500.0, 'y': -20500.0}
HOUSE_CLEAR = 900.0                   # radius around a house centre kept free of craters/stones/foliage
STUG = {'x': -1950.0, 'y': -21450.0, 'yaw': 180.0}   # at the head of the street, gun towards the road gap
CRATER_MATS = ['/Game/RTS_Survival/Materials/Decals/CraterDirt/MI_Decal_Crater_Dirt_0%d_Sandy' % i for i in range(1, 7)]
# (x0, x1, y0, y1, count, big): the town was shelled; the gate fight left more on the plain in front of it
CRATER_ZONES = [
    (-9000, -2800, -16300, -13500, 3, True),     # plain in front of the gate
]
# Shelling with intent: a stick across the east street, one at a house corner, two by the StuG, one in the west town
FIXED_CRATERS = [(3850.0, -21450.0, 270.0), (3950.0, -20900.0, 300.0), (4050.0, -20350.0, 260.0),
                 (6000.0, -21150.0, 260.0), (-2900.0, -22050.0, 330.0), (-2650.0, -20650.0, 250.0),
                 (-9200.0, -20600.0, 280.0)]


# ---------------------------------------------------------------------------------------------------------------------
def to_z(h):
    return (h.astype(np.float64) - 32768.0) * 100.0 / 128.0 + 100.0


def to_h(z):
    return np.clip(np.round((z - 100.0) * 1.28 + 32768.0), 0, 65535).astype(np.uint16)


def smooth(t):
    t = np.clip(t, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def value_noise(X, Y, scale, seed):
    r = np.random.default_rng(seed)
    gx = np.arange(X.min() // scale - 2, X.max() // scale + 3)
    gy = np.arange(Y.min() // scale - 2, Y.max() // scale + 3)
    tab = r.random((len(gy), len(gx)))
    fx = X / scale - gx[0]
    fy = Y / scale - gy[0]
    ix, iy = np.floor(fx).astype(int), np.floor(fy).astype(int)
    tx, ty = smooth(fx - ix), smooth(fy - iy)
    v00, v10 = tab[iy, ix], tab[iy, ix + 1]
    v01, v11 = tab[iy + 1, ix], tab[iy + 1, ix + 1]
    return (v00 * (1 - tx) + v10 * tx) * (1 - ty) + (v01 * (1 - tx) + v11 * tx) * ty


def fbm(X, Y, scale, seed, octaves=4):
    v, a, tot = 0.0, 1.0, 0.0
    for o in range(octaves):
        v = v + a * value_noise(X, Y, scale / (2 ** o), seed + o)
        tot += a
        a *= 0.5
    return v / tot


def catmull(points, step=100.0):
    p = [np.array(points[0]) * 2 - np.array(points[1])] + [np.array(q, float) for q in points] + \
        [np.array(points[-1]) * 2 - np.array(points[-2])]
    out = []
    for k in range(1, len(p) - 2):
        p0, p1, p2, p3 = p[k - 1], p[k], p[k + 1], p[k + 2]
        n = max(2, int(np.linalg.norm(p2 - p1) / step))
        for t in np.linspace(0, 1, n, endpoint=False):
            t2, t3 = t * t, t * t * t
            out.append(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 +
                              (-p0 + 3 * p1 - 3 * p2 + p3) * t3))
    out.append(p[-2])
    return np.array(out)


def dist_to_poly(X, Y, poly):
    best = np.full(X.shape, 1e12)
    s_at = np.zeros(X.shape)
    acc = 0.0
    for a, b in zip(poly[:-1], poly[1:]):
        d = b - a
        L2 = float(d @ d)
        if L2 <= 0:
            continue
        t = np.clip(((X - a[0]) * d[0] + (Y - a[1]) * d[1]) / L2, 0, 1)
        px, py = a[0] + t * d[0], a[1] + t * d[1]
        dd = (X - px) ** 2 + (Y - py) ** 2
        m = dd < best
        best = np.where(m, dd, best)
        s_at = np.where(m, acc + t * math.sqrt(L2), s_at)
        acc += math.sqrt(L2)
    return np.sqrt(best), s_at, acc


def along(x, half):
    """0..1 profile of a ridge half along x: smooth rise, flat top, smooth fall."""
    up = smooth((x - half['x0']) / (half['x1'] - half['x0']))
    down = 1.0 - smooth((x - half['x2']) / (half['x3'] - half['x2']))
    return np.minimum(up, down)


def across(y, warp):
    """0..1 profile across the ridge: south face (steep near the top), flat top, north slope."""
    yy = y + warp
    south = smooth((yy - SOUTH_FOOT) / (TOP_S - SOUTH_FOOT)) ** 0.75
    north = smooth((NORTH_FOOT - yy) / (NORTH_FOOT - TOP_N))
    return np.minimum(south, north)


def ridge_height(X, Y):
    warp = (fbm(X, Y, 2600.0, 31) - 0.5) * 900.0
    a = np.maximum(along(X, WEST), along(X, EAST))
    top_noise = (fbm(X, Y, 1800.0, 47) - 0.5) * 90.0
    flank_noise = (fbm(X, Y, 700.0, 53) - 0.5) * 70.0
    c = across(Y, warp)
    shape = a * c
    # the flat top stays flat enough to seat a house; the flanks get small-scale roughness
    return shape * HEIGHT + np.where(shape > 0.97, top_noise * 0.35, (top_noise + flank_noise) * shape)


def box_blur(a, r):
    if r <= 0:
        return a
    k = 2 * r + 1
    p = np.pad(a, r, mode='edge')
    c = p.cumsum(0)
    c = np.vstack([np.zeros((1, c.shape[1])), c])
    v = (c[k:] - c[:-k]) / k
    c = v.cumsum(1)
    c = np.hstack([np.zeros((c.shape[0], 1)), c])
    return (c[:, k:] - c[:, :-k]) / k


def slope_deg(Z):
    gy, gx = np.gradient(Z, 100.0)
    return np.degrees(np.arctan(np.hypot(gx, gy)))


# ---------------------------------------------------------------------------------------------------------------------
def place_craters(Z, X, Y, houses, lanes):
    import random
    rng = random.Random(1945)
    out = []
    for x, y, r in FIXED_CRATERS:
        out.append({'x': round(x), 'y': round(y), 'r': round(r), 'depth': round(26 + r * 0.085),
                    'yaw': round(rng.uniform(0, 360), 1), 'mat': rng.choice(CRATER_MATS),
                    'scatter': rng.random() < 0.7, 'scatter_a': round(rng.uniform(0, 6.28), 2)})
    for x0, x1, y0, y1, n, big in CRATER_ZONES:
        got = tries = 0
        while got < n and tries < 800:
            tries += 1
            x, y = rng.uniform(x0, x1), rng.uniform(y0, y1)
            if CORRIDOR[0] - 200 < x < CORRIDOR[1] + 200:
                continue
            r = rng.uniform(380, 540) if (big and rng.random() < 0.5) else rng.uniform(240, 360)
            if any(math.hypot(x - h['x'], y - h['y']) < HOUSE_CLEAR + r + 250 for h in houses):
                continue
            if math.hypot(x - STUG['x'], y - STUG['y']) < 700 + r:
                continue
            if any(np.min(np.hypot(pl[:, 0] - x, pl[:, 1] - y)) < LANE_HALF + 300 + r for pl in lanes):
                continue
            if any(math.hypot(x - c['x'], y - c['y']) < r + c['r'] + 350 for c in out):
                continue
            i, j = int(round((x - X[0, 0]) / 100.0)), int(round((y - Y[0, 0]) / 100.0))
            if not (2 <= i < X.shape[1] - 2 and 2 <= j < X.shape[0] - 2):
                continue
            if slope_deg(Z[j - 2:j + 3, i - 2:i + 3])[2, 2] > 12.0:
                continue
            out.append({'x': round(x), 'y': round(y), 'r': round(r), 'depth': round(26 + r * 0.085),
                        'yaw': round(rng.uniform(0, 360), 1), 'mat': rng.choice(CRATER_MATS),
                        'scatter': rng.random() < 0.6, 'scatter_a': round(rng.uniform(0, 6.28), 2)})
            got += 1
    return out


def dig_craters(Z, X, Y, craters):
    for c in craters:
        d = np.hypot(X - c['x'], Y - c['y']) / c['r']
        bowl = -c['depth'] * np.clip(1.0 - d * d, 0, 1) ** 1.3
        rim = 0.22 * c['depth'] * np.exp(-((d - 1.05) / 0.22) ** 2)
        Z += np.where(d < 1.8, bowl + rim, 0.0)


def place_gullies(Z, X, Y, houses):
    """Short erosion channels down the ridge flanks (start below the top edge, follow the steepest descent)."""
    import random
    rng = random.Random(11)
    out = []
    gy, gx = np.gradient(Z, 100.0)
    tries = 0
    while len(out) < 12 and tries < 4000:
        tries += 1
        x, y = rng.uniform(-14000, 7000), rng.uniform(-24400, -16900)
        if CORRIDOR[0] - 600 < x < CORRIDOR[1] + 600:
            continue
        i, j = int(round((x - X[0, 0]) / 100.0)), int(round((y - Y[0, 0]) / 100.0))
        if not (1 <= i < X.shape[1] - 1 and 1 <= j < X.shape[0] - 1):
            continue
        if math.degrees(math.atan(math.hypot(gx[j, i], gy[j, i]))) < 14.0 or Z[j, i] - PLAIN < 380.0:
            continue
        if any(math.hypot(x - g['pts'][0][0], y - g['pts'][0][1]) < 1500 for g in out):
            continue
        if any(math.hypot(x - h['x'], y - h['y']) < HOUSE_CLEAR + 600 for h in houses):
            continue
        pts = [(x, y)]
        for _ in range(14):
            i, j = int(round((pts[-1][0] - X[0, 0]) / 100.0)), int(round((pts[-1][1] - Y[0, 0]) / 100.0))
            if not (1 <= i < X.shape[1] - 1 and 1 <= j < X.shape[0] - 1):
                break
            g = math.hypot(gx[j, i], gy[j, i])
            if g < 0.08:
                break
            pts.append((pts[-1][0] - gx[j, i] / g * 90.0, pts[-1][1] - gy[j, i] / g * 90.0))
        if len(pts) >= 7:
            out.append({'pts': [[round(a), round(b)] for a, b in pts]})
    return out


def place_stones(Z, X, Y, houses, lanes, craters):
    """Ground stones on the flanks (more near the crest and the south face), rubble beside the houses."""
    import random
    rng = random.Random(3)
    slope = slope_deg(Z)
    out = []
    tries = 0
    while len(out) < 70 and tries < 20000:
        tries += 1
        x, y = rng.uniform(-14200, 7200), rng.uniform(-24600, -16600)
        if CORRIDOR[0] - 300 < x < CORRIDOR[1] + 300:
            continue
        i, j = int(round((x - X[0, 0]) / 100.0)), int(round((y - Y[0, 0]) / 100.0))
        if not (0 <= i < X.shape[1] and 0 <= j < X.shape[0]):
            continue
        s = slope[j, i]
        if Z[j, i] - PLAIN < 60.0 or (s < 9.0 and rng.random() < 0.8):
            continue
        if any(np.min(np.hypot(pl[:, 0] - x, pl[:, 1] - y)) < LANE_HALF + 120 for pl in lanes):
            continue
        if any(math.hypot(x - h['x'], y - h['y']) < 750 for h in houses):
            continue
        if any(math.hypot(x - c['x'], y - c['y']) < c['r'] for c in craters):
            continue
        out.append({'x': round(x), 'y': round(y), 'kind': 'flank', 'yaw': round(rng.uniform(0, 360)),
                    'scale': round(rng.uniform(0.5, 1.4) if s > 14 else rng.uniform(0.35, 0.8), 2)})
    for h in houses:                                  # rubble heaps at the foot of the walls (2 heaps per house)
        for heap in range(2):
            a = rng.uniform(0, 6.28)
            hx, hy = h['x'] + math.cos(a) * 700.0, h['y'] + math.sin(a) * 700.0
            for k in range(rng.randint(5, 8)):
                x, y = hx + rng.gauss(0, 120), hy + rng.gauss(0, 120)
                if any(np.min(np.hypot(pl[:, 0] - x, pl[:, 1] - y)) < LANE_HALF + 40 for pl in lanes):
                    continue
                out.append({'x': round(x), 'y': round(y), 'kind': 'rubble', 'yaw': round(rng.uniform(0, 360)),
                            'scale': round(rng.uniform(0.3, 0.7), 2)})
    # broken rock line along the north shoulder so the ridge reads from the plain (gaps for the ramps and houses)
    x = -13800.0
    while x < 6800.0:
        x += rng.uniform(450, 1100)
        if CORRIDOR[0] - 1700 < x < CORRIDOR[1] + 1500:
            continue
        y = TOP_N + rng.uniform(-150, 350)
        if any(np.min(np.hypot(pl[:, 0] - x, pl[:, 1] - y)) < LANE_HALF + 250 for pl in lanes):
            continue
        if any(math.hypot(x - h['x'], y - h['y']) < 800 for h in houses):
            continue
        out.append({'x': round(x), 'y': round(y), 'kind': 'crest', 'yaw': round(rng.uniform(0, 360)),
                    'scale': round(rng.uniform(0.6, 1.0), 2)})
    # the farm lane leaves the town between two lines of stones
    farm = catmull([(-12200.0, -20700.0), (-12800.0, -20200.0), (-13500.0, -19350.0)], 50.0)
    acc = 0.0
    for a, b in zip(farm[:-1], farm[1:]):
        acc += float(np.hypot(*(b - a)))
        if acc < 260.0:
            continue
        acc = 0.0
        d = (b - a) / max(float(np.hypot(*(b - a))), 1e-6)
        for side in (-1, 1):
            x, y = b[0] - d[1] * side * (LANE_HALF - 20), b[1] + d[0] * side * (LANE_HALF - 20)
            out.append({'x': round(x), 'y': round(y), 'kind': 'lane', 'yaw': round(rng.uniform(0, 360)),
                        'scale': round(rng.uniform(0.45, 0.7), 2)})
    return out


def lane_heights(Z, X, Y, lanes):
    """Grade the ramps: inside LANE_HALF the ground follows a straight grade from the plain to the top; it blends out
    over LANE_BLEND. Returns the per-lane max slope (deg)."""
    report = {}
    for name, pts, kind in lanes:
        if kind != 'ramp':
            continue
        poly = catmull(pts, 100.0)
        d, s, length = dist_to_poly(X, Y, poly)
        # the grade's end heights: the ground at the lane's first and last point after the ridge was raised
        def sample(px, py):
            i, j = int(round((px - X[0, 0]) / 100.0)), int(round((py - Y[0, 0]) / 100.0))
            return float(Z[j, i])
        z0, z1 = sample(*pts[0]), sample(*pts[-1])
        grade = z0 + (z1 - z0) * smooth(s / length) if False else z0 + (z1 - z0) * (s / length)
        w = 1.0 - smooth((d - LANE_HALF) / LANE_BLEND)
        Z[:] = np.where(d < LANE_HALF + LANE_BLEND, Z * (1 - w) + grade * w, Z)
        report[name] = {'length_m': round(length / 100.0, 1), 'rise_m': round((z1 - z0) / 100.0, 2),
                        'avg_deg': round(math.degrees(math.atan2(z1 - z0, length)), 1)}
    return report


def build():
    sx, sy = RECT[2] - RECT[0] + 1, RECT[3] - RECT[1] + 1
    h0 = np.fromfile(T + 'townR_orig_height.r16', np.uint16).reshape(sy, sx)
    w0 = {n: np.fromfile(T + 'townR_orig_%s.r8' % n, np.uint8).reshape(sy, sx).astype(np.float64) for n in LAYERS}
    I, J = np.meshgrid(np.arange(sx) + RECT[0], np.arange(sy) + RECT[1])
    X = ORIGIN[0] + I * 100.0
    Y = ORIGIN[1] + J * 100.0
    Z0 = to_z(h0)

    ridge = ridge_height(X, Y)
    corridor = (X > CORRIDOR[0]) & (X < CORRIDOR[1])
    ridge = np.where(corridor, 0.0, ridge)
    Z = np.maximum(Z0, PLAIN + ridge)
    Z = np.where(ridge > 0.5, Z, Z0)

    all_lanes = [(n, p, k) for n, p, k in LANES]
    lane_report = lane_heights(Z, X, Y, all_lanes)
    delta = box_blur(Z - Z0, 2)
    Z = np.where(corridor, Z0, Z0 + np.maximum(delta, 0.0))
    lane_polys = [catmull(p, 200.0) for _, p, _ in LANES] + [catmull(p, 200.0) for _, p in STREETS]

    houses = [{'name': n, 'x': x, 'y': y, 'yaw': yaw} for n, x, y, yaw in HOUSES]
    craters = place_craters(Z, X, Y, houses, lane_polys)
    dig_craters(Z, X, Y, craters)
    Z = np.where(corridor, Z0, Z)           # nothing touches the corridor, not even a crater rim
    Z = np.where(Y < SOUTH_FOOT - 50, Z0, Z)  # the rim and the skirt beyond stay (the warp can push the face out)
    gullies = place_gullies(Z, X, Y, houses)
    stones = place_stones(Z, X, Y, houses, lane_polys, craters)

    # ---- paint -------------------------------------------------------------------------------------------------
    raised = np.clip((Z - Z0) / 120.0, 0.0, 1.0)
    slope = slope_deg(Z)
    w = {n: v.copy() for n, v in w0.items()}
    pebbles = smooth((slope - 10.0) / 14.0) * raised * smooth((fbm(X, Y, 520.0, 71) - 0.32) / 0.3)
    yard = smooth((fbm(X, Y, 900.0, 61) - 0.62) / 0.12) * (slope < 8.0) * smooth((Z - Z0 - 450.0) / 120.0)
    lane_d = np.full(X.shape, 1e9)
    for pl in lane_polys:
        lane_d = np.minimum(lane_d, dist_to_poly(X, Y, pl)[0])
    lane_mask = 1.0 - smooth((lane_d - 220.0) / 260.0)
    crater_core = np.zeros(X.shape)
    crater_ring = np.zeros(X.shape)
    for c in craters:
        dd = np.hypot(X - c['x'], Y - c['y']) / c['r']
        crater_core = np.maximum(crater_core, 1.0 - smooth((dd - 0.35) / 0.35))
        crater_ring = np.maximum(crater_ring, np.exp(-((dd - 1.1) / 0.3) ** 2))
    targets = [('DesertRockDark', pebbles * 0.8), ('Weedy', yard * 0.35 * (1 - lane_mask)),
               ('DesertGravel', np.maximum(lane_mask * raised * 0.7, lane_mask * 0.5)),
               ('DesertGravel', crater_ring * 0.6), ('ScorchSandyStone', crater_core * 0.9)]
    for layer, a in targets:
        a = np.clip(a, 0.0, 1.0)
        for n in LAYERS:
            w[n] = w[n] * (1.0 - a)
        w[layer] = w[layer] + 255.0 * a
    total = sum(w.values())
    total = np.where(total <= 0, 1.0, total)
    wq = {n: np.clip(np.round(w[n] * 255.0 / total), 0, 255).astype(np.uint8) for n in LAYERS}
    fix = 255 - sum(v.astype(np.int32) for v in wq.values())
    wq['Sand'] = np.clip(wq['Sand'].astype(np.int32) + fix, 0, 255).astype(np.uint8)
    for n in LAYERS:   # corridor keeps its paint exactly
        wq[n] = np.where(corridor, w0[n].astype(np.uint8), wq[n])

    # ---- checks --------------------------------------------------------------------------------------------------
    hq = to_h(Z)
    changed_corridor = int(np.count_nonzero((hq != h0) & corridor))
    changed_paint_corridor = int(sum(np.count_nonzero((wq[n] != w0[n].astype(np.uint8)) & corridor) for n in LAYERS))
    rim = Y < SOUTH_FOOT - 50
    changed_rim = int(np.count_nonzero((hq != h0) & rim))
    border = np.zeros(hq.shape, bool)
    border[[0, -1], :] = True
    border[:, [0, -1]] = True
    changed_border = int(np.count_nonzero((hq != h0) & border))
    assert changed_corridor == 0 and changed_paint_corridor == 0, (changed_corridor, changed_paint_corridor)
    assert changed_rim == 0, changed_rim
    assert changed_border == 0, changed_border

    def zat(x, y):
        i, j = int(round((x - X[0, 0]) / 100.0)), int(round((y - Y[0, 0]) / 100.0))
        return float(Z[j, i])

    for hs in houses:
        r = 650.0
        ring = [zat(hs['x'] + math.cos(a) * r, hs['y'] + math.sin(a) * r) for a in np.linspace(0, 6.28, 12)]
        hs['z'] = round(zat(hs['x'], hs['y']), 1)
        hs['flat_cm'] = round(max(ring) - min(ring), 1)
    STUG['z'] = round(zat(STUG['x'], STUG['y']), 1)
    for s in stones:
        s['z'] = round(zat(s['x'], s['y']), 1)
    for c in craters:
        c['z'] = round(zat(c['x'], c['y']), 1)

    hq.tofile(T + 'townR_height.r16')
    for n in LAYERS:
        wq[n].tofile(T + 'townR_%s.r8' % n)
    plan = {'rect': list(RECT), 'houses': houses, 'stug': STUG, 'square': SQUARE, 'craters': craters, 'gullies': gullies,
            'stones': stones, 'lanes': {n: [list(p) for p in pts] for n, pts, _ in LANES},
            'streets': {n: [list(p) for p in pts] for n, pts in STREETS}, 'lane_report': lane_report,
            'corridor': list(CORRIDOR), 'top_z': PLAIN + HEIGHT,
            'checks': {'corridor_height_changes': changed_corridor, 'corridor_paint_changes': changed_paint_corridor,
                       'rim_changes': changed_rim, 'border_changes': changed_border,
                       'max_raise_cm': round(float(np.max(Z - Z0)), 1),
                       'house_flatness_cm': {h['name'] + '@%d' % h['x']: h['flat_cm'] for h in houses}}}
    with open(ROOT + 'town_plan.json', 'w', encoding='utf-8') as handle:
        json.dump(plan, handle, indent=1)
    picture(X, Y, Z, Z0, wq, plan)
    print(json.dumps(plan['checks'], indent=1))
    print('lanes', lane_report)
    print('craters', len(craters), 'gullies', len(gullies), 'stones', len(stones))


def picture(X, Y, Z, Z0, wq, plan):
    """Top-down hillshade + paint tint; up = +X, right = +Y (the game camera's view)."""
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        return
    gy, gx = np.gradient(Z, 100.0)
    shade = np.clip(0.55 + 0.45 * (-gx * 0.7 - gy * 0.5) / np.sqrt(1 + gx * gx + gy * gy), 0, 1)
    base = np.stack([np.full(Z.shape, 196.0), np.full(Z.shape, 160.0), np.full(Z.shape, 110.0)], -1)
    tint = {'DesertRockDark': (210, 200, 185), 'Weedy': (90, 75, 60), 'DesertGravel': (150, 110, 85),
            'ScorchSandyStone': (40, 38, 36)}
    for n, col in tint.items():
        a = (wq[n] / 255.0)[..., None]
        base = base * (1 - a) + np.array(col) * a
    img = np.clip(base * shade[..., None], 0, 255).astype(np.uint8)
    # rows = y, cols = x; the picture wants up = +X, right = +Y: transpose and flip
    img = np.flipud(np.transpose(img, (1, 0, 2)))
    scale = 4
    im = Image.fromarray(img).resize((img.shape[1] * scale, img.shape[0] * scale), Image.NEAREST)
    dr = ImageDraw.Draw(im)
    x_max = X[0, -1]
    y_min = Y[0, 0]

    def p(x, y):
        return ((y - y_min) / 100.0 * scale, (x_max - x) / 100.0 * scale)
    for name, pts in list(plan['lanes'].items()) + list(plan['streets'].items()):
        poly = catmull([tuple(q) for q in pts], 200.0)
        dr.line([p(a, b) for a, b in poly], fill=(70, 50, 30), width=10)
    for h in plan['houses']:
        a = math.radians(h['yaw'])
        cs = [(-650, -650), (650, -650), (650, 650), (-650, 650)]
        dr.polygon([p(h['x'] + u * math.cos(a) - v * math.sin(a), h['y'] + u * math.sin(a) + v * math.cos(a))
                    for u, v in cs], outline=(140, 20, 20), fill=(185, 120, 95))
        fx, fy = h['x'] + math.cos(a) * 900, h['y'] + math.sin(a) * 900
        dr.line([p(h['x'], h['y']), p(fx, fy)], fill=(140, 20, 20), width=3)
        dr.text(p(h['x'] - 300, h['y'] - 600), h['name'][:6], fill=(0, 0, 0))
    s = plan['stug']
    dr.rectangle([p(s['x'] + 350, s['y'] - 200), p(s['x'] - 350, s['y'] + 200)], outline=(30, 60, 30), width=3)
    for c in plan['craters']:
        cx, cy = p(c['x'], c['y'])
        r = c['r'] / 100.0 * scale
        dr.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(30, 30, 30), width=2)
    for st in plan['stones']:
        cx, cy = p(st['x'], st['y'])
        dr.ellipse([cx - 2, cy - 2, cx + 2, cy + 2], fill=(110, 110, 110))
    c0 = p(plan['corridor'][1], -11300)
    c1 = p(plan['corridor'][0], -25150)
    dr.rectangle([min(c0[0], c1[0]), min(c0[1], c1[1]), max(c0[0], c1[0]), max(c0[1], c1[1])],
                 outline=(0, 90, 200), width=2)
    im.save(ROOT + 'town_plan.png')


if __name__ == '__main__':
    os.makedirs(T, exist_ok=True)
    build()
