"""Round 7 rims (Blender 4.0, background): the pieces of gen_walls6.py that face away or sideways, with a broken edge instead of a row of single stones.
    SM_VEL_Wall_<shape>_n7 / SM_VEL_Fringe_<shape>_n7: slabs of turf that have slid over the edge with a dark crack behind them, a few big rock slabs that stick out 0.5 to 1 m, roots; same rock, frame, hulls, slots as _n6.
    blender -b --factory-startup -P gen_walls7.py [-- --only S12_a,In45_a --noexport]   -> V:/RR_Velbert/heath/fbx7/, walls7.json, V:/RR_Velbert/blender/heath/walls7.blend"""
import json
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Euler, Vector

sys.dont_write_bytecode = True
HERE = 'D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath/'
sys.path.insert(0, HERE)
_s = open(HERE + 'gen_walls6.py', encoding='utf-8').read()
G = {'__name__': 'walls6', '__file__': HERE + 'gen_walls6.py'}
exec(compile(_s[:_s.index('\ndef main():')], 'walls6', 'exec'), G)
gw, Wall6, CAP, LIP, OUT = G['gw'], G['Wall6'], G['CAP'], G['LIP'], G['OUT']
F = lambda q: np.float64(q)      # noqa: E731
COAL = 0.5485                                                      # v of the coal bed in sheet A: nearly black


