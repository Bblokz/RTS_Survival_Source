"""Raised German Pak 40 pit concepts, round v01: six ways to lift the Pak 40 pit (SM_GerPit_Pak + the Pak 40 crew
Blueprint) about 2.4 to 3.2 m so the gun fires over field trenches and Panzerschreck positions in front of it.

Run headless:  D:/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup -P pr_concepts.py -- [A,B,...]
Writes Saved/GerPakRaised/scenes/<id>.fbx (the new raised structure; material slots named after Unreal materials)
and <id>.json (the real pit mesh, the gun Blueprint, German sandbag walls, a trench line with Panzerschreck
positions in front, cameras) for pr_render.py.

Only materials the game already has (slot names = Unreal assets, no new shaders or textures):
  M_GerCamoConcretePalet_Atlas  the pit's own atlas: concrete, plank board, camo fabric, mud padding
  M_FieldTrench_Bank            the field trench earth bank (takes the landscape colour from the RVT)
  M_TrenchPosition_Steel        the trench positions' painted steel
  M_RailSlug_Glow               only the thin "line of fire" helper in the pictures (not part of a design)
  M_GerSandBagScaffold_Atlas    German sandbag walls SM_Sandbags_0/1/2 (placed in Unreal)
Design code is in Unreal centimetres (+X = front / enemy side, Y across, Z up); P() converts to Blender metres.
"""
import json
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

OUT = "D:/UE5Projects/RTS_Survival/Saved/GerPakRaised/scenes"
os.makedirs(OUT, exist_ok=True)
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
ONLY = set(ARGS[0].split(",")) if ARGS and ARGS[0] else None

ATLAS, BANK, STEEL, GLOW = 0, 1, 2, 3
MAT_NAMES = ["M_GerCamoConcretePalet_Atlas", "M_FieldTrench_Bank", "M_TrenchPosition_Steel", "M_RailSlug_Glow"]
# region: (slot, rect (u0, v0, u1, v1) Blender lower-left origin or None = tileable, metres per UV or None = stretch)
REGIONS = {
    "conc": (ATLAS, (0.02, 0.02, 0.48, 0.48), 5.0),
    "plank": (ATLAS, (0.8255, 0.02, 0.874, 0.23), 4.5),
    "fabric": (ATLAS, (0.52, 0.55, 0.84, 0.75), 7.0),
    "mud": (ATLAS, (0.884, 0.04, 0.902, 0.21), None),
    "bank": (BANK, None, 4.0),
    "steel": (STEEL, None, 1.0),
    "dark": (STEEL, None, 1.0),
    "rust": (STEEL, None, 1.0),
    "red": (STEEL, None, 1.0),
    "hazard": (STEEL, None, 1.0),
    "glow": (GLOW, None, 1.0),
}

G = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/"
T = "/Game/RTS_Survival/Blueprints/Environment/Trenches/"
PIT = G + "Meshes/SM_GerPit_Pak"
PAK = G + "Turrets/RTS_BP_EmbTurret_GerPit_Pak40"
SCHRECK_PIT = G + "Meshes/SM_GerPanzerschreckPit"
SCHRECK = G + "Turrets/RTS_BP_EmbTurret_GerPit_Panzerschreck"
TRENCH = T + "FieldTrench/Meshes/SM_FieldTrench_Straight_500_A"
SANDBAGS = "/Game/RTS_Survival/Meshes/Props/SandBags/SM_Sandbags_"
SB_LEN = {"1": 322.0, "2": 240.0, "0": 458.0}
CRATE = "/Game/MillitaryBase/Meshes/SM_TankAmmoCrates_A"
PIT_R = 560.0           # SM_GerPit_Pak reaches r ~540 (skirt bags included); a top must be at least this wide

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




# ---------------------------------------------------------------- extra primitives
def frustum_ring(c, r0, r1, z0, z1, n, reg, cap=None):
    """Closed frustum (sides reg, top cap region cap or reg); rot so a flat side faces -X (the rear)."""
    prism(c, r0, r1, z0, z1, n, reg, top=cap, rot=0.0 if n % 2 else math.pi / n)


