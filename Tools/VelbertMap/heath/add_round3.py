"""Round 3: adds to the reviewed placement (placement_r2.json), moves nothing that is on the map. -> placement.json, placement_r3_new.json, placement_plan_r3.png
    north rims (dead trees, rail fences, broken field walls in groups), cover beside the ramp feet, scree and brook stones in the ravines, growth in groups inside the play area."""
import collections
import json
import math
import random
import sys

import numpy as np
from shapely.geometry import LineString, Point

sys.dont_write_bytecode = True
HERE = 'D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath/'
src = open(HERE + 'make_placement.py').read()
g = {}
exec(src[:src.index("def walls():")], g)                                  # helpers and what the others have placed
OUT, LAY, R, FREE, LIPS, KEEP, ground, flat, lanes, cls = [g[k] for k in ('OUT', 'LAY', 'R', 'FREE', 'LIPS', 'KEEP', 'ground', 'flat', 'lanes', 'cls')]
r = random.Random(1229)
base = json.load(open(OUT + 'placement_r2.json'))['actors']
new = []
DEATH = ((22400, -12400), (22400, 8200), (24600, 30800))
FEAT = {f['id']: f for f in LAY['features']}
SOLID = [e for e in base if not any(k in e['class'] for k in ('_Wall_', 'RadCrust', 'CraterRim'))]
grid = collections.defaultdict(list)


