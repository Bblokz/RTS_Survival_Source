"""Tall single things for empty views (critic of round 6): two gable walls, a leg of a winding frame, a leaning power mast, a chimney with a corner of its house; and the signpost of the camp. Front = +X, metres."""
import math
import random

from mathutils import Vector

from houses import blobs, in_blob, insulator
from places import heap, solid
from props import new, wheel
from vellib import UP, X, Y, fill, nz, smooth

TAU = 2 * math.pi


def frame(m, s, z, w, h, out=0.0, band='white'):
    """Window frame on the front of a wall that stands on Y (x = 0), s = middle along Y."""
    for a0, b0, a1, b1 in ((-w / 2 - .06, 0, -w / 2 - .06, h), (w / 2 + .06, 0, w / 2 + .06, h), (-w / 2 - .14, h + .06, w / 2 + .14, h + .06), (-w / 2 - .18, -.05, w / 2 + .18, -.05)):
        m.beam((out + .05, s + a0, z + b0), (out + .05, s + a1, z + b1), .12, .10, band, up=X, bevel=.01)


def wall_hulls(m, w, top, d=.5):
    n = 5
    for i in range(n):
        a, b = w * i / n, w * (i + 1) / n
        z = min(top(a + .05), top(b - .05))
        m.hull_box((-d, a - w / 2, -.3), (.05, b - w / 2, max(z, .5)))