def boards(x0, x1, y0, y1, z, along="x", width=22.0, thick=5.0):
    """Plank floor of single boards (each board its own island, so the board texture is never stretched)."""
    with island():
        pass
    if along == "x":
        y = y0
        while y < y1 - 1:
            box((x0, y + 0.8, z - thick), (x1, min(y + width, y1) - 0.8, z), "plank")
            y += width
    else:
        x = x0
        while x < x1 - 1:
            box((x + 0.8, y0, z - thick), (min(x + width, x1) - 0.8, y1, z), "plank")
            x += width


def timber(p0, p1, w=18.0, h=None):
    beam(p0, p1, w, "plank", h)


def stair(x_top, x_foot, y, z_top, width=120, reg_tread="plank", reg_str="plank", rails=True, z_foot=0.0):
    """Straight stair from (x_foot, z_foot) up to (x_top, z_top) along X, stringers + treads (+ hand rails)."""
    yl, yr = y - width / 2, y + width / 2
    with island():
        for yy in (yl, yr):
            beam((x_foot, yy, z_foot), (x_top, yy, z_top), 8, reg_str, 24)
        n = max(2, int((z_top - z_foot) / 20))
        for i in range(1, n):
            t = i / n
            xx = x_foot + (x_top - x_foot) * t
            zz = z_foot + (z_top - z_foot) * t
            box((xx - 14, yl, zz - 4), (xx + 14, yr, zz), reg_tread)
    if rails:
        with island():
            for yy in (yl - 4, yr + 4):
                beam((x_foot, yy, z_foot + 95), (x_top, yy, z_top + 95), 5, "steel")
                for t in (0.0, 0.5, 1.0):
                    xx = x_foot + (x_top - x_foot) * t
                    zz = z_foot + (z_top - z_foot) * t
                    beam((xx, yy, zz), (xx, yy, zz + 95), 5, "steel")


def ramp(x_top, x_foot, y0, y1, z_top, reg="bank", tread=True):
    """Earth ramp from (x_top, z_top) down to (x_foot, 0) between y0 and y1, sloped side faces."""
    flare = 120.0
    pts = [(x_top, y0), (x_top, y1), (x_foot, y1), (x_foot, y0)]
    tmp = bmesh.new()
    v = [tmp.verts.new(P((x_top, y0, z_top))), tmp.verts.new(P((x_top, y1, z_top))),
         tmp.verts.new(P((x_foot, y1, 0))), tmp.verts.new(P((x_foot, y0, 0))),
         tmp.verts.new(P((x_top, y0 - flare, -20))), tmp.verts.new(P((x_top, y1 + flare, -20))),
         tmp.verts.new(P((x_foot, y1 + flare * 0.3, -20))), tmp.verts.new(P((x_foot, y0 - flare * 0.3, -20)))]
    tmp.faces.new((v[0], v[1], v[2], v[3]))
    tmp.faces.new((v[1], v[5], v[6], v[2]))
    tmp.faces.new((v[0], v[3], v[7], v[4]))
    commit(tmp, reg)
    if tread:
        n = int(abs(x_top - x_foot) / 60)
        with island():
            for i in range(1, n):
                t = i / n
                xx = x_foot + (x_top - x_foot) * t
                zz = z_top * t
                beam((xx, y0 + 25, zz + 3), (xx, y1 - 25, zz + 3), 14, "plank", 8)


def line_of_fire(z_gun, x_end=5200.0, z_end=170.0):
    """Thin glowing helper from the Pak's muzzle to a tank hull far out front (not part of the design)."""
    beam((330, 0, z_gun), (x_end, 0, z_end), 7, "glow")


# ---------------------------------------------------------------- Unreal-side items
def sandbag_line(a, b, z, kind="1", rows=1, flip=True):
    """German sandbag wall pieces (SM_Sandbags_1 = 322 x 83, _2 = 240 x 94, _0 = 458 x 100) along a->b."""
    d = math.dist(a, b)
    yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    ln = SB_LEN[kind]
    n = max(1, round(d / ln))
    sx = d / (n * ln)
    tall = {"1": 83.0, "2": 94.0, "0": 100.0}[kind]
    long_axis_y = kind == "0"
    for r in range(rows):
        for i in range(n):
            t = (i + 0.5) / n
            SCENE["statics"].append({"mesh": SANDBAGS + kind,
                                     "loc": [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, z + r * (tall - 8)],
                                     "rot": [0, yaw + (90 if long_axis_y else 0) + (180 if flip and (i + r) % 2 else 0), 0],
                                     "scale": [1, sx, 1] if long_axis_y else [sx, 1, 1]})


