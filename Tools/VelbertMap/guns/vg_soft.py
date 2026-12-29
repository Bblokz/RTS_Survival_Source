"""Earth banks and camouflage nets (Blender). Metres, Unreal frame (mirrored later with everything else)."""
import math
import random

import bmesh
import numpy as np
from mathutils import Vector, noise


def G_smooth(a, b, x):
    t = min(1.0, max(0.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def nz(x, y, s, seed):
    return noise.noise(Vector((x * s + seed * 3.7, y * s - seed * 1.9, seed * 0.37)))


def bank(line, crest=0.8, run=1.8, taper=(1.2, 1.2), seed=1, side=1):
    """Earth heaped behind a wall: steep to the wall, a rough crest, a slope that ends 30 cm in the ground.
    Vertex colour as M_FieldTrench_Bank wants it: red = fresh spoil, green = blend into the ground at the foot."""
    pts = [Vector((p[0], p[1])) for p in line]
    hs = [p[2] for p in line]
    acc = [0.0]
    for a, b in zip(pts, pts[1:]):
        acc.append(acc[-1] + (b - a).length)
    total = acc[-1]
    n = max(3, int(total / 0.55))
    bm = bmesh.new()
    col = bm.loops.layers.color.new("Col")
    uv = bm.loops.layers.uv.new("UVMap")
    rows, cr = [], []
    prof = [(0.0, -0.30), (0.02, 0.93), (0.22, 1.0), (0.62, 1.02), (1.0, 0.97), (1.30, 0.78), (1.62, 0.45), (1.92, 0.12), (2.0, -0.30)]
    red = [0.9, 1.0, 1.0, 0.95, 0.80, 0.45, 0.15, 0.0, 0.0]
    for i in range(n + 1):
        t = total * i / n
        k = max(0, min(len(acc) - 2, next((j for j in range(len(acc) - 1) if acc[j + 1] >= t), len(acc) - 2)))
        f = (t - acc[k]) / max(acc[k + 1] - acc[k], 1e-6)
        p, h = pts[k].lerp(pts[k + 1], f), hs[k] * (1 - f) + hs[k + 1] * f
        d = (pts[min(k + 2, len(pts) - 1)] - pts[k]).normalized() * f + (pts[k + 1] - pts[max(k - 1, 0)]).normalized() * (1 - f)
        d.normalize()
        out = Vector((-d.y, d.x)) * side
        end = 1.0
        if taper[0] and t < taper[0]:
            end = min(end, t / taper[0])
        if taper[1] and total - t < taper[1]:
            end = min(end, (total - t) / taper[1])
        end = math.sin(end * math.pi / 2)
        row = []
        for j, (o, z) in enumerate(prof):
            w = o * crest if o <= 1 else crest + (o - 1) * run
            w *= 0.55 + 0.45 * end
            q = p + out * (w + (0.12 * nz(p.x + o, p.y, 0.9, seed) if j > 1 else 0))
            zz = z * h if z > 0 else z
            if z > 0:
                zz = zz * end - 0.06 * (1 - end) + (0.15 * nz(q.x, q.y, 1.1, seed) + 0.07 * nz(q.x, q.y, 3.1, seed + 5)) * min(1, h) * end
            row.append(bm.verts.new((q.x, q.y, zz)))
        rows.append(row)
        cr.append(end)
    for i in range(n):
        for j in range(len(prof) - 1):
            v = (rows[i][j], rows[i + 1][j], rows[i + 1][j + 1], rows[i][j + 1])
            f = bm.faces.new(v)
            f.smooth = True
            for l, (a, b) in zip(f.loops, ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))):
                q = l.vert.co
                g = max(0.0, min(1.0, 1 - q.z / 0.45))
                l[col] = (red[b] * cr[a], g, 0, 1)
                l[uv].uv = (q.x * 0.5, q.y * 0.5)
    bm.normal_update()
    up = sum(f.normal.z * f.calc_area() for f in bm.faces)
    if up < 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    return bm


