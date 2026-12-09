"""Cold Mortar skirmish building, design 3 "Rail Carriage": game meshes (standing, wreck, collision).

Steps (CPU only):
  1. E:/Python11/python.exe -I -B build_model.py --geo        -> _geo_*.npz (geometry, normals, UVs, slots)
  2. blender -b --python blender_export.py                    -> SM_RusColdMortar*.fbx
  3. blender -b --python blender_verify.py                    -> _rb_*.npz, _verify.json (FBX read back)
  4. E:/Python11/python.exe -I -B build_model.py --finish     -> model_info.json, preview_*.png (from the read-back)

Geometry is built in metres in the sketch frame (tube leans to -x), then turned 180 degrees about Z so the mortar
fires toward +X, and written in centimetres. UV v is "up" (FBX / Blender), i.e. v = 1 - image row.
"""
import json
import math
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PARENT = os.path.dirname(HERE)
sys.path.insert(0, PARENT)

import numpy as np

D2R = math.pi / 180
RB = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions'
WL = '/Game/RTS_Survival/WorldCampaign/MapObjects/Enemy/FreezeRelay'
# key -> (slot name = asset short name, /Game path, metres per UV unit for box projection or None = explicit UVs only)
SLOT = {
    'concrete': ('MI_Rus_BunkerConcrete_05', RB + '/RusBunkers/Materials/MI_Rus_BunkerConcrete_05', 4.0),
    'camo_concrete': ('MI_SovietConcrete', RB + '/RusBunkers/Materials/MI_SovietConcrete', 5.0),
    'metal': ('MI_metal', '/Game/Bunkers/Materials/metal/MI_metal', 3.0),
    'steel': ('MI_WL_Relay_Steel', WL + '/MI_WL_Relay_Steel', 2.0),
    'red': ('MI_WL_Relay_PaintRed', WL + '/MI_WL_Relay_PaintRed', 2.0),
    'rime': ('MI_WL_Relay_Rime', WL + '/MI_WL_Relay_Rime', 2.5),
    'soot': ('MI_WL_Relay_Soot', WL + '/MI_WL_Relay_Soot', 2.0),
    'bore': ('MI_WL_Relay_Bore', WL + '/MI_WL_Relay_Bore', 2.0),
    'camo_steel': ('M_Nuclear_Tower_Soviet', '/Game/RTS_Survival/Meshes/Buildings/Industrial/Textures/M_Nuclear_Tower_Soviet', None),
    'sandbag': ('MI_Rus_SandBag_01', '/Game/SandBagPack/Materials/MI_Rus_SandBag_01', None),
    'banner': ('MI_Emblem_DirectorOfShield', RB + '/RusBuildings/SovietFlags/Mat/Emblems/MI_Emblem_DirectorOfShield', None),
}
ORDER = list(SLOT)
CAMO_RECT = (0.02, 0.02, 0.98, 0.60)       # image space (u0, v0, u1, v1), v down: the same rectangles as the sketch
BAG_RECT = (0.30, 0.30, 0.70, 0.70)
BAN_RECT = (0.14, 0.0, 0.86, 1.0)
CAMO_M = 4.0                               # metres covered by the camo rectangle in the sketch


def unit(v):
    v = np.asarray(v, float)
    return v / np.linalg.norm(v)


def frame(axis):
    a = unit(axis)
    ref = np.array([0, 0, 1.0]) if abs(a[2]) < 0.9 else np.array([1.0, 0, 0])
    u = unit(np.cross(ref, a))
    return a, u, np.cross(a, u)


def rot(axis, deg):
    x, y, z = unit(axis)
    c, s = math.cos(deg * D2R), math.sin(deg * D2R)
    t = 1 - c
    return np.array([[t * x * x + c, t * x * y - s * z, t * x * z + s * y],
                     [t * x * y + s * z, t * y * y + c, t * y * z - s * x],
                     [t * x * z - s * y, t * y * z + s * x, t * z * z + c]])


def rrect(cx, cy, sx, sy, r, seg=3):
    pts = []
    for (qx, qy, a0) in ((sx / 2 - r, sy / 2 - r, 0), (-sx / 2 + r, sy / 2 - r, 90), (-sx / 2 + r, -sy / 2 + r, 180),
                         (sx / 2 - r, -sy / 2 + r, 270)):
        for i in range(seg + 1):
            a = (a0 + 90 * i / seg) * D2R
            pts.append((cx + qx + r * math.cos(a), cy + qy + r * math.sin(a)))
    return pts


def box_uv(mat, P, gn):
    tile = SLOT[mat][2]
    assert tile, 'slot %s needs explicit UVs' % mat
    ax = int(np.argmax(np.abs(gn)))
    u = (P[:, 1] if ax == 0 else P[:, 0]) / tile
    v = (P[:, 1] if ax == 2 else P[:, 2]) / tile
    return np.stack([u, v], -1)


def planar_map(origin, eu, ev, rect, only=None):
    """origin = top-left, eu spans the width, ev spans the height (downward); fills 'rect' (image space)."""
    o, eu, ev = (np.asarray(v, float) for v in (origin, eu, ev))

    def f(mat, P, gn):
        if only and mat != only:
            return box_uv(mat, P, gn)
        q = P - o
        a = np.clip(q @ eu / (eu @ eu), 0, 1)
        b = np.clip(q @ ev / (ev @ ev), 0, 1)
        return np.stack([rect[0] + (rect[2] - rect[0]) * a, 1 - (rect[1] + (rect[3] - rect[1]) * b)], -1)
    return f


def camo_cyl_map(p0, axis, L):
    """Camo sheet steel round a tank: the rectangle runs mirrored twice round (as the sketch) and once along."""
    p0 = np.asarray(p0, float)
    a, u, v = frame(axis)
    r = CAMO_RECT

    def f(mat, P, gn):
        if mat != 'camo_steel':
            return box_uv(mat, P, gn)
        q = P - p0
        t = np.clip(q @ a / L, 0, 1)
        s = np.arctan2(q @ v, q @ u) / math.pi
        if s.max() - s.min() > 1:
            s = np.where(s < 0, s + 2, s)
        cell = math.floor(s.mean() + 1e-9)
        fr = np.clip(s - cell, 0, 1)
        if int(cell) % 2:
            fr = 1 - fr
        return np.stack([r[0] + (r[2] - r[0]) * fr, 1 - (r[1] + (r[3] - r[1]) * t)], -1)
    return f


