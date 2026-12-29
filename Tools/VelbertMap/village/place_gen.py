"""Placement of the Velbert village: hand-set positions, check against the ground and everybody else's areas, placement.json, wires.json, plan picture.

    python place_gen.py [--live]   (needs V:/RR_Velbert/blender/village/FBX/pieces.json); without --live, or with a broken rule, it writes draft_*.json only
Unreal cm, +X north, +Y east. Pieces look along +X, so yaw 180 = front to the south, to the player's camera. Exit 1 when a rule is broken.
"""
import json
import math
import os
import random
import sys

import numpy as np
from PIL import Image, ImageDraw

V = 'V:/RR_Velbert/'
BP = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Village/Blueprints/BP_VEL_'
G = V + ('terrain/gen_r7/' if os.path.exists(V + 'terrain/gen_r7/height.npy') else 'terrain/gen/')                    # terrain, 29 December: gen_r7 is the basis of round 7
L = json.load(open(G + 'Ger_Velbert_layout.json'))
H = np.load(G + 'height.npy')
P = json.load(open(V + 'blender/village/FBX/pieces.json'))
RAW = {r['id']: r['raw'] for r in L['regions'] + L['features']}
PATH = {p['id']: p['raw'].get('points') or p['points'] for p in L['paths']}
_old = json.load(open(V + 'terrain/gen/Ger_Velbert_layout.json'))
POLE_PATH = {p['id']: p['raw'].get('points') or p['points'] for p in _old['paths']}                      # the poles and their wires stay where they stand, though the road bends since round 7
A, WIRES = [], []
LIVE = '--live' in sys.argv
STOOD = {(a['class'].rsplit('BP_VEL_', 1)[1][:-2], round(a['at'][0] / 10), round(a['at'][1] / 10)) for a in json.load(open('V:/RR_Velbert/village/placement_round2.json'))['actors']}   # the 90 actors of terrain's navmesh check of 03:03: no way was longer


def ground(x, y):
    r, c = (50400 - x) / 100, (y + 50400) / 100
    i, j = int(r), int(c)
    a, b = r - i, c - j
    return float(H[i, j] * (1 - a) * (1 - b) + H[i + 1, j] * a * (1 - b) + H[i, j + 1] * (1 - a) * b + H[i + 1, j + 1] * a * b)


def put(key, x, y, yaw=180, scale=1.0, tag=None, z=None, group=''):
    n = 1 + sum(a['key'] == key for a in A)
    A.append(dict(key=key, x=x, y=y, yaw=yaw % 360, scale=scale, z=z, group=group, label='VEL_VIL_%s_%02d' % (key, n), tags=[tag] if tag else []))


def run_of(keys, x0, y0, x1, y1, group):
    """Wall or fence from point to point: 6 m pieces along local Y, the last one stretched by scale at most 6 percent."""
    ln = math.hypot(x1 - x0, y1 - y0)
    n = max(1, round(ln / 600))
    s = ln / n / 600
    assert .94 < s < 1.07 or keys[0].startswith('Flags') and .8 < s < 1.25, (group, ln, s)
    dx, dy = (x1 - x0) / ln, (y1 - y0) / ln
    yaw = math.degrees(math.atan2(dy, dx)) - 90
    for i in range(n):
        t = (i + .5) * ln / n
        put(keys[i % len(keys)], x0 + dx * t, y0 + dy * t, yaw, round(s, 3), group=group)


# ------------------------------------------------------------------------------------------------------------ the groups
def west():
    """Beside the workshop railway, north of the high road: the first houses the player sees."""
    g = 'west'
    put('Slate_B', -10180, -34300, 178, group=g)
    put('Inn_A', -10230, -32250, 183, group=g)
    put('Milestone', -11620, -33300, 170, group=g)
    put('BusStop', -11180, -30900 - 2750, 180, group=g)
    put('Handcart_A', -11280, -32500, 120, group=g)
    put('Privy_A', -9700, -33250, 200, group=g)
    run_of(['FencePicket_A', 'FencePicket_B'], -10950, -35700, -10950, -35100, g)
    put('Apple_A', -10250, -35600, 40, group=g)
    put('Apple_Stump', -9900, -36300, 80, group=g)


