"""Round 6: placement.json as it is on the map -> placement_r6.json (whole list for the swap) and round6_changes.json (what goes, what comes). Labels of kept actors stay.
    python -B make_round6.py        (system python; pick6.py first)"""
import collections
import json
import math
import random
import sys

import numpy as np

sys.dont_write_bytecode = True
OUT = 'V:/RR_Velbert/heath/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Heath/'
KEEP = json.load(open(OUT + 'keep_free.json'))
base = json.load(open(OUT + 'placement_r3_live.json'))['actors']
places = json.load(open(OUT + 'wall_places6.json'))
H = np.load('V:/RR_Velbert/terrain/gen/height.npy')
r = random.Random(66)
kind = lambda e: e['class'].split('.')[-1][:-2]      # noqa: E731
new = []


def ground(x, y):
    a, b = int(round((50400 - x) / 100)), int(round((y + 50400) / 100))
    return float(H[min(max(a, 0), H.shape[0] - 1), min(max(b, 0), H.shape[1] - 1)])


def add(n, x, y, yaw, s=1.0, z=None, dz=0.0, why='', **kw):
    e = dict(label='VEL_HEATH_%s_%04d' % (n.replace('BP_VEL_', ''), 6000 + len(new)), **{'class': HOME + n + '.' + n + '_C'}, at=[round(x, 1), round(y, 1), 0.0 if z is None else round(z, 1)], yaw=round(yaw % 360, 2), scale=s, **kw)
    if z is None:
        e.update(ground=True, dz=dz)
    e['_'] = why
    new.append(e)


# ---- what goes ----
why = {}
for e in base:
    n, (x, y, z) = kind(e), e['at']
    if '_Wall_' in n:
        why[e['label']] = 'wall piece, replaced by its round 6 version'
    elif 'CraterRim' in n and x < -20500 and y > 30000:
        why[e['label']] = 'crater rim in the graveyard, terrain raises the lips instead'
    elif 'HeatherTall' in n or n.endswith('Veg_Bracken'):
        why[e['label']] = 'read as a rosette from above'
    elif abs(x) > 30900 and (-6500 < y < 3500 or 17500 < y < 25500):
        why[e['label']] = 'stood in the open end of a ravine'
kept = [e for e in base if e['label'] not in why]

# ---- walls ----
for p in places:                                               # burnt hill: the lip stood at 1000, terrain's ground along the edge lies at 900
    if p['run'].startswith('hill1_') and p['at'][2] > 900:
        p['at'][2] = 900.0
for p in places:
    add(p['mesh'].replace('SM_', 'BP_', 1), p['at'][0], p['at'][1], p['yaw'], [p['sx'], 1, 1], z=p['at'][2], why='wall')

# ---- heaps at the foot of the head walls, in the wall's own stone ----
gone_i = set(json.load(open(OUT + 'ends6_gone.json')))
heads = [p for p in places if abs(p['at'][0]) > 30500 and p['run'].startswith('ravine')]
LEN = {'S12': 1200, 'S9': 900, 'S6': 600}
for p in heads:
    m = p['mesh'].split('_')[3]
    L = LEN.get(m, 800) * p['sx']
    b = math.radians({'In22': 22.5, 'In45': 45}.get(m, 0))
    a = math.radians(p['yaw']) + b / 2
    x, y = p['at'][0] + math.cos(a) * L / 2, p['at'][1] + math.sin(a) * L / 2
    if m.startswith('S') and r.random() < 0.8:
        n, w = r.choice([q for q in (('Talus_a', 1000), ('Talus_b', 700), ('Talus_d', 500)) if q[1] <= L * 1.1])
        s = r.uniform(0.9, 1.15)
        add('BP_VEL_' + n, x - math.cos(a) * w * s / 2 - math.sin(a) * 120, y - math.sin(a) * w * s / 2 + math.cos(a) * 120, math.degrees(a), round(s, 3), z=-806.0, why='head')
    elif not m.startswith('S'):                                                       # a heap fills the inner corner
        q = r.uniform(170, 260)
        add('BP_VEL_' + r.choice(('Fall_a', 'Fall_b', 'Fall_c')), x - math.sin(a) * q, y + math.cos(a) * q, math.degrees(a), round(r.uniform(0.9, 1.15), 3), z=-806.0, why='head')
    for _ in range(r.choice((0, 1, 1, 2))):
        q, o = r.uniform(420, 900), r.uniform(-0.5, 0.5) * L
        add('BP_VEL_' + r.choice(('Block_a', 'Block_b', 'Block_c', 'Boulder_c', 'Boulder_b')), x + math.cos(a) * o - math.sin(a) * q, y + math.sin(a) * o + math.cos(a) * q, r.uniform(0, 360), round(r.uniform(0.75, 1.1), 3), z=-812.0, why='head')