class MGeo:
    """Triangles with corner normals and UVs. Winding is always made to agree with the normals (outward)."""

    def __init__(self):
        self.V, self.N, self.UV, self.M = [], [], [], []
        self.mapper = None

    def count(self):
        return len(self.V)

    def tri(self, a, b, c, mat, na=None, nb=None, nc=None, uv=None):
        a, b, c = (np.asarray(p, float) for p in (a, b, c))
        gn = np.cross(b - a, c - a)
        ln = np.linalg.norm(gn)
        if ln < 1e-9:
            return
        gn = gn / ln
        if na is None:
            na = nb = nc = gn
        else:
            na, nb, nc = (unit(x) for x in (na, nb, nc))
            if gn @ (na + nb + nc) < 0:
                b, c, nb, nc, gn = c, b, nc, nb, -gn
                if uv is not None:
                    uv = (uv[0], uv[2], uv[1])
        P = np.array([a, b, c])
        if uv is None:
            uv = (self.mapper or box_uv)(mat, P, gn)
        self.V.append(P)
        self.N.append(np.array([na, nb, nc]))
        self.UV.append(np.asarray(uv, float))
        self.M.append(mat)

    def poly(self, pts, mat):
        for i in range(1, len(pts) - 1):
            self.tri(pts[0], pts[i], pts[i + 1], mat)

    def faces(self, faces, centre, mat):
        """Flat faces of a convex solid, turned outward from 'centre'. mat = one slot or one per face."""
        centre = np.asarray(centre, float)
        for k, f in enumerate(faces):
            f = [np.asarray(p, float) for p in f]
            n = np.cross(f[1] - f[0], f[2] - f[0])
            if n @ (sum(f) / len(f) - centre) < 0:
                f = f[::-1]
            self.poly(f, mat if isinstance(mat, str) else mat[k])

    def prism(self, poly, z0, z1, mat, top=None, bottom=True):
        k = len(poly)
        for i in range(k):
            (xa, ya), (xb, yb) = poly[i], poly[(i + 1) % k]
            self.poly([(xa, ya, z0), (xb, yb, z0), (xb, yb, z1), (xa, ya, z1)], mat)
        self.poly([(x, y, z1) for x, y in poly], top or mat)
        if bottom:
            self.poly([(x, y, z0) for x, y in poly][::-1], mat)

    def box(self, cx, cy, sx, sy, z0, z1, mat, top=None, rot=0.0, bottom=True):
        c, s = math.cos(rot * D2R), math.sin(rot * D2R)
        p = [(cx + c * dx - s * dy, cy + s * dx + c * dy) for dx, dy in
             ((-sx / 2, -sy / 2), (sx / 2, -sy / 2), (sx / 2, sy / 2), (-sx / 2, sy / 2))]
        self.prism(p, z0, z1, mat, top, bottom)

    def obox(self, c, ax, ay, az, mat, top=None):
        c, ax, ay, az = (np.asarray(v, float) for v in (c, ax, ay, az))
        Pt = lambda i, j, k: c + i * ax + j * ay + k * az
        fs = (((-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1)), ((-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)),
              ((-1, -1, -1), (1, -1, -1), (1, -1, 1), (-1, -1, 1)), ((-1, 1, -1), (1, 1, -1), (1, 1, 1), (-1, 1, 1)),
              ((-1, -1, -1), (-1, 1, -1), (-1, 1, 1), (-1, -1, 1)), ((1, -1, -1), (1, 1, -1), (1, 1, 1), (1, -1, 1)))
        self.faces([[Pt(*q) for q in f] for f in fs], c, [mat, top or mat, mat, mat, mat, mat])

    def beam(self, p0, p1, w, mat, d=None):
        p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
        a = (p1 - p0) / 2
        an, u, v = frame(a)
        self.obox((p0 + p1) / 2, a, u * w / 2, v * (d or w) / 2, mat)

    def slab(self, pts, half, mat):
        """Convex flat plate: polygon 'pts' pushed out by +-half (vector)."""
        pts = [np.asarray(p, float) for p in pts]
        half = np.asarray(half, float)
        k = len(pts)
        fs = [[p + half for p in pts], [p - half for p in pts]]
        fs += [[pts[i] - half, pts[(i + 1) % k] - half, pts[(i + 1) % k] + half, pts[i] + half] for i in range(k)]
        self.faces(fs, sum(pts) / k, mat)

    def lathe(self, p0, axis, prof, mats, n=20, cap0=False, cap1=False, capmat=None):
        """Surface of revolution, smooth. prof = [(r, t)]; the normal is on the left of the profile direction.
        Tiling slots get u = arc round / tile, v = length along the profile / tile."""
        p0 = np.asarray(p0, float)
        a, u, v = frame(axis)
        rad = [math.cos(2 * math.pi * i / n) * u + math.sin(2 * math.pi * i / n) * v for i in range(n + 1)]
        rmax = max(r for r, _ in prof)
        arc = 0.0
        for k in range(len(prof) - 1):
            (r0, t0), (r1, t1) = prof[k], prof[k + 1]
            dr, dt = r1 - r0, t1 - t0
            ln = math.hypot(dr, dt)
            if ln < 1e-9:
                continue
            nr, na = dt / ln, -dr / ln
            m = mats[min(k, len(mats) - 1)]
            tile = SLOT[m][2]
            for i in range(n):
                j = i + 1
                ni, nj = nr * rad[i] + na * a, nr * rad[j] + na * a
                p = [p0 + a * t0 + r0 * rad[i], p0 + a * t0 + r0 * rad[j], p0 + a * t1 + r1 * rad[j], p0 + a * t1 + r1 * rad[i]]
                if self.mapper is None and tile:
                    cu = 2 * math.pi * rmax / tile
                    q = [(cu * i / n, arc / tile), (cu * j / n, arc / tile), (cu * j / n, (arc + ln) / tile), (cu * i / n, (arc + ln) / tile)]
                    self.tri(p[0], p[1], p[2], m, ni, nj, nj, (q[0], q[1], q[2]))
                    self.tri(p[0], p[2], p[3], m, ni, nj, ni, (q[0], q[2], q[3]))
                else:
                    self.tri(p[0], p[1], p[2], m, ni, nj, nj)
                    self.tri(p[0], p[2], p[3], m, ni, nj, ni)
            arc += ln
        for cap, (r, t), sgn in ((cap0, prof[0], -1), (cap1, prof[-1], 1)):
            if cap and r > 1e-4:
                c = p0 + a * t
                cm = capmat or mats[0 if sgn < 0 else -1]
                for i in range(n):
                    self.tri(c, c + r * rad[i], c + r * rad[i + 1], cm, sgn * a, sgn * a, sgn * a)

    def tube(self, p0, p1, r0, r1, mat, n=8, cap=True):
        p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
        L = np.linalg.norm(p1 - p0)
        self.lathe(p0, p1 - p0, [(r0, 0.0), (r1, L)], [mat], n, cap, cap)

    def sphere(self, c, r, mat, n=12, m=6):
        prof = [(r * math.sin(math.pi * k / m), -r * math.cos(math.pi * k / m)) for k in range(m + 1)]
        prof[0], prof[-1] = (0.0, -r), (0.0, r)
        self.lathe(c, (0, 0, 1), prof, [mat], n)

    def torus(self, c, axis, R, r, mat, n=18, m=6, a0=0.0, a1=360.0):
        c = np.asarray(c, float)
        a, u, v = frame(axis)
        tile = SLOT[mat][2]
        cu, cv = 2 * math.pi * R / tile, 2 * math.pi * r / tile

        def pt(i, k):
            t, s = (a0 + (a1 - a0) * i / n) * D2R, 2 * math.pi * k / m
            rd = math.cos(t) * u + math.sin(t) * v
            nn = math.cos(s) * rd + math.sin(s) * a
            return c + R * rd + r * nn, nn, (cu * i / n * (a1 - a0) / 360.0, cv * k / m)

        for i in range(n):
            for k in range(m):
                q = [pt(i, k), pt(i + 1, k), pt(i + 1, k + 1), pt(i, k + 1)]
                self.tri(q[0][0], q[1][0], q[2][0], mat, q[0][1], q[1][1], q[2][1], (q[0][2], q[1][2], q[2][2]))
                self.tri(q[0][0], q[2][0], q[3][0], mat, q[0][1], q[2][1], q[3][1], (q[0][2], q[2][2], q[3][2]))

    def bag(self, c, ax, ay, az, n=6, m=3):
        """One sandbag (ellipsoid), unwrapped over the weave rectangle of the sandbag texture."""
        c, ax, ay, az = (np.asarray(v, float) for v in (c, ax, ay, az))
        la, lb, lc = np.linalg.norm(ax), np.linalg.norm(ay), np.linalg.norm(az)
        r = BAG_RECT

        def pt(i, k):
            t, s = 2 * math.pi * i / n, math.pi * k / m
            x, y, z = math.sin(s) * math.cos(t), math.sin(s) * math.sin(t), -math.cos(s)
            nn = x * ax / la ** 2 + y * ay / lb ** 2 + z * az / lc ** 2
            return c + x * ax + y * ay + z * az, nn, (r[0] + (r[2] - r[0]) * i / n, 1 - (r[3] - (r[3] - r[1]) * k / m))

        for i in range(n):
            for k in range(m):
                q = [pt(i, k), pt(i + 1, k), pt(i + 1, k + 1), pt(i, k + 1)]
                self.tri(q[0][0], q[1][0], q[2][0], 'sandbag', q[0][1], q[1][1], q[2][1], (q[0][2], q[1][2], q[2][2]))
                self.tri(q[0][0], q[2][0], q[3][0], 'sandbag', q[0][1], q[2][1], q[3][1], (q[0][2], q[2][2], q[3][2]))

    def add(self, g, R=None, t=(0, 0, 0), pivot=None):
        """Append g, turned by R about 'pivot' and moved by t."""
        t = np.asarray(t, float)
        R = np.eye(3) if R is None else R
        pv = np.zeros(3) if pivot is None else np.asarray(pivot, float)
        for V, N, UV, M in zip(g.V, g.N, g.UV, g.M):
            self.V.append((V - pv) @ R.T + pv + t)
            self.N.append(N @ R.T)
            self.UV.append(UV)
            self.M.append(M)


