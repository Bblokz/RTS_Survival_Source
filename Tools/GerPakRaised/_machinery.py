import json
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/WallPlatform/scenes"
os.makedirs(OUT, exist_ok=True)
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
ONLY = set(ARGS[0].split(",")) if ARGS and ARGS[0] else None

CONC, ATLAS, STEEL, EMBLEM = 0, 1, 2, 3
MAT_NAMES = ["MI_SovietConcrete", "M_ZoneIndustry_Atlas2", "M_Nuclear_Tower_Soviet", "MI_Emblem_DirectorOfShield"]
# region: (slot, rect (u0, v0, u1, v1) Blender lower-left origin or None = tileable, metres per UV or None = stretch)
REGIONS = {
    "conc": (CONC, None, 6.75),
    "pale": (ATLAS, (0.514, 0.534, 0.736, 0.966), 13.0),
    "pale_alt": (ATLAS, (0.022, 0.059, 0.241, 0.451), 13.0),
    "dark": (ATLAS, (0.504, 0.269, 0.738, 0.486), 13.0),
    "hazard": (ATLAS, (0.219, 0.538, 0.247, 0.967), 11.0),
    "orange": (ATLAS, (0.249, 0.538, 0.259, 0.967), 11.0),
    "redpanel": (ATLAS, (0.752, 0.174, 0.858, 0.418), 10.0),
    "camo": (STEEL, (0.03, 0.31, 0.97, 0.97), 12.0),
    "rust": (STEEL, (0.03, 0.195, 0.97, 0.265), 8.0),
    "white": (STEEL, (0.812, 0.80, 0.885, 0.875), 40.0),
    "red": (STEEL, (0.022, 0.86, 0.085, 0.955), 40.0),
    "emblem": (EMBLEM, (0.0, 0.0, 1.0, 1.0), None),
}

WALL_TOP = 740.5
YC = -590.0
SB = "/Game/SandBagPack/Mesh/"
BXP = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/"
GUN_53K = BXP + "Rus53KPit/Turrets/RTS_BP_EmbTurret_Rus53KPit"
GUN_DSHK = BXP + "RusDShKPit/Turrets/RTS_BP_EmbTurret_RusDShKPit"
GUN_MORTAR = BXP + "RusMortarPit/Turrets/RTS_BP_EmbTurret_Rus120MortarPit"
CRATE = "/Game/MillitaryBase/Meshes/SM_TankAmmoCrates_A"

BM = None
GROUPS = {}
_ISL = [0]
_SHARED = [None]
SCENE = {}
RNG = random.Random(7)


def P(p):
    return Vector((p[0] / 100.0, -p[1] / 100.0, p[2] / 100.0))


# ---------------------------------------------------------------- UV bookkeeping (air control tower machinery)
class island:
    def __enter__(self):
        self.outer = _SHARED[0]
        if self.outer is None:
            _ISL[0] += 1
            _SHARED[0] = _ISL[0]

    def __exit__(self, *exc):
        _SHARED[0] = self.outer


def _isl():
    if _SHARED[0] is not None:
        return _SHARED[0]
    _ISL[0] += 1
    return _ISL[0]


def commit(tmp, reg, cyl=None, face_reg=None):
    bmesh.ops.recalc_face_normals(tmp, faces=tmp.faces[:])
    isl = _isl()
    vmap = {v: BM.verts.new(v.co) for v in tmp.verts}
    if cyl:
        o, d, rad = Vector(cyl[0]), Vector(cyl[1]).normalized(), cyl[2]
        ref = Vector((0, 0, 1)) if abs(d.z) < 0.9 else Vector((1, 0, 0))
        e1 = ref.cross(d).normalized()
        e2 = d.cross(e1)
    for f in tmp.faces:
        try:
            nf = BM.faces.new([vmap[v] for v in f.verts])
        except ValueError:
            continue
        r = face_reg.get(f, reg) if face_reg else reg
        slot, rect, mpu = REGIONS[r]
        nf.material_index = slot
        n = f.normal
        if cyl and abs(n.dot(d)) < 0.7:
            c = f.calc_center_median() - o
            ca = math.atan2(c.dot(e2), c.dot(e1))
            proj = []
            for v in f.verts:
                p = v.co - o
                a = math.atan2(p.dot(e2), p.dot(e1))
                a = ca + ((a - ca + math.pi) % (2 * math.pi) - math.pi)
                proj.append((a * rad, p.dot(d)))
            key = 200 + int((ca + math.pi) / (2 * math.pi) * 4)
        else:
            ax = max(range(3), key=lambda i: abs(n[i]))
            a, b = [(1, 2), (0, 2), (0, 1)][ax]
            proj = [(v.co[a], v.co[b]) for v in f.verts]
            key = ax * 2 + (1 if n[ax] > 0 else 0)
        GROUPS.setdefault((isl, key, r), []).append((nf, proj))
    tmp.free()