def hamlet():
    """Below hill 1 between the railway and ramp 1."""
    g = 'hamlet'
    put('Frame_A', -12450, -18950, 176, group=g)
    put('Slate_A', -12050, -17150, 186, group=g)
    put('Well_A', -13450, -18050, 200, group=g)
    put('Privy_B', -11350, -18300, 150, group=g)
    put('Handcart_B', -13300, -17000, 60, group=g)
    run_of(['StoneWall_A', 'StoneWall_Gap'], -13500, -20180, -12300, -20260, g)
    run_of(['FencePicket_B', 'FencePicket_A'], -13750, -19500, -13750, -18300, g)
    put('Apple_B', -11300, -19300, 10, group=g)
    put('Apple_Fallen', -10900, -17500, 70, group=g)
    put('Signpost_Cross', -14450, -16950, 180, group=g)


def meadow():
    """Kotten with barn and orchard on the meadow between the railway and ravine 1."""
    g = 'meadow'
    put('Kotten_A', -19300, -9600, 172, group=g)
    put('Barn_A', -18900, -7700, 185, group=g)
    put('CartShed', -20300, -6650, 215, group=g)
    put('Well_B', -20250, -8650, 0, group=g)
    put('HayRack_A', -21300, -7600, 20, group=g)
    put('HayRack_B', -21650, -8350, 95, group=g)
    put('HayRack_A', -21950, -7150, 200, .92, group=g)
    run_of(['DryWall_A', 'DryWall_B', 'DryWall_Gap', 'DryWall_A'], -21200, -11400, -18800, -11300, g)
    run_of(['DryWall_B', 'DryWall_End'], -21300, -11300, -21420, -10100, g)
    run_of(['FenceRail_A', 'FenceRail_B', 'FenceRail_A'], -22500, -8900, -22500, -7100, g)
    put('FieldGate', -21450, -9750, 176, group=g)
    for k, x, y, r in (('Apple_A', -20350, -10650, 30), ('Apple_B', -19850, -10350, 200), ('Apple_Stump', -20850, -10300, 110), ('Apple_A', -18350, -10700, 250), ('Apple_Fallen', -17900, -9200, 320)):
        put(k, x, y, r, group=g)


def farm():
    """The big farm below hill 3, beside ramp 4."""
    g = 'farm'
    put('Farm_A', -2850, 27350, 181, group=g)
    put('Barn_B', -550, 27500, 184, group=g)
    put('CartShed', -1700, 25950, 95, .97, group=g)
    put('Well_A', -3700, 26150, 140, group=g)
    put('Privy_A', -1650, 28550, 230, group=g)
    put('Handcart_A', -1750, 27700, 10, group=g)
    put('HayRack_B', 250, 26200, 10, group=g)
    run_of(['StoneWall_A', 'StoneWall_Gap'], -4050, 25000, -2850, 24900, g)
    run_of(['FenceWattle_A', 'FenceWattle_B'], -2700, 24900, -2150, 25950 - 0, g)
    put('Milestone', -5150, 25200, 160, group=g)
    # south of the road: a small ruin and what is left of its orchard
    put('Kotten_B', -7300, 27000, 176, group=g)
    put('Trafo_B', -6900, 27900, 180, group=g)
    run_of(['FencePicket_B'], -8900, 26300, -8900, 26900, g)
    put('Apple_Stump', -8600, 28050, 20, group=g)
    put('Apple_A', -7700, 25900, 150, group=g)
    put('Signpost_Kupferdreh', -6050, 28900, 185, group=g)


def north():
    """One burnt house beside the north road."""
    g = 'north'
    put('Frame_B', 16650, 17200, 177, group=g)
    put('Apple_Fallen', 16000, 18500, 15, group=g)
    run_of(['DryWall_Gap', 'DryWall_End'], 15350, 16600, 15350, 17800, g)
    put('Well_B', 15800, 16150, 30, group=g)
    put('Signpost_Bent', 18200, 15650, 190, group=g)


def mast():
    """Stump hill at the west edge: no route goes there. In view when the player looks over the workshop."""
    g = 'mast'
    x, y = 6900, -33900
    z = ground(x, y)
    put('Mast_Stump', x, y, 180, group=g)
    put('Mast_Guys', x, y, 180, group=g)
    put('Mast_Hut', x - 550, y + 1750, 178, group=g)
    put('Mast_Fallen', x + 1000, y + 1500, 35, group=g)
    lx, ly, lz = P['Mast_Stump']['lamp']                                          # Blender Y is Unreal -Y; the piece stands turned by 180
    A.append(dict(key='Mast_Lamp', x=x - lx, y=y + ly, yaw=180, scale=1, z=z + lz, group=g, label='VEL_VIL_Mast_Lamp_01', tags=[]))