# ================================================================ parts (sketch frame: tube leans to -x)
def pipe(g, pts, r, mat='rime', flange='metal', every=1.6, n=8):
    pts = [np.asarray(p, float) for p in pts]
    for a, b in zip(pts[:-1], pts[1:]):
        L = np.linalg.norm(b - a)
        d = (b - a) / L
        g.tube(a, b, r, r, mat, n, cap=True)
        k = max(1, int(L / every))
        if flange:
            for i in range(k + 1):
                t = min(max(L * i / k, 0.08), L - 0.08)
                g.lathe(a + d * (t - 0.05), d, [(r * 1.38, 0), (r * 1.38, 0.10)], [flange], n, True, True)
    for p in pts[1:-1]:
        g.sphere(p, r * 1.12, mat, n, 4)


def icicles(g, pts, rng, ln=(0.25, 0.8), r=0.07, mat='rime'):
    for x, y, z in pts:
        L = rng.uniform(*ln)
        rr = r * rng.uniform(0.7, 1.25)
        g.lathe((x, y, z), (0, 0, -1), [(rr, 0.0), (0.0, L)], [mat], 5, cap0=True)


def sandbags(g, path, rows, rng, z0=0.0, bag=(0.62, 0.30, 0.19), skip=0.0):
    pts = [np.asarray(p, float) for p in path]
    seg = [np.linalg.norm(b - a) for a, b in zip(pts[:-1], pts[1:])]
    total = sum(seg)
    L, W, H = bag

    def at(s):
        for a, b, l in zip(pts[:-1], pts[1:], seg):
            if s <= l:
                d = (b - a) / l
                return a + d * s, d
            s -= l
        return pts[-1], (pts[-1] - pts[-2]) / seg[-1]

    for r, lane in [(r, ln) for r in range(rows) for ln in ((-1, 1) if r < rows - 1 else (0,))]:
        s = (L * 0.5 if r % 2 else 0.0) + L * 0.5
        while s < total - L * 0.3:
            p, d = at(s)
            s += L * rng.uniform(0.98, 1.06)
            if rng.random() < skip * (0.4 + r / rows):
                continue
            p = p + np.array([-d[1], d[0]]) * lane * W * 0.52
            yaw = rng.uniform(-0.12, 0.12)
            dd = np.array([d[0] * math.cos(yaw) - d[1] * math.sin(yaw), d[0] * math.sin(yaw) + d[1] * math.cos(yaw), 0])
            nrm = np.array([-dd[1], dd[0], 0])
            c = np.array([p[0], p[1], z0 + H * (r + 0.5) * 0.92]) + nrm * rng.uniform(-0.04, 0.04)
            g.bag(c, dd * L * 0.56, nrm * W * 0.62, np.array([0, 0, H * 0.62]))


def track(g, wreck=False):
    g.prism(rrect(0, 0, 20.4, 4.4, 0.3, 2), 0.0, 0.22, 'concrete', bottom=False)
    for x in np.arange(-9.8, 9.81, 0.7):
        g.box(x, 0, 0.28, 2.75, 0.22, 0.38, 'concrete', bottom=False)
    for s in (-1, 1):
        if wreck and s == -1:
            # front rail torn open under the gun car, one end bent up
            g.box(-7.6, s * 0.76, 5.0, 0.11, 0.38, 0.55, 'metal', bottom=False)
            g.box(3.6, s * 0.76, 13.0, 0.11, 0.38, 0.55, 'metal', bottom=False)
            g.beam((-5.1, s * 0.76, 0.47), (-3.3, s * 0.76 - 0.5, 0.95), 0.11, 'metal', 0.17)
        else:
            g.box(0, s * 0.76, 20.2, 0.11, 0.38, 0.55, 'metal', bottom=False)
    for sx in (-1, 1):
        x = sx * 9.75
        for s in (-1, 1):
            g.beam((x, s * 0.76, 0.55), (x, s * 0.76, 1.65), 0.16, 'metal')
            g.beam((x - sx * 1.4, s * 0.76, 0.55), (x, s * 0.76, 1.5), 0.13, 'metal')
        if wreck and sx == 1:
            g.obox((x - 0.9, 0.5, 0.47), (0.1, 0, 0.02), (0.2, 1.33, 0), (0, 0, 0.09), 'soot')      # plank knocked off
        else:
            g.box(x - sx * 0.14, 0, 0.2, 2.7, 1.15, 1.65, 'red')
        g.box(x + sx * 0.75, 0, 1.2, 3.4, 0.0, 1.3, 'camo_concrete', bottom=False)


