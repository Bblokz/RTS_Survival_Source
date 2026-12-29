"""Yard and roadside pieces of the Velbert village (vellib). Front = +X. Table PROPS: key -> (builder, arguments)."""
import math
import random

from mathutils import Matrix, Vector

from houses import blobs, hay_heap, in_blob, insulator
from vellib import M, UP, X, Y, clamp, fill, nz, smooth

N_W = (-1.0, .05)


def new(name, seed, **kw):
    m = M(name, seed, kw.pop('north', N_W), kw.pop('soot', 0), kw.pop('moss', .05))
    m.info = dict(kind='prop')
    return m, random.Random(seed)


def rot(v, yaw):
    return Matrix.Rotation(yaw, 3, 'Z') @ Vector(v)


# ------------------------------------------------------------------ walls and fences: runs along Y, 6 m, ends meet the next piece
def stone_wall(name, seed, ln=6.0, h=1.15, t=.55, band='dry', gap=None, end=False, cope=True):
    m, r = new(name, seed, moss=.14)
    brk = gap or 0

    def top(s):
        z = h + .10 * nz((s, seed, 0), .7) + r_top[int(s / .5) % 40]
        if brk:
            q = abs(s - ln / 2 + .3 * math.sin(s * 5)) / brk
            z *= clamp(.10 + .95 * smooth(.35, 1.0, q), .1, 1)
        if end:
            z *= smooth(ln + .1, ln - 2.6, s) * .9 + .12
        return z
    r_top = [r.uniform(-.05, .05) for _ in range(40)]
    su = fill([0, ln], .5)
    bat = lambda s, z: -.09 * z + .03 * nz((s, z, seed), 1.4)  # noqa: E731
    for sg in (1, -1):                                                            # two faces with batter, stones proud of them
        m.panel((sg * t / 2, -ln / 2 if sg > 0 else ln / 2, 0), Y * sg, UP, su, fill([-.25, 0, h + .3], .42), band, .05, None, band,
                (lambda s: top(s)) if sg > 0 else (lambda s: top(ln - s)), None, warp=(bat if sg > 0 else lambda s, z: bat(ln - s, z)), jit=0, s0=0 if sg > 0 else 3)
    for a, b in zip(su, su[1:]):                                                  # crown
        za, zb = top(a), top(b)
        xa, xb = t / 2 - .09 * za, t / 2 - .09 * zb
        m.face([(xa, a - ln / 2, za), (xb, b - ln / 2, zb), (-xb, b - ln / 2, zb), (-xa, a - ln / 2, za)], band, [(a, 0), (b, 0), (b, .5), (a, .5)], (0, .15, .1))
    s = .15
    while s < ln - .1:
        z, w = top(s), r.uniform(.13, .26)
        if cope and z > h * .75 and r.random() < .86:                             # coping stones on edge
            m.box((r.uniform(-.03, .03), s - ln / 2, z + .07), (X, Y, UP), (t / 2 * r.uniform(.72, .98), w * .8, r.uniform(.07, .12)), 'stone', omit='-z', bevel=.03, add=(0, .15, 0))
        elif z < h * .75:
            m.litter([(sg * r.uniform(.2, 1.0), s - ln / 2 + r.uniform(-.3, .3), .02 if r.random() < .7 else z) for sg in (-1, 1)], ('stone',), 1.1)
        s += w * 1.7
    for _ in range(int(ln * 1.6)):                                                # stones that stand out of the face
        s, sg = r.uniform(.2, ln - .2), r.choice((-1, 1))
        z = r.uniform(.05, .85) * top(s)
        m.box((sg * (t / 2 - .09 * z), s - ln / 2, z), (Y, UP, X), (r.uniform(.12, .22), r.uniform(.07, .12), .055), 'stone', bevel=.025, omit='')
    m.litter([(r.choice((-1, 1)) * r.uniform(.4, .8), r.uniform(-ln / 2, ln / 2), .02) for _ in range(3)], ('stone',), .8)
    hs = [(0, ln)] if not brk else [(0, ln / 2 - brk * .75), (ln / 2 + brk * .75, ln)]
    if end:
        hs = [(0, ln - 1.6)]
    for a, b in hs:
        m.hull_box((-t / 2, a - ln / 2, -.2), (t / 2, b - ln / 2, h))
    m.info.update(cover=h, run=ln)
    return m


