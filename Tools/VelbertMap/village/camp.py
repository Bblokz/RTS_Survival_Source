"""Pieces of the resistance camp at the start (vellib, Camp texture set). Front = +X. Table PIECES: key -> (builder, arguments). All are crushed by tanks."""
import math
import random

from mathutils import Matrix, Vector

import vel_atlas as AT
from places import mound
from props import new
from vellib import UP, X, Y, clamp, nz

TAU = 2 * math.pi


def cloth(m, P, lu, lv, band, du=.42, rows=3, back=.022, add=(0, 0, 0), gone=None, off=0.0):
    """Hanging or stretched cloth: P(u, v) for u, v in 0..1; outside = U x V. Two sides, the inner one dark. The texture runs at its true size."""
    step = AT.span(band) / rows
    nu, nv = max(1, round(lu / du)), max(1, round(lv / step))
    G = [[Vector(P(i / nu, j / nv)) for j in range(nv + 1)] for i in range(nu + 1)]
    for i in range(nu):
        for j in range(nv):
            if gone and gone((i + .5) / nu, (j + .5) / nv):
                continue
            q = [G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1]]
            n = (q[2] - q[0]).cross(q[3] - q[1])
            if n.length < 1e-6:
                continue
            n.normalize()
            s0, s1 = off + lu * i / nu, off + lu * (i + 1) / nu
            t0 = (j % rows) * step
            st = [(s0, t0), (s1, t0), (s1, t0 + step), (s0, t0 + step)]
            m.face(q, band, st, add)
            m.face([p - n * back for p in q][::-1], band, st[::-1], (clamp(add[0] + .30), add[1], add[2]))


def peg(m, a, ground):
    """Guy rope from a to a wooden peg."""
    a, g = Vector(a), Vector(ground)
    d = (g - a).normalized()
    m.wire([a, (a + g) / 2 - UP * .05, g + UP * .06], .012, 'rope')
    m.beam(g - UP * .12 - Vector((d.x, d.y, 0)) * .02, g + UP * .20 + Vector((d.x, d.y, 0)) * .08, .05, .05, 'plank', bevel=.008)


def sack(m, c, yaw, ln=.62, w=.34, h=.20, band='sack', tilt=0.0, seg=7):
    """Filled sack: a soft pillow with tied ends."""
    q = Matrix.Rotation(yaw, 3, 'Z') @ Matrix.Rotation(tilt, 3, 'Y')
    c, r0 = Vector(c), m.rng.uniform(0, 4)
    rings = [(-.5, .30, .35), (-.40, .80, .80), (0, 1, 1), (.40, .82, .78), (.5, .28, .35)]
    R = []
    for t, a, b in rings:
        R.append([c + q @ Vector((t * ln, math.cos(k * TAU / seg) * w / 2 * a, h / 2 + math.sin(k * TAU / seg) * h / 2 * b)) for k in range(seg)])
    for i in range(len(R) - 1):
        for k in range(seg):
            j = (k + 1) % seg
            m.face([R[i][k], R[i + 1][k], R[i + 1][j], R[i][j]][::-1], band, [(r0 + rings[i][0] * ln, k * .11), (r0 + rings[i + 1][0] * ln, k * .11), (r0 + rings[i + 1][0] * ln, k * .11 + .11), (r0 + rings[i][0] * ln, k * .11 + .11)][::-1])
    for i, sg in ((0, 1), (-1, -1)):
        f = R[i][::sg]
        m.face(f, band, [(r0 + .08 * math.cos(k * TAU / seg), .12 + .08 * math.sin(k * TAU / seg)) for k in range(seg)][::sg])


def crate(m, c, yaw, h=(.42, .28, .20), band='plank', lid=None, tilt=0.0):
    """Board box with battens, painted or bare, all of it wood (set Wood, no metal); lid: None = shut, else metres that the lid has slid off (straw shows)."""
    q = Matrix.Rotation(yaw, 3, 'Z') @ Matrix.Rotation(tilt, 3, 'X')
    a, b, u = q @ X, q @ Y, q @ UP
    c = Vector(c) + u * h[2]
    m.box(c, (a, b, u), h, band, bevel=.008, omit='-z')
    for sg in (-1, 1):
        for x in (-.62, .62):
            m.box(c + a * h[0] * x + b * sg * (h[1] + .012), (a, b, u), (.035, .014, h[2]), 'woodpale' if band != 'woodpale' else 'bare')
        m.wire([c + a * sg * (h[0] + .01) - b * .10, c + a * sg * (h[0] + .06) - UP * .05, c + a * sg * (h[0] + .01) + b * .10], .012, 'rope')
    if lid is None:
        for x in (-.62, .62):
            m.box(c + a * h[0] * x + u * (h[2] + .012), (a, b, u), (.035, h[1], .013), 'woodpale' if band != 'woodpale' else 'bare')
    else:
        m.box(c + u * (h[2] + .004), (a, b, u), (h[0] - .03, h[1] - .03, .01), 'hay')
        m.box(c + b * lid + u * (h[2] + .03 - lid * .15), (a, (b - u * .35).normalized(), a.cross((b - u * .35).normalized())), (h[0], h[1], .014), band)