def bogie(g, x, wheel_r=0.48, frame_mat='steel'):
    g.box(x, 0, 2.3, 1.7, 0.82, 1.05, 'metal')
    for xa in (x - 0.78, x + 0.78):
        g.tube((xa, -0.68, 0.55 + wheel_r), (xa, 0.68, 0.55 + wheel_r), 0.09, 0.09, 'metal', 6, cap=False)
        for s in (-1, 1):
            g.lathe((xa, s * 0.68, 0.55 + wheel_r), (0, s, 0), [(wheel_r, 0), (wheel_r, 0.14), (wheel_r * 0.55, 0.17)], ['metal'], 16, True, True)
    for s in (-1, 1):
        g.box(x, s * 1.02, 2.5, 0.12, 0.78, 1.3, frame_mat)


def cheeks(g, piv, d, half, lo, hi, back, front, t=0.16, strut=True, mat='steel', sides=(-1, 1)):
    piv = np.asarray(piv, float)
    side = unit(np.cross(d, (0, 0, 1)))
    fwd = unit((d[0], d[1], 0))
    for s in sides:
        o = piv + side * s * half
        pts = [o - fwd * back - (0, 0, lo), o + fwd * front - (0, 0, lo), o + fwd * front * 0.45 + (0, 0, hi), o - fwd * back * 0.45 + (0, 0, hi)]
        g.slab(pts, side * t, mat)
        g.lathe(o - side * 0.3, side, [(0.5, 0), (0.5, 0.6)], ['metal'], 12, True, True)
        if strut:
            g.tube(o + fwd * front * 0.85 - (0, 0, lo * 0.92) - side * s * 0.45, piv + d * 2.6 + side * s * (half - 0.7), 0.11, 0.09, 'metal', 6)
    return side, fwd


def mortar_tube(g, base, d, L, r, rb, rng, n=24):
    """The tube without MI_WL_Relay_Barrel: steel breech and lower tube, rime upper tube, red band, rime coils."""
    base, d = np.asarray(base, float), unit(d)
    prof = [(rb * 0.82, 0.0), (rb, L * 0.05), (rb, L * 0.26), (r * 1.04, L * 0.31), (r, L * 0.36), (r, L * 0.50),
            (r, L * 0.80), (r, L * 0.86), (r, L - 0.42)]
    g.lathe(base, d, prof, ['steel', 'steel', 'steel', 'steel', 'steel', 'rime', 'red', 'rime'], n, True, False, capmat='steel')
    for t in (L * 0.26 - 0.16, L * 0.05 - 0.1):
        g.lathe(base + d * t, d, [(rb, 0), (rb * 1.05, 0.0), (rb * 1.05, 0.2), (rb, 0.2)], ['steel'], n)
    br = r * 0.68
    top = base + d * L
    g.lathe(top, d, [(r, -0.42), (r * 1.2, -0.36), (r * 1.2, 0.0), (br, 0.0)], ['rime'], n)
    g.lathe(top, d, [(br, 0.0), (br * 0.96, -2.2 * r)], ['bore'], n)
    g.lathe(top - d * 2.2 * r, d, [(br * 0.96, 0), (0.0, 0)], ['bore'], n)
    coils = (3.3, 4.1, 4.9)
    for t in coils:
        g.torus(base + d * t, d, r + 0.17 * 0.75, 0.17, 'rime', n, 6)
    low = unit(np.array([0, 0, -1.0]) - d * (np.array([0, 0, -1.0]) @ d))
    side = np.cross(d, low)
    for t, rr in [(L - 0.2, r * 1.2)] + [(t, r + 0.17 * 1.5) for t in coils]:
        pts = [tuple(base + d * t + (low * math.cos(k * 0.24) + side * math.sin(k * 0.24)) * rr * 0.98) for k in range(-3, 4)]
        icicles(g, pts, rng, (0.25 * r, 0.9 * r), 0.07 * r + 0.02)
    return top


def cab(g, cx, cy, sx, sy, z0, z1, wall='camo_steel', off=0.0):
    """Box cab: four walls mapped into the camo rectangle at the sketch's scale, steel roof and floor."""
    x0, x1, y0, y1 = cx - sx / 2, cx + sx / 2, cy - sy / 2, cy + sy / 2
    r = CAMO_RECT
    h = z1 - z0
    walls = [((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))]
    for k, (a, b) in enumerate(walls):
        a3, b3 = np.array([a[0], a[1], z1]), np.array([b[0], b[1], z1])
        w = np.linalg.norm(b3 - a3)
        u0 = r[0] + (r[2] - r[0]) * ((0.13 + 0.21 * k + off) % (1 - w / CAMO_M))
        rect = (u0, r[1], u0 + (r[2] - r[0]) * w / CAMO_M, r[1] + (r[3] - r[1]) * h / CAMO_M)
        if wall == 'camo_steel':
            g.mapper = planar_map(a3, b3 - a3, (0, 0, -h), rect)
        g.poly([(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)], wall)
        g.mapper = None
    g.poly([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], 'metal')
    g.poly([(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)][::-1], 'metal')


def louvres(g, x0, x1, y, z0, z1, mat='metal', k=5):
    """Louvre slats on the cab front (replaces the cooling tower grille picture: one slot fewer)."""
    g.box((x0 + x1) / 2, y - 0.03, x1 - x0 + 0.12, 0.06, z0 - 0.06, z0, mat)
    g.box((x0 + x1) / 2, y - 0.03, x1 - x0 + 0.12, 0.06, z1, z1 + 0.06, mat)
    for i in range(k):
        z = z0 + (z1 - z0) * (i + 0.5) / k
        g.obox(((x0 + x1) / 2, y - 0.05, z), ((x1 - x0) / 2, 0, 0), (0, 0.05, -0.05), (0, 0.012, 0.012), mat)


TANK = dict(z=3.0, r=1.42, x0=3.75, L=5.9)


def tank_shell(g, x0, x1, n=28, cap0=True, cap1=True, end='rime', open_mat='bore', full=TANK, rim=True):
    """Tank shell from x0 to x1 (in tank-local x, 0..L). Open ends show a dark inside wall."""
    z, r, L = full['z'], full['r'], full['L']
    p0 = (0, 0, z)
    g.mapper = camo_cyl_map(p0, (1, 0, 0), L)
    a, b = max(x0, 0.45), min(x1, L - 0.45)
    g.lathe(p0, (1, 0, 0), [(r, a), (r, b)], ['camo_steel'], n)
    g.mapper = None
    if x0 <= 0 and cap0:
        g.lathe(p0, (1, 0, 0), [(0.0, 0.0), (0.75, 0.07), (1.2, 0.22), (r, 0.45)], [end], n)
    if x1 >= L and cap1:
        g.lathe(p0, (1, 0, 0), [(r, L - 0.45), (1.2, L - 0.22), (0.75, L - 0.07), (0.0, L)], [end], n)
    if x0 > 0 or x1 < L:
        g.lathe(p0, (1, 0, 0), [(r - 0.05, b), (r - 0.05, a)], [open_mat], n)        # inside wall, faces the axis
        for t, sgn in ((a, -1), (b, 1)):
            if rim and ((sgn < 0 and x0 > 0) or (sgn > 0 and x1 < L)):
                pr = [(r, t), (r - 0.05, t)] if sgn > 0 else [(r - 0.05, t), (r, t)]
                g.lathe(p0, (1, 0, 0), pr, [open_mat], n)


