"""Loose land of the Rottberg (Blender 4.0, background): boulders, slate stacks, gravel bars, driftwood, hedge banks, old crater rims, warm Radixite crust.
    blender -b --factory-startup -P gen_land.py -> V:/RR_Velbert/heath/fbx, land.json, V:/RR_Velbert/blender/heath/land.blend
Frame: Unreal axes, metres, z 0 = ground, pivot in the middle (banks: at the start, +X along). Vertex colour as in gen_walls.py."""
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_walls as gw  # noqa: E402

A, B, SCREE, CRUST = 0, 1, 2, 3
ss = lambda a, b, x: float(gw.ss(a, b, x))            # noqa: E731


class Land(gw.Loose):
    def boulder(self, at, size, sub=3, moss=0.36, bed=(3.55, 4.85), sink=0.18, slot=A):
        """Weathered block: a ball cut by planes, edges worn round, bedded like the wall's sandstone."""
        r = self.r
        bm = bmesh.new()
        bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=1.0)
        cuts = [(Vector((r.gauss(0, 1), r.gauss(0, 1), r.gauss(0, 0.7))).normalized(), r.uniform(0.62, 0.86)) for _ in range(11)] + [(Vector((r.uniform(-0.15, 0.15), r.uniform(-0.15, 0.15), 1)).normalized(), r.uniform(0.5, 0.72))]
        ph = [r.uniform(0, 6.28) for _ in range(6)]
        M = Euler((r.uniform(-0.2, 0.2), r.uniform(-0.2, 0.2), r.uniform(0, 6.28))).to_matrix()
        for v in bm.verts:
            p = v.co.copy()
            for n, d in cuts:
                e = p.dot(n) - d
                if e > 0:
                    p -= n * e * 0.93
            lay = 0.028 * math.sin(p.z * 17 + ph[0] + 1.2 * math.sin(2 * p.x + ph[1]))                  # bedding stands out as ribs
            p *= 1 + lay + 0.035 * math.sin(4 * p.x + ph[2]) * math.sin(3.4 * p.y + ph[3]) + r.uniform(-0.012, 0.012)
            v.co = p
        self.slot = slot
        ou, sc = r.uniform(0, 10), Vector((size[0] / 2, size[1] / 2, size[2] / 2))
        lo = min(v.co.z for v in bm.verts) * sc.z
        for f in bm.faces:
            q = [Vector((v.co.x * sc.x, v.co.y * sc.y, v.co.z * sc.z)) for v in f.verts]
            c = sum(q, Vector()) / 3
            n = (q[1] - q[0]).cross(q[2] - q[0]).normalized()
            up = abs(n.z) > 0.75
            H = bed[1] - bed[0]
            t = (c.y if up else c.z) % (2 * H)
            t = t if t < H else 2 * H - t
            uv = []
            for p in q:
                a = (p.x if up or abs(n.y) > abs(n.x) else p.y)
                b = (p.y - c.y) if up else (p.z - c.z)
                uv.append(((ou + a) / 10, (bed[0] + t + b * 0.9) / 10))
            wp = [M @ p + Vector(at) + Vector((0, 0, -lo - sink * size[2])) for p in q]
            self.quad(wp, uv, [(0.66, min(1, moss * (0.5 + 0.9 * max(0, n.z)) + 0.25 * (1 - ss(0, 0.5, p.z))), 0, 1) for p in wp])
        bm.free()
        return self

    def mound(self, L, W, H, slot, tile, noise=0.10, edge=0.62, nx=None, ny=None, shade=1.0, moss=0.2, square=False):
        """Low bank lying in the ground; its rim takes the landscape's colour."""
        r = self.r
        nx, ny = nx or max(8, round(L / 0.55)), ny or max(6, round(W / 0.4))
        ph = [r.uniform(0, 6.28) for _ in range(8)]
        self.slot = slot
        P_, C_ = {}, {}
        for i in range(nx + 1):
            for j in range(ny + 1):
                u, v = 2 * i / nx - 1, 2 * j / ny - 1
                wob = 1 + 0.14 * math.sin(3 * math.atan2(v, u) + ph[0]) + 0.08 * math.sin(5 * math.atan2(v, u) + ph[1])
                q = max(abs(v) * 1.02, abs(u) ** 6) if square else min(1.35, math.hypot(u, v) * 1.02 / wob)
                x, y = u * L / 2, v * W / 2
                if square:
                    y += 0.16 * math.sin(1.1 * x + ph[4]) * (1 - abs(u) ** 4)
                k = 1 - ss(0.0, 1.0, q)
                z = H * k * (0.85 + 0.3 * math.sin(1.7 * x + ph[2]) * math.sin(2.3 * y + ph[3])) + noise * math.sin(4.1 * x + ph[5]) * math.sin(3.7 * y + ph[6]) * k + r.uniform(-0.03, 0.03) * k - 0.12 * ss(0.86, 1.05, q)
                P_[i, j] = Vector((x, y, z))
                C_[i, j] = (shade, moss + 0.3 * k, 0, 1 - ss(edge, 0.97, q + 0.06 * math.sin(6 * x + ph[7]) * math.sin(5 * y)))
        for i in range(nx):
            for j in range(ny):
                k = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
                if all(P_[a].z < -0.08 for a in k):
                    continue
                self.quad([P_[a] for a in k], [(P_[a].x / tile, P_[a].y / tile) for a in k], [C_[a] for a in k])
        self.top = P_, C_, nx, ny
        return self

    def on_top(self, share=0.8):
        P_, _, nx, ny = self.top
        while True:
            i, j = self.r.randint(1, nx - 1), self.r.randint(1, ny - 1)
            if P_[i, j].z > 0.02 or self.r.random() > share:
                return P_[i, j]

    def rim(self, R, H, deep):
        """Old bomb crater: a grown-in ring, broken open here and there; the bowl inside is cut by the landscape."""
        r = self.r
        ph = [r.uniform(0, 6.28) for _ in range(6)]
        n, rs = 40, [0.42, 0.62, 0.80, 0.94, 1.06, 1.22, 1.42, 1.66]
        zs = [-deep, -deep * 0.55, 0.12 * H, 0.86 * H, H, 0.58 * H, 0.18 * H, -0.12]
        self.slot = SCREE
        g = []
        for k in range(n):
            t = 2 * math.pi * k / n
            w = 1 + 0.07 * math.sin(3 * t + ph[0]) + 0.05 * math.sin(7 * t + ph[1])
            hh = max(0.15, 0.75 + 0.35 * math.sin(2 * t + ph[2]) + 0.22 * math.sin(5 * t + ph[3]))
            g.append([(Vector((math.cos(t) * R * q * w, math.sin(t) * R * q * w, z * (hh if z > 0 else 1) + r.uniform(-0.05, 0.05) * (0 < i < 7))),
                       (1.0 if i > 2 else 0.8, 0.12 + 0.22 * max(0, math.sin(5 * t + i + ph[5])), 0, (0.2, 0.55, 0.75, 0.6, 0.28, 0.12, 0.0, 0.0)[i] * ss(-0.35, 0.75, math.sin(3 * t + ph[4]) + 0.5 * math.sin(7 * t + ph[5])))) for i, (q, z) in enumerate(zip(rs, zs))])
        for k in range(n):
            for i in range(7):
                q = [g[k][i], g[k][i + 1], g[(k + 1) % n][i + 1], g[(k + 1) % n][i]]
                self.quad([p[0] for p in q], [(p[0].x / 4, p[0].y / 4) for p in q], [p[1] for p in q])
        self.slot = A
        for _ in range(5):
            t, q = r.uniform(0, 6.28), r.uniform(0.7, 1.3)
            s = r.uniform(0.2, 0.55)
            gw.rock(self, Vector((math.cos(t) * R * q, math.sin(t) * R * q, 0.3 * H if q < 1.2 else 0.0)), (s * 1.4, s, s * 0.6))
        return self