def fence(name, seed, ln=6.0, style='rail', state=0):
    """rail: split rails on posts; picket: garden fence with old white paint; wattle: woven panels."""
    m, r = new(name, seed)
    n = {'rail': 3, 'picket': 3, 'wattle': 5}[style]
    ys = [-ln / 2 + ln * i / n for i in range(n + 1)]
    down = {0: (), 1: (1,), 2: (0, 2)}[state] if style != 'wattle' else {0: (), 1: (2,), 2: (1, 3)}[state]
    lean = [Vector((r.uniform(-.09, .09), r.uniform(-.04, .04), 1)).normalized() for _ in ys]
    if state:
        lean[1] = Vector((.45, .1, 1)).normalized()
    H = {'rail': 1.15, 'picket': 1.05, 'wattle': 1.1}[style]
    for i, y in enumerate(ys[:-1] if state == 0 else ys):
        b = Vector((0, y, -.2))
        if style == 'rail':
            m.tube(b, b + lean[i] * (H + .32), .075, .06, 7, 'log', add=(0, .1, 0))
        elif style == 'wattle':
            m.tube(b, b + lean[i] * (H + .35), .045, .03, 6, 'log')
        else:
            m.box(b + lean[i] * (H + .15) / 2, (X, Y, UP), (.05, .05, (H + .15) / 2 + .08), 'white', bevel=.01)
    for i, (a, b) in enumerate(zip(ys, ys[1:])):
        la, lb = lean[i], lean[i + 1]
        if style == 'rail':
            for k, z in enumerate((.42, .82, 1.18)):
                if i in down and k != 0 or r.random() < .06:
                    if r.random() < .6:
                        m.tube((r.uniform(.15, .8), a + .2, .06), (r.uniform(.1, .9), b - .1, .07), .05, .04, 6, 'log')
                    continue
                za, zb = z + r.uniform(-.05, .05), z + r.uniform(-.05, .05)
                if i in down:
                    zb = .05
                m.tube(Vector((.08, a - .12, 0)) + la * za, Vector((.08, b + .12, 0)) + lb * zb, .05, .038, 6, 'log', add=(0, .08, 0))
        elif style == 'picket':
            for z in (.28, .78):
                if i in down:
                    m.beam((.05, a, z), (.35, b, .04), .07, .035, 'white', up=X, bevel=0)
                else:
                    m.beam(Vector((.05, a, 0)) + la * z, Vector((.05, b, 0)) + lb * z, .07, .035, 'white', up=X, bevel=0)
            k = 11
            for q in range(k):
                y = a + (b - a) * (q + .5) / k
                x = r.random()
                if x < (.75 if i in down else .10):
                    if r.random() < .35:
                        ax = m.turn(.08)
                        m.box((r.uniform(.2, .9), y, .03), ax, (.5, .035, .012), 'white', omit='-z')
                    continue
                f = (q + .5) / k
                v = (la * (1 - f) + lb * f + Y * r.uniform(-.05, .05)).normalized()
                c = Vector((.085, y, .02))
                hh = H * r.uniform(.94, 1.02) * (.55 if r.random() < .07 else 1)
                w = .036
                P = [c - Y * w, c + Y * w, c + Y * w + v * (hh - .07), c + v * hh, c - Y * w + v * (hh - .07)]
                st = [(0, .02), (0, .09), (hh - .07, .09), (hh, .055), (hh - .07, .02)]
                m.face([p + X * .012 for p in P], 'white', st)
                m.face([p - X * .012 for p in P][::-1], 'white', st[::-1])
                for g in range(5):
                    j = (g + 1) % 5
                    m.face([P[g] - X * .012, P[j] - X * .012, P[j] + X * .012, P[g] + X * .012], 'white', [(0, 0), (.5, 0), (.5, .024), (0, .024)])
        else:
            for q in range(9):
                z = .10 + q * .115
                if i in down and q > 2 or r.random() < .05:
                    continue
                s = (1 if (q + i) % 2 else -1) * .035
                mid = Vector((-s, (a + b) / 2, 0)) + (la + lb) / 2 * z
                m.tube(Vector((s, a - .05, 0)) + la * z, mid, .022, .02, 5, 'log', False)
                m.tube(mid, Vector((s, b + .05, 0)) + lb * z, .02, .018, 5, 'log', False)
    m.info.update(run=ln)
    m.hull_box((-.12, -ln / 2, -.1), (.16, ln / 2, H))
    return m


def field_gate(name, seed):
    m, r = new(name, seed)
    for y in (-1.75, 1.75):
        m.box((0, y, .75), (X, Y, UP), (.12, .12, .95), 'timber', bevel=.02)
        m.box((0, y, 1.74), (X, Y, UP), (.14, .14, .04), 'timber', bevel=.03)
    a = Vector((math.sin(.55), math.cos(.55), -.05)).normalized()
    H = Vector((.1, -1.62, .18))
    for z in (.05, .30, .55, .80, 1.05):
        m.beam(H + UP * z, H + UP * z + a * (3.1 if z != .55 else 2.0), .10, .03, 'plank', up=a.cross(UP), bevel=.006)
    for q in (.05, 1.55, 3.05):
        m.beam(H + a * q, H + a * q + UP * 1.12, .10, .05, 'plank', up=a.cross(UP), bevel=.006)
    m.beam(H + a * .1 + UP * .08, H + a * 3.0 + UP * 1.0, .09, .03, 'plank', up=a.cross(UP), bevel=.006)
    for z in (.18, .92):
        m.box(H + UP * z + a * .3, (a, UP, a.cross(UP)), (.34, .02, .035), 'steel')
    m.hull_box((-.15, -1.9, -.1), (.15, -1.6, 1.8))
    m.hull_box((-.15, 1.6, -.1), (.15, 1.9, 1.8))
    return m


