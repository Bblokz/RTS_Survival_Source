"""Placement of the package camps: resistance camp round the start, ruined farmyard at the forward base (critic of round 4, point 2). Writes V:/RR_Velbert/camps/{placement,tracks}.json and a plan.

    python camp_place.py [--live]      without --live, or with a broken rule: draft_placement.json only
Positions are metres (north, east) from the base centre. Unreal: +X north, +Y east; pieces look along +X, yaw 180 = to the player's camera.
Rules: 30 m free radius, 10 m to every way of terrain's navmesh check in a start lane (5 m where the ground beside it is free), 8 m to the lane through the yard, nothing overlaps, flat ground,
at least three built things and one track inside each of the pictures of the critic.
"""
import json
import math
import os
import sys

import numpy as np
from shapely import affinity
from shapely.geometry import LineString, Point, box
from PIL import Image, ImageDraw

V = 'V:/RR_Velbert/'
LIVE = '--live' in sys.argv
BP = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Village/Blueprints/BP_VEL_'
P = json.load(open(V + 'blender/village/FBX/pieces.json'))
G = next(V + k for k in ('terrain/gen_r7/', 'terrain/gen_next/', 'terrain/gen/') if os.path.exists(V + k + 'height.npy'))
H, L, NAV = np.load(G + 'height.npy'), json.load(open(G + 'Ger_Velbert_layout.json')), json.load(open(G + 'nav_ways.json'))
BASE = {'hq': (-21000, -29600), 'fob': (-16800, 12000)}
LEAVE = ('Boulder_a_3106', 'FieldWall_c_3107', 'Boulder_b_3108', 'Boulder_a_3110', 'Boulder_d_0908')             # stones of heath that terrain leaves out from round 6 on
A = []


def ground(x, y):
    r, c = (50400 - x) / 100, (y + 50400) / 100
    i, j = int(r), int(c)
    a, b = r - i, c - j
    return float(H[i, j] * (1 - a) * (1 - b) + H[i + 1, j] * a * (1 - b) + H[i, j + 1] * (1 - a) * b + H[i + 1, j + 1] * a * b)


def put(base, key, n, e, yaw=180, scale=1.0):
    k = 1 + sum(a['key'] == key for a in A)
    A.append(dict(base=base, key=key, x=BASE[base][0] + n * 100, y=BASE[base][1] + e * 100, yaw=yaw % 360, scale=scale, label='VEL_CAMP_%s_%02d' % (key, k)))


def wall(base, keys, n0, e0, n1, e1):
    ln = math.hypot(n1 - n0, e1 - e0)
    c = max(1, round(ln / 6))
    assert .9 < ln / c / 6 < 1.08, (keys, ln)
    for i in range(c):
        t = (i + .5) / c
        put(base, keys[i % len(keys)], n0 + (n1 - n0) * t, e0 + (e1 - e0) * t, math.degrees(math.atan2(e1 - e0, n1 - n0)) - 90, round(ln / c / 6, 3))


