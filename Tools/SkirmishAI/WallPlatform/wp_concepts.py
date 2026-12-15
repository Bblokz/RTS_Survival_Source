"""Soviet wall weapon platform concepts (skirmish AI walls), round v01: five designs that sit on one
Rus_Building_Wall_Soviet straight (SM_RustedRefinery_WalkableWall: x 0..260 thick, y -1181..39 long, top 740.5 cm,
+X = outside) and carry the 53-K 45 mm AT gun, the 120 mm mortar and a set of DShKs, with a reinforced ladder down.

Run headless:  D:/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup -P wp_concepts.py -- [A,B,...]
Writes Saved/SkirmishAI/WallPlatform/scenes/<id>.fbx (concrete + steel, material slots named after the Unreal
materials) and <id>.json (wall pieces, Soviet sandbags, gun Blueprints, cameras) for wp_render.py.

Only materials the Soviet buildings already use (slot names = Unreal assets, no new shaders):
  MI_SovietConcrete        camo concrete, tileable, 6.75 m per UV (admin bunker, air control tower, Cold Mortar)
  M_ZoneIndustry_Atlas2    admin bunker atlas: pale panels, dark steel, hazard strip, orange, red panel
  M_Nuclear_Tower_Soviet   Forge / wall atlas: camo steel, rust strip, red and white patches
  MI_Emblem_DirectorOfShield  the Soviet emblem plate (Cold Mortar)
  MI_Rus_SandBag_01        Soviet sandbags (SandBagPack meshes, placed in Unreal)
Design code is in Unreal centimetres (X out, Y along the wall, Z up); P() converts to Blender metres (Y mirrored).
"""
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


# Design-space point that becomes the mesh origin (wp_bxp_mesh.py: the wall straight's footprint centre).
ORIGIN = [0.0, 0.0, 0.0]
# Collision hulls (wp_bxp_mesh.py sets a list): one convex hull per solid primitive, merged inside hull_group().
HULLS = None
_HULL = {"group": None, "off": 0}
HULL_REGIONS = ("conc", "pale", "pale_alt")


def P(p):
    return Vector(((p[0] - ORIGIN[0]) / 100.0, -(p[1] - ORIGIN[1]) / 100.0, (p[2] - ORIGIN[2]) / 100.0))


class hull_group:
    """Primitives committed inside become one convex hull (ring parapet quarters, stepped blocks)."""
    def __enter__(self):
        self.outer = _HULL["group"]
        if self.outer is None:
            _HULL["group"] = []

    def __exit__(self, *exc):
        if self.outer is None:
            pts = _HULL["group"]
            _HULL["group"] = None
            if HULLS is not None and pts:
                HULLS.append(pts)


class no_hull:
    def __enter__(self):
        _HULL["off"] += 1

    def __exit__(self, *exc):
        _HULL["off"] -= 1


