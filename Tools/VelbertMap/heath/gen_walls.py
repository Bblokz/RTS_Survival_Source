"""Rock wall pieces of Ger_Velbert (Blender 4.0, background): blocks cut on the bed table of strata.py.

    blender -b --factory-startup -P gen_walls.py [-- --only S12_a,..]   -> V:/RR_Velbert/heath/fbx/SM_VEL_Wall_*.fbx, walls.json, V:/RR_Velbert/blender/heath/walls.blend
Frame (Unreal axes, metres here, cm in the file): +X along the lip, +Y to the low side, pivot on the lip at the start of the piece, z 0 = lip.
Every piece begins and ends on the same profile, so any piece fits any other whose bed level (l0, l1) agrees.
Vertex colour: R shade (1 = open), G moss, B iron seep, A rock (0 = turf that takes the colour of the landscape).
"""
import json
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import strata as st  # noqa: E402

OUT = 'V:/RR_Velbert/heath/'
BLEND = 'V:/RR_Velbert/blender/heath/walls.blend'
DEEP = -10.3                                    # the mesh reaches this far down; what is too much stands in the ground
HM = {s: np.load(OUT + 'tex/height_%s.npy' % s) for s in 'AB'}
LEVEL = 1.05                                    # bed level 1 lies this much higher than level 0

# name: length m, bend deg (+ = towards the low side), sheet, start in the sheet, bed level at start and end, shape
P = {
    'S12_a': (12, 0, 'A', 0.0, 0, 0, dict(rib=[(3.6, 2.6, 0.55)], gully=[(8.6, 1.6, 0.55)])),
    'S12_b': (12, 0, 'A', 4.3, 0, 0, dict(rib=[(8.8, 3.0, 0.75)], gully=[(4.4, 1.2, 0.5)], fold=-0.9)),
    'S12_c': (12, 0, 'B', 2.0, 0, 0, dict(rib=[(2.4, 1.8, 0.5), (9.6, 2.0, 0.6)], gully=[(6.2, 1.8, 0.45)], fold=0.7)),
    'S12_d': (12, 0, 'A', 7.7, 0, 1, dict(rib=[(6.0, 2.4, 0.8)], gully=[(9.4, 1.0, 0.5)])),
    'S12_e': (12, 0, 'A', 1.9, 1, 0, dict(rib=[(9.0, 2.2, 0.6)], gully=[(5.0, 1.4, 0.6)])),
    'S12_f': (12, 0, 'B', 6.4, 1, 1, dict(rib=[(4.6, 2.6, 0.7)], gully=[(1.9, 0.9, 0.4), (9.2, 1.4, 0.5)], fold=-0.8)),
    'S12_g': (12, 0, 'A', 5.9, 1, 1, dict(rib=[(2.2, 1.6, 0.5), (8.0, 2.4, 0.5)], gully=[(5.4, 1.2, 0.6)], fold=0.6)),
    'S12_h': (12, 0, 'B', 9.0, 0, 1, dict(rib=[(8.4, 2.4, 0.6)], gully=[(3.4, 1.6, 0.5)])),
    'S12_Broken': (12, 0, 'A', 3.1, 0, 0, dict(slide=(6.0, 3.6), gully=[(6.0, 3.4, 0.7)])),
    'S9_a': (9, 0, 'A', 2.6, 0, 0, dict(rib=[(5.8, 2.2, 0.6)], gully=[(2.6, 1.0, 0.5)])),
    'S9_b': (9, 0, 'B', 4.8, 0, 0, dict(rib=[(2.8, 1.8, 0.5)], gully=[(6.2, 1.4, 0.5)], fold=0.8)),
    'S9_c': (9, 0, 'A', 8.8, 1, 1, dict(rib=[(6.4, 1.8, 0.6)], gully=[(3.2, 1.2, 0.6)], fold=-0.6)),
    'S9_d': (9, 0, 'B', 0.7, 0, 1, dict(rib=[(4.2, 2.0, 0.6)])),
    'S9_e': (9, 0, 'A', 5.2, 1, 0, dict(rib=[(3.0, 1.8, 0.5)], gully=[(6.6, 1.2, 0.5)])),
    'S9_Broken': (9, 0, 'B', 7.3, 0, 0, dict(slide=(4.5, 3.0), gully=[(4.5, 2.8, 0.7)])),
    'S6_a': (6, 0, 'A', 6.8, 0, 0, dict(rib=[(3.0, 1.8, 0.5)])),
    'S6_b': (6, 0, 'B', 3.4, 1, 1, dict(gully=[(3.0, 1.2, 0.5)])),
    'Out22_a': (8, -22.5, 'A', 1.2, 0, 0, dict(rib=[(4.0, 2.2, 0.6)])),
    'Out22_b': (8, -22.5, 'B', 5.6, 1, 1, dict(rib=[(2.6, 1.6, 0.4), (6.0, 1.4, 0.4)], gully=[(4.4, 0.8, 0.4)])),
    'Out45_a': (8, -45, 'A', 3.8, 0, 0, dict(rib=[(4.0, 2.4, 0.5)])),
    'Out45_b': (8, -45, 'A', 8.3, 1, 1, dict(gully=[(3.4, 1.0, 0.5)], rib=[(5.6, 1.6, 0.4)])),
    'In22_a': (8, 22.5, 'A', 6.1, 0, 0, dict(gully=[(4.2, 1.8, 0.5)])),
    'In22_b': (8, 22.5, 'B', 0.4, 1, 1, dict(rib=[(2.6, 1.6, 0.5)], gully=[(5.6, 1.2, 0.4)])),
    'In45_a': (8, 45, 'A', 9.2, 0, 0, dict(gully=[(4.0, 2.2, 0.4)])),
    'In45_b': (8, 45, 'B', 2.9, 1, 1, dict(gully=[(4.6, 1.8, 0.4)])),
    'Out22_c': (8, -22.5, 'A', 7.2, 0, 1, dict(rib=[(5.2, 2.0, 0.6)], gully=[(2.4, 1.0, 0.5)])),
    'Out22_d': (8, -22.5, 'A', 2.2, 1, 0, dict(rib=[(2.8, 1.8, 0.6)], gully=[(5.8, 0.9, 0.5)])),
    'Out22_e': (8, -22.5, 'B', 8.1, 0, 0, dict(rib=[(4.6, 2.6, 0.7)])),
    'Out45_c': (8, -45, 'B', 1.4, 0, 1, dict(rib=[(3.0, 1.8, 0.5)], gully=[(5.2, 0.9, 0.5)])),
    'In22_c': (8, 22.5, 'A', 3.3, 0, 1, dict(gully=[(2.8, 1.4, 0.5)], rib=[(5.4, 1.6, 0.5)])),
    'In22_d': (8, 22.5, 'A', 8.6, 1, 0, dict(rib=[(3.6, 1.8, 0.6)])),
    'EndR': (5, -65, 'A', 4.9, 0, 0, dict(end='R')),
    'EndL': (5, -65, 'A', 0.6, 0, 0, dict(end='L')),
}