class Wall7(Wall6):
    def __init__(self, name):
        super().__init__(name, True)

    def broken_edge(self):
        r = self.r = random.Random(self.name + 'edge7')
        self.slabs, self.rafts = [], []
        k = self.W / 12
        kinds = ['raft'] * max(1, round(r.uniform(2.0, 2.7) * k)) + ['slab'] * max(1, round(r.uniform(1.0, 1.9) * k))
        r.shuffle(kinds)
        want = [(q, r.uniform(2.1, 4.3) if q == 'raft' else r.choice((r.uniform(1.4, 2.2), r.uniform(2.4, 4.0)))) for q in kinds]
        while sum(w for _, w in want) > self.W * 0.86 and len(want) > 1:
            many = [q for q in want if sum(p[0] == q[0] for p in want) > 1] or [q for q in want if q[0] == 'slab']
            want.remove(max(many, key=lambda q: q[1]))
        free = self.W - 0.7 - sum(w for _, w in want)
        cut = sorted(r.random() ** 1.3 for _ in want)                          # gaps of very different length
        gap, last, x = [], 0.0, 0.35
        for c in cut:
            gap.append((c - last) * free)
            last = c
        for (kind, w), g in zip(want, gap):
            x += g
            self.raft(x, w) if kind == 'raft' else self.ledge(x, w)
            x += w
        self.slot = 0

    def ledge(self, x0, w):
        """One to three big slabs of the top bed, broken along a joint, 0.5 to 1 m past the edge; at most two chips behind them."""
        r = self.r
        self.slot = LIP
        x, out, base = x0, r.uniform(0.5, 1.0), r.uniform(0.02, 0.12)
        while x < x0 + w - 0.4:
            L = min(r.uniform(1.4, 2.9), x0 + w - x)
            if x0 + w - x - L < 0.6:
                L = x0 + w - x
            c = x + L / 2
            D, T, e = r.uniform(1.3, 2.2), r.uniform(0.30, 0.48), float(self.lip(F(np.clip(c, 0, self.W))))
            o = max(0.35, out + r.uniform(-0.22, 0.22))
            self.box = r.uniform(0.84, 0.96)
            self.slab(c, max(e, -0.3) + o - D / 2, base + r.uniform(-0.05, 0.06), (L * 1.02, D, T), r.choice((r.uniform(-0.06, 0.06), r.uniform(0.08, 0.24))), r.uniform(-0.10, 0.10))
            x += L + r.uniform(0.0, 0.09)
        for _ in range(r.choice((0, 1, 1, 2))):
            g = r.uniform(0.25, 0.5)
            self.box = 0.8
            q = min(self.W - 0.4, max(0.4, x0 + r.uniform(0, w)))
            self.slab(q, float(self.lip(F(q))) - r.uniform(1.4, 2.4), 0.05, (g * r.uniform(1, 1.5), g, 0.2), r.uniform(-0.15, 0.15), r.uniform(-1.5, 1.5))
        self.slabs.append((x0, x0 + w))

    def raft(self, x0, w):
        """A piece of turf has slid: it lies lower and tilts outwards, behind it a dark crack that opens and closes."""
        r = self.r
        nu, nv = max(5, round(w / 0.5)), 3
        deep, drop, tilt, gapw = r.uniform(1.25, 2.1), r.uniform(0.18, 0.42), math.radians(r.uniform(9, 22)), r.uniform(0.30, 0.58)
        ph = [r.uniform(0, 6.28) for _ in range(3)]
        top, low = [], []
        for j in range(nv + 1):
            row = []
            for i in range(nu + 1):
                s, t = i / nu, j / nv
                x = x0 + w * s
                e = float(self.lip(F(np.clip(x, 0, self.W))))
                g = gapw * (0.35 + 0.65 * math.sin(math.pi * min(1, max(0, 0.08 + 0.84 * s))) + 0.18 * math.sin(7 * s + ph[0]))
                round_ = math.sin(math.pi * min(1.0, 0.10 + 0.80 * s)) ** 0.5                      # shorter at both ends
                y = deep * t * round_ * (1 + 0.16 * math.sin(9 * s + ph[1]) * t)
                z = 0.05 - drop * (0.55 + 0.45 * round_) - math.tan(tilt) * y - 0.10 * t * t + 0.05 * math.sin(5 * s + 4 * t + ph[2])
                d = e + 0.10 + g + y * math.cos(tilt)
                edge = i in (0, nu) or j == nv
                row.append((self.place(x + (0.0 if 0 < i < nu else 0.0), d + r.uniform(-0.05, 0.05) * (j > 0), z + r.uniform(-0.02, 0.02)), (float((x + self.u0) / 10), 0.94), (1.0, 1.0, 0.62 if edge else 1.0, 1.0)))
                if j in (0, nv):
                    low.append((i, j, x, d, z, e))
            top.append(row)
        self.slot = CAP
        self.strip(top)
        # torn earth under it: the outer rim hangs, the inner one goes down into the crack
        rim = [q for q in low if q[1] == nv]
        a = [(top[nv][i][0], ((x + self.u0) / 10, 0.985), (0.85, 0.25, 0.0, 0.45)) for i, _, x, d, z, e in rim]
        b = [(self.place(x, d - 0.06 + r.uniform(-0.05, 0.05), z - r.uniform(0.16, 0.30)), ((x + self.u0) / 10, 0.955), (0.55, 0.2, 0.0, 0.95)) for i, _, x, d, z, e in rim]
        c = [(self.place(x, d - 0.42, z - r.uniform(0.30, 0.48)), ((x + self.u0) / 10, 0.92), (0.3, 0.1, 0.0, 1.0)) for i, _, x, d, z, e in rim]
        self.slot = 0
        self.strip([a, b, c])
        # floor of the crack: coal black, from under the cap to under the raft
        self.slot = LIP
        inner = [q for q in low if q[1] == 0]
        p = [(self.place(x, e - 0.16, -0.10 - 0.10 * abs(math.sin(5 * x))), ((x + self.u0) / 10, COAL), (0.0, 0.0, 0.0, 1.0)) for i, _, x, d, z, e in inner]
        q = [(self.place(x, d + 0.22, z - 0.20), ((x + self.u0) / 10, COAL + 0.012), (0.0, 0.0, 0.0, 1.0)) for i, _, x, d, z, e in inner]
        self.strip([p, q])
        self.rafts.append([(x, d, z) for i, _, x, d, z, e in rim])

    def fringe(self):
        m = super().fringe()
        r = m.r

        def at(x, d, z):
            p = self.place(float(x), float(d), float(z))
            return Vector((p.x, -p.y, p.z))

        def yaw(x):
            a = math.radians(self.bend) * x / self.W
            return math.atan2(math.sin(a), -math.cos(a))
        for rim in self.rafts:
            for x, d, z in rim[1:-1]:                                          # grass over the outer rim of the raft
                if r.random() < 0.62:
                    m.card('Fringe', at(x, d - 0.16, z + 0.03), yaw(x) + r.uniform(-0.5, 0.5), r.uniform(0.45, 0.8), r.uniform(100, 140), r.uniform(18, 36), 3, r.uniform(0.8, 1.05), wind=0.5, flip=r.random() < 0.5)
            for _ in range(r.randint(2, 4)):                                   # roots that reach out into the air
                x, d, z = r.choice(rim[1:-1])
                m.card('Roots', at(x, d - 0.10, z - 0.08), yaw(x) + r.uniform(-0.6, 0.6), r.uniform(0.8, 1.5), r.uniform(98, 132), r.uniform(4, 18), 2, r.uniform(0.7, 1.1), wind=0.3, flip=r.random() < 0.5)
            x, d, z = r.choice(rim[1:-1])
            if r.random() < 0.7:
                m.card('StrawLean', at(x, d - 0.45, z + 0.08), r.uniform(0, 6.28), r.uniform(0.4, 0.7), r.uniform(30, 60), 14, 2, wind=0.8)
        for _ in range(max(1, round(self.W / 8))):
            x = r.uniform(0.6, self.W - 0.6)
            m.card('Roots', at(x, float(self.lip(F(x))) + 0.02, -0.14), yaw(x) + r.uniform(-0.5, 0.5), r.uniform(0.8, 1.3), r.uniform(100, 130), r.uniform(4, 18), 2, r.uniform(0.7, 1.0), wind=0.3)
        return m