def can(m, c, yaw, band='can', tilt=0.0):
    """Jerrycan: pressed cross on the sides, three handles, cap."""
    q = Matrix.Rotation(yaw, 3, 'Z') @ Matrix.Rotation(tilt, 3, 'Y')
    a, b, u = q @ X, q @ Y, q @ UP
    c = Vector(c)
    m.box(c + u * .22, (a, b, u), (.17, .08, .215), band, bevel=.025, omit='-z')
    for sg in (-1, 1):
        for t in (-1, 1):
            m.beam(c + b * sg * .083 + a * -.12 * t + u * .08, c + b * sg * .083 + a * .12 * t + u * .36, .022, .010, band, up=b, bevel=0)
    for y in (-.045, 0, .045):
        m.beam(c + a * -.08 + b * y + u * .475, c + a * .10 + b * y + u * .475, .018, .018, band, bevel=0)
    m.box(c + a * .12 + u * .465, (a, b, u), (.035, .035, .03), 'steel', bevel=.008)


def fuel_drum(m, c, band, lying=None, r=.29, h=.88):
    """200 litre drum with rolling hoops. lying = yaw of its axis."""
    ax = UP if lying is None else Vector((math.cos(lying), math.sin(lying), 0))
    c = Vector(c) + (Vector() if lying is None else UP * r - ax * h / 2)
    at = lambda t: c + ax * t  # noqa: E731
    seg = 12
    m.tube(at(0), at(h), r, r, seg, band)
    for t in (.03, h * .34, h * .66, h - .03):
        m.tube(at(t - .022), at(t + .022), r + .016, r + .016, seg, band, caps=False)
        for s, e in ((-.022, -1), (.022, 1)):
            m.tube(at(t + s - .0005 * e), at(t + s + .006 * e), r + .016, r, seg, band, caps=False)
    side = ax.orthogonal().normalized()
    m.tube(at(h) + side * .17, at(h + .035) + side * .17, .045, .045, 6, 'steel')