def gable_slate(name, seed):
    """End wall of a slated house: slates and an ornament row outside, wallpaper of three rooms inside, the flue still on its back."""
    m, r = solid(name, seed, moss=.03)
    w, e, rise, t = 8.6, 5.5, 4.4, .42
    clean = lambda s: e + rise * (1 - abs(s - w / 2) / (w / 2))  # noqa: E731
    tear = lambda s: 3.1 + 7.5 * smooth(8.0, 5.0, s) + .55 * nz((s, 3, seed), 1.1, m.off)  # noqa: E731
    top = lambda s: min(clean(s), tear(s))  # noqa: E731
    ops = [(2.1, .95, .95, 1.45), (4.5, .95, .95, 1.45), (2.1, 3.85, .95, 1.4), (4.5, 3.85, .95, 1.4), (4.1, 6.6, .75, 1.05)]
    hole = lambda s, z: 1 if any(abs(s - o[0]) < o[2] / 2 and o[1] < z < o[1] + o[3] for o in ops) else 0  # noqa: E731
    su = fill([0, w] + [o[0] + g * o[2] / 2 for o in ops for g in (-1, 1)], .5)
    sv = fill([-.4, .7, 2.95, 3.4, e, e + rise] + [o[1] for o in ops] + [o[1] + o[3] for o in ops], .5)
    O = Vector((0, -w / 2, 0))
    m.panel(O, Y, UP, su, sv, 'brick', t, 'room', 'brick', top, hole, jit=.10, seed=seed)
    bl = blobs(r, 7, .6, w - .6, 1.0, 8.5, .35, .95)
    skin = lambda s, z: hole(s, z) or (2 if in_blob(bl, s, z) or z > top(s) - .28 else 0)  # noqa: E731
    m.panel(O, Y, UP, su, [v for v in sv if v <= .701], 'stone', .06, None, 'stone', top, hole, out=.07, seed=1)
    m.panel(O, Y, UP, su, [v for v in sv if .69 < v <= 2.96], 'slate', .05, None, 'slate', top, skin, out=.06, seed=2, jit=.16)
    m.panel(O, Y, UP, su, [v for v in sv if 2.94 < v <= 3.41], 'pattern', .05, None, 'slate', top, skin, out=.075, seed=3)
    m.panel(O, Y, UP, su, [v for v in sv if v > 3.39], 'slate', .05, None, 'slate', top, skin, out=.06, seed=4, jit=.16)
    for s, z, ww, h in ops:
        if top(s) > z + h + .3:
            frame(m, s - w / 2, z, ww, h, .06)
    for a, b in ((0, w / 2), (w / 2, 5.2)):                                        # white verge boards
        m.beam((0.10, a - w / 2, clean(a) + .04), (0.10, b - w / 2, clean(b) + .04), .20, .05, 'white', up=X, bevel=.01)
    for z in (2.80, 5.45):                                                       # stumps of the floor beams, burnt at the end
        for i in range(7):
            s = .7 + i * 1.2
            if top(s) > z + .3:
                m.beam((-t, s - w / 2, z), (-t - r.uniform(.4, 1.9), s - w / 2 + r.uniform(-.05, .05), z - r.uniform(0, .25)), .16, .20, 'timber', bevel=.015, add=(.35, 0, 0))
    y = -.55                                                                      # the flue: it carries the wall
    m.box((-t - .32, y, 4.7), (X, Y, UP), (.32, .52, 4.9), 'brick', omit='-z', add=(.18, 0, 0))
    m.box((-t - .32, y, 9.9), (X, Y, UP), (.34, .54, .65), 'brick', omit='-z', add=(.3, 0, 0))
    m.box((-t - .32, y, 10.6), (X, Y, UP), (.42, .62, .06), 'stone', bevel=.02)
    for q in (-.24, .24):
        m.tube((-t - .32, y + q, 10.62), (-t - .32, y + q, 11.05), .12, .10, 8, 'brick', add=(.45, 0, 0))
    for sg, ln in ((-1, 2.7), (1, 1.3)):                                          # short ends of the long walls
        o = Vector((-t, sg * (w / 2 - .02), 0))
        tp = lambda s, ln=ln, sg=sg: max(.4, (4.6 if ln > 2 else 2.2) * max(0, 1 - s / ln) ** .8 + .4 * nz((s, sg, 7), 1.5, m.off))  # noqa: E731
        a, u = (o, -X) if sg > 0 else (o - X * ln, X)
        tq = tp if sg > 0 else (lambda s, tp=tp, ln=ln: tp(ln - s))
        m.panel(a, u, UP, fill([0, ln], .45), fill([-.3, .7, 2.9, 4.8], .5), 'brick', .34, 'room', 'brick', tq, None, seed=8 + sg, jit=.1)
        m.hull_box((-t - ln * .5, sg * w / 2 - .34, -.3), (-t, sg * w / 2 + .34, 1.8))
    heap(m, 1.2, 2.9, 1.7, .75, seed + 1)
    heap(m, -2.6, .8, 2.5, 1.0, seed + 2)
    m.litter([(r.uniform(.5, 2.4), r.uniform(-4, 4.6), .02) for _ in range(16)] + [(r.uniform(-4.4, -.8), r.uniform(-3.6, 3.8), .1) for _ in range(16)], ('slate', 'slate', 'brick', 'timber', 'stone'), 1.25)
    wall_hulls(m, w, top)
    m.hull_box((-1.1, y - .55, 0), (-t, y + .55, 10.6))
    return m