def _mound_f(x, y, at, yaw, half, seed):
    """0 in the middle of a mound, 1 on its ragged edge."""
    a = math.radians(yaw)
    dx, dy = x - at[0], y - at[1]
    u, v = (dx * math.cos(a) + dy * math.sin(a)) / half[0], (-dx * math.sin(a) + dy * math.cos(a)) / half[1]
    b = math.atan2(v, u)
    return (abs(u) ** 3 + abs(v) ** 3) ** (1 / 3) / (1 + 0.13 * nz(math.cos(b) * 1.8, math.sin(b) * 1.8, 1.0, seed) + 0.07 * nz(math.cos(b) * 5, math.sin(b) * 5, 1.0, seed + 2))


def mound(at, yaw, half, top=0.6, seed=1):
    """Sods and earth on a roof: grass on top (the ground's own colour), a broken, steep edge of dark earth. Colours as bank()."""
    bm = bmesh.new()
    col, uv = bm.loops.layers.color.new("Col"), bm.loops.layers.uv.new("UVMap")
    a = math.radians(yaw)
    n, fs = 44, (1.03, 1.0, 0.95, 0.86, 0.70, 0.50, 0.26)
    rows = []
    for f in fs:
        row = []
        for i in range(n):
            b = 2 * math.pi * i / n
            lo, hi = 0.2, 2.0                                                                 # radius on this ray where _mound_f is f
            for _ in range(18):
                m = (lo + hi) / 2
                u, v = m * half[0] * math.cos(b), m * half[1] * math.sin(b)
                x, y = at[0] + u * math.cos(a) - v * math.sin(a), at[1] + u * math.sin(a) + v * math.cos(a)
                lo, hi = (m, hi) if _mound_f(x, y, at, yaw, half, seed) < f else (lo, m)
            lip = 0.17 + 0.16 * nz(x, y, 1.7, seed + 4)
            z = -0.05 if f > 1.01 else lip + (top - 0.17) * (1 - f ** 2.2) + (0.10 * nz(x, y, 1.3, seed + 6) + 0.06 * nz(x, y, 3.4, seed + 7)) * (0.4 if f > 0.9 else 1)
            bare = 1.0 if f > 0.99 else 0.85 if f > 0.94 else 0.35 if f > 0.8 else 0.0
            row.append((bm.verts.new((x, y, at[2] + z)), min(1, max(bare, 1.7 * nz(x, y, 1.1, seed + 9)))))
        rows.append(row)
    mid = (bm.verts.new((at[0], at[1], at[2] + top + 0.05)), 0.0)
    faces = [(rows[k][i], rows[k][(i + 1) % n], rows[k + 1][(i + 1) % n], rows[k + 1][i]) for k in range(len(fs) - 1) for i in range(n)] + [(rows[-1][i], rows[-1][(i + 1) % n], mid) for i in range(n)]
    for q in faces:
        f = bm.faces.new([v[0] for v in q])
        f.smooth = True
        for l, v in zip(f.loops, q):
            l[col] = (v[1], 0, 0, 1)
            l[uv].uv = (l.vert.co.x * 0.5, l.vert.co.y * 0.5)
    bm.normal_update()
    if sum(f.normal.z for f in bm.faces) < 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    return bm


def bowl(at, turn, size, seed):
    """Inside of a shell crater (vg_places.Set.hit): slopes of thrown earth from the rim down to a wet middle. Colours as bank()."""
    bm = bmesh.new()
    col, uv = bm.loops.layers.color.new("Col"), bm.loops.layers.uv.new("UVMap")
    n, rows = 36, []
    for f, h in ((1.03, 1.0), (0.93, 0.78), (0.78, 0.50), (0.58, 0.27), (0.36, 0.14), (0.16, 0.10)):
        row = []
        for i in range(n):
            k = 12 * i / n                                                                   # the same waves as the line of the rim
            q, b = f * size * (1 + 0.09 * math.sin(math.pi * k / 2 + seed)), math.radians(k * 30 + turn)
            x, y = at[0] + q * math.cos(b), at[1] + q * math.sin(b)
            z = h * (0.42 + 0.12 * math.sin(math.pi * k / 3 + seed)) + (0 if f > 1 else 0.09 * nz(x, y, 2.6, seed + 3) + 0.05 * nz(x, y, 6.0, seed + 5))
            row.append((bm.verts.new((x, y, max(0.05, z))), min(1, max(0.45, 0.82 + 0.8 * nz(x, y, 2.2, seed + 7)))))
        rows.append(row)
    mid = (bm.verts.new((at[0], at[1], 0.06)), 0.7)
    for q in [(rows[k][i], rows[k][(i + 1) % n], rows[k + 1][(i + 1) % n], rows[k + 1][i]) for k in range(len(rows) - 1) for i in range(n)] + [(rows[-1][i], rows[-1][(i + 1) % n], mid) for i in range(n)]:
        f = bm.faces.new([v[0] for v in q])
        f.smooth = True
        for l, v in zip(f.loops, q):
            l[col] = (v[1], 0, 0, 1)
            l[uv].uv = (l.vert.co.x * 0.5, l.vert.co.y * 0.5)
    bm.normal_update()
    if sum(f.normal.z for f in bm.faces) < 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    return bm


