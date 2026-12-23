"""Ger_FrankfurtOder round 1+: the whole dressing as data (desktop Python). Reads Saved/TramMap/<tag>/terrain.r16
(fo_terrain.py) and writes Saved/TramMap/<tag>/dress.json for fo_apply.py and walls.json for the Blender kit (fo_kit.py).

    python Source/Tools/TramMap/fo_dress.py <tag>

Entries carry world cm and absolute z (sampled here from the height file, the same data the landscape gets), so the
editor only spawns. One RNG per street side / block / feature, so a change in one place does not reshuffle the rest.
"""
import json
import math
import random
import sys
import zlib

import numpy as np
from shapely.geometry import LineString, Point, Polygon, box as sbox
from shapely.ops import unary_union
from shapely.prepared import prep

import fo_world as W
import fo_junctions as J
import fo_districts as DI

TAG = sys.argv[1] if len(sys.argv) > 1 else 'r1'
OUT = W.SAVED / TAG
LAND = W.LAND
NX, NY = LAND['verts_x'], LAND['verts_y']
X0, Y0 = LAND['corner']
H = (np.fromfile(OUT / 'terrain.r16', '<u2').reshape(NY, NX).astype(float) - 32768.0) / 1.28

ENV = '/Game/RTS_Survival/Blueprints/Environment/'
KIT = ENV + 'Berlin/RuinKit/'
RUIN_BP = KIT + 'Blueprints/BP_BerlinRuin_'
HEAP_BP = KIT + 'Cover/BP_BerlinCoverHeap_'
COVER_BP = KIT + 'Cover/BP_BerlinCover_'
GARDEN_BP = ENV + 'Berlin/GardenWalls/BP_BerlinGarden_'
TREE_BP = ENV + 'DestructableEnvActor/BP_Scorch_Dest_DeadTree'
FOOT = KIT + 'Footprints/SM_BerlinFoot_'
LANE_BP = {'sett': ENV + 'Splines/GroundPath/BerlinLane/BP_GroundPathSpline_BerlinSett',
           'track': ENV + 'Splines/GroundPath/BerlinLane/BP_GroundPathSpline_BerlinTrack'}
TANK_BLOCKER = '/Game/RTS_Survival/Blueprints/Nav/BlockingActors/BP_NavBlocker_VolumeBlockTanks'
RAIL_MESH = '/Game/RTS_Survival/Meshes/Civilian/Rails/SM_RTS_Railway_Track_01'
_DECN = {0: 'BrickSpillFan', 1: 'BrickHeapSpread', 2: 'MasonryStrip', 3: 'CornerPile', 4: 'PlasterDust', 5: 'ConcreteRebar',
         6: 'RoofTiles', 7: 'SlateShards', 8: 'CharredTimber', 9: 'AshSoot', 10: 'GlassShards', 11: 'SettsTornUp',
         12: 'PavingSlabs', 13: 'SteelScrap', 14: 'SandstoneBlocks', 15: 'GritSpill'}


class _Dec(str):
    def __mod__(self, k):
        return ENV + 'Berlin/RubbleDecals/MI_BerlinRubbleDecal_%02d_%s' % (k, _DECN[k])


DEC = _Dec('decal')
TREES = '/Game/RTS_Survival/Meshes/Nature/Trees/DeadTrees/'
CAMP = '/Game/MilitaryBaseCamp/Meshes/SM_'
BRICK = '/Game/DBK/Models/Rubble/Brick/DBK_Brick_Rubble_'
KITMESH = '/Game/RTS_Survival/Blueprints/Environment/Frankfurt/Meshes/'   # fo_kit.py output (fo_apply imports it)

OUTD = {'lanes': [], 'bps': [], 'ism': {}, 'decals': [], 'volumes': [], 'rails': [], 'meshes': [], 'notes': []}
WALLS = {'ramp_walls': [], 'scarp_walls': []}


# ------------------------------------------------------------------------------------------------ helpers
def gz(x, y):
    fi, fj = (x - X0) / 100.0, (y - Y0) / 100.0
    i, j = int(np.clip(math.floor(fi), 0, NX - 2)), int(np.clip(math.floor(fj), 0, NY - 2))
    tx, ty = fi - i, fj - j
    a = H[j, i] * (1 - tx) + H[j, i + 1] * tx
    b = H[j + 1, i] * (1 - tx) + H[j + 1, i + 1] * tx
    return float(a * (1 - ty) + b * ty)


def zrange(pts):
    zs = [gz(x, y) for x, y in pts]
    return min(zs), max(zs)


def r1(v):
    return round(float(v), 1)


def bp(path, x, y, yaw, group, z=None, scale=None, cpd=None, dz=0.0):
    e = dict(bp=path, x=r1(x), y=r1(y), z=r1((gz(x, y) if z is None else z) + dz), yaw=round(yaw % 360.0, 2),
             group=group)
    if scale is not None:
        e['scale'] = [round(s, 3) for s in scale]
    if cpd is not None:
        e['cpd'] = [round(c, 3) for c in cpd]
    OUTD['bps'].append(e)
    return e


def ism(mesh, x, y, z, yaw=0.0, scale=(1, 1, 1), pitch=0.0, roll=0.0, group='Detail', collision=False):
    key = '%s|%s|%d' % (mesh, group, int(collision))
    OUTD['ism'].setdefault(key, []).append([r1(x), r1(y), r1(z), round(pitch, 2), round(yaw % 360, 2), round(roll, 2),
                                            round(scale[0], 3), round(scale[1], 3), round(scale[2], 3)])


def decal(mi, x, y, yaw, sx, sy, depth=300.0, group='Decals', sort=0):
    OUTD['decals'].append(dict(mi=mi, x=r1(x), y=r1(y), z=r1(gz(x, y)), yaw=round(yaw % 360, 2), size=[depth, sx, sy],
                               group=group, sort=sort))


def tint(rng, lo=0.82, hi=1.06, soot=(0.55, 1.35)):
    shade = rng.uniform(lo, hi)
    warm = rng.uniform(-0.035, 0.035)
    return [shade + warm, shade, shade - warm, rng.uniform(*soot)]


def offset_line(pts, d):
    """parallel polyline at signed distance d (+ = left of travel)"""
    ls = LineString(pts)
    o = ls.offset_curve(d, quad_segs=8, join_style=1)
    if o.geom_type == 'MultiLineString':
        o = max(o.geoms, key=lambda g: g.length)
    return o


def frame_at(ls, s):
    s = min(max(s, 0.0), ls.length)
    p = ls.interpolate(s)
    a, b = ls.interpolate(max(0.0, s - 150.0)), ls.interpolate(min(ls.length, s + 150.0))
    t = np.array([b.x - a.x, b.y - a.y])
    t /= np.linalg.norm(t) + 1e-9
    return np.array([p.x, p.y]), t


def rect_poly(c, X, Y, x0, x1, y0, y1):
    c, X, Y = map(np.asarray, (c, X, Y))
    return Polygon([tuple(c + X * u + Y * v) for u, v in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))])


# ------------------------------------------------------------------------------------------------ clearance
STREET_LINES = {sid: LineString(p) for sid, (p, w, k) in W.STREETS.items()}
STREET_POLYS = {sid: LineString(p).buffer(w / 2.0) for sid, (p, w, k) in W.STREETS.items()}
TRAM_POLY = LineString(W.TRAM).buffer(400)
KEEP = unary_union([g for g, _ in W.keep_zones()])
MARKT = Point(W.REG['markt']['blob']['at']).buffer(W.REG['markt']['blob']['r'] - 300)
DEPOT_YARD = Polygon(W.rect_pts(W.REG['depot_yard']['rect']))
CRATERS = unary_union([Point(r['blob']['at']).buffer(r['blob']['r'] * 1.05) for r in W.L0['regions']
                       if r['look'] in ('crater', 'radix')])
RIVER = unary_union([Polygon(list(zip(xs, W.river_centre(xs) - W.river_half(xs) - 1600)) +
                             list(zip(xs[::-1], (W.river_centre(xs) + W.river_half(xs) + 1600)[::-1])))
                     for xs in [np.arange(-60000.0, 60001.0, 400.0)]])
PLAY = sbox(X0 + 2000, Y0 + 2000, X0 + (NX - 1) * 100 - 2000, Y0 + (NY - 1) * 100 - 2000)   # r2: backdrop runs out to the skirt
INPLAY = sbox(W.PLAY['xmin'], W.PLAY['ymin'], W.PLAY['xmax'], W.PLAY['ymax'])


def _access():
    """a 9 m lane from every objective off the streets to its nearest street, kept clear of houses and garden walls
    (round 2: the denser town walled substation 2 in)"""
    keys = [k for k in W.FEAT if k.startswith(('g_', 'sub_')) or k in ('depot', 'shield_entry')]
    out = []
    for k in keys:
        p = Point(W.FEAT[k]['at'])
        best = min((ln.distance(p), ln) for ln in STREET_LINES.values())
        if best[0] < 600:
            continue
        q = best[1].interpolate(best[1].project(p))
        out.append(LineString([(p.x, p.y), (q.x, q.y)]).buffer(450.0))
    return unary_union(out)


ACCESS = _access()
RAIL_CORRIDOR = LineString(W.RAIL_MAIN).buffer(450)     # round 7: a ruin and garden walls stood on the main line
DCRATERS = unary_union([Point(x, y).buffer(r * 1.15) for x, y, r, _ in DI.CRATERS])     # round 10 district craters
TRAILS = DI.TRAIL_KEEP                                  # round 10: infantry rubble trails stay clear
BLOCKED = prep(unary_union([KEEP, MARKT, DEPOT_YARD.buffer(600), CRATERS, RIVER, ACCESS, RAIL_CORRIDOR, DCRATERS,
                            TRAILS]))
PLACED = {}          # spatial hash: 3000 cm cell -> footprints (shapely) placed or reserved so far
CELL = 3000.0


def _cells(poly):
    x0, y0, x1, y1 = poly.bounds
    for i in range(int(math.floor(x0 / CELL)), int(math.floor(x1 / CELL)) + 1):
        for j in range(int(math.floor(y0 / CELL)), int(math.floor(y1 / CELL)) + 1):
            yield (i, j)


def add_placed(poly):
    for c in _cells(poly):
        PLACED.setdefault(c, []).append(poly)


def placed_hit(poly):
    for c in _cells(poly):
        for q in PLACED.get(c, ()):
            if q.intersects(poly):
                return True
    return False


FAILR = {}


def _why(r):
    FAILR[r] = FAILR.get(r, 0) + 1
    return False


def footprint_ok(poly, street_clear, flat=60.0, allow_streets=()):
    if not PLAY.contains(poly):
        return _why('play')
    if BLOCKED.intersects(poly):
        return _why('blocked')
    for sid, ln in STREET_LINES.items():
        if sid in allow_streets:
            continue
        if poly.distance(ln) < (street_clear.get(sid, 250.0) if isinstance(street_clear, dict) else street_clear):
            return _why('street:' + sid)
    if TRAM_POLY.intersects(poly):
        return _why('tram')
    lo, hi = zrange(list(poly.exterior.coords))
    c = poly.centroid
    lo2, hi2 = zrange([(c.x, c.y)])
    if hi - lo > flat or abs(lo2 - lo) > flat:
        return _why('slope')
    if placed_hit(poly):
        return _why('placed')
    return True


# ------------------------------------------------------------------------------------------------ streets
DECK_Z = 40.0                      # bridge deck top (the landscape dam under it lies at 25)
BR_HALF_LEN, BR_HALF_W = 3800.0, 760.0
BCA, BSA = math.cos(W.BRIDGE_ANGLE), math.sin(W.BRIDGE_ANGLE)


def bridge_local(x, y):
    dx, dy = x - W.BRIDGE_AT[0], y - W.BRIDGE_AT[1]
    return dx * BCA + dy * BSA, -dx * BSA + dy * BCA


def on_bridge(x, y, grow=0.0):
    u, v = bridge_local(x, y)
    return abs(u) <= BR_HALF_LEN + grow and abs(v) <= BR_HALF_W + grow


def backdrop_line(sid):
    ls = LineString(W.fillet(BACKDROP_STREETS[sid], 2400.0, 200.0)).intersection(PLAY)
    if ls.is_empty:
        return None
    return ls if ls.geom_type == 'LineString' else max(ls.geoms, key=lambda g: g.length)


JN = {}


def junctions():
    """round 6 (owner: "improve the crossings of roads ... connection pieces made specifically to fix roads coming
    together"): one fitted plate mesh per junction of sett lanes (fo_junctions.py), lanes cut back to the mouths"""
    streets = {sid: (pts, w) for sid, (pts, w, kind) in W.STREETS.items() if kind != 'track'}
    for sid in BACKDROP_STREETS:
        ls = backdrop_line(sid)
        if ls is not None:
            streets[sid] = (list(ls.coords), 900.0)
    forbid = rect_poly(W.BRIDGE_AT, (BCA, BSA), (-BSA, BCA), -BR_HALF_LEN, BR_HALF_LEN, -1300, 1300)
    JN.update(J.build(streets, gz, forbid))
    for j in JN['junctions']:
        mesh(KITMESH + 'SM_FO_Jn_' + j['id'], j['at'][0], j['at'][1], 0.0, 0.0, 'Town/Junctions', collision=False)
        OUTD['meshes'][-1]['shadow'] = False
    (OUT / 'junctions.json').write_text(json.dumps(JN))
    return dict(count=len(JN['junctions']), merged=sum(j['merged'] > 1 for j in JN['junctions']),
                tris=sum(len(j['core']['tris']) + sum(len(r['tris']) for r in j['ribbons']) for j in JN['junctions']))


def lane_pieces(sid, ls):
    return J.cut(ls, JN.get('trims', {}).get(sid, []), min_len=300.0)