def gable_barn(name, seed):
    """End wall of a quarry stone barn with its big door; two beams keep it from falling."""
    m, r = solid(name, seed, moss=.05)
    w, e, rise, t = 9.2, 3.9, 4.6, .60
    clean = lambda s: e + rise * (1 - abs(s - w / 2) / (w / 2))  # noqa: E731
    tear = lambda s: 2.3 + 7.5 * smooth(.3, 3.7, s) + .5 * nz((s, 9, seed), 1.0, m.off)  # noqa: E731
    top = lambda s: min(clean(s), tear(s))  # noqa: E731
    c, hw, sp = 5.0, 1.65, 2.2

    def hole(s, z):
        if abs(s - c) < hw and z < sp + math.sqrt(max(0, 1 - ((s - c) / hw) ** 2)) * .95:
            return 1
        return 1 if any(abs(s - a) < .28 and b < z < b + .85 for a, b in ((4.05, 4.75), (5.95, 4.75), (4.9, 6.5))) else 0
    O = Vector((0, -w / 2, 0))
    su = fill([0, c - hw, c - 1.2, c - .6, c, c + .6, c + 1.2, c + hw, w, 3.77, 4.33, 5.67, 6.23, 4.62, 5.18], .55)
    m.panel(O, Y, UP, su, fill([-.4, sp, 2.6, 3.15, e, 4.75, 5.6, 6.5, 7.35, e + rise], .5), 'stone', t, 'stone', 'stone', top, hole, jit=.12, seed=seed, add=(-.10, -.10, 1.0))          # old limewash and dust: the front stands in its own shade
    n = 11                                                                       # arch of dressed stones, proud of the wall
    for i in range(n):
        a = math.pi * (i + .5) / n
        p = Vector((.04, c - w / 2 + (hw + .16) * math.cos(a), sp + 1.10 * math.sin(a)))
        d = Vector((0, math.cos(a), math.sin(a) * .8)).normalized()
        m.box(p - X * .22, (X, d, X.cross(d)), (.30, .19, .20), 'stone', bevel=.03, add=(-.05, 0, 0))
    for sg in (-1, 1):
        for k in range(4):
            m.box((-.18, c - w / 2 + sg * (hw + .14), .28 + k * .54), (X, Y, UP), (.30, .17 + .06 * (k % 2), .25), 'stone', bevel=.03, add=(-.05, 0, 0))
    a = Vector((math.sin(.42), math.cos(.42), 0))                                    # one door leaf still hangs, one lies in the grass
    o = Vector((.16, c - w / 2 - hw, .10))
    m.panel(o, a, UP, fill([0, 1.55], .4), fill([0, 2.5], .6), 'boards', .05, 'boards', 'timber', lambda s: 2.45 - .7 * smooth(1.0, 1.5, s), None, seed=4)
    q = a.cross(UP)
    for z in (.45, 1.25, 2.0):
        m.beam(o + a * .05 + UP * z + q * .04, o + a * 1.45 + UP * z + q * .04, .13, .05, 'timber', up=q, bevel=.01)
    m.box((3.0, 2.7, .10), (Vector((math.cos(.5), math.sin(.5), 0)), Vector((-math.sin(.5), math.cos(.5), 0)), UP), (1.25, .8, .035), 'boards', omit='-z')
    for y, z, x in ((-1.9, 4.3, 3.1), (.1, 6.0, 3.9)):                                  # raking shores
        m.beam((x, y - .3, .0), (.10, y, z), .20, .22, 'timber', bevel=.02)
        m.box((.08, y, z), (X, Y, UP), (.06, .34, .30), 'plank', bevel=.01)
        m.box((x + .15, y - .3, .08), (X, Y, UP), (.34, .30, .12), 'timber', bevel=.02, omit='-z')
        m.hulls.append([Vector((xx, y + dy, zz)) for xx, zz in ((x, 0), (.1, z), (x - .4, 0)) for dy in (-.45, .15)])
    for s, ln in ((3.3, 2.1), (4.6, 2.6), (6.0, 1.4)):                                # what is left of the purlins
        z = clean(s) - .32
        if top(s) > z:
            m.beam((.25, s - w / 2, z), (-t - ln, s - w / 2 + r.uniform(-.1, .1), z - r.uniform(0, .5)), .20, .22, 'timber', bevel=.02, add=(.2, 0, 0))
    tp = lambda s: max(.5, 3.7 * max(0, 1 - s / 3.4) ** .7 + .4 * nz((s, 2, 5), 1.4, m.off))  # noqa: E731
    m.panel(Vector((-t, w / 2, 0)), -X, UP, fill([0, 3.4], .5), fill([-.3, 1.2, 2.4, 3.9], .5), 'stone', .5, 'stone', 'stone', tp, None, seed=9, jit=.12)
    m.hull_box((-t - 2.3, w / 2 - .5, -.3), (-t, w / 2, 2.1))
    heap(m, -.4, -4.2, 2.3, 1.25, seed + 3)
    heap(m, -2.8, 2.4, 1.9, .7, seed + 5)
    m.litter([(r.uniform(-3.4, 2.6), r.uniform(-6, 5), .03) for _ in range(30)], ('stone', 'stone', 'stone', 'timber', 'slate'), 1.5)
    n = 6
    for i in range(n):                                                           # the door stays open in the collision too
        s0, s1 = w * i / n, w * (i + 1) / n
        if s1 < c - hw + .4 or s0 > c + hw - .4:
            m.hull_box((-t, s0 - w / 2, -.3), (.05, s1 - w / 2, max(.6, min(top(s0 + .05), top(s1 - .05)))))
    m.hull_box((-t, c - hw - w / 2, 3.2), (.05, c + hw - w / 2, 6.4))
    return m


