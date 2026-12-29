"""Landmarks of the small places along the roads (vellib, textures of the village). Front = +X. Table PLACES: key -> (builder, arguments)."""
import math
import random

from mathutils import Matrix, Vector

from houses import hay_heap, in_blob, insulator
from props import N_W, new, wheel
from vellib import M, UP, X, Y, clamp, fill, nz, smooth

TAU = 2 * math.pi


def solid(name, seed, **kw):
    """Too heavy for any tank: a plain actor that blocks."""
    m = M(name, seed, N_W, kw.get('soot', 0), kw.get('moss', .05))
    m.info = dict(kind='hut')
    return m, random.Random(seed)


def drum(m, c, prof, band, seg=20, skip=None, inside=False, add=(0, 0, 0), wob=.05):
    """Round wall from (radius, height) steps."""
    P = lambda k, i: Vector(c) + Vector((math.cos(k * TAU / seg), math.sin(k * TAU / seg), 0)) * (prof[i][0] * (1 + wob * nz((k % seg, i * .6, 1), .55, m.off))) + UP * prof[i][1]  # noqa: E731
    for k in range(seg):
        for i in range(len(prof) - 1):
            if skip and skip((k + .5) * TAU / seg, (prof[i][1] + prof[i + 1][1]) / 2):
                continue
            w, z0, z1 = max(prof[i][0], prof[i + 1][0]) * TAU / seg, prof[i][1], prof[i][1] + math.hypot(prof[i + 1][1] - prof[i][1], prof[i + 1][0] - prof[i][0])
            q, st = [P(k, i), P(k + 1, i), P(k + 1, i + 1), P(k, i + 1)], [(k * w, z0), (k * w + w, z0), (k * w + w, z1), (k * w, z1)]
            m.face(q[::-1] if inside else q, band, st[::-1] if inside else st, add)


def heap(m, x, y, r, h, seed, soot=0.0, cell=.55):
    """Low heap of rubble or ash with a ragged rim."""
    f = lambda a, b: h * smooth(1.05, .15, math.hypot(a - x, b - y) / r + .45 * nz((a, b, seed), .55, m.off)) - .03  # noqa: E731
    m.bed(x - r * 1.3, x + r * 1.3, y - r * 1.3, y + r * 1.3, f, seed, cell, -.10, None)


def mound(m, x, y, r, h, band, seed, cell=.36, add=(0, 0, 0)):
    """Soft heap of hay or lime: uneven back, ragged foot; the texture lies flat over it, no umbrella folds."""
    n = max(5, round(2.5 * r / cell))
    rnd = random.Random(seed)
    H = {}
    for i in range(n + 1):
        for j in range(n + 1):
            a, b = x + (i / n - .5) * 2.5 * r + rnd.uniform(-.3, .3) * cell, y + (j / n - .5) * 2.5 * r + rnd.uniform(-.3, .3) * cell
            q = math.hypot(a - x - .18 * r * math.sin(seed), b - y) / r + .30 * nz((a, b, seed), .8 / max(r, .6), m.off)
            H[i, j] = Vector((a, b, h * smooth(1.05, .10, q) ** .85 * (1 + .30 * nz((a, b, seed + 3), 1.6, m.off)) - .05))
    for i in range(n):
        for j in range(n):
            q = [H[i, j], H[i + 1, j], H[i + 1, j + 1], H[i, j + 1]]
            for tri in ((q[0], q[1], q[2]), (q[0], q[2], q[3])) if (i + j) % 2 else ((q[0], q[1], q[3]), (q[1], q[2], q[3])):
                if max(p.z for p in tri) > -.03:
                    m.face(tri, band, [(p.x * .9 + p.z * .4, p.y * .8 + p.z * .5) for p in tri], add)


# ------------------------------------------------------------------------------------------------------------ the places
def shrine(name, seed):
    """Small whitewashed roadside chapel with a steep slate roof, open to the front."""
    m, r = new(name, seed, moss=.06)
    w, d, h = 2.3, 2.0, 2.35
    m.box((0, 0, .10), (X, Y, UP), (d / 2 + .30, w / 2 + .30, .20), 'stone', bevel=.05, omit='-z')
    m.box((d / 2 + .55, 0, .06), (X, Y, UP), (.28, .75, .12), 'stone', bevel=.04, omit='-z')
    arch = lambda s, t: 1 if abs(s - w / 2) < .62 and .55 < t < 1.55 + math.sqrt(max(0, .62 ** 2 - (s - w / 2) ** 2)) else 0  # noqa: E731
    for i, (O, U, ln) in enumerate([(Vector((d / 2, -w / 2, .25)), Y, w), (Vector((d / 2, w / 2, .25)), -X, d), (Vector((-d / 2, w / 2, .25)), -Y, w), (Vector((-d / 2, -w / 2, .25)), X, d)]):
        gable = (lambda s: h + 1.55 * (1 - abs(s - w / 2) / (w / 2))) if i % 2 == 0 else (lambda s: h)
        worn = lambda s, t, i=i: 2 if (t < .5 and nz((s, i, t), 1.3, m.off) > .12) else 0  # noqa: E731
        m.panel(O, U, UP, fill([0, .53, w / 2, w - .53, ln], .27) if i == 0 else fill([0, ln], .4), fill([0, .55, h, h + 1.55], .26), 'stone', .22, 'stone', 'stone', gable, arch if i == 0 else None, out=-.02)
        m.panel(O, U, UP, fill([0, .53, w / 2, w - .53, ln], .27) if i == 0 else fill([0, ln], .4), fill([.3, .55, h, h + 1.55], .26), 'plaster', .02, None, 'plaster', gable,
                (lambda s, t, i=i: arch(s, t) or worn(s, t, i)) if i == 0 else worn, out=.015, jit=.06, add=(0, 0, .04))
    m.box((-.55, 0, .72), (X, Y, UP), (.30, .62, .12), 'stone', bevel=.03)                       # altar slab, cross, jar
    m.beam((-.66, 0, .8), (-.66, 0, 1.95), .10, .08, 'timber', bevel=.01)
    m.beam((-.66, -.36, 1.58), (-.66, .36, 1.58), .09, .08, 'timber', bevel=.01)
    m.tube((-.42, -.34, .84), (-.42, -.34, 1.02), .05, .07, 7, 'glaze')
    m.tube((-.42, .30, .84), (-.42, .30, .98), .07, .06, 8, 'sheet')
    rise, half = 1.55, w / 2
    S = math.hypot(rise, half) + .34
    for sg in (-1, 1):
        V = Vector((0, -sg * half, rise)).normalized()
        U = X if X.cross(V).z > 0 else -X
        o = Vector((-U.x * (d / 2 + .32), sg * half, h + .25)) - V * .34
        lost = [(r.uniform(.4, 2.2), r.uniform(.3, 1.4), .28, .8, 3)] if sg > 0 else []
        m.panel(o, U, V, fill([0, d + .64], .5), fill([0, S], .45), 'boards', .04, 'boards', 'white', out=.02)
        m.panel(o, U, V, fill([0, d + .64], .33), fill([0, S], .33), 'roof', .05, None, 'slate', None, (lambda s, t, q=lost: 2 if in_blob(q, s, t) else 0), out=.075, jit=.07)
    top = h + .25 + rise
    m.beam((-d / 2 - .34, 0, top + .12), (d / 2 + .34, 0, top + .12), .22, .04, 'zinc', bevel=.01)
    m.beam((d / 2 + .1, 0, top + .1), (d / 2 + .1, 0, top + .95), .05, .05, 'iron', bevel=0)
    m.beam((d / 2 + .1, -.24, top + .65), (d / 2 + .1, .24, top + .65), .05, .05, 'iron', bevel=0)
    m.beam((.2, w / 2 + .75, .45), (1.9, w / 2 + .85, .45), .34, .06, 'plank', bevel=.01)          # bench
    for x in (.45, 1.65):
        m.box((x, w / 2 + .80, .2), (X, Y, UP), (.09, .16, .22), 'stone', bevel=.03, omit='-z')
    m.litter([(r.uniform(-1.6, 2.2), r.choice((-1, 1)) * r.uniform(1.5, 2.2), .02) for _ in range(7)], ('slate', 'stone'))
    m.hull_box((-d / 2 - .3, -w / 2 - .3, 0), (d / 2 + .3, w / 2 + .3, .3))
    m.hull_box((-d / 2, -w / 2, .2), (d / 2, w / 2, h + .3))
    m.hulls.append([Vector((x, y, z)) for x in (-d / 2 - .3, d / 2 + .3) for y, z in ((-w / 2 - .2, h + .1), (w / 2 + .2, h + .1), (0, top + .1))])
    return m