def lanes():
    for sid, (pts, w, kind) in W.STREETS.items():
        # the lane stops at both bridge heads: the deck carries its own paving; and at every junction plate
        runs = []
        for piece in lane_pieces(sid, LineString(pts)):
            ls = piece.difference(rect_poly(W.BRIDGE_AT, (BCA, BSA), (-BSA, BCA), -BR_HALF_LEN + 150,
                                            BR_HALF_LEN - 150, -2000, 2000))
            runs += [ls] if ls.geom_type == 'LineString' else list(ls.geoms)
        for k, run in enumerate(r for r in runs if r.length > 300):
            dense = W.resample(list(run.coords), 1500.0)
            lane = dict(bp=LANE_BP['track' if kind == 'track' else 'sett'], name='%s_%d' % (sid, k), width=w,
                        offset={'main': 26.0, 'road': 20.0, 'track': 14.0}[kind],
                        points=[[r1(x), r1(y), r1(gz(x, y) + 120.0)] for x, y in dense])
            OUTD['lanes'].append(lane)
    # depot apron and siding fan: track surface
    return len(OUTD['lanes'])


PAVE = [DEC % 12]                          # paving slabs
TORN = [DEC % 11, DEC % 13, DEC % 0, DEC % 1]   # setts torn up, steel scrap, brick spill (no pale sandstone)
ASH = [DEC % 9, DEC % 10]


def street_decals():
    """pavements: slab strips on both sides of the main street and the roads, broken where rubble lies; torn setts and
    ash on the carriageways. Decal +X is the projection axis (down)."""
    rng = random.Random(91)
    n = 0
    # round 6: no slab strip across another street's carriageway or over a junction plate (the plates carry their own
    # kerbs and pavement edge)
    avoid = unary_union([LineString(p).buffer(ww * 0.5 * 0.8) for p, ww, k in W.STREETS.values() if k != 'track'] +
                        [Polygon([(x + j['at'][0], y + j['at'][1]) for x, y in j['outline']]).buffer(150.0)
                         for j in JN.get('junctions', [])])
    avoid = prep(avoid)
    for sid, (pts, w, kind) in W.STREETS.items():
        if kind == 'track':
            continue
        ls = LineString(pts)
        for side in (-1, 1):
            s = rng.uniform(0, 400)
            while s < ls.length:
                p, t = frame_at(ls, s)
                nrm = np.array([-t[1], t[0]]) * side
                q = p + nrm * (w / 2.0 + 170.0)
                ln = rng.uniform(500, 900)
                foot = rect_poly(q, t, nrm * side, -ln / 2, ln / 2, -165.0, 165.0)
                if rng.random() < 0.82 and not KEEP.contains(Point(*q)) and not MARKT.contains(Point(*q)) \
                        and PLAY.contains(Point(*q)) and not avoid.intersects(foot):
                    decal(rng.choice(PAVE), q[0], q[1], math.degrees(math.atan2(t[1], t[0])), ln, 330.0, sort=1)
                    n += 1
                s += ln + rng.uniform(0, 150)
        # carriageway damage
        s = rng.uniform(0, 1500)
        while s < ls.length:
            p, t = frame_at(ls, s)
            q = p + np.array([-t[1], t[0]]) * rng.uniform(-w / 3, w / 3)
            # round 6: nothing pale at the player start (owner item 4 was a pale disc round the base)
            if PLAY.contains(Point(*q)) and math.hypot(q[0] - 1500.0, q[1] + 33000.0) > 4000.0:
                sz = rng.uniform(500, 1100)
                decal(rng.choice(TORN + ASH), q[0], q[1], rng.uniform(0, 360), sz, sz * rng.uniform(0.6, 1.0), sort=2)
                n += 1
            s += rng.uniform(1400, 3200)
    return n


# ------------------------------------------------------------------------------------------------ rails + catenary
def rail_panels(pts, label, sink=33.0):
    """even ~800 cm panels along a dense centre line, z from the height field"""
    ls = LineString(pts)
    n = max(1, int(round(ls.length / 800.0)))
    step = ls.length / n
    out = []
    for k in range(n):
        a, b = ls.interpolate(k * step), ls.interpolate((k + 1) * step)
        za, zb = gz(a.x, a.y), gz(b.x, b.y)
        za = DECK_Z - 28.0 + sink if on_bridge(a.x, a.y, 50) else za
        zb = DECK_Z - 28.0 + sink if on_bridge(b.x, b.y, 50) else zb
        out.append([r1(a.x), r1(a.y), r1(za - sink), r1(b.x), r1(b.y), r1(zb - sink)])
    OUTD['rails'].append(dict(label=label, mesh=RAIL_MESH, panels=out))
    return len(out)


WIRE = ENV + 'Berlin/Ambient/Dressing/SM_BerlinAmb_WireSpan_B'
POLE = ENV + 'Berlin/LeitturmRelay/SM_LTR_PhonePole'


def catenary():
    """cross-span poles every ~30 m along the filleted tram line, contact wire between span midpoints"""
    ls = LineString(W.TRAM)
    n = int(ls.length / 3000.0)
    step = ls.length / n
    last = None
    out = 0
    for k in range(n + 1):
        p, t = frame_at(ls, k * step)
        deck = on_bridge(*p, 300)
        z = (DECK_Z if deck else gz(*p)) + 620.0
        ends = []
        for side in (-1, 1):
            q = p + np.array([-t[1], t[0]]) * side * (600.0 if deck else 820.0)
            if not deck and (RIVER.contains(Point(*q)) or on_bridge(*q, 900)):
                continue
            foot = DECK_Z if deck else gz(*q)
            ism(POLE, q[0], q[1], foot - 35.0, math.degrees(math.atan2(t[1], t[0])), (1, 1, (z - foot + 115) / 860.0),
                group='Catenary')
            ends.append((q, z + 42))
        if len(ends) == 2:
            OUTD.setdefault('wires', []).append([list(map(r1, ends[0][0])) + [r1(ends[0][1])],
                                                 list(map(r1, ends[1][0])) + [r1(ends[1][1])]])
        if last is not None:
            OUTD.setdefault('wires', []).append([list(map(r1, last[0])) + [r1(last[1])], list(map(r1, p)) + [r1(z)]])
        last = (p, z)
        out += 1
    return out


# ------------------------------------------------------------------------------------------------ terraces
PIECES = {
    'E3': dict(names=['E3_CoreRow'], x=(-710, 768), fy=3000.0, h=1840, feet=[('RowStrip', 650, 750, 0), ('RowStrip', 650, -750, 0),
                                                                    ('RowStrip', -575, 750, 180), ('RowStrip', -575, -750, 180)]),
    'B7': dict(names=['B7_WallCore'], x=(-640, 640), fy=1600.0, h=1145, feet=[('RowStrip', 525, 0, 0), ('RowStrip', -525, 0, 180)]),
    'E5': dict(names=['E5_Shell1St_A', 'E5_Shell1St_B'], x=(-529, 529), fy=1260.0, h=460, scale=True,
               feet={'E5_Shell1St_A': [('Shell_A', 0, 0, 0)], 'E5_Shell1St_B': [('Shell_B', 0, 0, 0)]}),
    'E7': dict(names=['E7_HalfHouse_A', 'E7_HalfHouse_B'], x=(-334, 330), fy=850.0, h=796, scale=True,
               feet={'E7_HalfHouse_A': [('HalfHouse_A', 0, 0, 0)], 'E7_HalfHouse_B': [('HalfHouse_B', 0, 0, 0)]}),
    'E4': dict(names=['E4_StubRing_A', 'E4_StubRing_B'], x=(-475, 475), fy=1056.0, h=115, scale=True,
               feet=[('StubHeap', 0, 0, 0)]),
    'E6': dict(names=['E6_HeapFin_A', 'E6_HeapFin_B'], x=(-480, 480), fy=1060.0, h=620, feet=[('StubHeap', 0, 0, 0)]),
    'BPLOT': dict(names=['BPLOT'], x=(-760, 760), fy=1200.0, h=800),
}
MENU = {
    # street kind -> [(piece, weight)]: the main street is the town's spine (tall, continuous), roads lower
    'main': [('BPLOT', 5.0), ('E3', 2.4), ('B7', 1.6), ('E5', 1.0), ('E7', 0.4), ('E6', 0.2), ('E4', 0.2)],   # r5: tall spine
    'road': [('BPLOT', 3.0), ('E5', 3.0), ('E7', 1.6), ('E4', 0.9), ('E6', 0.5), ('B7', 0.3), ('E3', 0.4)],
    'track': [('E5', 2.0), ('E7', 2.0), ('E4', 1.2), ('BPLOT', 1.4), ('E6', 0.4)],
}
STREET_CLEAR = {'main': 1150.0, 'road': 800.0, 'track': 600.0}
FAIL = [0]
EXTRA_LINES = {}     # pseudo streets (market ring, backdrop) checked against their own clearance
HOUSES = []        # (centre, X, Y, x0, x1, y0, y1, street id) for garden walls


def foot(mesh, c, yaw, fx, fy, fyaw, sx, sy, bucket):
    ca, sa = math.cos(yaw), math.sin(yaw)
    fx, fy = fx * sx, fy * sy
    x, y = c[0] + fx * ca - fy * sa, c[1] + fx * sa + fy * ca
    ism(FOOT + mesh, x, y, gz(x, y), math.degrees(yaw) + fyaw, (sx, sy, 1.0), group='Feet_%d' % bucket)


def ruin(piece, c, yaw, rng, sx=1.0, sy=1.0, feet=(), group='Town'):
    t = tint(rng)
    bp(RUIN_BP + piece, c[0], c[1], math.degrees(yaw), group, scale=(sx, sy, 1.0) if abs(sx - 1) > 0.002 or
       abs(sy - 1) > 0.002 else None, cpd=t)
    bucket = rng.randrange(4)
    for mesh, fx, fy, fyaw in feet:
        foot(mesh, c, yaw, fx, fy, fyaw, sx, sy, bucket)


def bplot(c, X, Y, yaw, rng, tall, group):
    ab = lambda: 'A' if rng.random() < 0.5 else 'B'
    if tall:
        front = 'B3_Facade4St' if rng.random() < 0.55 else 'B2_Facade2St_' + ab()
        back = 'B4_Firewall' if rng.random() < 0.5 else 'B2_Facade2St_' + ab()
    else:
        front = 'B2_Facade2St_' + ab() if rng.random() < 0.7 else 'B6_Stub_' + ab()
        back = 'B6_Stub_' + ab() if rng.random() < 0.5 else 'B2_Facade2St_' + ab()
    ruin(front, c + X * 640.0, yaw, rng, group=group)
    if rng.random() < 0.9:
        ruin(back, c - X * 640.0, yaw + math.pi, rng, group=group)
    if rng.random() < 0.35:
        side = rng.choice([-1.0, 1.0])
        ruin('B1_Facade1St_' + ab(), c + Y * side * 560.0, yaw + side * math.pi / 2, rng, group=group)
    bucket = rng.randrange(4)
    if rng.random() < 0.33:
        ruin('B8_DebrisBed', c, yaw, rng, sx=1.12, feet=[('SlabPlot_' + ab(), 0, 0, 0)], group=group)
    else:
        foot('SlabPlot_' + ab(), c, yaw, 0, 0, 0, 1.18, 1.0, bucket)
        q = c + X * rng.choice([-1.0, 1.0]) * 410.0 + Y * rng.uniform(-300, 300)
        s = rng.uniform(0.6, 0.8)
        bp(HEAP_BP + rng.choice(['Brick', 'Collapse_S', 'Concrete_A']), q[0], q[1], rng.uniform(0, 360), group,
           scale=(s, s, s))


def _frontage_try(sid, pts, line, kind, clear, name, s0, rng, tall, group, flat=70.0):
    """try piece `name` with its street-side edge starting at arc length s0 of the building line; returns fy or 0"""
    P = PIECES[name]
    sc = rng.uniform(1.0, 1.12) if P.get('scale') else 1.0
    fy = P['fy'] * sc
    x0, x1 = P['x'][0] * sc, P['x'][1] * sc
    sm = s0 + fy / 2.0
    if sm > line.length:
        return 0.0
    p, t = frame_at(line, sm)
    ls = LineString(pts)
    q = ls.interpolate(ls.project(Point(*p)))
    nin = p - np.array([q.x, q.y])
    nin /= np.linalg.norm(nin) + 1e-9
    X = -nin                          # local +X (street front) faces the street
    Y = np.array([-X[1], X[0]])
    c = p - X * x1                    # the front face sits on the building line
    poly = rect_poly(c, X, Y, x0 - 60, x1 + 60, -fy / 2 - 30, fy / 2 + 30)
    # own street: the corners of deep houses swing toward the centre line on bends; the pavement absorbs 3 m
    sc_ = {k: STREET_CLEAR[W.STREETS[k][2]] - 70.0 for k in W.STREETS}
    if sid in sc_:
        sc_[sid] = max(W.STREETS[sid][1] / 2.0 + 60.0, clear - 300.0)
    if not footprint_ok(poly, sc_, flat=flat) or \
            (sid in EXTRA_LINES and poly.distance(EXTRA_LINES[sid]) < clear - 70.0):
        return 0.0
    yaw = math.atan2(X[1], X[0])
    add_placed(poly)
    if name == 'BPLOT':
        bplot(c, X, Y, yaw, rng, tall, group)
    else:
        piece = rng.choice(P['names'])
        feet = P['feet'][piece] if isinstance(P['feet'], dict) else P['feet']
        ruin(piece, c, yaw, rng, sc, sc, feet, group)
    HOUSES.append((c, X, Y, x0, x1, -fy / 2, fy / 2, sid if sid in W.STREETS else 'cross_1'))
    return fy


