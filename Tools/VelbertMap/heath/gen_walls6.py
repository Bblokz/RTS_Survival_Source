"""Round 6 wall pieces (Blender 4.0, background): the shapes of gen_walls.py with a new cap and new plants, under new names.
    SM_VEL_Wall_<shape>_r6   faces the player: the rock face is the old one, cap and plants are new
    SM_VEL_Wall_<shape>_n6   faces away or sideways: also a broken line of pale slabs along the edge, some past it
    blender -b --factory-startup -P gen_walls6.py [-- --only S12_a,In45_a --noexport]   -> V:/RR_Velbert/heath/fbx6/, walls6.json, V:/RR_Velbert/blender/heath/walls6.blend
The cap is a slot of its own (MI_VEL_Cap). Its vertex colour: R shade, G how far the ground colour is fetched from inland, B 0 where the cap ends inland (torn away by the material)."""
import json
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Euler, Vector

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_walls as gw  # noqa: E402

OUT = 'V:/RR_Velbert/heath/'
CAP, LIP = 2, 3


class PL6:
    ns = {'__name__': 'cards6', '__file__': __file__}
    _s = open('D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Kursk/Vegetation/build_veg_meshes.py', encoding='utf-8').read()
    _s = _s[:_s.index('# ---- crushable plants')].replace('os.path.join(HERE, "atlas_cells.json")', '"V:/RR_Velbert/heath/mats/plant_cells.json"').replace('M_KUV', 'MI_VEL_Mats')
    exec(compile(_s, 'kursk_cards6', 'exec'), ns)
    CELL = ns['CELL']


class Mesh(PL6.ns['Mesh']):
    def drape(self, cell, size, lift, at=(0, 0), z=0.02, yaw=None, wind=0.25, ao=0.85, tip=0.0):
        """Uneven sheet that lies on the ground: 2 x 2 fields with humps at different places, never a dome. size = length of the cell's longer side."""
        r = self.r
        yaw = r.uniform(0, 2 * math.pi) if yaw is None else yaw
        c = PL6.CELL[cell]
        k = size / max(c['w'], c['h'])
        hx, hy = c['w'] * k / 2, c['h'] * k / 2
        ca, sa, ph = math.cos(yaw), math.sin(yaw), r.random()
        u0, t0, u1, b0 = c['uv'][0], 1 - c['uv'][1], c['uv'][2], 1 - c['uv'][3]
        mx, my = r.uniform(-0.3, 0.3), r.uniform(-0.3, 0.3)
        G = {}
        flip = r.random() < 0.5
        for i, x in enumerate((-1, mx, 1)):
            for j, y in enumerate((-1, my, 1)):
                h = lift * (r.uniform(0.75, 1.1) if i == j == 1 else r.uniform(0.25, 0.85) if 1 in (i, j) else r.uniform(0.0, 0.25)) + tip * x
                p = Vector((at[0] + x * hx * ca - y * hy * sa, at[1] + x * hx * sa + y * hy * ca, z + h))
                fx = -x if flip else x
                G[i, j] = (p, (u0 + (u1 - u0) * (fx + 1) / 2, b0 + (t0 - b0) * (y + 1) / 2), (Vector((x * 0.10 + r.uniform(-0.08, 0.08), y * 0.10 + r.uniform(-0.08, 0.08), 1))).normalized(), (wind * min(1, h / max(lift, 0.01)), ao + (1 - ao) * min(1, h / max(lift, 0.01)), ph, 1.0))
        for i in range(2):
            for j in range(2):
                q = [G[a] for a in ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))]
                for tri in ((0, 1, 2), (0, 2, 3)) if (i + j) % 2 == 0 else ((0, 1, 3), (1, 2, 3)):
                    self.face(*[[q[t][s] for t in tri] for s in range(4)])


def low_row(m, cell, x, y, yaw, h, n=2, width=1.0):
    """Two or three upright cards, nearly parallel, leaning both ways: gives a mat its height from the side."""
    for i in range(n):
        o = (i - (n - 1) / 2) * 0.28
        m.card(cell, Vector((x - math.sin(yaw) * o, y + math.cos(yaw) * o, 0)), yaw + m.r.uniform(-0.45, 0.45) + (math.pi if i % 2 else 0), h * m.r.uniform(0.8, 1.15), m.r.uniform(22, 48), 0, 1, width * m.r.uniform(0.85, 1.15), wind=0.5, centre=(x, y, 0), flip=m.r.random() < 0.5)