def _record_hull(tmp, reg):
    if HULLS is None or _HULL["off"] or reg not in HULL_REGIONS:
        return
    pts = [v.co.copy() for v in tmp.verts]
    if _HULL["group"] is not None:
        _HULL["group"].extend(pts)
        return
    lo = Vector(map(min, *pts)) if len(pts) > 1 else pts[0]
    hi = Vector(map(max, *pts)) if len(pts) > 1 else pts[0]
    if (hi - lo).length >= 0.6:
        HULLS.append(pts)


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
    _record_hull(tmp, reg)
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
    """Hollow ring parapet as n plates; gap = (centre deg, half width deg) left open. One hull per quarter."""
    with island():
        for quarter in range(4):
            with hull_group():
                for i in range(n):
                    a0, a1 = 360.0 * i / n, 360.0 * (i + 1) / n
                    mid = (a0 + a1) / 2
                    if int(mid // 90) != quarter:
                        continue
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


# ---------------------------------------------------------------- Unreal-side items
def bag_wall(a, b, z, mesh="SM_SandBag_Wall_02", length=284.0):
    """Row of SandBagPack wall pieces along a->b (Unreal cm)."""
    d = math.dist(a, b)
    yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    n = max(1, round(d / length))
    sx = d / (n * length)
    for i in range(n):
        t = (i + 0.5) / n
        SCENE["bags"].append({"mesh": SB + mesh, "loc": [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, z],
                              "rot": [0, yaw, 0], "scale": [sx, 1, 1]})


def bag_ring(c, z, r, courses=4, gap=None):
    """Ring of single Soviet sandbags (SandBagPack Single_01..03), gap = (deg, half deg) open."""
    for k in range(courses):
        rr = r - k * 3
        step = math.degrees(66.0 / rr)
        ang = (k % 2) * step * 0.5
        while ang < 360.0 - step * 0.4:
            if not (gap and abs((ang - gap[0] + 180) % 360 - 180) < gap[1]):
                t = math.radians(ang)
                mesh = SB + "SM_SandBag_Single_0%d" % RNG.choice((1, 2, 3))
                SCENE["bags"].append({"mesh": mesh, "loc": [c[0] + rr * math.cos(t), c[1] + rr * math.sin(t), z + k * 16],
                                      "rot": [0, ang + 90 + RNG.uniform(-6, 6), 0]})
            ang += step * RNG.uniform(0.96, 1.04)


def bag_line(a, b, z, courses=3):
    """Straight wall of single bags (two faces, stretcher bond)."""
    d = math.dist(a, b)
    yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    t = ((b[0] - a[0]) / d, (b[1] - a[1]) / d)
    nrm = (-t[1], t[0])
    for k in range(courses):
        for row in (-1, 1):
            s = 33 * ((k + (row > 0)) % 2)
            while s < d:
                SCENE["bags"].append({"mesh": SB + "SM_SandBag_Single_0%d" % RNG.choice((1, 2, 3)),
                                      "loc": [a[0] + t[0] * s + nrm[0] * row * 26, a[1] + t[1] * s + nrm[1] * row * 26,
                                              z + k * 16], "rot": [0, yaw + RNG.uniform(-5, 5), 0]})
                s += 68 * RNG.uniform(0.98, 1.03)


def gun(kind, loc, yaw=0.0):
    SCENE["bps"].append({"bp": {"53k": GUN_53K, "dshk": GUN_DSHK, "mortar": GUN_MORTAR}[kind], "loc": list(loc),
                         "rot": [0, yaw, 0]})


def crate(loc, yaw=0.0):
    SCENE["statics"].append({"mesh": CRATE, "loc": list(loc), "rot": [0, yaw, 0]})


def cameras(ladder_xy, deck_z):
    lx, ly = ladder_xy
    SCENE["cameras"] = [
        {"name": "rts", "cam": [-1350, YC - 950, 2500], "target": [120, YC, 700]},
        {"name": "front", "cam": [2500, YC + 1500, 1500], "target": [200, YC, 800]},
        {"name": "ladder", "cam": [lx - 1300, ly - 1100, 700], "target": [lx + 50, ly, 420], "yaw": 180},
        {"name": "deck", "cam": [-750, YC + 700, deck_z + 1300], "target": [180, YC, deck_z]},
    ]


# ---------------------------------------------------------------- designs
def design_A():
    """Bastion: one wide camo slab over the wall on six corbels, concrete front parapet with the 53-K embrasure,
    DShK pair on corner pedestals, mortar ring at the back, caged ladder braced back to the slab edge."""
    z0, z1 = 735.0, 785.0
    slab_open(-380, 600, -1120, -60, z0, z1, (-130, 0, -400, -260))
    for y in (-1040, -590, -140):
        corbel(260, y, 380, z0, 340)
        corbel(0, y, 420, z0, -380)
    # front parapet with the gun embrasure
    poly([(540, -1120), (600, -1120), (600, -760), (540, -760)], z1, 915, "conc", pts_top=[(560, -1120), (600, -1120), (600, -760), (560, -760)])
    poly([(540, -420), (600, -420), (600, -60), (540, -60)], z1, 915, "conc", pts_top=[(560, -420), (600, -420), (600, -60), (560, -60)])
    poly([(540, -760), (600, -760), (600, -420), (540, -420)], z1, 835, "conc")
    hazard_strip((604, -1120), (604, -60), 760, 785)
    emblem(600, -940, 800, 150, 105)
    emblem(600, -240, 800, 150, 105)
    # DShK pedestals
    for y in (-980, -200):
        prism((430, y), 115, 105, z1, z1 + 55, 8, "conc")
        bag_ring((430, y), z1 + 55, 135, courses=4, gap=(180, 35))
        gun("dshk", (430, y, z1 + 55), -25 if y < YC else 25)
    gun("53k", (330, YC, z1), 0)
    # mortar ring at the back, ammo
    bag_ring((-170, -900), z1, 235, courses=5, gap=(0, 25))
    gun("mortar", (-170, -900, z1), 0)
    bag_line((-360, -1100), (520, -1100), z1, 3)
    bag_line((-360, -80), (300, -80), z1, 3)
    crate((-250, -380, z1), 15)
    crate((-300, -250, z1), -10)
    # back rail, hatch rail round the ladder opening
    rail([(-380, -1120), (-380, -60)], z1)
    rail([(-130, -400), (-130, -260)], z1, h=95)
    rail([(-130, -400), (0, -400)], z1, h=95)
    ladder(-45, -330, 0, z1, 0, side=-1, brace_every=150)
    cameras((-45, -330), z1)


def design_B():
    """Stupeni: a stepped camo block. Raised 53-K bastion at the front, an AA tower with two DShKs at one end,
    mortar on the lower deck, the ladder in a concrete shaft on the inner face."""
    z0, z1 = 735.0, 785.0
    sy = -170.0
    slab_open(-320, 520, -1160, -20, z0, z1, (-300, 0, sy - 70, sy + 70))
    for y in (-1080, -590, -100):
        corbel(260, y, 420, z0, 260)
        corbel(0, y, 450, z0, -320)
    # raised gun block, battered
    hi = 985.0
    poly(chamfer_rect(140, 560, -900, -280, 40), z1, hi, "conc",
         pts_top=chamfer_rect(170, 520, -870, -310, 40))
    hazard_strip((524, -870), (524, -310), hi - 30, hi - 6)
    emblem(560, -680, 820, 180, 125)
    for i in range(4):  # steps up from the lower deck
        box((140 - 40 * (i + 1), -400, z1), (140 - 40 * i, -310, z1 + 50 * (4 - i)), "conc")
    bag_wall((480, -840), (480, -340), hi, "SM_SandBag_Wall_03", 168.0)
    gun("53k", (330, YC, hi), 0)
    # AA tower at the -Y end
    ty = -1020.0
    poly(chamfer_rect(-80, 160, ty - 120, ty + 120, 25), z1, 1185, "conc",
         pts_top=chamfer_rect(-60, 140, ty - 100, ty + 100, 25))
    poly(chamfer_rect(-130, 210, ty - 170, ty + 170, 30), 1185, 1225, "conc")
    box((-130, ty - 172, 1150), (210, ty - 166, 1185), "red")
    box((-130, ty + 166, 1150), (210, ty + 172, 1185), "red")
    bag_ring((40, ty), 1225, 165, courses=3, gap=(180, 30))
    gun("dshk", (90, ty - 60, 1225), -20)
    gun("dshk", (90, ty + 70, 1225), 20)
    ladder(-150, ty, z1, 1225, -60, side=-1, cage=False, foot=False, brace_every=110)
    # third DShK at the +Y end on the lower deck
    bag_ring((380, -120), z1, 130, courses=4, gap=(180, 35))
    gun("dshk", (380, -120, z1), 25)
    # mortar on the lower deck
    bag_ring((-150, -560), z1, 230, courses=5, gap=(0, 25))
    gun("mortar", (-150, -560, z1), 0)
    crate((-240, -230, z1), 10)
    # ladder shaft on the inner face: two concrete cheeks from the wall face, rust bands across the open side
    poly([(-300, sy - 95), (0, sy - 95), (0, sy - 70), (-300, sy - 70)], 0, z1 + 120, "conc")
    poly([(-300, sy + 70), (0, sy + 70), (0, sy + 95), (-300, sy + 95)], 0, z1 + 120, "conc")
    poly([(-300, sy - 95), (-275, sy - 95), (-275, sy + 95), (-300, sy + 95)], 230, z1 + 120, "conc")
    ladder(-45, sy, 0, z1, 0, side=-1, cage=False, brace_every=120)
    for z in (60, 140):
        box((-312, sy - 95, z), (-300, sy + 95, z + 14), "rust")
    hazard_strip((-300, sy - 95), (-300, sy + 95), 205, 230, depth=-6)
    poly(chamfer_rect(-380, -300, sy - 90, sy + 90, 10), -10, 20, "conc")
    rail([(-320, -1160), (-320, -260)], z1)
    cameras((-45, sy), z1)


def design_C():
    """Kazemat: a camo casemate straddles the wall; the 53-K fires through a low embrasure under the roof, DShKs in
    sandbag rings on the roof, mortar in the open rear yard; the ladder runs in a concrete chute."""
    z0, z1 = 735.0, 785.0
    slab(-400, 620, -1130, -50, z0, z1)
    for y in (-1060, -590, -120):
        corbel(260, y, 400, z0, 360)
        corbel(0, y, 420, z0, -400)
    rz0, rz1 = 1045.0, 1105.0
    # front wall (battered) around the embrasure
    def front(y0, y1, zz0, zz1):
        poly([(470, y0), (620, y0), (620, y1), (470, y1)], zz0, zz1, "conc",
             pts_top=[(490, y0), (590, y0), (590, y1), (490, y1)] if zz1 == rz0 else None)
    front(-1130, -770, z1, rz0)
    front(-410, -50, z1, rz0)
    poly([(470, -770), (620, -770), (620, -410), (470, -410)], z1, 845, "conc")
    poly([(480, -770), (600, -770), (600, -410), (480, -410)], 975, rz0, "conc")
    for y0 in (-1130, -110):  # side walls
        poly([(120, y0), (600, y0), (600, y0 + 60), (120, y0 + 60)], z1, rz0, "conc")
    slab(100, 640, -1150, -30, rz0, rz1, chamfer=20)
    hazard_strip((644, -1150), (644, -30), rz0 + 5, rz0 + 30)
    emblem(612, -940, 860, 170, 115)
    emblem(612, -240, 860, 170, 115)
    gun("53k", (330, YC, z1), 0)
    # roof DShKs and curb
    for y in (-900, -280):
        bag_ring((420, y), rz1, 150, courses=4, gap=(180, 30))
        gun("dshk", (420, y, rz1), -20 if y < YC else 20)
    poly([(100, -1150), (130, -1150), (130, -30), (100, -30)], rz1, rz1 + 45, "conc")
    ladder(80, YC, z1, rz1, 100, side=-1, cage=False, foot=False, brace_every=100)
    # yard: mortar + third DShK
    bag_ring((-200, -880), z1, 235, courses=5, gap=(0, 25))
    gun("mortar", (-200, -880, z1), 0)
    bag_ring((-230, -250), z1, 130, courses=4, gap=(0, 35))
    gun("dshk", (-230, -250, z1), 160)
    crate((-60, -470, z1), 0)
    rail([(-400, -1130), (-400, -650)], z1)
    rail([(-400, -530), (-400, -50)], z1)
    # steep braced ship ladder from the yard edge down into the base
    cy = -590.0
    ship_ladder(-400, -860, cy, z1)
    cameras((-620, cy), z1)
    SCENE["cameras"][2]["cam"] = [-2100, cy - 1500, 800]


def design_D():
    """Tri-Bashnya: three round camo drums on mushroom corbels across the wall top: DShK pair left, 53-K centre,
    mortar right; concrete walk slabs between them; switchback ladder with a braced mid landing."""
    zt = 735.0
    drums = [((130, -1000), 175, "dshk"), ((130, YC), 245, "53k"), ((130, -180), 175, "mortar")]
    for (c, r, kind) in drums:
        prism(c, 115, r, 520, zt, 12, "conc")                     # mushroom corbel
        prism(c, r, r, zt, zt + 55, 16, "conc")                    # floor
        ring_band(c, r - 2, 16, zt + 40, zt + 55)
        ring_wall(c, r - 35, r, 16, zt + 55, zt + 150, "conc", gap=(180, 25))
        bag_ring(c, zt + 150, r - 15, courses=2, gap=(180, 30))
    for y0, y1 in ((-835, -825), (-345, -355)):
        pass
    slab(60, 200, -850, -820, zt, zt + 50, chamfer=5)
    slab(60, 200, -360, -330, zt, zt + 50, chamfer=5)
    rail([(60, -830), (60, -350)], zt + 55, h=95)
    gun("dshk", (170, -1050, zt + 55), -15)
    gun("dshk", (170, -945, zt + 55), 15)
    gun("53k", (150, YC, zt + 55), 0)
    gun("mortar", (130, -180, zt + 55), 0)
    emblem(130 + 248, YC - 70, zt + 60, 140, 85)
    crate((-30, -700, zt + 55), 90)
    # switchback ladder to the centre drum's back gap: landing at 410, braced to the wall face
    box((-290, -770, 395), (0, -530, 410), "dark")
    rail([(-290, -770), (-290, -530)], 410, h=95)
    rail([(-290, -770), (0, -770)], 410, h=95)
    for yy in (-760, -540):
        beam((-280, yy, 395), (0, yy, 230), 10, "rust", 12)
        beam((-280, yy, 395), (0, yy, 395), 12, "rust", 14)
    poly(chamfer_rect(-300, -260, -770, -530, 8), 0, 395, "conc")
    ladder(-230, -700, 0, 410, -290 + 300, side=-1, cage=True, brace_every=140, foot=True)
    ladder(-150, -590, 410, zt + 55, -115, side=-1, cage=True, foot=False, brace_every=120)
    lx = -230.0
    cameras((lx, -650), zt + 55)


def ring_band(c, r, n, z0, z1, depth=5):
    pts_in = ngon(c, r - 1, n)
    pts_out = ngon(c, r + depth, n)
    with island():
        for i in range(n):
            j = (i + 1) % n
            poly([pts_in[i], pts_in[j], pts_out[j], pts_out[i]], z0, z1, "hazard")


def design_E():
    """Mostik: a bridge deck carried by the wall and two heavy piers inside the base. The 53-K at the wall edge,
    three DShKs in a row on a raised rear nest that fires over it, mortar on the deck, ladder inside a hollow pier."""
    z0, z1 = 735.0, 800.0
    hy = -240.0
    slab_open(-760, 420, -1110, -70, z0, z1, (-690, -500, hy - 90, hy + 90))
    for y in (-1040, -590, -140):
        corbel(260, y, 520, z0, 160)
    # solid pier (-Y) and hollow ladder pier (+Y)
    poly(chamfer_rect(-720, -470, -1060, -840, 25), 0, z0, "conc", pts_top=chamfer_rect(-700, -490, -1040, -860, 25))
    hy = -240.0
    poly([(-720, hy - 120), (-470, hy - 120), (-470, hy - 90), (-720, hy - 90)], 0, z0, "conc")
    poly([(-720, hy + 90), (-470, hy + 90), (-470, hy + 120), (-720, hy + 120)], 0, z0, "conc")
    poly([(-500, hy - 90), (-470, hy - 90), (-470, hy + 90), (-500, hy + 90)], 0, z0, "conc")
    poly([(-720, hy - 90), (-690, hy - 90), (-690, hy + 90), (-720, hy + 90)], 230, z0, "conc")  # lintel face, door below
    ladder(-560, hy, 0, z1, -500, side=-1, cage=False, foot=False, brace_every=120)
    rail([(-690, hy - 90), (-500, hy - 90), (-500, hy + 90), (-690, hy + 90)], z1, h=95)
    for z in (0, 360):
        hazard_strip((-724, -1060), (-724, -840), z + 200, z + 225)
    # cross beam under the deck between piers and wall
    for y in (-950, -240):
        beam((-470, y, 690), (0, y, 690), 60, "conc", 80)
    # front sandbag parapet with the 53-K gap
    bag_wall((400, -1100), (400, -770), z1, "SM_SandBag_Wall_01", 356.0)
    bag_wall((400, -410), (400, -80), z1, "SM_SandBag_Wall_01", 356.0)
    bag_wall((400, -770), (400, -410), z1, "SM_SandBag_Wall_03", 168.0)
    gun("53k", (230, YC, z1), 0)
    emblem(420, -940, 610, 150, 105)
    emblem(420, -240, 610, 150, 105)
    hazard_strip((424, -1110), (424, -70), 760, 790)
    # raised DShK nest at the back of the deck
    nz = 960.0
    poly(chamfer_rect(-760, -520, -880, -300, 30), z1, nz, "conc", pts_top=chamfer_rect(-740, -540, -860, -320, 30))
    box((-742, -862, nz - 30), (-738, -318, nz - 6), "red")
    for i, y in enumerate((-780, -590, -400)):
        gun("dshk", (-600, y, nz), (-15, 0, 15)[i])
    bag_line((-520, -870), (-520, -310), nz, 2)
    for i in range(4):
        box((-520 + 40 * i, -980, z1), (-480 + 40 * i, -900, z1 + 40 * (4 - i)), "conc")
    # mortar ring
    bag_ring((-150, -900), z1, 230, courses=5, gap=(0, 25))
    gun("mortar", (-150, -900, z1), 0)
    crate((-250, -380, z1), 20)
    rail([(-760, -1110), (-760, -900)], z1)
    rail([(-760, -300), (-760, -70)], z1)
    cameras((-560, hy), z1)
    SCENE["cameras"][2]["cam"] = [-2300, -1500, 650]


DESIGNS = {"A": ("Bastion", design_A), "B": ("Stupeni", design_B), "C": ("Kazemat", design_C),
           "D": ("Tri-Bashnya", design_D), "E": ("Mostik", design_E)}


# ---------------------------------------------------------------- build + export
def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene.unit_settings
    s.system, s.scale_length, s.length_unit = "METRIC", 1.0, "METERS"


def export(did):
    global BM
    me = bpy.data.meshes.new("SM_WP_" + did)
    assign_uvs()
    bmesh.ops.triangulate(BM, faces=BM.faces[:], quad_method="BEAUTY", ngon_method="EAR_CLIP")
    BM.to_mesh(me)
    BM.free()
    ob = bpy.data.objects.new("SM_WP_" + did, me)
    bpy.context.scene.collection.objects.link(ob)
    for name in MAT_NAMES:
        m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        ob.data.materials.append(m)
    me.polygons.foreach_set("use_smooth", [False] * len(me.polygons))
    used = {p.material_index for p in me.polygons}
    for o in bpy.context.scene.objects:
        o.select_set(o == ob)
    bpy.context.view_layer.objects.active = ob
    path = os.path.join(OUT, did + ".fbx")
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"MESH"}, global_scale=1.0,
                             apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", axis_forward="X",
                             axis_up="Z", mesh_smooth_type="FACE", use_tspace=False, bake_anim=False)
    print("WP_CONCEPT %s %s faces=%d slots_used=%s" % (did, path, len(me.polygons), sorted(used)))


def main():
    global BM
    for did, (title, fn) in DESIGNS.items():
        if ONLY and did not in ONLY:
            continue
        reset()
        BM = bmesh.new()
        GROUPS.clear()
        _ISL[0] = 0
        RNG.seed(sum(map(ord, did)))
        SCENE.clear()
        SCENE.update({"id": did, "title": title, "doc": fn.__doc__.strip(), "bags": [], "bps": [], "statics": [],
                      "walls": [{"loc": [0, 1181, 0]}, {"loc": [0, 0, 0]}, {"loc": [0, -1181, 0]},
                                {"loc": [0, -2362, 0]}]})
        fn()
        export(did)
        json.dump(SCENE, open(os.path.join(OUT, did + ".json"), "w"), indent=1)
        print("WP_CONCEPT %s bags=%d guns=%d" % (did, len(SCENE["bags"]), len(SCENE["bps"])))


if __name__ == "__main__":
    main()