# ------------------------------------------------------------------ yard
def well(name, seed, broken=False):
    m, r = new(name, seed, moss=.15)
    n, R, t, h = 14, .95, .28, .95
    ang = [2 * math.pi * i / n for i in range(n)]
    hh = [h * (r.uniform(.92, 1.05) if not (broken and i in (1, 2, 3)) else r.uniform(.3, .6)) for i in range(n)]
    p = lambda i, q, z: Vector((math.cos(ang[i % n]) * q, math.sin(ang[i % n]) * q, z))  # noqa: E731
    for i in range(n):
        j, s0, s1 = i + 1, i * R * 6.28 / n, (i + 1) * R * 6.28 / n
        a, b = hh[i], hh[j % n]
        m.face([p(i, R + .05, -.2), p(j, R + .05, -.2), p(j, R, b), p(i, R, a)], 'dry', [(s0, 0), (s1, 0), (s1, b + .2), (s0, a + .2)])
        m.face([p(j, R - t, -.2), p(i, R - t, -.2), p(i, R - t, a), p(j, R - t, b)], 'dry', [(s1, 0), (s0, 0), (s0, a + .2), (s1, b + .2)], (.5, .2, 0))
        m.face([p(i, R, a), p(j, R, b), p(j, R - t, b), p(i, R - t, a)], 'dry', [(s0, 0), (s1, 0), (s1, t), (s0, t)])
        if min(a, b) > .8:
            c, u = (p(i, R - t / 2, a) + p(j, R - t / 2, b)) / 2, (p(j, 1, b) - p(i, 1, a)).normalized()
            m.box(c + UP * .04, (u, UP.cross(u), UP), (.205, .20, .06), 'stone', bevel=.025, omit='-z')
    m.face([p(i, R - t, -.12) for i in range(n)], 'felt', [(math.cos(a) * .4 + 1, math.sin(a) * .2 + .22) for a in ang], (.8, 0, 0))
    for sg in (-1, 1):
        top = 2.25 if not (broken and sg > 0) else 1.3
        m.beam((0, sg * (R + .02), 0), (.04 * sg, sg * (R + .04), top), .14, .14, 'timber', bevel=.015)
        if top > 2:
            m.beam((-.55, sg * (R + .04), 2.05), (.55, sg * (R + .04), 2.05), .10, .10, 'timber', bevel=.01)
    if not broken:
        m.tube((0, -R - .2, 1.55), (0, R + .2, 1.55), .09, seg=8, band='log')
        for q in range(5):
            m.tube((0, -.25 + q * .1, 1.55), (0, -.19 + q * .1, 1.55), .115, seg=8, band='rope')
        m.wire([(.10, .0, 1.5), (.105, .0, 1.0), (.10, .02, .62)], .014, 'rope', 4)
        m.beam((0, R + .2, 1.55), (.3, R + .22, 1.35), .035, .035, 'steel', bevel=0)
        m.tube((.3, R + .2, 1.35), (.3, R + .45, 1.35), .02, seg=6, band='steel')
        g = [(0.7, .4, .35, 1, 1)]
        for sg in (-1, 1):
            U, V = Y * sg, Vector((-sg * .75, 0, .62)).normalized()
            o = Vector((sg * .85, -sg * 1.35, 1.98))
            m.panel(o, U, V, fill([0, 2.7], .7), fill([0, 1.08], .54), 'boards', .03, 'boards', 'timber', None, lambda s, z: 2 if in_blob(g, s, z) else 0, jit=.1)
            m.panel(o, U, V, fill([0, 2.7], .55), fill([0, 1.08], .54), 'roof', .045, None, 'slate', None, lambda s, z: 2 if in_blob(g, s, z, 1.4) or r.random() < .08 else 0, out=.045, jit=.1)
        m.beam((0, -1.35, 2.70), (0, 1.35, 2.70), .16, .04, 'zinc', bevel=.01)
        bucket(m, Vector((.75, -.75, 0)) * 1.5, r)
    else:
        m.litter([(R + r.uniform(.1, .8), r.uniform(-.6, 1.2), .02) for _ in range(8)], ('stone', 'stone', 'timber'))
        m.tube((.5, -1.5, .12), (1.3, .6, .75), .09, seg=8, band='log')
    pts = [p(i, R + .05, z) for i in range(0, n, 2) for z in (-.1, h * .95)]
    m.hulls.append(pts)
    return m


def bucket(m, c, r, tip=False):
    ax = UP if not tip else Vector((1, .3, .1)).normalized()
    c = c + UP * (.14 if tip else 0)
    m.tube(c, c + ax * .30, .12, .15, 9, 'sheet', caps=False)
    m.tube(c + ax * .30, c + ax * .01, .14, .11, 9, 'sheet', caps=False)
    m.tube(c, c + ax * .02, .12, .12, 9, 'sheet')
    m.tube(c + ax * .28, c + ax * .30, .158, .158, 9, 'steel', caps=False)


def privy(name, seed, tipped=False):
    m, r = new(name, seed)
    w, d, zf, zb = 1.15, 1.25, 2.25, 1.95
    for O, U, ln, top, hole in ((Vector((d / 2, -w / 2, 0)), Y, w, None, lambda s, t: 1 if .17 < s < .98 and .08 < t < 1.92 else 0), (Vector((d / 2, w / 2, 0)), -X, d, lambda s: zf + (zb - zf) * s / d, None),
                                (Vector((-d / 2, w / 2, 0)), -Y, w, lambda s: zb, lambda s, t: 2 if t < .35 and s < .5 else 0), (Vector((-d / 2, -w / 2, 0)), X, d, lambda s: zb + (zf - zb) * s / d, None)):
        m.panel(O, U, UP, [0, .17, ln / 2, ln - .17, ln], [.02, .08, .35, 1.1, 1.92, zf], 'boards', .03, 'boards', 'timber', top, hole, s0=r.uniform(0, 9), jit=.08)
    for x in (-1, 1):
        for y in (-1, 1):
            m.beam((x * (d / 2 - .01), y * (w / 2 - .01), 0), (x * (d / 2 - .01), y * (w / 2 - .01), (zf if x > 0 else zb) + .02), .09, .09, 'timber', bevel=.01)
    a = Vector((math.cos(1.0), -math.sin(1.0) * -1, -.03)).normalized()
    a = Vector((math.sin(.95), math.cos(.95), -.04)).normalized()
    H = Vector((d / 2 + .03, -w / 2 + .17, .10))
    k = 4
    for i in range(k):
        m.box(H + a * .8 * (i + .5) / k + UP * .9, (a, UP, a.cross(UP)), (.095, .90 - (.12 if i == 2 else 0), .014), 'plank', bevel=.003)
    for z in (.3, 1.5):
        m.beam(H + UP * z - a.cross(UP) * .03, H + a * .78 + UP * z - a.cross(UP) * .03, .11, .03, 'plank', up=a.cross(UP), bevel=.006)
        m.box(H + UP * z + a * .2 + a.cross(UP) * .02, (a, UP, a.cross(UP)), (.22, .022, .006), 'steel')
    S = math.hypot(d + .5, zf - zb)
    V = Vector((-(d + .4), 0, -(zf - zb) * 1.3)).normalized() * -1
    o = Vector((-d / 2 - .2, w / 2 + .18, zb - .02))
    m.panel(o, -Y, V, fill([0, w + .36], .5), fill([0, S], .5), 'boards', .03, 'boards', 'timber', out=.03)
    m.panel(o, -Y, V, fill([0, w + .36], .4), fill([0, S], .4), 'felt', .012, None, 'felt', None, lambda s, t: 2 if in_blob([(1.2, 1.3, .3, 1, 2)], s, t) else 0, out=.05, jit=.1)
    m.beam((-d / 2 + .25, -w / 2, .45), (-d / 2 + .25, w / 2, .45), .5, .04, 'plank', bevel=0)
    m.hull_box((-d / 2, -w / 2, 0), (d / 2, w / 2, zf))
    if tipped:
        q = Matrix.Rotation(-1.22, 3, 'X')
        m.post.append(lambda p: q @ (p - Vector((0, w / 2, 0))) + Vector((0, w / 2, 0)))
    else:
        q = Matrix.Rotation(.07, 3, 'X') @ Matrix.Rotation(-.05, 3, 'Y')
        m.post.append(lambda p: q @ p)
    return m


