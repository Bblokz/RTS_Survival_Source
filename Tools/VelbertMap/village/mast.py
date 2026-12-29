"""The stump of the Langenberg radio mast (vellib): lattice on its foot insulator, broken and bent; guys and anchors; the fallen piece; the concrete house."""
import math
import random

from mathutils import Matrix, Vector

from props import insulator, sag
from vellib import M, UP, X, Y, fill, nz, smooth

N_W = (-1.0, .05)
ANCHORS = [(17.0, 25.0), (17.0, 145.0), (17.0, 265.0)]                              # radius, angle (degrees, piece's frame)
BASE = 1.55                                                                        # the lattice starts above its insulator


def bend(p):
    """The upper part folded over to the +Y side when the mast came down."""
    z = p.z - 14.5
    if z <= 0:
        return p + Vector((.02 * p.z, .015 * p.z, 0))
    k = min(z, 3.0)
    a = k / 3.0 * .55
    c = Vector((.29, .22, 14.5))
    y = 3.0 * (1 - math.cos(a)) / max(a, 1e-3) * (k / 3) + (z - k) * math.sin(a)
    h = 3.0 * math.sin(a) / max(a, 1e-3) * (k / 3) + (z - k) * math.cos(a)
    return c + Vector((p.x, p.y * math.cos(a) + y, h - p.y * math.sin(a)))