def sandbag_ring(c, r, z, n, kind="2", rows=1, gap=None):
    for i in range(n):
        a0, a1 = 360.0 * i / n, 360.0 * (i + 1) / n
        if gap and abs(((a0 + a1) / 2 - gap[0] + 180) % 360 - 180) < gap[1]:
            continue
        p0 = (c[0] + r * math.cos(math.radians(a0)), c[1] + r * math.sin(math.radians(a0)))
        p1 = (c[0] + r * math.cos(math.radians(a1)), c[1] + r * math.sin(math.radians(a1)))
        sandbag_line(p0, p1, z, kind, rows, flip=False)


def pak(h, with_pit=True):
    if with_pit:
        SCENE["statics"].append({"mesh": PIT, "loc": [0, 0, h], "rot": [0, 0, 0]})
    SCENE["bps"].append({"bp": PAK, "loc": [0, 0, h + 4], "rot": [0, 0, 0]})
    SCENE["deck_z"] = h
    line_of_fire(h + 118)


def crate(loc, yaw=0.0):
    SCENE["statics"].append({"mesh": CRATE, "loc": list(loc), "rot": [0, yaw, 0]})


def foreground():
    """What the Pak has to fire over: a Panzerschreck pit and a field trench line with Panzerschreck teams."""
    SCENE["statics"].append({"mesh": SCHRECK_PIT, "loc": [1050, -520, 0], "rot": [0, 0, 0]})
    SCENE["bps"].append({"bp": SCHRECK, "loc": [1050, -520, 0], "rot": [0, 0, 0]})
    for y in (-1250, -750, -250, 250, 750):
        SCENE["statics"].append({"mesh": TRENCH, "loc": [1650, y, 0], "rot": [0, 90, 0]})
    SCENE["bps"].append({"bp": SCHRECK, "loc": [1650, 260, -60], "rot": [0, 0, 0]})
    SCENE["bps"].append({"bp": SCHRECK, "loc": [1650, -1150, -60], "rot": [0, 0, 0]})


def cameras(access_xy, h):
    ax, ay = access_xy
    SCENE["cameras"] = [
        {"name": "rts", "cam": [-1500, -1650, 2350], "target": [550, -80, 120]},
        {"name": "side", "cam": [600, -3600, 330], "target": [600, 0, 210]},
        {"name": "access", "cam": [ax - 1500, ay + 1250, 650], "target": [ax + 250, ay, h * 0.45]},
        {"name": "enemy", "cam": [3200, 1350, 800], "target": [150, 0, 230]},
    ]


# ---------------------------------------------------------------- designs
def design_A():
    """Erdhuegel: the pit on a turfed earth mound 2.4 m high, timber revetment round the crown, earth ramp with
    plank treads at the back so the crew (and the gun) go up and down."""
    h = 240.0
    frustum_ring((0, 0), 1250, 600, -30, h, 20, "bank", cap="bank")
    # timber revetment: posts and two rails round the crown (the bank face under the pit's bags)
    with island():
        for i in range(20):
            a = math.radians(360.0 * i / 20 + 9)
            x, y = 640 * math.cos(a), 640 * math.sin(a)
            if x < -500 and abs(y) < 220:
                continue
            timber((x, y, h - 120), (x, y, h + 10), 16)
        for zz in (h - 90, h - 35):
            pts = [(655 * math.cos(math.radians(360.0 * i / 20)), 655 * math.sin(math.radians(360.0 * i / 20)))
                   for i in range(21)]
            for p0, p1 in zip(pts, pts[1:]):
                if (p0[0] + p1[0]) / 2 < -560 and abs((p0[1] + p1[1]) / 2) < 260:
                    continue
                timber((p0[0], p0[1], zz), (p1[0], p1[1], zz), 14, 26)
    ramp(-560, -2050, -170, 170, h)
    pak(h)
    crate((-700, 330, h - 4), 30)
    foreground()
    cameras((-1300, 0), h)