class Wall6(gw.Wall):
    def __init__(self, name, north):
        super().__init__(name)                                        # same seed as the old piece: same rock
        self.north = north

    def turf(self):
        r = random.Random(self.name + 'cap')
        old, self.r = self.r, r
        n = max(4, round(self.W / 0.4))
        xs = np.concatenate([[-0.25], np.linspace(0, self.W, n + 1), [self.W + 0.25]])
        #        d      z     inland  fade
        cap = [(-3.7, -0.05, 0.0, 0.0), (-3.0, 0.015, 0.0, 0.30), (-2.2, 0.03, 0.0, 0.75), (-1.4, 0.045, 0.0, 1.0), (-0.8, 0.06, 0.375, 1.0), (-0.25, 0.09, 0.72, 1.0), (0.16, 0.0, 1.0, 1.0)]
        edge = [(0.16, 0.0, 0.06), (0.27, -0.16, 0.45), (0.10, -0.42, 0.95), (-0.30, -0.62, 1.0)]
        self.slot = CAP
        rows = []
        wob = [0.35 * math.sin(0.9 * x + self.ph[1][1]) + 0.22 * math.sin(2.3 * x + self.ph[2][1]) for x in xs]
        for j, (d, z, inland, fade) in enumerate(cap):
            row = []
            for i, x in enumerate(xs):
                en, e = float(self.ends(np.float64(x))), float(self.lip(np.float64(x)))
                k = float(gw.ss(-1.2, -0.2, d))
                hum = 0.07 * max(0.0, math.sin(1.7 * x + 3 * d + self.ph[3][0]) * math.sin(2.9 * x - 2 * d + self.ph[3][1])) * (1 <= j <= 4) + (0.05 * math.sin(2.7 * x + self.ph[4][0] + j) + 0.13 * math.sin(1.1 * x + self.ph[4][1]) * math.sin(3.1 * x)) * en * (0.12 if j < 5 else 1)
                last = j == len(cap) - 1
                bump = (0.05 * r.uniform(-1, 1) - 0.10 * float(self.bite(np.float64(x)))) * en * (j >= 4) - (0.10 * max(0, e) + 0.10 * float(self.sod(np.float64(x)))) * last
                # the last row is shared with the hanging edge: keep its numbers to weld both
                p = self.place(float(x), d + (wob[i] * en if j < 3 else 0) + k * e, z + max(hum, -0.02 if j < 5 else -1) + bump - (0.02 if x < 0 or x > self.W else 0.0))
                row.append((p, (float((x + self.u0) / 10), 0.94), (1.0, inland, fade * (0.0 if i in (0, len(xs) - 1) and j < 3 else 1.0), 1.0)))
            rows.append(row)
        self.strip(rows)
        self.slot = 0
        low = [[(p, (uv[0], 0.985), (1.0, 0.25, 0.0, edge[0][2])) for p, uv, _ in rows[-1]]]
        for j, (d, z, a) in enumerate(edge[1:], 1):
            row = []
            for x in xs:
                en, e, sd, bt = float(self.ends(np.float64(x))), float(self.lip(np.float64(x))), float(self.sod(np.float64(x))), float(self.bite(np.float64(x)))
                sag = -0.10 * max(0, e) * (j == 1) - sd * (0, 0.45, 0.60, 0.40)[j] + 0.12 * bt
                row.append((self.place(float(x), d + e + 0.05 * r.uniform(-1, 1) * en, z + sag + (0.05 * r.uniform(-1, 1) - 0.10 * bt) * en * (j < 2)), (float((x + self.u0) / 10), 0.985 - 0.06 * j), (1.0, 0.25, 0.0, a)))
            low.append(row)
        self.strip(low)
        self.r = old

    def strip(self, rows):
        for a, b in zip(rows, rows[1:]):
            for i in range(len(a) - 1):
                q = [a[i], a[i + 1], b[i + 1], b[i]]
                self.quad([p[0] for p in q], [p[1] for p in q], [p[2] for p in q])

    def slab(self, x, d, z, size, tip, turn):
        """Flat broken stone: uneven outline, a worn upper edge, thick at the low side."""
        r = self.r
        L, D, T = size
        a = math.radians(self.bend) * x / self.W + turn
        M = Euler((0, 0, a)).to_matrix() @ Euler((-tip, r.uniform(-0.05, 0.05), 0)).to_matrix()       # tip: the low side goes down
        o = self.place(float(x), float(d), float(z))
        n = 9
        out = []
        for i in range(n):
            t = 2 * math.pi * (i + r.uniform(-0.25, 0.25)) / n
            c, s = math.cos(t), math.sin(t)
            q = max(abs(c), abs(s)) ** self.box                          # near 1 = a box broken along joints
            out.append((c / q * L / 2 * r.uniform(0.95, 1.08), s / q * D / 2 * r.uniform(0.84, 1.10)))
        w = r.uniform(0.04, 0.09)
        lo = [M @ Vector((x_ * 0.96, y_ * 0.96, -T)) + o for x_, y_ in out]
        hi = [M @ Vector((x_, y_, -w)) + o for x_, y_ in out]
        top = [M @ Vector((x_ * (1 - w * 1.6 / max(L, .5)), y_ * (1 - w * 1.6 / max(D, .5)), r.uniform(-0.015, 0.015))) + o for x_, y_ in out]
        mid = M @ Vector((r.uniform(-0.1, 0.1) * L, 0, 0.012)) + o
        u, v = r.uniform(0, 10), r.choice((3.7, 3.9, 7.55))
        uv = lambda x_, y_: ((u + x_) / 10, (v + (y_ + D / 2) * 0.9 / max(D, 0.9)) / 10)            # noqa: E731
        k = r.random()                                                 # lichen (G) and earth (1 - A): a third nearly as dark as the ground, a few clean ones
        moss, rock = (r.uniform(0.6, 1.0), r.uniform(0.15, 0.40)) if k < 0.36 else (r.uniform(0.3, 0.8), r.uniform(0.55, 0.85)) if k < 0.78 else (r.uniform(0.1, 0.45), r.uniform(0.9, 1.0))
        c_top, c_low = (r.uniform(0.7, 1.0), moss, 0.0, rock), (0.6, 0.45, 0.0, min(1.0, rock + 0.35))
        for i in range(n):                                             # wound as the rock's own faces: the front is what Unreal draws
            j = (i + 1) % n
            self.quad([mid, top[i], top[j]], [uv(0, 0), uv(*out[i]), uv(*out[j])], [c_top] * 3)
            self.quad([top[j], top[i], hi[i], hi[j]], [uv(*out[j]), uv(*out[i]), uv(out[i][0], out[i][1] + 0.08), uv(out[j][0], out[j][1] + 0.08)], [c_top] * 4)
            e = math.hypot(out[j][0] - out[i][0], out[j][1] - out[i][1])
            s0 = u + i * 0.7
            self.quad([hi[j], hi[i], lo[i], lo[j]], [((s0 + e) / 10, (v + T) / 10), (s0 / 10, (v + T) / 10), (s0 / 10, v / 10), ((s0 + e) / 10, v / 10)], [c_low] * 4)

    def broken_edge(self):
        """The line that says "a tank cannot go here": pale slabs side by side with gaps, a few tipped over the edge, a few gone."""
        r = self.r = random.Random(self.name + 'lip')
        self.slot = LIP
        x = r.uniform(0.0, 0.2)
        self.slabs = []
        while x < self.W - 0.3:                                            # ledges of 2 to 6 m, broken along their joints; between them the edge is gone
            run = min(x + r.uniform(2.0, 6.0), self.W + 0.1)
            depth, base, back = r.uniform(0.65, 1.0), r.uniform(0.11, 0.19), r.uniform(-0.04, 0.12)
            while x < run - 0.3:
                L = min(r.choices((0.45, 0.8, 1.3, 1.9, 2.7), (3, 3, 4, 3, 2))[0] * r.uniform(0.85, 1.2), run - x)
                c = x + L / 2
                bt, e = float(self.bite(np.float64(np.clip(c, 0, self.W)))), float(self.lip(np.float64(np.clip(c, 0, self.W))))
                D, T = depth * (r.uniform(0.75, 1.25) if L > 0.7 else r.uniform(0.5, 0.8)), r.uniform(0.24, 0.38)
                over = r.random() < 0.16
                self.box = r.uniform(0.86, 0.98) if L > 0.7 else r.uniform(0.7, 0.9)
                if L > 0.35 and r.random() > 0.17:                   # some are gone
                    sunk = r.uniform(0.09, 0.17) if r.random() < 0.5 else 0.0       # half of them sit in the ground
                    self.slab(c, e - D / 2 + (r.uniform(0.20, 0.42) if over else back + r.uniform(-0.05, 0.05)), base - sunk + r.uniform(-0.05, 0.05) - 0.10 * bt - 0.05 * over, (L * 1.04, D, T), r.uniform(0.12, 0.30) if over else r.uniform(-0.05, 0.08), r.uniform(-0.2, 0.2) if L < 0.7 or over else r.uniform(-0.05, 0.05))
                    self.slabs.append((x, x + L))
                x += L + r.uniform(-0.02, 0.07)
            for _ in range(r.randint(1, 3)):                                 # chips behind the ledge and in the gap
                g = r.uniform(0.2, 0.55)
                self.box = 0.8
                q = min(self.W - 0.3, max(0.3, x + r.uniform(-2.5, 0.8)))
                self.slab(q, float(self.lip(np.float64(q))) - r.uniform(0.35, 1.5), 0.08, (g * r.uniform(1, 1.6), g, 0.2), r.uniform(-0.15, 0.15), r.uniform(-1.5, 1.5))
            x += r.choice((r.uniform(0.2, 0.6), r.uniform(0.6, 1.4), r.uniform(1.4, 2.8)))      # gaps of different length
        self.slot = 0

    def stones(self):
        """Half-sunk stones over the inner edge of the cap."""
        r = self.r = random.Random(self.name + 'stones')
        self.slot = 0
        for _ in range(round(self.W * 0.55)):
            s = r.uniform(0.18, 0.55)
            gw.rock(self, self.place(r.uniform(0.4, self.W - 0.4), r.uniform(-4.3, -1.5), 0.02), (s * r.uniform(1, 1.5), s, s * r.uniform(0.35, 0.6)), 0.25, moss=r.uniform(0.35, 0.8), shade=0.95)

    def build(self):
        super().build()
        self.stones()
        if self.north:
            self.broken_edge()
        return self

    def fringe(self):
        m = Mesh(sum(ord(c) * (i + 5) for i, c in enumerate(self.name)) + self.north)
        r = m.r
        lip = lambda x: float(self.lip(np.float64(x)))                    # noqa: E731

        def at(x, d, z):
            p = self.place(float(x), float(d), float(z))
            return Vector((p.x, -p.y, p.z))

        def yaw(x):
            a = math.radians(self.bend) * x / self.W
            return math.atan2(math.sin(a), -math.cos(a))

        x = r.uniform(0.1, 0.4)
        while x < self.W - 0.1:                                            # turf and grass over the edge, between the slabs too
            b, s = float(self.bite(np.float64(x))), float(self.sod(np.float64(x)))
            stone = self.north and any(a + 0.15 < x < c - 0.15 for a, c in self.slabs)
            if b < 0.45 and r.random() < (0.22 if stone else 0.45) + 0.6 * s:
                m.card('Fringe', at(x, lip(x) - r.uniform(0.18, 0.34), -0.12), yaw(x) + r.uniform(-0.5, 0.5), r.uniform(0.45, 0.75) + 0.3 * s, r.uniform(104, 146), r.uniform(18, 40), 3, r.uniform(0.75, 1.0), wind=0.5, flip=r.random() < 0.5)
            x += r.uniform(0.5, 1.0)
        for c, w, a in self.sods + self.bites:
            for _ in range(2):
                x = min(self.W - 0.3, max(0.3, c + r.uniform(-1, 1) * w * 0.7))
                m.card('Roots', at(x, lip(x) + 0.05, -0.28), yaw(x) + r.uniform(-0.4, 0.4), r.uniform(0.6, 1.15), r.uniform(160, 176), 0, 1, r.uniform(0.7, 1.0), wind=0.3, flip=r.random() < 0.5)

        def lay(cell, x, d, size, lift):                                    # a mat that never sticks out past the edge or the piece
            x, d = min(self.W - 0.4, max(0.4, x)), max(-5.2, min(d, lip(x) - (1.15 if self.north else 0.55) - size * 0.22))
            p = at(x, d, 0)
            m.drape(cell, size, lift, (p.x, p.y), z=0.035, yaw=yaw(x) + r.choice((0, math.pi)) + r.uniform(-0.7, 0.7))
            return p, x
        # the old cap showed as a strip: its inner edge lies at 2 to 3.7 m, so plants of every size lie across that line
        def plant(kind, x, d, big=1.0):
            if kind == 'straw':
                p, xx = lay(r.choice(('StrawTopA', 'StrawTopB', 'StrawMat')), x, d, r.uniform(1.0, 1.9) * big, 0.16)
                if r.random() < 0.55:
                    m.card('StrawLean', p, r.uniform(0, 6.28), r.uniform(0.35, 0.62), r.uniform(18, 46), 14, 2, wind=0.8, flip=r.random() < 0.5)
            else:
                p, xx = lay(r.choice(('HeathTopA', 'HeathTopB', 'HeathTorn') if kind == 'heath' else ('HeathDead', 'HeathTorn')), x, d, r.uniform(1.5, 2.8) * big, 0.24)
                low_row(m, 'HeathRow' if kind == 'heath' else 'HeathDeadRow', p.x, p.y, yaw(xx) + r.uniform(-0.6, 0.6), r.uniform(0.26, 0.42), r.choice((1, 2)))
        k = self.W / 12
        for _ in range(max(1, round(r.choice((1, 2, 2, 3)) * k))):             # drifts: plants of one kind that lie over one another, then bare ground
            c, kind = r.uniform(0.8, self.W - 0.8), r.choice(('straw', 'straw', 'heath', 'heath', 'dead'))
            slope = r.uniform(-0.6, 0.6)
            for _k in range(r.randint(3, 6)):
                o = r.gauss(0, 1.15)
                plant(kind if r.random() < 0.8 else 'straw', c + o, -2.7 + slope * o + r.gauss(0, 0.8))
        for _ in range(round(2 * k)):
            plant('straw', r.uniform(0.5, self.W - 0.5), r.uniform(-4.5, -1.2), 0.7)
        for x, d, z, w in r.sample(self.ledges, min(len(self.ledges), round(self.W * 0.75))):
            if x < 0.4 or x > self.W - 0.4 or z < -8.6:
                continue
            k0 = len(m.v)
            c, h = r.choice([('StrawLean', 0.42), ('HeathRow', 0.34), ('HeathDeadRow', 0.36), ('StrawLean', 0.55), ('Fringe', 0.35)])
            for i in range(2):
                m.card(c, Vector((0, 0, 0)), yaw(x) + r.uniform(-0.6, 0.6), h * r.uniform(0.8, 1.2), r.uniform(25, 60), 25, 2, wind=0.5, flip=i == 1)
            o = at(x, d, z)
            m.v[k0:] = [q + o for q in m.v[k0:]]
        return m


