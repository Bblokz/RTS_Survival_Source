"""Round 7: placement_r6.json -> placement_r7.json (whole list for the swap), round7_changes.json, wall_places7.json. placement.json stays as it is until main opens the window.
    python -B dry7.py; python -B make_round7.py
1 rims that face away or sideways get their _n7 piece   2 one tall thing every 15 to 28 m of these rims: trunks that grow from a ledge under the lip, trunks, root plates and fences that lie over it
3 Radixite field 3 moves with terrain's crystals, no crust near the rail at field 1   4 torn paving at terrain's six holes   5 nine dead oaks beside empty ways   6 plants out of the water (dry7.py)"""
import collections
import json
import math
import random
import sys

import numpy as np
from shapely.geometry import LineString, Point

sys.dont_write_bytecode = True
HERE = 'D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath/'
_s = open(HERE + 'make_placement.py').read()
g = {}
exec(_s[:_s.index("def walls():")], g)                                   # roads, lanes and what the others have placed
FREE, lanes, KEEP, roads = g['FREE'], g['lanes'], g['KEEP'], g['roads']
OUT, HOME = 'V:/RR_Velbert/heath/', '/Game/RTS_Survival/Blueprints/Environment/Velbert/Heath/'
LAY = json.load(open('V:/RR_Velbert/terrain/gen_r7/Ger_Velbert_layout.json'))
acts = json.load(open(OUT + 'placement_r6.json'))['actors']
r = random.Random(77)
kind = lambda a: a['class'].split('.')[-1][3:-2]      # noqa: E731
new, moved, gone, WHY = [], [], [], collections.Counter()
DEATH = ((22400, -12400), (22400, 8200), (24600, 30800))
others = []
import glob
for f in glob.glob('V:/RR_Velbert/*/placement.json'):
    if '/heath' not in f.replace('\\', '/'):
        others += [e['at'][:2] for e in json.load(open(f, encoding='utf-8-sig')).get('actors', [])]
others = np.array(others, float)


def add(n, x, y, yaw, s=1.0, z=None, dz=0.0, why='', **kw):
    e = dict(label='VEL_HEATH_%s_%04d' % (n, 7000 + len(new)), **{'class': HOME + 'BP_%s.BP_%s_C' % (n, n)}, at=[round(x, 1), round(y, 1), 0.0 if z is None else round(z, 1)], yaw=round(yaw % 360, 2), scale=round(s, 3), **kw)
    if z is None:
        e.update(ground=True, dz=dz)
    new.append(e)
    WHY[why] += 1


# ---- 1 rims ----
places = json.load(open(OUT + 'wall_places6.json'))
for p in places:
    p['mesh'] = p['mesh'].replace('_n6', '_n7')
json.dump(places, open(OUT + 'wall_places7.json', 'w'), indent=0)
for a in acts:
    if '_n6' in a['class']:
        a['class'], a['label'] = a['class'].replace('_n6', '_n7'), a['label'].replace('_n6', '_n7')
        WHY['wall piece changed'] += 1