def terrace_side(sid, pts, w, kind, side, rng, clear=None, menu=None, tall=None, group=None):
    """houses along one side of a street, front faces on the building line, party walls touching in runs of 3-4 with
    a 3.5-5 m alley between runs; then a second pass fills every frontage gap of 5 m+ with a smaller house (half
    house, collapsed stub ring) or, failing that, a collapsed-house rubble plot, so the street reads as built up"""
    clear = STREET_CLEAR[kind] if clear is None else clear
    line = offset_line(pts, side * clear)
    if line.is_empty or line.length < 1500:
        return 0
    s = rng.uniform(0, 400)
    placed = 0
    menu0 = MENU[kind] if menu is None else menu
    tall = (kind == 'main') if tall is None else tall
    group = group or ('Town/' + sid)
    since_alley = 0
    run_len = rng.choice([3, 3, 4])
    spans = []
    skips = []
    spine = kind == 'main'
    roll = True                      # one keep roll per run of houses (not after every failed try)
    while s < line.length - 500:
        # round 10 (owner: "less is more", districts): each district keeps only its share of the building line; the
        # decision is made per run of houses, so the gaps are whole open lots, not single missing houses
        pc = line.interpolate(min(s + 400.0, line.length))
        cfg = DI.cfg_at(pc.x, pc.y)
        keep = cfg['main'] if spine else cfg['frontage']
        if roll:
            roll = False
            if keep < 1.0 and rng.random() > keep:
                gap = rng.uniform(1400.0, 3000.0)
                skips.append((s, s + gap))
                s += gap
                roll = True
                continue
        use = cfg['menu'] if (menu is None and cfg['menu'] and not (spine and cfg['main'] >= 0.8)) else menu0
        name = rng.choices([m[0] for m in use], [m[1] for m in use])[0]
        fy = _frontage_try(sid, pts, line, kind, clear, name, s, rng, tall, group)
        if not fy:
            FAIL[0] += 1
            s += 150.0
            since_alley = 0
            continue
        spans.append((s, s + fy))
        placed += 1
        since_alley += 1
        gap = 40.0
        if since_alley >= run_len or name in ('E6', 'E4'):
            gap = rng.uniform(350.0, 500.0)
            since_alley = 0
            run_len = rng.choice([3, 3, 4])
            roll = True
        s += fy + gap
    # gap filling
    edges = [0.0] + [v for sp in spans for v in sp] + [line.length]
    gaps = [(edges[k], edges[k + 1]) for k in range(0, len(edges), 2)]
    for g0, g1 in gaps:
        g0 += 60.0
        g1 -= 60.0
        pm = line.interpolate((g0 + g1) / 2.0)
        cfg = DI.cfg_at(pm.x, pm.y)
        if any(a < g1 and b > g0 for a, b in skips) or not (cfg['gapfill'] or (spine and cfg['main'] >= 0.8)):
            continue
        while g1 - g0 >= 500.0:
            took = 0.0
            for name in (('B7', 'E5', 'E7') if kind == 'main' else ('E5', 'E4', 'E7')):
                if PIECES[name]['fy'] * 1.12 <= g1 - g0:
                    took = _frontage_try(sid, pts, line, kind, clear, name, g0, rng, tall, group)
                    if took:
                        break
            if not took and g1 - g0 >= 600.0:
                took = rubble_plot(sid, line, g0, min(g1 - g0, 1100.0), rng, group)
            if took:
                placed += 1
                g0 += took + 40.0
            else:
                g0 += 200.0
    return placed


def rubble_plot(sid, line, s0, width, rng, group):
    """a house that came down into the street: collapse footprint + cover heap on the building line"""
    p, t = frame_at(line, s0 + width / 2.0)
    ls = STREET_LINES.get(sid)
    if ls is None:
        return 0.0
    q = ls.interpolate(ls.project(Point(*p)))
    nin = p - np.array([q.x, q.y])
    nin /= np.linalg.norm(nin) + 1e-9
    X = -nin
    Y = np.array([-X[1], X[0]])
    c = p - X * 450.0
    poly = rect_poly(c, X, Y, -450, 450, -width / 2, width / 2)
    sc_ = {k: STREET_CLEAR[W.STREETS[k][2]] - 250.0 for k in W.STREETS}
    if not footprint_ok(poly, sc_, flat=150.0):
        return 0.0
    add_placed(poly)
    yaw = math.atan2(X[1], X[0])
    s_ = width / 1000.0
    foot('CollapseHeap_L' if width > 850 else 'CollapseHeap_S', c, yaw, 0, 0, 90, s_, s_, rng.randrange(4))
    bp(HEAP_BP + rng.choice(['Collapse_L', 'Collapse_S', 'Brick']), c[0] + X[0] * 150, c[1] + X[1] * 150,
       rng.uniform(0, 360), group + '/collapse', scale=(min(1.0, s_ + 0.15),) * 3)
    HOUSES.append((c, X, Y, -450, 450, -width / 2, width / 2, sid))
    return width


def terraces():
    n = 0
    order = ['main', 'back_n', 'back_s', 'far_road', 'cross_1', 'cross_2', 'cross_3'] + list(W.GASSEN)
    for sid in order:
        pts, w, kind = W.STREETS[sid]
        for side in (-1, 1):
            n += terrace_side(sid, pts, w, kind, side, random.Random(zlib.crc32(('%s|%d' % (sid, side)).encode())))
    return n


# ------------------------------------------------------------------------------------------------ garden walls
GARDEN_DEPTH = 900.0


def house_polys(grow=40.0):
    return [rect_poly(c, X, Y, x0 - grow, x1 + grow, y0 - grow, y1 + grow) for c, X, Y, x0, x1, y0, y1, _ in HOUSES]


def wall_run(a, b, height, rng, group, breaks=0.12, arch_p=0.25):
    a, b = np.asarray(a, float), np.asarray(b, float)
    L = float(np.linalg.norm(b - a))
    if L < 200.0:
        return 0
    n = max(1, int(round(L / 400.0)))
    slot = L / n
    sx = slot / 400.0
    t = (b - a) / L
    yaw = math.degrees(math.atan2(t[1], t[0]))
    k = 0
    cnt = 0
    gate = rng.randrange(n) if n > 2 else -1
    while k < n:
        if k == gate:
            if 0 < k < n - 1 and rng.random() < arch_p:
                q = a + t * slot * (k + 0.5)
                sh = rng.uniform(0.62, 0.8)
                bp(RUIN_BP + 'G1_GardenArch', q[0], q[1], yaw, group, cpd=[sh, sh, sh, rng.uniform(0.6, 1.2)])
            k += 1
            continue
        if rng.random() < breaks:
            k += 1
            continue
        shade = rng.uniform(0.6, 0.78)
        cpd = [shade, shade, shade, rng.uniform(0.8, 1.3)]
        if k + 1 < n and k + 1 != gate and rng.random() < 0.55:
            q = a + t * slot * (k + 1)
            bp(GARDEN_BP + height + 'Long_A', q[0], q[1], yaw, group, scale=(sx, 1, 1) if abs(sx - 1) > 0.002 else None,
               cpd=cpd)
            k += 2
        else:
            q = a + t * slot * (k + 0.5)
            bp(GARDEN_BP + '%s_%s' % (height, 'B' if rng.random() < 0.3 else 'A'), q[0], q[1], yaw, group,
               scale=(sx, 1, 1) if abs(sx - 1) > 0.002 else None, cpd=cpd)
            k += 1
        cnt += 1
    return cnt


def clipped(a, b, avoid, min_len=250.0):
    seg = LineString([tuple(a), tuple(b)]).difference(avoid)
    parts = [seg] if seg.geom_type == 'LineString' else list(getattr(seg, 'geoms', []))
    return [(np.array(p.coords[0]), np.array(p.coords[-1])) for p in parts if p.length >= min_len]


def gardens():
    """behind every house: the garden's back wall (Med on main-street lots, Low elsewhere) across the lot, a divider on
    every other party line, a dead tree or a heap in some gardens."""
    rng = random.Random(77)
    hp = unary_union(house_polys())
    streets = unary_union([sp.buffer(250.0) for sp in STREET_POLYS.values()] + [TRAM_POLY])
    avoid = unary_union([hp, streets, KEEP, MARKT, DEPOT_YARD.buffer(300), RIVER, ACCESS, RAIL_CORRIDOR])
    n = 0
    trees = 0
    avoid = unary_union([avoid, TRAILS])
    for k, (c, X, Y, x0, x1, y0, y1, sid) in enumerate(HOUSES):
        if rng.random() > DI.cfg_at(*c)['garden_p']:          # round 10: garden walls only where they belong
            continue
        back = x0 - GARDEN_DEPTH - rng.uniform(0, 400)
        a = c + X * back + Y * (y0 - 250)
        b = c + X * back + Y * (y1 + 250)
        # the garden must sit on flat ground and must not reach into another street's houses
        if abs(gz(*a) - gz(*c)) > 80 or abs(gz(*b) - gz(*c)) > 80:
            continue
        height = 'Med' if W.STREETS[sid][2] == 'main' else 'Low'
        for p0, p1 in clipped(a, b, avoid):
            n += wall_run(p0, p1, height, rng, 'Gardens/' + sid)
        if k % 2 == 0:
            for p0, p1 in clipped(c + X * x0 + Y * (y1 + 30), c + X * back + Y * (y1 + 30), avoid, 300.0):
                n += wall_run(p0, p1, 'Low', rng, 'Gardens/' + sid, breaks=0.2, arch_p=0.0)
        g = c + X * (x0 - GARDEN_DEPTH / 2) + Y * rng.uniform(y0 * 0.6, y1 * 0.6)
        if not avoid.contains(Point(*g)):
            if rng.random() < 0.3:
                bp(TREE_BP, g[0], g[1], rng.uniform(0, 360), 'Gardens/trees')
                trees += 1
            elif rng.random() < 0.3:
                s = rng.uniform(0.5, 0.75)
                bp(HEAP_BP + rng.choice(['Brick', 'Collapse_S', 'Concrete_A', 'Concrete_B']), g[0], g[1],
                   rng.uniform(0, 360), 'Gardens/heaps', scale=(s, s, s))
    return n, trees


# ------------------------------------------------------------------------------------------------ hill
def hill():
    """ramp retaining walls (geometry for fo_kit.py), stone walls along stretches of the upper break (Stuetzmauer under
    the station precinct), rock and rubble on the face, tank blockers on the whole face except the two ramps."""
    rng = random.Random(55)
    ramp_corr = []
    for rid, rp in W.RAMPS.items():
        pts = W.STREETS[rp['street']][0]
        ls = LineString(pts)
        sub = [ls.interpolate(s) for s in np.arange(rp['s0'] - 1500, rp['s1'] + 1500, 200.0)]
        ramp_corr.append(LineString([(p.x, p.y) for p in sub]).buffer(rp['width'] / 2 + 450))
        for side in (-1, 1):
            off = side * (rp['width'] / 2.0 + 230.0)
            ss = np.arange(rp['s0'] - 1200, rp['s1'] + 1200, 150.0)
            pts3 = []
            for s in ss:
                p, t = frame_at(ls, s)
                q = p + np.array([-t[1], t[0]]) * off
                tt = float(np.clip((s - rp['s0']) / (rp['s1'] - rp['s0']), 0, 1))
                road = rp['z0'] + (rp['z1'] - rp['z0']) * tt
                outer = p + np.array([-t[1], t[0]]) * (off + side * 380.0)
                g = gz(*outer)
                pts3.append([r1(q[0]), r1(q[1]), r1(road), r1(g)])
            # keep runs where the ground beside differs from the road by > 70 cm
            run = []
            for e in pts3 + [None]:
                if e is not None and abs(e[3] - e[2]) > 70.0:
                    run.append(e)
                    continue
                if len(run) >= 4:
                    WALLS['ramp_walls'].append(dict(ramp=rid, side=side, pts=run))
                run = []
    ramps = unary_union(ramp_corr)
    # scarp: upper-break stone walls near the station and the plateau road, rubble/rock elsewhere
    xs = np.arange(W.PLAY['xmin'] - 2000, W.PLAY['xmax'] + 2001, 200.0)
    half = W.STEP_RUN + W.BENCH_W / 2.0
    top = [(x, float(W.scarp_mid(x)) - half + 250.0) for x in xs]
    runs, cur = [], []
    for x, y in top:
        good = (x > 6000 or x < -15000) and not ramps.contains(Point(x, y))
        if good:
            cur.append((x, y))
        else:
            if len(cur) > 8:
                runs.append(cur)
            cur = []
    if len(cur) > 8:
        runs.append(cur)
    for r in runs:
        WALLS['scarp_walls'].append(dict(pts=[[r1(x), r1(y), r1(gz(x, y)), r1(gz(x, y + 500))] for x, y in r]))
    # rocks and rubble on the steep parts of the face
    rocks = ['/Game/RTS_Survival/Meshes/Nature/Rocks/RockMoss/SM_RTS_RockMoss_%d' % k for k in (1, 2, 3, 4, 5)]
    nrock = 0
    for x in np.arange(W.PLAY['xmin'] - 1500, W.PLAY['xmax'] + 1500, 170.0):
        for band in (-1, 1):
            if rng.random() < 0.5:
                continue
            ym = float(W.scarp_mid(x)) + band * (W.BENCH_W / 2 + W.STEP_RUN / 2) + rng.uniform(-500, 500)
            if ramps.contains(Point(x, ym)):
                continue
            s = rng.uniform(0.7, 2.2)
            ism(rng.choice(rocks), x + rng.uniform(-100, 100), ym, gz(x, ym) - 60 * s, rng.uniform(0, 360),
                (s, s * rng.uniform(0.8, 1.2), s * rng.uniform(0.6, 1.0)), pitch=rng.uniform(-12, 12),
                roll=rng.uniform(-12, 12), group='HillRocks', collision=True)
            nrock += 1
    # round 2 (owner: "the station hill doesn't read"): dead trees on the face and bench, collapse heaps along the foot
    # where houses slid down, so the slope reads as a slope from the camera
    for x in np.arange(W.PLAY['xmin'] - 1500, W.PLAY['xmax'] + 1500, 900.0):
        if rng.random() < 0.55:
            yb = float(W.scarp_mid(x)) + rng.uniform(-W.STEP_RUN, W.STEP_RUN)
            if not ramps.buffer(300).contains(Point(x, yb)):
                bp(TREE_BP, x + rng.uniform(-300, 300), yb, rng.uniform(0, 360), 'Hill/Trees')
        yf = float(W.scarp_mid(x)) + W.BENCH_W / 2 + W.STEP_RUN + rng.uniform(150, 700)
        if rng.random() < 0.45 and not ramps.buffer(500).contains(Point(x, yf)) and not KEEP.contains(Point(x, yf)) \
                and not placed_hit(Point(x, yf).buffer(400)):
            s_ = rng.uniform(0.7, 1.1)
            bp(HEAP_BP + rng.choice(['Collapse_L', 'Collapse_S', 'Brick']), x, yf, rng.uniform(0, 360), 'Hill/Heaps',
               scale=(s_, s_, s_))
    # tank blockers: the face band minus the ramp ROADS (+2 m verge), cut in 6 m strips over the whole landscape (the
    # face runs on outside the play area); a strip piece whose box would reach onto a road is cut in 1.5 m strips
    nb = 0
    road = unary_union([LineString([(p.x, p.y) for p in
                                    [LineString(W.STREETS[rp['street']][0]).interpolate(v)
                                     for v in np.arange(rp['s0'] - 2500, rp['s1'] + 1500, 100.0)]]).buffer(rp['width'] / 2 + 200)
                        for rp in W.RAMPS.values()])
    lx0 = W.LAND['corner'][0]
    lx1 = lx0 + (W.LAND['verts_x'] - 1) * 100.0
    xs = np.arange(lx0, lx1 + 1, 100.0)
    upper = [(x, float(W.scarp_mid(x)) - half + 120) for x in xs]
    lower = [(x, float(W.scarp_mid(x)) + half - 120) for x in xs]
    band = Polygon(upper + lower[::-1]).difference(road)

    def emit(rr):
        c = list(rr.exterior.coords)[:4]
        e0 = np.subtract(c[1], c[0])
        e1 = np.subtract(c[2], c[1])
        OUTD['volumes'].append(dict(bp=TANK_BLOCKER, x=r1(rr.centroid.x), y=r1(rr.centroid.y), z=900.0,
                                    yaw=round(math.degrees(math.atan2(e0[1], e0[0])), 2),
                                    scale=[round(max(np.linalg.norm(e0), 50.0) / 64.0, 3),
                                           round(max(np.linalg.norm(e1), 50.0) / 64.0, 3), 40.0]))

    def pieces(geom):
        return [g for g in getattr(geom, 'geoms', [geom]) if not g.is_empty and g.area > 1.0e3]

    for xa in np.arange(lx0, lx1, 600.0):
        for g in pieces(band.intersection(sbox(xa, -60000, xa + 600, 10000))):
            rr = g.minimum_rotated_rectangle
            if not rr.intersects(road.buffer(-100)):
                emit(rr)
                nb += 1
                continue
            for xb in np.arange(xa, xa + 600, 150.0):
                for gg in pieces(g.intersection(sbox(xb, -60000, xb + 150, 10000))):
                    emit(gg.minimum_rotated_rectangle)
                    nb += 1
    # wall meshes are built in world space by fo_kit.py around their first point (pivot z = 0)
    for kind, key in (('RampWall', 'ramp_walls'), ('ScarpWall', 'scarp_walls')):
        for k, w in enumerate(WALLS[key]):
            w['name'] = 'SM_FO_%s_%02d' % (kind, k)
            w['pivot'] = [w['pts'][0][0], w['pts'][0][1]]
            mesh(KITMESH + w['name'], w['pivot'][0], w['pivot'][1], 0.0, 0.0, 'Hill/Walls')
    return len(WALLS['ramp_walls']), len(WALLS['scarp_walls']), nrock, nb