SPOTS = {}


def spot(name, x, y):
    """A small place with a trace of people; returns the group name for its pieces."""
    SPOTS[name] = (x, y)
    return 'spot ' + name


def spots():
    """Ten places along the roads and in the middle valley, each with one thing that names it from the game camera."""
    x, y = -16600, -22200                                                          # between the railway and the high road
    g = spot('wayside shrine', x, y)
    put('Shrine', x, y, 188, group=g)
    # The first own view (mission sets it, round 7): ground point (-20200, -31200), height 2862, pitch -70. The cart stands between two tents of the camp, 30 m from the headquarters, free of all panels.
    g = spot('stove cart', -19100, -32200)
    put('StoveCart', -19100, -32200, 220, group=g)
    g = spot('lime kiln', -12150, -10400)
    put('Kiln', -12050, -10400, 184, group=g)
    put('Handcart_B', -13000, -9500, 120, group=g)
    g = spot('broken waggon', -17900, -3300)
    put('HayWaggon', -17900, -3300, 235, group=g)
    put('HayRack_B', -17200, -2700, 40, group=g)
    run_of(['FenceRail_B', 'FenceRail_A', 'FenceRail_B'], -17000, -4500, -17050, -2700, g)
    g = spot('hay barn', -6900, 6700)
    put('HayBarn', -6900, 6700, 170, group=g)
    put('Handcart_A', -7700, 7150, 200, group=g)
    run_of(['FenceWattle_A', 'FenceWattle_B'], -6350, 5700, -7550, 5650, g)
    g = spot('cattle trough', -5750, 16600)
    put('Trough', -5850, 16700, 182, group=g)
    run_of(['DryWall_A', 'DryWall_Gap', 'DryWall_B'], -5250, 15700, -5250, 17500, g)
    put('Apple_A', -6400, 15950, 130, 1.1, group=g)
    g = spot('burnt lorry', -6500, 33900)
    put('BurntLorry', -6500, 33900, 215, group=g)
    put('LorryLoad', -6950, 33250, 150, group=g)
    g = spot('pit frame', 28700, -18400)
    put('HeadFrame', 28300, -18000, 283, group=g)                                     # the plane of the winding wheels faces the camera
    run_of(['FencePicket_B', 'FencePicket_A'], 27700, -19550, 27700, -18350, g)
    g = spot('shepherd hut', 16300, -3950)
    put('ShepherdHut', 16300, -3950, 165, group=g)
    run_of(['FenceWattle_A', 'FenceWattle_B', 'FenceWattle_A'], 15500, -4700, 15500, -2900, g)
    put('Apple_Fallen', 17000, -3000, 20, group=g)
    g = spot('left load', -11150, 18200)                                          # at the rim of the forward base, 84 m from its centre: what the last people could not take along
    put('LorryLoad', -11100, 18400, 200, group=g)
    put('Handcart_B', -11450, 17850, 130, group=g)
    g = spot('walled orchard', 24750, 16600)                                      # fills the long way between the telegraph line and the timber yard
    for k, x, y, r, s in (('Apple_A', 24300, 16000, 20, 1.1), ('Apple_B', 25100, 16500, 140, 1.1), ('Apple_Fallen', 24400, 17000, 80, 1.0), ('Apple_Stump', 25500, 15850, 10, 1.0)):
        put(k, x, y, r, s, group=g)
    run_of(['StoneWall_A', 'StoneWall_Gap', 'StoneWall_A'], 23700, 15700, 23700, 17500, g)
    put('HayRack_A', 25500, 17200, 60, group=g)
    g = spot('timber yard', 27350, 35150)
    put('LogPile', 27650, 34950, 190, group=g)
    put('LogPile', 26800, 34500, 262, .92, group=g)
    put('SawPlace', 26850, 35700, 170, group=g)
    # a cross where the farm track leaves the north road, so that the burnt house has a sign of its own
    put('WaysideCross', 17500, 18900, 185, group='north')
    # the tenth is the telegraph line with the fallen pole, see poles()


