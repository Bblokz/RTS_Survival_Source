"""The only description of the Warsaw escarpment: cliff line, slope heights, ramp centre lines, stairs, zoo pits.

Plain Python (no Unreal, no Blender): the Blender generators, make_placement.py, the nav boxes and the tests read it.
Units cm, Unreal axes: +X north, +Y east. "d" = distance up the slope from its foot, square to the cliff line.

    python esc_line.py          writes Saved/Warsaw/escarpment/terrain_spec.json and prints the checks
"""
import json
import math
import os

ROOT = 'D:/UE5Projects/RTS_Survival/'
OUT = ROOT + 'Saved/Warsaw/escarpment/'
LAYOUT = ROOT + 'MapDesigner/Warsaw/warsaw_C.layout.json'
UP = 1200.0
ESC_W = 2600.0
# corners of the cliff line (gen_warsaw.py, variant_c: ESC with the spurs at 3000 and -25500)
TOP = [(-33000, -3500), (-28000, -4269), (-27000, -319), (-24000, -319), (-23000, -5038), (-20000, -5500), (-8000, -8000), (500, -8654),
       (1500, -4415), (4500, -4415), (5500, -9038), (13000, -9600), (20000, -9200), (33000, -12500)]
FOOT = [(-33000, -900), (-28000, -1669), (-27000, 1581), (-24000, 1581), (-23000, -2438), (-20000, -2900), (-8000, -5400), (500, -6054),
        (1500, -2515), (4500, -2515), (5500, -6438), (13000, -7000), (20000, -6600), (33000, -9900)]
STAIRS = {'North': 8200.0, 'Mid': -1500.0, 'South': -10300.0}
RAMP_LIFT = 8.0             # the deck stands this much above the carved ground
WALL_IN, WALL_OUT = 50.0, 90.0      # a ramp wall stands from half width - WALL_IN to half width + WALL_OUT
# zoo: (x, y, radius along x, radius along y, depth, kind); radii to the inner face of the wall. Targowa street (22 m) cuts the
# north-east corner of the zoo: nothing stands beyond its kerb (check_zoo.py), so the sketch's 3 x 3 became seven.
PITS = [(29150, 8780, 620, 620, 200, 'bear'), (29100, 10560, 740, 700, 200, 'pool'),
        (26150, 8560, 820, 780, 220, 'rock'), (26120, 10560, 640, 640, 180, 'pool'),
        (23250, 8680, 900, 760, 180, 'pool'), (22900, 10480, 640, 640, 0, 'cage'), (23000, 12430, 640, 560, 200, 'bear')]


def interp(line, x):
    for a, b in zip(line[:-1], line[1:]):
        if a[0] <= x <= b[0]:
            return a[1] + (b[1] - a[1]) * (x - a[0]) / (b[0] - a[0])
    return line[0][1] if x < line[0][0] else line[-1][1]


def top_y(x):
    return interp(TOP, x)


def foot_y(x):
    return interp(FOOT, x)


def _seg(p, a, b):
    """(distance, share along) from p to segment ab."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = max(0.0, min(1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / (dx * dx + dy * dy)))
    return math.hypot(p[0] - a[0] - t * dx, p[1] - a[1] - t * dy), t


def line_dist(p, line):
    return min(_seg(p, a, b)[0] for a, b in zip(line, line[1:]))


def natural(x, y):
    """Ground height (cm) of the plain slope: 0 east of the foot, 1200 west of the top, between them by the distances to
    both lines. On the long stretches that is the straight 46 % slope of the layout."""
    if y >= foot_y(x):
        return 0.0
    if y <= top_y(x):
        return UP
    a, b = line_dist((x, y), FOOT), line_dist((x, y), TOP)
    return UP * a / (a + b)


# ------------------------------------------------------------------ ramps
_RAMPS = None


def ramps():
    """{id: {line: [(x, y)], cum: [s], length, width}}: the smoothed centre lines of the layout tool, foot first."""
    global _RAMPS
    if _RAMPS is None:
        _RAMPS = {}
        for k, r in json.load(open(OUT + 'ramp_centrelines.json')).items():
            line = [tuple(p) for p in r['line']]
            cum = [0.0]
            for a, b in zip(line, line[1:]):
                cum.append(cum[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
            _RAMPS[k] = dict(line=line, cum=cum, length=cum[-1], width=r['width'])
    return _RAMPS


def ramp_at(rid, s):
    """(x, y, heading in radians) at arc length s."""
    r = ramps()[rid]
    s = max(0.0, min(r['length'], s))
    for i in range(len(r['line']) - 1):
        if s <= r['cum'][i + 1] or i == len(r['line']) - 2:
            a, b = r['line'][i], r['line'][i + 1]
            t = (s - r['cum'][i]) / (r['cum'][i + 1] - r['cum'][i])
            return a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, math.atan2(b[1] - a[1], b[0] - a[0])


def ramp_height(rid, s):
    """Carved ground: linear in arc length, 0 at the foot, 1200 at the top."""
    r = ramps()[rid]
    return UP * max(0.0, min(1.0, s / r['length']))


# Mostowa opens to the right at its head into the glacis road (terrain's request: only 4.5 m were left beside the yard house there):
# the deck reaches the street 9 m before the end, and from there the wall on that side (+1 = left of the way up) is missing.
LEVEL_END = {'mostowa': 900.0}
OPEN_SIDE = {('mostowa', 1): 880.0}


def deck_height(rid, s):
    """Top of the ramp's deck without its 2 cm: like ramp_height(), but level over the last LEVEL_END. The carved ground stays below it."""
    return UP * max(0.0, min(1.0, s / (ramps()[rid]['length'] - LEVEL_END.get(rid, 0.0))))