# ---------------------------------------------------------------------------------------- the camp: the tents stand in a bow north-west of the headquarters, the stove cart (package village) is north-east
put('hq', 'CampFuel', 4.6, -35.0, 94)                                               # outside the 30 m like everything else: crushable pieces block the placing of a building (channel BuildingPlacement, ABuildingGridOverlay)
put('hq', 'CampTent_D', 20.5, -33.5, 100)
put('hq', 'CampStores', 24.6, -22.6, 140)
put('hq', 'CampTent_B', 30.4, -17.4, 164)
put('hq', 'CampTent_A', 27.4, -30.6, 138)
put('hq', 'CampTent_C', 35.0, -24.8, 150)
put('hq', 'CampWash', 15.6, -39.6, 114)
put('hq', 'CampDugout', 31.0, 39.0, 218)
put('hq', 'SawPlace', 12.4, 38.9, 250)
put('hq', 'Handcart_A', 10.0, -30.8, 70)
put('hq', 'Signpost_Camp', 21.75, -27.75, 0)                                           # one board points north to the works, one 61 degrees to the right to hill 1 (mission, 29 December)
# ---------------------------------------------------------------------------------------- the farmyard: the north gate opens to way 4, on which the group division_1 comes; it passes behind the farmhouse to the west (attacks 1 to 3 and the column stay more than 250 m away)
put('fob', 'Farm_B', 40.0, -27.4, 170)
put('fob', 'Kotten_B', 40.6, 6.8, 175)
put('fob', 'CartShed', 26.4, -37.4, 92)
put('fob', 'Well_A', 31.6, -16.8, 200)
put('fob', 'Handcart_B', 32.2, 3.6, 60)
put('fob', 'HayRack_B', 49.0, 14.0, 15)
put('fob', 'Privy_B', 39.6, -41.6, 150)
put('fob', 'Apple_A', 29.4, -27.0, 40)
put('fob', 'Apple_Stump', 20.6, -33.0, 100)
put('fob', 'Apple_Fallen', 34.6, -42.6, 250)
wall('fob', ['StoneWall_A'], 48.6, -18.8, 48.4, -12.8)
wall('fob', ['StoneWall_Gap'], 48.0, -5.2, 47.6, .8)
# the yard's south side: a broken rail fence with an open gate, paving before both doors. Every vehicle rolls over the fence, soldiers take the gate (6 m); paving stops nobody.
wall('fob', ['FenceRail_A', 'FenceRail_B', 'FenceRail_A'], 25.4, -27.2, 30.6, -9.8)
wall('fob', ['FenceRail_A', 'FenceRail_B'], 30.8, -1.6, 31.0, 10.2)
put('fob', 'FieldGate', 31.7, -11.4, 338)
put('fob', 'Flags_Yard', 31.2, -22.6, 180)
put('fob', 'Flags_Yard', 28.3, -29.6, 180)
put('fob', 'Flags_Path_A', 32.6, 7.4, 90)
put('fob', 'HayWaggon', 41.6, -12.5, 172)
wall('fob', ['DryWall_B', 'DryWall_Gap', 'DryWall_End'], 25.6, 35.4, 7.6, 37.6)
wall('fob', ['DryWall_A', 'DryWall_End'], -5.0, 38.6, -17.0, 38.0)

TRACKS = [('start camp ruts', 240, 'hq', [(37.5, 13.5), (31.5, 0), (22.0, -10.5), (17.0, -20.0), (9.0, -27.5)]), ('forward base lane', 300, 'fob', [(60, -12), (50, -9), (40, -7.8), (26, -5), (10, -1.5)]),
          ('forward base yard', 260, 'fob', [(35, -7), (34.4, -12), (33.2, -20), (31.6, -27)])]
abs_ = lambda b, q: [[BASE[b][0] + n * 100, BASE[b][1] + e * 100] for n, e in q]  # noqa: E731


def area(e):
    if e['key'].startswith('Signpost'):                                                # the boards hang above 2 m: only the foot counts
        return Point(e['x'], e['y']).buffer(35)
    b = P[e['key']]['bounds']
    p = box(b[0], -b[4], b[3], -b[1])
    return affinity.translate(affinity.rotate(affinity.scale(p, e['scale'], e['scale'], origin=(0, 0)), e['yaw'], origin=(0, 0)), e['x'], e['y'])


bad, note, S = [], [], [(e, area(e)) for e in A]
routes = {}
OWN = [abs_(b, q) for _, _, b, q in TRACKS]                                           # worn tracks of this package, which terrain paints as ways
for name, r in NAV['routes'].items():
    for w in r.values():
        if len(w.get('way', [])) > 1:
            routes.setdefault(str([[round(q, -2) for q in c] for c in w['way'][:3]]), (name, LineString([tuple(c) for c in w['way']])))
others = [(a['label'], Point(a['at'][:2])) for k in sorted(os.listdir(V)) if k != 'camps' and os.path.exists(V + k + '/placement.json') for a in json.load(open(V + k + '/placement.json'))['actors']]
# living keeps what stands on the map in placed.json: any dict there with a label and a place
living = []


def walk(o):
    if isinstance(o, dict):
        at = next((o[k] for k in ('at', 'location', 'pos') if isinstance(o.get(k), (list, tuple))), None)
        if at and 'label' in o:
            living.append((o['label'], Point(at[:2])))
    for v in (o.values() if isinstance(o, dict) else o if isinstance(o, list) else ()):
        walk(v)