def kiln(name, seed):
    """Lime kiln: a squat stone tower with a black mouth below, iron hoops, a loading bridge and a white heap."""
    m, r = solid(name, seed, moss=.10)
    m.fires = [(Vector((2.6, 0, 1.6)), 2.6), (Vector((0, 0, 7.0)), 3.0)]
    mouth = lambda a, z: math.cos(a) > math.cos(.36) and z < 2.3  # noqa: E731
    prof = [(3.55, -.3), (3.50, .5), (3.42, 1.1), (3.34, 1.7), (3.26, 2.3), (3.17, 3.0), (3.08, 3.8), (3.0, 4.6), (2.93, 5.4), (2.88, 6.2)]
    drum(m, (0, 0, 0), prof, 'stone', 22, mouth)
    drum(m, (0, 0, 0), [(3.05, 6.2), (3.05, 6.6)], 'stone', 22, lambda a, z: math.cos(a - 2.2) > .72)            # rim, broken on one side
    drum(m, (0, 0, 0), [(2.88, 6.2), (3.05, 6.2)], 'stone', 22, inside=True)
    drum(m, (0, 0, 0), [(3.05, 6.55), (2.2, 6.5)], 'stone', 22, lambda a, z: math.cos(a - 2.2) > .72, add=(.3, 0, 0))
    drum(m, (0, 0, 0), [(1.7, 4.2), (1.9, 5.2), (2.25, 6.5)], 'brick', 22, inside=True, add=(.85, 0, 0), wob=.02)
    m.face([Vector((math.cos(k * TAU / 12) * 1.75, math.sin(k * TAU / 12) * 1.75, 4.25)) for k in range(12)], 'rubble', [(math.cos(k * TAU / 12) * 1.7, math.sin(k * TAU / 12) * 1.7) for k in range(12)], (.8, 0, 0))
    for z in (2.75, 4.2, 5.7):                                                      # iron hoops
        R = 3.55 - z * .108 + .05
        for k in range(22):
            a, b = [Vector((math.cos(q * TAU / 22), math.sin(q * TAU / 22), 0)) * R + UP * z for q in (k, k + 1)]
            m.beam(a, b, .05, .16, 'iron', bevel=0, omit='+x-x')
    a = .36
    j = [Vector((math.cos(q) * 3.45, math.sin(q) * 3.45, 0)) for q in (-a, a)]
    k = [Vector((1.5, q.y * .6, 0)) for q in j]
    for p, q, n in ((j[0], k[0], 1), (k[0], k[1], 1), (k[1], j[1], 1)):            # the vault inside the mouth
        for z in (0, .8, 1.6):
            ln = (q - p).length
            m.face([p + UP * z, q + UP * z, q + UP * (z + .8), p + UP * (z + .8)][::-1], 'brick', [(0, z), (ln, z), (ln, z + .8), (0, z + .8)][::-1], (.8, 0, 0))
    m.face([j[0] + UP * 2.3, j[1] + UP * 2.3, k[1] + UP * 2.0, k[0] + UP * 2.0], 'brick', [(0, 0), (2, 0), (2, .8), (0, .8)], (.9, 0, 0))
    m.box((3.42, 0, 2.5), (X, Y, UP), (.32, 1.62, .26), 'stone', bevel=.05)
    for sg in (-1, 1):
        m.box((3.42, sg * 1.42, 1.15), (X, Y, UP), (.30, .24, 1.2), 'stone', bevel=.05)
    for i in range(3):                                                             # buttresses
        q = 1.35 + i * 1.15
        d = Vector((math.cos(q), math.sin(q), 0))
        m.box(d * 3.55 + UP * 1.2, (d, UP.cross(d), UP), (.42, .42, 1.4), 'stone', bevel=.08, omit='-z')
    for y in (-.45, .45):                                                          # loading bridge to the slope behind
        m.beam((-2.6, y, 6.45), (-8.2, y * 1.2, 3.1), .20, .24, 'timber', bevel=.02)
    for i in range(17):
        t = (i + .5) / 17
        if i in (6, 7, 12):
            continue
        m.box((-2.6 - 5.6 * t, r.uniform(-.06, .06), 6.62 - 3.35 * t), (Vector((-.858, 0, -.513)), -Y, Vector((-.858, 0, -.513)).cross(-Y)), (.14, .72, .025), 'plank')
    for x, z in ((-5.0, 4.9), (-7.9, 3.2)):
        for y in (-.55, .55):
            m.beam((x, y, z), (x - .1, y * 1.5, -.1), .18, .18, 'timber', bevel=.02)
        m.beam((x, -.6, z * .45), (x, .65, z * .8), .10, .10, 'timber', bevel=.01)
    mound(m, 4.9, 3.3, 2.1, 1.45, 'plaster', seed)                 # burnt lime, set hard in the rain
    mound(m, 6.4, 1.4, 1.0, .5, 'plaster', seed + 3, .30, (0, 0, .25))
    heap(m, 4.6, -3.4, 1.9, 1.0, seed + 5)
    m.litter([(r.uniform(3.6, 7), r.uniform(-4, 4), .02) for _ in range(16)], ('stone', 'stone', 'brick', 'timber'), 1.3)
    m.hulls.append([Vector((math.cos(q * TAU / 8) * R, math.sin(q * TAU / 8) * R, z)) for q in range(8) for R, z in ((3.6, -.2), (3.05, 6.6))])
    m.hulls.append([Vector((x, y, z + q)) for x, z in ((-2.6, 6.4), (-8.2, 3.0)) for y in (-.7, .7) for q in (0, .25)])
    return m


def waggon(name, seed):
    """Ladder waggon with a lost wheel, half its grey hay on the ground."""
    m, r = new(name, seed)
    q = Matrix.Rotation(.24, 3, 'X') @ Matrix.Rotation(.10, 3, 'Y')
    T = lambda p: q @ Vector(p) + UP * .60  # noqa: E731
    f, s, u = q @ X, q @ Y, q @ UP
    wheel(m, T((1.55, -.78, .02)), s, .55, 10, .10, band='red')
    wheel(m, T((1.55, .78, .02)), s, .55, 10, .10, band='red')
    wheel(m, T((-1.45, .78, .06)), s, .66, 10, .10, band='red')
    wheel(m, (-2.1, -2.0, .07), (.10, .06, 1), .66, 10, .10, 3, band='red')
    for x in (1.55, -1.45):
        m.beam(T((x, -.85, 0)), T((x, .85, 0)), .11, .13, 'timber', up=u, bevel=.012)
    m.beam(T((-2.3, 0, .05)), T((2.3, 0, .05)), .12, .12, 'timber', up=u, bevel=.012)
    m.beam(T((2.1, 0, 0)), Vector((4.9, .55, .08)), .10, .10, 'log', bevel=.012)
    for i in range(5):
        m.box(T((0, -.46 + i * .23, .20)), (f, s, u), (2.25, .105, .016), 'plank')
    for sg in (-1, 1):                                                             # the ladders that give it the name
        lean = lambda x, t, sg=sg: T((x, sg * (.55 + .42 * t), .25 + .95 * t))  # noqa: E731
        for t in (0, 1):
            m.beam(lean(-2.35, t), lean(2.35, t), .10, .09, 'plank', up=u, bevel=.01)
        for i in range(11):
            if sg < 0 and i in (3, 4, 8):
                continue
            m.beam(lean(-2.2 + i * .44, 0), lean(-2.2 + i * .44, 1), .07, .06, 'plank', up=f, bevel=0)
    i0 = len(m.V)
    mound(m, .9, .0, .85, .62, 'hay', seed, .28)
    for g in range(i0, len(m.V)):
        m.V[g] = T(m.V[g] + UP * .22)
    mound(m, -.4, -2.3, 1.3, .55, 'hay', seed + 2)
    mound(m, 1.3, -2.5, .9, .4, 'hay', seed + 4, .3, (.1, 0, .3))
    mound(m, -3.0, -.4, .8, .3, 'hay', seed + 6, .3, (0, .2, .1))
    m.beam((2.5, -1.5, .05), (3.3, -2.9, .05), .05, .05, 'log', bevel=.01)            # a fork left behind
    m.hull_box((-2.4, -1.0, 0), (2.4, 1.0, 1.7))
    return m