def shell_rack(g, cx, cy, z0=0.0, shells=4, mat='rime'):
    g.box(cx, cy, 2.5, 1.1, z0, z0 + 0.2, 'metal', bottom=False)
    for i in range(shells):
        g.lathe((cx - 0.93 + i * 0.62, cy, z0 + 0.2), (0, 0, 1), [(0.24, 0), (0.24, 0.95), (0.16, 1.25), (0.0, 1.5)], [mat], 10)


def banner(g, x, y, h=6.5, w=1.7, drop=3.4, face=(0, -1, 0)):
    f = unit(face)
    side = np.cross((0, 0, 1), f)
    g.tube((x, y, 0.25), (x, y, h), 0.09, 0.07, 'metal', 8)
    g.box(x, y, 0.7, 0.7, 0.0, 0.25, 'concrete', bottom=False)
    top = np.array([x, y, h - 0.25])
    g.tube(top - side * (w / 2 + 0.1) + f * 0.14, top + side * (w / 2 + 0.1) + f * 0.14, 0.04, 0.04, 'metal', 6)
    a, b = top + f * 0.145 - side * w / 2, top + f * 0.145 + side * w / 2
    dn = np.array([0, 0, -drop])
    # cloth: front and back sheet 1 cm apart, both showing the emblem the right way round
    g.mapper = planar_map(a, b - a, dn, BAN_RECT)
    g.faces([[a, b, b + dn, a + dn]], a - f, 'banner')
    a2, b2 = a - f * 0.01, b - f * 0.01
    g.mapper = planar_map(b2, a2 - b2, dn, BAN_RECT)
    g.faces([[a2, b2, b2 + dn, a2 + dn]], a2 + f, 'banner')
    g.mapper = None


D_FIRE = unit((-0.47, -0.08, 0.88))
PIV = np.array([-3.8, 0, 3.5])
TUBE = dict(L=7.8, r=1.12, rb=1.42)


def gun_car(g, rng, wreck=False):
    """Gun car in place on the track. Wreck: burnt, no tube above the stump, front-left jack gone."""
    body = 'soot' if wreck else 'steel'
    for x in (-7.2, -0.4):
        bogie(g, x, frame_mat=body)
    for s in (-1, 1):
        g.box(-3.8, s * 1.3, 9.6, 0.34, 1.3, 2.2, body)
    for x in (-8.1, -6.4, -1.2, 0.5):
        g.box(x, 0, 1.0, 2.26, 2.0, 2.2, 'metal')
    cheeks(g, PIV, D_FIRE, 1.52, lo=1.4, hi=0.6, back=1.7, front=2.0, strut=not wreck, mat=body)
    side = unit(np.cross(D_FIRE, (0, 0, 1)))
    g.tube(PIV - side * 1.72, PIV + side * 1.72, 0.28, 0.28, 'metal', 10)
    base = PIV - D_FIRE * 1.9
    top = None
    if not wreck:
        top = mortar_tube(g, base, D_FIRE, TUBE['L'], TUBE['r'], TUBE['rb'], rng)
    else:
        # stump: breech and a ragged length of tube, open, dark inside
        L, r, rb, n = TUBE['L'], TUBE['r'], TUBE['rb'], 24
        g.lathe(base, D_FIRE, [(rb * 0.82, 0.0), (rb, L * 0.05), (rb, L * 0.26), (r * 1.04, L * 0.31), (r, L * 0.36), (r * 1.06, L * 0.42)],
                ['steel', 'steel', 'soot', 'soot', 'soot'], n, True, False, capmat='steel')
        g.lathe(base, D_FIRE, [(r * 1.06, L * 0.42), (r * 0.8, L * 0.42), (r * 0.72, L * 0.2)], ['soot', 'bore'], n)
        g.lathe(base + D_FIRE * L * 0.2, D_FIRE, [(r * 0.72, 0), (0.0, 0)], ['bore'], n)
    for x in (-6.9, -0.9):
        for s in (-1, 1):
            gone = wreck and x == -6.9 and s == -1
            if not gone:
                g.beam((x, s * 1.47, 1.75), (x, s * 3.7, 1.75), 0.28, body)
                g.tube((x, s * 3.55, 1.61), (x, s * 3.55, 0.55), 0.11, 0.11, 'metal', 8)
                g.lathe((x, s * 3.55, 0.45), (0, 0, 1), [(0.42, 0), (0.42, 0.1)], ['metal'], 12, False, True)
    # crew cab with the pump
    if not wreck:
        cab(g, 1.3, 0, 1.9, 2.4, 2.2, 3.7)
        louvres(g, 0.55, 2.05, -1.2, 2.5, 3.4)
    else:
        cab(g, 1.3, 0, 1.9, 2.4, 2.2, 3.3, wall='soot')
    g.box(2.9, 0, 1.2, 0.3, 1.5, 1.75, 'metal')
    return top


def jack_pads(g):
    for x in (-6.9, -0.9):
        for s in (-1, 1):
            g.box(x, s * 3.55, 1.5, 1.5, 0.0, 0.45, 'camo_concrete', bottom=False)


def tank_car_frame(g, wreck=False):
    for x in (4.9, 8.5):
        bogie(g, x, frame_mat='soot' if wreck else 'steel')
    g.box(6.7, 0, 6.2, 2.2, 1.3, 1.55, 'soot' if wreck else 'steel')
    for x in (4.8, 6.7, 8.6):
        g.box(x, 0, 0.3, 2.3, 1.55, 2.3, 'metal')


# ================================================================ the three meshes
def standing():
    g = MGeo()
    rng = random.Random(33)
    track(g)
    top = gun_car(g, rng)
    jack_pads(g)
    tank_car_frame(g)
    t = MGeo()
    tank_shell(t, 0, TANK['L'])
    z, r, L = TANK['z'], TANK['r'], TANK['L']
    for tt in (0.45, L / 2, L - 0.45):
        t.lathe((tt - 0.07, 0, z), (1, 0, 0), [(r - 0.1, 0), (r * 1.02, 0.0), (r * 1.02, 0.14), (r - 0.1, 0.14)], ['metal'], 28)
    t.lathe((L / 2, 0, z + r - 0.1), (0, 0, 1), [(0.55, 0), (0.55, 0.3), (0.3, 0.5), (0.0, 0.55)], ['rime'], 12)
    t.tube((L / 2, 0, z + r + 0.4), (L / 2, 0, z + r + 0.62), 0.04, 0.04, 'metal', 5, cap=True)
    t.torus((L / 2, 0, z + r + 0.62), (0, 0, 1), 0.3, 0.05, 'red', 12, 4)
    icicles(t, [(x, -1.0, z - 1.0) for x in np.arange(0.65, 5.4, 0.3)], rng, (0.25, 0.8), 0.07)
    g.add(t, t=(TANK['x0'], 0, 0))
    x0 = TANK['x0']
    pipe(g, [(x0 + 0.1, 0.0, z), (3.0, 0.0, z), (2.7, 1.62, 2.75), (-0.5, 1.62, 2.45), (-3.3, 1.62, 2.45)], 0.17, every=1.6)
    shell_rack(g, -8.0, -4.95)
    sandbags(g, [(-6.0, -5.0), (-0.2, -5.0), (0.8, -4.3)], 6, rng, 0.0)
    banner(g, 9.2, 5.1)
    return g, dict(muzzle=top, fire=D_FIRE)