def lattice(m, r, z0, z1, half=.80, bay=1.35, torn=0, f=lambda p: p, start=0):
    legs = [(half, -half), (half, half), (-half, half), (-half, -half)]
    n = round((z1 - z0) / bay)
    P = lambda x, y, z: f(Vector((x, y, z)))  # noqa: E731
    for i in range(n):
        a, b = z0 + (z1 - z0) * i / n, z0 + (z1 - z0) * (i + 1) / n
        band = ('red', 'pale')[(i + start) // 4 % 2] if i + start > 1 else 'steel'
        left = n - i
        for q in range(4):
            (x0, y0), (x1, y1) = legs[q], legs[(q + 1) % 4]
            if not (torn and left == 1 and q % 2):
                e = b if not (torn and left <= 1) else a + (b - a) * r.uniform(.3, 1.0)
                m.beam(P(x0, y0, a), P(x0, y0, e), .11, .11, band, up=Vector((x0, y0, 0)), bevel=0, omit='+x-x')
            if torn and r.random() < (.75 if left <= 2 else .28 if left <= 4 else .04):
                if r.random() < .6:                                               # bar hangs from one end
                    p = P(x0, y0, a)
                    m.beam(p, p + Vector((r.uniform(-.7, .7), r.uniform(-.7, .7), r.uniform(-1.2, .3))), .06, .06, band, bevel=0)
                continue
            m.beam(P(x0, y0, a), P(x1, y1, a), .07, .07, band, bevel=0, omit='+x-x')
            m.beam(P(x0, y0, a), P(x1, y1, b), .055, .055, band, bevel=0, omit='+x-x')
            m.beam(P(x1, y1, a), P(x0, y0, b), .055, .055, band, bevel=0, omit='+x-x')
        if not (torn and left <= 3):                                              # ladder inside
            for q in (-.17, .17):
                m.beam(P(half - .12, q, a), P(half - .12, q, b), .035, .035, 'steel', bevel=0, omit='+x-x')
            for g in range(3):
                z = a + (b - a) * (g + .5) / 3
                m.beam(P(half - .12, -.17, z), P(half - .12, .17, z), .025, .025, 'steel', bevel=0, omit='+x-x')


def stump(name, seed):
    m, r = M(name, seed, N_W, 0, .02), random.Random(seed)
    m.info = dict(kind='mast', h=22)
    m.box((0, 0, -.15), (X, Y, UP), (2.1, 2.1, .55), 'concrete', bevel=.12, omit='-z')
    m.box((0, 0, .62), (X, Y, UP), (1.05, 1.05, .28), 'concrete', bevel=.10, omit='-z')
    for x in (-.55, .55):                                                         # foot insulators between two steel plates
        for y in (-.55, .55):
            for k, (r0, r1, h) in enumerate(((.17, .13, .10), (.20, .13, .11), (.17, .12, .10))):
                m.tube((x, y, .92 + k * .13), (x, y, .92 + k * .13 + h), r0, r1, 10, 'porcelain')
    for z in (.90, 1.38):
        m.box((0, 0, z), (X, Y, UP), (.95, .95, .035), 'steel', bevel=.015)
    for x in (-1, 1):
        m.box((x * .8, 0, 1.49), (X, Y, UP), (.08, .9, .08), 'steel', bevel=.01)
    lattice(m, r, BASE, 21.8, torn=1, f=bend)
    for z in (7.0, 13.5):                                                         # guy collars and a platform
        c = bend(Vector((0, 0, z)))
        for q in range(4):
            a = q * math.pi / 2
            d, e = Vector((math.cos(a), math.sin(a), 0)), Vector((-math.sin(a), math.cos(a), 0))
            m.beam(c + d * .92 - e * 1.0, c + d * .92 + e * 1.0, .16, .10, 'steel', bevel=.01)
    c = bend(Vector((0, 0, 13.7)))
    m.box(c + Vector((0, 1.25, 0)), (X, Y, UP), (.9, .45, .02), 'sheet', bevel=0)
    for x in (-.88, .88):
        m.beam(c + Vector((x, 1.68, 0)), c + Vector((x, 1.68, .95)), .04, .04, 'steel', bevel=0)
    m.beam(c + Vector((-.88, 1.68, .95)), c + Vector((.88, 1.70, .80)), .04, .04, 'steel', bevel=0)
    # obstruction lamp on its arm, still fed by a Radixite cell: seen at night from far off (the glowing glass is its own small mesh)
    p = c + Vector((.95, -.9, .15))
    m.beam(c + Vector((.8, -.8, 0)), p - UP * .12, .05, .05, 'steel', bevel=0)
    m.tube(p - UP * .14, p - UP * .02, .10, .12, 8, 'steel')
    m.info['lamp'] = [round(v * 100, 1) for v in p + UP * .12]
    for k in range(4):                                                            # torn cables of the antenna
        q = bend(Vector((r.uniform(-.7, .7), r.uniform(-.7, .7), 20 + r.uniform(-1, 1))))
        d = Vector((r.uniform(-.6, .6), r.uniform(.2, 1.4), 0))
        m.wire([q, q + d * .5 - UP * .8, q + d * .8 - UP * 2.4, q + d * .9 - UP * r.uniform(4, 6.5)], .018, 'steel', 3)
    m.hull_box((-1.0, -1.0, -.5), (1.0, 1.0, 14))
    return m


def guys(name, seed):
    """Ropes from the two collars to three anchor blocks. Two are torn and lie in loops."""
    m, r = M(name, seed, N_W, 0, .08), random.Random(seed)
    m.info = dict(kind='mast', anchors=[[round(100 * d * math.cos(math.radians(a)), 1), round(100 * d * math.sin(math.radians(a)), 1)] for d, a in ANCHORS])
    for i, (dist, ang) in enumerate(ANCHORS):
        d = Vector((math.cos(math.radians(ang)), math.sin(math.radians(ang)), 0))
        e = Vector((-d.y, d.x, 0))
        c = d * dist
        m.box(c - UP * .35, (d, e, UP), (1.0, 1.25, 1.15), 'concrete', bevel=.14, omit='-z')
        for s in (-.4, .4):
            m.beam(c - d * .2 + e * s + UP * .7, c - d * .75 + e * s + UP * 1.35, .16, .05, 'steel', up=e, bevel=.01)
            top = bend(Vector((0, 0, 7.0 if s < 0 else 13.5))) + d * 1.0
            foot = c - d * .75 + e * s + UP * 1.35
            if i == 1 and s > 0 or i == 2 and s < 0:                              # torn: a loose end at the mast, loops on the ground
                m.wire([top, top + d * .5 - UP * 2.2, top + d * .7 - UP * (top.z - 1.2), top + d * 1.4 - UP * (top.z - .10), top + d * 3.0 + e * .8 - UP * (top.z - .06)], .022, 'steel', 4)
                pts = [foot, foot - d * .5 - UP * .9]
                for k in range(16):
                    a = k * .75
                    pts.append(c - d * (2.0 + k * .22 + .8 * math.cos(a)) + e * (s + .9 * math.sin(a)) + UP * .06)
                m.wire(pts, .022, 'steel', 4)
                continue
            line = sag(top, foot, .55 + .25 * i, 12)
            m.wire(line, .022, 'steel', 4)
            for k in (4, 8):                                                      # egg insulators that cut the rope for the radio wave
                x = (line[k + 1] - line[k - 1]).normalized()
                for g in (-.12, .0, .12):
                    m.tube(line[k] + x * (g - .05), line[k] + x * (g + .05), .075, .06, 7, 'porcelain')
            q = (line[-2] - foot).normalized()
            m.tube(foot + q * .2, foot + q * .95, .055, seg=6, band='sheet')
        m.hulls.append([c + d * a + e * b + UP * z for a in (-1, 1) for b in (-1.25, 1.25) for z in (-.8, .8)])
    return m


def fallen(name, seed):
    """Eleven metres of the mast as they came down: buckled in the middle, one end in the ground."""
    m, r = M(name, seed, N_W, 0, .12), random.Random(seed)
    m.info = dict(kind='mast')
    R = Matrix.Rotation(math.radians(86), 3, 'X') @ Matrix.Rotation(.35, 3, 'Z')

    def f(p):
        z = p.z - 5.5
        k = math.exp(-z * z)
        q = R @ Vector((p.x * (1 - .35 * k) + 1.08 * smooth(-1, 5.5, z), p.y * (1 - .5 * k), z))
        return q + UP * (.55 + .02 * abs(z) - .35 * smooth(2, 5.5, abs(z)))
    lattice(m, r, 0, 11, torn=1, f=f, start=6)
    for k in range(7):
        a = Vector((r.uniform(-2, 2), r.uniform(-6.5, 6.5), .06))
        m.beam(a, a + Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-.02, .25))), .06, .06, r.choice(('red', 'pale', 'steel')), bevel=0)
    m.wire([Vector((.8 + .8 * math.cos(k * .7) + k * .08, 2 + k * .25, .06)) for k in range(14)], .02, 'steel', 3)
    m.hull_box((-.9, -5.6, -.1), (1.2, 5.6, 1.2))
    return m