def boulders(*spec):
    def fn(t):
        for (x, y, sx, sy, sz, sub) in spec:
            t.boulder((x, y, 0), (sx, sy, sz), sub)
        t.box_hull(0.72)
    return fn


def slates(n, w, stacks):
    def fn(t):
        for sx, sy in stacks:
            z, yaw = 0.0, t.r.uniform(0, 6.28)
            for i in range(n):
                h = t.r.uniform(0.07, 0.17)
                k0 = len(t.v)
                t.slot = B
                gw.rock(t, (0, 0, 0), (w * t.r.uniform(0.8, 1.4) * (1 - 0.05 * i), w * t.r.uniform(0.6, 0.9), h), 0.03 + 0.02 * i, beds=((3.45, 3.9), (7.5, 8.4), (4.1, 4.9)), moss=t.r.uniform(0.1, 0.5), shade=0.8)
                M = Matrix.Translation((sx + t.r.uniform(-0.2, 0.2), sy + t.r.uniform(-0.2, 0.2), z + h / 2 - 0.03))
                t.v[k0:] = [M @ p for p in t.v[k0:]]
                z += h * 0.9
            del yaw
        for _ in range(10):
            s = t.r.uniform(0.25, 0.6)
            gw.rock(t, Vector((max(-1.6, min(1.6, t.r.gauss(0, 0.8))) * w, max(-1.6, min(1.6, t.r.gauss(0, 0.8))) * w, 0.02)), (s * 1.5, s, 0.07), 0.12, beds=((4.1, 4.9), (7.5, 8.4)), shade=0.8)
        t.box_hull(0.7)
    return fn


