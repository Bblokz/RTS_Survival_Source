"""Positions of the vault package from the Warsaw layout -> Saved/Warsaw/vault/placement.json, rails.json and a clearance report.
    python make_placement.py"""
import json
import math

ROOT = 'D:/UE5Projects/RTS_Survival/'
OUT = ROOT + 'Saved/Warsaw/vault/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Vault/'
UPPER, PRAGA = 1200.0, 0.0
SILO_BLOCK, SILO_YAW = (16800, -18800), 18.0
SILOS = [(720, 520, 90), (720, -520, -90), (-120, 520, 90), (-120, -520, -90)]      # gen_vault.SILOS in cm
WEIGH, DUMP, JUNCTION = (-20800, -12600), (27200, -31500), (-19000, 32800)
WEIGH_YAW = 6.0
DUMP_YAW = -79.0                    # its mouth (local -X) looks at the dump road, east
MAIN_TRACK_Y = -377.0               # main track in the junction's own space
RAILS = {'rail_1': [(-31000, 29500), (-20500, 30500), (-13000, 33500), (-11500, 37500)], 'rail_2': [(-31000, 30600), (-21000, 31600), (-14200, 34300), (-12700, 37500)],
         'rail_3': [(-31000, 31700), (-24000, 32400), (-17500, 34900)], 'rail_4': [(-31000, 32800), (-25000, 33400), (-19500, 35300)]}
CAPTURE = (17900, -17600)
actors = []


def rot(p, yaw):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return p[0] * c - p[1] * s, p[0] * s + p[1] * c


def add(label, bp, x, y, z, yaw=0.0, tags=(), scale=1, ground=True, **props):
    actors.append(dict(label='WAR_VLT_' + label, **{'class': HOME + '%s.%s_C' % (bp, bp)}, at=[round(x, 1), round(y, 1), z], yaw=round(yaw, 1), scale=scale,
                       ground=ground, tags=list(tags), props=props))


def spill(label, kind, x, y, yaw):
    """A decal actor looks along its X: without the pitch it lies on edge and smears its picture over the ground."""
    add(label, 'BP_WAR_Spill_' + kind, x, y, UPPER, yaw)
    actors[-1]['pitch'] = -90.0


def around(name, origin, oyaw, z, items):
    for i, (bp, x, y, yaw) in enumerate(items):
        dx, dy = rot((x, y), oyaw)
        add('%s_%02d' % (name, i), bp, origin[0] + dx, origin[1] + dy, z, oyaw + yaw)


def smooth(pts, r=1400.0, n=6):
    """Round the corners of a track."""
    out = [pts[0]]
    for a, b, c in zip(pts, pts[1:], pts[2:]):
        def toward(p, q):
            d = math.dist(p, q)
            k = min(r, d * 0.45) / d
            return p[0] + (q[0] - p[0]) * k, p[1] + (q[1] - p[1]) * k
        s, e = toward(b, a), toward(b, c)
        for i in range(n + 1):
            t = i / n
            out.append(tuple((1 - t) ** 2 * s[k] + 2 * t * (1 - t) * b[k] + t * t * e[k] for k in (0, 1)))
    return out + [pts[-1]]


# ---- the vault. Every silo stands on the same ground height as the plinth, so they are seated together, not one by one.
add('VaultBase', 'BP_WAR_VaultBase', *SILO_BLOCK, UPPER, SILO_YAW)
for k, (x, y, yaw) in enumerate(SILOS):
    dx, dy = rot((x, y), SILO_YAW)
    add('Silo_%d' % (k + 1), 'BP_WAR_Silo', SILO_BLOCK[0] + dx, SILO_BLOCK[1] + dy, UPPER, SILO_YAW + yaw, ['WAR_Silo_%d' % (k + 1)], silo_number=k + 1)
# The fort wall's inner foot is at local x -1652: one row of stock beside the plinth on that side, the rest north and south.
# The drives (7 m) run at local y +1950 and -2300. check_citadel.py tests both.
around('VaultStock', SILO_BLOCK, SILO_YAW, UPPER, [
    ('BP_WAR_SackPile', -1355, 230, 8), ('BP_WAR_SackPile', -1350, 560, -5), ('BP_WAR_SeedPallet', -1350, -120, 4), ('BP_WAR_SeedPallet', -1355, -430, -5),
    ('BP_WAR_GrainCrateOpen', -900, -1400, 25), ('BP_WAR_GrainHeap_L', -200, -1490, 0), ('BP_WAR_GrainHeap_M', 450, -1480, 0),
    ('BP_WAR_GrainCrate', -640, -1330, 12), ('BP_WAR_GrainCrate', -650, -1480, -6),
    ('BP_WAR_SackWall', -900, 1420, 90), ('BP_WAR_SackWall', -520, 1430, 88), ('BP_WAR_SackPile', -160, 1390, 84)])
for i, (n, x, y, yaw) in enumerate((('Fan', 300, 1560, 90), ('Scatter', -420, 1560, 40), ('Streak', 900, -1750, 0), ('Scatter', 0, -1560, 0), ('Fan', 380, -1560, -90))):
    dx, dy = rot((x, y), SILO_YAW)
    spill('Spill_%02d' % i, n, SILO_BLOCK[0] + dx, SILO_BLOCK[1] + dy, SILO_YAW + yaw)