def _rand(a, b):
    x = (a * 73856093) ^ (b * 19349663) ^ 0x5F3759DF
    x = (x * 1103515245 + 12345) & 0x7FFFFFFF
    return (x % 9973) / 9973.0


def assign_uvs():
    uv = BM.loops.layers.uv.new("UVMap")
    for (isl, key, r), items in GROUPS.items():
        slot, rect, mpu = REGIONS[r]
        if rect is None:
            ou, ov = _rand(isl, key) * 3.0, _rand(isl + 5, key) * 3.0
            for f, proj in items:
                for lp, p in zip(f.loops, proj):
                    lp[uv].uv = (ou + p[0] / mpu, ov + p[1] / mpu)
            continue
        xs = [p[0] for _, proj in items for p in proj]
        ys = [p[1] for _, proj in items for p in proj]
        x0, y0 = min(xs), min(ys)
        rw, rh = rect[2] - rect[0], rect[3] - rect[1]
        if mpu is None:  # stretch over the whole rect
            w, h = max(max(xs) - x0, 1e-6), max(max(ys) - y0, 1e-6)
            for f, proj in items:
                for lp, p in zip(f.loops, proj):
                    lp[uv].uv = (rect[0] + (p[0] - x0) / w * rw, rect[1] + (p[1] - y0) / h * rh)
            continue
        w, h = max((max(xs) - x0) / mpu, 1e-6), max((max(ys) - y0) / mpu, 1e-6)
        k0 = min(1.0, rw / w, rh / h)
        k1 = min(1.0, rw / h, rh / w)
        rot = k1 > k0 * 1.001
        k = k1 if rot else k0
        if rot:
            w, h = h, w
        ou = rect[0] + (rw - w * k) * _rand(isl, key)
        ov = rect[1] + (rh - h * k) * _rand(isl + 17, key + 5)
        for f, proj in items:
            for lp, p in zip(f.loops, proj):
                a, b = (p[0] - x0) / mpu * k, (p[1] - y0) / mpu * k
                lp[uv].uv = (ou + b, ov + a) if rot else (ou + a, ov + b)


# ---------------------------------------------------------------- primitives (Unreal cm in, Blender m out)
def frame(p0, p1):
    p0, p1 = P(p0), P(p1)
    d = p1 - p0
    z = d.normalized()
    ref = Vector((0, 0, 1)) if abs(z.z) < 0.95 else Vector((1, 0, 0))
    x = ref.cross(z).normalized()
    y = z.cross(x)
    m = Matrix((x, y, z)).transposed().to_4x4()
    m.translation = (p0 + p1) / 2
    return m, d.length


def box(lo, hi, reg):
    a, b = P(lo), P(hi)
    lo_, hi_ = Vector(map(min, a, b)), Vector(map(max, a, b))
    tmp = bmesh.new()
    bmesh.ops.create_cube(tmp, size=1.0, matrix=Matrix.Translation((lo_ + hi_) / 2) @ Matrix.Diagonal((*(hi_ - lo_), 1)))
    commit(tmp, reg)


def beam(p0, p1, w, reg, h=None):
    m, ln = frame(p0, p1)
    tmp = bmesh.new()
    bmesh.ops.create_cube(tmp, size=1.0, matrix=m @ Matrix.Diagonal((w / 100.0, (h or w) / 100.0, ln, 1)))
    commit(tmp, reg)


def cyl(p0, p1, r, reg, segs=10, r2=None):
    m, ln = frame(p0, p1)
    tmp = bmesh.new()
    bmesh.ops.create_cone(tmp, cap_ends=True, cap_tris=False, segments=segs, radius1=r / 100.0,
                          radius2=(r if r2 is None else r2) / 100.0, depth=ln, matrix=m)
    commit(tmp, reg)


def ngon(c, r, n, rot=None):
    rot = math.pi / n if rot is None else rot
    return [(c[0] + r * math.cos(rot + 2 * math.pi * i / n), c[1] + r * math.sin(rot + 2 * math.pi * i / n)) for i in range(n)]


def poly(pts, z0, z1, reg, pts_top=None, top=None, side=None):
    """Prism from a footprint (Unreal x, y) between z0 and z1; pts_top = a different top outline (battered walls)."""
    pts_top = pts_top or pts
    tmp = bmesh.new()
    lo = [tmp.verts.new(P((x, y, z0))) for x, y in pts]
    hi = [tmp.verts.new(P((x, y, z1))) for x, y in pts_top]
    n = len(pts)
    tmp.faces.new(lo[::-1])
    ft = tmp.faces.new(hi)
    sides = []
    for i in range(n):
        sides.append(tmp.faces.new((lo[i], lo[(i + 1) % n], hi[(i + 1) % n], hi[i])))
    fr = {}
    if top:
        fr[ft] = top
    if side:
        for f in sides:
            fr[f] = side
    commit(tmp, reg, face_reg=fr or None)


