"""Burnt spruce hill (Blender 4.0, background): stumps, snags, fallen trunks, root plates on the wood sheet.
    blender -b --factory-startup -P gen_trees.py   -> V:/RR_Velbert/heath/fbx/SM_VEL_Tree_*.fbx, trees.json, V:/RR_Velbert/blender/heath/trees.blend
Frame: Unreal axes, metres; pivot on the ground under the stem. Vertex colour as in gen_walls.py (R shade, G moss, B 0, A 1)."""
import json
import math
import os
import random
import sys

import bpy
from mathutils import Matrix, Vector

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_walls as gw  # noqa: E402

OUT = gw.OUT
CHAR, SILVER, BARK, END = 0, 1, 2, 3
UP = Vector((0, 0, 1))


class Tree(gw.Wall):
    def __init__(self, name):
        self.name, self.r = name, random.Random('t' + name)
        self.v, self.f, self.uv, self.col, self.hulls, self.mi, self.slot = [], [], [], [], [], [], 0
        self.v0 = self.r.random()

    def tube(self, pts, rad, col, sides=10, flare=0.0, rough=0.06, tip=None, moss=0.05, spin=0.0):
        """col: sheet column, or a function of the ring's index. flare: root swelling at the first rings. tip: 'cut', 'char', 'broken' or None."""
        r = self.r
        n = len(pts)
        ph, lob = [r.uniform(0, 6.28) for _ in range(4)], r.choice([4, 5, 6])
        rings, ln = [], [0.0]
        a = None
        for i, p in enumerate(pts):
            d = (pts[min(n - 1, i + 1)] - pts[max(0, i - 1)]).normalized()
            a = d.orthogonal().normalized() if a is None else (a - d * a.dot(d)).normalized()
            b = d.cross(a)
            if i:
                ln.append(ln[-1] + (p - pts[i - 1]).length)
            ring = []
            for k in range(sides):
                t = 2 * math.pi * k / sides + spin * i
                h = ln[-1]
                f = 1 + flare * math.exp(-h / 0.28) * (0.45 + 0.55 * math.cos(lob * t + ph[0])) + rough * (math.sin(3 * t + ph[1] + h) + r.uniform(-0.6, 0.6))
                ring.append(p + (a * math.cos(t) + b * math.sin(t)) * rad[i] * f)
            rings.append(ring)
        c = col if callable(col) else (lambda i: col)
        for i in range(n - 1):
            k0 = c(i)
            for k in range(sides):
                j = (k + 1) % sides
                u0, u1 = [k0 * 0.25 + 0.004 + 0.242 * q / sides for q in (k, k + 1)]
                w0, w1 = self.v0 - ln[i] / 3.2, self.v0 - ln[i + 1] / 3.2
                m = [min(1, moss + 0.3 * math.exp(-ln[q] / 0.5)) for q in (i, i, i + 1, i + 1)]
                self.quad([rings[i][k], rings[i][j], rings[i + 1][j], rings[i + 1][k]], [(u0, w0), (u1, w0), (u1, w1), (u0, w1)], [(1, q, 0, 1) for q in m])
        if tip in ('cut', 'char'):
            q = rings[-1]
            mid = sum(q, Vector()) / sides
            d = (pts[-1] - pts[-2]).normalized()
            y = 0.88 if tip == 'cut' else 0.63
            uv = [(0.875 + 0.115 * math.cos(2 * math.pi * k / sides), y + 0.115 * math.sin(2 * math.pi * k / sides)) for k in range(sides)]
            for k in range(sides):
                j = (k + 1) % sides
                self.quad([q[k], q[j], mid + d * 0.015], [uv[k], uv[j], (0.875, y)], [(1, 0.1, 0, 1)] * 3)
        elif tip == 'broken':
            q, d = rings[-1], (pts[-1] - pts[-2]).normalized()
            mid, R = sum(q, Vector()) / sides, rad[-1]
            lean = r.uniform(0, 6.28)
            top = [p + d * R * (0.5 + 1.6 * r.random() + 1.3 * (1 + math.cos(2 * math.pi * k / sides + lean))) * 0.7 - (p - mid) * r.uniform(0.05, 0.3) for k, p in enumerate(q)]
            for k in range(sides):
                j = (k + 1) % sides
                h = (q[k] + q[j]) / 2
                u = c(n - 2) * 0.25 + 0.004 + 0.242 * k / sides
                v = self.v0 - ln[-1] / 3.2
                self.quad([q[k], q[j], top[k]], [(u, v), (u + 0.242 / sides, v), (u, v - 0.1)], [(1, moss, 0, 1)] * 3)
                w = [0.76 + 0.23 * k / sides, 0.76 + 0.23 * (k + 1) / sides]
                self.quad([top[k], q[j], mid + d * R * 0.2], [(w[0], 0.45), (w[1], 0.30), ((w[0] + w[1]) / 2, 0.10)], [(0.9, 0, 0, 1)] * 3)
                self.quad([top[k], mid + d * R * 0.2, q[k]], [(w[0], 0.45), ((w[0] + w[1]) / 2, 0.10), (w[0], 0.30)], [(0.9, 0, 0, 1)] * 3)
                del h
        return rings

    def stem(self, h, R, lean=0.0, bow=0.0, top=0.45, n=None, yaw=None):
        """Points and radii of a standing stem from 25 cm below the ground."""
        yaw = self.r.uniform(0, 6.28) if yaw is None else yaw
        d = Vector((math.cos(yaw), math.sin(yaw), 0))
        n = n or max(4, round(h / 0.9))
        hs = [-0.25, 0.0, 0.18, 0.45] + [0.45 + (h - 0.45) * (i / n) for i in range(1, n + 1)] if h > 0.8 else [-0.2, 0.0, h * 0.35, h]
        pts = [UP * q + d * (math.tan(math.radians(lean)) * max(q, 0) + bow * (max(q, 0) / h) ** 2) + Vector((self.r.uniform(-1, 1), self.r.uniform(-1, 1), 0)) * 0.02 for q in hs]
        return pts, [R * (1 - (1 - top) * max(0, q) / h) for q in hs]

    def branches(self, pts, rad, n, lo, hi, length, col, droop=0.35, stub=0.3):
        """Bare whorl branches between the shares lo and hi of the stem; stub = share that is broken short."""
        r = self.r
        for i in range(n):
            f = lo + (hi - lo) * (i + r.random()) / n
            q = f * (len(pts) - 1)
            j = min(len(pts) - 2, int(q))
            p, R = pts[j].lerp(pts[j + 1], q - j), rad[j] + (rad[j + 1] - rad[j]) * (q - j)
            a = i * 2.4 + r.uniform(-0.4, 0.4)
            ln = length * (1.15 - 0.7 * f) * r.uniform(0.6, 1.1) * (r.uniform(0.10, 0.3) if r.random() < stub else 1)
            d = Vector((math.cos(a), math.sin(a), r.uniform(-0.1, 0.2)))
            seg = 3 if ln > 0.5 else 1
            w = max(0.018, min(R * 0.32, 0.055))
            b = [p + d * (R * 0.6 + ln * t / seg) - UP * droop * ln * (t / seg) ** 1.6 for t in range(seg + 1)]
            self.tube(b, [w * (1 - 0.72 * t / seg) for t in range(seg + 1)], col, 4, rough=0.0, moss=0.0)
            if ln > 0.9 and r.random() < 0.6:                       # side twigs
                for sg in (-1, 1):
                    t = r.uniform(0.45, 0.8)
                    c = b[0].lerp(b[-1], t)
                    e = c + (d * 0.7 + Vector((-d.y, d.x, 0)) * sg * 0.8 - UP * 0.25).normalized() * ln * 0.35
                    self.tube([c, e], [w * 0.5, 0.008], col, 3, rough=0.0, moss=0.0)

    def tilt(self, k0, M):
        self.v[k0:] = [M @ p for p in self.v[k0:]]

    def log(self, ln, R, col, tip=('cut', 'broken'), nb=6, at=(0, 0), yaw=0.0, z=None, bow=0.12, top=0.6):
        r = self.r
        n = max(3, round(ln / 1.1))
        z = R * 0.72 if z is None else z
        pts = [Vector((ln * (i / n - 0.5), bow * math.sin(math.pi * i / n), z - 0.25 * R * i / n)) for i in range(n + 1)]
        rad = [R * (1 - (1 - top) * i / n) for i in range(n + 1)]
        k0 = len(self.v)
        self.tube(pts, rad, col, 9, tip=tip[1], moss=0.2)
        self.tube([pts[0] + Vector((0.04, 0, 0)), pts[0]], [rad[0] * 0.99, rad[0]], col, 9, tip=tip[0], moss=0.2)
        for _ in range(nb):
            f = r.uniform(0.15, 0.95)
            p = pts[0].lerp(pts[-1], f)
            a = r.uniform(-0.3, math.pi + 0.3)
            d = Vector((0.35, math.cos(a), math.sin(a)))
            l2 = r.uniform(0.25, 1.1)
            self.tube([p + d * R * 0.5, p + d * (R + l2 * 0.5), p + d * (R + l2) - UP * 0.1 * l2], [0.035, 0.026, 0.010], col, 4, rough=0, moss=0.0)
        self.tilt(k0, Matrix.Translation((at[0], at[1], 0)) @ Matrix.Rotation(yaw, 4, 'Z'))

    def plate(self, R, col, soil=True):
        """Root plate standing on edge, its face towards -X; the trunk lies to +X."""
        r = self.r
        n, k0 = 14, len(self.v)
        rim = [Vector((r.uniform(-0.12, 0.12), math.cos(2 * math.pi * k / n) * R * r.uniform(0.75, 1.1), math.sin(2 * math.pi * k / n) * R * r.uniform(0.75, 1.1) + R * 0.72)) for k in range(n)]
        mid = [Vector((-0.42 + r.uniform(-0.08, 0.08), math.cos(2 * math.pi * k / n) * R * 0.5, math.sin(2 * math.pi * k / n) * R * 0.5 + R * 0.72)) for k in range(n)]
        bk = [Vector((0.40, math.cos(2 * math.pi * k / n) * R * 0.45, math.sin(2 * math.pi * k / n) * R * 0.45 + R * 0.72)) for k in range(n)]
        c = Vector((-0.5, 0, R * 0.72))
        self.slot = 1                                               # earth: the scree sheet
        for k in range(n):
            j = (k + 1) % n
            uv = lambda p: (p.y / 4 + 0.3, p.z / 4 + p.x / 4)          # noqa: E731
            for q in ([rim[k], mid[k], mid[j], rim[j]], [mid[k], c, mid[j]], [bk[k], rim[k], rim[j], bk[j]]):
                self.quad(q, [uv(p) for p in q], [(0.8, 0.25, 0, 1)] * len(q))
        self.slot = 0
        for k in range(15):                                          # roots reach out of it
            a = 2 * math.pi * k / 15 + r.uniform(-0.2, 0.2)
            d = Vector((r.uniform(-0.5, 0.05), math.cos(a), math.sin(a)))
            p = Vector((-0.25, 0, R * 0.72)) + Vector((0, d.y, d.z)) * R * 0.25
            ln = R * r.uniform(0.7, 1.25)
            pts = [p + d * ln * t + Vector((0, r.uniform(-1, 1), r.uniform(-1, 1))) * 0.09 * ln * t for t in (0, 0.35, 0.7, 1)]
            self.tube(pts, [0.085, 0.06, 0.035, 0.010], col, 5, rough=0.1, moss=0.05)
        del k0