def bare_dud(me, tag, tags):
    """Takes the ring of clods and the dark disc off a dud of the atlas Works (module name with a ! at the end): the hole is dud_pit()."""
    drop = {tags.index(t) for t in ("EARTH", "DARK")}
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[f for f, t in zip(bm.faces, tag) if t in drop], context="FACES")
    bm.to_mesh(me)
    bm.free()


def dud_pit(pits, spoil, seed, reach=3.6, step=0.105):
    """Hole of a dud in flat ground, as a height field: broken crest, a side that has slumped, spoil thrown to one side; it dips under the ground at its edge.
    pits: at, a, b (half axes), turn, h (crest), floor, run (width of the outer slope), slump = ((bearing, half width in degrees, 0..1), ...). spoil: (x, y, radius, height) heaps.
    Vertex colour for M_VEL_GUN_Earth: red = earth (0: colour of the ground), green = foot, takes the normal of the ground, blue = dark (0) to light (1), 0.5 as painted."""
    def window(b, lot):
        s = 0.0
        for mid, half, k in lot:
            d = abs((b - mid + 180) % 360 - 180) / half
            s = max(s, k * (1 - G_smooth(0.45, 1.25, d)))
        return s

    def height(x, y):
        """height, how deep inside (0 = crest, 1 = middle), nearness of the crest, slump"""
        inside, tail, best = None, 0.0, (9.0, 0.0)
        for i, q in enumerate(pits):
            t = math.radians(q["turn"])
            dx, dy = x - q["at"][0], y - q["at"][1]
            u, v = (dx * math.cos(t) + dy * math.sin(t)) / q["a"], (-dx * math.sin(t) + dy * math.cos(t)) / q["b"]
            m, b = math.hypot(u, v), math.degrees(math.atan2(dy, dx))
            cb, sb = math.cos(math.radians(b)), math.sin(math.radians(b))
            sl = window(b, q["slump"])
            edge = 1 + 0.20 * nz(cb, sb, 1.4, seed + i) + 0.16 * nz(cb, sb, 3.6, seed + 11 + i) + 0.28 * sl
            size = math.hypot(dx, dy) / max(m, 1e-4)                                         # metres from the middle to the ellipse on this ray
            d = (m / edge - 1) * size
            H = 1.35 * q["h"] * (0.80 + 0.75 * nz(cb, sb, 1.9, seed + 23 + i) + 0.45 * nz(cb, sb, 5.5, seed + 31 + i)) * (1 - 0.86 * sl)
            H = max(H, 0.10)
            W = q["run"] * (1 + 0.8 * nz(cb, sb, 1.7, seed + 41 + i)) * (1 + 0.5 * sl)
            if d <= 0:
                depth = min(1, -d / (size * edge))
                z = q["floor"] + (H - q["floor"]) * (1 - depth) ** (2.4 - 1.3 * sl) + 0.10 * sl * (1 - depth) * depth * 4
                if inside is None or z < inside[0]:
                    inside = (z, depth)
            else:
                tail = max(tail, H * math.exp(-(d / W) ** 1.25))
            if abs(d) < abs(best[0]):
                best = (d, sl)
        z, depth = inside if inside else (tail, 0.0)
        heap = sum(h * math.exp(-((x - a) ** 2 + (y - b) ** 2) / r ** 2 * (1 + 0.8 * nz(x, y, 1.6, seed + 51))) for a, b, r, h in spoil)
        z += heap * (1 - 0.9 * min(1, depth * 4))
        k = min(1, z / 0.12) * (1 - 0.65 * min(1, depth * 3))
        z += k * (0.085 * nz(x, y, 1.9, seed + 3) + 0.075 * nz(x, y, 4.3, seed + 5) + 0.035 * nz(x, y, 9.0, seed + 7))
        return z, depth, best[0], best[1], heap

    n = int(2 * reach / step)
    grid = {}
    for i in range(n + 1):
        for j in range(n + 1):
            x, y = -reach + step * i, -reach + step * j
            x, y = x + 0.3 * step * nz(x, y, 7, seed + 61), y + 0.3 * step * nz(x, y, 7, seed + 62)
            z, depth, d, sl, heap = height(x, y)
            z -= 0.05
            if depth > 0:
                z = max(z, 0.025)
            grid[i, j] = (x, y, z, depth, d, sl)
    bm = bmesh.new()
    col, uv = bm.loops.layers.color.new("Col"), bm.loops.layers.uv.new("UVMap")
    vert = {}

    def at(k):
        if k not in vert:
            x, y, z, depth, d, sl = grid[k]
            red = 1.0 if depth > 0 else G_smooth(-0.02, 0.17, z + 0.16 * nz(x, y, 1.5, seed + 71) + 0.07 * nz(x, y, 5, seed + 72))
            crest = math.exp(-(d / 0.13) ** 2) * (1 - sl) * G_smooth(-0.12, 0.30, nz(x, y, 2.6, seed + 73))
            blue = 0.5 + 0.42 * crest - 0.52 * G_smooth(0.04, 0.50, depth) + 0.14 * nz(x, y, 1.8, seed + 74)
            foot = 0.0 if depth > 0 else 1 - G_smooth(0.0, 0.08, z)
            vert[k] = (bm.verts.new((x, y, z if z > 0 else max(-0.32, 6 * z))), (red, foot, min(1, max(0, blue)), 1))
        return vert[k]
    for i in range(n):
        for j in range(n):
            ks = ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))
            if max(grid[k][2] for k in ks) <= -0.012:
                continue
            q = [at(k) for k in ks]
            f = bm.faces.new([v[0] for v in q])
            f.smooth = True
            for l, v in zip(f.loops, q):
                l[col] = v[1]
                l[uv].uv = (l.vert.co.x * 0.4, l.vert.co.y * 0.4)
    bm.normal_update()
    if sum(f.normal.z for f in bm.faces) < 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    return bm


