"""Round 7 (Blender 4.0, background): three dead oaks and six groups of torn paving, one for each hole in the road, stone by stone on terrain's height.
    blender -b --factory-startup -P gen_extra7.py   -> V:/RR_Velbert/heath/fbx7/, extra7.json, V:/RR_Velbert/blender/heath/extra7.blend
Oaks: pivot on the ground under the stem. Break_*: pivot in the middle of the hole at height 0, +X points away from the road axis; every piece lies in the half x > 0 or on the lip."""
import json
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

sys.dont_write_bytecode = True
HERE = 'D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath/'
sys.path.insert(0, HERE)


def load(name, stop):
    s = open(HERE + name, encoding='utf-8').read()
    g = {'__name__': name, '__file__': HERE + name}
    exec(compile(s[:s.index(stop)], name, 'exec'), g)
    return g


GT, G6 = load('gen_trees.py', '\ndef hull('), load('gen_walls6.py', '\ndef main():')
gw, Tree, OUT, UP = GT['gw'], GT['Tree'], GT['OUT'], Vector((0, 0, 1))
CHAR, SILVER, BARK = GT['CHAR'], GT['SILVER'], GT['BARK']


def limb(t, p, d, ln, R, lev, col):
    """Crooked limb: bends at every joint, carries two or three more, the last ones end thin or broken."""
    r = t.r
    n = (5, 4, 3, 2)[lev]
    pts, q, e = [p], p, d.normalized()
    for i in range(n):
        side = Vector((r.gauss(0, 1), r.gauss(0, 1), r.gauss(0, 0.7)))
        e = (e + side * (0.26, 0.32, 0.34, 0.3)[lev] + UP * (0.10 if lev < 2 else -0.06)).normalized()
        q = q + e * ln / n * r.uniform(0.8, 1.2)
        pts.append(q)
    dead = lev < 3 and r.random() < (0.12, 0.2, 0.16)[lev]                    # broken off short
    if dead:
        pts = pts[:max(3, n - 1)]
        n = len(pts) - 1
    end = (0.55, 0.45, 0.38, 0.22)[lev]
    rad = [R * (1 - (1 - end) * i / n) for i in range(n + 1)]
    t.tube(pts, rad, col, (8, 6, 4, 3)[lev], rough=(0.07, 0.05, 0.0, 0.0)[lev], tip='broken' if dead or lev < 1 else None, moss=0.03)
    if lev == 3:
        return
    kids = r.choice((2, 3, 3)) if lev < 2 else r.choice((1, 2, 2, 3))
    for k in range(kids):
        f = r.uniform(0.45, 1.0) if k else (0.97 if not dead else 0.8)
        g = f * n
        j = min(n - 1, int(g))
        at, Rk = pts[j].lerp(pts[j + 1], g - j), rad[j] + (rad[j + 1] - rad[j]) * (g - j)
        ax = (pts[j + 1] - pts[j]).normalized()
        w = ax.orthogonal().normalized()
        w.rotate(Matrix.Rotation(r.uniform(0, 6.28), 3, ax))
        a = math.radians(r.uniform(24, 62))
        limb(t, at - ax * Rk * 0.4, ax * math.cos(a) + w * math.sin(a), ln * r.uniform(0.52, 0.78), Rk * r.uniform(0.62, 0.85), lev + 1, col)


def oak(h, R, lean, limbs, spread, col):
    def fn(t):
        r = t.r
        p, q = t.stem(h, R, lean, 0.25, 0.72, n=5)
        t.tube(p, q, col, 13, 1.25, rough=0.10, tip='broken', moss=0.22, spin=0.05)
        top = p[-1]
        a0 = r.uniform(0, 6.28)
        for i in range(limbs):
            a = a0 + 2 * math.pi * i / limbs + r.uniform(-0.45, 0.45)
            up = math.radians(r.uniform(28, 62))
            f = r.uniform(0.0, 0.32) if i else 0.0
            at = top.lerp(p[-3], f) - UP * 0.15
            limb(t, at, Vector((math.cos(a) * math.cos(up), math.sin(a) * math.cos(up), math.sin(up))), spread * r.uniform(0.75, 1.15), R * r.uniform(0.40, 0.62), 0, SILVER)
        t.hulls = [[Vector((math.cos(k * math.pi / 3) * R * 1.25, math.sin(k * math.pi / 3) * R * 1.25, z)) for k in range(6) for z in (-0.2, h)]]
    return fn