# ================================================================================================ round 1: set pieces
DECK_Z = 40.0                      # bridge deck top (the landscape dam under it lies at 25)
BR_HALF_LEN, BR_HALF_W = 3800.0, 760.0
BCA, BSA = math.cos(W.BRIDGE_ANGLE), math.sin(W.BRIDGE_ANGLE)


def bridge_local(x, y):
    dx, dy = x - W.BRIDGE_AT[0], y - W.BRIDGE_AT[1]
    return dx * BCA + dy * BSA, -dx * BSA + dy * BCA


def on_bridge(x, y, grow=0.0):
    u, v = bridge_local(x, y)
    return abs(u) <= BR_HALF_LEN + grow and abs(v) <= BR_HALF_W + grow


BRIDGE_POLY = rect_poly(W.BRIDGE_AT, (BCA, BSA), (-BSA, BCA), -BR_HALF_LEN - 900, BR_HALF_LEN + 900, -BR_HALF_W - 600,
                        BR_HALF_W + 600)
# hall: tram depot (fo_kit SM_FO_DepotHall: +X = doors, origin = centre of the floor, 48 x 22 m)
HALL = dict(x=-15700.0, y=-16800.0, yaw=0.0, half=(2400.0, 1100.0))
HALL_DOOR = (HALL['x'] + HALL['half'][0], HALL['y'])
TRACK_DY = (-620.0, 0.0, 620.0)


def mesh(path, x, y, z, yaw, group, scale=(1, 1, 1), pitch=0.0, roll=0.0, ext=None, collision=True, cpd=None,
         materials=None):
    e = dict(mesh=path, x=r1(x), y=r1(y), z=r1(z), yaw=round(yaw % 360, 2), pitch=round(pitch, 2), roll=round(roll, 2),
             scale=[round(v, 4) for v in scale], group=group, collision=collision)
    if ext:
        e['ext'] = ext
    if cpd:
        e['cpd'] = [round(c, 3) for c in cpd]
    if materials:
        e['materials'] = materials
    OUTD['meshes'].append(e)
    return e


def depot_lines():
    """lead from the tram line (tangential turnout on the descent below the ramp) into the hall, fanned to 3 tracks"""
    ls = LineString(W.TRAM)
    # turnout point: on the straight below the tram ramp, heading south-east
    sB = ls.project(Point(-7000.0, -18300.0))
    B, t = frame_at(ls, sB)
    lam = (HALL_DOOR[1] - B[1]) / t[1]
    P1 = B + t * lam
    lead = W.fillet([tuple(B), tuple(P1), (HALL_DOOR[0] + 2600.0, HALL_DOOR[1])], 2400.0, 150.0)
    fan_start = HALL_DOOR[0] + 2600.0
    tracks = []
    for dy in TRACK_DY:
        pts = []
        for x in np.arange(fan_start, HALL['x'] - HALL['half'][0] + 150.0 - 1, -150.0):
            f = float(np.clip((fan_start - x) / 2000.0, 0, 1))
            f = f * f * (3 - 2 * f)
            pts.append((float(x), HALL['y'] + dy * f))
        tracks.append(pts)
    # a fourth siding outside the hall (wreck road), off the north-most track
    yard = []
    for x in np.arange(fan_start, HALL['x'] - 600.0, -150.0):
        f = float(np.clip((fan_start - x) / 2600.0, 0, 1))
        f = f * f * (3 - 2 * f)
        yard.append((float(x), HALL['y'] + 1800.0 * f))
    return lead, tracks, yard


def depot():
    rng = random.Random(31)
    lead, tracks, yard = depot_lines()
    n = rail_panels(lead, 'FO_R1_Rail_DepotLead')
    for k, tr in enumerate(tracks):
        n += rail_panels(tr, 'FO_R1_Rail_Depot%d' % k)
    n += rail_panels(yard, 'FO_R1_Rail_DepotYard')
    for name, pts in [('depot_lead', lead), ('depot_yard', yard)] + [('depot_t%d' % k, t) for k, t in enumerate(tracks)]:
        dense = W.resample(pts, 1200.0)
        OUTD['lanes'].append(dict(bp=LANE_BP['track'], name=name, width=420.0, offset=12.0,
                                  points=[[r1(x), r1(y), r1(gz(x, y) + 120.0)] for x, y in dense]))
    mesh(KITMESH + 'SM_FO_DepotHall', HALL['x'], HALL['y'], gz(HALL['x'], HALL['y']) - 5.0, HALL['yaw'], 'Depot',
         ext=list(HALL['half']))
    # tram cars: two inside (one under the intact roof, one under the open bays), one burnt and derailed in the yard
    for (tx, dy, yaw, roll, burnt) in ((HALL['x'] - 1300.0, TRACK_DY[0], 0.0, 0.0, False),
                                       (HALL['x'] + 900.0, TRACK_DY[2], 180.0, 0.0, False),
                                       (HALL['x'] + 3300.0, 1800.0, 6.0, 0.0, True)):
        x, y = tx, HALL['y'] + dy
        z = gz(x, y)
        mesh(KITMESH + ('SM_FO_TramCar_Burnt' if burnt else 'SM_FO_TramCar'), x, y, z + 2.0, yaw, 'Depot', roll=roll,
             ext=[560.0, 120.0], cpd=[1.0, 0.86, 0.62, 0.9] if not burnt else [0.55, 0.5, 0.45, 1.6])
    # buffer stops at the inner ends, a yard wall along the south and west edges, heaps and crates
    for dy in TRACK_DY:
        x, y = HALL['x'] - HALL['half'][0] + 260.0, HALL['y'] + dy
        bp(COVER_BP + '10_MasonryBlock', x, y, 0.0, 'Depot', scale=(0.7, 0.7, 0.7), cpd=tint(rng))
    yard_poly = Polygon(W.rect_pts(W.REG['depot_yard']['rect'], 300.0))
    ring = list(yard_poly.exterior.coords)
    avoid = unary_union([LineString(lead).buffer(500), LineString(yard).buffer(500)] +
                        [LineString(t).buffer(450) for t in tracks] +
                        [sp.buffer(300) for sp in STREET_POLYS.values()] + [KEEP.buffer(-600) if False else Point(0, 0)])
    walls = 0
    for a, b in zip(ring[:-1], ring[1:]):
        for p0, p1 in clipped(np.array(a), np.array(b), avoid.union(Point(*HALL_DOOR).buffer(10))):
            walls += wall_run(p0, p1, 'Med', rng, 'Depot/Wall', breaks=0.15, arch_p=0.0)
    for k in range(7):
        x = HALL['x'] + rng.uniform(-2600, 4200)
        y = HALL['y'] + rng.choice([-1, 1]) * rng.uniform(1600, 2600)
        if LineString(yard).distance(Point(x, y)) > 500 and DEPOT_YARD.contains(Point(x, y)):
            s_ = rng.uniform(0.6, 0.85)
            bp(HEAP_BP + rng.choice(['Brick', 'Collapse_S', 'Concrete_B', 'Block']), x, y, rng.uniform(0, 360),
               'Depot', scale=(s_, s_, s_))
    return dict(rails=n, walls=walls)


def bridge():
    """SM_FO_OderBridge (fo_kit: 3 spans on 2 river piers, abutments, steel balustrade, lamp standards, tram
    catenary masts built in); sandbag nests and hedgehogs at both heads, clear of the 4 charges and the deck."""
    rng = random.Random(41)
    yaw = math.degrees(W.BRIDGE_ANGLE)
    mesh(KITMESH + 'SM_FO_OderBridge', W.BRIDGE_AT[0], W.BRIDGE_AT[1], DECK_Z, yaw, 'Bridge',
         ext=[BR_HALF_LEN, BR_HALF_W], cpd=(0.58, 0.56, 0.54, 1.3))
    n = 0
    for end in (-1, 1):
        for side in (-1, 1):
            u, v = end * (BR_HALF_LEN + 1300.0), side * rng.uniform(1300.0, 1700.0)
            x = W.BRIDGE_AT[0] + u * BCA - v * BSA
            y = W.BRIDGE_AT[1] + u * BSA + v * BCA
            ism(CAMP + 'SandBag_Wall_01' if False else '/Game/SandBagPack/Mesh/SM_SandBag_Wall_01', x, y, gz(x, y),
                yaw + 90 + rng.uniform(-15, 15), (1.4, 1.4, 1.2), group='Bridgehead', collision=True)
            n += 1
        for k in range(3):
            u = end * (BR_HALF_LEN + rng.uniform(2200, 3600))
            v = rng.choice([-1, 1]) * rng.uniform(1100, 2400)
            x = W.BRIDGE_AT[0] + u * BCA - v * BSA
            y = W.BRIDGE_AT[1] + u * BSA + v * BCA
            if not KEEP.contains(Point(x, y)):
                bp(ENV + 'DestructableEnvActor/Military/Barricades/BP_Military_Dest_Hedgehog', x, y,
                   rng.uniform(0, 360), 'Bridgehead')
                n += 1
    return n


def quays():
    """stone quay walls (fo_kit kind 'quay') along both banks of the quay stretch, split at the bridge"""
    n = 0
    WALLS.setdefault('quay_walls', [])
    for x0, x1 in ((W.QUAY_X[0] + 800, W.BRIDGE_AT[0] - W.QUAY_GAP - 150), (W.BRIDGE_AT[0] + W.QUAY_GAP + 150, W.QUAY_X[1] - 800)):
        xs = np.arange(x0, x1 + 1, 200.0)
        for side in (-1, 1):
            pts = []
            for x in xs:
                y = float(W.river_centre(x)) + side * (float(W.river_half(x)) + 35.0)
                pts.append([r1(x), r1(y), r1(gz(x, y + side * 250.0)), r1(W.BED_Z)])
            k = len(WALLS['quay_walls'])
            WALLS['quay_walls'].append(dict(pts=pts, side=side, name='SM_FO_QuayWall_%02d' % k,
                                            pivot=[pts[0][0], pts[0][1]]))
            mesh(KITMESH + 'SM_FO_QuayWall_%02d' % k, pts[0][0], pts[0][1], 0.0, 0.0, 'River/Quays')
            n += 1
    return n


