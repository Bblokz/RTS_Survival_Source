"""placement.json of the package heath (system python): walls and rubble (pick.py), boulders, craters, warm ground, stream beds, burnt hill, hedge banks, bushes.
    python -B make_placement.py [--only-walls]      -> V:/RR_Velbert/heath/placement.json, placement_plan.png, placement_count.json
Everything but the wall pieces is seated by the importer on the finished ground ("ground": true)."""
import collections
import glob
import json
import math
import random
import sys

import numpy as np
from shapely.geometry import LineString, Point, Polygon
from shapely.ops import unary_union

sys.dont_write_bytecode = True
OUT = 'V:/RR_Velbert/heath/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Heath/'
LAY = json.load(open('D:/UE5Projects/RTS_Survival/MapDesigner/MissionIdeas/decoy/decoy_C.layout.json'))
AB = json.load(open('V:/RR_Velbert/bridges/abutments.json'))
H = np.load('V:/RR_Velbert/terrain/gen/height.npy')
KEEP = json.load(open(OUT + 'keep_free.json'))
for q in LAY['regions']:
    c = q.get('blob')
    if c:
        q['at'], q['r'] = (c['at'], c['r']) if isinstance(c, dict) else (c[:2], c[2])
R = {r['id']: r for r in LAY['regions']}
r = random.Random(1976)
actors, count = [], collections.Counter()


def ground(x, y):
    a, b = int(round((50400 - x) / 100)), int(round((y + 50400) / 100))
    return float(H[min(max(a, 0), H.shape[0] - 1), min(max(b, 0), H.shape[1] - 1)])


def flat(x, y, d=250, tol=60):
    z = [ground(x + p, y + q) for p in (-d, 0, d) for q in (-d, 0, d)]
    return max(z) - min(z) < tol


def cls(n):
    return HOME + n + '.' + n + '_C'


def add(name, x, y, yaw=0.0, scale=1.0, z=None, dz=0.0, tag='', **kw):
    e = dict(label='VEL_HEATH_%s_%04d' % (name.replace('BP_VEL_', ''), len(actors)), **{'class': cls(name)}, at=[round(x, 1), round(y, 1), round(z, 1) if z is not None else 0.0], yaw=round(yaw % 360, 2),
             scale=[round(q, 3) for q in scale] if isinstance(scale, (list, tuple)) else round(scale, 3), **kw)
    if z is None:
        e.update(ground=True, dz=dz)
    actors.append(e)
    count[name] += 1


# ---- what must stay free ----
roads = unary_union([LineString(p['points']).buffer(p.get('width', 400) / 2 + 250) for p in LAY['paths'] if p['kind'] in ('road', 'rail')])
lanes = unary_union([LineString(p['points']).buffer(900) for p in LAY['paths'] if p['kind'] == 'lane' and p.get('mi') in ('convoy', 'special', 'wave')])
built = [Polygon(q['polygon']).buffer(500) for q in LAY['regions'] if q.get('polygon') and (q['kind'] == 'rock' or q.get('look') in ('ash', 'none')) and not q['id'].startswith('boulder')]
built += [LineString(f['ends']).buffer(f['width'] / 2 + 700) for f in LAY['features'] if f.get('ends')]
built += [Point(x, y).buffer(k) for x, y, k in KEEP]
for f in glob.glob('V:/RR_Velbert/*/placement.json'):                       # what the others have put down so far
    if '/heath' in f.replace('\\', '/'):
        continue
    try:
        built += [Point(*e['at'][:2]).buffer(450) for e in json.load(open(f, encoding='utf-8-sig')).get('actors', [])]
    except Exception as x:
        print('unread', f, x)
FREE = unary_union(built + [roads])
LIP = [np.array(q['lip'])[:, :2] for q in (lambda d: d['runs'] if isinstance(d, dict) else d)(json.load(open(OUT + 'wall_line.json')))]
LIPS = unary_union([LineString(q) for q in LIP])