def truss(m, r, p0, p1, h0, h1, bay, band='steel', torn=0, side=None, leg=.13, bar=.07):
    """Square lattice girder from p0 to p1, half widths h0 -> h1; `torn` bays at the end are bent and open."""
    p0, p1 = Vector(p0), Vector(p1)
    ax = (p1 - p0).normalized()
    a = side or (Y if abs(ax.y) < .9 else X)
    a = (a - ax * a.dot(ax)).normalized()
    b = ax.cross(a)
    ln = (p1 - p0).length
    n = max(2, round(ln / bay))
    C = [(1, -1), (1, 1), (-1, 1), (-1, -1)]
    P = lambda q, k: p0 + ax * (ln * k / n) + (a * C[q % 4][0] + b * C[q % 4][1]) * (h0 + (h1 - h0) * k / n)  # noqa: E731
    for k in range(n):
        left = n - k
        for q in range(4):
            stop = 1.0 if left > torn else r.uniform(.25, .95)
            out = (a * C[q][0] + b * C[q][1]).normalized()
            end = P(q, k) + (P(q, k + 1) - P(q, k)) * stop + (out * r.uniform(-.1, .45) if left <= torn else out * 0)
            m.beam(P(q, k), end, leg, leg, band, up=out, bevel=0, omit='+x-x')
            if left <= torn and r.random() < .5:
                m.beam(P(q, k), P(q, k) + Vector((r.uniform(-.6, .6), r.uniform(-.6, .6), r.uniform(-1.1, .1))), bar, bar, band, bevel=0)
                continue
            m.beam(P(q, k), P(q + 1, k), bar, bar, band, bevel=0, omit='+x-x')
            i, j = (q, q + 1) if (k + q) % 2 else (q + 1, q)
            m.beam(P(i, k), P(j, k + 1), bar, bar, band, bevel=0, omit='+x-x')
        if k % 2 == 0:                                                          # gusset plates
            for q in range(4):
                o = (a * C[q][0] + b * C[q][1]).normalized()
                m.box(P(q, k) + o * .02, (ax, o.cross(ax), o), (.24, .17, .018), 'sheet' if (k + q) % 3 == 0 else band)