def net(corners, sag=0.35, seed=1, torn=0.0, drop=0.5, over=()):
    """Net over four posts: sags between them, lies on the mounds below it, has holes where it is torn. The hem hangs unevenly, and every few metres a rope
    pulls it out and down to a stake, so that the outline has no straight side."""
    a, b, c, d = [Vector(q) for q in corners]
    nu, nv = max(6, int((b - a).length / 0.55)), max(6, int((d - a).length / 0.55))
    bm = bmesh.new()
    uv, col = bm.loops.layers.uv.new("UVMap"), bm.loops.layers.color.new("Col")
    g, ropes = {}, []
    for i in range(-1, nu + 2):
        for j in range(-1, nv + 2):
            u, v = min(max(i / nu, 0), 1), min(max(j / nv, 0), 1)
            p = a.lerp(b, u).lerp(d.lerp(c, u), v)
            p.z -= sag * (1 - (2 * u - 1) ** 2 * (2 * v - 1) ** 2) * 0.9 * (0.6 + 0.4 * math.sin(math.pi * u) * math.sin(math.pi * v) * 1.6)
            p.z += 0.16 * nz(p.x, p.y, 0.8, seed) + 0.07 * nz(p.x, p.y, 2.0, seed + 3)
            for q in over:                                                                   # it lies on the turf roof
                f = _mound_f(p.x, p.y, q["at"], q["yaw"], q["half"], q["seed"])
                if f < 1.25:
                    p.z = max(p.z, q["at"][2] + 0.12 + q["top"] * (1 - min(1, f) ** 2.2) + 0.20 * max(0, 1.25 - max(1, f)) / 0.25)
            into = Vector((0, 0, 0))                                                         # between the ropes the edge sags inwards, by up to a metre: no straight side
            for gap, along, size, way in ((i, j, nv, b - a), (nu - i, j, nv, a - b), (j, i, nu, d - a), (nv - j, i, nu, a - d)):
                if gap < 5:
                    near = min([abs(along - k) for k in _ties(size)] + [abs(along), abs(along - size)])
                    k = (1 - math.exp(-(near / 1.3) ** 2)) * (0.45 + 1.5 * abs(nz(p.x * 1.3, p.y * 1.3, 0.8, seed + 12)))
                    into += Vector((way.x, way.y, 0)).normalized() * min(1.1, k) * (1 - max(gap, 0) / 5)
            p += into
            hem = (i < 0) + (i > nu) + (j < 0) + (j > nv)
            if hem:
                m = (a + b + c + d) / 4
                o = (p - m)
                o.z = 0
                o.normalize()
                along = j if (i < 0 or i > nu) else i
                size = nv if (i < 0 or i > nu) else nu
                near = min(abs(along - k) for k in _ties(size))                              # squares to the next rope
                pull = math.exp(-(near / 0.8) ** 2)
                p += o * (0.12 * hem + 0.34 * pull - 0.20 * (1 - pull) * abs(nz(p.x, p.y, 0.9, seed + 8)) * 2)
                p.z -= drop * (0.25 + 1.9 * abs(nz(p.x, p.y, 1.15, seed + 9)) + 0.55 * pull)
                if near == 0 and hem == 1 and not (torn and 0.5 + 0.9 * nz(p.x, p.y, 0.75, seed + 20) < torn):
                    ropes.append((p.copy(), Vector((p.x + o.x * (0.30 + 0.20 * p.z), p.y + o.y * (0.30 + 0.20 * p.z), 0.0)), o))
            p.z = max(p.z, 0.05)
            g[i, j] = (bm.verts.new(p), (i * 0.55, j * 0.55))
    # Real cloth, no masked card: thin ropes in the squares of the net and torn strips of camouflage canvas woven through them. The strips take their colour,
    # folds and seams from the canvas of the Works atlas (cloth_patch), so the net keeps PBR maps that passed the gate.
    r = random.Random(seed)
    pos = {k: x[0].co.copy() for k, x in g.items()}
    bmesh.ops.delete(bm, geom=list(bm.verts), context="VERTS")

    def quad(ps, uvs, tint):
        f = bm.faces.new([bm.verts.new(p) for p in ps])
        f.smooth = True
        for l, w in zip(f.loops, uvs):
            l[uv].uv, l[col] = w, (tint, 0, 0, 1)

    for top, foot, o in ropes:                                                               # guy ropes and stakes
        side = Vector((-o.y, o.x, 0)) * 0.017
        head = foot + Vector((0, 0, 0.24)) + o * 0.05
        quad([top - side, head - side, head + side, top + side], cloth_patch(r, (head - top).length, 0.034), 0.7)
        up = Vector((0, 0, 0.017))
        quad([top - up, head - up, head + up, top + up], cloth_patch(r, (head - top).length, 0.034), 0.7)
        w, lean = 0.035, o * 0.13
        ring = [Vector((w, 0, 0)), Vector((0, w, 0)), Vector((-w, 0, 0)), Vector((0, -w, 0))]
        uvs = cloth_patch(r, 0.5, 0.07, "BARK")
        for k in range(4):
            u0, u1 = ring[k], ring[(k + 1) % 4]
            quad([foot + u0 - Vector((0, 0, 0.1)), foot + u1 - Vector((0, 0, 0.1)), foot + u1 + lean + Vector((0, 0, 0.36)), foot + u0 + lean + Vector((0, 0, 0.36))], (uvs[0], uvs[3], uvs[2], uvs[1]), 1.0)
        quad([foot + u + lean + Vector((0, 0, 0.36)) for u in ring], uvs, 1.0)

    def surf(x, y):
        x, y = min(max(x, -1), nu + 0.999), min(max(y, -1), nv + 0.999)
        i, j = math.floor(x), math.floor(y)
        p = pos[i, j].lerp(pos[i + 1, j], x - i)
        return p.lerp(pos[i, j + 1].lerp(pos[i + 1, j + 1], x - i), y - j)

    def gone(p):
        return torn and 0.5 + 0.9 * nz(p.x, p.y, 0.75, seed + 20) < torn
    for (i, j), p in pos.items():
        for q in (pos.get((i + 1, j)), pos.get((i, j + 1))):
            if q is None or gone((p + q) / 2):
                continue
            side = (q - p).cross(Vector((0, 0, 1)))
            if side.length < 1e-4:
                continue
            side = side.normalized() * 0.016
            c0, c1, c2, c3 = cloth_patch(r, (q - p).length, 0.032)
            quad([p - side, q - side, q + side, p + side], (c0, c1, c2, c3), 0.55)
    for i in range(-1, nu + 1):
        for j in range(-1, nv + 1):
            for _ in range(r.choice((3, 4, 4, 5))):
                x, y = i + r.random(), j + r.random()
                m = surf(x, y)
                rim = min(x, y, nu - x, nv - y)
                if rim < 0.7 and r.random() < 0.30 + 0.5 * (nz(m.x, m.y, 1.6, seed + 33) > 0.05):    # frayed hem
                    continue
                if gone(m) or nz(m.x, m.y, 0.9, seed + 31) > 0.42:                           # thin places, where one sees through
                    continue
                a = math.radians(r.choice((38, -42, 5, 84)) + r.uniform(-24, 24))
                ln, wd = r.uniform(0.34, 0.72) / 0.55, r.uniform(0.09, 0.19) / 0.55
                d, e = (math.cos(a) * ln / 2, math.sin(a) * ln / 2), (-math.sin(a) * wd / 2, math.cos(a) * wd / 2)
                up, bow, curl = r.uniform(-0.02, 0.05), r.uniform(0.02, 0.07), r.uniform(-0.05, 0.02)
                line = []
                for t, h, k in ((-1, curl, r.uniform(0.45, 1.0)), (0, bow, 1.0), (1, curl, r.uniform(0.35, 1.0))):
                    line.append([surf(x + d[0] * t + e[0] * k * z, y + d[1] * t + e[1] * k * z) + Vector((0, 0, up + h + 0.02 * z)) for z in (-1, 1)])
                c0, c1, c2, c3 = cloth_patch(r, ln * 0.55, wd * 0.55)
                m0, m1 = [(c0[n] + c1[n]) / 2 for n in (0, 1)], [(c3[n] + c2[n]) / 2 for n in (0, 1)]
                tint = r.uniform(0.62, 1.0)
                quad([line[0][0], line[1][0], line[1][1], line[0][1]], (c0, m0, m1, c3), tint)
                quad([line[1][0], line[2][0], line[2][1], line[1][1]], (m0, c1, c2, m1), tint)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0004)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.normal_update()
    flip = [f for f in bm.faces if f.normal.z < 0]                                           # the material is two-sided; the top is the front
    bmesh.ops.reverse_faces(bm, faces=flip)
    return bm