# ---- weigh station, ammunition dump, rail junction
# its road comes from the north: the deck (local y +260) lies on the road's axis, the board faces the camera side (south)
_dx, _dy = rot((0, -260), WEIGH_YAW)
WEIGH = WEIGH[0] + _dx, WEIGH[1] + _dy
add('WeighStation', 'BP_WAR_WeighStation', *WEIGH, UPPER, WEIGH_YAW, ['WAR_Weigh'])
around('WeighStock', WEIGH, WEIGH_YAW, UPPER, [('BP_WAR_SackPile', -560, -330, 90), ('BP_WAR_SeedPallet', -570, -700, 80), ('BP_WAR_SackWall', -900, -150, 0), ('BP_WAR_GrainHeap_M', 620, 760, 0)])
dx = WEIGH[0] + 250, WEIGH[1] + 280
spill('WeighSpill_00', 'Streak', *dx, 0.0)
add('AmmoDump', 'BP_WAR_AmmoDump', *DUMP, UPPER, DUMP_YAW, ['WAR_Dump'])
a, b = RAILS['rail_2'][1], RAILS['rail_2'][2]
yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
u = rot((1, 0), yaw)
t = (JUNCTION[0] - a[0]) * u[0] + (JUNCTION[1] - a[1]) * u[1]
foot = a[0] + u[0] * t, a[1] + u[1] * t
nx, ny = rot((0, 1), yaw)
J = foot[0] - nx * MAIN_TRACK_Y, foot[1] - ny * MAIN_TRACK_Y
add('RailJunction', 'BP_WAR_RailJunction', *J, PRAGA, yaw, ['WAR_Junction'])
lines = []
for name, pts in RAILS.items():
    p = smooth(pts)
    if name == 'rail_2':                                # leave out the 30 m that the junction brings itself
        cut0, cut1 = (foot[0] - u[0] * 1500, foot[1] - u[1] * 1500), (foot[0] + u[0] * 1500, foot[1] + u[1] * 1500)
        lines.append([q for q in p if (q[0] - cut0[0]) * u[0] + (q[1] - cut0[1]) * u[1] < -50] + [cut0])
        lines.append([cut1] + [q for q in p if (q[0] - cut1[0]) * u[0] + (q[1] - cut1[1]) * u[1] > 50])
    else:
        lines.append(p)
json.dump(dict(lines=[[[round(q[0] - JUNCTION[0], 1), round(q[1] - JUNCTION[1], 1), 0.0] for q in ln] for ln in lines]), open(OUT + 'rails.json', 'w'), indent=1)
# the Praga tracks are Escarpment's BP_WAR_Goods_Track_* (its placement.json, WAR_ESC_Goods_Track_*); BP_WAR_RailTracks is no longer placed
json.dump(dict(package='Vault', prefix='WAR_VLT_', actors=actors), open(OUT + 'placement.json', 'w'), indent=1)

# ---- clearances against the layout's roads and points
layout = json.load(open(next(p for p in (ROOT + 'MapDesigner/Warsaw/warsaw_C.layout.json', ROOT + 'Saved/Warsaw/layout/warsaw_C.layout.json') if __import__('os').path.exists(p))))
roads = []


def walk(o, name=''):
    if isinstance(o, dict):
        n = str(o.get('id', o.get('name', name)))
        for k in ('points', 'path', 'pts'):
            if isinstance(o.get(k), list) and o[k] and isinstance(o[k][0], (list, tuple)):
                roads.append((n, str(o.get('type', o.get('kind', ''))), o.get('width'), o[k]))
        for k, v in o.items():
            walk(v, n)
    elif isinstance(o, list):
        for v in o:
            walk(v, name)


walk(layout)


def seg(p, a, b):
    vx, vy = b[0] - a[0], b[1] - a[1]
    t = max(0, min(1, ((p[0] - a[0]) * vx + (p[1] - a[1]) * vy) / max(vx * vx + vy * vy, 1)))
    return math.dist(p, (a[0] + vx * t, a[1] + vy * t))


print(len(actors), 'actors; junction moved %.0f cm to meet its track, yaw %.1f' % (math.dist(J, JUNCTION), yaw))
for n, p in (('vault', SILO_BLOCK), ('weigh', WEIGH), ('dump', DUMP), ('junction', J)):
    near = sorted((min(seg(p, a, b) for a, b in zip(q, q[1:])), i, k, w) for i, k, w, q in roads if len(q) > 1)[:5]
    print(n, [(i, k, w, round(d / 100, 1)) for d, i, k, w in near], 'm')
print('capture point to nearest stock %.1f m' % min(math.dist(CAPTURE, a['at'][:2]) / 100 for a in actors if 'Stock' in a['label']))
if __import__('sys').argv[1:] == ['roads']:
    for i, k, w, q in roads:
        if i in ('rd_acc7', 'rd_acc10', 'rd_dumprd', 'rd_dumpw'):
            print(i, w, q)