def ok(x, y, gap=0, lane=True, lip=420):
    p = Point(x, y)
    return abs(x) < 33000 and abs(y) < 41000 and not FREE.contains(p) and FREE.distance(p) >= gap and not (lane and lanes.contains(p)) and LIPS.distance(p) > lip


def scatter(poly, n, gap, test, near=None):
    """n seats in a polygon, clumped: most stand near another one."""
    x0, y0, x1, y1 = poly.bounds
    seats = [] if near is None else near
    out = []
    for _ in range(n * 60):
        if len(out) == n:
            break
        if out and r.random() < 0.6:
            c = r.choice(out)
            x, y = c[0] + r.gauss(0, gap * 1.8), c[1] + r.gauss(0, gap * 1.8)
        else:
            x, y = r.uniform(x0, x1), r.uniform(y0, y1)
        if poly.contains(Point(x, y)) and test(x, y) and all(math.hypot(x - a, y - b) > gap for a, b in seats):
            seats.append((x, y))
            out.append((x, y))
    return out


def walls():
    for p in json.load(open(OUT + 'wall_places.json')):
        add(p['mesh'].replace('SM_', 'BP_', 1), p['at'][0], p['at'][1], p['yaw'], [p['sx'], 1, 1], z=p['at'][2])
    for p in json.load(open(OUT + 'extra_places.json')):
        add(p['mesh'].replace('SM_', 'BP_', 1), p['at'][0], p['at'][1], p['yaw'], p['s'], dz=-6)