# ---- 2 tall things ----
W = json.load(open(OUT + 'walls.json'))
tall = [a['at'][:2] for a in acts if any(k in kind(a) for k in ('Tree_Snag', 'Tree_Survivor', 'Tree_Root', 'Tree_Fence', 'Tree_Fallen'))]
ends = [f['ends'] for f in LAY['features'] if f.get('ends')]
openings = [LineString(e).buffer(f['width'] / 2 + 650) for f in LAY['features'] if f.get('ends') for e in [f['ends']]]
left, last = r.uniform(300, 900), None
seen = []
for a in [a for a in acts if '_Wall_' in kind(a) and kind(a).endswith('_n7')]:
    n = kind(a)
    w = W['SM_' + n[:-3]]
    L, bend, (x0, y0, z), yaw = w['length'] * a['scale'][0], math.radians(w['bend']), a['at'], math.radians(a['yaw'])
    if abs(x0) > 30800 or abs(y0) > 37600:
        continue
    s = left
    while s < L:
        t = bend * s / L
        lx, ly = (L / bend * math.sin(t), L / bend * (1 - math.cos(t))) if bend else (s, 0.0)
        x, y, f = x0 + lx * math.cos(yaw) - ly * math.sin(yaw), y0 + lx * math.sin(yaw) + ly * math.cos(yaw), yaw + t + math.pi / 2       # f looks out over the drop
        P = lambda d: (x + math.cos(f) * d, y + math.sin(f) * d)      # noqa: E731
        look = math.cos(f)                                               # 1 = faces away from the camera
        p = Point(x, y)
        if look < -0.45 or any(o.contains(p) for o in openings) or min(math.hypot(x - a_, y - b_) for a_, b_ in DEATH) < 2600 or roads.distance(p) < 250:
            s += 300
            continue
        if any(math.hypot(x - q[0], y - q[1]) < (420 if look > 0.3 else 600) for q in tall) or (len(others) and np.hypot(others[:, 0] - x, others[:, 1] - y).min() < 500) or any(math.hypot(x - a_, y - b_) < c_ for a_, b_, c_ in KEEP):
            s += 350
            continue
        k, deg = r.random(), math.degrees(f)
        opts = 'ledge' if k < 0.60 else 'fallen' if k < 0.76 else 'fence' if k < 0.90 else 'root'
        if opts == last and opts != 'ledge':
            opts = 'ledge'
        last = opts
        if opts == 'ledge':
            m, dep = r.choice((('Snag_c', 270), ('Snag_c', 230), ('Snag_d', 200), ('Snag_e', 300), ('Snag_a', 130), ('Snag_g', 90)))
            q = P(r.uniform(65, 95))
            add('VEL_Tree_' + m, *q, deg + r.uniform(-35, 35), r.uniform(0.92, 1.18), z=z - dep, why='trunk from a ledge under the lip', pitch=round(-r.uniform(5, 16), 1))
            if r.random() < 0.30:                                         # a thinner one beside it
                b = r.uniform(180, 330) * r.choice((-1, 1))
                q = (q[0] + math.cos(yaw + t) * b, q[1] + math.sin(yaw + t) * b)
                add('VEL_Tree_' + r.choice(('Snag_f', 'Snag_g')), *q, deg + r.uniform(-60, 60), r.uniform(0.9, 1.2), z=z - r.uniform(60, 110), why='trunk from a ledge under the lip', pitch=round(-r.uniform(8, 24), 1))
        elif opts == 'fallen':
            add('VEL_Tree_Fallen_a', *P(r.uniform(-60, 60)), deg + r.uniform(-32, 32), r.uniform(0.85, 1.1), z=z + 8, why='trunk over the edge', pitch=round(-r.uniform(3, 8), 1))
        elif opts == 'fence':
            add('VEL_Tree_Fence_' + r.choice('ab'), *P(r.uniform(-90, 10)), deg + r.uniform(-38, 38), 1.0, z=z - 6, why='fence over the edge', pitch=round(-r.uniform(5, 11), 1))
        else:
            add('VEL_Tree_Root_a', *P(-115), deg + r.uniform(-55, 55), r.uniform(0.75, 0.95), z=z + 2, why='uprooted trunk over the edge', pitch=round(-r.uniform(9, 15), 1))
        tall.append((x, y))
        seen.append((round(x), round(y)))
        s += r.uniform(1300, 2100) if look > 0.3 else r.uniform(1600, 2500)
    left = max(150, s - L)