class Heap(Tree):
    """Stones on the wall sheet; borrows the slab of the rims."""
    bend, W, box, u0 = 0, 1.0, 0.9, 0.0
    slab = G6['Wall6'].slab

    def place(self, x, d, z):
        return Vector((x, d, z))


HOLES = {1: ((-13959, -23468), (-14322, -23700)), 2: ((-15425, -8573), (-14995, -8564)), 3: ((-11296, 3940), (-11631, 4209)), 4: ((-8355, 17056), (-7925, 17047)), 5: ((20693, 5370), (21113, 5461)), 6: ((25141, -14364), (25339, -13983))}
H = np.load('V:/RR_Velbert/terrain/gen_r7/height.npy').astype(float)


def ground(hole, a, d):
    """Terrain's height (m) d metres from the middle of the hole, a = angle from the direction away from the road axis."""
    (x, y), (ax, ay) = HOLES[hole]
    f = math.atan2(y - ay, x - ax) + a
    p, q = (50400 - x - 100 * d * math.cos(f)) / 100, (y + 100 * d * math.sin(f) + 50400) / 100
    i, j = int(p), int(q)
    u, v = p - i, q - j
    return float((H[i, j] * (1 - u) + H[i + 1, j] * u) * (1 - v) + (H[i, j + 1] * (1 - u) + H[i + 1, j + 1] * u) * v) / 100


def broken(count, kerbs, ring, seed, hole):
    lip = lambda d, a: ground(hole, a, d)      # noqa: E731

    def fn(t):
        r = t.r = random.Random(seed)
        spots = []
        for i in range(count):                                             # tipped slabs: they lean away from the blast, the inner edge up
            for _ in range(60):
                a, d = r.uniform(-1.35, 1.35), r.uniform(2.95, 4.5)
                L = r.choice((0.45, 0.6, 0.8, 1.0, 1.2)) * r.uniform(0.9, 1.1)
                if all(math.hypot(d * math.cos(a) - x, d * math.sin(a) - y) > (L + m) * 0.42 for x, y, m in spots):
                    break
            spots.append((d * math.cos(a), d * math.sin(a), L))
            D, T = L * r.uniform(0.6, 0.95), r.uniform(0.14, 0.24)
            t.box = r.uniform(0.88, 0.98)
            tip = r.choice((r.uniform(0.15, 0.5), r.uniform(0.5, 0.95), r.uniform(-0.1, 0.1)))
            k0 = len(t.v)
            t.slab(0, 0, 0, (L, D, T), tip, 0)
            low = min(p.z for p in t.v[k0:])
            yaw = a - math.pi / 2 + r.uniform(-0.5, 0.5)                       # the slab's low side (+y) looks away from the hole
            M = Matrix.Translation((d * math.cos(a), d * math.sin(a), lip(d, a) - low - T * r.uniform(0.35, 0.7) - 0.02)) @ Matrix.Rotation(yaw, 4, 'Z')
            t.tilt(k0, M)
            if L > 0.62:
                ps = t.v[k0:]
                lo, hi = [min(p[i] for p in ps) for i in range(3)], [max(p[i] for p in ps) for i in range(3)]
                t.hulls.append([Vector((x, y, z)) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])])
        for i in range(kerbs):                                             # kerb stones thrown about, long and square
            a, d = r.uniform(-1.4, 1.4), r.uniform(3.2, 4.8)
            t.box = 0.99
            k0 = len(t.v)
            t.slab(0, 0, 0, (r.uniform(0.7, 0.95), 0.24, 0.26), r.uniform(-0.5, 0.5), 0)
            t.tilt(k0, Matrix.Translation((d * math.cos(a), d * math.sin(a), lip(d, a) + r.uniform(0.02, 0.12))) @ Matrix.Rotation(r.uniform(0, 6.28), 4, 'Z') @ Matrix.Rotation(r.uniform(-0.3, 0.3), 4, 'Y'))
        for i in range(12):                                                # setts and splinters
            a, d = r.uniform(-1.5, 1.5), r.uniform(2.9, 4.8)
            s = r.uniform(0.13, 0.30)
            gw.rock(t, Vector((d * math.cos(a), d * math.sin(a), lip(d, a) - 0.03)), (s * r.uniform(1, 1.4), s, s * r.uniform(0.6, 0.9)), 0.3, moss=r.uniform(0.05, 0.4), shade=0.95)
        if ring:                                                             # torn drain pipe, half in the earth
            a = r.uniform(-0.7, 0.7)
            k0, n, w = len(t.v), 16, 0.62
            Ro, Ri = 0.46, 0.37
            miss = {3, 4, 5}
            P = lambda k, R, x: Vector((x + 0.05 * math.sin(5 * (k % n) + (x > 0) * 2), math.cos(2 * math.pi * k / n) * R, math.sin(2 * math.pi * k / n) * R))      # noqa: E731
            U = lambda k, x: (0.1 + k * 0.018, 0.715 + 0.04 * x)               # noqa: E731   the smooth grey siltstone bed
            for k in range(n):
                if k in miss:
                    continue
                j, c = k + 1, [(0.95, 0.25, 0.05, 1.0)] * 4
                t.quad([P(k, Ro, -w), P(k, Ro, w), P(j, Ro, w), P(j, Ro, -w)][::-1], [U(k, -1), U(k, 1), U(j, 1), U(j, -1)][::-1], c)
                t.quad([P(k, Ri, -w), P(k, Ri, w), P(j, Ri, w), P(j, Ri, -w)], [U(k, -1), U(k, 1), U(j, 1), U(j, -1)], [(0.45, 0.3, 0.1, 1.0)] * 4)
                for x in (-w, w):
                    f, u = [P(k, Ro, x), P(j, Ro, x), P(j, Ri, x), P(k, Ri, x)], [U(k, 0), U(j, 0), U(j, 1), U(k, 1)]
                    t.quad(f if x > 0 else f[::-1], u if x > 0 else u[::-1], c)
            for k, inv in ((3, False), (6, True)):                             # broken edges
                f = [P(k, Ro, -w), P(k, Ro, w), P(k, Ri, w), P(k, Ri, -w)]
                t.quad(f[::-1] if inv else f, [(0.3, 0.70), (0.42, 0.70), (0.42, 0.71), (0.3, 0.71)], [(0.9, 0.1, 0, 1)] * 4)
            t.tilt(k0, Matrix.Translation((3.5 * math.cos(a), 3.5 * math.sin(a), lip(3.5, a) + 0.20)) @ Matrix.Rotation(a + 0.9, 4, 'Z') @ Matrix.Rotation(0.14, 4, 'Y'))
            c = Vector((3.5 * math.cos(a), 3.5 * math.sin(a), lip(3.5, a) + 0.2))
            t.hulls.append([c + Vector((x, y, z)) for x in (-0.6, 0.6) for y in (-0.6, 0.6) for z in (-0.4, 0.35)])
    return fn