def main():
    only = sys.argv[sys.argv.index('--only') + 1].split(',') if '--only' in sys.argv else None
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mats = [bpy.data.materials.new(n) for n in ('MI_VEL_StrataA', 'MI_VEL_StrataB', 'MI_VEL_Cap', 'MI_VEL_Lip')]
    bpy.data.materials.new('MI_VEL_Mats').use_fake_user = True
    out = {}
    os.makedirs(OUT + 'fbx6', exist_ok=True)
    for name in gw.P:
        if only and name not in only:
            continue
        for tag in ('r6', 'n6'):
            w = Wall6(name, tag == 'n6').build()
            w.shade()
            me = gw.to_mesh('SM_VEL_Wall_%s_%s' % (name, tag), w.v, w.f, w.uv, w.col, mi=w.mi)
            for q in mats[:4 if tag == 'n6' else 3]:                       # sheet A only pieces: an empty slot B would shift the others
                me.materials.append(q)
            me.use_fake_user = True
            gw.check_facing(me)
            out[me.name] = dict(gw.info(me, w.hulls), length=w.W * 100, bend=w.bend, sheet=w.sheet, levels=[w.l0, w.l1], covered=round(sum(b - a for a, b in w.slabs) / w.W, 2) if tag == 'n6' else 0)
            fm = w.fringe().to_mesh('SM_VEL_Fringe_%s_%s' % (name, tag))
            fm.use_fake_user = True
            out[fm.name] = dict(gw.info(fm, []), fringe=True)
            if '--noexport' not in sys.argv:
                gw.export(me.name, me, w.hulls, OUT + 'fbx6/')
                gw.export(fm.name, fm, [], OUT + 'fbx6/')
            print('WALL6', me.name, out[me.name]['tris'], 'fringe', out[fm.name]['tris'], 'slabs', out[me.name]['covered'], out[me.name]['min'], out[me.name]['max'], flush=True)
    if not only:
        json.dump(out, open(OUT + 'walls6.json', 'w'), indent=1)
    for m in mats:
        m.use_fake_user = True
    bpy.ops.wm.save_as_mainfile(filepath='V:/RR_Velbert/blender/heath/walls6.blend')


main()