def wheel(m, c, ax, R, spokes=10, w=.05, broken=0, r=None, band='timber'):
    """Spoked wheel; ax = axle direction."""
    c, ax = Vector(c), Vector(ax).normalized()
    u = (UP if abs(ax.z) < .9 else X).cross(ax).normalized()
    v = ax.cross(u)
    n = 16
    for i in range(n):
        if broken and i in range(2, 2 + broken):
            continue
        a, b = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        A, B = u * math.cos(a) + v * math.sin(a), u * math.cos(b) + v * math.sin(b)
        s0, s1 = i * R * .39, (i + 1) * R * .39
        for r0, r1, bd in ((R - .012, R, 'steel'), (R - .075, R - .012, band)):
            P = [c + A * r1 - ax * w / 2, c + B * r1 - ax * w / 2, c + B * r1 + ax * w / 2, c + A * r1 + ax * w / 2]
            if bd == 'steel':
                m.face(P[::-1], bd, [(s0, 0), (s1, 0), (s1, w), (s0, w)])
            for sg in (-1, 1):
                Q = [c + A * r0 + ax * sg * w / 2, c + B * r0 + ax * sg * w / 2, c + B * r1 + ax * sg * w / 2, c + A * r1 + ax * sg * w / 2]
                m.face(Q if sg < 0 else Q[::-1], bd, [(s0, 0), (s1, 0), (s1, .07), (s0, .07)])
        P = [c + A * (R - .075) - ax * w / 2, c + B * (R - .075) - ax * w / 2, c + B * (R - .075) + ax * w / 2, c + A * (R - .075) + ax * w / 2]
        m.face(P, band, [(s0, 0), (s1, 0), (s1, w), (s0, w)])
    for i in range(spokes):
        a = 2 * math.pi * (i + .5) / spokes
        if broken and i / spokes * n < broken + 2 and i > 0:
            continue
        d = u * math.cos(a) + v * math.sin(a)
        m.beam(c + d * .07, c + d * (R - .06), .035, .028, band, up=ax, bevel=0, omit='+x-x')
    m.tube(c - ax * w * 1.6, c + ax * w * 1.6, .085, .07, 8, band)
    m.tube(c + ax * w * 1.2, c + ax * w * 1.7, .075, .06, 8, 'steel')


def handcart(name, seed, broken=False):
    """Bollerwagen with two big wheels; the shafts lie on the ground."""
    m, r = new(name, seed)
    R = .48
    til = lambda p: p  # noqa: E731
    for y in (-.52, .52):
        if broken and y > 0:
            wheel(m, (.35, .95, .06), (.12, .1, 1), R, 10, .05, 3)
        else:
            wheel(m, (0, y, R), Y, R)
    ax0 = R if not broken else R * .5
    m.beam((0, -.6, R), (0, .5, ax0 if broken else R), .07, .07, 'timber', bevel=.01)
    a = -.17
    roll = 0 if not broken else -.30
    f = Vector((math.cos(a), 0, math.sin(a)))
    side = Vector((0, math.cos(roll), math.sin(roll)))
    up = f.cross(side)
    c = Vector((0, 0, R + .07 if not broken else R * .85))
    for y in (-.36, .36):
        m.beam(c + side * y - f * .85, c + side * y + f * 1.9, .06, .07, 'timber', up=up, bevel=.008)
    m.beam(c + f * 1.85 - side * .42, c + f * 1.85 + side * .42, .05, .05, 'log', up=up, bevel=.01)
    for k in range(5):
        m.box(c + side * (-.32 + k * .16) + up * .05, (f, side, up), (.82, .074, .012), 'plank', omit='')
    for sg in (-1, 1):
        for k in range(2):
            if broken and sg > 0 and k:
                continue
            m.box(c + side * sg * .43 + up * (.17 + k * .19) + side * sg * k * .05, (f, up, f.cross(up)), (.84, .085, .012), 'plank')
        for q in (-.6, .6):
            m.beam(c + side * sg * .42 + f * q, c + side * sg * .52 + f * q + up * .48, .05, .035, 'timber', up=side, bevel=0)
    for q in (-.83, .83):
        if not (broken and q > 0):
            m.box(c + f * q + up * .22, (side, up, side.cross(up)), (.42, .16, .012), 'plank')
    if not broken:
        for k in range(3):
            m.box(c + f * (-.4 + k * .3) + side * .1 * (k - 1) + up * .16, m.turn(.2), (.24, .15, .10), 'hay' if k else 'plank', bevel=.02)
    m.hull_box((-.85, -.55, 0), (.85, .55, 1.05))
    return m