def gravel(L, W, H, stones):
    def fn(t):
        t.mound(L, W, H, SCREE, 4.0, 0.05, 0.55, moss=0.05)
        for i in range(stones):                                          # river cobbles, rounder than the wall's rubble
            p = t.on_top()
            s = t.r.choice([0.22, 0.3, 0.4, 0.55, 0.8])
            t.boulder((p.x, p.y, p.z), (s * 1.35, s, s * 0.62), 1 if s < 0.6 else 2, 0.15, sink=0.3)
    return fn


def bank(L):
    def fn(t):
        t.mound(L, 2.6, 0.72, SCREE, 4.0, 0.08, 0.35, moss=0.12, square=True)
        t.v = [p + Vector((L / 2, 0, 0)) for p in t.v]
        P_, C_, nx, ny = t.top
        t.top = {k: p + Vector((L / 2, 0, 0)) for k, p in P_.items()}, C_, nx, ny
        for _ in range(int(L * 0.9)):
            p = t.on_top()
            s = t.r.choice([0.25, 0.35, 0.5, 0.7])
            t.slot = A
            gw.rock(t, p + Vector((0, 0, s * 0.05)), (s * 1.5, s, s * 0.6))
    return fn


def crust(L, W, H):
    def fn(t):
        t.mound(L, W, H, CRUST, 4.0, 0.05, 0.45, moss=-0.4)
        for _ in range(7):                                                # plates that the heat has lifted
            p = t.on_top()
            s = t.r.uniform(0.5, 1.1)
            k0, q = len(t.v), t.r.uniform(0, 6.28)
            n = t.r.choice([5, 6, 7])
            e = [Vector((math.cos(q + 6.283 * k / n) * s * t.r.uniform(0.7, 1), math.sin(q + 6.283 * k / n) * s * t.r.uniform(0.6, 0.9), 0)) for k in range(n)]
            M = Matrix.Translation(p + Vector((0, 0, 0.05))) @ Euler((t.r.uniform(-0.28, 0.28), t.r.uniform(-0.28, 0.28), 0)).to_matrix().to_4x4()
            up, dn = [M @ (v + Vector((0, 0, 0.09))) for v in e], [M @ (v * 1.05 - Vector((0, 0, 0.12))) for v in e]
            ou, ov = t.r.random(), t.r.random()
            t.slot = CRUST
            t.quad(up, [(v.x / 4 + ou, v.y / 4 + ov) for v in e], [(1, 0, 0, 1)] * n)
            for k in range(n):
                j = (k + 1) % n
                t.quad([dn[k], dn[j], up[j], up[k]], [(e[k].x / 4 + ou, e[k].y / 4 + ov + 0.05), (e[j].x / 4 + ou, e[j].y / 4 + ov + 0.05), (e[j].x / 4 + ou, e[j].y / 4 + ov), (e[k].x / 4 + ou, e[k].y / 4 + ov)], [(0.6, 0, 0, 1)] * 4)
            del k0
    return fn