def strut(name, seed):
    """One double leg of the winding frame of a sunk pit: two leaning girders with ties, torn above; the rope wheel leans on its foundation."""
    m, r = solid(name, seed, moss=.0)
    H = 12.6
    G = [(Vector((2.6, sg * 2.3, .75)), Vector((-3.7, sg * 1.15, H - (1.9 if sg > 0 else 0)))) for sg in (-1, 1)]
    for f, h in G:
        truss(m, r, f, h, .46, .34, 1.15, 'steel', 1, Y, .15, .08)
        d = (h - f).normalized()
        e = d.cross(Y).normalized()                                               # Y, -e, d is right-handed
        m.box((f.x + .2, f.y, .22), (X, Y, UP), (1.15, .95, .62), 'concrete', bevel=.12, omit='-z')
        m.box(f - d * .10, (e, Y, e.cross(Y)), (.66, .66, .05), 'steel', bevel=.01)
        for a in (-.55, .55):
            for b in (-.55, .55):
                p = f + Y * a + e * b - d * .06
                m.tube(p, p + d * .16, .05, seg=6, band='steel')
        m.hull_box((f.x - .95, f.y - .95, -.3), (f.x + 1.35, f.y + .95, .85))
        for k in range(3):
            c0, c1 = f.lerp(h, k / 3), f.lerp(h, (k + 1) / 3)
            m.hulls.append([c + Vector((dx, dy, 0)) for c in (c0, c1) for dx in (-.5, .5) for dy in (-.45, .45)])
    A = lambda i, t: G[i][0].lerp(G[i][1], t)  # noqa: E731
    for t0, t1 in ((.22, .22), (.48, .48), (.74, .86)):                           # ties between the legs
        m.beam(A(0, t0), A(1, t1), .20, .24, 'steel', bevel=.01)
    for t0, t1 in ((.22, .48), (.48, .84)):
        m.beam(A(0, t0), A(1, t1), .11, .11, 'steel', bevel=0)
        m.beam(A(1, t0), A(0, t1 - .06), .11, .11, 'steel', bevel=0)
    p = A(0, .97)                                                                # a piece of the head platform hangs on
    v = (Y - UP * .38).normalized()
    m.box(p + Vector((-.5, .5, .10)), (X, v, X.cross(v)), (1.0, 1.15, .035), 'sheet')
    for g in (-.8, 0, .8):
        m.beam(p + Vector((g - .5, -.45, .4)), p + Vector((g - .5, -.45, 1.45)), .05, .05, 'steel', bevel=0)
    m.beam(p + Vector((-1.4, -.45, 1.42)), p + Vector((.4, -.5, 1.22)), .05, .05, 'steel', bevel=0)
    m.wire([p + Vector(q) for q in ((.2, .3, .1), (.7, .5, -2.2), (1.0, .7, -5.0), (1.2, .8, -8.2))], .035, 'steel', 5)
    ax = Vector((.52, -.16, .84)).normalized()                                       # the wheel: 4.2 m, fallen from the head
    c = Vector((-1.7, 4.55, 1.02))
    wheel(m, c, ax, 2.1, 10, .20, broken=2, band='steel')
    m.tube(c - ax * .38, c + ax * .38, .24, seg=10, band='steel')
    m.box((-.5, 4.6, .20), (X, Y, UP), (.55, .8, .55), 'concrete', bevel=.10, omit='-z')
    m.hull_box((-3.4, 2.9, -.2), (.2, 6.4, 1.1))
    m.wire([Vector((1.4 + (.9 + .05 * k) * math.cos(k * .7), 5.0 + (.9 + .05 * k) * math.sin(k * .7), .05 + .012 * k)) for k in range(22)], .035, 'steel', 4)
    for _ in range(9):                                                           # bars that fell with it
        a = Vector((r.uniform(-4.6, .6), r.uniform(-2.4, 2.6), .06))
        m.beam(a, a + Vector((r.uniform(-1.4, 1.4), r.uniform(-1.4, 1.4), r.uniform(0, .35))), .10, .10, r.choice(('steel', 'steel', 'sheet')), bevel=0)
    heap(m, -3.9, -1.2, 1.9, .8, seed + 2, .2)
    m.litter([(r.uniform(-5, 3), r.uniform(-3.4, 3), .02) for _ in range(12)], ('stone', 'stone', 'timber'), 1.3)
    return m