walk(json.load(open(V + 'living/placed.json')))
if os.path.exists(V + 'living/r7/plan.json'):                                         # round 7: living moves pieces; its plan wins over what stands on the map
    _n = len(living)
    walk(json.load(open(V + 'living/r7/plan.json')))
    living = [q for q in living[:_n] if q[0] not in {a for a, _ in living[_n:]} and 'FlareChute' not in q[0]] + living[_n:]
print('%d places of living read' % len(living))
assert len(living) > 100
lane = LineString([tuple(q) for q in abs_('fob', TRACKS[1][3])[1:]])
for e, s in S:
    small = e['key'].startswith(('DryWall', 'StoneWall', 'Apple', 'HayRack', 'Handcart', 'Well'))
    d = s.distance(Point(BASE[e['base']])) / 100
    e['free'] = d
    if d < 30:
        bad.append('%s: only %.1f m from the centre' % (e['label'], d))
    for name, g in routes.values():
        q = s.distance(g) / 100
        if q < (10 if e['base'] == 'hq' and not e['key'].startswith(('Saw', 'Handcart')) else 8 if e['base'] == 'hq' else -1):       # forward base: see passages() below
            bad.append('%s: %.1f m from the route to %s' % (e['label'], q, name))
    if e['base'] == 'fob' and s.distance(lane) < 250:
        bad.append('%s stands on the lane of the yard' % e['label'])
    if e['base'] == 'fob' and not e['key'].startswith(('StoneWall', 'Fence', 'FieldGate', 'Flags', 'HayWaggon')) and s.distance(lane) < 800:
        bad.append('%s: %.1f m from the lane of the yard' % (e['label'], s.distance(lane) / 100))
    for i, w in enumerate(L['ways']):
        if any(math.dist(w[0], q[0]) < 100 and math.dist(w[-1], q[-1]) < 100 for q in OWN):
            continue
        if s.distance(LineString(w)) < 100:
            bad.append('%s: %.1f m from way %d' % (e['label'], s.distance(LineString(w)) / 100, i))
    for label, p in others:
        q = s.distance(p)
        if q < (330 if 'StoveCart' in label else 250 if 'Bank' in label else 300) and not label.endswith(LEAVE):
            bad.append('%s: %.1f m from %s' % (e['label'], q / 100, label))
    for label, p in living:
        if 'DriftLeaves' in label:                                                   # leaves blow about, they stand nowhere
            continue
        if 'Foil' in label and e['key'].startswith('Flags'):                            # thin strips may lie on paving
            continue
        if s.distance(p) < (130 if label.endswith('FlareChute_10') and e['key'] == 'CampTent_A' else 300 if 'Chute' in label else 180):      # that one: post 1.4 m from the tent, its sheet hangs to the north-east, away from it
            bad.append('%s: %.1f m from %s' % (e['label'], s.distance(p) / 100, label))
    c = [ground(x, y) for x, y in list(s.exterior.coords) + [(e['x'], e['y'])]]
    if max(c) - min(c) > (45 if s.area > 2e5 else 35):
        bad.append('%s: ground differs by %d cm' % (e['label'], max(c) - min(c)))
    for o, t in S:
        paved = [q['key'].startswith('Flags') for q in (e, o)]                          # paving may lie under a tree, a fence and the open shed, not under a house
        if any(paved) and (all(paved) or not (e['key'] + o['key']).count('Farm') + (e['key'] + o['key']).count('Kotten')):
            continue
        if o is not e and o['label'] < e['label'] and s.intersection(t).area > 6000:
            bad.append('%s overlaps %s by %.1f m2' % (e['label'], o['label'], s.intersection(t).area / 1e4))