def _ties(size):
    """Squares of an edge where a rope pulls it: about every 2.5 m, never at the corner posts."""
    k = max(1, round(size * 0.55 / 2.5))
    return [round(size * (i + 0.5) / k) for i in range(k)]


_PATCH = {}


def cloth_patch(r, length, width, tag="CANVAS"):
    """Corners (uv) of a piece of this size (metres) inside the painted canvas (or bark) of the Works atlas."""
    _CLOTH = _PATCH.setdefault(tag, {})
    if not _CLOTH:
        z = np.load("V:/RR_Velbert/blender/guns/atlas_Works.npz")
        k = [str(t) for t in z["tags"]].index(tag)
        tri = z["uv"][z["tag"] == k]
        n = 1024
        mask = np.zeros((n, n), bool)
        for a, b, c in tri * n:
            lo, hi = np.floor(np.minimum(np.minimum(a, b), c)).astype(int), np.ceil(np.maximum(np.maximum(a, b), c)).astype(int)
            X, Y = np.meshgrid(np.arange(lo[0], hi[0] + 1) + 0.5, np.arange(lo[1], hi[1] + 1) + 0.5)
            e = [(q[0] - p[0]) * (Y - p[1]) - (q[1] - p[1]) * (X - p[0]) for p, q in ((a, b), (b, c), (c, a))]
            ins = (np.minimum(np.minimum(*e[:2]), e[2]) >= -0.3) | (np.maximum(np.maximum(*e[:2]), e[2]) <= 0.3)
            yy, xx = np.clip(Y[ins].astype(int), 0, n - 1), np.clip(X[ins].astype(int), 0, n - 1)
            mask[yy, xx] = True
        _CLOTH.update(sum=np.pad(np.cumsum(np.cumsum(mask, 0), 1), ((1, 0), (1, 0))), n=n)
        lots = []
        for w, h in ((24, 8), (16, 6), (10, 4), (10, 2)):                                             # texels of a 1024 atlas; 0.031 uv per metre
            c = _CLOTH["sum"]
            full = c[h:, w:] - c[:-h, w:] - c[h:, :-w] + c[:-h, :-w] == w * h
            lots.append((w, h, np.argwhere(full)))
        _CLOTH["lots"] = lots
        print("PATCH places", tag, [(w, h, len(q)) for w, h, q in lots])
    n = _CLOTH["n"]
    W, H = length * 0.031 * n, width * 0.031 * n
    w, h, lots = next((q for q in reversed(_CLOTH["lots"]) if q[0] >= W and q[1] >= H and len(q[2])), next(q for q in _CLOTH["lots"] if len(q[2])))
    W, H = min(W, w), min(H, h)
    y, x = lots[r.randrange(len(lots))]
    return (x / n, y / n), ((x + W) / n, y / n), ((x + W) / n, (y + H) / n), (x / n, (y + H) / n)