def power_mast(name, seed):
    """Lattice mast of a 20 kV line: the foot is lifted out of the ground, three arms, two wires left."""
    m, r = solid(name, seed, moss=.0)
    lean = Vector((-.10, .235, 1)).normalized()
    base, H = Vector((0, 0, .45)), 13.6
    truss(m, r, base, base + lean * H, .52, .17, 1.05, 'steel', 0, X, .10, .055)
    e = (Y - lean * Y.dot(lean)).normalized()
    tips = []
    for z, half in ((9.7, 1.75), (11.2, 1.35), (12.7, .95)):
        c = base + lean * z
        for sg in (-1, 1):
            tip = c + X * sg * half + UP * .12
            for g in (-.16, .16):
                m.beam(c + e * g, tip, .07, .07, 'steel', bevel=0)
            m.beam(c + lean * .55, tip, .05, .05, 'steel', bevel=0)
            if not (z > 12 and sg < 0):
                insulator(m, tip + UP * .04, 1.5)
                tips.append(tip + UP * .30)
    m.box(base + lean * (H + .02), (X, Y, UP), (.24, .24, .03), 'steel')
    for i, (dx, dy, ln) in enumerate(((.5, 1.2, 3.6), (-.4, 1.5, 5.4))):                # torn wires hang to the ground
        p = tips[i * 3]
        g = Vector((p.x + dx * ln * .55, p.y + dy * ln * .55, .05))
        m.wire([p + (g - p) * t - UP * (p.z * .16 * math.sin(t * math.pi) * (1 - t)) for t in (0, .12, .3, .5, .72, .9, 1)] +
               [g + Vector((k * .15 + .5 * math.cos(k) - .27, .35 * math.sin(k * 1.1) + k * .22, 0)) for k in range(1, 9)], .020, 'steel', 4)
    f = X.cross(lean).normalized()                                                 # the block of the foot stands on one edge
    m.box((0, -.02, .02), (X, lean.cross(X).normalized(), X.cross(lean.cross(X)).normalized()), (1.05, 1.05, .52), 'concrete', bevel=.12)
    assert f.length > .9
    heap(m, .1, -1.35, 1.35, .55, seed + 1)
    m.plate(base + lean * 1.9 + Vector((.56, 0, 0)), (Y, UP, X), .42, .42, 'signs', 'voltage', .015)
    for k in range(5):                                                            # barbed wire against climbers
        q = base + lean * (2.6 + k * .12)
        m.wire([q + Vector((math.cos(i * TAU / 8) * .62, math.sin(i * TAU / 8) * .62, .05 * math.sin(i * 2.1 + k))) for i in range(9)], .012, 'steel', 3)
    m.litter([(r.uniform(-1.8, 1.8), r.uniform(-2.6, 1.8), .02) for _ in range(9)], ('stone', 'stone', 'timber'), 1.1)
    m.hull_box((-1.1, -1.1, -.3), (1.1, 1.1, 1.0))
    for k in range(4):
        c0, c1 = base + lean * (H * k / 4), base + lean * (H * (k + 1) / 4)
        m.hulls.append([c + Vector((dx, dy, 0)) for c in (c0, c1) for dx in (-.4, .4) for dy in (-.4, .4)])
    return m