def field_wall(L, H, W, breach):
    """Dry-stone field wall that thirty years have pulled down: courses with staggered joints, a breach, the fallen stones beside it. breach: (middle, half width) as shares of L."""
    def fn(t):
        r = t.r
        t.mound(L + 1.6, W + 1.7, 0.24, SCREE, 4.0, 0.06, 0.25, moss=0.35, square=True)
        ph = [r.uniform(0, 6.28) for _ in range(3)]

        def high(x):
            u = x / L + 0.5
            h = H * (0.86 + 0.12 * math.sin(2.1 * x + ph[0]) + 0.08 * math.sin(5 * x + ph[1]))
            h *= 0.16 + 0.84 * ss(0.6, 1.7, abs(u - breach[0]) / breach[1])
            return h * ss(-0.02, 0.12, min(u, 1 - u) + 0.05)
        z, k = -0.12, 0
        while z < H:
            c = r.uniform(0.21, 0.30) if z < H * 0.6 else r.uniform(0.15, 0.22)
            x = -L / 2 + r.uniform(0, 0.35)
            while x < L / 2 - 0.2:
                s = r.uniform(0.42, 0.95) if k % 3 else r.uniform(0.7, 1.15)
                if z + c * 0.6 < high(x + s / 2):
                    gw_slot = A if r.random() < 0.82 else B
                    t.slot = gw_slot
                    gw.rock(t, Vector((x + s / 2, r.uniform(-0.05, 0.05), z + c / 2)), (s * 1.12, W * (1.08 - 0.22 * z / H) * r.uniform(0.92, 1.1), c * 1.3), 0.045, moss=r.uniform(0.25, 0.8), shade=0.82, yaw=r.gauss(0, 0.05))
                x += s
            z += c
            k += 1
        for _ in range(int(L * 3.2)):                                     # what fell: most at the breach
            x = L * (breach[0] - 0.5) + r.gauss(0, L * breach[1] * 1.1) if r.random() < 0.65 else r.uniform(-L / 2, L / 2)
            s = r.choice([0.28, 0.36, 0.5, 0.62])
            y = r.choice((-1, 1)) * (W * 0.5 + abs(r.gauss(0.1, 0.38)))
            t.slot = A
            gw.rock(t, Vector((max(-L / 2 - 0.4, min(L / 2 + 0.4, x)), y, s * 0.16)), (s * 1.5, s, s * 0.6), 0.35, moss=r.uniform(0.2, 0.7))
        u0 = [i / 24 for i in range(25) if high((i / 24 - 0.5) * L) > 0.6 * H]     # a hull per standing part
        runs = []
        for u in u0:
            if runs and u - runs[-1][1] < 0.06:
                runs[-1][1] = u
            else:
                runs.append([u, u])
        for a, b in runs:
            if b - a > 0.08:
                x0, x1 = (a - 0.5) * L - 0.1, (b - 0.5) * L + 0.1
                t.hulls.append([Vector((x, y, q)) for x in (x0, x1) for y in (-W / 2, W / 2) for q in (-0.2, H * 0.85)])
    return fn


