"""check_citadel.py: footprints of the vault placement against the Citadel placement, and against the drives inside the court.
Footprint = turned mesh bounds from both Blender kits. Prints every pair nearer than CLEAR cm. Exit code = number of findings."""
import json
import math
import sys

ROOT = 'D:/UE5Projects/RTS_Survival/'
KIT = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/'
CLEAR, LANE = 100.0, 700.0          # free gap to a wall; width of a drive (two medium tanks do not need to pass)
VAULT, YAW = (16800.0, -18800.0), 18.0
SPILL = dict(Fan=(330, 330), Streak=(300, 300), Scatter=(260, 260), Scorch=(900, 900))     # vault_build.py


def turn(p, yaw, o=(0, 0)):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return o[0] + p[0] * c - p[1] * s, o[1] + p[0] * s + p[1] * c


def quad(lo, hi, a):
    return [turn(p, a['yaw'], a['at']) for p in ((lo[0], lo[1]), (hi[0], lo[1]), (hi[0], hi[1]), (lo[0], hi[1]))]


def seg(p, a, b):
    vx, vy = b[0] - a[0], b[1] - a[1]
    t = max(0, min(1, ((p[0] - a[0]) * vx + (p[1] - a[1]) * vy) / max(vx * vx + vy * vy, 1e-9)))
    return math.dist(p, (a[0] + vx * t, a[1] + vy * t))


def inside(p, q):
    s = [(b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0]) for a, b in zip(q, q[1:] + q[:1])]
    return all(x >= 0 for x in s) or all(x <= 0 for x in s)


def cross(a, b, c, d):
    o = lambda p, q, r: (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0])
    return o(a, b, c) * o(a, b, d) < 0 and o(c, d, a) * o(c, d, b) < 0


def gap(q, r):
    """Distance of two convex outlines (r may be a line of two points); 0 when they touch."""
    e, f = list(zip(q, q[1:] + q[:1])), list(zip(r, r[1:] + r[:1]))
    if any(cross(a, b, c, d) for a, b in e for c, d in f) or inside(r[0], q) or (len(r) > 2 and inside(q[0], r)):
        return 0.0
    return min([seg(p, a, b) for p in q for a, b in f] + [seg(p, a, b) for p in r for a, b in e])


mine = json.load(open(ROOT + 'Saved/Warsaw/vault/placement.json'))['actors']
cit = json.load(open(ROOT + 'Saved/Warsaw/citadel/placement.json'))['actors']
rv, rc = json.load(open(KIT + 'WarsawVault/report.json')), json.load(open(KIT + 'WarsawCitadel/citadel_kit.json'))['meshes']
MESH = dict(VaultBase='SM_WAR_VaultBase', Silo='SM_WAR_Silo', WeighStation='SM_WAR_Weigh_Base', AmmoDump='SM_WAR_AmmoDump', RailJunction='SM_WAR_Junction')
# buildings that are not one box: plinth, dock ramp, stairs / deck, hut with its roof, board
PARTS = dict(VaultBase=[(-1172, -1172, 1172, 1172), (-1410, -1040, -1150, -620), (-1300, 760, -1150, 1040)],
             WeighStation=[(-840, 7, 840, 513), (-390, -465, 130, 35), (140, -996, 560, -430)])
# angled walls whose turned bounds overstate them: gap measured on the mesh itself, in cm
MEASURED = {('WAR_VLT_VaultBase', 'WAR_CIT_B5_ReentrantL'): 245}
bp = lambda a: a['class'].split('/')[-1].split('.')[0]
walls = []
for a in cit:
    m = rc.get(bp(a).replace('BP_', 'SM_'))
    if m:
        lo, hi = m['bounds_m_unreal']
        walls.append((a['label'], quad([v * 100 for v in lo], [v * 100 for v in hi], a), True))
    else:
        walls.append((a['label'], quad((-300, -300), (300, 300), a), False))
at = lambda x, y: turn((x, y), YAW, VAULT)
capture = (17900.0, -17600.0)
drives = {'second way to the capture point': [(16372, -12695), (16900, -13900), capture], 'inner gate to the capture point': [(19777, -20564), (18600, -19700), capture],
          'capture point to silos 1 and 3': [capture, at(900, 1950), at(-300, 1950)], 'inner gate to silos 2 and 4': [(19777, -20564), at(720, -2300), at(-300, -2300)]}


def shapes(a):
    n = bp(a).replace('BP_WAR_', '')
    if n in PARTS:
        return [quad(b[:2], b[2:], a) for b in PARTS[n]]
    if n.startswith('Spill_'):
        h = SPILL[n[6:]]
        return [quad((-h[0], -h[1]), h, a)]
    k = rv[MESH.get(n, 'SM_WAR_' + n)]
    return [quad(k['lo'], k['hi'], a)]


bad = 0
for a in mine:
    n = bp(a).replace('BP_WAR_', '')
    if n == 'RailTracks':
        continue
    q = shapes(a)
    near = sorted((MEASURED.get((a['label'], l)) or round(min(gap(o, w) for o in q)), l + ('' if known else ' (size guessed)')) for l, w, known in walls)
    hits = [x for x in near if x[0] < CLEAR]
    lanes = []
    if 'Stock' in a['label']:
        lanes = [(round(d), l) for l, p in drives.items() for d in [min(gap(o, [u, v]) for o in q for u, v in zip(p, p[1:]))] if d < LANE / 2]
    bad += len(hits) + len(lanes)
    print('%-20s %-16s nearest %5d cm %-22s %s' % (a['label'][8:], n, near[0][0], near[0][1][8:], 'WALL %s ' % hits * bool(hits) + 'DRIVE %s' % lanes * bool(lanes)))
solid = [(a['label'], shapes(a)) for a in mine if not any(w in a['class'] for w in ('Spill', 'Silo', 'RailTracks'))]
for i, (l, q) in enumerate(solid):
    for l2, q2 in solid[i + 1:]:
        if min(gap(o, o2) for o in q for o2 in q2) <= 0:
            bad += 1
            print('OVERLAP', l, l2)
print('findings', bad)
sys.exit(min(bad, 100))