def design_B():
    """Holzkasten: an octagonal log crib (Blockbau) filled with earth, 2.6 m, plank deck rim, a timber stair with
    steel hand rails at the back, sandbag splinter walls round the crib foot."""
    h = 260.0
    n = 8
    r = 620.0
    pts = ngon((0, 0), r, n, rot=math.pi / n)
    # earth fill core (only shows at the top rim)
    frustum_ring((0, 0), r - 10, r - 10, -20, h - 6, n, "mud", cap="mud")
    z = 0.0
    k = 0
    while z < h - 10:
        with island():
            for i in range(n):
                p0, p1 = pts[i], pts[(i + 1) % n]
                # logs overrun the corners alternately (notched crib look)
                ex = 28.0 if (i + k) % 2 == 0 else 0.0
                d = (p1[0] - p0[0], p1[1] - p0[1])
                ln = math.hypot(*d)
                u = (d[0] / ln, d[1] / ln)
                o = (u[1] * 12, -u[0] * 12)
                timber((p0[0] - u[0] * ex + o[0], p0[1] - u[1] * ex + o[1], z + 11),
                       (p1[0] + u[0] * ex + o[0], p1[1] + u[1] * ex + o[1], z + 11), 24, 22)
        z += 22.0
        k += 1
    # corner posts
    with island():
        for p in pts:
            timber((p[0] * 1.05, p[1] * 1.05, -10), (p[0] * 1.05, p[1] * 1.05, h + 20), 26)
    # deck rim boards between crib and pit
    with island():
        for i in range(n):
            p0, p1 = pts[i], pts[(i + 1) % n]
            q0, q1 = (p0[0] * 0.86, p0[1] * 0.86), (p1[0] * 0.86, p1[1] * 0.86)
            poly([p0, p1, q1, q0], h - 6, h, "plank")
    stair(-640, -1260, 0, h, width=140)
    sandbag_line((-200, -700), (520, -700), 0, "1")
    sandbag_line((-200, 700), (520, 700), 0, "1")
    sandbag_line((720, -380), (720, 380), 0, "1")
    pak(h)
    foreground()
    cameras((-900, 0), h)


def design_C():
    """Betonsockel: a battered round concrete drum 2.8 m high with an ammunition room behind a steel door, a steel
    stair up the back and a steel railing round the rim."""
    h = 280.0
    n = 24
    frustum_ring((0, 0), 650, 590, -30, h, n, "conc", cap="conc")
    # coping band
    prism((0, 0), 600, 600, h - 25, h + 6, n, "conc", rot=math.pi / n)
    # door recess + steel door at the back (-X)
    box((-662, -90, 0), (-600, 90, 200), "mud")
    box((-668, -80, 5), (-660, 80, 195), "steel")
    box((-675, -110, 195), (-640, 110, 225), "conc")
    # stair along the drum (rising along -Y side to the rim at the back-left)
    stair(-430, -1050, -440, h, width=110)
    box((-470, -520, h - 12), (-360, -360, h), "steel")
    # railing round the rim except the stair landing
    pts = [(615 * math.cos(math.radians(a)), 615 * math.sin(math.radians(a))) for a in range(-150, 151, 15)]
    rail(pts, h, h=100, reg="steel", post_every=170)
    pak(h)
    crate((-150, 610, 0), 90)
    crate((-260, 640, 0), 80)
    foreground()
    cameras((-1000, -440), h)


def design_D():
    """Stufenstellung: two terraces. A lower sandbag-faced earth terrace (1.5 m) holds the crew shelter and ready
    ammunition; the pit sits on a second earth step at 3.0 m. Plank steps join the levels at the back."""
    h1, h = 150.0, 300.0
    # lower terrace: square earth block faced with German sandbag walls
    box((-1000, -900, -20), (700, 900, h1), "bank")
    for (a, b) in (((-1000, -900), (700, -900)), ((700, -900), (700, 900)), ((700, 900), (-1000, 900))):
        sandbag_line(a, b, -10, "1", rows=2)
    sandbag_line((-1000, 900), (-1000, 180), -10, "1", rows=2)
    sandbag_line((-1000, -180), (-1000, -900), -10, "1", rows=2)
    # upper step
    frustum_ring((0, 0), 760, 600, h1 - 10, h, 20, "bank", cap="bank")
    # steps: ground -> terrace and terrace -> pit
    stair(-1000, -1550, 0, h1, width=260, rails=False)
    stair(-600, -880, -300, h, width=150, z_foot=h1)
    # crew shelter on the terrace (timber + bags), ready ammo
    with island():
        for y in (-820, -560):
            for x in (-950, -650):
                timber((x, y, h1), (x, y, h1 + 170), 18)
        boards(-980, -620, -850, -530, h1 + 175, along="y")
    sandbag_line((-950, -500), (-650, -500), h1 + 180, "2")
    crate((-850, 500, h1), 0)
    crate((-760, 620, h1), 20)
    crate((-700, 450, h1), 75)
    pak(h)
    foreground()
    cameras((-1200, 0), h1)