def stump_a(t):
    t.tube(*t.stem(0.52, 0.34, top=0.86), SILVER, 14, 1.1, tip='cut', moss=0.3)


def stump_b(t):
    t.tube(*t.stem(1.15, 0.30, lean=3, top=0.8), CHAR, 13, 1.2, tip='broken')


def stump_c(t):
    t.tube(*t.stem(0.85, 0.42, top=0.8), lambda i: CHAR if i < 3 else SILVER, 14, 1.2, tip='broken', moss=0.1)


def stump_d(t):
    t.tube(*t.stem(0.34, 0.46, top=0.9), BARK, 14, 1.0, tip='char', moss=0.55)


def stumps(t):                                                      # three small ones, 3 m apart at most
    for i, (x, y) in enumerate(((0, 0), (1.5, 0.7), (-0.5, 1.7))):
        k0 = len(t.v)
        t.tube(*t.stem(t.r.uniform(0.3, 0.7), t.r.uniform(0.16, 0.25), top=0.85), (CHAR, SILVER, CHAR)[i], 9, 1.1, tip=('broken', 'char', 'char')[i], moss=0.2)
        t.tilt(k0, Matrix.Translation((x, y, 0)))


def snag(h, R, col, nb, length, lean=0, bow=0.0, tip='broken', lo=0.3, stub=0.4, top=0.4):
    def fn(t):
        p, q = t.stem(h, R, lean, bow, top)
        t.tube(p, q, col, 10, 0.9, tip=tip, spin=0.03)
        t.branches(p, q, nb, lo, 0.97, length, col if not callable(col) else col(9), stub=stub)
    return fn