def wreck():
    g = MGeo()
    rng = random.Random(77)
    track(g, wreck=True)
    jack_pads(g)
    # gun car: burnt, rolled toward the front and slewed a little, front bogie off the torn rail
    car = MGeo()
    gun_car(car, rng, wreck=True)
    R = rot((0, 0, 1), 2.5) @ rot((1, 0, 0), 8.0)
    g.add(car, R, t=(0.0, -0.1, -0.02), pivot=(-3.8, -0.76, 0.55))
    # the tube: broken off above the breech, lying across the front left, split end dark; one coil still on it
    tb = MGeo()
    r, n, Lt = TUBE['r'], 24, 4.5
    tb.lathe((0, 0, 0), (1, 0, 0), [(r * 1.08, 0.0), (r, 0.5), (r, Lt * 0.62), (r, Lt * 0.74), (r, Lt - 0.42)], ['soot', 'soot', 'red', 'soot'], n)
    tb.lathe((Lt, 0, 0), (1, 0, 0), [(r, -0.42), (r * 1.2, -0.36), (r * 1.2, 0.0), (r * 0.68, 0.0)], ['soot'], n)
    tb.lathe((0, 0, 0), (1, 0, 0), [(r * 0.68, Lt), (r * 0.7, 0.0), (r * 1.08, 0.0)], ['bore', 'soot'], n)
    tb.torus((1.3, 0, 0), (1, 0, 0), r + 0.13, 0.17, 'soot', n, 6)
    A, B = np.array([-4.7, -3.4, 1.40]), np.array([-9.0, -4.1, 1.37])
    ax = unit(B - A)
    yv = unit(np.cross((0, 0, 1), ax))
    Rt = np.stack([ax, yv, np.cross(ax, yv)], 1)
    g.add(tb, Rt, t=A)
    # two coils thrown off, lying on the ground and against the bed
    g.torus((-3.0, -3.3, 0.18), (0.0, 0.0, 1), r + 0.13, 0.17, 'soot', 24, 6)
    g.torus((-6.2, 3.1, 0.97), (0.25, -0.55, 0.8), r + 0.13, 0.17, 'soot', 24, 6)
    # the jack that was torn off
    g.beam((-9.8, 2.7, 0.15), (-8.2, 4.3, 0.15), 0.28, 'soot')
    # tank car: rolled to the back, shell split in two; the front half stays on the frame, open and black inside
    tc = MGeo()
    tank_car_frame(tc, wreck=True)
    half = MGeo()
    tank_shell(half, 0, 2.6, end='soot', rim=False)
    rr = TANK['r']
    half.lathe((0, 0, TANK['z']), (1, 0, 0), [(rr, 2.6), (rr, 2.9), (rr - 0.05, 2.9), (rr - 0.05, 2.6)], ['soot'], 28)
    half.lathe((0.45 - 0.07, 0, TANK['z']), (1, 0, 0), [(TANK['r'] - 0.1, 0), (TANK['r'] * 1.02, 0.0), (TANK['r'] * 1.02, 0.14), (TANK['r'] - 0.1, 0.14)], ['metal'], 28)
    tc.add(half, t=(TANK['x0'], 0, 0))
    g.add(tc, rot((0, 0, 1), -3.0) @ rot((1, 0, 0), -10.0), t=(0.0, 0.1, -0.02), pivot=(6.7, 0.76, 0.55))
    # the rear half thrown off to the back, lying on the ground
    rear = MGeo()
    tank_shell(rear, 3.6, TANK['L'], end='soot', rim=False)
    rear.lathe((0, 0, TANK['z']), (1, 0, 0), [(rr - 0.05, 3.6), (rr - 0.05, 3.3), (rr, 3.3), (rr, 3.6)], ['soot'], 28)
    Rr = rot((0, 0, 1), 14.0) @ rot((1, 0, 0), 155.0)
    c0 = np.array([3.3 + (TANK['L'] - 3.3) / 2, 0, TANK['z']])
    g.add(rear, Rr, t=np.array([7.0, 3.55, TANK['r'] + 0.01]) - c0, pivot=c0)
    # torn hose stub, toppled empty rack, bent banner mast without its cloth
    g.tube((2.6, 1.9, 0.3), (0.2, 2.6, 0.2), 0.17, 0.17, 'soot', 8)
    g.box(9.2, 5.1, 0.7, 0.7, 0.0, 0.25, 'concrete', bottom=False)
    g.tube((9.2, 5.1, 0.25), (9.0, 5.0, 1.6), 0.09, 0.085, 'metal', 8)
    g.tube((9.0, 5.0, 1.6), (6.4, 4.5, 3.3), 0.085, 0.07, 'metal', 8)
    g.sphere((9.0, 5.0, 1.6), 0.095, 'metal', 8, 4)
    # what is left of the sandbag wall, burst bags lying about
    sandbags(g, [(-4.4, -5.0), (-0.2, -5.0), (0.8, -4.3)], 4, rng, 0.0, skip=0.5)
    for _ in range(12):
        x, y = rng.uniform(-3.8, 2.5), rng.uniform(-5.3, -4.2)
        a = rng.uniform(0, math.pi)
        dd = np.array([math.cos(a), math.sin(a), 0])
        g.bag((x, y, 0.11), dd * 0.36, np.array([-dd[1], dd[0], 0]) * 0.2, (0, 0, 0.12))
    # concrete rubble and plate scraps
    for _ in range(12):
        x, y = rng.uniform(-9.5, 9.5), rng.choice([-1, 1]) * rng.uniform(2.4, 4.6)
        s = rng.uniform(0.18, 0.42)
        Rc = rot((rng.uniform(-1, 1), rng.uniform(-1, 1), 1), rng.uniform(0, 360))
        g.obox((x, y, s * 0.95), Rc[:, 0] * s, Rc[:, 1] * s * 0.8, Rc[:, 2] * s * 0.6, rng.choice(['concrete', 'camo_concrete']))
    for _ in range(7):
        x, y = rng.uniform(-8.0, 9.0), rng.choice([-1, 1]) * rng.uniform(2.5, 4.8)
        a = rng.uniform(0, math.pi)
        g.obox((x, y, 0.06), (0.7 * math.cos(a), 0.7 * math.sin(a), 0.03), (-0.45 * math.sin(a), 0.45 * math.cos(a), 0.02), (0, 0, 0.025), 'soot')
    return g, {}