def design_E():
    """Geruest: a steel-and-timber scaffold stand 3.2 m high with a plank deck, a 12-sided sandbag parapet the gun
    turns inside, camo fabric hung round the scaffold, steel ladder and a timber stair at the back. No pit mesh."""
    h = 320.0
    half = 560.0
    with island():
        xs = (-half, -half / 3, half / 3, half)
        for x in xs:
            for y in xs:
                beam((x, y, -10), (x, y, h - 20), 16, "steel")
        for z in (110, 220, h - 26):
            for x in xs:
                beam((x, -half, z), (x, half, z), 12, "steel")
            for y in xs:
                beam((-half, y, z), (half, y, z), 12, "steel")
        # X bracing on the four faces
        for a, b in (((-half, -half), (half, -half)), ((-half, half), (half, half)),
                     ((-half, -half), (-half, half)), ((half, -half), (half, half))):
            for i in range(3):
                t0, t1 = i / 3, (i + 1) / 3
                p0 = (a[0] + (b[0] - a[0]) * t0, a[1] + (b[1] - a[1]) * t0)
                p1 = (a[0] + (b[0] - a[0]) * t1, a[1] + (b[1] - a[1]) * t1)
                beam((p0[0], p0[1], 10), (p1[0], p1[1], h - 30), 8, "steel")
                beam((p1[0], p1[1], 10), (p0[0], p0[1], h - 30), 8, "steel")
    with island():
        for x in (-half, 0, half):
            timber((x, -half - 20, h - 14), (x, half + 20, h - 14), 24, 20)
    boards(-half - 20, half + 20, -half - 20, half + 20, h, along="x")
    # camo fabric skirts hung on three sides
    for (a, b) in (((half + 25, -half), (half + 25, half)), ((-half, -half - 25), (half, -half - 25)),
                   ((-half, half + 25), (half, half + 25))):
        poly([a, b, (b[0] + (1 if a[0] == b[0] else 0) * 3, b[1] + (0 if a[0] == b[0] else 3)),
              (a[0] + (1 if a[0] == b[0] else 0) * 3, a[1] + (0 if a[0] == b[0] else 3))], 140, h + 5, "fabric")
    stair(-half - 20, -half - 820, 260, h, width=120)
    ladder(-half - 40, -300, 0, h, -half, side=-1, cage=False, foot=True)
    sandbag_ring((0, 0), 470, h, 12, "2", rows=1, gap=(180, 14))
    pak(h, with_pit=False)
    crate((-380, -420, h), 40)
    foreground()
    cameras((-half - 500, 0), h)


def design_F():
    """Pilzstand: one concrete column with a flared head carries the pit 2.8 m up; the ground round the column stays
    free (crew shelter in a sandbag ring, room for a trench to pass). Caged steel ladder braced to the column."""
    h = 280.0
    frustum_ring((0, 0), 260, 230, -30, 150, 16, "conc", cap="conc")
    frustum_ring((0, 0), 230, 620, 150, h - 30, 16, "conc", cap="conc")
    prism((0, 0), 620, 620, h - 30, h, 24, "conc", rot=math.pi / 24)
    # ribs under the head
    for i in range(8):
        a = math.radians(22.5 + 45 * i)
        corbel_r = (math.cos(a), math.sin(a))
        poly([(corbel_r[0] * 220 - corbel_r[1] * 25, corbel_r[1] * 220 + corbel_r[0] * 25),
              (corbel_r[0] * 220 + corbel_r[1] * 25, corbel_r[1] * 220 - corbel_r[0] * 25),
              (corbel_r[0] * 560 + corbel_r[1] * 25, corbel_r[1] * 560 - corbel_r[0] * 25),
              (corbel_r[0] * 560 - corbel_r[1] * 25, corbel_r[1] * 560 + corbel_r[0] * 25)], 60, h - 40, "conc")
    ladder(-680, 0, 0, h, -240, side=-1, cage=True, foot=True, brace_every=120)
    sandbag_ring((0, 0), 520, 0, 10, "1", rows=1, gap=(180, 20))
    crate((-150, 360, 0), 30)
    pak(h)
    foreground()
    cameras((-900, 0), h)