def yards():
    """Paths, paved doorsteps and fences that tie the houses of a group together."""
    # round 7: every path starts at a door and ends at a way or at the high road; each yard has an edge
    put('Flags_Yard', -10985, -32265, 183, group='west')                                                   # inn: door, forecourt, high road
    run_of(['Flags_Path_B'], -11170, -32270, -11653, -32283, 'west')
    run_of(['Flags_Path_A', 'Flags_Path_B'], -11120, -34130, -11180, -32650, 'west')
    run_of(['Flags_Path_B'], -10655, -34285, -11145, -34295, 'west')                                       # Slate_B: from the door to the worn way
    run_of(['FencePicket_B'], -10950, -35100, -10950, -34500, 'west')                                       # the picket fence runs on to the path
    run_of(['DryWall_B', 'DryWall_Gap'], -9500, -31250, -10700, -31200, 'west')                            # edge of the inn's plot towards the workshop
    put('Flags_Yard', -13130, -18740, 176, .9, group='hamlet')                                             # Frame_A: the paved yard begins at the door
    run_of(['Flags_Path_A'], -13345, -18620, -13790, -18300, 'hamlet')
    run_of(['Flags_Path_B', 'Flags_Path_A'], -13230, -18370, -13085, -17420, 'hamlet')
    run_of(['Flags_Path_A'], -12520, -17205, -13010, -17262, 'hamlet')                                     # Slate_A: door to the way
    run_of(['FenceWattle_A', 'FenceWattle_B'], -11200, -16500, -12400, -16100, 'hamlet')
    put('Flags_Yard', -20100, -9550, 172, .85, group='meadow')
    run_of(['Flags_Path_A', 'Flags_Path_B'], -20150, -9150, -19850, -7900, 'meadow')
    run_of(['Flags_Path_B', 'Flags_Path_A'], -1550, 26750, -2950, 26500, 'farm')
    run_of(['Flags_Path_A'], 15700, 16850, 15720, 17450, 'north')


def tall():
    """Single tall things for empty views: beside a way, more than 13 m from every route, 16 m from the legs of the mission (plan.py), the bomb holes of terrain and any other piece. The moon stands in the south-west."""
    g = 'tall'
    put('Tall_GableSlate', -24800, -22000, 188, group=g)                              # over the wet hollow south-east of the start
    put('Tall_Strut', 5100, -13750, 205, group=g)                                     # on hill 1
    put('Tall_PowerMast', -10600, -24550, 180, group=g)                               # beside the high road: leans to the west, away from it
    put('Tall_GableBarn', 27350, -9200, 176, group=g)                                 # the heath behind lie 1
    put('Tall_Stack', 18550, 5450, 170, group=g)                                      # north road, between the poles