def prism(c, r0, r1, z0, z1, n, reg, top=None, rot=None):
    tmp = bmesh.new()
    lo = [tmp.verts.new(P((x, y, z0))) for x, y in ngon(c, r0, n, rot)]
    hi = [tmp.verts.new(P((x, y, z1))) for x, y in ngon(c, r1, n, rot)]
    tmp.faces.new(lo[::-1])
    ft = tmp.faces.new(hi)
    for i in range(n):
        tmp.faces.new((lo[i], lo[(i + 1) % n], hi[(i + 1) % n], hi[i]))
    commit(tmp, reg, cyl=(P((c[0], c[1], z0)), Vector((0, 0, 1)), max(r0, r1) / 100.0),
           face_reg={ft: top} if top else None)


def ring_wall(c, r_in, r_out, n, z0, z1, reg, gap=None, top=None):
    """Hollow ring parapet as n plates; gap = (centre deg, half width deg) left open."""
    with island():
        for i in range(n):
            a0, a1 = 360.0 * i / n, 360.0 * (i + 1) / n
            mid = (a0 + a1) / 2
            if gap and abs((mid - gap[0] + 180) % 360 - 180) < gap[1]:
                continue
            q = []
            for rr, aa in ((r_in, a0), (r_in, a1), (r_out, a1), (r_out, a0)):
                t = math.radians(aa)
                q.append((c[0] + rr * math.cos(t), c[1] + rr * math.sin(t)))
            poly(q, z0, z1, reg, top=top)


def chamfer_rect(x0, x1, y0, y1, c):
    return [(x0 + c, y0), (x1 - c, y0), (x1, y0 + c), (x1, y1 - c), (x1 - c, y1), (x0 + c, y1), (x0, y1 - c), (x0, y0 + c)]


def slab(x0, x1, y0, y1, z0, z1, chamfer=30, edge="hazard"):
    poly(chamfer_rect(x0, x1, y0, y1, chamfer), z0, z1, "conc")


def slab_open(x0, x1, y0, y1, z0, z1, hole):
    """Deck slab with a rectangular opening hole = (hx0, hx1, hy0, hy1) for a ladder (built from plain blocks)."""
    hx0, hx1, hy0, hy1 = hole
    with island():
        for a, b, c, d in ((x0, x1, y0, hy0), (x0, x1, hy1, y1), (x0, hx0, hy0, hy1), (hx1, x1, hy0, hy1)):
            if b - a > 1 and d - c > 1:
                box((a, c, z0), (b, d, z1), "conc")


def ship_ladder(x_top, x_foot, y, z_top, width=80):
    """Steep steel ship ladder (about 60 degrees) with heavy stringers, treads, hand rails and a braced mid trestle."""
    with island():
        yl, yr = y - width / 2, y + width / 2
        for yy in (yl, yr):
            beam((x_foot, yy, 0), (x_top, yy, z_top), 12, "dark", 16)
            beam((x_foot, yy, 100), (x_top, yy, z_top + 100), 5, "dark")
            for t in (0.0, 0.33, 0.66):
                xx = x_foot + (x_top - x_foot) * t
                zz = z_top * t
                beam((xx, yy, zz), (xx, yy, zz + 100), 5, "dark")
        z = 25.0
        while z < z_top:
            t = z / z_top
            xx = x_foot + (x_top - x_foot) * t
            box((xx - 12, yl, z - 3), (xx + 12, yr, z + 3), "dark")
            z += 25.0
        # trestle at half height, braced
        xm = (x_foot + x_top) / 2
        zm = z_top / 2
        for yy in (yl - 10, yr + 10):
            beam((xm, yy, 0), (xm, yy, zm), 12, "rust", 14)
            beam((xm - 120, yy, 0), (xm, yy, zm * 0.8), 7, "dark")
        beam((xm, yl - 10, zm), (xm, yr + 10, zm), 10, "red", 14)
        beam((xm, yl - 10, 40), (xm, yr + 10, zm - 20), 6, "dark")
        beam((xm, yr + 10, 40), (xm, yl - 10, zm - 20), 6, "dark")
    poly(chamfer_rect(x_foot - 70, x_foot + 60, y - 80, y + 80, 15), -10, 30, "conc")
    poly(chamfer_rect(xm - 40, xm + 40, y - 80, y + 80, 10), -10, 25, "conc")