def slab_foot(ang_deg, r_in, reach, z_top, thick=45.0, pad=True):
    """Radial concrete slab foot: a vertical fin from the drum face (r_in) out to r_in + reach at the ground, sloping
    back up to the drum at z_top, standing on a flat footing pad."""
    a = math.radians(ang_deg)
    u = (math.cos(a), math.sin(a))
    n = (-u[1] * thick / 2, u[0] * thick / 2)
    prof = [(r_in - 40, -20), (r_in + reach, -20), (r_in + reach, 60), (r_in - 40, z_top)]
    tmp = bmesh.new()
    side = []
    for s in (-1, 1):
        side.append([tmp.verts.new(P((u[0] * r + n[0] * s, u[1] * r + n[1] * s, z))) for r, z in prof])
    tmp.faces.new(side[0][::-1])
    tmp.faces.new(side[1])
    for i in range(4):
        j = (i + 1) % 4
        tmp.faces.new((side[0][i], side[0][j], side[1][j], side[1][i]))
    commit(tmp, "conc")
    if pad:
        c0 = r_in + reach * 0.45
        w, l = thick + 110, reach + 140
        pts = []
        for du, dn in ((-l / 2, -w / 2), (l / 2, -w / 2), (l / 2, w / 2), (-l / 2, w / 2)):
            pts.append((u[0] * (c0 + du) - u[1] * dn, u[1] * (c0 + du) + u[0] * dn))
        poly(pts, -20, 22, "conc")


def slab_leg(ang_deg, r, z_top, width=230.0, thick=50.0):
    """Radial concrete slab leg (a short wall) from a footing pad up to the drum head at z_top."""
    a = math.radians(ang_deg)
    u = (math.cos(a), math.sin(a))
    pts = []
    for du, dn in ((-width / 2, -thick / 2), (width / 2, -thick / 2), (width / 2, thick / 2), (-width / 2, thick / 2)):
        pts.append((u[0] * (r + du) - u[1] * dn, u[1] * (r + du) + u[0] * dn))
    poly(pts, -20, z_top, "conc")
    pad = []
    for du, dn in ((-width / 2 - 60, -thick / 2 - 55), (width / 2 + 60, -thick / 2 - 55),
                   (width / 2 + 60, thick / 2 + 55), (-width / 2 - 60, thick / 2 + 55)):
        pad.append((u[0] * (r + du) - u[1] * dn, u[1] * (r + du) + u[0] * dn))
    poly(pad, -20, 25, "conc")


FEET = (0.0, 72.0, 144.0, 216.0, 288.0)   # 144 / 216 flank the back (-X), where the ladder goes


def design_C1():
    """Betonsockel with feet: the battered concrete drum (2.8 m, ammunition room) braced by five radial concrete slab
    feet on footing pads; a caged steel ladder flat against the back replaces the stair."""
    h = 280.0
    n = 24
    frustum_ring((0, 0), 650, 590, -30, h, n, "conc", cap="conc")
    prism((0, 0), 600, 600, h - 25, h + 6, n, "conc", rot=math.pi / n)
    for ang in FEET:
        slab_foot(ang, 630, 300, h - 70)
    # ammunition room door between the feet on the right-back side
    a = math.radians(108)
    u = (math.cos(a), math.sin(a))
    t = (-u[1], u[0])
    def door(r0, r1, w, z0, z1, reg):
        poly([(u[0] * r0 - t[0] * w, u[1] * r0 - t[1] * w), (u[0] * r1 - t[0] * w, u[1] * r1 - t[1] * w),
              (u[0] * r1 + t[0] * w, u[1] * r1 + t[1] * w), (u[0] * r0 + t[0] * w, u[1] * r0 + t[1] * w)], z0, z1, reg)
    door(600, 650, 90, 0, 200, "mud")
    door(645, 655, 80, 5, 195, "steel")
    door(630, 668, 110, 195, 225, "conc")
    ladder(-668, 0, 0, h, -625, side=-1, cage=True, foot=True, brace_every=95, width=55)
    pts = [(615 * math.cos(math.radians(d)), 615 * math.sin(math.radians(d))) for d in range(-165, 166, 15)]
    rail(pts, h, h=100, reg="steel", post_every=170)
    pak(h)
    crate((280, 690, 0), 120)
    foreground()
    cameras((-668, 0), h)
    SCENE["cameras"][2] = {"name": "access", "cam": [-2050, 900, 420], "target": [-600, 0, 170]}