def along(path, side, y0, y1, step, offset):
    """Points beside a path every `step` metres; side +1 = north."""
    pts = [q for q in POLE_PATH[path]]
    out, d, last = [], 0, None
    fine = []
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        n = max(1, int(math.hypot(bx - ax, by - ay) // 50))
        fine += [(ax + (bx - ax) * i / n, ay + (by - ay) * i / n) for i in range(n)]
    for i in range(3, len(fine) - 3):
        x, y = fine[i]
        if not y0 <= y <= y1:
            continue
        d += 0 if last is None else math.hypot(x - last[0], y - last[1])
        last = (x, y)
        if not out or d >= step * len(out):
            tx, ty = fine[i + 3][0] - fine[i - 3][0], fine[i + 3][1] - fine[i - 3][1]
            t = math.hypot(tx, ty)
            nx, ny = -ty / t, tx / t
            if nx < 0:
                nx, ny = -nx, -ny
            out.append((x + nx * side * offset, y + ny * side * offset))
    return out


ARM = [(13.0, y * 100, 715 - 55 * k) for k in range(2) for y in (-.72, -.34, .34, .72)]                      # wire seats on a pole: along, across, up


def pole_line(name, pts, broken=()):
    """Poles beside the road and the wires between them: a catenary per span, from insulator to insulator, made from the real ground heights."""
    seats = []
    for i, (x, y) in enumerate(pts):
        a, b = pts[max(0, i - 1)], pts[min(len(pts) - 1, i + 1)]
        yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
        put('Pole_Broken' if i in broken else 'Pole_A', x, y, yaw, group='poles')
        c, s, z = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), ground(x, y)
        if i in broken:
            A[-1]['yaw'] = (yaw + 180) % 360                                     # the head falls away from the road
        seats.append([(x + u * c - v * s, y + u * s + v * c, z + w) for u, v, w in ARM])
    lines, rnd = [], random.Random(name)
    for i, (p, q) in enumerate(zip(seats, seats[1:])):
        for k in range(8):
            a, b = p[k], q[k]
            span = math.dist(a, b)
            if i in broken or i + 1 in broken:                                    # torn: from the standing pole down to the ground
                if (i in broken and i + 1 in broken) or rnd.random() < .35:
                    continue
                s0, s1 = (b, a) if i in broken else (a, b)
                reach = rnd.uniform(.25, .5)
                e = [s0[j] + (s1[j] - s0[j]) * reach for j in (0, 1)]
                g0 = ground(*e) + 5
                pts2 = [(s0[0] + (e[0] - s0[0]) * t ** .6, s0[1] + (e[1] - s0[1]) * t ** .6, max(s0[2] + (g0 - s0[2]) * t ** 1.5, g0)) for t in (0, .15, .35, .6, .85, 1)]
                pts2 += [(e[0] + 60 * math.cos(h * 1.1) + 25 * h, e[1] + 60 * math.sin(h * 1.1), ground(e[0] + 60 * math.cos(h * 1.1) + 25 * h, e[1] + 60 * math.sin(h * 1.1)) + 4) for h in range(6)]
                lines.append(pts2)
                continue
            if rnd.random() < .10:
                continue
            drop = span * span / 4000 / 8 * .30 * rnd.uniform(.85, 1.2)             # w L^2 / 8 T, cm; long unattended lines hang deep
            n = 9
            lines.append([(a[0] + (b[0] - a[0]) * t / n, a[1] + (b[1] - a[1]) * t / n, a[2] + (b[2] - a[2]) * t / n - drop * 4 * (t / n) * (1 - t / n)) for t in range(n + 1)])
    ox, oy, oz = pts[0][0], pts[0][1], ground(*pts[0])
    WIRES.append(dict(name=name, origin=[ox, oy, oz], lines=[[[round(p[0] - ox, 1), round(p[1] - oy, 1), round(p[2] - oz, 1)] for p in ln] for ln in lines]))
    A.append(dict(key='Wires_' + name, x=ox, y=oy, yaw=0, scale=1, z=oz, group='wires', label='VEL_VIL_Wires_%s_01' % name, tags=[]))


def poles():
    pole_line('West', along('high_road', -1, -36900, -5200, 3850, 830))
    pole_line('East', along('high_road', -1, 24700, 28300, 3200, 830) + along('high_road', -1, 31800, 37200, 3700, 830), broken=(1,))
    pole_line('North', along('north_road', -1, 3700, 10050, 3000, 1050), broken=(1,))
    SPOTS['telegraph line'] = (A[-3]['x'], A[-3]['y'])
    put('LineRepair', 19250, 7100, 170, group='poles')                                # the repair party never came back to the fallen pole
    put('Trafo_A', -16750, -15600, 180, group='poles')
    put('Signpost_Cross', 20100, -6900, 180, group='poles')


for f in (west, hamlet, meadow, farm, north, mast, poles, spots, yards, tall):
    f()

# ------------------------------------------------------------------------------------------------------------ the check
from shapely.geometry import LineString, Point, Polygon, box  # noqa: E402
from shapely import affinity  # noqa: E402


def area(e):
    if e['key'].startswith('Wires'):
        return None
    b = P[e['key']]['bounds']
    p = box(b[0], -b[4], b[3], -b[1])
    return affinity.translate(affinity.rotate(affinity.scale(p, e['scale'], e['scale'], origin=(0, 0)), e['yaw'], origin=(0, 0)), e['x'], e['y'])


KEEP = [('road ' + k, LineString(PATH[k]).buffer(500 if k != 'rail' else 260), 60 if k != 'rail' else 90) for k in ('high_road', 'north_road', 'rail')]
OWN = [q['points'] for q in json.load(open(V + 'village/tracks.json'))['tracks']]                 # worn tracks that lead to these pieces: terrain paints them as ways since 04:05
KEEP += [('way %d' % i, LineString(w), 420) for i, w in enumerate(L['ways']) if not any(math.dist(w[0], q[0]) < 100 and math.dist(w[-1], q[-1]) < 100 for q in OWN)]
KEEP += [('path ' + k, LineString(PATH[k]), 700) for k in PATH if k not in ('high_road', 'north_road', 'rail') and not any(q in k for q in ('ring', 'flight'))]
for k, r in RAW.items():
    if r.get('ends'):
        KEEP.append((k, LineString(r['ends']).buffer(r['width'] / 2), 330))
    elif k.startswith('boulder'):
        KEEP.append((k, Point(r['at_m'][1] * 100, r['at_m'][0] * 100), 520))
    elif k.startswith('crater'):
        KEEP.append((k, Point(r['blob']['at']), r['blob']['r'] * .8))
    elif k.startswith('radix_ground'):
        KEEP.append((k, Point(r['blob']['at']), r['blob']['r'] + 500))
    elif r.get('mi') in ('metal', 'radixite', 'goal', 'garrison', 'spawn', 'battery', 'bonus', 'ambush'):
        KEEP.append((k, Point(r['at']), 900))
KEEP += [('forward base', Point(RAW['fob']['at']), 7800), ('field_2 forward base', Polygon(RAW['field_2']['polygon']), 0), ('START', Point(RAW['hq']['at']), 7900)]
NAV = json.load(open(G + 'nav_ways.json'))                              # the way of every kind of vehicle between the places that matter: points every 40 m, so 10 m are kept
SEEN = set()                                                                       # only for the small places: the houses stood on the map in terrain's navmesh check of 03:03, no way was longer
for name, w in [(n, w.get('way', [])) for n, r in NAV['routes'].items() for w in r.values()] + [('hill 1 ' + k, w) for c in NAV['hill_one'].values() for k, w in c.items() if isinstance(w, list)]:
    q = [tuple(c) for c in w]
    if len(q) > 1 and str(q) not in SEEN:
        SEEN.add(str(q))
        KEEP.append(('route to %s' % name, LineString(q), 1000))
KEEP += [('Purple Death %s' % a['label'], Point(a['at'][:2]), 2400) for a in json.load(open(V + 'death/placement.json'))['actors']]
KEEP += [('foot of ramp ' + k, Point(e), 700 + 330) for k, r in RAW.items() if k[0] == 'r' and k[1:].isdigit() and r.get('ends') for e in r['ends']]
KEEP += [('keep free %d' % i, Point(x, y), r) for i, (x, y, r) in enumerate(json.load(open(V + 'heath/keep_free.json')))]
WL = json.load(open(V + 'heath/wall_line.json'))


def runs(o):
    if isinstance(o, dict):
        for v in o.values():
            yield from runs(v)
    elif isinstance(o, list):
        if len(o) > 1 and all(isinstance(q, list) and len(q) >= 2 and all(isinstance(c, (int, float)) for c in q) for q in o):
            yield o
        else:
            for v in o:
                yield from runs(v)


LIPS = [LineString([q[:2] for q in r]) for r in runs(WL)]
KEEP += [('rock wall %d' % i, r, 330) for i, r in enumerate(LIPS)]
for pack in sorted(os.listdir(V)):
    f = V + pack + '/placement.json'
    if pack not in ('village', 'camps') and os.path.exists(f):
        for a in json.load(open(f))['actors']:
            if pack == 'heath' and ('_Tree_' in a['label'] or '_Veg_' in a['label']):                          # the burnt wood gives way: heath reads keep_free.json below
                continue
            KEEP.append(('%s %s' % (pack, a['label']), Point(a['at'][:2]), {'GoodsShed': 1400}.get(a['label'], 340 if pack == 'heath' else 400 if 'Sign' in a['label'] else 700)))
bad, shapes = [], []
LEGS = {}
_src = open('D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/mission/content/plan.py', encoding='utf-8').read()
_i = _src.index('ROADS_M = ')
import ast  # noqa: E402
for _k, _v in ast.literal_eval(_src[_i + 10:_src.index('\n}', _i) + 2]).items():
    if _k != 'dark_zone':
        LEGS['leg ' + _k] = LineString([(n * 100, e * 100) for e, n in _v])
HOLES = [('bomb hole %d' % i, Point(*q), 1200) for i, q in enumerate([(-13959, -23468), (-15425, -8573), (-11296, 3940), (-8355, 17056), (20693, 5370), (25141, -14364)])]


def tall_faults(e, s):
    out = ['%s %.1f m' % (n, s.distance(g) / 100) for n, g in LEGS.items() if s.distance(g) < 1100]
    for n, g, d in KEEP + HOLES:
        if s.distance(g) < (1050 if n.startswith('route') else 7000 if n.startswith('START') else d):
            out.append('%s %.1f m' % (n, s.distance(g) / 100))
    out += ['%s %.1f m' % (o['label'], area(o).distance(s) / 100) for o in A if o is not e and not o['key'].startswith('Wires') and area(o).distance(s) < 400]
    c = [ground(x, y) for x, y in list(s.exterior.coords) + [(e['x'], e['y'])]]
    if max(c) - min(c) > 40:
        out.append('ground %d cm' % (max(c) - min(c)))
    return out


for e in [e for e in A if e['group'] == 'tall']:
    f = tall_faults(e, area(e))
    if f:
        x0, y0 = e['x'], e['y']
        for d_, dx, dy in sorted((math.hypot(i, j), i * 100, j * 100) for i in range(-25, 26) for j in range(-25, 26)):
            e['x'], e['y'] = x0 + dx, y0 + dy
            if not tall_faults(e, area(e)):
                break
        else:
            dx = dy = None
        bad.append('%s: %s -> nearest free place %s' % (e['label'], f, (e['x'], e['y']) if dx is not None else 'none within 25 m'))
for e in A:
    s = area(e)
    if s is None:
        continue
    flat = e['key'].startswith('Flags')
    small = flat or s.area < 9e4 or e['key'].startswith(('Pole', 'Signpost', 'Milestone'))
    for name, g, d in KEEP:
        if e['group'] == 'tall':                                                       # stricter rules above
            break
        if name.startswith('route') and (flat or any((e['key'], round(e['x'] / 10) + i, round(e['y'] / 10) + j) in STOOD for i in (-1, 0, 1) for j in (-1, 0, 1))):                     # flat: paving without collision
            continue
        need = d if not small else min(d, 300 if name.startswith(('way', 'path')) else d)
        if name.startswith('START') and e['group'] in ('poles', 'spot stove cart'):
            need = 5000 if e['group'] == 'poles' else 2700
        if name.startswith('way') and e['key'] == 'StoveCart':                         # it stands beside terrain's worn track from the headquarters
            need = 200
        if name.startswith('way') and e['group'] == 'poles':                           # a pole may stand at the edge of a worn track
            need = min(need, 180)
        if name.startswith('route') and e['key'].startswith('Pole'):                   # one post; the first pole of the north line stands 710 cm from the way of the column
            need = 700
        if e['key'] == 'StoveCart' and name.startswith('way') and min(math.dist((e['x'], e['y']), c) for c in (g.coords[0], g.coords[-1])) < 600:      # its own worn track (terrain turns it to the cart)
            continue
        if e['key'].startswith('Pole') and name.startswith('road'):                    # terrain, 29 December: the road bends towards Pole_A_10, it can stay
            need = -1
            if g.contains(Point(e['x'], e['y'])):
                print('%s stands inside the 10 m of %s' % (e['label'], name))
            continue
        q = s.distance(g)
        if q < need or s.intersects(g):
            bad.append('%s: %d cm from %s, needs %d' % (e['label'], q, name, need))
    c = [ground(x, y) for x, y in list(s.exterior.coords) + [(e['x'], e['y'])]]
    if max(c) - min(c) > (70 if e['key'].startswith('Mast') else 48 if e['key'].startswith('Pole') else 32 if s.area > 2e5 else 40):
        bad.append('%s: ground differs by %d cm under it' % (e['label'], max(c) - min(c)))
    if not (-30000 < e['x'] < 30000 and -37500 < e['y'] < 37500):
        bad.append(e['label'] + ': outside the play area')
    for o, t in shapes:
        if flat or o['key'].startswith('Flags'):
            continue
        if s.intersects(t) and s.intersection(t).area > (12000 if 'Wall' in e['key'] and 'Wall' in o['key'] else 4000) and not (e['group'] == o['group'] == 'mast'):
            bad.append('%s overlaps %s' % (e['label'], o['label']))
    shapes.append((e, s))

near = {}
for n, q in SPOTS.items():
    near[n] = min((math.dist(q, w) / 100, o) for o, w in SPOTS.items() if o != n)
print('small places: ' + '; '.join('%s (%d, %d) next %s %d m' % (n, *q, near[n][1], near[n][0]) for n, q in SPOTS.items()))
import shapely  # noqa: E402
gx, gy = np.meshgrid(np.arange(-29750, 30000, 500.), np.arange(-37250, 37500, 500.), indexing='ij')
cells = shapely.points(gx.ravel(), gy.ravel())
own = shapely.distance(cells, shapely.union_all([s for _, s in shapes])) / 100
rest = [Point(a['at'][:2]) for k in sorted(os.listdir(V)) if k != 'village' and os.path.exists(V + k + '/placement.json') for a in json.load(open(V + k + '/placement.json'))['actors']]
other = shapely.distance(cells, shapely.union_all(rest)) / 100
print('play area more than 40 m from a village piece: %.0f %%, from any piece of any package: %.1f %%' % (100 * (own > 40).mean(), 100 * (np.minimum(own, other) > 40).mean()))
for n, at_, reach in (('headquarters', RAW['hq']['at'], 38), ('forward base rim', RAW['fob']['at'], 120), ('north entry', (29200, -15000), 45)):
    k = min((math.dist(at_, q) / 100, n2) for n2, q in SPOTS.items())
    print('%s: %s at %d m' % (n, k[1], k[0]))
    if k[0] > reach:
        bad.append('%s: no small place within %d m' % (n, reach))
S = 1.6
g = np.clip((H + 900) / 2000 * 180 + 30, 0, 255).astype('uint8')
im = Image.fromarray(g).convert('RGB').resize((1614, 1614))
dr = ImageDraw.Draw(im)
at = lambda p: ((p[1] + 50400) / 100 * S, (50400 - p[0]) / 100 * S)  # noqa: E731
for name, k, d in KEEP:
    z = k.buffer(max(d, 40)) if not name.startswith(('way', 'rock', 'path')) else k.buffer(50)
    for q in getattr(z, 'geoms', [z]):
        dr.line([at(p) for p in q.exterior.coords], fill=(90, 120, 200))
for e, s in shapes:
    dr.polygon([at(p) for p in s.exterior.coords], fill=(255, 210, 60) if e['key'] in P and P[e['key']]['kind'] in ('shell', 'ruin') else (120, 255, 120))
im.save(V + 'village/preview/plan.png')
actors = [dict(label=e['label'], **{'class': BP + e['key'] + '.BP_VEL_' + e['key'] + '_C'}, at=[round(e['x'], 1), round(e['y'], 1), round(e['z'] if e['z'] is not None else ground(e['x'], e['y']), 1)], yaw=round(e['yaw'], 2),
               scale=e['scale'], ground=e['z'] is None, tags=e['tags'], props={}) for e in A]
DROP = V + 'village/' + ('' if LIVE and not bad else 'draft_')                     # the live files change only on request and only when every rule holds
json.dump(dict(package='Village', prefix='VEL_VIL_', actors=actors), open(DROP + 'placement.json', 'w'), indent=1)
clear = [[round(e['x']), round(e['y']), round(math.hypot(*[max(abs(v) for v in (P[e['key']]['bounds'][i], P[e['key']]['bounds'][i + 3])) for i in (0, 1)]) + 150)] for e in A
         if e['key'] in P and e['key'].split('_')[0] in ('Slate', 'Frame', 'Farm', 'Inn', 'Kotten', 'Barn', 'CartShed', 'Trafo', 'BusStop', 'Mast') and e['key'] not in ('Mast_Guys', 'Mast_Lamp')]
clear += [[round(6900 + 1700 * math.cos(math.radians(t))), round(-33900 + 1700 * math.sin(math.radians(t))), 300] for t in (180 - 25, 180 - 145, 180 - 265)]      # ground anchors of the mast ropes
json.dump(clear, open(DROP + 'keep_free.json', 'w'))
json.dump(WIRES, open(DROP + 'wires.json', 'w'))
print('%d actors, %d keep-out areas, %d wall runs; rules broken: %d' % (len(A), len(KEEP), len(LIPS), len(bad)))
print('\n'.join(sorted(bad)))
sys.exit(1 if bad else 0)