# ---- dead stems right at the edge of the drops that face away: they stand up from the line ----
taken = [e['at'][:2] for e in kept if '_Wall_' not in kind(e)]
clear = lambda x, y, d: all(math.hypot(x - a, y - b) > d for a, b in taken) and all(math.hypot(x - a, y - b) > c for a, b, c in KEEP)      # noqa: E731
rim = [p for p in places if p['mesh'].endswith('n6') and p['play']]
last = None
for p in rim:
    north = -math.sin(math.radians(p['yaw'])) > 0.35                                  # these matter most: the face is not seen at all
    m = p['mesh'].split('_')[3]
    if m not in LEN or r.random() > (0.42 if north else 0.10):
        continue
    a = math.radians(p['yaw'])
    for _ in range(r.choice((1, 1, 2))):
        o, d = r.uniform(0.15, 0.85) * LEN[m] * p['sx'], r.uniform(110, 190)
        x, y = p['at'][0] + math.cos(a) * o + math.sin(a) * d, p['at'][1] + math.sin(a) * o - math.cos(a) * d
        if clear(x, y, 170):
            n = r.choices(('Tree_Snag_f_Crush', 'Tree_Snag_g_Crush', 'Tree_Stump_b', 'Tree_Stump_d', 'Tree_Stump_a'), (4, 4, 2, 2, 1))[0]
            add('BP_VEL_' + n, x, y, r.uniform(0, 360), round(r.uniform(0.7, 1.05), 3), z=p['at'][2] - 4, why='rim', pitch=round(r.gauss(0, 7), 1), roll=round(r.gauss(0, 7), 1))
            taken.append([x, y])

# ---- one joined patch where at least three of the removed plants stood together ----
left = [e['at'][:2] for e in base if 'HeatherTall' in kind(e) or kind(e).endswith('Veg_Bracken')]
steep = 0
while left:
    c = max(left, key=lambda q: sum(math.hypot(q[0] - s[0], q[1] - s[1]) < 800 for s in left))
    g = [s for s in left if math.hypot(c[0] - s[0], c[1] - s[1]) < 800]
    left = [s for s in left if s not in g]
    if len(g) < 3:
        continue
    q = np.array(g)
    m = q.mean(0)
    u = np.linalg.svd(q - m)[2][0]
    yaw = math.degrees(math.atan2(u[1], u[0]))
    z = [ground(m[0] + u[0] * i * 110 - u[1] * j * 150, m[1] + u[1] * i * 110 + u[0] * j * 150) for i in range(-4, 5) for j in (-1, 0, 1)]
    if max(z) - min(z) > 30:
        steep += 1
        continue
    add('BP_VEL_Veg_Patch_' + 'ABC'[len([1 for e in new if e['_'] == 'patch']) % 3], m[0], m[1], yaw + r.choice((0, 180)), round(r.uniform(0.85, 1.1), 3), dz=0, why='patch')

cnt = collections.Counter(e.pop('_') for e in new)
VILLAGE = ('Boulder_a_3106', 'FieldWall_c_3107', 'Boulder_b_3108', 'Boulder_a_3110', 'Boulder_d_0908')      # the camp of village needs the ground (main, 29 Dec); taken off last, so nothing else moves
why.update({'VEL_HEATH_' + n: "stood in the village's camp" for n in VILLAGE})
kept = [e for e in kept if e['label'] not in why]
acts = kept + new
assert len({e['label'] for e in acts}) == len(acts)
import os  # noqa: E402
bad = sorted({kind(e) for e in acts if not os.path.exists('D:/UE5Projects/RTS_Survival/Content/' + HOME[6:] + kind(e) + '.uasset')})
json.dump(dict(package='heath', prefix='VEL_HEATH_', actors=acts), open(OUT + 'placement_r6.json', 'w'), indent=0)
old_classes, new_classes = {kind(e) for e in base}, {kind(e) for e in acts}
json.dump(dict(goes=collections.Counter(why.values()), goes_labels=why, comes=cnt, comes_labels=[e['label'] for e in new], classes_no_longer_on_the_map=sorted(old_classes - new_classes), new_classes=sorted(new_classes - old_classes)), open(OUT + 'round6_changes.json', 'w'), indent=1)
print('goes', dict(collections.Counter(why.values())), '\ncomes', dict(cnt), 'patches too steep', steep, '\nactors', len(base), '->', len(acts), 'not in Content', bad, '\nclasses no longer used', len(old_classes - new_classes))