def rail(points, z, h=105, reg="dark", post_every=200):
    """Hand rail along a polyline (Unreal cm)."""
    with island():
        for i in range(len(points) - 1):
            a, b = points[i], points[i + 1]
            for zz in (h * 0.5, h):
                beam((a[0], a[1], z + zz), (b[0], b[1], z + zz), 5, reg)
            ln = math.dist(a, b)
            k = max(1, int(ln // post_every))
            for j in range(k + 1):
                t = j / k
                x, y = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
                beam((x, y, z), (x, y, z + h), 6, reg)


def corbel(x_face, y, z_low, z_top, reach, width=60, reg="conc"):
    """Triangular concrete bracket on a wall face: x_face = face plane, reach = signed overhang."""
    xs = [x_face, x_face + reach, x_face]
    zs = [z_top, z_top, z_low]
    tmp = bmesh.new()
    vs = []
    for dy in (-width / 2, width / 2):
        vs.append([tmp.verts.new(P((xs[i], y + dy, zs[i]))) for i in range(3)])
    tmp.faces.new(vs[0])
    tmp.faces.new(vs[1][::-1])
    for i in range(3):
        j = (i + 1) % 3
        tmp.faces.new((vs[0][i], vs[1][i], vs[1][j], vs[0][j]))
    commit(tmp, reg)


def ladder(x, y, z0, z1, face_x, side=-1, cage=True, foot=True, brace_every=150, width=60):
    """Reinforced steel ladder: heavy rails and rungs, safety cage, stand-off brackets back to face_x, concrete foot.
    side = -1 when the climber stands on the -X side of the ladder."""
    with island():
        yl, yr = y - width / 2, y + width / 2
        for yy in (yl, yr):
            beam((x, yy, z0), (x, yy, z1 + 110), 9, "dark", 7)
        z = z0 + 30
        while z < z1:
            beam((x, yl, z), (x, yr, z), 4, "dark")
            z += 30
        # grab hoop over the top
        for yy in (yl, yr):
            beam((x, yy, z1 + 110), (x + side * 45, yy, z1 + 110), 7, "dark")
        beam((x + side * 45, yl, z1 + 110), (x + side * 45, yr, z1 + 110), 7, "dark")
    if cage:
        with island():
            z = z0 + 240
            while z < z1 + 60:
                cx = x + side * 40
                pts = [(x, yl - 8), (cx - side * 10, yl - 30), (x + side * 75, y - 20), (x + side * 75, y + 20),
                       (cx - side * 10, yr + 30), (x, yr + 8)]
                for i in range(len(pts) - 1):
                    a, b = pts[i], pts[i + 1]
                    beam((a[0], a[1], z), (b[0], b[1], z), 5, "red", 9)
                z += 110
            for yy, xx in ((yl - 30, x + side * 30), (y, x + side * 75), (yr + 30, x + side * 30)):
                beam((xx, yy, z0 + 240), (xx, yy, z1 + 60), 4, "dark")
    # stand-off brackets and X bracing back to the face (the reinforcement)
    with island():
        z = z0 + brace_every * 0.6
        prev = None
        while z < z1:
            for yy in (yl, yr):
                beam((x, yy, z), (face_x, yy, z), 10, "rust", 12)
            if prev is not None:
                beam((x, yl, prev), (face_x, yr, z), 6, "dark")
                beam((x, yr, prev), (face_x, yl, z), 6, "dark")
            prev = z
            z += brace_every
    if foot:
        lo_x, hi_x = sorted((x + side * 110, face_x))
        poly(chamfer_rect(lo_x - 20, hi_x + 10, y - 90, y + 90, 15), z0 - 10, z0 + 35, "conc")
        box((x - 6, yl - 14, z0 + 35), (x + 6, yl + 14, z0 + 55), "dark")
        box((x - 6, yr - 14, z0 + 35), (x + 6, yr + 14, z0 + 55), "dark")


def hazard_strip(p0, p1, z0, z1, depth=4):
    """Thin hazard plate on a face between two plan points."""
    a, b = Vector((p0[0], p0[1])), Vector((p1[0], p1[1]))
    t = (b - a).normalized()
    n = Vector((t.y, -t.x)) * depth
    poly([tuple(a), tuple(b), tuple(b + n), tuple(a + n)], z0, z1, "hazard")


def emblem(x, y, z, w, h, facing=1):
    """Soviet emblem plate on a +X (facing=1) or -X face."""
    poly([(x, y - w / 2), (x + facing * 5, y - w / 2), (x + facing * 5, y + w / 2), (x, y + w / 2)], z, z + h, "emblem")