def main():
    only = sys.argv[sys.argv.index('--only') + 1].split(',') if '--only' in sys.argv else None
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mats = [bpy.data.materials.new(n) for n in ('MI_VEL_StrataA', 'MI_VEL_StrataB', 'MI_VEL_Cap', 'MI_VEL_Lip')]
    bpy.data.materials.new('MI_VEL_Mats').use_fake_user = True
    out = {}
    os.makedirs(OUT + 'fbx7', exist_ok=True)
    real = lambda me: sum(len(p.vertices) - 2 for p in me.polygons)      # noqa: E731
    for name in gw.P:
        if only and name not in only:
            continue
        w = Wall7(name).build()
        w.shade()
        me = gw.to_mesh('SM_VEL_Wall_%s_n7' % name, w.v, w.f, w.uv, w.col, mi=w.mi)
        for q in mats:
            me.materials.append(q)
        me.use_fake_user = True
        gw.check_facing(me)
        out[me.name] = dict(gw.info(me, w.hulls), length=w.W * 100, bend=w.bend, sheet=w.sheet, levels=[w.l0, w.l1], rafts=len(w.rafts), ledges=len(w.slabs), real=real(me))
        fm = w.fringe().to_mesh('SM_VEL_Fringe_%s_n7' % name)
        fm.use_fake_user = True
        out[fm.name] = dict(gw.info(fm, []), fringe=True, real=real(fm))
        if '--noexport' not in sys.argv:
            gw.export(me.name, me, w.hulls, OUT + 'fbx7/')
            gw.export(fm.name, fm, [], OUT + 'fbx7/')
        print('WALL7', me.name, out[me.name]['real'], 'fringe', out[fm.name]['real'], 'rafts', len(w.rafts), 'ledges', len(w.slabs), out[me.name]['min'], out[me.name]['max'], flush=True)
    if not only:
        json.dump(out, open(OUT + 'walls7.json', 'w'), indent=1)
    for m in mats:
        m.use_fake_user = True
    bpy.ops.wm.save_as_mainfile(filepath='V:/RR_Velbert/blender/heath/walls7.blend')


main()