def note(x, y):
    grid[int(x // 1000), int(y // 1000)].append((x, y))


for e in SOLID:
    note(*e['at'][:2])


def near(x, y):
    a, b = int(x // 1000), int(y // 1000)
    return min((math.hypot(x - p, y - q) for i in (-1, 0, 1) for j in (-1, 0, 1) for p, q in grid[a + i, b + j]), default=1000.0)


_w = json.load(open('V:/RR_Velbert/terrain/gen/nav_ways.json'))              # every way that terrain tests, the enemy column's own legs too
WAYS = [LineString([q[:2] for q in e['way']]) for m in _w['routes'].values() for e in m.values() if e and len(e.get('way', ())) > 1]
WAYS = g['unary_union'](WAYS + [LineString([a[:2], b[:2]]) for _, a, b in _w['strict']])


def off_way(x, y, half):
    """Room for a heavy tank (navigation radius 2 m) beside a solid piece."""
    return WAYS.distance(Point(x, y)) > half + 420


def death(x, y):
    return min(math.hypot(x - a, y - b) for a, b in DEATH)


def add(n, x, y, yaw, s=1.0, dz=0.0, why=''):
    if any(math.hypot(x - a, y - b) < k for a, b, k in KEEP):
        return
    new.append(dict(label='VEL_HEATH_%s_%04d' % (n.replace('BP_VEL_', ''), 3000 + len(new)), **{'class': cls(n)}, at=[round(x, 1), round(y, 1), 0.0], yaw=round(yaw % 360, 2), scale=round(s, 3), ground=True, dz=dz))
    new[-1]['_'] = why
    note(x, y)


# ---- 1. north rims ----
W = [w for w in json.load(open(OUT + 'wall_places.json')) if w['at'][2] > 800 and w['play']]
RUNS = [w for w in W if -math.sin(math.radians(w['yaw'])) > 0.35]
done, plan, s = 0.0, [], 0.0
for w in RUNS:                                                            # points every 2 m along the rims, in the order of the chain
    a = math.radians(w['yaw'])
    L = {'S12': 1200, 'S9': 900, 'S6': 600}.get(w['mesh'].split('_')[3], 700) * w['sx']
    if plan and math.hypot(plan[-1][0] - w['at'][0], plan[-1][1] - w['at'][1]) > 500:
        s += 5000                                                         # a new rim
    for k in range(int(L // 200)):
        plan.append((w['at'][0] + math.cos(a) * 200 * k, w['at'][1] + math.sin(a) * 200 * k, w['yaw'], s))
        s += 200
RIM_M = len(plan) * 2


def back(p, along, d):
    """A seat d cm behind the lip and along cm further."""
    a = math.radians(p[2])
    return p[0] + math.cos(a) * along + math.sin(a) * d, p[1] + math.sin(a) * along - math.cos(a) * d


def seat(x, y, gap, tol=95):
    pt = Point(x, y)
    return not FREE.contains(pt) and death(x, y) > 2900 and near(x, y) > gap and flat(x, y, 120, tol)


i = 0
last = None
while i < len(plan):
    kind = r.choice([k for k in ('wall', 'fence', 'trees', 'fence', 'trees') if k != last])
    burnt = ground(*back(plan[i], 0, 600)) > 960                             # the closed stump hill: plain trees, elsewhere those that tanks push over
    tail = '' if burnt else '_Crush'
    n0 = len(new)
    m = r.randint(9, 17)                                                  # 18 to 34 m long
    g_ = plan[i:i + m]
    g_ = [p for p in g_ if p[3] - g_[0][3] < 5000]
    if kind in ('wall', 'fence') and len(g_) >= 4:
        k, d = 0, r.uniform(330, 390)                                    # the ground starts to fall 2.6 m behind the lip
        while k + 3 < len(g_):
            n, half = r.choice((('FieldWall_a', 380), ('FieldWall_b', 300))) if kind == 'wall' else r.choice((('Tree_Fence_a', 390), ('Tree_Fence_b', 295)))
            x, y = back(g_[k], half, d + r.uniform(-30, 30))
            if seat(x, y, 230) and all(LIPS.distance(Point(*back(g_[k], half + q, d))) > 130 for q in (-half, half)):
                add('BP_VEL_' + n, x, y, g_[k][2] + r.gauss(0, 2.5) + r.choice((0, 180)), r.uniform(0.94, 1.06), -4, 'rim')
            k += math.ceil(half * 2 / 200) + (r.random() < 0.3)
        for _ in range(r.choice((1, 1, 2, 3))):
            x, y = back(r.choice(g_), r.uniform(-100, 100), r.uniform(500, 700))
            if seat(x, y, 260):
                add('BP_VEL_Tree_' + r.choice(('Snag_c', 'Snag_d', 'Snag_e')) + tail, x, y, r.uniform(0, 360), r.uniform(0.75, 1.0), 0, 'rim')
    else:
        for _ in range(r.randint(5, 9)):
            x, y = back(r.choice(g_), r.uniform(-150, 150), r.uniform(290, 640))
            if seat(x, y, 150):
                add('BP_VEL_Tree_' + r.choice(('Snag_c', 'Snag_d', 'Snag_e', 'Snag_f', 'Snag_g', 'Snag_b')) + tail, x, y, r.uniform(0, 360), r.uniform(0.75, 1.1), 0, 'rim')
        if r.random() < 0.6:
            x, y = back(r.choice(g_), 0, r.uniform(290, 480))
            if seat(x, y, 200):
                add('BP_VEL_Tree_' + r.choice(('Stump_a', 'Stump_b', 'Stump_c', 'Fallen_b')), x, y, r.uniform(0, 360), r.uniform(0.85, 1.1), 0, 'rim')
    if len(new) > n0:
        last = kind
    i += m + r.choice((1, 2, 3, 4, 6))                                       # 2 to 12 m of open edge

# ---- 2. cover beside the ramp feet ----
report = {}
for k in ('r1', 'r2', 'r3', 'r4', 'r5', 'r6'):
    f, t = [np.array(q[:2], float) for q in FEAT[k]['ends']]
    u = (f - t) / np.hypot(*(f - t))
    v = np.array([-u[1], u[0]])
    got = []
    for n, scale, turn, wide in (('Boulder_a', 1.08, None, 210), ('FieldWall_c', 1.0, 90, 400), ('Boulder_b', 1.4, None, 230), ('FieldWall_c', 0.95, 62, 370), ('Boulder_a', 1.0, None, 200)):
        for _ in range(900):
            a, side = r.uniform(-250, 2300), r.choice((-1, 1)) * r.uniform(700 + wide, 2100)
            p = f + u * a + v * side
            d = float(np.hypot(*(p - f)))
            if not 1000 <= d <= 2500 or sum(1 for q in got if (q[1] > 0) == (side > 0)) > 2:
                continue
            if FREE.distance(Point(*p)) < wide - 180 or LIPS.distance(Point(*p)) < 550 or death(*p) < 2950 or near(*p) < 420 or not flat(*p, 220, 60) or not off_way(*p, wide):
                continue
            yaw = r.uniform(0, 360) if turn is None else math.degrees(math.atan2(u[1], u[0])) + turn * (1 if side > 0 else -1) + r.gauss(0, 6)
            add('BP_VEL_' + n, *p, yaw, scale, -8, 'ramp')
            got.append((n, side, round(d / 100)))
            break
    report[k] = [(n, round(q / 100), d) for n, q, d in got]
print('RAMPS (piece, metres to the side of the middle line, metres from the foot)', *report.items(), sep='\n  ')

# ---- 3. ravines: scree at the wall feet, large stones along the brook ----
near_wall = [w for w in json.load(open(OUT + 'wall_places.json')) if w['run'].startswith('ravine')]
for w in near_wall:
    if r.random() > 0.42:
        continue
    a = math.radians(w['yaw'])
    n, half = r.choice((('Talus_a', 500), ('Talus_c', 620), ('Talus_b', 340), ('Fall_c', 430)))
    x, y = w['at'][0] + math.cos(a) * 450 - math.sin(a) * 125, w['at'][1] + math.sin(a) * 450 + math.cos(a) * 125
    if near(x, y) > 480 and not FREE.contains(Point(x - math.sin(a) * 300, y + math.cos(a) * 300)) and ground(x - math.sin(a) * 260, y + math.cos(a) * 260) < -700:
        add('BP_VEL_' + n, x, y, w['yaw'], r.uniform(0.85, 1.1), -6, 'ravine')
        if new[-1]['_'] == 'ravine' and 'dz' in new[-1]:
            new[-1]['at'][2], new[-1]['ground'] = -806.0, False              # the seat under the pivot is still on the slope
            new[-1].pop('dz')
brooks = []
for k, rid in enumerate(('ravine1', 'ravine2')):                              # the channel as terrain cuts it (vel_terrain_gen.py)
    pts = np.array(R[rid]['line'], float)[:, :2]
    a, b = pts[0], pts[-1]
    pts = np.vstack([a + (a - pts[1]) / np.hypot(*(a - pts[1])) * 22000.0, pts, b + (b - pts[-2]) / np.hypot(*(b - pts[-2])) * 22000.0])
    line = LineString(pts)
    mid = []
    for s in np.arange(0, line.length, 250.0):
        p, q = line.interpolate(s), line.interpolate(min(s + 20, line.length))
        u = np.array([q.x - p.x, q.y - p.y]) / max(1e-6, math.hypot(q.x - p.x, q.y - p.y))
        o = 300.0 * math.sin(s / 1900.0 + k) + 130.0 * math.sin(s / 830.0 + 2.0 * k)
        mid.append((p.x - u[1] * o, p.y + u[0] * o, math.atan2(u[1], u[0])))
    brooks.append(mid)
    j = 0
    while j < len(mid) - 1:
        x0, y0, a = mid[j]
        for _ in range(r.choice((1, 2, 4, 5))):
            o, al = r.choice((-1, 1)) * r.uniform(150, 300), r.gauss(0, 230)
            x, y = x0 + math.cos(a) * al - math.sin(a) * o, y0 + math.sin(a) * al + math.cos(a) * o
            if abs(x) < 34000 and near(x, y) > 210 and not FREE.contains(Point(x, y)) and LIPS.distance(Point(x, y)) > 450 and abs(ground(x, y) + 820) < 90:
                add('BP_VEL_' + r.choices(('Boulder_c', 'Boulder_b', 'Boulder_d', 'Block_c', 'Gravel_b'), (5, 3, 1.2, 3, 1.5))[0], x, y, math.degrees(a) + r.gauss(0, 40), r.uniform(0.7, 1.15), -14, 'ravine')
        j += r.choice((3, 4, 7, 9, 12))

# ---- 4. growth in groups, first where the ground is emptiest ----
CLEAR = [(FEAT['hq']['at'], 8200), (FEAT['fob']['at'], 8000), (FEAT['workshop']['at'], 4500), (FEAT['spawn']['at'], 1500)] + [(FEAT[q]['at'], 5200) for q in ('goal', 'goal_2', 'goal_3')] + [(FEAT[q]['at'], 1700) for q in FEAT if q.startswith(('radixite', 'metal'))]
centres = []
allp = np.array([e['at'][:2] for e in base + new])


def free_growth(x, y, gap):
    pt = Point(x, y)
    return (abs(x) < 29500 and abs(y) < 37000 and abs(ground(x, y)) < 1100 and not FREE.contains(pt) and FREE.distance(pt) > gap and not lanes.contains(pt) and LIPS.distance(pt) > 480 and death(x, y) > 3000
            and all(math.hypot(x - c[0], y - c[1]) > k for c, k in CLEAR) and flat(x, y, 300, 75) and ground(x, y) > -300)


MIX = (('Broom', 'Broom', 'Thorn', 'HeatherTall'), ('Bracken', 'Bracken', 'HeatherTall'), ('Thorn', 'Bramble', 'Bramble'), ('HeatherTall', 'HeatherTall', 'Broom'))
for _ in range(34):
    best = None
    for _ in range(70):
        x, y = r.uniform(-29500, 29500), r.uniform(-37000, 37000)
        if free_growth(x, y, 200):
            d = min(np.hypot(*(allp - (x, y)).T).min(), 4500) * r.uniform(0.75, 1.0)
            if best is None or d > best[0]:
                best = (d, x, y)
    if best is None or best[0] < 900:
        continue
    _, x, y = best
    mix, drift = r.choice(MIX), r.uniform(0, 6.28)
    q = [(x, y)]
    for t in range(r.randint(4, 7)):
        px, py = r.choice(q) if t else (x, y)
        a = drift + r.gauss(0, 0.7) + r.choice((0, math.pi))
        px, py = px + math.cos(a) * r.uniform(330, 620), py + math.sin(a) * r.uniform(330, 620)
        if free_growth(px, py, 60) and near(px, py) > 300:
            q.append((px, py))
    for px, py in q:
        if near(px, py) > 280:
            add('BP_VEL_Veg_' + r.choice(mix), px, py, r.uniform(0, 360), 1.0, 0, 'growth')
    if r.random() < 0.45:                                                  # something stands or lies in the thicket
        px, py = x + r.uniform(-500, 500), y + r.uniform(-500, 500)
        if free_growth(px, py, 150) and near(px, py) > 260 and off_way(px, py, 180):
            add('BP_VEL_' + r.choice(('Boulder_c', 'Boulder_b', 'Tree_Snag_g_Crush', 'Tree_Stump_d', 'Tree_Survivor_a')), px, py, r.uniform(0, 360), r.uniform(0.85, 1.1), 0, 'growth')
    centres.append((round(x), round(y)))
    allp = np.vstack([allp, q])

# ---- checks and files ----
import os  # noqa: E402
bad = [e['label'] for e in new if not os.path.exists('D:/UE5Projects/RTS_Survival/Content/' + e['class'].split('.')[0][6:] + '.uasset')]
bad += [e['label'] for e in new if death(*e['at'][:2]) < 2900]
bad += [e['label'] for e in new if any(math.hypot(e['at'][0] - x, e['at'][1] - y) < k for x, y, k in KEEP)]
why = collections.Counter(e.pop('_') for e in new)
print('NEW', len(new), dict(why), 'rims', RIM_M, 'm; growth groups', len(centres), 'bad', bad[:6])
gx, gy = np.meshgrid(np.arange(-29500, 29501, 500), np.arange(-37000, 37001, 500))
q = np.stack([gx.ravel(), gy.ravel()], 1)
for t, P in (('before', np.array([e['at'][:2] for e in base])), ('after', np.array([e['at'][:2] for e in base + new]))):
    d = np.concatenate([np.hypot(c[:, None, 0] - P[None, :, 0], c[:, None, 1] - P[None, :, 1]).min(1) for c in np.array_split(q, 40)])
    print(t, 'further than 20 m from a heath piece: %.0f %%, than 40 m: %.0f %%' % (100 * (d > 2000).mean(), 100 * (d > 4000).mean()))
json.dump(dict(package='heath', prefix='VEL_HEATH_', actors=base + new), open(OUT + 'placement.json', 'w'), indent=0)
json.dump(dict(package='heath', prefix='VEL_HEATH_', actors=new), open(OUT + 'placement_r3_new.json', 'w'), indent=0)
json.dump(dict(ramps=report, growth=centres, brook=[[(round(x), round(y)) for x, y, _ in m] for m in brooks]), open(OUT + 'round3.json', 'w'))
from PIL import Image, ImageDraw  # noqa: E402
im = Image.fromarray(np.clip((g['H'] + 900) / 22 + 40, 0, 255).astype(np.uint8)).convert('RGB').crop((104, 174, 904, 834)).resize((1600, 1320))
dr = ImageDraw.Draw(im)
for e in base + new:
    c, s = ('#909090', 1) if e not in new else ('#ffff00', 4) if 'FieldWall' in e['class'] else ('#ff8000', 4) if 'Fence' in e['class'] else ('#101010', 3) if 'Tree' in e['class'] else ('#80ff00', 4) if 'Veg' in e['class'] else ('#00ffff', 3)
    u, v = ((e['at'][1] / 100 + 504) - 104) * 2, ((504 - e['at'][0] / 100) - 174) * 2
    dr.ellipse((u - s, v - s, u + s, v + s), fill=c)
im.save(OUT + 'placement_plan_r3.png')