def hay_barn(name, seed):
    """Rutenberg: four tall poles, a pyramid roof that slides on them, the old hay below."""
    m, r = new(name, seed)
    a, H = 2.75, 6.9
    for i, (x, y) in enumerate(((a, -a), (a, a), (-a, a), (-a, -a))):
        l = Vector((r.uniform(-.12, .12), r.uniform(-.12, .12), 0))
        m.tube((x, y, -.2), Vector((x, y, H)) + l, .15, .11, 8, 'log')
        m.box((x, y, .1), (X, Y, UP), (.26, .26, .18), 'stone', bevel=.05, omit='-z')
        for k in range(5):
            m.beam(Vector((x, y, 4.3 + k * .5)) + l * .7, Vector((x * 1.09, y * 1.09, 4.3 + k * .5)) + l * .7, .03, .03, 'steel', bevel=0)
    tilt = Matrix.Rotation(.09, 3, 'X') @ Matrix.Rotation(-.05, 3, 'Y')
    b, z0, z1 = a + .75, 3.9, 6.1
    c = [tilt @ Vector((x, y, 0)) + UP * z0 for x, y in ((b, -b), (b, b), (-b, b), (-b, -b))]
    tip = UP * z1 + Vector((.05, .1, 0))
    for i in range(4):
        p, q = c[i], c[(i + 1) % 4]
        U = (q - p).normalized()
        mid = (p + q) / 2
        V = (tip - mid).normalized()
        L, S = (q - p).length, (tip - mid).length
        top = lambda s, L=L, S=S: S * (1 - abs(s - L / 2) / (L / 2)) + .02  # noqa: E731
        bare = [(L * .66, S * .30, .85, 1.1, 2), (L * .3, S * .2, .5, 1.2, 5)] if i in (0, 1) else [(L * .4, S * .3, .6, 1.3, 1)]
        m.panel(p, U, V, fill([0, L / 2, L], .55), fill([0, S], .5), 'boards', .035, 'boards', 'timber', top, lambda s, t, q=bare[:1], i=i: 2 if i == 0 and in_blob(q, s, t, .62) else 0, jit=.1)
        m.panel(p, U, V, fill([0, L / 2, L], .45), fill([0, S], .45), 'hay' if i != 2 else 'felt', .16, None, 'hay' if i != 2 else 'felt', lambda s, f=top: max(.01, f(s) - .04), lambda s, t, q=bare: 2 if in_blob(q, s, t) else 0, out=.12, jit=.18, add=((.05, .62, 0), (.22, .40, 0), (0, 0, 0), (.10, .80, 0))[i])
        m.beam(p, q, .13, .15, 'timber', bevel=.012)
        m.beam(p, tip, .11, .13, 'timber', bevel=.01)
    m.box(tip + UP * .08, (X, Y, UP), (.34, .34, .06), 'zinc', bevel=.02)
    hay_heap(m, -.35, .35, 2.55, 2.9, seed, z0=-.05, rings=7, seg=15)
    mound(m, 2.6, -1.9, 1.7, 1.05, 'hay', seed + 2)
    mound(m, 4.0, .9, 1.0, .35, 'hay', seed + 3, .3, (.1, 0, .3))
    for y in (-.22, .22):                                                          # ladder against the stack
        m.beam((3.1, y - 1.2, 0), (1.3, y - .8, 3.7), .06, .07, 'log', bevel=.01)
    for i in range(9):
        t = (i + .7) / 9.5
        o = Vector((3.1 - 1.8 * t, -1.2 + .4 * t, 3.7 * t))
        m.beam(o - Y * .24, o + Y * .24, .04, .04, 'log', bevel=0)
    m.hulls.append([Vector((math.cos(q * TAU / 6) * R - .3, math.sin(q * TAU / 6) * R + .3, z)) for q in range(6) for R, z in ((2.4, 0), (1.2, 2.7))])
    m.hulls.append(c + [tip])
    for x, y in ((a, -a), (a, a), (-a, a), (-a, -a)):
        m.hull_box((x - .15, y - .15, 0), (x + .15, y + .15, 4))
    return m


def trough(name, seed):
    """Two long stone troughs below a hand pump, on worn slabs."""
    m, r = new(name, seed, moss=.12)
    for (x, y, ln, dz) in ((0, -1.45, 2.6, 0), (.12, 1.55, 2.8, -.06)):
        w, h, t = .52, .74 + dz, .13
        for sg in (-1, 1):
            m.box((x + sg * (w - t / 2), y, h / 2), (X, Y, UP), (t / 2 + .02, ln / 2, h / 2), 'concrete', bevel=.03, omit='-z')
            m.box((x, y + sg * (ln / 2 - t / 2), h / 2), (X, Y, UP), (w, t / 2 + .02, h / 2 - .01), 'concrete', bevel=.03, omit='-z')
        m.face([(x - w + t, y - ln / 2 + t, h - .24), (x + w - t, y - ln / 2 + t, h - .24), (x + w - t, y + ln / 2 - t, h - .24), (x - w + t, y + ln / 2 - t, h - .24)], 'glass', [(0, 0), (0, .16), (ln, .16), (ln, 0)], (.25, 0, 0))
    m.box((-.05, .05, .42), (X, Y, UP), (.34, .34, .48), 'concrete', bevel=.06, omit='-z')
    m.tube((-.05, .05, .85), (-.05, .05, 2.05), .10, .085, 10, 'iron')
    m.tube((-.05, .05, 2.05), (-.05, .05, 2.22), .13, .04, 10, 'iron')
    m.beam((-.05, .05, 1.95), (-.75, .30, 1.25), .05, .05, 'iron', bevel=.01)
    m.tube((-.02, .0, 1.35), (.10, -.55, 1.12), .045, .04, 8, 'iron')
    for i in range(34):                                                            # worn slabs round it
        x, y = r.uniform(-1.4, 2.2), r.uniform(-3.4, 3.5)
        m.box((x, y, .015), m.turn(.03), (r.uniform(.25, .45), r.uniform(.2, .34), .045), 'stone', omit='-z', bevel=.03, add=(r.uniform(0, .3), 0, r.uniform(-.1, .3)))
    m.hull_box((-.55, -2.8, 0), (.65, -.15, .75))
    m.hull_box((-.45, .1, 0), (.75, 3.0, .7))
    m.hull_box((-.35, -.3, 0), (.3, .4, 2.0))
    return m