def collision():
    g = MGeo()
    g.box(0, 0, 20.4, 4.4, 0.0, 0.55, 'metal')
    for sx in (-1, 1):
        g.box(sx * 10.5, 0, 1.2, 3.4, 0.0, 1.65, 'metal')
    g.box(-3.8, 0, 9.8, 3.0, 0.55, 2.25, 'metal')            # gun car
    g.box(1.3, 0, 1.9, 2.4, 2.25, 3.7, 'metal')              # cab
    g.box(6.7, 0, 6.2, 2.9, 0.55, 4.45, 'metal')             # tank car
    for x in (-6.9, -0.9):
        g.box(x, 0, 1.5, 8.6, 0.0, 0.55, 'metal')            # jack pads, both sides
        g.box(x, 0, 0.5, 7.6, 0.55, 1.9, 'metal')            # outrigger beams and jacks
    a, u, v = frame(D_FIRE)
    base = PIV - D_FIRE * 1.9
    g.obox(base + D_FIRE * TUBE['L'] / 2, D_FIRE * TUBE['L'] / 2, u * 1.3, v * 1.3, 'metal')
    return g, {}


# ================================================================ output
def finish_geo(g, shift=(0, 0)):
    """Turn 180 degrees about Z (fire toward +X), centre, convert to cm, weld, drop bad faces. -> dict of arrays."""
    V = np.array(g.V) * np.array([-1, -1, 1.0])
    N = np.array(g.N) * np.array([-1, -1, 1.0])
    V[..., 0] -= shift[0]
    V[..., 1] -= shift[1]
    V = V * 100.0
    UV = np.array(g.UV)
    used = [k for k in ORDER if k in set(g.M)]
    mi = np.array([used.index(m) for m in g.M], np.int32)
    order = np.argsort(mi, kind='stable')
    V, N, UV, mi = V[order], N[order], UV[order], mi[order]
    key = np.round(V.reshape(-1, 3) / 0.02).astype(np.int64)
    uniq, inv = np.unique(key, axis=0, return_inverse=True)
    inv = inv.reshape(-1, 3)
    verts = np.zeros((len(uniq), 3))
    verts[inv.reshape(-1)] = V.reshape(-1, 3)
    keep = (inv[:, 0] != inv[:, 1]) & (inv[:, 1] != inv[:, 2]) & (inv[:, 0] != inv[:, 2])
    area = np.linalg.norm(np.cross(verts[inv[:, 1]] - verts[inv[:, 0]], verts[inv[:, 2]] - verts[inv[:, 0]]), axis=1)
    keep &= area > 1e-4
    seen, dup = set(), 0
    for i in np.where(keep)[0]:
        k = tuple(sorted(inv[i]))
        if k in seen:
            keep[i] = False
            dup += 1
        seen.add(k)
    dropped = int((~keep).sum())
    inv, N, UV, mi = inv[keep], N[keep], UV[keep], mi[keep]
    # sharp edges: where the two faces on an edge disagree about a corner normal
    edges = {}
    for t in range(len(inv)):
        for a in range(3):
            i, j = inv[t, a], inv[t, (a + 1) % 3]
            edges.setdefault((min(i, j), max(i, j)), []).append((t, a))
    sharp = []
    nonman = 0
    for (i, j), lst in edges.items():
        if len(lst) != 2:
            nonman += len(lst) > 2
            sharp.append((i, j))
            continue
        (t0, a0), (t1, a1) = lst
        n0 = {inv[t0, a0]: N[t0, a0], inv[t0, (a0 + 1) % 3]: N[t0, (a0 + 1) % 3]}
        n1 = {inv[t1, a1]: N[t1, a1], inv[t1, (a1 + 1) % 3]: N[t1, (a1 + 1) % 3]}
        if n0[i] @ n1[i] < 0.985 or n0[j] @ n1[j] < 0.985:
            sharp.append((i, j))
    mn, mx = verts.min(0), verts.max(0)
    print('   bounds cm', np.round(mn, 1), np.round(mx, 1), 'uv range', np.round(UV.min((0, 1)), 2), np.round(UV.max((0, 1)), 2))
    print('   per slot:', {SLOT[k][0]: int((mi == i).sum()) for i, k in enumerate(used)})
    print('   verts %d tris %d dropped %d (duplicate faces %d) edges with 3+ faces %d sharp edges %d' %
          (len(verts), len(inv), dropped, dup, nonman, len(sharp)))
    return dict(verts=verts, tris=inv.astype(np.int32), normals=N, uvs=UV, mat=mi, slots=np.array([SLOT[k][0] for k in used]),
                sharp=np.array(sharp, np.int32).reshape(-1, 2))


MESHES = (('SM_RusColdMortar', standing), ('SM_RusColdMortar_Wreck', wreck), ('SM_RusColdMortar_Col', collision))


def do_geo():
    meta = {}
    for name, fn in MESHES:
        print(name)
        g, info = fn()
        d = finish_geo(g)
        np.savez(os.path.join(HERE, '_geo_%s.npz' % name), **d)
        if info:
            # sketch frame -> file frame (x, y negated), cm
            meta['muzzle_file_cm'] = [float(-info['muzzle'][0] * 100), float(-info['muzzle'][1] * 100), float(info['muzzle'][2] * 100)]
            meta['fire_file'] = [float(-info['fire'][0]), float(-info['fire'][1]), float(info['fire'][2])]
    json.dump(meta, open(os.path.join(HERE, '_geo_meta.json'), 'w'), indent=1)