G = {
    'Boulder_a': boulders((0, 0, 3.4, 2.7, 2.3, 4)), 'Boulder_b': boulders((0, 0, 2.5, 2.1, 1.9, 3), (1.7, 0.7, 1.2, 0.9, 0.7, 2)), 'Boulder_c': boulders((0, 0, 1.7, 1.4, 1.1, 3)),
    'Boulder_d': boulders((0, 0, 4.4, 2.6, 1.6, 4), (-2.1, 1.0, 1.5, 1.2, 0.9, 3), (1.9, -1.2, 0.9, 0.8, 0.5, 2)),
    'Slate_a': slates(8, 1.7, ((0, 0),)), 'Slate_b': slates(5, 1.3, ((0, 0), (1.3, 0.9))),
    'Gravel_a': gravel(10, 4.4, 0.42, 30), 'Gravel_b': gravel(6.5, 3.2, 0.3, 18), 'Gravel_c': gravel(14, 5.0, 0.5, 38),
    'Bank_a': bank(8), 'Bank_b': bank(6),
    'CraterRim_a': lambda t: t.rim(2.6, 0.42, 0.6), 'CraterRim_b': lambda t: t.rim(3.8, 0.60, 0.9), 'CraterRim_c': lambda t: t.rim(5.2, 0.75, 1.1),
    'FieldWall_a': field_wall(7.0, 1.35, 0.62, (0.62, 0.16)), 'FieldWall_b': field_wall(5.0, 0.95, 0.58, (0.30, 0.24)), 'FieldWall_c': field_wall(6.0, 1.95, 0.85, (0.92, 0.18)),
    'RadCrust_a': crust(8, 6.5, 0.22), 'RadCrust_b': crust(5, 4.4, 0.16), 'RadCrust_c': crust(11, 5.0, 0.26),
}


def bank_plants(L):
    m = gw.PL.Mesh(int(L * 77))
    r = m.r
    x = 0.3
    while x < L - 0.2:
        y = r.choice([-0.45, -0.2, 0.15, 0.4]) + r.uniform(-0.2, 0.2)
        z = 0.55 - 0.55 * abs(y)
        k0, k = len(m.v), r.random()
        if k < 0.30:
            m.star('Bramble', r.uniform(0.6, 0.9), 4, (34, 54), bend=34, segs=2, spread=0.08, wind=0.4)
        elif k < 0.62:
            h = r.uniform(0.45, 0.8)
            m.star('Tussock', h, 5, (36, 50), bend=26, segs=2, spread=0.03)
            m.dome('TussockTop', h * 1.2, h * 0.4, z=h * 0.16, ao=0.95)
        elif k < 0.74:
            m.star('Thorn', r.uniform(1.1, 1.8), 4, (14, 30), spread=0.1, wind=0.3)
        elif k < 0.88:
            m.star('BrackenDead', r.uniform(0.5, 0.75), 4, (44, 62), spread=0.06, wind=0.3)
        else:
            m.star('Broom', r.uniform(0.7, 1.1), 4, (18, 38), spread=0.06, wind=0.4)
        m.v[k0:] = [p + Vector((x, y, z)) for p in m.v[k0:]]
        x += r.uniform(0.12, 0.36)
    return m


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mats = [bpy.data.materials.new(n) for n in ('MI_VEL_StrataA', 'MI_VEL_StrataB', 'MI_VEL_Scree', 'MI_VEL_RadCrust')]
    bpy.data.materials.new('MI_VEL_Plants')
    only = [a for a in (sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else [])]      # names: make just these and leave the other files
    out = json.load(open(gw.OUT + 'land.json')) if only else {}
    for name, fn in G.items():
        if only and not any(name.startswith(q) for q in only):
            continue
        t = Land(name)
        fn(t)
        t.shade()
        used = sorted(set(t.mi))
        me = gw.to_mesh('SM_VEL_' + name, t.v, t.f, t.uv, t.col, mi=[used.index(i) for i in t.mi], angle=45)
        for i in used:
            me.materials.append(mats[i])
        me.use_fake_user = True
        gw.check_facing(me)
        out[me.name] = gw.info(me, t.hulls)
        gw.export(me.name, me, t.hulls)
        if name.startswith('Bank'):
            fm = bank_plants(8 if name == 'Bank_a' else 6).to_mesh('SM_VEL_Fringe_' + name)
            fm.use_fake_user = True
            out[fm.name] = dict(gw.info(fm, []), fringe=True)
            gw.export(fm.name, fm, [])
        print('LAND', name, out[me.name]['tris'], out[me.name]['min'], out[me.name]['max'], len(t.hulls), flush=True)
    json.dump(out, open(gw.OUT + 'land.json', 'w'), indent=1)
    for m in bpy.data.materials:
        m.use_fake_user = True
    bpy.ops.wm.save_as_mainfile(filepath='V:/RR_Velbert/blender/heath/%s.blend' % ('land_new' if only else 'land'))


main()