def fallen_a(t):
    t.log(7.8, 0.27, SILVER, ('broken', 'broken'), 10, top=0.45)


def fallen_b(t):
    t.log(5.6, 0.24, CHAR, ('cut', 'broken'), 6)


def fallen_c(t):                                                    # broken in two
    t.log(4.2, 0.26, BARK, ('cut', 'broken'), 4, (-2.0, 0), 0.1)
    t.log(3.4, 0.18, CHAR, ('broken', 'broken'), 5, (2.3, 0.45), -0.35)


def pile(t):
    for i, (y, z, c) in enumerate(((-0.45, None, CHAR), (0.1, None, BARK), (0.6, None, CHAR), (-0.15, 0.52, SILVER))):
        t.log(t.r.uniform(2.6, 3.8), 0.19, c, ('cut', 'cut'), 1, (t.r.uniform(-0.3, 0.3), y), t.r.uniform(-0.12, 0.12), z, top=0.85)


def root_a(t):
    t.plate(1.25, SILVER)
    k0 = len(t.v)
    t.log(7.5, 0.29, BARK, ('cut', 'broken'), 9, (4.0, 0), 0.0, 0.62, top=0.4)
    del k0


def root_b(t):
    t.plate(0.95, CHAR)
    t.log(4.6, 0.23, CHAR, ('cut', 'broken'), 5, (2.55, 0), 0.0, 0.45, top=0.5)