def river():
    """willows and reeds on both banks (not on the bridge approaches), stones on the groynes, a stone revetment
    on the town bank near the bridge"""
    rng = random.Random(61)
    willow = TREES + 'DeadWillows/SM_DeadWillow_%d'
    reeds = ['/Game/RTS_Survival/Blueprints/Environment/Prypyat/BogFoliage/SM_PrypyatBog_%s' % k
             for k in ('Reed_A', 'Reed_B', 'Cattail_A', 'Sedge_A', 'Sedge_B')]
    rocks = ['/Game/RTS_Survival/Meshes/Nature/Rocks/RockMoss/SM_RTS_RockMoss_%d' % k for k in (1, 2, 3, 4, 5)]
    nw = nr = ng = 0
    for x in np.arange(-48000.0, 48001.0, 260.0):
        yc, hw = float(W.river_centre(x)), float(W.river_half(x))
        for side in (-1, 1):
            if abs(x - W.BRIDGE_AT[0]) < 2600:
                continue
            # reeds in the shallow margin (bank toe), clumped
            if rng.random() < 0.5 and float(W.quay_weight(x)) == 0.0:
                # on the wet bank just above the water line: reeds standing in the water get the water's foam rings
                dl = next((d for d in np.arange(hw - 1200, hw + 1500, 50.0)
                           if gz(x, yc + side * d) >= W.WATER_Z + 15.0), None)
                if dl is None:
                    continue
                for _ in range(rng.randint(3, 7)):
                    xx, yy = x + rng.uniform(-200, 200), yc + side * (dl + rng.uniform(10, 260))
                    zz = gz(xx, yy)
                    if zz < W.WATER_Z + 8.0:
                        continue
                    s_ = rng.uniform(0.8, 1.5)
                    ism(rng.choice(reeds), xx, yy, zz - 10, rng.uniform(0, 360), (s_, s_, s_), group='RiverReeds')
                    nr += 1
            # willows on the bank crown, in loose groups
            if rng.random() < 0.09:
                y = yc + side * (hw + rng.uniform(500, 1500))
                for _ in range(rng.randint(1, 4)):
                    xx, yy = x + rng.uniform(-500, 500), y + side * rng.uniform(0, 600)
                    if BRIDGE_POLY.buffer(800).contains(Point(xx, yy)) or KEEP.contains(Point(xx, yy)):
                        continue
                    hgt = rng.uniform(450, 1050)
                    ism(willow % rng.randint(1, 5), xx, yy, gz(xx, yy) - 30, rng.uniform(0, 360),
                        (hgt / 800.0,) * 3, group='RiverWillows', collision=True)
                    nw += 1
    # groyne stones (the groynes are terrain dams at -110 from fo_terrain)
    L = json.loads((OUT / 'layout.json').read_text())
    for g in L['r1']['groynes']:
        a = math.radians(g['skew'])
        ux, uy = math.sin(a), math.cos(a)
        ln = g['y1'] - g['y0']
        for t in np.arange(0.0, ln, 120.0):
            for off in (-140.0, 0.0, 140.0):
                if rng.random() < 0.45:
                    continue
                x = g['x'] + ux * t - uy * off + rng.uniform(-40, 40)
                y = g['y0'] + uy * t + ux * off + rng.uniform(-40, 40)
                s_ = rng.uniform(0.25, 0.5)
                ism(rng.choice(rocks), x, y, gz(x, y) - 40 * s_, rng.uniform(0, 360), (s_, s_, s_ * 0.7),
                    pitch=rng.uniform(-15, 15), roll=rng.uniform(-15, 15), group='Groynes')
                ng += 1
    return dict(willows=nw, reeds=nr, groyne_stones=ng)


AIR = '/Game/MilitaryAirport/Meshes/Props/'
FIELD_LAMP = ENV + 'IntroMission/LandingField/MI_LandingField_Lamp_%s'


def forge_field():
    """Soviet forward landing field on the Oder meadow: wire fence on the meadow (west) and river-side (south) edges
    with the open sides toward the town, a watchtower at each fenced corner, flood masts and drum pallets per pad,
    green pad lamps, amber taxi lamps between pads, a supply yard (fuel tank, crate stacks, tents, trucks), flags."""
    rng = random.Random(23)
    r = W.REG['forge_meadow']['rect']
    cx, cy = r['at']
    hx, hy = r['size'][0] / 2.0, r['size'][1] / 2.0
    n = 0
    pads = W.FEAT['forge_pads']['points']
    for x, y in pads:
        mesh('/Game/RTS_Survival/Blueprints/Environment/IntroMission/LandingField/SM_LandingPad_Soviet', x, y,
             gz(x, y) + 4.0, 0.0, 'Forge/Pads', ext=[1050.0, 1050.0], collision=False)
        for k, (u, v) in enumerate(((990, 990), (990, -990), (-990, -990), (-990, 990))):
            OUTD.setdefault('lamps', []).append(dict(x=r1(x + u), y=r1(y + v), z=r1(gz(x, y) + 14.0), colour='Green',
                                                     blink=[round(0.25 * pads.index([x, y]) + 0.04 * k, 2), 0.6, 1.2]))
        # flood mast at the pad's outer corner, drum pallet at the other
        ox = x + (1500.0 if x > cx else -1500.0)
        mesh(AIR + 'SM_FloodLight_2', ox, y - 1250.0, gz(ox, y - 1250.0), math.degrees(math.atan2(y - (y - 1250), x - ox)),
             'Forge/Kits')
        OUTD['lamps'].append(dict(x=r1(ox), y=r1(y - 1250.0), z=r1(gz(ox, y - 1250) + 900.0), colour='Red', sphere=True,
                                  blink=[round(rng.uniform(0, 1), 2), 0.8, 0.8]))
        px, py = ox, y + 1250.0
        mesh(AIR + 'SM_Pallet_1', px, py, gz(px, py), 0.0, 'Forge/Kits')
        for bi in range(2):
            for bj in range(3):
                mesh(AIR + 'SM_Barrel_1_Gasoline', px + 40 + bi * 70, py - 30 - bj * 55, gz(px, py) + 12.0,
                     rng.uniform(0, 360), 'Forge/Kits')
        n += 9
    # taxi lamps along the centre line between the pad pairs (x direction) and the exit line to the north gate
    for t in np.arange(cx - hx + 1200, cx + hx - 1200, 450.0):
        if all(math.hypot(t - px_, cy - py_) > 1300 for px_, py_ in pads):
            OUTD['lamps'].append(dict(x=r1(t), y=r1(cy), z=r1(gz(t, cy) + 6.0), colour='Amber',
                                      blink=[round((t - cx) / 4000.0, 2) % 1.0, 0.5, 1.0]))
    # fence all round on the perimeter track (round 2: the field must read as an enclosed base, not a dropped square):
    # a gate in the middle of the west, south and east runs and a 24 m gate where the Forge column leaves (north)
    fence_bp = ENV + 'DestructableEnvActor/Airport/BP_Airport_Dest_FenceWire'
    fx0, fx1, fy0, fy1 = cx - hx - 700, cx + hx + 700, cy - hy - 700, cy + hy + 700
    ap = W.FEAT['forge_spawn']['approach']
    gate_n = ap[0][1] + (ap[1][1] - ap[0][1]) * (fx1 - ap[0][0]) / (ap[1][0] - ap[0][0])
    runs = [((fx0, fy0), (fx1, fy0), [(fx0 + fx1) / 2.0], 800.0),          # west side (along x)
            ((fx0, fy1), (fx1, fy1), [(fx0 + fx1) / 2.0], 800.0),          # east side, toward the river
            ((fx0, fy0), (fx0, fy1), [(fy0 + fy1) / 2.0], 800.0),          # south side (along y)
            ((fx1, fy0), (fx1, fy1), [gate_n], 1200.0)]                    # north side: the column's exit
    hedge = ENV + 'DestructableEnvActor/Military/Barricades/BP_Military_Dest_Hedgehog'
    for a, b, gates, gw in runs:
        a, b = np.array(a), np.array(b)
        L = float(np.linalg.norm(b - a))
        tt = (b - a) / L
        along = 0 if abs(tt[0]) > 0.5 else 1
        for s0 in np.arange(0.0, L - 1, 600.0):
            q = a + tt * (s0 + 300.0)
            if any(abs(q[along] - g) < gw for g in gates):
                continue
            bp(fence_bp, q[0], q[1], math.degrees(math.atan2(tt[1], tt[0])), 'Forge/Fence', dz=-3.0)
            n += 1
        # gate posts: sandbag shoulders and a lamp each side
        for g in gates:
            for sgn in (-1, 1):
                q = a.copy()
                q[along] = g + sgn * (gw + 150.0)
                ism('/Game/SandBagPack/Mesh/SM_SandBag_Wall_01', q[0], q[1], gz(q[0], q[1]),
                    math.degrees(math.atan2(tt[1], tt[0])) + 90.0, (1.0, 1.0, 1.0), group='Forge', collision=True)
                OUTD['lamps'].append(dict(x=r1(q[0]), y=r1(q[1]), z=r1(gz(q[0], q[1]) + 160.0), colour='White',
                                          sphere=True, blink=[0.0, 1.0, 1.0]))
    # hedgehog belt 9 m outside the meadow-side runs (west, south), gaps opposite the gates
    for a, b, gates, gw in runs[0:1] + runs[2:3]:
        a, b = np.array(a), np.array(b)
        L = float(np.linalg.norm(b - a))
        tt = (b - a) / L
        out = np.array([tt[1], -tt[0]]) if runs[0][0] == tuple(a) and abs(tt[0]) > 0.5 else np.array([-tt[1], tt[0]])
        out = out if np.dot(out, a - np.array([cx, cy])) > 0 else -out
        along = 0 if abs(tt[0]) > 0.5 else 1
        for s0 in np.arange(300.0, L - 300, 520.0):
            q = a + tt * s0 + out * (900.0 + rng.uniform(-80, 80))
            if any(abs(q[along] - g) < gw + 900 for g in gates) or not INPLAY.contains(Point(*q)):
                continue
            bp(hedge, q[0], q[1], rng.uniform(0, 360), 'Forge/Hedgehogs')
            n += 1
    # sandbag nests at the four corners (L of three walls, open to the inside)
    for sx_, sy_ in ((-1, -1), (-1, 1), (1, -1), (1, 1)):
        ccx, ccy = cx + sx_ * (hx + 1300), cy + sy_ * (hy + 1300)
        for (dx, dy, yw) in ((sx_ * 260.0, 0.0, 90.0), (0.0, sy_ * 260.0, 0.0), (sx_ * 180.0, sy_ * 180.0, 45.0)):
            ism('/Game/SandBagPack/Mesh/SM_SandBag_Wall_01', ccx + dx, ccy + dy, gz(ccx + dx, ccy + dy), yw,
                (1.0, 1.0, 1.0), group='Forge', collision=True)
        n += 3
    # watchtowers at the fenced corner and at the two fence ends
    for x, y in ((cx - hx - 1100, cy - hy - 1100), (cx + hx + 1100, cy - hy - 1100), (cx - hx - 1100, cy + hy + 1100),
                 (cx + hx + 1100, cy + hy + 1100)):
        mesh('/Game/MilitaryBaseCamp/Meshes/SM_WatchTower', x, y, gz(x, y), rng.uniform(0, 90), 'Forge/Towers')
        n += 1
    # supply yard on the west side between the fence and the pads
    yx, yy = cx + 600.0, cy - hy + 900.0
    mesh(AIR + 'SM_FuelTank', yx - 1500, yy, gz(yx - 1500, yy), 90.0, 'Forge/Yard')
    for k in range(4):
        mesh(AIR + 'SM_Crate_Stack_04' if k % 2 else AIR + 'SM_Crate_Stack_05', yx - 400 + k * 450, yy - 150,
             gz(yx, yy), rng.choice([0, 90]), 'Forge/Yard')
    for k, (tx, ty) in enumerate(((yx + 1700, yy + 100), (cx - 2600, cy - hy + 800))):
        mesh('/Game/MilitaryBaseCamp/Meshes/SM_MilitaryTent', tx, ty, gz(tx, ty), 90.0 * k, 'Forge/Yard')
    for k, (tx, ty, yaw) in enumerate(((cx + 3300, cy - hy + 1500, 100.0), (cx + 3300, cy - hy + 2300, 95.0))):
        mesh('/Game/MillitaryBase/Meshes/SM_MilitaryTruck', tx, ty, gz(tx, ty), yaw, 'Forge/Yard')
    for k, (fx, fy) in enumerate(((cx + hx - 300, cy - hy + 300), (cx + hx - 300, cy + hy - 300),
                                  (cx - hx + 300, cy + hy - 300))):
        bp(ENV + 'DestructableEnvActor/Dest_SovietFlag', fx, fy, 0.0, 'Forge/Flags')
    mesh(ENV + 'Berlin/Boulevard/SM_BLV_WindSock', cx - hx + 900, cy + 500, gz(cx - hx + 900, cy + 500), 60.0,
         'Forge/Kits')
    # tyre-track decals in the trodden lanes from the pads to the exits
    for x, y in pads:
        for k in range(3):
            t = rng.uniform(0.2, 0.9)
            ex, ey = cx + hx + 600, cy + 1500
            qx, qy = x + (ex - x) * t, y + (ey - y) * t
            decal('/Game/RTS_Survival/Materials/Decals/MI_Decal_Dirt_0%d' % rng.randint(1, 4) if False else DEC % 9,
                  qx, qy, math.degrees(math.atan2(ey - y, ex - x)), 900.0, 400.0, sort=1, group='Forge')
    return n


def reserve():
    """areas the houses keep out of: hall + its tracks, bridge heads, station, Rathaus, church, landing field"""
    lead, tracks, yard = depot_lines()
    add_placed(rect_poly((HALL['x'], HALL['y']), (1, 0), (0, 1), -HALL['half'][0] - 600, HALL['half'][0] + 600,
                         -HALL['half'][1] - 700, HALL['half'][1] + 700))
    for pts in [lead, yard] + tracks:
        add_placed(LineString(pts).buffer(650))
    add_placed(BRIDGE_POLY.buffer(1600))
    add_placed(Polygon(W.rect_pts(W.REG['marienkirche']['rect'], 400.0)))
    add_placed(Polygon(W.rect_pts(W.REG['forge_meadow']['rect'], 1600.0)))
    add_placed(Polygon(W.REG['meadows']['polygon']).buffer(-200))