T = {'Tree_Oak_a': (oak(4.6, 0.52, 3, 4, 4.6, lambda i: BARK if i < 6 else SILVER), 'MI_VEL_Wood'), 'Tree_Oak_b': (oak(3.6, 0.60, 7, 5, 4.3, lambda i: BARK if i < 5 else SILVER), 'MI_VEL_Wood'),
     'Tree_Oak_c': (oak(5.8, 0.46, 5, 3, 4.4, lambda i: CHAR if i < 6 else SILVER), 'MI_VEL_Wood'),
     **{'Break_%d' % n: (broken(c, k, ring, 70 + n, n), 'MI_VEL_StrataA') for n, c, k, ring in ((1, 7, 3, True), (2, 6, 4, False), (3, 8, 2, False), (4, 5, 5, False), (5, 7, 3, False), (6, 6, 3, True))}}


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mats = {n: bpy.data.materials.new(n) for n in ('MI_VEL_Wood', 'MI_VEL_StrataA')}
    out = {}
    os.makedirs(OUT + 'fbx7', exist_ok=True)
    for name, (fn, mat) in T.items():
        t = (Heap if 'Break' in name else Tree)(name)
        fn(t)
        t.shade()
        me = gw.to_mesh('SM_VEL_' + name, t.v, t.f, t.uv, t.col, mi=t.mi, angle=50 if 'Oak' in name else 35)
        me.materials.append(mats[mat])
        me.use_fake_user = True
        out[me.name] = dict(gw.info(me, t.hulls), real=sum(len(p.vertices) - 2 for p in me.polygons))
        gw.export(me.name, me, t.hulls, OUT + 'fbx7/')
        print('EXTRA7', name, out[me.name]['real'], out[me.name]['hulls'], out[me.name]['min'], out[me.name]['max'], flush=True)
    json.dump(out, open(OUT + 'extra7.json', 'w'), indent=1)
    for m in mats.values():
        m.use_fake_user = True
    bpy.ops.wm.save_as_mainfile(filepath='V:/RR_Velbert/blender/heath/extra7.blend')


main()