def hay_rack(name, seed, state=0):
    """Heinze: poles in a tripod with cross bars, grey hay of many years on it; state 1 = nearly bare and leaning."""
    m, r = new(name, seed)
    top = Vector((0, 0, 2.15))
    legs = [Vector((1.05 * math.cos(a), 1.05 * math.sin(a), 0)) for a in (.3, 2.4, 4.5)]
    if state:
        top = Vector((.5, .3, 1.75))
        legs[0] = Vector((1.7, .4, 0))
    for l in legs:
        d = (top - l).normalized()
        m.tube(l - d * .1, top + d * .35, .045, .035, 6, 'log')
    for z in (.55, 1.05, 1.5):
        q = [l + (top - l) * z / top.z for l in legs]
        for i in range(3):
            if state and (i + int(z * 2)) % 3 == 0:
                continue
            a, b = q[i], q[(i + 1) % 3]
            d = (b - a).normalized()
            m.tube(a - d * .25, b + d * .25, .028, .022, 5, 'log')
    if not state:
        hay_heap(m, 0, 0, 1.15, 2.05, seed, z0=.35, rings=6, seg=11)
        for k in range(16):                                                       # loose tufts hang down
            a = k * .39
            p = Vector((math.cos(a) * 1.08, math.sin(a) * 1.08, .55 + r.uniform(-.1, .2)))
            m.beam(p, p + Vector((math.cos(a) * .15, math.sin(a) * .15, -.35)), .22, .03, 'hay', up=Vector((math.cos(a), math.sin(a), .2)), bevel=0)
    else:
        hay_heap(m, .3, .1, 1.0, .35, seed, rings=3, seg=10)
        hay_heap(m, .25, .1, .5, .5, seed + 1, z0=.95, rings=3, seg=8)
    m.hulls.append([Vector((math.cos(k * 1.05) * (.9 if not z else .3), math.sin(k * 1.05) * (.9 if not z else .3), z)) for k in range(6) for z in (0, 1.9)])
    return m


def tree(name, seed, H=4.2, kind='dead'):
    """Old apple tree of the orchard: thick short trunk, twisted bare crown; 'stump' = shot off, 'fallen' = torn out."""
    m, r = new(name, seed, moss=.12)

    def limb(p, d, ln, rad, depth):
        n = 3 if depth < 2 else 2
        for i in range(n):
            q = p + d * ln / n
            r1 = rad * .90
            m.tube(p, q, rad, r1, 7 if depth == 0 else 5 if depth < 2 else 4 if depth == 2 else 3, 'log', caps=(kind == 'stump' and i == n - 1), add=(.05, .12 if depth < 2 else 0, 0))
            p, rad = q, r1
            d = (d + Vector((r.uniform(-.35, .35), r.uniform(-.35, .35), r.uniform(-.12, .22)))).normalized()
        if depth >= (4 if kind != 'stump' else 1) or rad < .012:
            return
        for k in range(r.choice((2, 3, 3)) if depth < 3 else 2):
            a = r.uniform(0, 6.28)
            side = Vector((math.cos(a), math.sin(a), r.uniform(-.15, .55)))
            limb(p, (d * .55 + side * .8).normalized(), ln * r.uniform(.66, .92), rad * r.uniform(.66, .84), depth + 1)
    lean = Vector((r.uniform(-.2, .2), r.uniform(-.2, .2), 1)).normalized()
    limb(Vector((0, 0, -.1)), lean, H * .33, H * .055, 0)
    for k in range(5):
        a = k * 1.256 + .3
        d = Vector((math.cos(a), math.sin(a), 0))
        m.tube(d * .04 + UP * .22, d * .42 - UP * .06, .10, .03, 5, 'log', caps=False, add=(0, .2, .2))
    if kind == 'stump':
        for k in range(6):
            a = r.uniform(0, 6.28)
            p = lean * H * .33 + Vector((math.cos(a), math.sin(a), 0)) * H * .025
            m.tube(p - UP * .1, p + UP * r.uniform(.15, .45) + Vector((math.cos(a), math.sin(a), 0)) * .05, .035, 0, 4, 'log', caps=False)
        m.tube((.9, -.2, .16), (2.6, 1.0, .20), .15, .11, 7, 'log')
        for q in ((2.0, .55, 1.5, .1, .4), (2.4, .9, 3.4, .9, .5), (2.5, .95, 2.9, 1.9, .3)):
            m.tube((q[0], q[1], .2), (q[2] + 1, q[3], q[4]), .05, .015, 5, 'log')
    if kind == 'fallen':
        q = Matrix.Rotation(1.42, 3, 'Y')
        m.post.append(lambda p: q @ p + UP * .28)
        for k in range(9):
            a = k * .7
            d = Vector((math.cos(a), math.sin(a), -.1))
            e = d * r.uniform(.35, .6) + UP * r.uniform(-.25, .1)
            m.tube(d * .1, e, .07, .04, 5, 'log', caps=False, add=(0, 0, .6))
            m.tube(e, e + Vector((r.uniform(-.3, .3), r.uniform(-.3, .3), -.3)), .04, .01, 4, 'log', caps=False, add=(0, 0, .6))
        m.hulls = []
        m.hulls.append([Vector((x, y, z)) for x in (-.2, .2) for y in (-.2, .2) for z in (0, H * .45)])
    else:
        m.hull_box((-.22, -.22, 0), (.22, .22, H * .4))
    return m