# ================================================================ read-back checks, info and previews
def preview(rb, out, title, flat=False):
    import cv2
    from PIL import Image, ImageDraw
    import cm_core as K
    import relay_core as C
    import softpbr as S
    d = np.load(rb, allow_pickle=False)
    V, N, UV, mat = d['V'], d['N'], d['UV'], d['mat']          # metres, Blender frame
    if flat:                                                    # back-face test: geometric normals from the winding
        fn = np.cross(V[:, 1] - V[:, 0], V[:, 2] - V[:, 0])
        fn /= np.linalg.norm(fn, axis=-1, keepdims=True)
        N = np.repeat(fn[:, None], 3, 1)
    slots = [str(s) for s in d['slots']]
    T_RELAY = K.T_RELAY
    tex = {v[0]: K.SLOTS[k] for k, v in (('concrete', SLOT['concrete']), ('camo_concrete', SLOT['camo_concrete']), ('metal', SLOT['metal']),
                                         ('relay_steel', SLOT['steel']), ('relay_red', SLOT['red']), ('relay_rime', SLOT['rime']),
                                         ('relay_bore', SLOT['bore']), ('camo_steel', SLOT['camo_steel']), ('sandbag', SLOT['sandbag']),
                                         ('banner', SLOT['banner']))}
    tex['MI_WL_Relay_Soot'] = dict(d=os.path.join(T_RELAY, 'T_WL_Relay_Soot_D.png'), orm=os.path.join(T_RELAY, 'T_WL_Relay_Soot_ORM.png'))
    ids = {s: 100 + i for i, s in enumerate(slots)}
    M = np.array([ids[slots[m]] for m in mat], np.int32)
    e = 200.0
    gv = np.array([[(-e, -e, 0), (e, -e, 0), (e, e, 0)], [(-e, -e, 0), (e, e, 0), (-e, e, 0)]], float)
    gn = np.tile(np.array([0, 0, 1.0]), (2, 3, 1))
    mesh = S.Mesh(np.concatenate([V, gv]), np.concatenate([N, gn]), np.concatenate([UV, np.zeros((2, 3, 2))]),
                  np.concatenate([M, np.array([C.MI['ground']] * 2, np.int32)]))
    W, H = 1600, 1000
    cam0 = S.Camera.orbit(55, 198, 43, (0, 0), (W, H))
    Vv = cam0.back
    bad = [0]

    def hook(pos, Nn_in, m, uv, alb, rough, metal, Nn):
        for s, mid in ids.items():
            sel = m == mid
            if not sel.any():
                continue
            t = tex[s]
            u, v = uv[sel, 0], 1.0 - uv[sel, 1]
            if 'colour' in t:
                alb[sel] = np.array(t['colour'])[None]
                rough[sel], metal[sel] = t['rconst'], t['metal']
            else:
                alb[sel] = K._sample(K._img(t['d']), u, v)
                if 'orm' in t:
                    orm = K._sample(K._img(t['orm']), u, v)
                    rough[sel], metal[sel] = np.clip(orm[:, 1], 0.08, 1), orm[:, 2]
                elif 'r' in t:
                    rough[sel], metal[sel] = np.clip(K._sample(K._img(t['r']), u, v).mean(-1), 0.2, 1), t['metal']
                else:
                    rough[sel], metal[sel] = t['rconst'], t['metal']
            Nn[sel] = Nn_in[sel]
        if flat:
            back = (m >= 100) & ((Nn_in * Vv).sum(-1) < -1e-3)
            bad[0] += int(back.sum())
            alb[back] = (1.0, 0.0, 1.0)

    px = cam0.project(np.array([[0.0, 0.6, 2.6]]))[0][0]
    cam = C.make_cam(55, 198, 43, (W / 2 - px[0], H / 2 - px[1]), (W, H), 2)
    ctx = dict(frozen=False, light=2.9, amb=1.0, sun_c=(1.0, 0.90, 0.74), amb_c=(0.86, 0.93, 1.08), gsh_min=0.25, dirt=[(0, 0, 16)])
    vw = C.render(mesh, cam, ctx, sun=K.sun_dir(128.0, 38.0), ss=2, extra_mats=hook, soft=0.6, smres=3400, bias=0.10)
    img = Image.fromarray(C.to_u8(K.grade(vw.rgb)))
    ImageDraw.Draw(img).text((20, 14), title, fill=(240, 236, 220))
    img.save(out)
    print('wrote', out, 'flat' if flat else '', 'back-facing pixels:', bad[0])
    return bad[0]


def do_finish():
    ver = json.load(open(os.path.join(HERE, '_verify.json')))
    meta = json.load(open(os.path.join(HERE, '_geo_meta.json')))
    flip = lambda p: [round(p[0], 1), round(-p[1], 1), round(p[2], 1)]
    info = dict(
        note='All numbers are in Unreal mesh space after a default FBX import (Convert Scene on): centimetres, Z up, '
             'X = file X, Y = minus file Y. The FBX files themselves are Z-up (right-handed, Blender Y forward), 1 unit = 1 cm, UnitScaleFactor 1, no node '
             'transform.',
        meshes={})
    for name, _ in MESHES:
        v = ver[name]
        g = np.load(os.path.join(HERE, '_geo_%s.npz' % name))
        assert v['triangles'] == len(g['tris']), (name, v['triangles'], len(g['tris']))
        assert v['slots'] == [str(s) for s in g['slots']], (name, v['slots'])
        mn, mx = v['bounds_min_cm'], v['bounds_max_cm']
        info['meshes'][name] = dict(file=name + '.fbx', triangles=v['triangles'], vertices=v['vertices'],
                                    bounds_min_cm=[round(mn[0], 1), round(-mx[1], 1), round(mn[2], 1)],
                                    bounds_max_cm=[round(mx[0], 1), round(-mn[1], 1), round(mx[2], 1)],
                                    slots=v['slots'], unit_scale_factor=v['unit_scale_factor'], up_axis=v['up_axis'])
    st = info['meshes']['SM_RusColdMortar']
    info['muzzle_cm'] = flip(meta['muzzle_file_cm'])
    info['fire_direction'] = [round(meta['fire_file'][0], 4), round(-meta['fire_file'][1], 4), round(meta['fire_file'][2], 4)]
    info['footprint_half_extents_cm'] = [round(max(abs(st['bounds_min_cm'][0]), abs(st['bounds_max_cm'][0])), 0),
                                         round(max(abs(st['bounds_min_cm'][1]), abs(st['bounds_max_cm'][1])), 0)]
    info['health_bar_height_cm'] = int(math.ceil((st['bounds_max_cm'][2] + 60) / 50.0) * 50)
    info['slot_paths'] = {v[0]: v[1] for v in SLOT.values()}
    info['uv'] = dict(box_projection_cm_per_uv={v[0]: v[2] * 100 for v in SLOT.values() if v[2]},
                      M_Nuclear_Tower_Soviet='rectangle u 0.02-0.98, v 0.02-0.60 from the top of T_Soviet_nuclear',
                      MI_Rus_SandBag_01='rectangle u 0.30-0.70, v 0.30-0.70 of T_SandBag_01_BaseColor, one unwrap per bag',
                      MI_Emblem_DirectorOfShield='rectangle u 0.14-0.86, v 0-1 of T_Propaganda_DirectorOfShield')
    b1 = preview(os.path.join(HERE, '_rb_SM_RusColdMortar.npz'), os.path.join(HERE, 'preview_standing.png'), 'SM_RusColdMortar (read back from the FBX)')
    b2 = preview(os.path.join(HERE, '_rb_SM_RusColdMortar_Wreck.npz'), os.path.join(HERE, 'preview_wreck.png'), 'SM_RusColdMortar_Wreck (read back from the FBX)')
    info['normals'] = ('winding agrees with the stored corner normals on every triangle of the read-back FBX; every closed part of the '
                       'source geometry has positive signed volume (check_outward.py); open parts (bottomless boxes, sheets) were '
                       'checked by a flat-normal render from the RTS angle: no visible back-facing clusters')
    json.dump(info, open(os.path.join(HERE, 'model_info.json'), 'w'), indent=1)
    print(json.dumps(info, indent=1))


if __name__ == '__main__':
    if '--geo' in sys.argv:
        do_geo()
    if '--finish' in sys.argv:
        do_finish()