# ---- 3 Radixite ----
old, now, turn = (17600, -12000), (17100, -17600), 150
rail = LineString([(-60000, 0), (-60001, 0)])
rails = [LineString(p['points']) for p in LAY['paths'] if p['kind'] == 'rail'] + [LineString([q[:2] for q in p['points']]) for k, p in LAY['roads'].items() if 'rail' in k]
banks = [a['at'][:2] for a in acts if 'Bank_' in kind(a)]
for a in list(acts):
    if 'RadCrust' not in kind(a):
        continue
    x, y = a['at'][:2]
    if math.hypot(x - old[0], y - old[1]) < 2200:
        c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
        dx, dy = x - old[0], y - old[1]
        q = [round(now[0] + dx * c - dy * s, 1), round(now[1] + dx * s + dy * c, 1)]
        if min((LineString([(b[0], b[1]), (b[0] + 1, b[1])]).distance(Point(q)) for b in banks), default=9e9) < 450:
            gone.append(a['label'])
            acts.remove(a)
            continue
        moved.append(dict(label=a['label'], was=[x, y], now=q))
        a['at'][:2], a['yaw'] = q, round((a['yaw'] + turn) % 360, 2)
        WHY['crust of field 3 moved'] += 1
    elif min((q.distance(Point(x, y)) for q in rails), default=9e9) < 480:             # 3 m from the rail axis to the rim of the piece
        gone.append(a['label'])
        acts.remove(a)
        WHY['crust off the rail'] += 1

# ---- 4 holes in the road: +X of the piece looks away from the road axis ----
for i, ((x, y), (ax, ay)) in enumerate((((-13959, -23468), (-14322, -23700)), ((-15425, -8573), (-14995, -8564)), ((-11296, 3940), (-11631, 4209)), ((-8355, 17056), (-7925, 17047)), ((20693, 5370), (21113, 5461)), ((25141, -14364), (25339, -13983))), 1):
    add('VEL_Break_%d' % i, x, y, math.degrees(math.atan2(y - ay, x - ax)), 1.0, why='torn paving at a hole', z=0.0)      # the piece carries the height of its own ground (gen_extra7.py)

# ---- 5 oaks ----
wires = np.array([q for q in [e['at'][:2] for f in glob.glob('V:/RR_Velbert/*/placement.json') if '/heath' not in f.replace('\\', '/') for e in json.load(open(f, encoding='utf-8-sig')).get('actors', []) if any(k in e['class'] for k in ('Pole', 'Mast', 'Telegraph'))]] or [(9e9, 9e9)], float)
cen = np.array([a['at'][:2] for a in acts if any(k in kind(a) for k in ('Tree_', 'Boulder', 'FieldWall'))], float)
lips = g['LIPS']
for i, (x, y) in enumerate(((-13900, -20700), (-15900, -10800), (-10300, 2900), (22200, 3600), (22300, 16600), (22600, 27800), (-23200, -6200), (4300, -24800), (-20800, 15200))):
    best = None
    for rad in range(0, 2600, 100):
        for t in range(0, 360, 15):
            q = (x + rad * math.cos(math.radians(t)), y + rad * math.sin(math.radians(t)))
            p = Point(q)
            if FREE.distance(p) < 350 or lanes.distance(p) < 520 or lips.distance(p) < 900 or roads.distance(p) < 480 or np.hypot(*(wires - q).T).min() < 1250 or np.hypot(*(cen - q).T).min() < 700 or min(math.hypot(q[0] - a_, q[1] - b_) for a_, b_ in DEATH) < 2600:
                continue
            best = q
            break
        if best:
            break
    print('oak', i, (x, y), '->', best and [round(v) for v in best], 'road %.1f m' % (roads.distance(Point(best)) / 100 + 2.5) if best else '')
    if best:
        add('VEL_Tree_Oak_' + 'abc'[i % 3], *best, r.uniform(0, 360), r.uniform(0.95, 1.15), dz=-6, why='dead oak')

# ---- 6 water ----
dry = json.load(open(OUT + 'round7_dry.json'))
for a in acts:
    if dry.get(a['label']):
        moved.append(dict(label=a['label'], was=a['at'][:2], now=dry[a['label']]))
        a['at'][:2] = dry[a['label']]
        WHY['plant out of the water'] += 1
labels = [a['label'] for a in acts + new]
assert len(labels) == len(set(labels))
json.dump(dict(package='heath', prefix='VEL_HEATH_', actors=acts + new), open(OUT + 'placement_r7.json', 'w'), indent=0)
json.dump(dict(new=[a['label'] for a in new], moved=moved, gone=gone, why=WHY), open(OUT + 'round7_changes.json', 'w'), indent=1)
print(len(acts + new), 'actors', dict(WHY), 'gone', gone)