def passages():
    """Forward base: from the middle to every gate of the field with 5 m of air on both sides, and how much longer than the straight line."""
    import heapq
    hard = [s for e, s in S if e['base'] == 'fob' and not e['key'].startswith(('HayRack', 'Handcart', 'Privy', 'Fence', 'FieldGate', 'Flags', 'HayWaggon'))]                       # these are crushed by every tank or are flat (TRAITS in vel_build.py)
    cx, cy = BASE['fob']
    n = 70
    gate = lambda i, j: 42 < i < 55 and -13 < j < -4                                  # noqa: E731   between the two walls of the yard: 3.5 m on both sides are enough there
    free = {(i, j): all(h.distance(Point(cx + i * 100, cy + j * 100)) > (350 if gate(i, j) else 500) for h in hard) for i in range(-n, n + 1) for j in range(-n, n + 1)}
    dist, heap = {(0, 0): 0}, [(0, (0, 0))]
    while heap:
        d, (i, j) = heapq.heappop(heap)
        if d > dist[i, j]:
            continue
        for a in (-1, 0, 1):
            for b in (-1, 0, 1):
                q = (i + a, j + b)
                if (a or b) and free.get(q) and d + math.hypot(a, b) < dist.get(q, 1e9):
                    dist[q] = d + math.hypot(a, b)
                    heapq.heappush(heap, (dist[q], q))
    for name, (i, j) in {'west gate': (19, -56), 'north-west gate': (37, -56), 'yard gate and road': (60, -12), 'north-east gate': (45, 26), 'lie 3 way': (42, 22), 'south': (-50, 0), 'east': (0, 55)}.items():
        d = dist.get((i, j))
        k = d and d / (max(abs(i), abs(j)) + .414 * min(abs(i), abs(j)))
        print('passage 10 m wide to the %s: %s' % (name, 'NONE' if d is None else '%.0f m, %.2f times the straight way' % (d, k)))
        if d is None or k > 1.12:
            bad.append('no good passage to the ' + name)


passages()
road = LineString([(BASE['fob'][0] + n * 100, BASE['fob'][1] + e * 100) for n, e in ((142, -12), (60, -12), (26, -96), (18, -154))])                      # division_1 of the mission (plan.py: metres EAST, north)
for e, s in S:
    if e['base'] == 'fob' and s.distance(road) < (150 if e['key'].startswith('StoneWall') else 300):
        bad.append('%s: %.1f m from the line of division_1' % (e['label'], s.distance(road) / 100))
print('nearest to division_1: %.1f m' % min(s.distance(road) / 100 for e, s in S if e['base'] == 'fob'))


def seen(base, arm, pitch, back=None, height=None, north=0, east=0, w=1600, h=900):
    """Which pieces stand with their middle inside a picture; back/height: the player's own first camera."""
    p = math.radians(pitch)
    cx, cz = -(arm * math.cos(p) if back is None else back), (arm * math.sin(p) if height is None else height)
    f, u = (math.cos(p), -math.sin(p)), (math.sin(p), math.cos(p))
    out = []
    for key, n, e in [(a['key'], (a['x'] - BASE[base][0]) / 100, (a['y'] - BASE[base][1]) / 100) for a in A if a['base'] == base] + ([('StoveCart', 19.0, -26.0)] if base == 'hq' else []):
        dx, dz = (n - north) * 100 - cx, 80 - cz
        e -= east
        depth = dx * f[0] + dz * f[1]
        px, py = w / 2 + w / 2 * e * 100 / depth, h / 2 - w / 2 * (dx * u[0] + dz * u[1]) / depth
        if 15 < px < w - 15 and 15 < py < h - 15:
            hud = (px < 450 and py < 300) or (px > 1347 and py < 306) or (450 < px < 873 and py > 776) or (px < 406 and py > 800)
            out.append('%s(%d,%d)%s' % (key, px, py, ' under the interface' if hud else ''))
    return out


for name, a in {'start_usual': ('hq', 3000, 58), 'first camera': ('hq', 0, 70, 1026, 2862, 8, -16), 'form_camp': ('hq', 5200, 58), 'fob': ('fob', 5200, 58)}.items():
    q = seen(*a)
    print('%-13s %d in the picture: %s' % (name, len(q), ', '.join(q)))
    if len(q) < 3:
        bad.append(name + ': fewer than three built things')
for b in BASE:
    print(b, 'free radius %.1f m' % min([e['free'] for e in A if e['base'] == b]))