def shepherd(name, seed):
    """Shepherd's hut: a boarded box on four iron wheels, a barrel roof of patched sheet, the drawbar on the ground."""
    m, r = new(name, seed)
    w, d, z0, h = 3.4, 1.9, .82, 1.75                                              # w along Y
    for x in (-.72, .72):
        for y in (-1.15, 1.15):
            wheel(m, (x * 1.32, y, .42), X, .42, 8, .09)
        m.beam((x * 1.0, -w / 2 - .1, .72), (x, w / 2 + .1, .72), .13, .16, 'timber', bevel=.015)
    for y in (-1.15, 1.15):
        m.beam((-.98, y, .42), (.98, y, .42), .09, .09, 'iron', bevel=.01)
    door, win = (lambda s, t: 1 if 2.05 < s < 2.8 and t < 1.6 else 0), (lambda s, t: 1 if .7 < s < 1.35 and .75 < t < 1.3 else 0)
    H = lambda q: h + .52 * math.sqrt(max(0, 1 - (q / (d / 2)) ** 2))  # noqa: E731
    m.panel((d / 2, -w / 2, z0), Y, UP, fill([0, .7, 1.35, 2.05, 2.8, w], .5), fill([0, .75, 1.3, 1.6, h], .45), 'boards', .035, 'boards', 'timber', None, lambda s, t: door(s, t) or win(s, t))
    m.panel((-d / 2, w / 2, z0), -Y, UP, fill([0, w], .5), fill([0, h], .45), 'green', .035, 'boards', 'timber', None, lambda s, t: 2 if t < .4 and 1.2 < s < 1.9 else 0)
    m.panel((d / 2, w / 2, z0), -X, UP, fill([0, d], .24), fill([0, h + .52], .4), 'boards', .035, 'boards', 'timber', lambda s: H(s - d / 2))
    m.panel((-d / 2, -w / 2, z0), X, UP, fill([0, d], .24), fill([0, h + .52], .4), 'boards', .035, 'boards', 'timber', lambda s: H(s - d / 2))
    m.box((0, 0, z0), (X, Y, UP), (d / 2, w / 2, .04), 'plank')
    for y in (-w / 2, w / 2):
        for x in (-d / 2, d / 2):
            m.beam((x, y, z0 - .1), (x, y, z0 + h), .10, .10, 'timber', bevel=.012)
    n, R = 9, d / 2 + .16                                                          # barrel roof, one sheet gone
    pts = [(math.cos(math.pi * i / n) * R, z0 + h - .06 + .62 * math.sin(math.pi * i / n)) for i in range(n + 1)]
    ys = fill([-w / 2 - .25, w / 2 + .25], .65)
    s = 0
    for i in range(n):
        (x0, a), (x1, b) = pts[i], pts[i + 1]
        l = math.hypot(x1 - x0, b - a)
        for k, (p, q) in enumerate(zip(ys, ys[1:])):
            gone = i in (2, 3) and k == 2
            band = 'boards' if gone else 'sheet' if (k + i // 3) % 5 else 'felt'
            e = -.03 if gone else 0
            P = [Vector((x0, p, a + e)), Vector((x0, q, a + e)), Vector((x1, q, b + e)), Vector((x1, p, b + e))]
            m.face(P, band, [(p, s % .3), (q, s % .3), (q, s % .3 + min(l, .2)), (p, s % .3 + min(l, .2))])
            m.face([v - UP * .03 for v in P][::-1], 'boards', [(p, s), (q, s), (q, s + l), (p, s + l)][::-1])
        s += l
    m.tube((-.35, -1.0, z0 + h + .3), (-.35, -1.0, z0 + h + 1.25), .075, .075, 9, 'sheet')
    m.tube((-.35, -1.0, z0 + h + 1.25), (-.35, -1.0, z0 + h + 1.42), .15, .02, 9, 'sheet')
    hx = Vector((d / 2 + .03, -w / 2 + 2.05, z0 + .05))                             # door open, steps
    a = Vector((.93, -.36, 0)).normalized()
    for i in range(4):
        m.box(hx + a * (.095 + .19 * i) + UP * .78, (a, UP, a.cross(UP)), (.09, .76, .014), 'plank')
    for i in range(3):
        m.box((d / 2 + .30 + i * .28, .72, .62 - i * .24), (X, Y, UP), (.15, .40, .03), 'plank', bevel=.008)
    m.beam((d / 2 + .15, .38, .74), (d / 2 + 1.0, .38, .0), .05, .10, 'timber', bevel=.008)
    m.beam((d / 2 + .15, 1.06, .74), (d / 2 + 1.0, 1.06, .0), .05, .10, 'timber', bevel=.008)
    m.beam((0, w / 2, .55), (.3, w / 2 + 2.3, .07), .11, .11, 'log', bevel=.012)
    m.hull_box((-d / 2, -w / 2, 0), (d / 2, w / 2, z0 + h + .5))
    return m


def log_pile(name, seed):
    """Felled spruce, stacked between stakes; the pale cut ends look to the front."""
    m, r = new(name, seed)
    m.info = dict(kind='prop')
    rows, z = (7, 6, 5, 3), 0
    for k, n in enumerate(rows):
        for i in range(n):
            R = r.uniform(.21, .29)
            y = (i - (n - 1) / 2) * .58 + r.uniform(-.03, .03)
            L0, L1 = 2.9 + r.uniform(-.25, .35), -2.9 + r.uniform(-.35, .25)
            c = .27 + k * .47
            t = r.uniform(-.03, .03)
            m.tube((L1, y - t, c), (L0, y + t, c + .02), R, R * .88, 9, 'log')
            for x, sg, q in ((L0, 1, R * .88), (L1, -1, R)):                     # saw cuts
                m.tube((x, y + (t if sg > 0 else -t), c + (.02 if sg > 0 else 0)), (x + sg * .012, y + (t if sg > 0 else -t), c + (.02 if sg > 0 else 0)), q * .90, q * .90, 9, 'plank')
    for x in (-1.9, 1.9):
        for sg in (-1, 1):
            m.beam((x, sg * 2.22, -.1), (x, sg * 2.45, 1.9), .10, .10, 'log', bevel=.012)
    m.hulls.append([Vector((x, y, z)) for x in (-2.9, 2.9) for y, z in ((-2.1, 0), (2.1, 0), (-1.0, 1.95), (1.0, 1.95))])
    return m


def saw_place(name, seed):
    """Sawing trestle with a trunk half cut, sawn boards on bearers, bark and chips."""
    m, r = new(name, seed)
    for x in (-1.1, 1.1):
        for y in (-1, 1):
            m.beam((x, y * .62, 0), (x, -y * .22, 1.15), .10, .10, 'timber', bevel=.012)
        m.beam((x, -.38, .42), (x, .38, .42), .08, .08, 'timber', bevel=.01)
    m.tube((-2.3, .02, 1.04), (.55, .02, 1.02), .24, .22, 10, 'log')
    m.tube((.55, .02, 1.02), (.565, .02, 1.02), .20, .20, 10, 'plank')
    m.tube((.62, .02, 1.02), (2.0, .02, 1.0), .22, .21, 10, 'log')
    m.beam((.59, -1.05, 1.32), (.59, 1.05, 1.26), .012, .17, 'steel', bevel=0)      # the big two-man saw still in the cut
    for y in (-1.05, 1.05):
        m.beam((.59, y, 1.2), (.59, y, 1.55), .04, .04, 'timber', bevel=.008)
    for k in range(3):
        for i in range(5):
            if k == 2 and i in (0, 3):
                continue
            m.box((.1 + r.uniform(-.1, .1), 2.0 + i * .27, .14 + k * .09), (X, Y, UP), (1.9, .12, .03), 'plank', bevel=.006)
    for x in (-1.3, 1.4):
        m.beam((x, 1.8, .06), (x, 3.3, .06), .10, .10, 'timber', bevel=.01)
    m.tube((-1.9, -2.2, .24), (1.7, -1.7, .22), .24, .21, 9, 'log')
    m.tube((1.7, -1.7, .22), (1.712, -1.698, .22), .19, .19, 9, 'plank')
    mound(m, .6, -.1, 1.1, .16, 'hay', seed, .3)                          # sawdust, grey by now
    m.litter([(r.uniform(-2.4, 2.4), r.uniform(-2.8, 3.4), .02) for _ in range(22)], ('timber',), .8)
    m.hull_box((-2.3, -.5, 0), (2.0, .5, 1.3))
    m.hull_box((-1.8, 1.85, 0), (2.0, 3.25, .4))
    return m


def lorry(name, seed):
    """Burnt three-ton lorry on its rims, nose down beside the road, ash and glass round it."""
    m, r = new(name, seed, soot=.16, moss=-.10)
    m.fires = [(Vector((-1.4, 0, 1.0)), 2.6), (Vector((1.9, 0, 1.1)), 1.7)]
    q = Matrix.Rotation(.10, 3, 'X') @ Matrix.Rotation(.055, 3, 'Y')
    i0, h0 = len(m.V), len(m.hulls)
    for y in (-.42, .42):
        m.beam((-3.0, y, .72), (2.95, y, .72), .09, .17, 'steel', bevel=0)
    for x in (-2.7, -1.6, -.4, .8, 2.0):
        m.beam((x, -.42, .72), (x, .42, .72), .08, .12, 'steel', bevel=0)
    for x, ys in ((2.15, (-.86, .86)), (-1.75, (-.98, -.72, .72, .98))):
        m.beam((x, -.9, .42), (x, .9, .42), .11, .11, 'steel', bevel=.01)
        for y in ys:
            if x > 0 and y > 0:
                continue
            m.tube((x, y - .09, .40), (x, y + .09, .40), .37, .37, 14, 'steel', caps=False)
            m.tube((x, y - .02, .40), (x, y + .02, .40), .35, .35, 14, 'sheet')
            m.tube((x, y - .11, .40), (x, y + .11, .40), .11, .11, 8, 'steel')
    # cab
    c0, c1, w, z0, z1, z2 = .35, 1.55, .98, .85, 1.55, 2.25
    side = lambda s, t: 1 if .22 < s < .95 and t > z1 - z0 + .05 and t < z2 - z0 - .10 else 0  # noqa: E731
    gone = lambda s, t: 2 if s > .55 and t < .75 else side(s, t)  # noqa: E731
    m.panel((c1, w, z0), -X, UP, fill([0, .22, .95, c1 - c0], .3), fill([0, z1 - z0 + .05, z2 - z0 - .1, z2 - z0], .35), 'sheet', .02, 'sheet', 'steel', None, side)
    m.panel((c0, -w, z0), X, UP, fill([0, .22, .95, c1 - c0], .3), fill([0, z1 - z0 + .05, z2 - z0 - .1, z2 - z0], .35), 'sheet', .02, 'sheet', 'steel', None, gone)
    m.panel((c0, w, z0), -Y, UP, fill([0, 2 * w], .4), fill([0, z2 - z0], .35), 'sheet', .02, 'sheet', 'steel', None, lambda s, t: 1 if .6 < s < 1.36 and .8 < t < 1.2 else 0)
    m.panel((c1, -w, z0), Y, UP, fill([0, .12, .93, 1.03, 2 * w - .12, 2 * w], .4), fill([0, .7, 1.25, z2 - z0], .35), 'sheet', .02, 'sheet', 'steel', None, lambda s, t: 1 if .7 < t < 1.25 and .12 < s < 2 * w - .12 and not .93 < s < 1.03 else 0)
    m.panel((c0 - .05, -w - .04, z2), X, Y, fill([0, c1 - c0 + .2], .35), fill([0, 2 * w + .08], .35), 'sheet', .02, 'sheet', 'steel', None, lambda s, t: 2 if math.hypot(s - .75, t - 1.3) < .42 else 0, warp=lambda s, t: -.10 * math.sin(clamp(t, 0, 2) / 2 * 3.14))
    m.box((.75, -.1, 1.15), (X, Y, UP), (.22, .75, .06), 'steel', bevel=.02)       # springs of the seat, wheel
    for k in range(10):
        a, b = k * TAU / 10, (k + 1) * TAU / 10
        g = lambda t: Vector((1.12 - .10 * math.sin(t), .45 + .22 * math.cos(t), 1.42 + .20 * math.sin(t)))  # noqa: E731
        m.beam(g(a), g(b), .025, .025, 'steel', bevel=0)
    # bonnet, one flap thrown open, bare engine
    m.box((2.15, 0, 1.02), (X, Y, UP), (.55, .26, .30), 'steel', bevel=.05)
    for k in range(4):
        m.tube((1.8 + k * .22, .05, 1.3), (1.8 + k * .22, .05, 1.42), .05, .05, 6, 'steel')
    m.panel((1.55, -.52, .85), X, UP, fill([0, 1.2], .4), fill([0, .55], .3), 'sheet', .02, 'sheet', 'steel', lambda s: .55 - .08 * s)
    m.panel((2.75, .52, .85), -X, UP, fill([0, 1.2], .4), fill([0, .55], .3), 'sheet', .02, 'sheet', 'steel', lambda s: .46 + .08 * s, lambda s, t: 2 if s > .8 and t > .3 else 0)
    m.panel((1.55, -.53, 1.40), X, Vector((0, .97, .22)).normalized(), fill([0, 1.2], .4), fill([0, .54], .27), 'sheet', .02, 'sheet', 'steel')
    m.panel((1.55, .53, 1.42), X, Vector((0, .35, .93)).normalized(), fill([0, 1.2], .4), fill([0, .54], .27), 'sheet', .02, 'sheet', 'steel')
    for y in (-.48, -.24, 0, .24, .48):
        m.beam((2.78, y, .75), (2.76, y, 1.38), .05, .05, 'steel', bevel=0)
    m.beam((2.77, -.55, 1.38), (2.77, .55, 1.38), .06, .06, 'steel', bevel=.01)
    m.beam((3.0, -.98, .62), (3.02, .80, .55), .05, .16, 'steel', bevel=.01)
    for y in (-.82, .82):                                                         # wings and lamps
        for k in range(5):
            a, b = math.pi * (.08 + .17 * k), math.pi * (.08 + .17 * (k + 1))
            g = lambda t, y=y: Vector((2.15 + .55 * math.cos(t), y, .48 + .50 * math.sin(t)))  # noqa: E731
            m.beam(g(a), g(b), .34, .025, 'sheet', bevel=0)
        m.tube((2.72, y * .82, 1.02), (2.88, y * .82, 1.01), .06, .12, 9, 'steel')
    # bed: charred bearers, hoops of the cover
    for i in range(9):
        y = -.92 + i * .23
        if i in (3, 4, 7):
            m.box((-2.55, y, .92), (X, Y, UP), (r.uniform(.3, .55), .10, .018), 'plank', add=(.45, 0, 0))
        else:
            m.box((-1.42 + r.uniform(-.1, .1), y, .92), (X, Y, UP), (1.6, .10, .018), 'plank', add=(.40, 0, 0))
    for x in (-2.9, -1.4, .1):
        m.beam((x, -1.02, .85), (x, 1.02, .85), .09, .10, 'timber', bevel=.01, add=(.4, 0, 0))
    m.panel((.12, 1.05, .92), -X, UP, fill([0, 3.0], .5), fill([0, .5], .25), 'boards', .03, 'boards', 'timber', None, lambda s, t: 2 if 1.1 < s < 2.3 and t > .2 else 0, add=(.45, 0, 0))
    for i, x in enumerate((-2.85, -1.85, -.85, .05)):
        g = lambda t, x=x, i=i: Vector((x + (.35 * math.sin(t) if i == 1 else 0), 1.03 * math.cos(t), .95 + (1.35 if i != 2 else .95) * math.sin(t) ** .7))  # noqa: E731
        for k in range(8):
            if i == 2 and k in (4, 5):
                continue
            m.beam(g(math.pi * k / 8), g(math.pi * (k + 1) / 8), .045, .045, 'steel', bevel=0)
    m.hull_box((-3.0, -1.05, .5), (.2, 1.05, 1.4))
    m.hull_box((.3, -1.0, .4), (1.6, 1.0, 2.25))
    m.hull_box((1.5, -.95, .2), (3.0, .95, 1.45))
    for g in range(i0, len(m.V)):
        m.V[g] = q @ (m.V[g] - UP * .06)
    m.hulls[h0:] = [[q @ p for p in h] for h in m.hulls[h0:]]
    m.fires = [(Vector((-.6, 0, 0)), 5.0)]
    heap(m, -.5, 0, 3.6, .09, seed + 3, cell=.6)
    m.litter([(r.uniform(-4, 4), r.choice((-1, 1)) * r.uniform(1.2, 2.6), .02) for _ in range(14)], ('timber', 'zinc', 'timber'), .9)
    return m


def load(name, seed):
    """What fell from the lorry: crates, a burst one with its insulators, drums, a coil of cable."""
    m, r = new(name, seed)

    def crate(p, yaw, tip, w=.62, d=.42, h=.40, lid=True):
        R = Matrix.Rotation(yaw, 3, 'Z') @ Matrix.Rotation(tip, 3, 'X')
        a, b, c = R @ X, R @ Y, R @ UP
        o = Vector(p)
        for sg in (-1, 1):
            for k in range(2):
                m.box(o + b * sg * d + c * (h * (.48 + 1.0 * k)), (a, c, a.cross(c)), (w, h * .47, .013), 'plank')
                m.box(o + a * sg * w + c * (h * (.48 + 1.0 * k)), (b, c, b.cross(c)), (d, h * .47, .013), 'plank')
            for e in (-1, 1):
                m.beam(o + a * sg * (w - .04) + b * e * (d + .02), o + a * sg * (w - .04) + b * e * (d + .02) + c * 2 * h, .08, .03, 'timber', up=b, bevel=0)
        m.box(o + c * .02, (a, b, c), (w, d, .015), 'plank')
        if lid:
            for k in range(4):
                m.box(o + c * (2 * h) + b * (k - 1.5) * d * .5, (a, b, c), (w + .02, d * .235, .014), 'plank')
        return o, a, b, c
    crate((0, 0, 0), .3, 0)
    crate((.15, .05, .82), -.15, .0, .55, .40, .30)
    crate((-1.5, 1.2, 0), 1.2, 0)
    crate((1.5, -1.0, .40), -.5, 1.45, lid=False)
    for _ in range(11):                                                           # insulators of the line that was never repaired
        i0 = len(m.V)
        insulator(m, Vector((0, 0, 0)), 1.5, 'porcelain')
        R, p = Matrix.Rotation(r.uniform(0, 6), 3, 'Z') @ Matrix.Rotation(r.uniform(.9, 1.6), 3, 'X'), Vector((1.7 + r.uniform(-.2, 1.5), -1.4 + r.uniform(-1.2, .6), .09))
        for g in range(i0, len(m.V)):
            m.V[g] = p + R @ m.V[g]
    for p, ax, band in (((-1.2, -1.2, 0), UP, 'olive'), ((-2.1, -.5, .30), Vector((.6, .8, 0)), 'red'), ((-.6, -1.9, 0), UP, 'sheet')):
        p, ax = Vector(p), Vector(ax).normalized()
        if ax.z < .5:
            p = p - ax * .44
        m.tube(p, p + ax * .88, .30, .30, 14, band)
        for z in (.03, .30, .58, .85):
            m.tube(p + ax * (z - .015), p + ax * (z + .015), .315, .315, 14, 'steel', caps=False)
    for k in range(4):                                                            # cable on the ground, ring over ring
        R = .55 - .03 * k
        pts = [Vector((.2 + R * math.cos(t * TAU / 14) + .05 * k, 1.9 + R * math.sin(t * TAU / 14), .05 + .06 * k)) for t in range(15)]
        m.wire(pts, .032, 'rope', 5)
    m.hull_box((-.7, -.55, 0), (.8, .6, 1.4))
    m.hull_box((-2.4, -2.2, 0), (-.3, -.2, .85))
    m.hull_box((-2.1, .6, 0), (-.9, 1.9, .8))
    m.hull_box((.9, -1.6, 0), (2.1, -.4, .8))
    return m


def pit_frame(name, seed):
    """Head frame of a small lead ore pit: timber tower with two rope wheels, back struts, winding shed, tipped tub and waste heap."""
    m, r = solid(name, seed)
    H, b, t = 10.4, 1.75, 1.15
    legs = [(1, -1), (1, 1), (-1, 1), (-1, -1)]
    P = lambda q, z: Vector((legs[q][0] * (b + (t - b) * z / H), legs[q][1] * (b + (t - b) * z / H), z))  # noqa: E731
    lv = [0, 2.6, 5.2, 7.8, H]
    for q in range(4):
        m.beam(P(q, -.2), P(q, H), .30, .30, 'timber', bevel=.03)
        m.box(P(q, .15), (X, Y, UP), (.38, .38, .28), 'concrete', bevel=.05, omit='-z')
        for k, (a, c) in enumerate(zip(lv, lv[1:])):
            e = (q + 1) % 4
            m.beam(P(q, c), P(e, c), .20, .22, 'timber', bevel=.015)
            if not (k == 0 and q == 0):
                m.beam(P(q, a + .1), P(e, c - .1), .14, .14, 'timber', bevel=.01)
            if not (k == 2 and q == 1) and not (k == 0 and q == 0):
                m.beam(P(e, a + .1), P(q, c - .1), .14, .14, 'timber', bevel=.01)
            m.box(P(q, c), (X, Y, UP), (.21, .21, .16), 'steel', bevel=.01)
    for sg in (-1, 1):                                                           # long back struts towards the winding shed
        a, c = Vector((-6.6, sg * 1.75, -.1)), Vector((-1.0, sg * .95, H - .1))
        m.beam(a, c, .30, .32, 'timber', bevel=.03)
        m.box(a + UP * .25, (X, Y, UP), (.42, .42, .3), 'concrete', bevel=.05, omit='-z')
        m.beam(P(2 if sg > 0 else 3, 5.2), a + (c - a) * .52, .16, .16, 'timber', bevel=.01)
    for z in (.30, .58, .82):
        a = [Vector((-6.6 + 5.6 * z, sg * (1.75 - .8 * z), -.1 + H * z)) for sg in (-1, 1)]
        m.beam(a[0], a[1], .18, .18, 'timber', bevel=.01)
    m.box((0, 0, H + .08), (X, Y, UP), (1.75, 1.75, .05), 'plank', omit='')
    for i in range(9):
        m.box((-1.6 + .4 * i, 0, H + .15), (X, Y, UP), (.18, 1.8, .025), 'plank')
    for sg in (-1, 1):                                                           # the wheels: the sign of a pit, seen from any height
        wheel(m, (-.05, sg * .62, H + 1.75), Y, 1.75, 8, .24, band='pale')
        for y in (sg * .62 - .3, sg * .62 + .3):
            m.beam((-.75, y, H + .15), (-.05, y, H + 1.8), .13, .13, 'timber', bevel=.01)
            m.beam((.65, y, H + .15), (-.05, y, H + 1.8), .13, .13, 'timber', bevel=.01)
        m.beam((-.05, sg * .62 - .42, H + 1.75), (-.05, sg * .62 + .42, H + 1.75), .10, .10, 'iron', bevel=.01)
    for i in range(4):                                                           # rail of the platform
        a, c = [Vector((legs[q][0] * 1.7, legs[q][1] * 1.7, H + .1)) for q in (i, (i + 1) % 4)]
        for g in range(3):
            p = a + (c - a) * g / 3
            m.beam(p, p + UP * 1.0, .05, .05, 'steel', bevel=0)
        if i != 1:
            m.beam(a + UP, c + UP, .05, .05, 'steel', bevel=0)
        m.beam(a + UP * .55, c + UP * .55, .04, .04, 'steel', bevel=0)
    m.wire([(1.55, -.62, H + 1.75), (1.45, -.60, 5), (1.35, -.55, .8)], .03, 'steel', 5)
    m.wire([(1.55, .62, H + 1.7), (1.5, .66, 7.2), (1.75, .9, 5.9), (1.5, 1.05, 4.9)], .03, 'steel', 5)      # torn
    m.wire([(-1.1, -.62, H + 2.95), (-8.6, -.4, 1.9)], .03, 'steel', 5)
    for (O, U) in ((Vector((1.5, -1.5, 0)), Y), (Vector((1.5, 1.5, 0)), -X), (Vector((-1.5, 1.5, 0)), -Y), (Vector((-1.5, -1.5, 0)), X)):      # collar
        m.panel(O, U, UP, fill([0, 3], .75), fill([0, 1.05], .5), 'boards', .05, 'boards', 'timber', None, (lambda s, tt: 1 if .9 < s < 2.1 else 0) if U.y > .5 else None)
    m.box((0, 0, .12), (X, Y, UP), (1.45, 1.45, .05), 'plank', add=(.35, 0, 0))
    # winding shed
    cx, w, d, z1, z2 = -9.6, 4.4, 3.4, 2.5, 3.9
    W = [(Vector((cx + d / 2, -w / 2, 0)), Y, w), (Vector((cx + d / 2, w / 2, 0)), -X, d), (Vector((cx - d / 2, w / 2, 0)), -Y, w), (Vector((cx - d / 2, -w / 2, 0)), X, d)]
    for i, (O, U, ln) in enumerate(W):
        top = (lambda s: z1) if i % 2 == 0 else (lambda s: z1 + (z2 - z1) * (1 - abs(s - d / 2) / (d / 2)))
        cut = (lambda s, tt: 1 if (1.5 < s < 2.9 and .9 < tt < 2.2) else 0) if i == 0 else (lambda s, tt: 1 if .5 < s < 1.5 and tt < 2.0 else 0) if i == 1 else (lambda s, tt: 2 if s > 2.8 and tt < 1.1 else 0) if i == 2 else None
        m.panel(O, U, UP, fill([0, .5, 1.5, 2.9, ln / 2, ln], .7), fill([-.1, .9, 2.0, 2.2, z1, z2], .6), 'brick' if i == 3 else 'boards', .06, 'boards', 'timber', top, cut)
    for sg in (-1, 1):
        V = Vector((-sg * d / 2, 0, z2 - z1)).normalized()
        U = Y if Y.cross(V).z > 0 else -Y
        S = math.hypot(d / 2, z2 - z1) + .35
        o = Vector((cx + sg * d / 2, -U.y * (w / 2 + .3), z1)) - V * .35
        m.panel(o, U, V, fill([0, w + .6], .6), fill([0, S], .55), 'boards', .03, 'boards', 'timber', out=.02)
        m.panel(o, U, V, fill([0, w + .6], .5), fill([0, S], .48), 'sheet', .01, None, 'sheet', None, lambda s, tt, sg=sg: 2 if sg > 0 and 1.0 < s < 2.2 and tt > .9 else 0, out=.06, jit=.05)
    m.tube((cx - .7, 1.4, 3.0), (cx - .7, 1.4, 5.6), .17, .15, 10, 'sheet')
    # stub of rail, tub, waste
    for y in (2.6, 3.2):
        m.beam((-2.4, y, .10), (4.6, y + .3, .10), .06, .09, 'steel', bevel=0)
    for i in range(10):
        m.beam((-2.1 + i * .72, 2.35 + i * .03, .04), (-2.1 + i * .72, 3.5 + i * .03, .04), .16, .10, 'timber', bevel=.01)
    R = Matrix.Rotation(1.15, 3, 'X')
    o = Vector((3.2, 4.4, .42))
    for (a, cc, n) in ((X, 1.0, 0), (-X, 1.0, 0)):
        m.box(o + R @ (a * .62), (R @ Y, R @ UP, R @ X), (.40, .36, .02), 'steel')
    for sg in (-1, 1):
        m.box(o + R @ (Y * sg * .40), (R @ X, R @ UP, R @ (X.cross(UP))), (.62, .36, .02), 'steel')
    m.box(o + R @ (UP * -.36), (R @ X, R @ Y, R @ UP), (.62, .40, .025), 'steel')
    for x in (-.35, .35):
        for y in (-.32, .32):
            p = o + R @ Vector((x, y, -.50))
            m.tube(p - (R @ Y) * .04, p + (R @ Y) * .04, .15, .15, 9, 'steel')
    heap(m, 5.4, -3.6, 3.1, 1.7, seed + 7)
    m.litter([(r.uniform(2, 7), r.uniform(-6.5, 5.2), .02) for _ in range(20)], ('stone', 'stone', 'timber'), 1.3)
    m.hull_box((-1.8, -1.8, 0), (1.8, 1.8, 1.1))
    for q in range(4):
        m.hulls.append([P(q, z) + Vector((dx, dy, 0)) for z in (0, H) for dx in (-.16, .16) for dy in (-.16, .16)])
    m.hull_box((-1.7, -1.7, H - .2), (1.7, 1.7, H + 3.2))
    m.hull_box((cx - d / 2, -w / 2, 0), (cx + d / 2, w / 2, z2 - .4))
    return m


def flags(name, seed, ln=6.0, w=1.25, yard=False):
    """Worn slabs in the grass: a path of 6 m along Y, or the paved place before a house door. No collision, everything drives over it."""
    m, r = new(name, seed, moss=.10)
    m.info = dict(kind='ground')
    y = -ln / 2
    while y < ln / 2:
        row = r.uniform(.42, .68)
        bend = 0 if yard else .32 * math.sin((y / ln + .5) * TAU)
        x = -w / 2 + r.uniform(-.15, .15)
        while x < w / 2:
            wide = r.uniform(.40, .85)
            edge = max(abs(x + wide / 2) / (w / 2), abs(y) / (ln / 2) if yard else 0)
            if r.random() > (.05 + .75 * smooth(.62, 1.05, edge + .25 * nz((x, y, seed), .6, m.off)) if yard else .14):
                a = r.uniform(-.09, .09)
                ax = Vector((math.cos(a), math.sin(a), r.uniform(-.02, .02))).normalized()
                by = UP.cross(ax).normalized()
                m.box((x + wide / 2 + bend, y + row / 2, r.uniform(-.005, .02)), (ax, by, ax.cross(by)), (wide / 2 - .025, row / 2 - .025, .045), 'stone', omit='-z', bevel=.022, add=(r.uniform(-.1, .35), r.uniform(-.1, .3), r.uniform(-.2, .3)))
            x += wide
        y += row
    return m


def window(m, o, u, v, w=.82, h=1.06, lost=()):
    """Loose window: white frame, cross bars, four panes; lost panes are holes."""
    o, u, v = Vector(o), Vector(u).normalized(), Vector(v).normalized()
    n = u.cross(v)
    for a, b in (((0, 0), (w, 0)), ((0, h), (w, h)), ((0, 0), (0, h)), ((w, 0), (w, h))):
        m.beam(o + u * a[0] + v * a[1], o + u * b[0] + v * b[1], .085, .05, 'white', up=n, bevel=.008)
    m.beam(o + u * w / 2, o + u * w / 2 + v * h, .05, .04, 'white', up=n, bevel=0)
    m.beam(o + v * h * .55, o + v * h * .55 + u * w, .05, .04, 'white', up=n, bevel=0)
    for i, (x, y, a, b) in enumerate(((.25, .275, .42, .48), (.75, .275, .42, .48), (.25, .775, .42, .38), (.75, .775, .42, .38))):
        if i not in lost:
            m.plate(o + u * w * x + v * h * y, (u, v, n), w * a, h * b, 'glass', t=.008)


def stove_cart(name, seed):
    """Farm cart on its way to the false works: stove pipes for chimneys, old windows, a hand lamp somebody hung on the stake."""
    m, r = new(name, seed)
    for x, R in ((1.0, .42), (-1.05, .50)):
        for sg in (-1, 1):
            wheel(m, (x, sg * .80, R), Y, R, 10, .07)
        m.beam((x, -.86, R), (x, .86, R), .10, .12, 'timber', bevel=.012)
        m.box((x, 0, (R + .70) / 2), (X, Y, UP), (.09, .42, (.70 - R) / 2), 'timber', bevel=.01)
    m.beam((-1.6, 0, .58), (1.5, 0, .55), .11, .11, 'timber', bevel=.012)
    m.beam((1.2, 0, .45), (3.0, .35, .10), .09, .09, 'log', bevel=.012)                  # drawbar on the ground, with its cross handle
    m.beam((2.93, .02, .12), (3.04, .68, .12), .06, .06, 'log', bevel=.01)
    for i in range(6):
        m.box((r.uniform(-.05, .05), -.575 + i * .23, .75), (X, Y, UP), (1.62, .108, .02), 'plank', add=(0, r.uniform(0, .15), r.uniform(0, .3)))
    for sg in (-1, 1):
        m.box((0, sg * .72, .90), (X, UP, X.cross(UP)), (1.60, .11, .015), 'plank')
        for x in (-1.45, -.5, .5, 1.45):
            m.beam((x, sg * .74, .62), (x, sg * .80, 1.22), .06, .05, 'timber', up=X, bevel=0)

    def pipe(p, q, R, band, add=(0, 0, 0)):
        p, q = Vector(p), Vector(q)
        ax = (q - p).normalized()
        m.tube(p, q, R, R, 12, band, caps=False, add=add)
        m.tube(q, p, R * .90, R * .90, 12, 'steel', caps=False, add=(.8, 0, 0))              # the dark inside
        for s in (.02, .5, .98):                                                          # seams where two lengths are pushed together
            c = p.lerp(q, s)
            m.tube(c - ax * .025, c + ax * .025, R * 1.09, R * 1.09, 12, 'steel', caps=False, add=add)
    R = .145
    rows = [(-.55, 0, 'zinc', 1.30), (-.25, 0, 'sheet', 1.62), (.05, 0, 'steel', 1.42), (-.40, 1, 'steel', 1.70), (-.10, 1, 'zinc', 1.36), (-.26, 2, 'sheet', 1.52)]
    for y, k, band, ln in rows:
        s, z = r.uniform(-.35, .10), .78 + R + k * .255
        pipe((s - ln, y, z), (s + ln, y + r.uniform(-.03, .03), z), R, band, (r.uniform(0, .5), 0, r.uniform(0, .3)))
    for x in (-.75, .70):                                                                 # rope over the pipes
        m.wire([Vector((x, y, z)) for y, z in ((-.76, .88), (-.70, 1.16), (-.44, 1.48), (-.24, 1.62), (-.04, 1.50), (.22, 1.14), (.28, .80))], .018, 'rope', 5)
    lean = Vector((0, .20, 1))
    for i, (x, lost) in enumerate(((-1.42, (1,)), (-.50, ()), (.42, (0, 3)))):              # windows stand along the other side
        window(m, (x, .36 + .03 * i, .80), X, lean, lost=lost)
    window(m, (-1.05, .46, .80), X, lean, .82, .98, (2,))
    window(m, (.72, -1.62, .05), Vector((1, -.25, 0)), Vector((.22, .95, .10)), lost=(3,))      # one on the ground, one against the wheel
    window(m, (-1.9, -1.05, .02), Vector((.95, -.12, 0)), Vector((.02, .16, 1)), lost=(0, 1))
    pipe((-.7, -1.95, .13), (.45, -1.45, .13), .13, 'sheet')                              # a length with its elbow, laid out ready
    pipe((.45, -1.45, .13), (.62, -1.36, .42), .13, 'zinc')
    for i in range(3):
        m.beam((-2.2 + .05 * i, 1.15 + i * .17, .04), (.5 + r.uniform(-.3, .2), 1.35 + i * .19, .04 + .01 * i), .15, .035, 'boards', bevel=0)
    top = Vector((1.52, -.80, 2.05))                                                       # stake with an arm; the lamp hangs in front of the load
    m.beam((1.45, -.76, .50), top, .07, .06, 'timber', up=X, bevel=.008)
    m.beam(top + Vector((-.08, 0, -.10)), top + Vector((.42, -.05, -.02)), .05, .045, 'timber', bevel=0)
    c = top + Vector((.38, -.05, -.42))
    m.wire([c + UP * .34, c + UP * .22], .008, 'steel', 4)
    m.tube(c + UP * .13, c + UP * .23, .085, .03, 9, 'sheet')
    m.tube(c - UP * .13, c - UP * .06, .085, .075, 9, 'sheet')
    for a in range(3):
        d = Vector((math.cos(a * TAU / 3), math.sin(a * TAU / 3), 0)) * .075
        m.beam(c + d - UP * .07, c + d + UP * .14, .012, .012, 'steel', bevel=0)
    m.info['lamp'] = [round(v * 100, 1) for v in c]
    m.hull_box((-1.7, -.9, 0), (1.7, .9, 1.55))
    return m


def lamp_glass(name, seed):
    """The burning part of the hand lamp; its material glows."""
    m = M(name, seed)
    m.info = dict(kind='part')
    m.tube((0, 0, -.065), (0, 0, .02), .050, .062, 9, 'hay')
    m.tube((0, 0, .02), (0, 0, .13), .062, .035, 9, 'hay')
    return m


def line_repair(name, seed):
    """What the repair party of the telegraph left: a cable drum, a ladder, a box of insulators."""
    m, r = new(name, seed)
    c, ax = Vector((0, 0, .82)), Vector((.25, 1, .04)).normalized()
    m.tube(c - ax * .42, c + ax * .42, .50, .50, 14, 'rope', caps=False)
    for k in range(9):
        q = c + ax * (-.36 + .09 * k)
        m.tube(q - ax * .02, q + ax * .02, .53, .53, 14, 'steel' if k % 3 else 'rope', caps=False)
    for sg in (-1, 1):
        m.tube(c + ax * sg * .42, c + ax * sg * .49, .84, .84, 16, 'plank')
        m.tube(c + ax * sg * .49, c + ax * sg * .52, .16, .16, 8, 'steel')
        for g in range(3):
            d = (Matrix.Rotation(g * TAU / 6 + .3, 3, ax) @ UP) * .76
            m.beam(c + ax * sg * .505 - d, c + ax * sg * .505 + d, .12, .03, 'plank', up=ax, bevel=0)
    pts = [c + Vector((.48, .1, -.1)), c + Vector((.80, .2, -.55)), Vector((1.3, .3, .05))]                     # loose cable in loops
    pts += [Vector((1.3 + .115 * k + .55 * math.sin(k * .62), .3 + .62 * (1 - math.cos(k * .62)) * (1 if k < 11 else .8), .04 + (.03 if k % 10 > 7 else 0))) for k in range(1, 23)]
    m.wire(pts, .034, 'rope', 5)
    a, b = Vector((-.9, -2.1, .06)), Vector((3.2, -1.4, .10))                              # ladder in the grass
    s = (b - a).normalized().cross(UP) * .23
    for sg in (-1, 1):
        m.beam(a + s * sg, b + s * sg, .08, .06, 'plank', bevel=.008)
    for k in range(12):
        q = a.lerp(b, (k + .6) / 12.2)
        m.beam(q - s, q + s, .05, .04, 'plank', bevel=0)
    o = Vector((-1.5, .9, .22))                                                            # open box, the insulators half taken out
    for u, v, l, d in ((X, Y, .50, .33), (Y, X, .33, .50)):
        for sg in (-1, 1):
            m.box(o + v * sg * d, (u, UP, u.cross(UP)), (l, .20, .015), 'plank')
    m.box(o - UP * .18, (X, Y, UP), (.50, .33, .015), 'plank')
    for k in range(15):
        i0 = len(m.V)
        insulator(m, Vector((0, 0, 0)), 1.6, 'porcelain')
        inside = k < 7
        R = Matrix.Rotation(r.uniform(0, 6), 3, 'Z') @ Matrix.Rotation(r.uniform(0, .5) if inside else r.uniform(1.1, 1.6), 3, 'X')
        p = o + Vector((r.uniform(-.36, .36), r.uniform(-.2, .2), -.10)) if inside else Vector((-1.6 + r.uniform(-.9, 1.2), .1 + r.uniform(-1.0, .3), .09))
        for g in range(i0, len(m.V)):
            m.V[g] = p + R @ m.V[g]
    m.hull_box((-.85, -.6, 0), (.85, .6, 1.6))
    return m


PLACES = {'LineRepair': (line_repair, dict(seed=533)), 'StoveCart': (stove_cart, dict(seed=531)), 'HandLamp': (lamp_glass, dict(seed=532)),
          'Shrine': (shrine, dict(seed=501)), 'Kiln': (kiln, dict(seed=502)), 'HayWaggon': (waggon, dict(seed=503)), 'HayBarn': (hay_barn, dict(seed=504)), 'Trough': (trough, dict(seed=505)),
          'ShepherdHut': (shepherd, dict(seed=506)), 'LogPile': (log_pile, dict(seed=507)), 'SawPlace': (saw_place, dict(seed=508)), 'BurntLorry': (lorry, dict(seed=509)), 'LorryLoad': (load, dict(seed=510)),
          'HeadFrame': (pit_frame, dict(seed=511)), 'Flags_Path_A': (flags, dict(seed=521)), 'Flags_Path_B': (flags, dict(seed=522)), 'Flags_Yard': (flags, dict(seed=523, ln=7.0, w=4.6, yard=True))}


def make(key):
    fn, kw = PLACES[key]
    return fn('SM_VEL_' + key, **dict(kw))