def fence(L, lost, slack):
    """Split-rail pasture fence, silver and split; lost = share of rails that are gone, slack = how far the posts lean."""
    def fn(t):
        r = t.r
        n = round(L / 1.9)
        tops = []
        for i in range(n + 1):
            x, h = (i / n - 0.5) * L + r.uniform(-0.12, 0.12), r.uniform(1.15, 1.4) * (0.5 if r.random() < lost * 0.4 else 1)
            k0, R = len(t.v), r.uniform(0.065, 0.09)
            lean = Vector((r.gauss(0, 0.05), r.gauss(0, slack), 0))
            p = [UP * q + lean * max(q, 0) for q in (-0.25, 0.0, 0.35, 0.8 * h, h)]
            t.tube(p, [R * 1.05, R * 1.05, R, R * 0.95, R * 0.8], r.choice((SILVER, SILVER, CHAR)), 6, 0.15, 0.10, tip='broken' if h < 0.8 else 'cut', moss=0.35)
            t.tilt(k0, Matrix.Translation((x, 0, 0)))
            tops.append((Vector((x, 0, 0)), lean, h))
        for i in range(n):
            (a, la, ha), (b, lb, hb) = tops[i], tops[i + 1]
            for lev in (0.42, 0.88):
                if r.random() < lost:
                    if r.random() < 0.6:                             # lies in the grass
                        m, w = (a + b) / 2, r.uniform(-0.5, 0.5)
                        d = Vector((math.cos(w), math.sin(w), 0)) * 1.05
                        o = Vector((0, r.uniform(-0.6, 0.6), 0.05))
                        t.tube([m + o - d, m + o + UP * 0.03, m + o + d], [0.05, 0.055, 0.035], SILVER, 5, rough=0.12, tip='broken', moss=0.4)
                    continue
                za, zb = min(lev, ha - 0.1), min(lev, hb - 0.1)
                if r.random() < lost * 0.8:
                    zb = 0.05                                          # one end has slipped to the ground
                q0, q1 = a + la * za + UP * za, b + lb * zb + UP * zb
                e = (q1 - q0) * 0.07
                side = Vector((0, 0.07 * r.choice((-1, 1)), 0))
                t.tube([q0 - e + side, (q0 + q1) / 2 + side - UP * r.uniform(0.01, 0.06), q1 + e + side], [0.052, 0.058, 0.04], SILVER, 5, rough=0.12, moss=0.2)
    return fn