def rest():
    seats = []
    for q in LAY['regions']:
        if q['id'].startswith('boulder'):
            c = Polygon(q['polygon']).centroid
            if not any(math.hypot(c.x - x, c.y - y) < k * 0.9 for x, y, k in KEEP) and flat(c.x, c.y):
                w = math.sqrt(Polygon(q['polygon']).area) / 100
                add('BP_VEL_Boulder_' + ('a' if w > 9 else r.choice('abcd')), c.x, c.y, r.uniform(0, 360), r.uniform(0.9, 1.25), dz=-10)
                seats.append((c.x, c.y))
        if q['id'].startswith('crater'):
            k = q['r'] / 100
            n, R0 = min((('a', 2.6), ('b', 3.8), ('c', 5.2)), key=lambda t: abs(t[1] - k))
            if flat(*q['at'], 500, 200):
                ring = sorted(ground(q['at'][0] + q['r'] * 1.5 * math.cos(t), q['at'][1] + q['r'] * 1.5 * math.sin(t)) for t in [i * math.pi / 6 for i in range(12)])
                add('BP_VEL_CraterRim_' + n, *q['at'], r.uniform(0, 360), min(1.25, max(0.8, k / R0)), z=ring[5])       # not "ground": the middle is a bowl
        if q['id'].startswith('radix_ground'):
            c, k = q['at'], q['r']
            for x, y in scatter(Point(*c).buffer(k * 1.2), round(k * k / 1.1e5), 430, lambda x, y: flat(x, y) and LIPS.distance(Point(x, y)) > 500):
                add('BP_VEL_RadCrust_' + r.choice('abc'), x, y, r.uniform(0, 360), r.uniform(0.85, 1.2), dz=0)
    # stream beds: bars in the bends, boulders and driftwood behind them
    bridges = [LineString(f['ends']).buffer(f['width'] / 2 + 900) for f in LAY['features'] if f.get('span')]
    for k in ('ravine1', 'ravine2'):
        line = LineString(R[k]['line'])
        s = 600.0
        while s < line.length:
            p, q = line.interpolate(s), line.interpolate(s + 50)
            a = math.atan2(q.y - p.y, q.x - p.x)
            for _ in range(r.choice([1, 2, 2, 3])):
                o = r.uniform(-850, 850)
                x, y = p.x - math.sin(a) * o + r.uniform(-500, 500) * math.cos(a), p.y + math.cos(a) * o + r.uniform(-500, 500) * math.sin(a)
                if any(b.contains(Point(x, y)) for b in bridges) or not flat(x, y, 300) or abs(ground(x, y) + 800) > 90:
                    continue
                m = r.choices(['Gravel_a', 'Gravel_b', 'Gravel_c', 'Boulder_a', 'Boulder_b', 'Boulder_c', 'Boulder_d', 'Slate_b', 'Tree_Fallen_a', 'Tree_Root_a', 'Fall_c'], [4, 4, 3, 1, 2, 3, 1, 1, 1.3, 0.5, 1.5])[0]
                along = m[:4] in ('Grav', 'Tree')
                add('BP_VEL_' + m, x, y, math.degrees(a) + (r.gauss(0, 14) if along else r.uniform(0, 360)), r.uniform(0.85, 1.15), dz=-5)
            s += r.uniform(650, 1300)
    # the burnt hill and its spurs
    for k in ('wall', 'spur', 'spur_2'):
        poly = Polygon(R[k]['polygon']).buffer(-380)
        m2 = poly.area / 1e4
        used = []
        test = lambda x, y: ground(x, y) > 800 and flat(x, y, 200, 90)      # noqa: E731
        for names, per, gap in ((('Snag_a', 'Snag_b', 'Snag_c', 'Snag_d', 'Snag_e', 'Snag_f', 'Snag_f', 'Snag_g'), 105, 420), (('Fallen_a', 'Fallen_b', 'Fallen_c', 'Root_a', 'Root_b', 'Logs_a'), 330, 520), (('Stump_a', 'Stump_b', 'Stump_c', 'Stump_d', 'Stumps_e'), 75, 260)):
            for x, y in scatter(poly, round(m2 / per), gap, test, used):
                add('BP_VEL_Tree_' + r.choice(names), x, y, r.uniform(0, 360), r.uniform(0.82, 1.18), dz=0)
        foot = Polygon(R[k]['polygon']).buffer(2600).difference(Polygon(R[k]['polygon']).buffer(500))
        for x, y in scatter(foot, round(m2 / 260), 520, lambda x, y: ok(x, y, 100) and flat(x, y)):
            add('BP_VEL_Tree_' + r.choices(['Survivor_a', 'Survivor_b', 'Survivor_c', 'Snag_g_Crush', 'Snag_f_Crush', 'Stump_d'], [3, 3, 3, 1, 1, 1])[0], x, y, r.uniform(0, 360), r.uniform(0.8, 1.15), dz=0)
    # a few dead ones elsewhere, in groups of two to four, near the edges
    whole = Polygon([(-30500, -38000), (30500, -38000), (30500, 38000), (-30500, 38000)])
    for x, y in scatter(whole.intersection(LIPS.buffer(2600)), 26, 3400, lambda x, y: ok(x, y, 300) and flat(x, y)):
        for _ in range(r.randint(2, 4)):
            a, b = x + r.gauss(0, 420), y + r.gauss(0, 420)
            if ok(a, b, 200) and flat(a, b):
                add('BP_VEL_Tree_' + r.choice(['Snag_c_Crush', 'Snag_d_Crush', 'Snag_e_Crush', 'Snag_g_Crush', 'Stump_a', 'Stump_d']), a, b, r.uniform(0, 360), r.uniform(0.8, 1.1), dz=0)
    # hedge banks along the fields
    for k in ('field', 'field_2', 'field_3'):
        ring = Polygon(R[k]['polygon']).exterior
        s = 0.0
        while s < ring.length - 850:
            n, L = r.choice((('a', 800), ('a', 800), ('b', 600)))
            p, q, m = ring.interpolate(s), ring.interpolate(s + L), ring.interpolate(s + L / 2)
            chord = math.hypot(q.x - p.x, q.y - p.y)
            if r.random() < 0.74 and chord > L * 0.93 and all(ok(t.x, t.y, 0, False) for t in (p, m, q)) and flat(m.x, m.y, 400, 80):
                add('BP_VEL_Bank_' + n, p.x, p.y, math.degrees(math.atan2(q.y - p.y, q.x - p.x)), [chord / L * 1.02, r.uniform(0.9, 1.1), r.uniform(0.85, 1.2)], dz=0)
            s += L
    # bushes that tanks can crush: along the rims, the banks and the roads' far verges
    zone = whole.intersection(unary_union([LIPS.buffer(1500), roads.buffer(1300)] + [Polygon(R[k]['polygon']).exterior.buffer(700) for k in ('field', 'field_2', 'field_3')]))
    for x, y in scatter(zone, 110, 900, lambda x, y: ok(x, y, 260, True, 480) and flat(x, y, 300, 70)):
        near = LIPS.distance(Point(x, y))
        add('BP_VEL_Veg_' + r.choices(['Broom', 'Thorn', 'Bramble', 'Bracken', 'HeatherTall'], [3, 2, 1.5, 3, 3] if near < 1600 else [2, 3, 3, 2, 1])[0], x, y, r.uniform(0, 360), 1.0, dz=0)