def hut(name, seed):
    """Small concrete transmitter house: shuttering marks, felt roof with a slab edge, steel door ajar, broken window, lead-through insulators."""
    m, r = M(name, seed, N_W, .06, .10), random.Random(seed)
    w, d, h = 5.2, 3.8, 2.9
    m.info = dict(kind='hut', w=w, d=d)
    walls = [(Vector((d / 2, -w / 2, 0)), Y, w), (Vector((d / 2, w / 2, 0)), -X, d), (Vector((-d / 2, w / 2, 0)), -Y, w), (Vector((-d / 2, -w / 2, 0)), X, d)]
    ops = [[(1.35, 0, 1.0, 2.05), (3.9, 1.1, 1.3, .85)], [(1.9, 1.4, .8, .6)], [(3.5, 1.4, .8, .6)], []]
    broken = lambda x, y: h - 1.5 * smooth(1.9, .4, math.hypot(x + d / 2, y - w / 2) + .3 * nz((x, y, 0), 1.2))  # noqa: E731
    for i, (O, U, ln) in enumerate(walls):
        top = lambda s, O=O, U=U: broken(*(O + U * s).xy)  # noqa: E731
        hole = lambda s, t, o=ops[i]: 1 if any(abs(s - q[0]) < q[2] / 2 and q[1] < t < q[1] + q[3] for q in o) else 0  # noqa: E731
        su = fill([0, ln] + [q[0] + g * q[2] / 2 for q in ops[i] for g in (-1, 1)], .55)
        sv = fill([-.5, 0, h] + [q[1] for q in ops[i]] + [q[1] + q[3] for q in ops[i]], .55)
        m.panel(O, U, UP, su, sv, 'concrete', .26, 'concrete', 'concrete', top, hole, jit=.08, seed=i, s0=i * 2.1)
        N = U.cross(UP)
        m.beam(O + UP * .12 + N * .05 - U * .05, O + U * (ln + .05) + UP * .12 + N * .05, .5, .12, 'concrete', up=N, bevel=.03, omit='-z')
        for q in ops[i]:
            if q[1] > .5:
                m.beam(O + U * (q[0] - q[2] / 2 - .1) + UP * (q[1] - .05) + N * .04, O + U * (q[0] + q[2] / 2 + .1) + UP * (q[1] - .05) + N * .04, .09, .14, 'concrete', up=N, bevel=.015)
                for g in (-.25, 0, .25):
                    if r.random() < .8:
                        m.beam(O + U * (q[0] + g * q[2]) + UP * q[1] - N * .05, O + U * (q[0] + g * q[2]) + UP * (q[1] + q[3]) - N * .05, .03, .03, 'steel', bevel=0, omit='+x-x')
        c = fill([0, ln], 1.3)
        for a, b in zip(c, c[1:]):                                                # projecting roof slab, gone at the hit corner
            if min(top(a), top(b)) > h - .1:
                m.beam(O + U * a + UP * (h + .06) + N * .10, O + U * b + UP * (h + .06) + N * .10, .20, .36, 'concrete', up=N, bevel=.03)
    m.panel((-d / 2, -w / 2, h + .10), X, Y, fill([0, d], .55), fill([0, w], .55), 'felt', .18, 'concrete', 'concrete', None,
            lambda s, t: 2 if broken(-d / 2 + s, t - w / 2) < h - .12 else 0, jit=.12, warp=lambda s, t: .02 * nz((s, t, 0), 1.3))
    for k in range(6):                                                            # bare reinforcement at the hit corner
        a = k * .26
        p = Vector((-d / 2 + 1.55 * math.sin(a), w / 2 - 1.55 * math.cos(a), h + .02))
        m.wire([p, p + Vector((-.35, .30, .02)), p + Vector((-.6, .45, -.35))], .012, 'steel', 3)
    m.litter([(-d / 2 + r.uniform(-1, .7), w / 2 + r.uniform(-.7, 1), .05) for _ in range(10)], ('stone', 'plaster', 'stone'), 1.2)
    a = Vector((math.sin(.6), math.cos(.6), 0))
    n = a.cross(UP)
    H = Vector((d / 2 + .03, -w / 2 + .87, .06))
    m.box(H + a * .47 + UP * 1.0, (a, UP, n), (.47, 1.0, .025), 'olive', bevel=.01)
    m.plate(H + a * .47 + UP * 1.45 + n * .04, (a, UP, n), .42, .42, 'signs', 'voltage', .01)
    m.plate((d / 2 + .07, -w / 2 + 2.5, 1.75), (Y, UP, X), .95, .60, 'signs', 'sender', .02)
    m.tube((-.8, -1.2, h), (-.8, -1.2, h + 1.3), .07, seg=8, band='sheet')
    m.tube((-.8, -1.2, h + 1.28), (-.8, -1.2, h + 1.5), .15, .02, 8, 'sheet')
    for q in (-.5, 0, .5):                                                        # lead-through insulators to the mast
        insulator(m, (d / 2 + .16, 1.3 + q * .8, 2.45), 1.6)
    m.box((.2, 1.2, .55), (X, Y, UP), (.35, .8, .55), 'olive', bevel=.03)         # switch cabinet, emptied
    for i, (O, U, ln) in enumerate(walls):
        door = [q for q in ops[i] if q[1] < .1]
        for a0, b0 in ([(0, door[0][0] - .5), (door[0][0] + .5, ln)] if door else [(0, ln)]):
            m.hulls.append([O + U * s + UP * z + U.cross(UP) * q for s in (a0, b0) for z in (-.3, h) for q in (.02, -.26)])
    m.hull_box((-d / 2 - .2, -w / 2 - .2, h), (d / 2 + .2, w / 2 + .2, h + .15))
    return m