print('%d actors; rules broken: %d' % (len(A), len(bad)))
print('\n'.join(bad))
k, W = 9, 1100
im = Image.new('RGB', (2 * W, W), (62, 66, 48))
dr = ImageDraw.Draw(im)
for o, b in enumerate(BASE):
    T = lambda q, o=o, b=b: (o * W + W / 2 + (q[1] - BASE[b][1]) / 100 * k, W / 2 - (q[0] - BASE[b][0]) / 100 * k)  # noqa: E731
    clip = lambda g, b=b: g.intersection(box(BASE[b][0] - 6000, BASE[b][1] - 6000, BASE[b][0] + 6000, BASE[b][1] + 6000))  # noqa: E731
    geo = [(LineString(w), (120, 95, 60), 14) for w in L['ways']] + [(LineString(abs_(c, q)), (165, 130, 80), 22) for _, _, c, q in TRACKS] + [(g, (90, 120, 255), 2) for _, g in routes.values()]
    for g, c, w in geo:
        z = clip(g)
        for q in getattr(z, 'geoms', [z]):
            if len(q.coords) > 1:
                dr.line([T(p) for p in q.coords], fill=c, width=w)
    for r in (30, 45):
        a, z = T((BASE[b][0] + r * 100, BASE[b][1] - r * 100)), T((BASE[b][0] - r * 100, BASE[b][1] + r * 100))
        dr.ellipse(a + z, outline=(90, 200, 90))
    for label, p in others:
        if clip(p).is_empty:
            continue
        q = T((p.x, p.y))
        dr.ellipse((q[0] - 4, q[1] - 4, q[0] + 4, q[1] + 4), fill=(200, 60, 60) if label.endswith(LEAVE) else (180, 180, 180))
    for e, s in S:
        if e['base'] == b:
            dr.polygon([T(p) for p in s.exterior.coords], fill=(230, 200, 90), outline=(0, 0, 0))
            dr.text(T((e['x'], e['y'])), e['key'], fill=(0, 0, 0))
im.save(V + 'village/camp/plan.png')
os.makedirs(V + 'camps', exist_ok=True)
# the group `ground`: decals and duckboards that block nothing (camp_ground.py). Only when all their Blueprints are saved and the test of the placement grid has passed: the importer leaves a package out
# when one of its classes is missing.
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import camp_ground  # noqa: E402

on_disk = lambda k: os.path.exists('D:/UE5Projects/RTS_Survival/Content' + BP[5:] + 'CampGround_' + k + '.uasset')  # noqa: E731
proof = V + 'village/test/ground.json'
passed = os.path.exists(proof) and json.load(open(proof))['errors'] == []
bad += camp_ground.rules()
flat = [dict(label='VEL_CAMP_Ground_%s_%02d' % (k, i + 1), **{'class': BP + 'CampGround_%s.BP_VEL_CampGround_%s_C' % (k, k)}, at=[round(q, 1) for q in (BASE['hq'][0] + n * 100, BASE['hq'][1] + e * 100, ground(BASE['hq'][0] + n * 100, BASE['hq'][1] + e * 100))],
             yaw=yaw, scale=k_, ground=True, tags=['VEL_CampGround'], props={}, group='ground') for i, (k, n, e, yaw, k_) in enumerate(camp_ground.PLACES)]
use = passed and all(on_disk(k) for k in {p[0] for p in camp_ground.PLACES})
print('group ground: %d pieces %s' % (len(flat), 'in the list' if use else 'NOT in the list yet: Blueprints or test missing'))
json.dump(dict(package='Camps', prefix='VEL_CAMP_', actors=[dict(label=e['label'], **{'class': BP + e['key'] + '.BP_VEL_' + e['key'] + '_C'}, at=[round(e['x'], 1), round(e['y'], 1), round(ground(e['x'], e['y']), 1)], yaw=round(e['yaw'], 2),
                                                                scale=e['scale'], ground=True, tags=[], props={}) for e in A] + (flat if use else [])), open(V + 'camps/%splacement.json' % ('' if LIVE and not bad else 'draft_'), 'w'), indent=1)
json.dump(dict(note='Worn tracks for the ground paint of the package camps (gravel and bare earth, soft edges, broken by grass). Unreal cm. Nothing depends on them.',
               tracks=[dict(name=n, width=w, points=abs_(b, q)) for n, w, b, q in TRACKS]), open(V + 'camps/tracks.json', 'w'), indent=1)
sys.exit(1 if bad else 0)