def ramp_near(p):
    """(id, distance from the centre line, arc length) of the ramp nearest to p."""
    best = None
    for k, r in ramps().items():
        for i, (a, b) in enumerate(zip(r['line'], r['line'][1:])):
            d, t = _seg(p, a, b)
            if best is None or d < best[1]:
                best = (k, d, r['cum'][i] + t * (r['cum'][i + 1] - r['cum'][i]))
    return best


def ground(x, y):
    """The carved landscape: natural slope, cut or filled to ramp height inside the ramp walls."""
    k, d, s = ramp_near((x, y))
    if d <= ramps()[k]['width'] / 2 + 20 and 0 < s < ramps()[k]['length']:
        return ramp_height(k, s) - RAMP_LIFT
    return natural(x, y)


# ------------------------------------------------------------------ places on the slope
def frame(x):
    """(foot point x, y, yaw of the cliff line in degrees, slope width square to it) for the plain stretch at x."""
    y = foot_y(x)
    for a, b, t in zip(FOOT, FOOT[1:], TOP):
        if a[0] <= x <= b[0]:
            yaw = math.atan2(b[1] - a[1], b[0] - a[0])
            return x, y, math.degrees(yaw), abs((t[0] - a[0]) * math.sin(yaw) - (t[1] - a[1]) * math.cos(yaw))
    raise ValueError(x)


def terrain_spec():
    r = {}
    for k, v in ramps().items():
        r[k] = dict(centre_line=[[round(p[0], 1), round(p[1], 1), round(ramp_height(k, s) - RAMP_LIFT, 1)] for p, s in zip(v['line'], v['cum'])],
                    half_width=v['width'] / 2 + 20, natural_from=v['width'] / 2 + 80)
    return dict(
        about='What the Escarpment package expects from the landscape (cm, Unreal axes). Code: Source/Tools/WarsawMap/escarpment/esc_line.py: natural(x, y), ground(x, y).',
        slope='Straight slope from 0 at "foot" to 1200 at "top". Noise at most +-15 cm on the slope. My walls stand on it and reach 1 m into it. No terraces.',
        foot=FOOT, top=TOP, ramps=r,
        ramp_rule='Inside half_width of the centre line: the third number, no noise. From natural_from outwards: the untouched slope, NO 4 m blend; walls 1.4 m thick stand on that step. The decks are meshes (profile GroundNoBuilding) and lie 8 cm above the carved ground, flush at both ends.',
        zoo_pits=[dict(at=[x, y], rx=rx, ry=ry, depth=dp, kind=k) for x, y, rx, ry, dp, k in PITS if dp],
        zoo_rule='Optional: dig each ellipse to -depth inside (rx, ry), ground level from rx + 60 outwards. The walls reach that deep, the enclosures also work undug.')


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    json.dump(terrain_spec(), open(OUT + 'terrain_spec.json', 'w'), indent=1)
    L = json.load(open(LAYOUT))
    print('worst difference to the layout line: %.0f cm' % max(max(abs(top_y(x) - t), abs(foot_y(x) - f)) for x, t, f in L['mission']['cliff'] if abs(x) <= 31000))
    for k, v in ramps().items():
        print(k, 'length %.0f grade %.1f %%' % (v['length'], 100 * UP / v['length']))
        for i in range(0, 11):
            s = v['length'] * i / 10
            x, y, h = ramp_at(k, s)
            q = v['width'] / 2 + 100
            l, rr = (natural(x - math.sin(h) * q * e, y + math.cos(h) * q * e) for e in (1, -1))
            print('   s %5.0f (%6.0f, %6.0f) deck %5.0f  natural at +n %5.0f  at -n %5.0f' % (s, x, y, ramp_height(k, s), l, rr))
    for n, x in STAIRS.items():
        print('stairs', n, [round(v, 1) for v in frame(x)])