def ruts(at, yaw, length=6.4, bend=0.0, seed=1, gauge=1.28):
    """Marks of heavy tracks: two pressed bands with the bars of the links and squeezed mud beside them. Same vertex colours as bank(),
    so the edge takes the colour of the ground and no strip lies on it."""
    bm = bmesh.new()
    col, uv = bm.loops.layers.color.new("Col"), bm.loops.layers.uv.new("UVMap")
    a = math.radians(yaw)
    c, s = math.cos(a), math.sin(a)
    prof = [(-0.62, 0.0, 0.0), (-0.50, 0.55, 0.35), (-0.40, 1.0, 1.0), (-0.31, 0.25, 0.9), (0.0, 0.22, 0.75), (0.31, 0.25, 0.9), (0.40, 1.0, 1.0), (0.50, 0.55, 0.35), (0.62, 0.0, 0.0)]
    nu = max(8, int(length / 0.14))
    for side in (-1, 1):
        g = []
        for i in range(nu + 1):
            x = (i / nu - 0.5) * length
            end = min(1.0, (length / 2 - abs(x)) / 0.9 + 0.12 * nz(x, side, 1.5, seed + 9))
            end = max(0.0, end)
            row = []
            for w, h, r in prof:
                n = nz(x * 1.0, w * 2 + side * 7, 1.3, seed)
                ww = w * (1 + (0.22 * nz(x, side * 3 + (w > 0), 1.1, seed + 4) if abs(w) > 0.35 else 0))
                z = 0.085 * h * (0.8 + 0.9 * n) * end + (0.020 if i % 2 and abs(w) < 0.35 else 0) * end
                z = z + 0.006 if h > 0 else -0.05
                z -= 0.09 * (1 - end) ** 2
                X, Y = x, side * gauge + ww + bend * max(0.0, -x / (length / 2) + 0.2) ** 2
                q = Vector((at[0] + X * c - Y * s, at[1] + X * s + Y * c, z + (at[2] if len(at) > 2 else 0)))
                row.append((bm.verts.new(q), r * end * (0.75 + 0.5 * n), 0.0 if h > 0.5 or abs(w) < 0.35 else 1.0))
            g.append(row)
        for i in range(nu):
            for j in range(len(prof) - 1):
                q = (g[i][j], g[i + 1][j], g[i + 1][j + 1], g[i][j + 1])
                f = bm.faces.new([v[0] for v in q])
                f.smooth = True
                for l, v in zip(f.loops, q):
                    l[col] = (min(1, max(0, v[1])), max(v[2], 0), 0, 1)
                    l[uv].uv = (l.vert.co.x * 0.5, l.vert.co.y * 0.5)
    bm.normal_update()
    if sum(f.normal.z for f in bm.faces) < 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    return bm