# ------------------------------------------------------------------------------------------------------------ the pieces
def tent_ridge(name, seed, w=1.55, ln=4.4, H=2.15, wall=.42, band='canvas', second='splinter', across=False):
    """Ridge tent on two poles. across=False: open gable to the front; True: ridge from left to right with an awning over the front."""
    m, r = new(name, seed)
    R = (Matrix.Rotation(math.pi / 2, 3, 'Z') if across else Matrix.Identity(3))
    T = lambda x, y, z: R @ Vector((x, y, z))  # noqa: E731
    top = lambda u: H - .24 * math.sin(math.pi * u) - .02  # noqa: E731
    wob = lambda x, y, z, k: .075 * nz((x * 1.1, y * 1.1 + k, z * 1.1), .9, m.off)  # noqa: E731

    def slope(sg, u, v):
        """v 0 at the eave, 1 at the ridge."""
        x = (u - .5) * ln
        z0 = wall - .13 * abs(math.sin(2 * math.pi * u)) ** 1.5
        sag = (.17 * math.sin(math.pi * v) + .11 * math.sin(math.pi * v) * math.sin(math.pi * u))
        y, z = sg * w * (1 - v), z0 + (top(u) - z0) * v - sag
        return T(x, y + sg * wob(x, y, z, 1), z + wob(x, y, z, 5))
    S = math.hypot(w, H - wall)
    for sg, b in ((-1, band), (1, band if across else second)):
        hole = None
        if across and sg < 0:                                                                     # torn, and mended with a camouflage sheet
            hole = lambda u, v: .62 < u < .74 and .42 < v < .70  # noqa: E731
        cloth(m, (lambda u, v, sg=sg: slope(sg, u if sg < 0 else 1 - u, v)), ln, S, b, off=seed % 3, gone=hole, du=.30)
        side = lambda u, v, sg=sg: (lambda a: Vector((a.x, a.y, 0)) + T(0, sg * .16 * (1 - v), a.z * v - .03 * (1 - v)))(slope(sg, u if sg < 0 else 1 - u, 0))  # noqa: E731
        cloth(m, side, ln, wall, b, rows=max(1, round(AT.span(b) / wall)), off=1.3)
    if across:                                                                                    # the sheet over the tear lies on the slope
        cloth(m, lambda u, v: slope(-1, .52 + .36 * u, .26 + .72 * v) + T(0, -.05, .05 + .03 * math.sin(5 * u)), .36 * ln, S * .66, 'splinter', off=.4)

    def gable(x, sg, y0, y1, bulge, b, fold=0.0, lift=0.0):
        """Triangle wall between y0 and y1 (parts of the half width)."""
        def P(u, v):
            y = (y0 + (y1 - y0) * u) * w
            hi = wall + (top(0) - wall) * (1 - abs(y) / w) - .15 * math.sin(math.pi * (1 - abs(y) / w))
            z = hi * v - .02
            return T(x + sg * (bulge * math.sin(math.pi * v) + .10 * (1 - v) + fold * math.sin(9 * u) * (1 - .6 * v)), y, max(z, lift * (1 - v)))
        L = (y1 - y0) * w
        f = P if sg > 0 else (lambda u, v: P(1 - u, v))
        cloth(m, f, abs(L), H * .8, b, du=.25, off=2.1)
    gable(-ln / 2, -1, -1, 1, .10, band)
    if across:
        gable(ln / 2, 1, -1, .25, .05, band, .03)
    else:                                                                                         # one half hangs, the other is rolled back to the side
        gable(ln / 2, 1, .06, 1, .05, second, .05)
        a, c = T(ln / 2 + .06, -w * .10, 1.75), T(ln / 2 + .10, -w * .86, .05)
        m.tube(a, c, .08, .13, 7, band)
        for t in (.35, .7):
            p = a.lerp(c, t)
            m.tube(p + UP * .03, p - UP * .03, .125 + .03 * t, .125 + .03 * t, 7, 'rope', caps=False)
    for x in (-ln / 2 + .03, ln / 2 + .06):
        m.beam(T(x, 0, -.1), T(x, 0, H + .16), .07, .07, 'plank', bevel=.012)
    for sg in (-1, 1):                                                                            # ropes
        peg(m, T(sg * ln / 2, 0, H - .05), T(sg * (ln / 2 + 1.35), sg * .25, 0))
        for i in range(3):
            u = .04 + i * .46
            a = slope(sg, u, 0)
            peg(m, a, T((u - .5) * ln * 1.05, sg * (w + .95 + r.uniform(-.1, .15)), 0))
    for i in range(9):                                                                            # sods and stones hold the edge down
        sg = r.choice((-1, 1))
        p = T(r.uniform(-.5, .5) * ln, sg * (w + .20), .05)
        if i % 3:
            m.box(p, m.turn(.15), (r.uniform(.18, .30), .13, .07), 'sod', bevel=.03, omit='-z')
        else:
            m.box(p, m.turn(.4), (.16, .12, .10), 'dry', bevel=.04, omit='-z')
    mound(m, *T(.35, -.55, 0).xy, .9, .24, 'hay', seed)                                             # straw bed with a blanket
    c = T(.5, -.55, .26)
    f, s = T(1, 0, 0), T(0, 1, 0)
    cloth(m, lambda u, v: c + f * (u - .5) * 1.7 + s * (v - .5) * .8 + UP * (.05 * math.sin(4 * u + 3 * v) - .22 * max(0, abs(v - .5) - .32)), 1.7, .8, 'blanket', rows=1)
    if across:                                                                                    # awning over the front (+X = -Y of the tent)
        A = lambda u, v: T((.5 - u) * ln * .70, -(w * .55) - 2.1 * v, 1.22 + .50 * v - .13 * math.sin(math.pi * u) - .10 * math.sin(math.pi * v))  # noqa: E731
        cloth(m, lambda u, v: A(1 - u, 1 - v), ln * .70, 2.2, 'fieldgrey' if band != 'fieldgrey' else 'canvas', off=.8)
        for sg in (-1, 1):
            p = T(sg * ln * .345, -(w * .55) - 2.08, 1.70)
            m.beam((p.x, p.y, -.1), p + UP * .12, .06, .06, 'plank', bevel=.01)
            peg(m, p, p * 1.0 + T(sg * .5, -1.1, -1.70))
        crate(m, T(.6, -2.4, 0), r.uniform(0, 1), lid=None)
        crate(m, T(-.7, -2.9, 0), 1.2, (.30, .22, .20), 'woodpale')
        m.tube(T(-.1, -2.2, 0), T(-.1, -2.2, .42), .20, .19, 9, 'log')
        m.tube(T(-.1, -2.2, .42), T(-.1, -2.2, .435), .18, .18, 9, 'plank')
        m.tube(T(ln * .3, .35, top(.8) - .5), T(ln * .3, .35, H + .75), .06, .06, 8, 'sheet')         # stove pipe with its hat
        m.tube(T(ln * .3, .35, H + .75), T(ln * .3, .35, H + .90), .13, .02, 8, 'sheet')
    else:
        sack(m, T(ln / 2 + .7, -w * .95, 0), 1.1)
        crate(m, T(ln / 2 + .75, w * .85, 0), .3, (.36, .22, .17), 'woodolive')
        can(m, T(ln / 2 + .55, w * .35, 0), .7)
    a, b = T(-ln / 2, -w, 0), T(ln / 2, w, 0)
    m.hulls.append([T(x, y, z) for x in (-ln / 2, ln / 2) for y, z in ((-w, 0), (w, 0), (-w, wall), (w, wall), (0, H))])
    return m