def stack(name, seed):
    """The chimney of a burnt cottage with its hearth, bread oven and one corner of the parlour."""
    m, r = solid(name, seed, moss=.03)
    m.box((0, 0, 1.15), (X, Y, UP), (.62, 1.05, 1.25), 'brick', omit='-z', add=(.15, 0, 0))
    lv = [(2.40, .62, 1.05), (3.05, .46, .72), (6.2, .42, .62), (8.35, .42, .62)]
    sq = ((1, -1), (1, 1), (-1, 1), (-1, -1))
    for (z0, a0, b0), (z1, a1, b1) in zip(lv, lv[1:]):                             # shoulders and shaft, each with four faces
        A, B = [Vector((sx * a0, sy * b0, z0)) for sx, sy in sq], [Vector((sx * a1, sy * b1, z1)) for sx, sy in sq]
        for i in range(4):
            j = (i + 1) % 4
            h, ln = (B[i] - A[i]).length, (A[j] - A[i]).length
            n = max(1, math.ceil(h / .7))
            for k in range(n):
                q = [A[i].lerp(B[i], k / n), A[j].lerp(B[j], k / n), A[j].lerp(B[j], (k + 1) / n), A[i].lerp(B[i], (k + 1) / n)]
                m.face(q, 'brick', [(0, 0), (ln, 0), (ln, h / n), (0, h / n)], (.10 + .05 * z0, 0, 0))
    m.box((0, 0, 7.75), (X, Y, UP), (.50, .70, .07), 'brick', bevel=.02)
    m.box((0, 0, 8.38), (X, Y, UP), (.52, .74, .07), 'stone', bevel=.02, add=(.2, 0, 0))
    m.tube((0, -.26, 8.42), (0, -.26, 8.86), .13, .11, 8, 'brick', add=(.45, 0, 0))
    m.tube((0, .26, 8.42), (.03, .27, 8.60), .13, .13, 8, 'brick', add=(.45, 0, 0))
    m.box((.60, 0, .78), (X, Y, UP), (.03, .52, .52), 'steel', add=(1, 0, 0))              # mouth of the hearth: soot
    m.box((.66, 0, 1.40), (X, Y, UP), (.16, .85, .09), 'stone', bevel=.02)
    for sg in (-1, 1):
        m.box((.68, sg * .66, .62), (X, Y, UP), (.10, .12, .70), 'stone', bevel=.02, omit='-z')
    m.box((1.0, 0, .05), (X, Y, UP), (.42, .95, .09), 'stone', bevel=.02, omit='-z')
    m.box((-.95, .15, .85), (X, Y, UP), (.60, .75, .95), 'stone', bevel=.05, omit='-z')      # bread oven on the back
    w = 4.3                                                                       # corner of the parlour: lime outside, wallpaper inside
    t1 = lambda s: max(.7, 4.9 - 4.0 * smooth(1.2, 4.2, s) + .5 * nz((s, 1, seed), 1.3, m.off))  # noqa: E731
    t2 = lambda s: max(.6, 4.9 - 4.1 * smooth(.4, 3.0, s) + .5 * nz((s, 6, seed), 1.3, m.off))  # noqa: E731
    o = Vector((-2.4, 3.4, 0))
    ho = lambda s, z: 1 if abs(s - 1.7) < .45 and 1.0 < z < 2.25 else 0  # noqa: E731
    m.panel(o, -Y, UP, fill([0, 1.25, 2.15, w], .5), fill([-.3, .6, 1.0, 2.25, 3.0, 5.0], .5), 'plaster', .24, 'room', 'brick', t1, ho, jit=.12, seed=2)             # rear wall, wallpaper to the camera
    m.panel(o + X * 3.2, -X, UP, fill([0, 3.2], .5), fill([-.3, .6, 1.8, 3.0, 5.0], .5), 'plaster', .24, 'room', 'brick', lambda s: t2(3.2 - s), None, jit=.12, seed=3)
    for s in (.06, 1.18, 2.22, 3.3):
        m.beam(o + Vector((-.02, -s, .4)), o + Vector((-.02, -s, t1(s) + r.uniform(-.1, .5))), .17, .10, 'timber', up=X, bevel=.01, add=(.25, 0, 0))
    for s in (.12, 1.2, 2.2):
        m.beam(o + Vector((s, .02, .4)), o + Vector((s, .02, t2(s) + r.uniform(-.1, .5))), .17, .10, 'timber', up=Y, bevel=.01, add=(.25, 0, 0))
    m.beam((-2.3, 2.7, 2.7), (-.3, .9, 2.35), .18, .20, 'timber', bevel=.02, add=(.5, 0, 0))     # one floor beam still lies on the breast
    v = Vector((.96, 0, .25)).normalized()
    m.box((1.9, 2.5, .34), (v, Y, v.cross(Y)), (.45, .34, .34), 'steel', bevel=.03)              # the kitchen range, tipped
    m.tube((1.5, 2.5, .7), (.6, 2.2, 1.0), .08, seg=8, band='sheet')
    heap(m, .9, -1.7, 1.8, .75, seed + 2, .15)
    heap(m, -1.6, 1.6, 1.5, .6, seed + 4, .2)
    m.litter([(r.uniform(-2.6, 3.0), r.uniform(-3.4, 3.6), .03) for _ in range(30)], ('brick', 'brick', 'brick', 'timber', 'plaster', 'slate'), 1.2)
    for lo, hi in (((-.62, -1.05, -.2), (.7, 1.05, 2.6)), ((-.45, -.7, 2.6), (.45, .7, 8.5)), ((-1.55, -.6, -.2), (-.6, .9, 1.8)), ((-2.4, 1.4, -.2), (-2.1, 3.4, 2.4)), ((-2.4, 3.1, -.2), (-.6, 3.4, 2.2))):
        m.hull_box(lo, hi)
    return m