def lamp(name, seed):
    """The glass of the obstruction lamp; its material glows."""
    m = M(name, seed)
    m.info = dict(kind='lamp')
    m.tube((0, 0, -.13), (0, 0, .08), .11, .10, 9, 'red')
    m.tube((0, 0, .08), (0, 0, .16), .10, .03, 9, 'red')
    return m


PIECES = {'Mast_Stump': (stump, 401), 'Mast_Guys': (guys, 402), 'Mast_Fallen': (fallen, 403), 'Mast_Hut': (hut, 404), 'Mast_Lamp': (lamp, 405)}


def make(key):
    fn, seed = PIECES[key]
    return fn('SM_VEL_' + key, seed)


# ---------------------------------------------------------------- wires between the telegraph poles: made from wires.json (place_gen.py)
def wires(name, seed, line):
    import json
    import os
    V = 'V:/RR_Velbert/village/'
    m = M(name, seed)
    m.info = dict(kind='wires')
    row = next(w for w in json.load(open(max((V + n for n in ('wires.json', 'draft_wires.json')), key=os.path.getmtime))) if w['name'] == line)
    for ln in row['lines']:                                                       # Unreal -> Blender: Y changes sign, metres
        m.wire([Vector((p[0] / 100, -p[1] / 100, p[2] / 100)) for p in ln], .014, 'steel', 3)
    return m


for _n in ('West', 'East', 'North'):
    PIECES['Wires_' + _n] = ((lambda name, seed, line=_n: wires(name, seed, line)), 420)