low = lambda i: CHAR if i < 5 else SILVER            # noqa: E731   burnt at the foot, silver above
T = {
    'Stump_a': (stump_a, (0.45, 0.52)), 'Stump_b': (stump_b, (0.4, 1.4)), 'Stump_c': (stump_c, (0.5, 1.1)), 'Stump_d': (stump_d, (0.6, 0.34)), 'Stumps_e': (stumps, (0.3, 0.5)),
    'Snag_a': (snag(6.8, 0.24, CHAR, 13, 0.9, 2), (0.3, 6)), 'Snag_b': (snag(4.6, 0.28, CHAR, 6, 0.7, 5, stub=0.7, top=0.6), (0.34, 4)), 'Snag_c': (snag(9.4, 0.25, SILVER, 34, 1.7, 1, 0.3, 'broken', 0.22, 0.25, 0.22), (0.3, 8)),
    'Snag_d': (snag(8.2, 0.27, low, 24, 1.5, 3, 0.2, 'broken', 0.4, 0.35, 0.3), (0.32, 7)), 'Snag_e': (snag(10.2, 0.24, BARK, 40, 1.8, 7, 0.9, None, 0.2, 0.2, 0.06), (0.3, 8)), 'Snag_f': (snag(4.2, 0.12, CHAR, 9, 0.6, 8, 0.2, 'broken', 0.3, 0.5, 0.35), (0.16, 3.5)),
    'Snag_g': (snag(5.8, 0.15, SILVER, 18, 1.0, 12, 0.4, None, 0.25, 0.3, 0.12), (0.18, 5)),
    'Fallen_a': (fallen_a, 7.8), 'Fallen_b': (fallen_b, 5.6), 'Fallen_c': (fallen_c, 7.6), 'Logs_a': (pile, 3.2), 'Root_a': (root_a, 'plate'), 'Root_b': (root_b, 'plate'),
    'Fence_a': (fence(7.6, 0.28, 0.10), None), 'Fence_b': (fence(5.7, 0.55, 0.20), None),
}


def hull(t, k):
    if k is None:
        return []
    if isinstance(k, tuple):
        R, h = k
        return [[Vector((math.cos(a) * R, math.sin(a) * R, z)) for a in [i * math.pi / 3 for i in range(6)] for z in (-0.2, h)]]
    xs = [p.x for p in t.v]
    lo, hi = min(xs), max(xs)
    y, z = (0.35, 0.55) if k != 3.2 else (0.8, 0.8)
    box = lambda a, b, y, z: [Vector((p, q, s)) for p in (a, b) for q in (-y, y) for s in (-0.1, z)]      # noqa: E731
    if k == 'plate':
        top = max(p.z for p in t.v)
        return [box(-0.5, 0.45, top * 0.5, top * 0.85), box(0.45, hi - 0.4, 0.35, 0.8)]
    return [box(lo + 0.3, hi - 0.3, y, z)]


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mats = [bpy.data.materials.new(n) for n in ('MI_VEL_Wood', 'MI_VEL_Scree')]
    only = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    out = json.load(open(OUT + 'trees.json')) if only else {}
    for name, (fn, k) in T.items():
        if only and not any(name.startswith(q) for q in only):
            continue
        t = Tree(name)
        fn(t)
        t.shade()
        me = gw.to_mesh('SM_VEL_Tree_' + name, t.v, t.f, t.uv, t.col, mi=t.mi, angle=50)
        for m in mats if any(t.mi) else mats[:1]:
            me.materials.append(m)
        me.use_fake_user = True
        t.hulls = hull(t, k)
        out[me.name] = gw.info(me, t.hulls)
        gw.export(me.name, me, t.hulls)
        print('TREE', name, out[me.name]['tris'], out[me.name]['min'], out[me.name]['max'], flush=True)
    json.dump(out, open(OUT + 'trees.json', 'w'), indent=1)
    for m in mats:
        m.use_fake_user = True
    bpy.ops.wm.save_as_mainfile(filepath='V:/RR_Velbert/blender/heath/%s.blend' % ('trees_new' if only else 'trees'))


main()