# ------------------------------------------------------------------ roadside
def milestone(name, seed):
    """Prussian milestone in sandstone."""
    m, r = new(name, seed, moss=.12)
    m.box((0, 0, .10), (X, Y, UP), (.34, .40, .22), 'concrete', bevel=.04, omit='-z')
    n = 9
    prof = [(.24 * math.cos(math.pi * i / (n - 1)), .16 * math.sin(math.pi * i / (n - 1))) for i in range(n)]
    ring = [(-.24, 0)] + [(-x, z) for x, z in prof][1:-1] + [(.24, 0)]
    f, b = .15, -.15
    outline = [(-.24, .30), (.24, .30), (.24, 1.05)] + [(x, 1.05 + z) for x, z in prof[1:-1]] + [(-.24, 1.05)]
    m.face([(f, y, z) for y, z in outline], 'concrete', [(y + .3, clamp(z - .3, 0, .68)) for y, z in outline])
    m.face([(b, y, z) for y, z in outline][::-1], 'concrete', [(y + .3, clamp(z - .3, 0, .68)) for y, z in outline][::-1])
    s = 0
    for i in range(len(outline)):
        (y0, z0), (y1, z1) = outline[i], outline[(i + 1) % len(outline)]
        l = math.hypot(y1 - y0, z1 - z0)
        m.face([(b, y0, z0), (b, y1, z1), (f, y1, z1), (f, y0, z0)], 'concrete', [(s, 0), (s + l, 0), (s + l, .3), (s, .3)])          # looks outwards: the outline runs counter-clockwise seen from the front
        s += l
    m.plate((f + .012, 0, .74), (Y, UP, X), .42, .56, 'signs', 'mile', .02)
    q = Matrix.Rotation(.07, 3, 'X') @ Matrix.Rotation(-.05, 3, 'Y')
    m.post.append(lambda p: q @ p)
    m.hull_box((-.2, -.28, 0), (.2, .28, 1.2))
    return m


def cross(name, seed):
    """Wayside cross: sandstone steps and shaft with an inscription, a timber cross under a little slate roof."""
    m, r = new(name, seed, moss=.14)
    for w, z, h in ((.95, .08, .14), (.68, .28, .12)):
        m.box((0, 0, z), (X, Y, UP), (w, w, h), 'stone', bevel=.04, omit='-z')
    m.box((0, 0, .85), (X, Y, UP), (.30, .36, .50), 'concrete', bevel=.05, omit='-z')
    m.box((0, 0, 1.40), (X, Y, UP), (.38, .44, .08), 'stone', bevel=.03)
    m.plate((.315, 0, .85), (Y, UP, X), .54, .66, 'signs', 'cross', .02)
    m.beam((0, 0, 1.4), (0, 0, 4.0), .20, .18, 'timber', bevel=.025)
    m.beam((0, -.82, 3.1), (0, .82, 3.08), .18, .19, 'timber', bevel=.025)
    for sg in (-1, 1):
        V = Vector((0, -sg * .8, .6)).normalized()
        U = X if sg < 0 else -X
        U = -U if U.cross(V).z < 0 else U
        o = Vector((-.32 * (1 if U.x > 0 else -1), sg * .72, 3.62))
        m.panel(o, U, V, [0, .32, .64], [0, .5, .95], 'boards', .03, 'boards', 'white', out=0)
        m.panel(o, U, V, [0, .32, .64], [0, .3, .62, .95], 'roof', .04, None, 'slate', None, lambda s, t: 2 if sg > 0 and t < .3 and s < .3 else 0, out=.045, jit=.06)
    m.beam((-.36, 0, 4.24), (.36, 0, 4.24), .14, .03, 'zinc', bevel=.01)
    m.tube((.30, .24, 1.5), (.30, .24, 1.66), .05, .06, 7, 'glaze')                # a jar for flowers, long empty
    q = Matrix.Rotation(.035, 3, 'X')
    m.post.append(lambda p: q @ p)
    m.hull_box((-.65, -.65, 0), (.65, .65, .4))
    m.hull_box((-.35, -.4, .3), (.35, .4, 1.5))
    m.hull_box((-.12, -.12, 1.4), (.12, .12, 4))
    return m


def signpost(name, seed, arms, h=3.1, bent=False):
    """Yellow road signs on a pole with old red and white rings. arms = (cell, yaw of the arrow in the piece's frame, height)."""
    m, r = new(name, seed)
    z, k = -.1, 0
    while z < h:
        m.tube((0, 0, z), (0, 0, min(h, z + .42)), .055, seg=8, band='red' if k % 2 else 'pale', caps=False)
        z, k = z + .42, k + 1
    m.tube((0, 0, h), (0, 0, h + .10), .06, .02, 8, 'steel')
    m.box((0, 0, .04), (X, Y, UP), (.17, .17, .09), 'concrete', bevel=.03, omit='-z')
    for i, (cell, yaw, zz) in enumerate(arms):
        n = rot(X, yaw)
        u = UP.cross(n)
        tilt = r.uniform(-.05, .05) + (.22 if bent and i == len(arms) - 1 else 0)
        v = (UP * math.cos(tilt) + u * math.sin(tilt)).normalized()
        u = v.cross(n)
        c = n * .075 + UP * zz + u * .62
        m.plate(c, (u, v, n), 1.62, .60 if cell != 'street' else .3, 'signs', cell, .022, 'back', bend=.05 if bent else .0)
        for q in (-.2, .2):
            m.box(n * .045 + UP * (zz + q * .8), (u, v, n), (.10, .025, .035), 'steel')
    q = Matrix.Rotation(.06 if not bent else .16, 3, 'X') @ Matrix.Rotation(.03, 3, 'Y')
    m.post.append(lambda p: q @ p)
    m.hull_box((-.08, -.08, 0), (.08, .08, h))
    return m