class PL:
    """Card builder of the Kursk steppe set (read only), on the heath's own atlas."""
    ns = {'__name__': 'cards', '__file__': __file__}
    _s = open('D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Kursk/Vegetation/build_veg_meshes.py', encoding='utf-8').read()
    _s = _s[:_s.index('# ---- crushable plants')].replace('os.path.join(HERE, "atlas_cells.json")', '"V:/RR_Velbert/heath/plant_cells.json"').replace('M_KUV', 'MI_VEL_Plants')
    exec(compile(_s, 'kursk_cards', 'exec'), ns)
    Mesh = ns['Mesh']


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Wall:
    def __init__(self, name):
        self.name = name
        self.W, self.bend, self.sheet, self.u0, self.l0, self.l1, self.shape = P[name]
        self.r = random.Random(name)
        self.v, self.f, self.uv, self.col, self.hulls, self.mi, self.slot = [], [], [], [], [], [], 0
        s = sum(ord(c) * (i + 7) for i, c in enumerate(name))
        q = np.random.default_rng(s)
        self.ph = q.uniform(0, 6.28, (6, 2))
        self.k = [(q.uniform(0.5, 1.4), q.uniform(0.3, 1.1)) for _ in range(6)]
        self.seep = [(q.uniform(1.2, self.W - 1.2), q.uniform(0.35, 0.8), q.uniform(0.5, 1)) for _ in range(max(1, int(self.W / 6)))]

        self.bites = [(q.uniform(1.6, self.W - 1.6), q.uniform(0.7, 1.5), q.uniform(0.7, 1.15)) for _ in range(max(1, round(self.W / 5.5)))]       # turf gone, rock up to the top
        self.sods = [(q.uniform(0.8, self.W - 0.8), q.uniform(0.35, 0.8), q.uniform(0.5, 1.0)) for _ in range(max(1, round(self.W / 3.2)))]          # turf hangs down
        self.ledges = []
        self.brk = sorted(q.uniform(1.0, self.W - 1.0, max(2, round(self.W / 2.6))))        # big joints: the face steps there
        self.val = [0.0] + list(np.clip(q.normal(0, 0.42, len(self.brk) - 1), -0.7, 0.75)) + [0.0]

    def step(self, xc, z):
        i = int(np.searchsorted(self.brk, xc + 0.35 * math.sin(0.7 * z + self.ph[5][0])))
        return self.val[i] * float(ss(0.3, 2.2, -z))

    def bite(self, x):
        return max(a * np.exp(-np.abs((x - c) / w) ** 3) for c, w, a in self.bites) * self.ends(x)

    def sod(self, x):
        return max(a * np.exp(-((x - c) / w) ** 2) for c, w, a in self.sods) * self.ends(x) * (1 - np.minimum(1, self.bite(x)))

    # ---- shape ----
    def ends(self, x):
        """0 at both ends of the piece, 1 inside."""
        return ss(0.0, 0.9, x) * ss(0.0, 0.9, self.W - x)

    def level(self, x):
        a = self.l0 + (self.l1 - self.l0) * ss(0.15, 0.85, x / self.W)
        return LEVEL * a + self.shape.get('fold', 0) * np.sin(np.pi * np.clip(x / self.W, 0, 1)) ** 2

    def bed_z(self, zs, x):
        """Height below the lip of the sheet height zs (10 = lip)."""
        z = zs - 10.0
        for _ in range(12):
            z = zs - 10.0 + self.level(x) * ss(0.7, 3.0, -z)
        return z

    def macro(self, x, z):
        h = -z
        d = 0.10 + 1.45 * np.clip(h / 9.0, 0, 1.2) ** 0.85
        n = sum(np.sin(a * x + p[0]) * np.sin(b * z + p[1]) for (a, b), p in zip(self.k, self.ph)) / 6
        m = 0.42 * n
        for c, w, a in self.shape.get('rib', []):
            m = m + a * np.exp(-((x - c) / w * 1.6) ** 2) * ss(0.2, 3.5, h)
        for c, w, a in self.shape.get('gully', []):
            m = m - a * np.exp(-((x - c - 0.25 * np.sin(z)) / w * 1.7) ** 2) * ss(0.0, 2.0, h)
        d = d + m * self.ends(x)
        return np.maximum(d, 0.02 + 0.05 * h)

    def lip(self, x):
        """How far the turf hangs over (+) or lies back (-)."""
        e = 0.16 * np.sin(1.9 * x + self.ph[0][0]) + 0.13 * np.sin(4.3 * x + self.ph[1][0]) + 0.10 * np.sin(0.8 * x + self.ph[2][0])
        if 'slide' in self.shape:
            c, w = self.shape['slide']
            e = e - 0.85 * np.exp(-((x - c) / w * 1.5) ** 2)
        e = e + 0.55 * np.interp(x, [0] + list(self.brk) + [self.W], [0] + [(a + b) / 2 for a, b in zip(self.val, self.val[1:])] + [0])
        return 0.12 + (e - 1.15 * self.bite(x) + 0.16 * self.sod(x)) * self.ends(x)

    def place(self, x, d, z):
        b = math.radians(self.bend)
        if abs(b) < 1e-6:
            return Vector((x, d, z))
        R = self.W / b
        a = x / R
        return Vector((R * math.sin(a) - d * math.sin(a), R * (1 - math.cos(a)) + d * math.cos(a), z))

    def quad(self, pts, uvs, cols):
        k = len(self.v)
        self.v += pts
        self.f.append(list(range(k, k + len(pts))))
        self.uv.append(uvs)
        self.col.append(cols)
        self.mi.append(self.slot)

    # ---- blocks ----
    def bed(self, k, sheet, xa, xb, dz=0.0):
        """All blocks of one bed between xa and xb: rounded front, top and sides that run back into the hill."""
        kind, stand = st.SHEETS[sheet][k][2:]
        n_beds = len(st.SHEETS[sheet])
        jj, bl = st.joints(sheet, k), st.blocks(sheet, k)
        self.slot = 'AB'.index(sheet)
        a = []
        for t in range(int(self.u0 // st.TILE), int((self.u0 + self.W) // st.TILE) + 1):
            a += [(j + t * st.TILE - self.u0, i) for i, j in enumerate(jj)]
        a = [(x, i) for x, i in a]
        spans = []
        for q, (x, i) in enumerate(a):
            x1 = a[q + 1][0] if q + 1 < len(a) else x + 2
            lo, hi = max(xa, x), min(xb, x1)
            if hi - lo > 0.02:
                spans.append([lo, hi, i])
        if len(spans) > 1 and spans[0][1] - spans[0][0] < 0.3:      # slivers at the ends join their neighbour
            spans[1][0] = spans[0][0]
            spans.pop(0)
        if len(spans) > 1 and spans[-1][1] - spans[-1][0] < 0.3:
            spans[-2][1] = spans[-1][1]
            spans.pop()
        hard = kind in 'SIW'
        cellx, cellz = {'S': (0.62, 0.55), 'I': (0.6, 0.4), 'W': (0.5, 0.5), 'H': (0.55, 0.42), 'C': (0.8, 0.4), 'E': (0.55, 0.4)}[kind]
        for lo, hi, i in spans:
            w = hi - lo
            fall = 0.0
            if kind in 'SW' and lo > 0.3 and hi < self.W - 0.3:
                p = 0.05 if 'slide' not in self.shape else 0.05 + 0.5 * math.exp(-(((lo + hi) / 2 - self.shape['slide'][0]) / self.shape['slide'][1]) ** 2 * 2)
                if self.r.random() < p:
                    fall = self.r.uniform(0.35, 0.65)                # this block lies at the foot now
            e = min(0.09 if kind != 'W' else 0.12, w * 0.2)
            nx = max(1, round((w - 2 * e) / cellx))
            xs = np.concatenate([[lo], np.linspace(lo + e, hi - e, nx + 1), [hi]]) if hard else np.linspace(lo, hi, max(2, round(w / cellx)) + 1)
            z0s = st.edge(sheet, k, (xs + self.u0) % st.TILE) if k else np.full_like(xs, 0.0)
            z1s = st.edge(sheet, k + 1, (xs + self.u0) % st.TILE) if k + 1 < n_beds else np.full_like(xs, 10.0)
            th = float(np.mean(z1s - np.maximum(z0s, 0)))
            ez = min(0.09, th * 0.2)
            nz = max(1, round((float(np.mean(z1s - z0s)) - 2 * ez) / cellz))
            ts = np.linspace(0, 1, nz + 1)
            if dz == 0 and k == 0:
                z0s = z0s * 0 - 0.15
            col_h = (z1s - z0s)
            rows = []
            if hard:
                f0 = ez / np.maximum(col_h, 0.05)
                rows = [z0s] + [z0s + col_h * (f0 + (1 - 2 * f0) * t) for t in ts] + [z1s]
            else:
                rows = [z0s + col_h * t for t in ts]
            Z = np.array(rows)                                      # rows x cols, sheet heights
            X = np.repeat(xs[None], len(rows), 0)
            z = np.array([[float(self.bed_z(Z[a_, b_] + dz, X[a_, b_])) for b_ in range(Z.shape[1])] for a_ in range(Z.shape[0])])
            if z.max() < DEEP:
                continue
            z = np.maximum(z, DEEP)
            U, V_ = X + self.u0, np.clip(Z, 0.03, 9.97)
            ends = self.ends(X)
            push, tu, tz = bl[i][:3]
            hm = HM[sheet]
            n = hm.shape[0]
            rough = hm[np.clip(((10 - V_) / 10 * n).astype(int), 0, n - 1), ((U % 10) / 10 * n).astype(int) % n]
            d = self.macro(X, z) + stand * (0.85 + 0.15 * ends) + (push * 1.25 + tu * 1.5 * (X - (lo + hi) / 2) + tz * 1.6 * (z - z.mean())) * ends + 0.55 * np.clip(rough, -0.12, 0.12) * ends - fall
            jag = np.array([[self.r.uniform(-1, 1) for _ in xs] for _ in rows])
            d = d + self.step((lo + hi) / 2, float(z.mean())) * (1.0 if hard else 0.8)
            d = d + jag * {'S': 0.03, 'I': 0.03, 'W': 0.06, 'H': 0.07, 'C': 0.03, 'E': 0.05}[kind] * ends
            if hard:
                bev = {'S': 0.10, 'I': 0.05, 'W': 0.13}[kind]
                d[0] -= bev
                d[-1] -= bev * 1.2
                d[1:-1, 0] -= bev * ends[1:-1, 0]
                d[1:-1, -1] -= bev * ends[1:-1, -1]
            if kind == 'E':                                         # soil under the turf falls back to the lip
                d = np.minimum(d * 0.8 + 0.02, np.array([[float(self.lip(np.float64(x_))) - 0.02 for x_ in xs]] * len(rows)) + 0.10 * np.linspace(1, 0, len(rows))[:, None])
            R, C = d.shape
            grid = [[self.place(float(X[a_, b_]), float(d[a_, b_]), float(z[a_, b_])) for b_ in range(C)] for a_ in range(R)]
            uvs = np.stack([U / st.TILE, V_ / st.TILE], -1)
            c = [[self.paint(float(X[a_, b_]), float(z[a_, b_]), kind, rel=(a_ / (R - 1))) for b_ in range(C)] for a_ in range(R)]
            for a_ in range(R - 1):
                for b_ in range(C - 1):
                    if max(z[a_ + 1, b_], z[a_ + 1, b_ + 1]) <= DEEP + 1e-3:
                        continue
                    ids = [(a_, b_), (a_ + 1, b_), (a_ + 1, b_ + 1), (a_, b_ + 1)]      # faces the low side
                    self.quad([grid[p][q] for p, q in ids], [tuple(uvs[p, q]) for p, q in ids], [c[p][q] for p, q in ids])
            back = (1.5 if kind == 'W' else 0.62) if hard else 0.30
            if kind in 'SW' and hi - lo > 0.6:
                self.ledges.append(((lo + hi) / 2, float(d[-1].mean()) - 0.16, float(z[-1].mean()) + 0.03, hi - lo))
            rim = [[(R - 1, b_) for b_ in range(C)][::-1]]                                  # top
            if hard:
                rim += [[(a_, C - 1) for a_ in range(R)], [(a_, 0) for a_ in range(R)][::-1]]
            if stand > 0.2:
                rim += [[(0, b_) for b_ in range(C)]]                                          # underside of an overhang
            for s_i, side in enumerate(rim):
                for (p, q) in zip(side, side[1:]):
                    bk = []
                    for (a_, b_) in (q, p):
                        lift = 0.05 if s_i == 0 else 0.0
                        bk.append(self.place(float(X[a_, b_]), float(d[a_, b_]) - back, float(z[a_, b_]) + lift))
                    vv = V_[p] / st.TILE
                    mid = float((np.mean(Z[0]) + np.mean(Z[-1])) / 20)
                    t = back / st.TILE * (1 if mid > vv else -1)
                    if s_i == 0 or s_i == 3:
                        uv = [tuple(uvs[p]), tuple(uvs[q]), (uvs[q][0], uvs[q][1] + t), (uvs[p][0], uvs[p][1] + t)]
                    else:
                        su = (1 if s_i == 2 else -1) * back / st.TILE
                        uv = [tuple(uvs[p]), tuple(uvs[q]), (uvs[q][0] + su, uvs[q][1]), (uvs[p][0] + su, uvs[p][1])]
                    ca, cb = c[p[0]][p[1]], c[q[0]][q[1]]
                    if s_i == 0:                                    # ledges gather moss and earth
                        ca, cb = [(x_[0], min(1, x_[1] + 0.30), x_[2] * 0.5, x_[3]) for x_ in (ca, cb)]
                    self.quad([grid[p[0]][p[1]], grid[q[0]][q[1]], bk[0], bk[1]], uv, [ca, cb, cb, ca])

    def paint(self, x, z, kind, rel=0.5):
        moss = 0.12 + 0.30 * max(0.0, math.sin(0.9 * x + self.ph[3][0]) * math.sin(0.5 * z + self.ph[3][1])) + 0.25 * float(ss(6.0, 9.5, -z))
        if kind in 'HC':
            moss *= 0.25
        seep = 0.0
        for c, w, a in self.seep:
            seep = max(seep, a * math.exp(-((x - c - 0.12 * math.sin(z * 1.7)) / w) ** 2) * float(ss(2.4, 4.2, -z)) * (1 - 0.35 * float(ss(6, 9.5, -z))))
        return (1.0, moss, seep * float(self.ends(np.float64(x))), 1.0)

    # ---- turf ----
    def turf(self):
        n = max(4, round(self.W / 0.4))
        xs = np.concatenate([[-0.25], np.linspace(0, self.W, n + 1), [self.W + 0.25]])
        prof = [(-3.5, -0.35, 0.0), (-3.2, 0.02, 0.0), (-1.9, 0.03, 0.0), (-0.9, 0.06, 0.0), (-0.25, 0.09, 0.0), (0.16, 0.0, 0.06), (0.27, -0.16, 0.45), (0.10, -0.42, 0.95), (-0.30, -0.62, 1.0)]
        rows = []
        for j, (d, z, a) in enumerate(prof):
            row = []
            for x in xs:
                en = float(self.ends(np.float64(x)))
                out = 0.02 if x < 0 or x > self.W else 0.0
                e = float(self.lip(np.float64(x)))
                k = ss(-1.2, -0.2, d)
                dz = (0.05 * math.sin(2.7 * x + self.ph[4][0] + j) + 0.13 * math.sin(1.1 * x + self.ph[4][1]) * math.sin(3.1 * x) + 0.05 * self.r.uniform(-1, 1) - 0.10 * float(self.bite(np.float64(x)))) * en * (1 if 2 < j < 7 else 0.12)
                sd = float(self.sod(np.float64(x)))
                sag = -0.10 * max(0, e) * (j in (5, 6)) - sd * (0, 0, 0, 0, 0, 0.10, 0.45, 0.60, 0.40)[j] + 0.12 * float(self.bite(np.float64(x))) * (j > 5)
                row.append((self.place(float(x), d + float(k) * e + (0.05 * self.r.uniform(-1, 1) * en if j > 3 else 0), z + dz + sag - out), (float((x + self.u0) / 10), 0.935 + 0.05 * abs(((d + 3) * 1.0) % 1.2 - 0.6) / 0.6 if j < 6 else 0.985 - 0.06 * (j - 6)),
                            (1.0, 0.25, 0.0, a)))
            rows.append(row)
        for a, b in zip(rows, rows[1:]):
            for i in range(n + 2):
                q = [a[i], a[i + 1], b[i + 1], b[i]]                  # faces up: Unreal draws only the front
                self.quad([p[0] for p in q], [p[1] for p in q], [p[2] for p in q])

    def build(self):
        for k in (1, 2, 3):                                    # what lies under the sheet's foot: the same beds once more
            self.bed(k, 'A', 0.0, self.W, -2.95)
        for k in range(len(st.SHEETS['A'])):             # both ends are always sheet A, so any piece fits any other; B sets in at another place in every bed
            if self.sheet == 'A':
                self.bed(k, 'A', 0.0, self.W)
            else:
                a, b = self.r.uniform(0.5, 2.4), self.W - self.r.uniform(0.5, 2.4)
                self.bed(k, 'A', 0.0, a)
                self.bed(k, 'B', a, b)
                self.bed(k, 'A', b, self.W)
        self.slot = 0
        self.turf()
        if 'slide' in self.shape:
            self.debris(*self.shape['slide'])
        # collision: one hull per 3 m, from behind the lip to the face
        n = max(2, math.ceil(self.W / 3.0))
        for i in range(n):
            a, b = self.W * i / n, self.W * (i + 1) / n
            self.hulls.append([self.place(x, d, z) for x in (a, b) for d, z in ((-2.6, -0.03), (0.08, -0.03), (1.65, DEEP), (-2.6, DEEP))])
        return self

    def debris(self, c, w):
        """Blocks of the slide lie on a cone in front of the gap."""
        for i in range(26):
            x = c + self.r.gauss(0, w * 0.42)
            if not 0.6 < x < self.W - 0.6:
                continue
            t = self.r.random() ** 0.7
            d, z = 1.3 + 2.2 * t, -3.8 - 5.4 * t - 0.8 * abs(x - c) / w
            s = self.r.uniform(0.35, 1.0)
            rock(self, self.place(x, d, z), (s * self.r.uniform(1, 1.5), s, s * self.r.uniform(0.4, 0.7)), 0.45)

    def fringe(self):
        """What grows on the piece: cards on the plant atlas, in Blender's frame (y mirrored)."""
        m = PL.Mesh(sum(ord(c) * (i + 3) for i, c in enumerate(self.name)))
        r = m.r

        def at(x, d, z):
            p = self.place(float(x), float(d), float(z))
            return Vector((p.x, -p.y, p.z))

        def yaw(x):                                                # the card's front looks out over the low side
            a = math.radians(self.bend) * x / self.W
            return math.atan2(math.sin(a), -math.cos(a))

        lip = lambda x: float(self.lip(np.float64(x)))              # noqa: E731
        x = r.uniform(0.1, 0.5)
        while x < self.W - 0.1:                                       # grass over the edge
            b, s = float(self.bite(np.float64(x))), float(self.sod(np.float64(x)))
            if b < 0.45 and r.random() < 0.25 + 0.7 * s:
                m.card('Fringe', at(x, lip(x) - r.uniform(0.18, 0.34), -0.16), yaw(x) + r.uniform(-0.5, 0.5), r.uniform(0.45, 0.72) + 0.25 * s, r.uniform(108, 146), r.uniform(18, 40), 3, r.uniform(0.75, 1.0), wind=0.5, flip=r.random() < 0.5)
            x += r.uniform(0.5, 1.05)
        for c, w, a in self.sods + self.bites:                          # roots under sods and in the bites
            for _ in range(2):
                x = min(self.W - 0.3, max(0.3, c + r.uniform(-1, 1) * w * 0.7))
                m.card('Roots', at(x, lip(x) + 0.05, -0.28), yaw(x) + r.uniform(-0.4, 0.4), r.uniform(0.6, 1.15), r.uniform(160, 176), 0, 1, r.uniform(0.7, 1.0), wind=0.3, flip=r.random() < 0.5)
        drifts = [(r.uniform(0.6, self.W - 0.6), r.uniform(0.3, 2.0), r.uniform(0.5, 1.0)) for _ in range(r.choice([0, 1, 1, 2]) if self.W > 7 else r.choice([0, 0, 1]))]
        for _ in range(round(self.W * 1.9)):                              # heather and tussocks along the edge, in drifts
            if drifts and r.random() < 0.85:                           # plants of one drift touch each other
                c, back, w = r.choice(drifts)
                x, d = c + r.gauss(0, w * 1.1), max(0.1, back + r.gauss(0, w * 0.6))
                k = r.random() * 0.8
            elif r.random() < 0.3:
                x, d, k = r.uniform(0.3, self.W - 0.3), 0.15 + 2.6 * r.random(), r.random()
            else:
                continue
            x = min(self.W - 0.3, max(0.3, x))
            p = at(x, lip(x) - min(d, 2.9), 0.02)
            if k < 0.55:
                c, h = ('Heather' if r.random() < 0.65 else 'HeatherOld'), r.uniform(0.36, 0.66)
                m.star(c, h, 4, (30, 46), (p.x, p.y), spread=0.05)
                m.dome('HeatherTop', h * 1.5, h * 0.35, (p.x, p.y), z=h * 0.45, ao=0.95)
            else:
                h = r.uniform(0.4, 0.75)
                m.star('Tussock', h, 4, (36, 50), (p.x, p.y), bend=26, segs=2, spread=0.03)
                m.dome('TussockTop', h * 1.2, h * 0.4, (p.x, p.y), z=h * 0.16, ao=0.95)
        for x, d, z, w in r.sample(self.ledges, min(len(self.ledges), round(self.W * 0.75))):       # on the ledges
            if x < 0.4 or x > self.W - 0.4 or z < -8.6:
                continue
            k0 = len(m.v)
            c, h = r.choice([('Tussock', 0.42), ('Heather', 0.42), ('BrackenDead', 0.6), ('Bilberry', 0.3), ('Tussock', 0.5)])
            m.star(c, h * r.uniform(0.8, 1.25), 3, (28, 52), bend=20, segs=2, spread=0.02)
            if r.random() < 0.6:
                m.dome('Moss', min(w, 1.0) * r.uniform(0.6, 0.9), 0.05, wind=0.0)
            o = at(x, d, z)
            m.v[k0:] = [q + o for q in m.v[k0:]]
        if r.random() < 0.6 and self.W >= 8:
            x = r.uniform(1.5, self.W - 1.5)
            for _ in range(3):
                m.card('Bramble', at(x + r.uniform(-0.5, 0.5), lip(x) - 0.2, 0.05), yaw(x) + r.uniform(-0.6, 0.6), r.uniform(0.9, 1.4), r.uniform(60, 100), r.uniform(30, 60), 3, wind=0.4, flip=r.random() < 0.5)
        return m

    # ---- mesh ----
    def shade(self):
        tree = BVHTree.FromPolygons(self.v, self.f)
        dirs = []
        for i in range(28):
            u, a = (i + 0.5) / 28, i * 2.399963
            s = math.sqrt(u)
            dirs.append((s * math.cos(a), s * math.sin(a), math.sqrt(1 - u)))
        cache = {}
        for fi, f in enumerate(self.f):
            p = [self.v[i] for i in f]
            n = sum(((p[(j + 1) % len(p)] - p[j]).cross(p[(j + 2) % len(p)] - p[(j + 1) % len(p)]) for j in range(len(p))), Vector())
            if n.length < 1e-9:
                continue
            n.normalize()
            c = sum(p, Vector()) / len(p)
            for j, q in enumerate(p):
                key = (round(q.x, 1), round(q.y, 1), round(q.z, 1), round(n.x), round(n.y), round(n.z))
                if key not in cache:
                    o = q.lerp(c, 0.12) + n * 0.03
                    t = n.orthogonal().normalized()
                    bt = n.cross(t)
                    hit = 0.0
                    for dx, dy, dz in dirs:
                        g = tree.ray_cast(o, t * dx + bt * dy + n * dz, 2.6)
                        if g[0] is not None:
                            hit += 1 - 0.7 * g[3] / 2.6
                    cache[key] = max(0.0, 1 - hit / len(dirs) * 1.25)
                old = self.col[fi][j]
                self.col[fi][j] = (cache[key], old[1], old[2], old[3])


def rock(w, at, size, yaw_amp=0.5, beds=((3.45, 4.95), (7.5, 8.45), (0.65, 1.65)), moss=None, shade=0.5, yaw=None):
    """Broken block: a box with cut corners, mapped to a sandstone bed of the sheet."""
    r = w.r
    a, tx, ty = r.uniform(0, 6.28), r.uniform(-yaw_amp, yaw_amp), r.uniform(-yaw_amp, yaw_amp)
    a = a if yaw is None else yaw                                     # laid stones lie along the wall
    from mathutils import Euler
    M = Euler((tx, ty, a)).to_matrix()
    import bmesh
    h = Vector([q / 2 for q in size])
    small = max(size) < 0.3
    if small:                                                         # grit: a few points are enough
        pts = [Vector((r.gauss(0, 1), r.gauss(0, 1), r.gauss(0, 1))).normalized() for _ in range(7)]
        pts = [Vector((p.x * h.x, p.y * h.y, p.z * h.z)) for p in pts]
    else:
        b = bmesh.new()
        bmesh.ops.create_cube(b, size=2.0)
        tx_, ty_, kx, ky = r.uniform(0.6, 1.0), r.uniform(0.6, 1.0), r.uniform(-0.25, 0.25), r.uniform(-0.25, 0.25)
        for v in b.verts:                                             # wedge: the top is smaller and pushed aside
            if v.co.z > 0:
                v.co.x, v.co.y = v.co.x * tx_ + kx, v.co.y * ty_ + ky
            v.co += Vector([r.uniform(-0.13, 0.13) for _ in range(3)])
        for _ in range(r.randint(4, 7)):                              # corners and edges knocked off, some deep
            n = Vector([r.choice((-1, 1)) * r.uniform(0.35, 1) if r.random() < 0.8 else r.uniform(-0.15, 0.15) for _ in range(3)]).normalized()
            d = max(v.co.dot(n) for v in b.verts) * r.uniform(0.58, 0.93)
            bmesh.ops.bisect_plane(b, geom=b.verts[:] + b.edges[:] + b.faces[:], plane_co=n * d, plane_no=n, clear_outer=True)
        pts = [Vector((v.co.x * h.x, v.co.y * h.y, v.co.z * h.z)) for v in b.verts]
        b.free()
    bm = bmesh.new()
    vs = [bm.verts.new(p) for p in pts]
    g = bmesh.ops.convex_hull(bm, input=vs)
    bmesh.ops.delete(bm, geom=list({e for e in g['geom_interior'] + g['geom_unused'] if isinstance(e, bmesh.types.BMVert)}), context='VERTS')
    bmesh.ops.dissolve_limit(bm, angle_limit=0.12, verts=bm.verts, edges=bm.edges)
    bed = r.choice(beds)
    ou = r.uniform(0, 10)
    moss = r.uniform(0.3, 0.75) if moss is None else moss
    for f in bm.faces:
        n = f.normal
        ax = max(range(3), key=lambda i: abs(n[i]))
        i0, i1 = [(1, 2), (0, 2), (0, 1)][ax]
        uv, P_ = [], []
        for v in f.verts:
            t = (v.co[i1] / max(size[i1], 1e-3) + 0.5)
            h = min(bed[1] - bed[0], size[i1])
            uv.append(((ou + v.co[i0]) / 10, (bed[0] + t * h) / 10))
            P_.append(Vector(at) + M @ v.co)
        if P_[0].z > -99:
            w.quad(P_, uv, [(shade, moss, 0.0, 1.0)] * len(P_))
    bm.free()


SLATE = ((5.08, 5.32), (2.98, 3.32), (1.8, 2.2))        # shale and siltstone beds of sheet A


class Loose(Wall):
    """Talus, heaps and single blocks: same frame, but z 0 = ground at the foot, y = 0 at the wall's face."""

    def __init__(self, name):
        self.name, self.r = name, random.Random(name)
        self.v, self.f, self.uv, self.col, self.hulls, self.mi, self.slot = [], [], [], [], [], [], 0
        self.sheet = 'A'

    def cone(self, W, reach, high, seed):
        q = np.random.default_rng(seed)
        ph = q.uniform(0, 6.28, 8)
        nx, ny = max(6, round(W / 0.45)), max(5, round(reach / 0.4))
        self.slot = 1
        P_, C_ = {}, {}
        for i in range(nx + 1):
            x = W * i / nx
            side = math.sin(math.pi * i / nx) ** 0.6
            lobe = side * (0.72 + 0.28 * math.sin(2.2 * math.pi * x / W + ph[0]) + 0.10 * math.sin(5.1 * math.pi * x / W + ph[1]))
            for j in range(ny + 1):
                t = j / ny
                y = -0.9 + (reach * (0.35 + 0.65 * lobe) + 0.9) * t
                z = high * lobe * (1 - t) ** 1.35 + (0.10 * q.normal() + 0.10 * math.sin(3 * x + ph[2]) * math.sin(2.4 * y + ph[3])) * min(1, 4 * t * (1 - t)) * min(1, side * 2)
                if j == ny or i in (0, nx):
                    z = -0.25
                P_[i, j] = Vector((x, y, z))
                C_[i, j] = (0.75 + 0.25 * t, 0.15 + 0.5 * t, 0.0, float(1 - ss(0.72, 1.0, t)) * min(1.0, side * 1.6))
        for i in range(nx):
            for j in range(ny):
                k = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
                self.quad([P_[a] for a in k], [(P_[a].x / 4, (P_[a].y - P_[a].z * 0.6) / 4) for a in k], [C_[a] for a in k])
        self.slot = 0
        for _ in range(int(W * 1.6)):
            i, j = self.r.randint(1, nx - 1), min(ny - 1, int(ny * self.r.betavariate(3, 1.6)))
            s = self.r.choice([0.3, 0.4, 0.5, 0.7, 0.9, 1.3])
            rock(self, P_[i, j] + Vector((0, 0, s * 0.08)), (s * self.r.uniform(1, 1.7), s, s * self.r.uniform(0.35, 0.7)), 0.4)
        for _ in range(int(W * 2.5)):                                  # slate chips, more of them at the foot
            i, j = self.r.randint(1, nx - 1), min(ny - 1, int(ny * self.r.betavariate(3, 1.3)))
            s = self.r.uniform(0.25, 0.7)
            rock(self, P_[i, j] + Vector((0, 0, 0.03)), (s * self.r.uniform(1.2, 2.2), s, 0.08), 0.35, beds=SLATE, moss=self.r.uniform(0, 0.4), shade=0.7)
        n = max(1, round(W / 3))
        for i in range(n):
            a, b = W * i / n, W * (i + 1) / n
            m = min(nx, max(0, round((a + b) / 2 / W * nx)))
            y = P_[m, ny].y * 0.62
            if P_[m, 1].z > 0.7:
                self.hulls.append([Vector((x, yy, z)) for x in (a, b) for yy, z in ((-0.9, -0.3), (y, -0.3), (y * 0.8, P_[m, ny // 2].z), (-0.9, P_[m, 1].z))])
        return self

    def heap(self, n, rx, ry, big):
        """Fallen blocks, the big ones first and below."""
        for i in range(n):
            s = big * (1 - 0.75 * (i / n) ** 0.6) * self.r.uniform(0.8, 1.1)
            a, d = self.r.uniform(0, 6.28), math.sqrt(self.r.random())
            top = max(0.0, 1 - d) * big * 0.75 * (i > n * 0.25)
            flat = self.r.choice([0.22, 0.4, 0.6, 0.8])                 # slabs and lumps
            rock(self, Vector((rx * d * math.cos(a), ry * d * math.sin(a), top + s * flat * (0.18 if top == 0 else 0.3))), (s * self.r.uniform(1, 1.9), s, s * flat), 0.45)
        for i in range(n * 2 if n > 1 else 7):                            # and what broke off them
            s = self.r.uniform(0.14, 0.38)
            a, d = self.r.uniform(0, 6.28), self.r.uniform(0.6, 1.5)
            rock(self, Vector(((rx + big * 0.4) * d * math.cos(a), (ry + big * 0.4) * d * math.sin(a), s * 0.12)), (s * self.r.uniform(1, 1.8), s, s * self.r.uniform(0.35, 0.8)), 0.4)
        self.box_hull(0.55)
        self.skirt(rx + big * 0.75, ry + big * 0.65, 0.10 + 0.16 * big if n > 1 else 0.10)
        self.splinters(n * 2 if n > 1 else 4, rx + big * 0.5, ry + big * 0.45)
        return self

    def splinters(self, n, rx, ry, z=0.05):
        """Flat dark slate and siltstone chips, and grit that thins out."""
        r = self.r
        self.slot = 0
        for _ in range(n):
            s, a, d = r.uniform(0.25, 0.75), r.uniform(0, 6.28), r.uniform(0.1, 1.15)
            rock(self, Vector((rx * d * math.cos(a), ry * d * math.sin(a), z + 0.12 * max(0, 1 - d))), (s * r.uniform(1.2, 2.2), s, r.uniform(0.05, 0.11)), 0.35, beds=SLATE, moss=r.uniform(0, 0.4), shade=0.7)
        for _ in range(n * 4):
            s, a, d = r.uniform(0.08, 0.2), r.uniform(0, 6.28), abs(r.gauss(0.7, 0.38))
            rock(self, Vector((rx * d * math.cos(a), ry * d * math.sin(a), z)), (s * r.uniform(1, 1.7), s, s * r.uniform(0.4, 0.8)), 0.5, beds=SLATE + ((3.45, 4.95), (0.65, 1.65)), moss=r.uniform(0, 0.4), shade=0.6)

    def skirt(self, rx, ry, high):
        """Grit and soil under a heap: ragged outline, its rim takes the landscape's colour."""
        r = self.r
        ph = [r.uniform(0, 6.28) for _ in range(6)]
        n, rings = 18, (0.0, 0.3, 0.55, 0.78, 1.0)
        self.slot = 1
        g = []
        for k in range(n):
            t = 2 * math.pi * k / n
            w = 1 + 0.20 * math.sin(2 * t + ph[0]) + 0.13 * math.sin(3 * t + ph[1]) + 0.09 * math.sin(7 * t + ph[2])
            g.append([(Vector((rx * q * w * math.cos(t), ry * q * w * math.sin(t), high * (1 - q) ** 1.4 * (1 + 0.3 * math.sin(3 * t + ph[3]) * q) + 0.02 - (0.08 if q == 1 else 0))),
                       (0.85, 0.15, 0.0, max(0.0, min(1.0, (1.0, 0.95, 0.7, 0.35, 0.0)[i] * (0.8 + 0.35 * math.sin(5 * t + ph[4])))))) for i, q in enumerate(rings)])
        for k in range(n):
            for i in range(4):
                q = [g[k][i], g[k][i + 1], g[(k + 1) % n][i + 1], g[(k + 1) % n][i]]
                q = q if i else q[:3]
                self.quad([p[0] for p in q], [(p[0].x / 4 + ph[5], p[0].y / 4) for p in q], [p[1] for p in q])
        self.slot = 0

    def box_hull(self, share):
        p = np.array([v[:] for v in self.v])
        lo, hi = np.quantile(p, (1 - share) / 2, 0), np.quantile(p, (1 + share) / 2, 0)
        self.hulls.append([Vector((x, y, z)) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (-0.3, float(p[:, 2].max()) * 0.75)])


L_ = {
    'Talus_a': lambda w: w.cone(10, 4.2, 3.0, 1), 'Talus_b': lambda w: w.cone(7, 3.2, 2.2, 2), 'Talus_c': lambda w: w.cone(13, 3.6, 2.4, 3),
    'Talus_d': lambda w: w.cone(5, 2.6, 1.6, 4),
    'Fall_a': lambda w: w.heap(16, 2.4, 1.8, 2.2), 'Fall_b': lambda w: w.heap(12, 1.8, 1.5, 1.5), 'Fall_c': lambda w: w.heap(9, 2.8, 1.2, 1.1),
    'Block_a': lambda w: w.heap(1, 0, 0, 2.4), 'Block_b': lambda w: w.heap(3, 1.5, 0.9, 1.7), 'Block_c': lambda w: w.heap(1, 0, 0, 1.5),
}


def to_mesh(name, v, f, uv, col, angle=40, mi=None):
    """Unreal frame, metres -> Blender (y mirrored), metres."""
    me = bpy.data.meshes.new(name)
    vv, ff = [], []
    for face in f:
        k = len(vv)
        vv += [(v[i].x, -v[i].y, v[i].z) for i in reversed(face)]
        ff.append(list(range(k, k + len(face))))
    me.from_pydata(vv, [], ff)
    me.uv_layers.new(name='UVMap')
    me.color_attributes.new('Col', 'FLOAT_COLOR', 'CORNER')         # fetch both again: a new layer moves the old one
    me.uv_layers['UVMap'].data.foreach_set('uv', np.array([p for q in uv for p in reversed(q)], np.float32).ravel())
    me.color_attributes['Col'].data.foreach_set('color', np.array([p for q in col for p in reversed(q)], np.float32).ravel())
    if mi:
        me.polygons.foreach_set('material_index', mi)
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.002)
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=0.001)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    me.use_auto_smooth = True
    me.auto_smooth_angle = math.radians(angle)
    for p in me.polygons:
        p.use_smooth = True
    return me


def check_facing(me):
    """Blender shows both sides of a face, Unreal the front only (29 December: every turf cap was missing in the game)."""
    c = me.color_attributes['Col'].data
    up = down = 0.0
    for p in me.polygons:
        soft = me.materials[p.material_index].name in ('MI_VEL_Scree', 'MI_VEL_RadCrust') or min(c[i].color[3] for i in p.loop_indices) < 0.4
        if soft and abs(p.normal.z) > 0.35:
            up, down = up + p.area * (p.normal.z > 0), down + p.area * (p.normal.z < 0)
    if 'VEL_Wall_' in me.name:                                               # the face itself: Blender's -y is the low side (corners turn at most 45 degrees)
        out, back = (sum(p.area for p in me.polygons if p.normal.y * k > 0.6) for k in (-1, 1))
        if out < 3 * back:
            raise RuntimeError('%s: rock face inside out, %.1f m2 to the low side, %.1f into the hill' % (me.name, out, back))
    if down > 0.25 * max(up, 1.0):
        raise RuntimeError('%s: %.1f m2 of ground faces down, %.1f up' % (me.name, down, up))


def export(name, me, hulls, folder=OUT + 'fbx/'):
    sc = bpy.context.scene
    sc.unit_settings.scale_length = 0.01
    from mathutils import Matrix
    obs = []
    cm = me.copy()
    cm.transform(Matrix.Scale(100.0, 4))
    ob = bpy.data.objects.new(name, cm)
    obs.append(ob)
    import bmesh
    for i, h in enumerate(hulls):
        bm = bmesh.new()
        vs = [bm.verts.new((p.x * 100, -p.y * 100, p.z * 100)) for p in h]
        bmesh.ops.convex_hull(bm, input=vs)
        hm = bpy.data.meshes.new('UCX_%s_%02d' % (name, i))
        bm.to_mesh(hm)
        bm.free()
        obs.append(bpy.data.objects.new('UCX_%s_%02d' % (name, i), hm))
    for o in obs:
        sc.collection.objects.link(o)
    for o in sc.objects:
        o.select_set(o in obs)
    bpy.context.view_layer.objects.active = ob
    os.makedirs(folder, exist_ok=True)
    bpy.ops.export_scene.fbx(filepath=folder + name + '.fbx', use_selection=True, apply_scale_options='FBX_SCALE_NONE', object_types={'MESH'}, use_mesh_modifiers=False,
                             mesh_smooth_type='OFF', colors_type='LINEAR', path_mode='STRIP', bake_space_transform=False, add_leaf_bones=False, use_custom_props=False)
    for o in obs:
        bpy.data.objects.remove(o)
    sc.unit_settings.scale_length = 1.0


def info(me, hulls):
    p = np.array([v.co[:] for v in me.vertices]) * 100
    lo, hi = p.min(0), p.max(0)
    return dict(tris=len(me.polygons), hulls=len(hulls), min=[round(float(x), 1) for x in (lo[0], -hi[1], lo[2])], max=[round(float(x), 1) for x in (hi[0], -lo[1], hi[2])], slots=[m.name for m in me.materials])


def main():
    only = sys.argv[sys.argv.index('--only') + 1].split(',') if '--only' in sys.argv else None
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mats = {s: bpy.data.materials.new('MI_VEL_Strata' + s) for s in 'AB'}
    bpy.data.materials.new('MI_VEL_Plants').use_fake_user = True
    out = {}
    for name in P:
        if only and name not in only:
            continue
        w = Wall(name).build()
        w.shade()
        me = to_mesh('SM_VEL_Wall_' + name, w.v, w.f, w.uv, w.col, mi=w.mi)
        for q in ('A' if w.sheet == 'A' else 'AB'):
            me.materials.append(mats[q])
        me.use_fake_user = True
        check_facing(me)
        out[me.name] = dict(info(me, w.hulls), length=w.W * 100, bend=w.bend, sheet=w.sheet, levels=[w.l0, w.l1])
        if '--noexport' not in sys.argv:
            export(me.name, me, w.hulls)
        fr = w.fringe()
        fm = fr.to_mesh('SM_VEL_Fringe_' + name)
        fm.use_fake_user = True
        out[fm.name] = dict(info(fm, []), fringe=True)
        if '--noexport' not in sys.argv:
            export(fm.name, fm, [])
        print('WALL', name, 'fringe', out[fm.name]['tris'], out[me.name]['tris'], out[me.name]['min'], out[me.name]['max'], flush=True)
    mats['Scree'] = bpy.data.materials.new('MI_VEL_Scree')
    for name, make in L_.items():
        if only and name not in only:
            continue
        w = make(Loose(name))
        w.shade()
        me = to_mesh('SM_VEL_' + name, w.v, w.f, w.uv, w.col, mi=w.mi, angle=50 if 'Talus' in name else 30)
        for q in ('A', 'Scree'):
            me.materials.append(mats[q])
        me.use_fake_user = True
        check_facing(me)
        out[me.name] = dict(info(me, w.hulls), loose=True)
        if '--noexport' not in sys.argv:
            export(me.name, me, w.hulls)
        print('LOOSE', name, out[me.name]['tris'], out[me.name]['min'], out[me.name]['max'], flush=True)
    if not only:
        json.dump(out, open(OUT + 'walls.json', 'w'), indent=1)
    for m in mats.values():
        m.use_fake_user = True
    bpy.ops.wm.save_as_mainfile(filepath=BLEND)


if __name__ == '__main__':
    main()