def station():
    """Hauptbahnhof ruin beside the main line on the plateau: a 30 m core row with wall cores at both ends, front
    to the east (the town side), a forecourt of heaps; platform edges as low walls along the track"""
    rng = random.Random(13)
    cx, cy = 13500.0, -37400.0
    X = np.array([0.0, 1.0])                 # front faces +Y (east)
    Y = np.array([-1.0, 0.0])
    yaw = math.atan2(X[1], X[0])
    ruin('E3_CoreRow', np.array([cx, cy]), yaw, rng, feet=PIECES['E3']['feet'], group='Station')
    for side in (-1, 1):
        c = np.array([cx + side * 2350.0, cy + 70.0])
        ruin('B7_WallCore', c, yaw, rng, feet=PIECES['B7']['feet'], group='Station')
    add_placed(rect_poly((cx, cy), X, Y, -900, 1200, -3300, 3300))
    for k in range(5):
        x, y = cx + rng.uniform(-2800, 2800), cy + rng.uniform(1300, 2300)
        s_ = rng.uniform(0.6, 0.9)
        bp(HEAP_BP + rng.choice(['Brick', 'Collapse_L', 'Concrete_A', 'Concrete_C']), x, y, rng.uniform(0, 360),
           'Station', scale=(s_, s_, s_))
    # platform edges
    for side in (-1, 1):
        yline = -39300.0 + side * 450.0
        wall_run(np.array([cx - 4500.0, yline]), np.array([cx + 4500.0, yline]), 'Low', rng, 'Station/Platforms',
                 breaks=0.2, arch_p=0.0)


def rathaus():
    rng = random.Random(17)
    cx, cy = W.REG['rathaus']['rect']['at']
    mk = W.REG['markt']['blob']['at']
    X = np.array([mk[0] - cx, mk[1] - cy], float)
    X /= np.linalg.norm(X)
    yaw = math.atan2(X[1], X[0])
    ruin('E2_Courtyard', np.array([cx, cy]), yaw, rng, group='Rathaus')
    add_placed(Polygon(W.rect_pts(W.REG['rathaus']['rect'], 300.0)))


def markt_ring():
    rng = random.Random(19)
    c = np.array(W.REG['markt']['blob']['at'], float)
    R = W.REG['markt']['blob']['r'] - 300.0 + 120.0 - 1150.0
    circ = [(c[0] + R * math.cos(a), c[1] + R * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 120)]
    EXTRA_LINES['markt'] = LineString(circ)
    n = 0
    for side in (-1, 1):
        o = offset_line(circ, side * 1150.0)
        if o.is_empty or Point(*c).distance(o) < R:
            continue
        n += terrace_side('markt', circ, 0, 'main', side, rng, clear=1150.0, menu=MENU['main'], tall=True,
                          group='Town/markt')
    return n


def frontage_fill(sid='main'):
    """round 9 (owner item 3: fo_metrics lists the stretches of town street with no standing house in the first 15 m):
    where the 15 m band behind the street edge holds no house, ruined facades stand on the building line every 6.4 m
    (B3 four-storey / B2 two-storey / B1 one-storey, a collapse heap behind some), so the street reads as a street
    and has cover; nothing on the plateau or ramps, the Markt, keep-clear zones, river banks or across another street"""
    rng = random.Random(77)
    pts, w, kind = W.STREETS[sid]
    ls = LineString(pts)
    houses = [Polygon([tuple(c + X * a + Y * b) for a, b in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))])
              for c, X, Y, x0, x1, y0, y1, _ in HOUSES]
    from shapely.strtree import STRtree
    tree = STRtree(houses) if houses else None
    others = unary_union([STREET_POLYS[o].buffer(150) for o in W.STREETS if o != sid])
    n = 0
    for side in (-1, 1):
        s = 300.0
        while s < ls.length - 300.0:
            p, t = frame_at(ls, s)
            nrm = np.array([-t[1], t[0]]) * side
            edge = p + nrm * (w / 2.0 + 100.0)
            band = LineString([tuple(edge), tuple(p + nrm * (w / 2.0 + 1500.0))]).buffer(320.0)
            pt = Point(*edge)
            cfg = DI.cfg_at(*edge)
            skip = ((cfg['main'] if sid == 'main' else cfg['frontage']) < 0.8 or
                    gz(*edge) > 300.0 or MARKT.contains(pt) or not PLAY.contains(pt) or
                    (tree is not None and any(h.intersects(band) for h in tree.geometries.take(tree.query(band)))))
            if not skip:
                X = -nrm                                  # facade front faces the street
                Y = np.array([-X[1], X[0]])
                c = p + nrm * (w / 2.0 + 230.0)
                poly = rect_poly(c, X, Y, -70.0, 70.0, -330.0, 330.0)
                zs = [gz(*q) for q in poly.exterior.coords]
                if (PLAY.contains(poly) and not BLOCKED.intersects(poly) and not placed_hit(poly) and
                        not others.intersects(poly) and not STREET_POLYS[sid].buffer(60).intersects(poly)
                        and max(zs) - min(zs) < 120.0):
                    yaw = math.atan2(X[1], X[0])
                    r = rng.random()
                    piece = 'B3_Facade4St' if r < 0.45 else ('B2_Facade2St_' + rng.choice('AB') if r < 0.85
                                                             else 'B1_Facade1St_' + rng.choice('AB'))
                    ruin(piece, c, yaw, rng, group='Town/frontage')
                    add_placed(poly)
                    HOUSES.append((c, X, Y, -70, 70, -330, 330, sid))
                    n += 1
                    if rng.random() < 0.45:
                        q = c - X * rng.uniform(350, 600) + Y * rng.uniform(-200, 200)
                        hp_ = Point(*q).buffer(260)
                        if not BLOCKED.intersects(hp_) and not placed_hit(hp_) and not others.intersects(hp_):
                            sc = rng.uniform(0.6, 0.85)
                            bp(HEAP_BP + rng.choice(['Brick', 'Collapse_S']), q[0], q[1], rng.uniform(0, 360),
                               'Town/frontage', scale=(sc, sc, sc))
                            add_placed(hp_)
                    s += 640.0
                    continue
            s += 200.0
    return n


INTERIOR_MENU = [('E5', 3.0), ('E7', 2.2), ('BPLOT', 2.0), ('E4', 1.0), ('E6', 0.6), ('B7', 0.3)]


def markt_dress():
    """round 5 (the Markt read as an empty pale square): a ring of dead lindens, collapse heaps and masonry cover in
    the square (clear of the tram, the street and the garrison zone), torn setts and scorch, a sandbag nest"""
    rng = random.Random(33)
    blob = W.REG['markt']['blob']
    c = np.array(blob['at'], float)
    r = blob['r'] - 500.0
    keep = unary_union([TRAM_POLY.buffer(500), STREET_POLYS['main'].buffer(300), KEEP])
    n = 0
    for a in np.arange(0.0, 2 * math.pi, math.radians(20.0)):
        p = c + np.array([math.cos(a), math.sin(a)]) * r * 0.82
        if not keep.contains(Point(*p)) and not placed_hit(Point(*p).buffer(250)):
            bp(TREE_BP, p[0], p[1], rng.uniform(0, 360), 'Town/markt/trees')
            n += 1
    for k in range(40):
        p = c + np.array([rng.uniform(-r, r), rng.uniform(-r, r)])
        if np.linalg.norm(p - c) > r * 0.75 or keep.buffer(200).contains(Point(*p)) or \
                placed_hit(Point(*p).buffer(400)):
            continue
        if k % 3 == 0:
            bp(KIT + 'Cover/BP_BerlinCover_%02d_MasonryBlock' % 10 if False else
               HEAP_BP + rng.choice(['Collapse_S', 'Brick', 'Block']), p[0], p[1], rng.uniform(0, 360), 'Town/markt/heaps',
               scale=(0.8,) * 3)
            add_placed(Point(*p).buffer(350))
            n += 1
        sz = rng.uniform(600, 1100)
        decal(DEC % rng.choice([11, 11, 9, 0, 3]), p[0], p[1], rng.uniform(0, 360), sz, sz * rng.uniform(0.6, 1.0),
              group='Markt', sort=2)
        n += 1
    return n





def ruin_spill():
    """round 2 (owner: "the ground is one plain grey-beige"): rubble spill decals at the house bases - brick fans and
    heaps where walls came down, plaster dust, charred timber in burnt shells, corner piles in the angles"""
    rng = random.Random(91)
    kinds = [(0, 3.0), (1, 2.0), (3, 1.4), (4, 1.5), (8, 1.2), (5, 0.6), (6, 0.8), (15, 0.8)]
    n = 0
    for c, X, Y, x0, x1, y0, y1, sid in HOUSES:
        if rng.random() > 0.75:
            continue
        for _ in range(rng.randint(1, 3)):
            k = rng.choices([a for a, _ in kinds], [w for _, w in kinds])[0]
            where = rng.random()
            if where < 0.45:            # spilling over the front toward the street
                u, v = x1 + rng.uniform(-100, 250), rng.uniform(y0, y1)
            elif where < 0.75:          # into the yard behind
                u, v = x0 - rng.uniform(-50, 350), rng.uniform(y0, y1)
            else:                       # along a side
                u, v = rng.uniform(x0, x1), rng.choice([y0, y1]) + rng.uniform(-150, 150)
            p = c + X * u + Y * v
            if KEEP.contains(Point(*p)) or TRAM_POLY.contains(Point(*p)):
                continue
            sz = rng.uniform(500, 1000)
            decal(DEC % k, p[0], p[1], rng.uniform(0, 360), sz, sz * rng.uniform(0.6, 1.0), group='RuinSpill',
                  sort=3)
            n += 1
    return n


def interiors(region, spacing, p_place, group, seed, gap=350.0, menu=None):
    """free-standing houses (Hinterhaeuser, villas, sheds) on a jittered grid inside the blocks, each turned to its
    nearest street; 3.5 m at least to any other house"""
    rng = random.Random(seed)
    lines = list(STREET_LINES.items()) + list(EXTRA_LINES.items())
    x0, y0, x1, y1 = region.bounds
    pts = [(x + rng.uniform(-0.35, 0.35) * spacing, y + rng.uniform(-0.35, 0.35) * spacing)
           for x in np.arange(x0, x1, spacing) for y in np.arange(y0, y1, spacing)]
    rng.shuffle(pts)
    prep_r = prep(region)
    n = 0
    for x, y in pts:
        p_here = DI.cfg_at(x, y)['interior_p'] if INPLAY.contains(Point(x, y)) else p_place
        if not prep_r.contains(Point(x, y)) or rng.random() > p_here:
            continue
        sid, ln = min(lines, key=lambda kv: kv[1].distance(Point(x, y)))
        q = ln.interpolate(ln.project(Point(x, y)))
        X = np.array([q.x - x, q.y - y])
        if np.linalg.norm(X) < 1.0:
            continue
        X /= np.linalg.norm(X)
        if rng.random() < 0.3:                 # some stand side-on to the street
            X = np.array([-X[1], X[0]]) * rng.choice([-1, 1])
        Y = np.array([-X[1], X[0]])
        mn = menu or INTERIOR_MENU
        name = rng.choices([m[0] for m in mn], [m[1] for m in mn])[0]
        P = PIECES[name]
        sc = rng.uniform(1.0, 1.12) if P.get('scale') else 1.0
        x0_, x1_ = P['x'][0] * sc, P['x'][1] * sc
        fy = P['fy'] * sc
        c = np.array([x, y])
        poly = rect_poly(c, X, Y, x0_, x1_, -fy / 2, fy / 2)
        if not footprint_ok(poly.buffer(gap, join_style=2), {k: STREET_CLEAR[W.STREETS[k][2]] for k in W.STREETS},
                            flat=70.0):
            continue
        if any(poly.distance(l) < 700 for l in EXTRA_LINES.values()):
            continue
        add_placed(poly)
        yaw = math.atan2(X[1], X[0])
        if name == 'BPLOT':
            bplot(c, X, Y, yaw, rng, False, group)
        else:
            piece = rng.choice(P['names'])
            feet = P['feet'][piece] if isinstance(P['feet'], dict) else P['feet']
            ruin(piece, c, yaw, rng, sc, sc, feet, group)
        HOUSES.append((c, X, Y, x0_, x1_, -fy / 2, fy / 2, sid if sid in W.STREETS else 'cross_1'))
        n += 1
    return n


BACKDROP_STREETS = {
    # Dammvorstadt (east bank) and the town beyond the north / south play edges: lanes + terraces, no gardens
    'far_w': [(-44000, 38700), (-21250, 38500)], 'far_e': [(21250, 38000), (44000, 38300)],
    'damm_2': [(-44000, 45400), (0, 44900), (44000, 45600)],
    'damm_1': [(-44000, 41900), (-20000, 41700), (0, 41400), (20000, 41600), (44000, 41800)],
    'damm_3': [(-44000, 48600), (0, 48300), (44000, 48800)],
    'damm_c5': [(-1000, 38400), (-800, 49500)], 'damm_c6': [(26000, 38200), (25500, 49500)],
    'damm_c7': [(-22000, 38600), (-22500, 49500)],
    'damm_c1': [(-12000, 38500), (-12000, 46000)], 'damm_c2': [(14000, 37900), (14000, 46000)],
    'damm_c3': [(-31000, 38600), (-31000, 46000)], 'damm_c4': [(31000, 38100), (31000, 46000)],
    'north_1': [(23000, -19000), (25500, -4000), (26000, 10000), (24500, 27500)],
    'north_2': [(33000, -19000), (34500, 0), (33500, 26500)],
    'north_c1': [(16000, -17500), (23000, -17000), (42000, -17500)],
    'north_c2': [(15000, -6000), (25300, -6200), (42000, -5800)], 'north_c3': [(13500, 8000), (26000, 9000), (42000, 9500)],
    'north_c4': [(12500, 20000), (24800, 21000), (42000, 21500)],
    'south_1': [(-23500, -19000), (-26000, -6000), (-26500, 4000), (-24500, 13000)],
    'south_2': [(-33000, -19000), (-34500, -4000), (-33500, 12000)],
    'south_c1': [(-15500, 4000), (-26300, 3800), (-42000, 4200)],
    'south_c2': [(-14500, -9000), (-25800, -8500), (-42000, -8000)],
    # round 7 (owner item 7, west edge read bare in the edge shots): the station quarter beyond the main line
    'west_1': [(-44000, -43600), (0, -44100), (44000, -43700)],
    'west_2': [(-44000, -47400), (0, -47000), (44000, -47500)],
    'west_c1': [(-14000, -40800), (-14200, -48400)], 'west_c2': [(9000, -40800), (9300, -48400)],
    'west_c3': [(30000, -40800), (29800, -48400)], 'west_c4': [(-32000, -40800), (-31800, -48400)],
}