def bus_stop(name, seed):
    """Shelter of the stop: timber and slate, bench, timetable, the round sign on its own pole."""
    m, r = new(name, seed)
    w, d, zf, zb = 4.0, 1.7, 2.55, 2.15
    m.box((0, 0, .04), (X, Y, UP), (d / 2 + .15, w / 2 + .15, .09), 'concrete', bevel=.03, omit='-z')
    for y in (-w / 2, 0, w / 2):
        m.beam((-d / 2, y, .1), (-d / 2, y, zb), .12, .12, 'timber', bevel=.012)
        if y:
            m.beam((d / 2, y, .1), (d / 2, y, zf), .12, .12, 'timber', bevel=.012)
        m.beam((-d / 2 - .2, y, zb + .05), (d / 2 + .3, y, zf + .10), .10, .12, 'timber', bevel=.01)
    m.beam((d / 2, -w / 2, zf - .02), (d / 2, w / 2, zf - .02), .12, .14, 'timber', bevel=.012)
    gone = [(2.9, 1.4, .45, .9, 1)]
    m.panel((-d / 2, w / 2, 0), -Y, UP, fill([0, w], .8), fill([.1, zb], .7), 'boards', .03, 'boards', 'timber', None, lambda s, t: 2 if in_blob(gone, s, t) else 0, jit=.15)
    for O, U in ((Vector((-d / 2, -w / 2, 0)), X), (Vector((d / 2, w / 2, 0)), -X)):
        f = (lambda s: zb + (zf - zb) * s / d) if U.x > 0 else (lambda s: zf + (zb - zf) * s / d)
        m.panel(O, U, UP, fill([0, d], .6), fill([.1, zf], .7), 'green', .03, 'boards', 'timber', f, lambda s, t: 1 if .35 < s < d - .35 and 1.0 < t < 1.8 else 0)
    V = Vector((d + .6, 0, (zf - zb) * (d + .6) / d))
    S = V.length
    V = V / S
    o = Vector((-d / 2 - .25, w / 2 + .25, zb + .08))
    lost = blobs(r, 4, .3, w, .1, S, .2, .4)
    m.panel(o, -Y, V, fill([0, w + .5], .7), fill([0, S], .6), 'boards', .03, 'boards', 'timber', None, lambda s, t: 2 if in_blob(lost[:1], s, t) else 0, out=.03)
    m.panel(o, -Y, V, fill([0, w + .5], .5), fill([0, S], .5), 'roof', .045, None, 'slate', None, lambda s, t: 2 if in_blob(lost, s, t, 1.3) else 0, out=.08, jit=.12)
    for x in (-.55, -.33):
        m.beam((x, -1.5, .5), (x, 1.5 if x < -.5 else .4, .5), .16, .035, 'plank', bevel=.006)
    for y in (-1.3, 0, 1.3):
        m.beam((-.45, y, .1), (-.45, y, .48), .36, .06, 'timber', up=X, bevel=0)
    m.plate((-d / 2 + .06, -.7, 1.55), (Y, UP, X), .62, .62, 'signs', 'timetable', .02)
    p = Vector((d / 2 + .5, -w / 2 - .5, 0))
    m.tube(p - UP * .1, p + UP * 2.9, .04, seg=7, band='pale')
    m.plate(p + UP * 2.55 + Y * -.0 + X * .06, (Y, UP, X), .62, .62, 'signs', 'stop', .02, 'stop')
    m.litter([(r.uniform(-.4, 1.8), r.uniform(-2.2, 2.2), .08) for _ in range(6)], ('slate', 'timber'))
    m.hull_box((-d / 2 - .06, -w / 2, 0), (-d / 2 + .06, w / 2, zb))
    for y in (-w / 2, w / 2):
        m.hull_box((-d / 2, y - .06, 0), (d / 2, y + .06, zb))
    m.hulls.append([Vector((x, y, z + q)) for x, z in ((-d / 2 - .2, zb), (d / 2 + .3, zf)) for y in (-w / 2 - .2, w / 2 + .2) for q in (.05, .2)])
    return m


def pole_attach():
    """Where the wires sit on a telegraph pole, in metres; the pole's cross arm runs along Y, the line along X."""
    return [(0, y, 7.02 - .55 * k) for k in range(2) for y in (-.72, -.34, .34, .72)]


def pole(name, seed, state='up', H=7.6):
    """Telegraph pole: tarred trunk, two cross arms with bell insulators, climbing irons, stay wire."""
    m, r = new(name, seed)
    h = H if state != 'broken' else 3.4
    m.tube((0, 0, -.4), (0, 0, h * .5), .15, .13, 9, 'log', caps=False, add=(.25, 0, 0))
    m.tube((0, 0, h * .5), (0, 0, h), .13, .105, 9, 'log', add=(.15, 0, 0))

    def head(o, R):
        for k in range(2):
            z = 6.85 - .55 * k
            m.beam(o + R @ Vector((.13, -.95, z - 6.85)), o + R @ Vector((.13, .95, z - 6.85)), .10, .10, 'timber', up=R @ UP, bevel=.01)
            for sg in (-1, 1):
                m.beam(o + R @ Vector((.13, sg * .55, z - 6.85)), o + R @ Vector((.10, 0, z - 7.35)), .035, .012, 'steel', bevel=0)
            for y in (-.72, -.34, .34, .72):
                if state == 'broken' and r.random() < .5 or state == 'up' and r.random() < .08:
                    continue
                i0 = len(m.V)
                insulator(m, Vector((0, 0, 0)), 1.15, 'porcelain' if r.random() < .75 else 'glaze')
                q = o + R @ Vector((.13, y, z - 6.85 + .13))
                for g in range(i0, len(m.V)):
                    m.V[g] = q + R @ m.V[g]
    if state == 'up':
        head(Vector((0, 0, 6.85)), Matrix.Identity(3))
        m.box((0, 0, H + .02), (X, Y, UP), (.14, .14, .02), 'zinc', bevel=.01)
    else:
        for k in range(6):                                                        # splinters and the fallen head
            a = k * 1.05
            d = Vector((math.cos(a), math.sin(a), 0))
            m.tube(d * .07 + UP * (h - .1), d * .09 + UP * (h + r.uniform(.15, .6)), .035, 0, 4, 'log', caps=False)
        a, b = Vector((.25, .25, h - .15)), Vector((3.7, 1.6, .16))
        m.tube(a, b, .12, .105, 8, 'log')
        dr = (b - a).normalized()
        y = UP.cross(dr).normalized()
        R = Matrix((dr.cross(y) * -1, y, dr)).transposed()
        head(b - dr * .75, R)
        for s in (-1, 1):
            pts = [b + Vector((math.sin(t * .9) * .5 + t * .35 * s, t * .7 * s + .3 * math.cos(t), .03 if t else .2)) for t in range(6)]
            m.wire(pts, .010, 'steel', 3)
    for k in range(6):
        if k * .4 + .6 < h:
            m.beam((0, -.02, 2.2 + k * .42 if h > 5 else .8 + k * .4), ((-1) ** k * .30, 0, 2.2 + k * .42 if h > 5 else .8 + k * .4), .02, .02, 'steel', bevel=0)
    q = Matrix.Rotation(.045 if state == 'up' else .02, 3, 'X') if seed % 2 else Matrix.Identity(3)
    if seed % 2:
        m.post.append(lambda p: q @ p)
    m.hull_box((-.15, -.15, 0), (.15, .15, min(h, 7.4)))
    return m