def camp_sign(name, seed):
    """Signpost of the camp: two big arrow boards. +X = straight on, the second arm 61 degrees to the right (Unreal +Y). The boards lie slanted, so the arrows can be read from above."""
    m, r = new(name, seed)
    m.beam((0, 0, -.2), (-.05, .04, 3.15), .15, .15, 'timber', bevel=.02)
    for i in range(3):
        a = i * 2.2
        m.box((math.cos(a) * .20, math.sin(a) * .20, .10), m.turn(.3), (.16, .13, .12), 'stone', bevel=.04, omit='-z')

    def arrow(yaw, z, ln, band, side):
        d = Vector((math.cos(yaw), math.sin(yaw), 0))
        n = (UP * .82 + UP.cross(d) * side * .57).normalized()
        u = n.cross(d)
        c = Vector((-.04, .03, z)) + n * .10
        k = [(-.45, -.22), (ln - .55, -.22), (ln - .55, -.52), (ln, 0), (ln - .55, .52), (ln - .55, .22), (-.45, .22), (-.32, 0)]

        def slab(grow, lo, hi, b, add):
            pts = [(x + (grow if x > 0 else -grow) * .8, y * (1 + grow * 2.4)) for x, y in k]
            for off, flip in ((hi, False), (lo, True)):
                for t in ((0, 1, 5), (0, 5, 6, 7), (2, 3, 4)):
                    q, st = [c + d * pts[i][0] + u * pts[i][1] + n * off for i in t], [(pts[i][0], pts[i][1] + .5) for i in t]
                    m.face(q[::-1] if flip else q, b, st[::-1] if flip else st, add)
            for i in range(8):
                p, q = pts[i], pts[(i + 1) % 8]
                w = math.dist(p, q)
                m.face([c + d * a + u * b_ + n * o for (a, b_), o in ((p, lo), (q, lo), (q, hi), (p, hi))], b, [(0, 0), (w, 0), (w, hi - lo), (0, hi - lo)], add)
        slab(.05, 0, .035, 'plank', (.35, 0, 0))
        slab(0, .035, .05, band, (0, 0, .45))
        for x in (.0, .7):
            m.box(c + d * x + n * .055, (d, u, n), (.05, .20, .008), 'steel')
    arrow(0, 2.86, 1.9, 'plank', 1)
    arrow(math.radians(-61), 2.34, 1.7, 'plank', -1)
    m.beam((-.2, .10, 1.2), (.35, -.45, -.05), .08, .08, 'timber', bevel=.01)
    m.hull_box((-.12, -.12, 0), (.12, .12, 3.0))
    return m


PIECES = {'Tall_GableSlate': (gable_slate, 611), 'Tall_GableBarn': (gable_barn, 612), 'Tall_Strut': (strut, 613), 'Tall_PowerMast': (power_mast, 614), 'Tall_Stack': (stack, 615), 'Signpost_Camp': (camp_sign, 616)}


def make(key):
    fn, seed = PIECES[key]
    return fn('SM_VEL_' + key, seed)