def design_C2():
    """Betonsockel on slab legs: a 1.2 m concrete drum head (rim, railing, pit) carried 2.8 m up on five radial
    concrete slab legs on footing pads, open underneath (shelter for crew and ammunition); caged steel ladder at the
    back between two legs."""
    h = 280.0
    n = 24
    head0 = h - 120
    prism((0, 0), 560, 610, head0, h, n, "conc", top="conc", rot=math.pi / n)
    prism((0, 0), 610, 610, h - 25, h + 6, n, "conc", rot=math.pi / n)
    for ang in FEET:
        slab_leg(ang, 420, head0 + 5)
    # ammunition stacked in the shelter under the head
    crate((120, -60, 0), 10)
    crate((40, 60, 0), 70)
    crate((-80, -20, 0), 35)
    ladder(-640, 0, 0, h, -585, side=-1, cage=True, foot=True, brace_every=95, width=55)
    pts = [(625 * math.cos(math.radians(d)), 625 * math.sin(math.radians(d))) for d in range(-165, 166, 15)]
    rail(pts, h, h=100, reg="steel", post_every=170)
    pak(h)
    foreground()
    cameras((-640, 0), h)
    SCENE["cameras"][2] = {"name": "access", "cam": [-2050, 900, 380], "target": [-500, 0, 150]}


DESIGNS = {
    "A": ("Erdhuegel", design_A),
    "B": ("Holzkasten", design_B),
    "C": ("Betonsockel", design_C),
    "D": ("Stufenstellung", design_D),
    "E": ("Geruest", design_E),
    "F": ("Pilzstand", design_F),
    "C1": ("Betonsockel_Fuesse", design_C1),
    "C2": ("Betonsockel_Stelzen", design_C2),
}


# ---------------------------------------------------------------- build + export
def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene.unit_settings
    s.system, s.scale_length, s.length_unit = "METRIC", 1.0, "METERS"


def export(did):
    global BM
    me = bpy.data.meshes.new("SM_PR_" + did)
    assign_uvs()
    bmesh.ops.triangulate(BM, faces=BM.faces[:], quad_method="BEAUTY", ngon_method="EAR_CLIP")
    BM.to_mesh(me)
    BM.free()
    ob = bpy.data.objects.new("SM_PR_" + did, me)
    bpy.context.scene.collection.objects.link(ob)
    for name in MAT_NAMES:
        m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        ob.data.materials.append(m)
    me.polygons.foreach_set("use_smooth", [False] * len(me.polygons))
    # vertex colour R drives the bank's fresh-spoil blend: keep the bank mostly settled earth
    col = me.color_attributes.new("Col", "BYTE_COLOR", "CORNER")
    for poly_ in me.polygons:
        v = (0.85, 0.85, 0.85, 1.0) if poly_.material_index == BANK else (1.0, 1.0, 1.0, 1.0)
        for li in poly_.loop_indices:
            col.data[li].color = v
    used = {p.material_index for p in me.polygons}
    for o in bpy.context.scene.objects:
        o.select_set(o == ob)
    bpy.context.view_layer.objects.active = ob
    path = os.path.join(OUT, did + ".fbx")
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"MESH"}, global_scale=1.0,
                             apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", axis_forward="X",
                             axis_up="Z", mesh_smooth_type="FACE", use_tspace=False, bake_anim=False,
                             colors_type="LINEAR")
    print("PR_CONCEPT %s %s faces=%d slots_used=%s" % (did, path, len(me.polygons), sorted(used)))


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
        SCENE.update({"id": did, "title": title, "doc": " ".join(fn.__doc__.split()), "bps": [], "statics": []})
        fn()
        export(did)
        json.dump(SCENE, open(os.path.join(OUT, did + ".json"), "w"), indent=1)
        print("PR_CONCEPT %s statics=%d bps=%d" % (did, len(SCENE["statics"]), len(SCENE["bps"])))


if __name__ == "__main__":
    main()