def backdrop():
    rng = random.Random(29)
    n = 0
    for sid, raw in BACKDROP_STREETS.items():
        pts = W.fillet(raw, 2400.0, 200.0)
        EXTRA_LINES[sid] = LineString(pts)
    for sid, raw in BACKDROP_STREETS.items():
        pts = list(EXTRA_LINES[sid].coords)
        bl = backdrop_line(sid)
        for k, piece in enumerate(lane_pieces(sid, bl) if bl is not None else []):
            dense = W.resample(list(piece.coords), 1500.0)
            OUTD['lanes'].append(dict(bp=LANE_BP['sett'], name='%s_%d' % (sid, k), width=900.0, offset=17.0,
                                      points=[[r1(x), r1(y), r1(gz(x, y) + 120.0)] for x, y in dense]))
        for side in (-1, 1):
            n += terrace_side(sid, pts, 900.0, 'road', side, random.Random(zlib.crc32(('%s|%d' % (sid, side)).encode())), clear=800.0,
                              group='Backdrop/' + sid)
    return n


def detail():
    """brick rubble at the house fronts, dead trees along the streets, crate dumps at the garrisons"""
    rng = random.Random(1948)
    nb = nt = 0
    for c, X, Y, x0, x1, y0, y1, sid in HOUSES:
        for _ in range(rng.randint(0, 2)):
            a = c + X * (x1 + rng.uniform(60, 260)) + Y * rng.uniform(y0, y1)
            if any(ln.distance(Point(*a)) < 500 for ln in (STREET_LINES['main'],)) or TRAILS.contains(Point(*a)):
                continue
            for _ in range(rng.randint(3, 7)):
                p = a + np.array([rng.uniform(-170, 170), rng.uniform(-170, 170)])
                w = rng.uniform(65, 240)
                ism(BRICK + rng.choice('ABCD'), p[0], p[1], gz(*p) - 5, rng.uniform(0, 360), (w / 200.0,) * 3,
                    group='Bricks')
                nb += 1
    for sid, (pts, w, kind) in W.STREETS.items():
        ls = LineString(pts)
        for s in np.arange(rng.uniform(0, 2000), ls.length, 2600.0):
            if rng.random() < 0.55:
                continue
            p, t = frame_at(ls, s)
            q = p + np.array([-t[1], t[0]]) * rng.choice([-1, 1]) * (w / 2 + 120)
            if rng.random() > DI.cfg_at(*q)['tree_p'] or TRAILS.contains(Point(*q)):
                continue
            if KEEP.contains(Point(*q)) or on_bridge(*q, 800) or not INPLAY.contains(Point(*q)):
                continue
            bp(TREE_BP, q[0], q[1], rng.uniform(0, 360), 'Streets/trees')
            nt += 1
    for fid in ('g_depot', 'g_lane', 'g_markt', 'g_head_n', 'g_head_s', 'g_far', 'sub_1', 'sub_2'):
        x, y = W.FEAT[fid]['at']
        for i in range(3):
            for j in range(rng.randint(2, 3)):
                key = rng.choice(['CrateSmall', 'CrateBig', 'WoodPallet', 'Barrel'])
                px, py = x + 900 + i * 170, y + j * 165
                ism(CAMP + key, px, py, gz(px, py), rng.uniform(-10, 10), (1, 1, 1), group='Crates', collision=True)
    return nb, nt


# ================================================================================================ round 10: districts
# owner 2026-12-21, plan A (fo_districts.py): one purpose and one look per district, far less dressing, rubble trails
CAR_BP = ENV + 'Props/OldCars/Cover/BP_Cover_OldCar_'
BARR_BP = ENV + 'DestructableEnvActor/Military/Barricades/BP_Military_Dest_'
SANDBAG_BP = ENV + 'DestructableEnvActor/NaturalCover/SandBagWalls/BP_Cover_RusSandbags_'
CMT_BP = ENV + 'Berlin/Cemetery/BP_CMT_'
BREW_BP = ENV + 'Berlin/BreweryEnclave/Blueprints/BP_Berlin_Brewery'
CRATER_DEC = '/Game/RTS_Survival/Materials/Decals/CraterDirt/MI_Decal_Crater_Dirt_0%d'
PRINTS_DEC = '/Game/RTS_Survival/Materials/Decals/DirtTracks/MI_Decal_Dirt_Prints_0%d'
ZIL = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/ZilCargo/Meshes/SM_Destroyed_Zil'
CMT_HALF = {'01_HeadstoneRow': (119, 179), '02_HeadstonePair': (120, 179), '03_FamilyStele': (164, 128),
            '05_ToppledStones': (130, 200), '06_Obelisk': (133, 113), '07_MausoleumGable': (260, 173),
            '09_MausoleumRuin': (220, 190)}
ALL_STREET_CLEAR = {k: STREET_CLEAR[W.STREETS[k][2]] for k in W.STREETS}


def street_frame(x, y):
    """unit vectors at (x, y): X toward the nearest street centre line, Y along it"""
    ln = min(STREET_LINES.values(), key=lambda l: l.distance(Point(x, y)))
    q = ln.interpolate(ln.project(Point(x, y)))
    X = np.array([q.x - x, q.y - y])
    X = X / (np.linalg.norm(X) + 1e-9)
    return X, np.array([-X[1], X[0]])


def site(dist, rng, hx, hy, clear=None, flat=90.0, near=None, spread=None, tries=400, frame='street', yaw=None,
         pad=0.0):
    """a free footprint (half sizes hx along X, hy along Y) in a district: returns (centre, X, Y) and reserves it"""
    poly_d = DI.POLYS[dist]
    x0, y0, x1, y1 = poly_d.bounds
    clear = ALL_STREET_CLEAR if clear is None else clear
    for _ in range(tries):
        if near is not None:
            c = np.array(near, float) + np.array([rng.uniform(-spread, spread), rng.uniform(-spread, spread)])
        else:
            c = np.array([rng.uniform(x0, x1), rng.uniform(y0, y1)])
        if not poly_d.contains(Point(*c)):
            continue
        if yaw is not None:
            X = np.array([math.cos(math.radians(yaw)), math.sin(math.radians(yaw))])
            Y = np.array([-X[1], X[0]])
        elif frame == 'street':
            X, Y = street_frame(*c)
        else:
            a = rng.uniform(0, 2 * math.pi)
            X = np.array([math.cos(a), math.sin(a)])
            Y = np.array([-X[1], X[0]])
        poly = rect_poly(c, X, Y, -hx - pad, hx + pad, -hy - pad, hy + pad)
        if INPLAY.buffer(-800.0).contains(poly) and footprint_ok(poly, clear, flat=flat):
            add_placed(poly)
            return c, X, Y
    FAILR['site:' + dist] = FAILR.get('site:' + dist, 0) + 1
    return None


def deg(X):
    return math.degrees(math.atan2(X[1], X[0]))


def crater_decals():
    rng = random.Random(404)
    for x, y, r, dist in DI.CRATERS:
        sz = r * rng.uniform(2.2, 2.6)
        decal(CRATER_DEC % rng.randint(1, 6), x, y, rng.uniform(0, 360), sz, sz, group='Districts/Craters', sort=1)
    return len(DI.CRATERS)


def trails_dress():
    """owner pick A: 3 m trodden rubble trails through the blocks: a dirt track lane, boot prints, a breach heap each
    side of every mouth. In the enclosed infantry quarter (Altstadt, the Markt's north block) tank blockers run the
    whole length of the trail, so tanks cannot use it; in the open districts (churchyard, bridgehead) the trails are
    trodden paths over ground tanks can cross anyway (a blocker strip there would wall off the open lanes)"""
    rng = random.Random(303)
    n = dict(lanes=0, prints=0, blockers=0, heaps=0)
    for k_, (tid, t) in enumerate(DI.TRAILS.items()):
        pts = t['pts']
        dense = W.resample(pts, 1000.0)          # owner rule: even spline points, about a mesh length apart
        OUTD['lanes'].append(dict(bp=LANE_BP['track'], name='trail_' + tid, width=DI.TRAIL_W, offset=10.0 + 2.0 * (k_ % 2),
                                  points=[[r1(x), r1(y), r1(gz(x, y) + 120.0)] for x, y in dense]))
        n['lanes'] += 1
        ls = LineString(pts)
        for s in np.arange(rng.uniform(300, 900), ls.length - 300, 1100.0):
            p, tt = frame_at(ls, s)
            sz = rng.uniform(260, 360)
            decal(PRINTS_DEC % rng.randint(1, 3), p[0], p[1], deg(tt) + rng.uniform(-8, 8), sz, sz * 0.55,
                  group='Districts/Trails', sort=2)
            n['prints'] += 1
        for end in (0, -1):
            a = np.array(pts[end], float)
            b = np.array(pts[1 if end == 0 else -2], float)
            inward = (b - a) / (np.linalg.norm(b - a) + 1e-9)
            side = np.array([-inward[1], inward[0]])
            on_street = min(l.distance(Point(*a)) for l in STREET_LINES.values()) < 1200.0
            for sgn in (-1.0, 1.0):
                q = a + inward * rng.uniform(350, 650) + side * sgn * rng.uniform(380, 460)
                hp_ = Point(*q).buffer(220)
                if not placed_hit(hp_) and not KEEP.intersects(hp_) and not TRAM_POLY.intersects(hp_) and \
                        min(l.distance(Point(*q)) for l in STREET_LINES.values()) > 700:
                    sc = rng.uniform(0.55, 0.7)
                    bp(HEAP_BP + rng.choice(['Brick', 'Collapse_S']), q[0], q[1], rng.uniform(0, 360), 'Districts/Trails',
                       scale=(sc, sc, sc))
                    add_placed(hp_)
                    n['heaps'] += 1
        if t['district'] in DI.TANKPROOF_DISTRICTS:
            # 6 m strips along the trail, 4 m wide, from 1.5 m inside the kerb at each end
            s_ = 150.0
            while s_ < ls.length - 150.0:
                L = min(600.0, ls.length - 150.0 - s_)
                p, tt = frame_at(ls, s_ + L / 2.0)
                OUTD['volumes'].append(dict(bp=TANK_BLOCKER, x=r1(p[0]), y=r1(p[1]), z=r1(gz(*p)),
                                            yaw=round(deg(tt), 2), scale=[round(max(L, 100.0) / 64.0, 3),
                                                                          round(400.0 / 64.0, 3), 20.0]))
                n['blockers'] += 1
                s_ += L
    return n


def schussfeld_dress():
    """razed below the hill so the base has a field of fire: stub walls and heaps only, burnt trees, wire at the foot"""
    rng = random.Random(501)
    n = 0
    for k in range(9):
        s_ = site('schussfeld', rng, 80, 340, flat=120.0)
        if s_:
            c, X, Y = s_
            ruin(rng.choice(['B6_Stub_A', 'B6_Stub_B', 'B1_Facade1St_A', 'B1_Facade1St_B']), c, math.atan2(X[1], X[0]),
                 rng, group='Districts/Schussfeld')
            n += 1
    for k in range(7):
        s_ = site('schussfeld', rng, 260, 260, flat=150.0, frame='free')
        if s_:
            c, X, Y = s_
            sc = rng.uniform(0.6, 0.85)
            bp(HEAP_BP + rng.choice(['Brick', 'Collapse_S', 'Collapse_L', 'Concrete_A']), c[0], c[1], rng.uniform(0, 360),
               'Districts/Schussfeld', scale=(sc, sc, sc))
            n += 1
    for k in range(4):
        s_ = site('schussfeld', rng, 150, 150, flat=150.0, frame='free')
        if s_:
            bp(TREE_BP, s_[0][0], s_[0][1], rng.uniform(0, 360), 'Districts/Schussfeld')
            n += 1
    # wire at the foot of the face: short runs with wide gaps (the sappers' way up stays open)
    poly = DI.POLYS['schussfeld']
    half = W.STEP_RUN + W.BENCH_W / 2.0
    x0, _, x1, _ = poly.bounds
    for xa in np.arange(x0 + 1500.0, x1 - 1500.0, 2600.0):
        if rng.random() < 0.35:
            continue
        y = float(W.scarp_mid(xa)) + half + 700.0
        a, b = np.array([xa, y]), np.array([xa + 1200.0, float(W.scarp_mid(xa + 1200.0)) + half + 700.0])
        seg = rect_poly((a + b) / 2, (b - a) / np.linalg.norm(b - a), np.array([-(b - a)[1], (b - a)[0]]) /
                        np.linalg.norm(b - a), -650, 650, -120, 120)
        if poly.contains(seg) and footprint_ok(seg, ALL_STREET_CLEAR, flat=200.0):
            add_placed(seg)
            bp(BARR_BP + 'BarbedWireLong', (a[0] + b[0]) / 2, (a[1] + b[1]) / 2, deg(b - a), 'Districts/Schussfeld')
            n += 1
    for k in range(2):
        s_ = site('schussfeld', rng, 200, 200, flat=100.0, yaw=90.0)
        if s_:
            bp(SANDBAG_BP + 'Cornered', s_[0][0], s_[0][1], 90.0 + 45.0, 'Districts/Schussfeld')
            n += 1
    return n