walls()
if '--only-walls' not in sys.argv:
    rest()
import os  # noqa: E402
DISK = 'D:/UE5Projects/RTS_Survival/Content/' + HOME[6:]
DEATH = ((22400, -12400), (22400, 8200), (24600, 30800))                  # nothing of ours but low growth within 25 m (measured to the pivot; walls and trees with 3 m to spare)
for e in list(actors):
    d = min(math.hypot(e['at'][0] - x, e['at'][1] - y) for x, y in DEATH)
    if d < (2800 if any(k in e['class'] for k in ('Tree', 'Wall', 'Boulder', 'Bank', 'Fall', 'Talus', 'Block')) else 2500):
        print('REMOVED near a Purple Death site', e['label'], round(d))
        actors.remove(e)
gone = collections.Counter(e['class'].split('/')[-1].split('.')[0] for e in actors if not os.path.exists(DISK + e['class'].split('/')[-1].split('.')[0] + '.uasset'))
if gone:
    print('LEFT OUT, not in Content yet:', sum(gone.values()), sorted(gone))
    actors = [e for e in actors if e['class'].split('/')[-1].split('.')[0] not in gone]
json.dump(dict(package='heath', prefix='VEL_HEATH_', actors=actors), open(OUT + 'placement.json', 'w'), indent=0)
json.dump(count, open(OUT + 'placement_count.json', 'w'), indent=1)
print(len(actors), dict(count))
from PIL import Image, ImageDraw  # noqa: E402
im = Image.fromarray(np.clip((H + 900) / 22 + 40, 0, 255).astype(np.uint8)).convert('RGB')
im = im.crop((104, 174, 904, 834)).resize((1600, 1320))
dr = ImageDraw.Draw(im)
for n, (key, c, s) in enumerate((('Wall', '#a0522d', 2), ('Talus', '#ffa500', 3), ('Fall', '#ff3030', 3), ('Block', '#ff3030', 2), ('Boulder', '#4060ff', 4), ('Slate', '#4060ff', 3), ('Crater', '#000000', 6), ('RadCrust', '#ff00ff', 4),
                                  ('Gravel', '#00ffff', 3), ('Tree', '#101010', 2), ('Survivor', '#00c000', 3), ('Bank', '#ffff00', 4), ('Veg', '#80ff00', 4))):
    q = [e['at'] for e in actors if key in e['class']]
    for x, y, _ in q:
        u, v = ((y / 100 + 504) - 104) * 2, ((504 - x / 100) - 174) * 2
        dr.ellipse((u - s, v - s, u + s, v + s), fill=c)
    dr.text((8, 8 + 13 * n), '%s %d' % (key, len(q)), fill=c)
im.save(OUT + 'placement_plan.png')