def tent_round(name, seed):
    """Eight-cornered pointed tent of buttoned army sheets, one side open; a second small sheet as a wind screen."""
    m, r = new(name, seed)
    n, R, H = 8, 1.95, 2.45
    foot = [Vector((math.cos((k + .5) * TAU / n), math.sin((k + .5) * TAU / n), 0)) * R for k in range(n)]
    tip = Vector((0, 0, H))
    for k in range(n):
        a, b = foot[k], foot[(k + 1) % n]
        mid = ((a + b) / 2).normalized()
        if k == n - 1:                                                                            # the door, front: the flap is thrown to the side
            cloth(m, lambda u, v, b=b, mid=mid: (b + Vector((.10 + .5 * (1 - v) * u, .85 * u * (1 - v), -.02))).lerp(tip * .97, v), 1.0, 2.6, 'splinter', off=3.3, du=.3)
            continue
        P = lambda u, v, a=a, b=b, mid=mid: (a.lerp(b, u)).lerp(tip, v) - mid * .16 * math.sin(math.pi * v) * (1 - .4 * math.sin(math.pi * u)) - UP * .10 * math.sin(math.pi * v)  # noqa: E731
        cloth(m, P, 1.5, 2.9, 'splinter' if k not in (2, 5) else 'canvas', du=.40, off=k * 1.13)
    m.beam((0, 0, -.1), (0, 0, H + .22), .07, .07, 'plank', bevel=.01)
    m.tube((0, 0, H - .16), (0, 0, H + .04), .15, .06, 8, 'can')
    for k in range(n):
        f = foot[k]
        peg(m, f.lerp(tip, .30), f * 1.62)
        if k % 2:
            m.box(f * 1.03 + UP * .05, m.turn(.15), (.24, .13, .07), 'sod', bevel=.03, omit='-z')
    mound(m, -.4, .2, 1.1, .22, 'hay', seed)
    cloth(m, lambda u, v: Vector((-.9 + 1.5 * u, -.5 + .8 * v, .27 + .04 * math.sin(6 * u) - .15 * max(0, abs(v - .5) - .3))), 1.5, .8, 'blanket', rows=1)
    sack(m, (.9, 1.75, 0), .5, .55, .38, .32)
    sack(m, (1.2, 2.1, 0), 1.4, .55, .32, .22, 'fieldgrey')
    crate(m, (2.35, -1.25, 0), .5, (.38, .20, .16), 'woodolive', lid=.16)
    for k in range(5):                                                                            # rifles in a pyramid
        a = k * TAU / 5
        d = Vector((math.cos(a), math.sin(a), 0))
        c = Vector((2.7, .6, 0))
        m.beam(c + d * .36, c + d * .10 + UP * .62, .045, .10, 'oak', up=d, bevel=.01)
        m.beam(c + d * .12 + UP * .56, c - d * .05 + UP * 1.12, .025, .03, 'steel', up=d, bevel=0)
    m.hulls.append(foot + [tip])
    return m