def debris(name, seed, kind):
    """Flying piece for hits and collapses (Niagara mesh particle): few triangles, centred on its pivot."""
    m, r = new(name, seed)
    m.info = dict(kind='debris')
    if kind == 'slate':
        for k in range(2):
            m.box((r.uniform(-.08, .08), r.uniform(-.08, .08), k * .04), m.turn(.3), (.19, .15, .013), 'slate')
    elif kind == 'beam':
        m.box((0, 0, 0), (X, Y, UP), (.62, .07, .07), 'timber', bevel=.015)
        m.box((.5, .05, .03), m.turn(.2), (.3, .02, .03), 'timber')
    elif kind == 'board':
        m.box((0, 0, 0), (X, Y, UP), (.5, .10, .013), 'plank')
    elif kind == 'brick':
        m.box((0, 0, 0), (X, Y, UP), (.13, .065, .04), 'brick', bevel=.01)
        m.box((.12, .08, .03), m.turn(.5), (.09, .06, .04), 'brick', bevel=.01)
    elif kind == 'stone':
        m.box((0, 0, 0), m.turn(.3), (.17, .13, .10), 'stone', bevel=.035)
    else:
        m.box((0, 0, 0), m.turn(.2), (.24, .16, .04), 'plaster', end='timber')
    return m


def sag(a, b, drop, n=10):
    return [Vector(a) + (Vector(b) - Vector(a)) * i / n - UP * drop * 4 * (i / n) * (1 - i / n) for i in range(n + 1)]


PROPS = {
    'DryWall_A': (stone_wall, dict(seed=201)), 'DryWall_B': (stone_wall, dict(seed=202)), 'DryWall_Gap': (stone_wall, dict(seed=203, gap=1.6)), 'DryWall_End': (stone_wall, dict(seed=204, end=True)),
    'StoneWall_A': (stone_wall, dict(seed=211, h=1.5, t=.45, band='stone')), 'StoneWall_Gap': (stone_wall, dict(seed=212, h=1.5, t=.45, band='stone', gap=1.4)),
    'FenceRail_A': (fence, dict(seed=221)), 'FenceRail_B': (fence, dict(seed=222, state=1)), 'FencePicket_A': (fence, dict(seed=223, style='picket')), 'FencePicket_B': (fence, dict(seed=224, style='picket', state=1)),
    'FenceWattle_A': (fence, dict(seed=225, style='wattle')), 'FenceWattle_B': (fence, dict(seed=226, style='wattle', state=1)), 'FieldGate': (field_gate, dict(seed=227)),
    'Well_A': (well, dict(seed=231)), 'Well_B': (well, dict(seed=232, broken=True)), 'Privy_A': (privy, dict(seed=241)), 'Privy_B': (privy, dict(seed=242, tipped=True)),
    'Handcart_A': (handcart, dict(seed=251)), 'Handcart_B': (handcart, dict(seed=252, broken=True)), 'HayRack_A': (hay_rack, dict(seed=261)), 'HayRack_B': (hay_rack, dict(seed=262, state=1)),
    'Apple_A': (tree, dict(seed=271)), 'Apple_B': (tree, dict(seed=274, H=4.8)), 'Apple_Stump': (tree, dict(seed=273, kind='stump')), 'Apple_Fallen': (tree, dict(seed=276, kind='fallen')),
    'Milestone': (milestone, dict(seed=281)), 'WaysideCross': (cross, dict(seed=282)),
    'Signpost_Cross': (signpost, dict(seed=283, arms=(('velbert', .25, 2.75), ('langenberg', -.35, 2.05)))), 'Signpost_Kupferdreh': (signpost, dict(seed=284, arms=(('kupferdreh', .1, 2.6),), h=2.9)),
    'Signpost_Bent': (signpost, dict(seed=285, arms=(('langenberg', .2, 2.6), ('street', .1, 2.0)), h=2.95, bent=True)),
    **{'Debris_%d' % i: (debris, dict(seed=310 + i, kind=k)) for i, k in enumerate(('slate', 'beam', 'plaster', 'board', 'brick', 'stone'))},
    'BusStop': (bus_stop, dict(seed=291)), 'Pole_A': (pole, dict(seed=301)), 'Pole_B': (pole, dict(seed=302)), 'Pole_Broken': (pole, dict(seed=303, state='broken')),
}


def make(key):
    fn, kw = PROPS[key]
    return fn('SM_VEL_' + key, **dict(kw))