def speicher_dress():
    """the freight-yard strip north of the back road: three brick warehouses and a vault block with open hardstanding
    between them, crates, pallets and lorry wrecks; long sight lines for the tank flank along the north road"""
    rng = random.Random(502)
    n = 0
    for k, yc in enumerate((-15000.0, -1500.0, 13000.0)):
        s_ = site('speicher', rng, 1150, 2450, near=(18900.0, yc), spread=1600.0, tries=600, frame='street',
                  flat=120.0, pad=200.0)
        if not s_:
            continue
        c, X, Y = s_
        # SM_FO_DepotHall: +X = doors, 48 m along X; here the long side runs along the road, doors to one end
        mesh(KITMESH + 'SM_FO_DepotHall', c[0], c[1], gz(*c) - 5.0, deg(Y), 'Districts/Speicher', ext=[2400.0, 1100.0])
        n += 1
        for j in range(rng.randint(2, 4)):
            q = c + Y * rng.choice([-1, 1]) * rng.uniform(2700, 3400) + X * rng.uniform(-600, 600)
            hp_ = Point(*q).buffer(300)
            if DI.POLYS['speicher'].contains(hp_) and not placed_hit(hp_) and not BLOCKED.intersects(hp_):
                for i in range(rng.randint(2, 4)):
                    key = rng.choice(['CrateBig', 'CrateSmall', 'WoodPallet', 'Barrel'])
                    ism(CAMP + key, q[0] + i * 180, q[1] + rng.uniform(-90, 90), gz(*q), rng.uniform(-10, 10), (1, 1, 1),
                        group='Speicher/Crates', collision=True)
                add_placed(hp_)
    s_ = site('speicher', rng, 1700, 1700, near=(19000.0, 24000.0), spread=2500.0, tries=600, flat=140.0)
    if s_:
        c, X, Y = s_
        bp(BREW_BP + 'Vaults', c[0], c[1], deg(X), 'Districts/Speicher')
        n += 1
    for k in range(3):
        s_ = site('speicher', rng, 350, 160, flat=120.0)
        if s_:
            ism(ZIL, s_[0][0], s_[0][1], gz(*s_[0]), deg(s_[1]) + rng.uniform(-30, 30), group='Speicher/Wrecks',
                collision=True)
            n += 1
    return n


def kirche_dress():
    """the churchyard round the Marienkirche: grave rows and steles west and south of the nave, a mausoleum, dead
    lindens round it; villas come from the district's sparse back-lot houses"""
    rng = random.Random(503)
    r = W.REG['marienkirche']['rect']
    cx, cy = r['at']
    n = 0
    names = ['01_HeadstoneRow'] * 5 + ['02_HeadstonePair'] * 3 + ['03_FamilyStele'] * 2 + ['05_ToppledStones'] * 2 + \
            ['06_Obelisk']
    for gx in np.arange(cx - 3200.0, cx + 3201.0, 480.0):
        for gy in np.arange(cy - 3600.0, cy + 3601.0, 430.0):
            if abs(gy - cy) < 1700.0 and abs(gx - cx) < 3400.0:       # the church itself + a 5 m walk round it
                continue
            if rng.random() < 0.3:
                continue
            name = rng.choice(names)
            hx, hy = CMT_HALF[name]
            c = np.array([gx + rng.uniform(-40, 40), gy + rng.uniform(-40, 40)])
            poly = rect_poly(c, (0, 1), (-1, 0), -hx, hx, -hy, hy)
            if not DI.POLYS['kirchviertel'].contains(poly) or not footprint_ok(poly, ALL_STREET_CLEAR, flat=60.0):
                continue
            add_placed(poly)
            bp(CMT_BP + name, c[0], c[1], 90.0 + rng.uniform(-4, 4), 'Districts/Churchyard')
            n += 1
    for name in ('07_MausoleumGable', '09_MausoleumRuin'):
        hx, hy = CMT_HALF[name]
        s_ = site('kirchviertel', rng, hx, hy, near=(cx, cy), spread=4500.0, yaw=90.0)
        if s_:
            bp(CMT_BP + name, s_[0][0], s_[0][1], 90.0, 'Districts/Churchyard')
            n += 1
    k = 0
    for a in np.linspace(0, 2 * math.pi, 16, endpoint=False):
        p = np.array([cx + 4600.0 * math.cos(a), cy + 3000.0 * math.sin(a)])
        hp_ = Point(*p).buffer(250)
        if DI.POLYS['kirchviertel'].contains(hp_) and not placed_hit(hp_) and not BLOCKED.intersects(hp_) and \
                min(l.distance(Point(*p)) for l in STREET_LINES.values()) > 900:
            bp(TREE_BP, p[0], p[1], rng.uniform(0, 360), 'Districts/Churchyard/Lindens')
            add_placed(hp_)
            k += 1
    return n, k


def brauerei_dress():
    """the depot's neighbour: the brewery hall and its vault block, scrap and a lorry in the yard"""
    rng = random.Random(504)
    n = 0
    s_ = site('depot', rng, 1300, 1300, near=(-18200.0, -5500.0), spread=2500.0, tries=600, flat=140.0, pad=150.0)
    if s_:
        c, X, Y = s_
        bp(BREW_BP + 'Hall', c[0], c[1], deg(X) + 90.0, 'Districts/Brauerei')
        n += 1
    for k in range(2):
        s_ = site('depot', rng, 350, 160, flat=120.0, near=(-17500.0, -9000.0), spread=4000.0)
        if s_:
            ism(ZIL, s_[0][0], s_[0][1], gz(*s_[0]), deg(s_[1]) + rng.uniform(-40, 40), group='Brauerei/Wrecks',
                collision=True)
            n += 1
    for k in range(6):
        s_ = site('depot', rng, 300, 300, frame='free', flat=200.0)
        if s_:
            sz = rng.uniform(500, 800)
            decal(DEC % 13, s_[0][0], s_[0][1], rng.uniform(0, 360), sz, sz * 0.8, group='Districts/Brauerei', sort=2)
    return n


def brueckenkopf_dress():
    """the fortified bridgehead: two hedgehog belts with wire across the open lots west of the bridge (gaps for the
    lanes), sandbag MG nests facing west, the craters from the barrage"""
    rng = random.Random(505)
    poly = DI.POLYS['brueckenkopf']
    n = dict(hedgehogs=0, wire=0, nests=0)
    clear = {k: v + 300.0 for k, v in ALL_STREET_CLEAR.items()}
    for yb in (20500.0, 25500.0):
        for xa in np.arange(poly.bounds[0] + 300.0, poly.bounds[2] - 300.0, 450.0):
            if rng.random() < 0.22:
                continue
            c = np.array([xa, yb + rng.uniform(-120, 120)])
            fp = Point(*c).buffer(170)
            if not poly.contains(fp) or not footprint_ok(fp, clear, flat=120.0):
                continue
            add_placed(fp)
            bp(BARR_BP + ('Hedgehog' if rng.random() < 0.75 else 'Hedgehog4'), c[0], c[1], rng.uniform(0, 360),
               'Districts/Brueckenkopf/Hedgehogs')
            n['hedgehogs'] += 1
        for xa in np.arange(poly.bounds[0] + 600.0, poly.bounds[2] - 600.0, 1400.0):
            if rng.random() < 0.4:
                continue
            c = np.array([xa, yb - 450.0])
            seg = rect_poly(c, (1, 0), (0, 1), -650, 650, -100, 100)
            if poly.contains(seg) and footprint_ok(seg, clear, flat=150.0):
                add_placed(seg)
                bp(BARR_BP + 'BarbedWireLong', c[0], c[1], 0.0, 'Districts/Brueckenkopf/Wire')
                n['wire'] += 1
    for k in range(5):
        s_ = site('brueckenkopf', rng, 200, 200, flat=100.0, yaw=0.0)
        if s_:
            bp(SANDBAG_BP + rng.choice(['Cornered', 'LongArc']), s_[0][0], s_[0][1], 270.0 + rng.uniform(-30, 30),
               'Districts/Brueckenkopf/Nests')
            n['nests'] += 1
    return n


def markt_extras():
    """the Markt as the armour arena: a few car wrecks for cover at the square's edge, nothing in the middle"""
    rng = random.Random(506)
    c0 = np.array(W.REG['markt']['blob']['at'], float)
    r = W.REG['markt']['blob']['r'] - 900.0
    keep = unary_union([TRAM_POLY.buffer(500), STREET_POLYS['main'].buffer(400), KEEP])
    n = 0
    for a in rng.sample(list(np.arange(0, 2 * math.pi, math.radians(30))), 12):
        if n >= 4:
            break
        p = c0 + np.array([math.cos(a), math.sin(a)]) * r
        fp = rect_poly(p, (math.cos(a + 1.3), math.sin(a + 1.3)), (-math.sin(a + 1.3), math.cos(a + 1.3)), -260, 260,
                       -120, 120)
        if keep.intersects(fp) or placed_hit(fp):
            continue
        add_placed(fp)
        bp(CAR_BP + rng.choice(['Sedan', 'Limousine', 'PanelVan', 'Compact']), p[0], p[1], math.degrees(a + 1.3),
           'Districts/Markt')
        n += 1
    return n


def main():
    rep = {}
    reserve()
    rep['junctions'] = junctions()
    rep['lanes'] = lanes()
    rep['street_decals'] = street_decals()
    rep['rail_tram'] = rail_panels(W.TRAM, 'FO_R1_Rail_Tram')
    rep['rail_main'] = rail_panels(W.fillet(W.RAIL_MAIN, 3000.0), 'FO_R1_Rail_Main')
    rep['catenary'] = catenary()
    rep['hill'] = hill()
    rep['depot'] = depot()
    rep['bridge'] = bridge()
    rep['river'] = river()
    rep['quays'] = quays()
    rep['forge'] = forge_field()
    station()
    rathaus()
    rep['markt'] = markt_ring()
    rep['markt_dress'] = markt_dress()
    FAILR.clear()
    rep['trails'] = trails_dress()
    rep['crater_decals'] = crater_decals()
    rep['speicher'] = speicher_dress()
    rep['brauerei'] = brauerei_dress()
    rep['kirche'] = kirche_dress()
    rep['brueckenkopf'] = brueckenkopf_dress()
    rep['schussfeld'] = schussfeld_dress()
    rep['markt_extras'] = markt_extras()
    rep['terraces'] = terraces()
    rep['frontage_fill'] = {k: frontage_fill(k) for k in ('main', 'back_n', 'back_s', 'gasse_4')}
    rep['terrace_fail_reasons'] = dict(FAILR)
    town = unary_union([ln.buffer(9000) for ln in STREET_LINES.values()]).intersection(INPLAY.buffer(2000))
    rep['interiors'] = interiors(town, 1400.0, 1.0, 'Town/interior', 5)
    # round 10: the Altstadt is the one dense quarter: a second, closer pass of back-lot houses between the trails
    rep['altstadt_interiors'] = interiors(DI.POLYS['altstadt'], 800.0, 1.0, 'Town/altstadt', 15, gap=150.0,
                                            menu=[('E7', 3.0), ('E5', 2.0), ('E6', 0.6)])
    rep['backdrop'] = backdrop()
    back = unary_union([ln.buffer(6000) for sid, ln in EXTRA_LINES.items() if sid != 'markt']).difference(INPLAY)
    rep['backdrop_interiors'] = interiors(back, 2600.0, 0.7, 'Backdrop/interior', 7)
    rep['gardens'] = gardens()
    rep['ruin_spill'] = ruin_spill()
    rep['detail'] = detail()
    # round 11: distinct layouts, crushables and the items Berlin has (own RNGs, on top of the finished dressing)
    if int(''.join(ch for ch in TAG if ch.isdigit()) or 0) >= 11:
        import fo_detail
        rep['r11'] = fo_detail.run(sys.modules[__name__])
    rep['terrace_fail_steps'] = FAIL[0]
    rep['fail_reasons'] = FAILR
    L = json.loads((OUT / 'layout.json').read_text())
    OUTD['skirt'] = L['r1']['skirt']
    OUTD['deck_z'] = DECK_Z
    OUTD['trails'] = {tid: dict(district=t['district'], pts=[[r1(x), r1(y)] for x, y in t['pts']],
                                length_m=round(DI.trail_length_m(tid), 1)) for tid, t in DI.TRAILS.items()}
    # street-centre points opposite each trail mouth (fo_verify: tank blocker strips must not cut the street)
    for tid, t in DI.TRAILS.items():
        mouths = []
        for end, sid in zip((0, -1), t['streets']):
            ln, _w = DI._street_lines()[sid]
            q = Point(*t['pts'][end])
            c = ln.interpolate(ln.project(q))
            mouths.append([r1(c.x), r1(c.y)])
        OUTD['trails'][tid]['mouths'] = mouths
    # ramp centrelines for fo_verify (tanks may only change level on a ramp)
    from shapely.ops import substring
    OUTD['ramps'] = {}
    for name, r in W.RAMPS.items():
        ln, _w = DI._street_lines()[r['street']]
        seg = substring(ln, float(r['s0']), float(r['s1']))
        n = max(2, int(seg.length / 500.0) + 1)
        OUTD['ramps'][name] = dict(half_w=float(r['width']) / 2.0,
                                   pts=[[r1(q.x), r1(q.y)] for q in (seg.interpolate(i / (n - 1.0), normalized=True)
                                                                     for i in range(n))])
    OUTD['report'] = rep
    (OUT / 'dress.json').write_text(json.dumps(OUTD))
    (OUT / 'walls.json').write_text(json.dumps(WALLS))
    print(json.dumps(rep))
    print('bps', len(OUTD['bps']), 'ism groups', len(OUTD['ism']), 'instances', sum(map(len, OUTD['ism'].values())),
          'decals', len(OUTD['decals']), 'volumes', len(OUTD['volumes']))


if __name__ == '__main__':
    main()