def fuel_net(name, seed):
    """Fuel under a garnished net: drums on planks, jerrycans, a hand pump; the net hangs on five poles and falls to the ground behind."""
    m, r = new(name, seed)
    poles = [(-1.9, -2.7, 1.9), (-1.9, 2.8, 2.0), (1.5, -2.5, 2.25), (1.6, 2.5, 2.15), (-.2, .1, 2.65)]
    for x, y, h in poles:
        m.beam((x, y, -.1), (x + r.uniform(-.08, .08), y + r.uniform(-.08, .08), h), .08, .08, 'log', bevel=.012)

    def Z(x, y):
        """Tent-like: high at the poles, sagging between, down to the ground outside."""
        z = 0
        for px, py, h in poles:
            d = math.hypot(x - px, y - py)
            z = max(z, h * math.exp(-(d / 3.3) ** 1.3 * .75))
        out = max(0, -x - 2.1, abs(y) - 3.0, x - 1.9)
        return max(.04, z - 1.25 * out)
    x0, x1, y0, y1 = -3.7, 2.7, -4.3, 4.3
    c = .36
    for i in range(int((x1 - x0) / c)):
        for j in range(int((y1 - y0) / c)):
            x, y = x0 + (i + r.uniform(.1, .9)) * c, y0 + (j + r.uniform(.1, .9)) * c
            if x > 1.75 and abs(y) < 2.3 or nz((x, y, seed), .55, m.off) > .47 or Z(x, y) < .06 and r.random() < .6:       # open towards the front, bald places
                continue
            for _ in range(2):
                a, ln, w = r.uniform(0, TAU), r.uniform(.16, .34), r.uniform(.035, .075)
                d, e = Vector((math.cos(a), math.sin(a), 0)) * ln, Vector((-math.sin(a), math.cos(a), 0)) * w
                o = Vector((x + r.uniform(-.1, .1), y + r.uniform(-.1, .1), 0))
                q = [o - d - e, o + d - e, o + d + e, o - d + e]
                q = [Vector((p.x, p.y, Z(p.x, p.y) + r.uniform(-.05, .03) - (.10 if k % 3 == 0 else 0))) for k, p in enumerate(q)]
                s = r.uniform(0, 4)
                st = [(s, .02), (s + 2 * ln, .02), (s + 2 * ln, .02 + 2 * w), (s, .02 + 2 * w)]
                m.face(q, 'net', st)
                m.face([p - UP * .006 for p in q][::-1], 'net', st[::-1], (.3, 0, 0))
    for k in range(7):                                                                            # the net's own ropes
        x = x0 + .3 + k * (x1 - x0 - .6) / 6
        m.wire([Vector((x, y0 + .2 + (y1 - y0 - .4) * q / 9, Z(x, y0 + .2 + (y1 - y0 - .4) * q / 9))) for q in range(10)], .011, 'rope')
    for k in range(8):
        y = y0 + .3 + k * (y1 - y0 - .6) / 7
        m.wire([Vector((x0 + .2 + (x1 - x0 - .4) * q / 7, y, Z(x0 + .2 + (x1 - x0 - .4) * q / 7, y))) for q in range(8 if abs(y) > 2.3 else 7)], .011, 'rope')
    for x in (-1.1, -.2, .7):                                                                     # planks under the drums
        m.beam((x, -2.3, .05), (x, 2.3, .05), .16, .09, 'plank', bevel=.01)
    k = 0
    for i, x in enumerate((-.95, -.30, .35)):
        for j in range(6):
            if (i, j) in ((2, 1), (2, 4), (1, 5)):
                continue
            fuel_drum(m, (x + r.uniform(-.03, .03), -1.75 + j * .66 + r.uniform(-.03, .03), .10), ('red', 'can', 'can', 'olive', 'steel', 'can', 'pale')[k * 5 % 7])
            k += 1
    fuel_drum(m, (1.55, -1.25, 0), 'red', 1.15)
    fuel_drum(m, (1.7, 1.95, 0), 'can', 1.75)
    fuel_drum(m, (2.45, 1.35, 0), 'can')
    m.tube((2.45, 1.35, .88), (2.45, 1.35, 1.35), .035, .035, 6, 'steel')                          # pump
    m.tube((2.45, 1.35, 1.30), (2.45, 1.35, 1.52), .085, .085, 8, 'red')
    m.beam((2.40, 1.35, 1.42), (2.75, 1.10, 1.62), .03, .03, 'steel', bevel=0)
    m.wire([(2.45, 1.45, 1.38), (2.7, 1.85, 1.2), (2.95, 1.75, .3), (2.9, 1.2, .05), (3.1, .6, .04)], .025, 'felt', 5)
    for i in range(9):
        can(m, (1.35 + .22 * (i % 3) + r.uniform(-.02, .02), -.35 + .42 * (i // 3), 0), 1.57 + r.uniform(-.06, .06), 'can' if i % 4 else 'pale')
    for i in range(3):
        can(m, (1.40 + .22 * i, -.33, .45), 1.57 + r.uniform(-.1, .1), 'can' if i else 'red')
    can(m, (3.05, .35, 0), .3), can(m, (3.2, .85, .1), 1.0, 'can', 1.45)
    crate(m, (2.4, -2.1, 0), .4, (.44, .30, .22), lid=.2)
    m.beam((2.3, -2.9, .10), (3.6, -2.3, .10), .13, .07, 'plank', bevel=.01)
    for x, y in ((x0 + .1, y0 + .3), (x0 + .1, 0), (x0 + .1, y1 - .3), (x1 - .2, y0 + .2), (x1 - .2, y1 - .2)):
        m.box((x, y, .07), m.turn(.3), (.22, .17, .13), 'dry', bevel=.05, omit='-z')
    m.hull_box((-1.3, -2.1, 0), (2.8, 2.3, 1.0))
    return m


def dugout(name, seed):
    """Half-sunk shelter: walls of logs, a roof of trunks under sods, earth thrown up round it, a dark door with a blanket, sandbags."""
    m, r = new(name, seed, moss=.05)
    w, d, h = 2.15, 1.75, 1.45                                                                     # half width (Y), half depth (X), wall height
    for i in range(6):                                                                            # front: logs left and right of the door
        z = .12 + i * .235
        for y0, y1 in ((-w - .18, -.62), (.42, w + .22)):
            m.tube((d, y0 + r.uniform(-.08, .08), z), (d, y1, z + r.uniform(-.015, .015)), .125, .12, 8, 'log')
    for y in (-.68, .48):
        m.beam((d + .06, y, -.1), (d + .06, y, h + .02), .16, .18, 'oak', bevel=.02)
    m.beam((d + .08, -.95, h + .03), (d + .08, .75, h + .03), .20, .20, 'oak', bevel=.02)
    for i in range(4):                                                                            # the dark room: back boards
        m.box((d - .75, -.95 + i * .55, .7), (Y, UP, X), (.27, .72, .02), 'plank', add=(.9, 0, 0))
    m.box((d - .35, -.1, .03), (X, Y, UP), (.5, .55, .03), 'plank', add=(.4, 0, .3))
    cloth(m, lambda u, v: Vector((d + .13 + .05 * math.sin(11 * u) * (1 - .5 * v), -.62 + .62 * u + .10 * (1 - v), .10 + 1.32 * v)), .62, 1.32, 'blanket', du=.10, rows=1)
    n = 11
    for i in range(n):                                                                            # roof trunks: pale saw cuts to the front
        y = -w - .15 + (2 * w + .30) * (i + .5) / n
        q, x1 = r.uniform(.17, .205), d + r.uniform(.30, .55)
        z = h + .28 + r.uniform(-.02, .02)
        m.tube((-d + .25, y, z - .10), (x1, y, z), q, q * .95, 9, 'log', caps=False)
        m.tube((x1 - .004, y, z), (x1 + .010, y, z), q * .93, q * .90, 9, 'plank')
    x0, x1, y0, y1, c = -d - 2.3, d + .16, -w - 2.4, w + 2.4, .30

    def roof(x, y):                                                                               # one back of earth and sods: over the trunks and down to the ground on three sides
        e = math.hypot(max(0, abs(y) - w * .80 + .12 * nz((x, 3, 1), .7, m.off)), max(0, -x - d * .60 + .12 * nz((y, 7, 1), .7, m.off)))
        z = (h + .62) * math.exp(-(e / 1.62) ** 2.3) + .10 * nz((x, y, 2), .55, m.off) + .05 * nz((x, y, 5), 1.7, m.off)
        return max(-.12, z - .10 + (.10 if abs(y) < w * .5 else 0) - (.30 * clamp((x - d + .25) / .4, 0, 1) if abs(y) > w + .1 else 0))
    nx, ny = round((x1 - x0) / c), round((y1 - y0) / c)
    G = {}
    for i in range(nx + 1):
        for j in range(ny + 1):
            x, y = x0 + (x1 - x0) * (i + (r.uniform(-.28, .28) if 0 < i < nx else 0)) / nx, y0 + (y1 - y0) * (j + (r.uniform(-.28, .28) if 0 < j < ny else 0)) / ny
            G[i, j] = Vector((x, y, roof(x, y)))
    for i in range(nx):
        for j in range(ny):
            q = [G[i, j], G[i + 1, j], G[i + 1, j + 1], G[i, j + 1]]
            for tri in ((q[0], q[1], q[2]), (q[0], q[2], q[3])) if (i + j) % 2 else ((q[0], q[1], q[3]), (q[1], q[2], q[3])):
                if max(p.z for p in tri) > -.03:
                    p0 = tri[0]
                    m.face(tri, 'sod', [(p.x * .9 + p.z * .5, .22 + (p.y - p0.y) * .6 + (p.z - p0.z) * .4) for p in tri], (r.uniform(0, .1), -.10 if nz(p0, .5, m.off) > .1 else .10, r.uniform(0, .25)))
    for j in range(ny):                                                                           # the cut face at the front
        a_, b_ = G[nx, j], G[nx, j + 1]
        if abs(a_.y) > w + .1 or abs(b_.y) > w + .1:
            lo = [Vector((p.x, p.y, -.1)) for p in (a_, b_)]
            m.face([lo[0], lo[1], b_, a_], 'sod', [(a_.y, 0), (b_.y, 0), (b_.y, .47), (a_.y, .47)], (.2, 0, .4))
        else:
            lo = [Vector((p.x - .02, p.y, h + .18)) for p in (a_, b_)]
            m.face([lo[0], lo[1], b_, a_], 'sod', [(a_.y, 0), (b_.y, 0), (b_.y, .4), (a_.y, .4)], (.2, 0, .4))
    for _ in range(34):                                                                           # single sods, laid by hand like big shingles
        x, y = r.uniform(-d - .6, d - .1), r.uniform(-w - .7, w + .7)
        sx, sy = (roof(x + .15, y) - roof(x - .15, y)) / .3, (roof(x, y + .15) - roof(x, y - .15)) / .3
        n_ = Vector((-sx, -sy, 1)).normalized()
        a_ = Vector((math.cos(_ * 1.7), math.sin(_ * 1.7), 0))
        a_ = (a_ - n_ * a_.dot(n_)).normalized()
        m.box((x, y, roof(x, y) + .015), (a_, n_.cross(a_), n_), (r.uniform(.17, .27), .15, .055), 'sod', bevel=.03, omit='-z', add=(r.uniform(-.1, .2), r.uniform(-.1, .2), r.uniform(-.1, .3)))
    cloth(m, lambda u, v: (lambda x, y: Vector((x, y, roof(x, y) + .11 + .03 * math.sin(7 * u + 5 * v))))(d - 2.2 + 2.0 * (1 - v), .55 + 1.85 * (1 - u) + .1 * v), 1.85, 2.0, 'splinter', du=.26)
    for x, y in ((d - .55, .9), (d - .5, 2.1), (d - 2.1, .95), (d - 2.0, 2.2)):
        m.box((x, y, roof(x, y) + .12), m.turn(.3), (.15, .12, .08), 'dry', bevel=.03, omit='-z')
    for sg, rows in ((-1, (4, 3, 2, 1)), (1, (3, 3, 2))):                                            # sandbags on both sides of the way in
        for k, c in enumerate(rows):
            for i in range(c):
                sack(m, (d + .62 + i * .56 + .28 * (k % 2), sg * 1.42 + (.12 if sg > 0 else -.05) + r.uniform(-.04, .04), k * .175), r.uniform(-.12, .12), .64, .38, .215, 'sack' if r.random() < .8 else 'fieldgrey')
    m.box((d + .75, -.1, .015), (X, Y, UP), (.85, .52, .035), 'plank', bevel=.008)                 # duckboard
    m.tube((-.7, -1.1, h + .3), (-.7, -1.1, h + 1.55), .075, .075, 9, 'sheet')                      # stove pipe with its hat
    m.tube((-.7, -1.1, h + 1.55), (-.7, -1.1, h + 1.73), .16, .02, 9, 'sheet')
    can(m, (d + .55, .75, 0), .4)
    crate(m, (d + 1.9, -2.3, 0), .9, (.40, .26, .20), 'woodolive')
    m.litter([(d + r.uniform(.8, 2.4), r.uniform(1.9, 3.0), .02) for _ in range(5)], ('timber', 'stone'), .6, {'timber': 'oak', 'stone': 'dry'})
    m.hull_box((-d - .4, -w - .5, 0), (d + .3, w + .5, h + .75))
    return m


def stores(name, seed):
    """Stores beside the ruts: crates in steps under a half-thrown sheet, sacks, a table with a map between two boxes."""
    m, r = new(name, seed)
    for y in (-1.3, .3):
        m.beam((-.75, y, .05), (.75, y, .05), .12, .09, 'oak', bevel=.01)
    m.beam((-.6, -1.6, .11), (-.6, 1.0, .11), .20, .03, 'plank'), m.beam((.5, -1.6, .11), (.5, 1.0, .11), .20, .03, 'plank')
    for x, y, z, a, h, b in ((-.40, -1.20, .13, .05, (.46, .30, .23), 'plank'), (-.42, -.45, .13, -.04, (.46, .30, .23), 'plank'), (-.40, .32, .13, .08, (.46, .30, .23), 'woodolive'), (.45, -1.10, .13, -.06, (.36, .26, .19), 'woodolive'),
                             (.47, -.42, .13, .1, (.36, .26, .19), 'woodpale'), (-.38, -1.10, .60, .12, (.44, .28, .21), 'woodolive'), (-.42, -.36, .60, -.1, (.44, .28, .21), 'plank'), (-.38, -.75, 1.03, .3, (.40, .26, .18), 'plank')):
        crate(m, (x, y, z), a, h, b)
    crate(m, (.95, .75, 0), .7, (.42, .28, .22), 'plank', lid=.22)

    def P(u, v):                                                                                  # square over the boxes, falling steeply with folds; the front is thrown back
        x, y = -1.05 + 1.35 * (1 - v), -1.95 + 2.3 * u
        e = max(abs(y + .75) - .58, -.88 - x, x + .02, 0)
        z = (1.45 if y < -.42 else 1.08) - 2.9 * e ** 1.15 + .035 * math.sin(5 * x + 9 * y)
        z = max(.06 if y < 0 else .30, z)
        return Vector((x + (.05 * math.sin(11 * y) if e > .05 else 0), y + (.05 * math.sin(12 * x) if e > .05 else 0), z))
    cloth(m, lambda u, v: P(1 - u, v), 2.3, 1.9, 'canvas', du=.13, off=1.7)
    for x, y, z, a in ((.2, 1.55, 0, .3), (-.35, 1.62, 0, 1.2), (.05, 1.60, .20, .7), (.75, 1.50, 0, -.4), (-.85, 1.35, 0, 1.4)):
        sack(m, (x, y, z), a, .66, .40, .24)
    # map table: a door on two crates
    crate(m, (1.9, -1.65, 0), .1, (.24, .26, .34), 'woodpale'), crate(m, (1.95, -.35, 0), -.1, (.24, .26, .34), 'plank')
    m.box((1.92, -1.0, .71), (Y, -X, UP), (1.02, .42, .022), 'woodolive', bevel=.008)
    m.face([(1.65, -1.51, .741), (2.25, -1.51, .741), (2.25, -.59, .741), (1.65, -.59, .741)], 'signs', [(1, 0), (1, 1), (0, 1), (0, 0)], (.75, 0, .6), 'timetable')      # printed sheet, held down by the telephone
    m.box((1.80, -.35, .80), (X, Y, UP), (.15, .19, .07), 'can', bevel=.01)                          # field telephone
    m.tube((1.74, -.46, .885), (1.74, -.24, .885), .03, .03, 6, 'felt')
    m.wire([(1.8, -.16, .78), (1.7, .2, .3), (1.2, .3, .03), (.4, 2.4, .02)], .010, 'felt', 4)
    for x, y in ((2.75, -1.35), (2.70, -.55)):
        m.tube((x, y, 0), (x, y, .43), .19, .18, 9, 'log')
        m.tube((x, y, .43), (x, y, .442), .17, .17, 9, 'plank')
    for i, (x, y) in enumerate(((-.9, -2.15), (-.62, -2.10), (-.35, -2.2))):
        can(m, (x, y, 0), r.uniform(0, 1), ('can', 'can', 'pale')[i])
    m.hull_box((-.95, -1.6, 0), (.9, .75, 1.35))
    return m


def wash_line(name, seed):
    """Line between two poles: checked blankets, shirts, a sheet of army canvas."""
    m, r = new(name, seed)
    y0, y1, H = -2.9, 2.9, 1.95
    Z = lambda y: H - .22 * (1 - (y / 2.9) ** 2)  # noqa: E731
    for y, sg in ((y0, -1), (y1, 1)):
        m.beam((0, y, -.1), (0, y - sg * .04, H + .08), .08, .08, 'log', bevel=.01)
        m.beam((-.4, y - sg * .02, H - .1), (.4, y - sg * .02, H - .1), .05, .05, 'plank', bevel=.008)
        peg(m, (0, y, H), (.1, y + sg * 1.25, 0))
    m.wire([Vector((0, y0 + (y1 - y0) * k / 12, Z(y0 + (y1 - y0) * k / 12))) for k in range(13)], .010, 'rope')

    def hang(a, b, drop, band, sway):
        for sg, dr in ((1, drop), (-1, drop * .8)):                                                    # both halves over the line
            f = lambda u, v, sg=sg, dr=dr: (lambda y: Vector((sg * (.015 + .16 * (1 - v)) + sway * (1 - v) ** 1.4 + .05 * math.sin(9 * u) * (1 - v), y, Z(y) + .008 - dr * (1 - v))))(a + (b - a) * (u if sg > 0 else 1 - u))  # noqa: E731
            cloth(m, f, b - a, dr, band, du=.2, rows=1 if band == 'blanket' else 3, back=.010)
    hang(-2.6, -1.15, 1.15, 'blanket', .12)
    hang(-.95, -.10, .75, 'canvas', .18)
    hang(.10, 1.0, 1.0, 'fieldgrey', .10)
    for y in (.02, 1.08):                                                                          # sleeves of the coat
        m.beam((.10, y, Z(y) - .12), (.22, y + (.1 if y > .5 else -.1), Z(y) - .68), .13, .06, 'fieldgrey', bevel=.02)
    hang(1.35, 2.5, .95, 'blanket', .15)
    m.tube((.75, -.6, 0), (.75, -.6, .32), .26, .33, 10, 'sheet')                                    # tub
    m.tube((.75, -.6, .30), (.75, -.6, .305), .29, .29, 10, 'glass')
    m.beam((.55, .25, .38), (1.0, .95, .38), .28, .04, 'plank', bevel=.01)
    for k in (0, 1):
        m.beam((.62 + .30 * k, .35 + .48 * k, 0), (.62 + .30 * k, .35 + .48 * k, .37), .22, .05, 'plank', bevel=.008)
    m.hull_box((-.25, y0, .5), (.35, y1, H))
    return m


PIECES = {'CampTent_A': (tent_ridge, dict(seed=701)), 'CampTent_B': (tent_ridge, dict(seed=702, w=1.8, ln=5.2, H=2.05, wall=.55, band='fieldgrey', across=True)),
          'CampTent_C': (tent_round, dict(seed=703)), 'CampTent_D': (tent_ridge, dict(seed=708, w=1.4, ln=3.8, H=1.95, wall=.34, band='splinter', second='canvas')),
          'CampFuel': (fuel_net, dict(seed=704)), 'CampDugout': (dugout, dict(seed=705)), 'CampStores': (stores, dict(seed=706)), 'CampWash': (wash_line, dict(seed=707))}


def make(key):
    fn, kw = PIECES[key]
    m = fn('SM_VEL_' + key, **dict(kw))
    m.info.setdefault('kind', 'prop')
    return m
