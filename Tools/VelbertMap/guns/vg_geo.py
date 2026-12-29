"""Geometry kit of the package guns (Blender 5, headless). Primitives from the Warsaw Citadel builder (cit_common.py), the rest is new.

Everything is authored in the UNREAL frame (+X forward or north, +Y right or east, +Z up, metres) and mirrored in Y at the export.
Module = a thing that owns texture space in an atlas. Mesh = one or many modules put together, exported as SM_VEL_GUN_<name>.
"""
import math
import random

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

TAGS = ["CONC", "BROKEN", "PAINT", "PAINT2", "RUST", "BARE", "TIMBER", "PLANKNEW", "TAR", "CANVAS", "SACK", "BRASS", "SHELL", "BOMB", "EARTH", "GLASS",
        "LAMP", "RUBBER", "DARK", "PANEL", "PHOTO", "SIGN", "PAPER", "BARK", "ROPE", "CERAMIC", "GALV", "BRICK", "CHAR", "SHELLHE", "PAINT3", "DIAL", "DECK", "PANE", "DUDPAINT", "DUDRED", "AMATOL"]
T = {n: i for i, n in enumerate(TAGS)}


def clamp(x, a=0.0, b=1.0):
    return max(a, min(b, x))


def smooth(e0, e1, x):
    t = clamp((x - e0) / (e1 - e0))
    return t * t * (3 - 2 * t)


def nz(p, s=1.0, seed=0.0):
    return 0.5 + 0.5 * noise.noise(Vector((p[0] * s + seed, p[1] * s - seed * 0.7, p[2] * s + seed * 0.3)))


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    us = bpy.context.scene.unit_settings
    us.system, us.scale_length, us.length_unit = "METRIC", 1.0, "METERS"


# ------------------------------------------------------------------ solids
def solid(pts, faces):
    bm = bmesh.new()
    vs = [bm.verts.new(Vector(p)) for p in pts]
    for f in faces:
        bm.faces.new([vs[i] for i in f])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def box(lo, hi, M=None):
    x0, y0, z0 = lo
    x1, y1, z1 = hi
    pts = [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
    bm = solid(pts, [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)])
    if M is not None:
        bm.transform(M)
    return bm


def xf(c, yaw=0.0, pitch=0.0, roll=0.0):
    """Degrees. pitch lifts the +X end, roll lifts the +Y end."""
    return (Matrix.Translation(Vector(c)) @ Matrix.Rotation(math.radians(yaw), 4, "Z") @ Matrix.Rotation(-math.radians(pitch), 4, "Y") @
            Matrix.Rotation(math.radians(roll), 4, "X"))


def bevel(bm, w, seg=1, angle=30):
    if w <= 0:
        return bm
    es = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(angle)]
    bmesh.ops.bevel(bm, geom=es, offset=w, segments=seg, profile=0.5, affect="EDGES", clamp_overlap=True)
    return bm


def slab(c, s, yaw=0.0, pitch=0.0, roll=0.0, bev=0.0):
    bm = bevel(box((-s[0] / 2, -s[1] / 2, -s[2] / 2), (s[0] / 2, s[1] / 2, s[2] / 2)), bev)
    bm.transform(xf(c, yaw, pitch, roll))
    return bm


def between(p0, p1, w, h, roll=0.0, bev=0.0, over=0.0):
    """Bar from p0 to p1; w across, h in the up direction."""
    p0, p1 = Vector(p0), Vector(p1)
    d = p1 - p0
    L = d.length + 2 * over
    x = d.normalized()
    up = Vector((0, 0, 1)) if abs(x.z) < 0.97 else Vector((1, 0, 0))
    y = up.cross(x).normalized()
    z = x.cross(y)
    M = Matrix(((x.x, y.x, z.x, 0), (x.y, y.y, z.y, 0), (x.z, y.z, z.z, 0), (0, 0, 0, 1)))
    bm = bevel(box((-L / 2, -w / 2, -h / 2), (L / 2, w / 2, h / 2)), bev)
    bm.transform(Matrix.Translation((p0 + p1) / 2) @ M @ Matrix.Rotation(math.radians(roll), 4, "X"))
    return bm


def prism(poly, a, b, M=None):
    """Polygon (x, z) extruded along y from a to b."""
    n = len(poly)
    pts = [(s, a, z) for s, z in poly] + [(s, b, z) for s, z in poly]
    faces = [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))] + [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
    bm = solid(pts, faces)
    if M is not None:
        bm.transform(M)
    return bm


def plate(poly, z0, z1, M=None):
    """Polygon (x, y) extruded upwards."""
    n = len(poly)
    pts = [(x, y, z0) for x, y in poly] + [(x, y, z1) for x, y in poly]
    faces = [tuple(range(n))[::-1], tuple(range(n, 2 * n))] + [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
    bm = solid(pts, faces)
    if M is not None:
        bm.transform(M)
    return bm


def lathe(profile, seg=12, M=None, a0=0.0, a1=360.0, ring=False):
    """(r, z) profile round Z. r may be 0 at the ends. ring: a closed profile that does not touch the axis."""
    full = abs(a1 - a0) > 359.9
    n, m = (seg if full else seg + 1), len(profile)
    bm = bmesh.new()
    cols = []
    for i in range(n):
        a = math.radians(a0 + (a1 - a0) * i / seg)
        cols.append([(r, bm.verts.new((r * math.cos(a), r * math.sin(a), z))) for r, z in profile])
    rows = m if ring else m - 1
    for i in range(seg):
        A, B = cols[i], cols[(i + 1) % n]
        for k in range(rows):
            k2 = (k + 1) % m
            q = [A[k][1], B[k][1], B[k2][1], A[k2][1]]
            if A[k][0] == 0:
                q = [A[k][1], B[k2][1], A[k2][1]]
            elif A[k2][0] == 0:
                q = [A[k][1], B[k][1], A[k2][1]]
            if len(q) >= 3:
                bm.faces.new(q)
    if not ring:
        for k in (0, m - 1):
            if profile[k][0] > 0:
                bm.faces.new([cols[i][k][1] for i in range(n)])
    if not full:
        if ring:
            for i in (0, n - 1):
                bm.faces.new([cols[i][k][1] for k in range(m)])
        else:
            for i in (0, n - 1):
                bm.faces.new([cols[i][k][1] for k in range(m)])
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if M is not None:
        bm.transform(M)
    return bm


def aim(p0, p1):
    """Matrix whose local Z runs from p0 to p1."""
    p0, p1 = Vector(p0), Vector(p1)
    z = (p1 - p0).normalized()
    up = Vector((0, 0, 1)) if abs(z.z) < 0.97 else Vector((1, 0, 0))
    x = up.cross(z).normalized()
    y = z.cross(x)
    return Matrix(((x.x, y.x, z.x, p0.x), (x.y, y.y, z.y, p0.y), (x.z, y.z, z.z, p0.z), (0, 0, 0, 1)))


def rod(p0, p1, r0, r1=None, seg=8):
    L = (Vector(p1) - Vector(p0)).length
    return lathe([(r0, 0), (r0 if r1 is None else r1, L)], seg, aim(p0, p1))


def tube(points, r, seg=6):
    pts = [Vector(p) for p in points]
    rings = []
    for i, p in enumerate(pts):
        d = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        up = Vector((0, 0, 1)) if abs(d.z) < 0.95 else Vector((1, 0, 0))
        u = d.cross(up).normalized()
        v = d.cross(u)
        rr = r[i] if isinstance(r, (list, tuple)) else r
        rings.append([p + (u * math.cos(2 * math.pi * k / seg) + v * math.sin(2 * math.pi * k / seg)) * rr for k in range(seg)])
    n = len(rings)
    faces = [tuple(range(seg)), tuple(range(n * seg - 1, (n - 1) * seg - 1, -1))]
    faces += [(i * seg + k, i * seg + (k + 1) % seg, (i + 1) * seg + (k + 1) % seg, (i + 1) * seg + k) for i in range(n - 1) for k in range(seg)]
    return solid([p for ring in rings for p in ring], faces)


def sag(p0, p1, drop, n=8):
    p0, p1 = Vector(p0), Vector(p1)
    return [p0.lerp(p1, k / n) - Vector((0, 0, drop * 4 * (k / n) * (1 - k / n))) for k in range(n + 1)]


def blob(c, radii, seed=0, rough=0.2, sub=2, freq=1.6, yaw=0.0, floor=None):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=1.0)
    off = Vector((seed * 7.31, seed * 3.17, seed * 5.53))
    for v in bm.verts:
        v.co *= 1.0 + rough * (noise.noise(v.co * freq + off) + 0.5 * noise.noise(v.co * freq * 2.3 + off * 1.7))
    bm.transform(xf(c, yaw) @ Matrix.Diagonal((radii[0], radii[1], radii[2], 1)))
    if floor is not None:
        for v in bm.verts:
            v.co.z = max(v.co.z, floor)
    return bm


def sheet(fn, nu, nv, thick=0.0):
    """Grid surface fn(u, v) -> point, u and v in 0..1; with thickness it becomes a closed skin along the normals."""
    bm = bmesh.new()
    g = [[bm.verts.new(Vector(fn(i / nu, j / nv))) for j in range(nv + 1)] for i in range(nu + 1)]
    for i in range(nu):
        for j in range(nv):
            bm.faces.new((g[i][j], g[i + 1][j], g[i + 1][j + 1], g[i][j + 1]))
    if thick:
        bm.normal_update()
        bmesh.ops.solidify(bm, geom=bm.faces[:], thickness=thick)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm


def join(bms):
    out = bmesh.new()
    for b in bms:
        me = bpy.data.meshes.new("tmp")
        b.to_mesh(me)
        b.free()
        out.from_mesh(me)
        bpy.data.meshes.remove(me)
    return out


def _obj(bm, name):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def cut(bm, cutters, tag=None):
    """Boolean difference; the new faces get material index 1 when a tag is asked for (see Module.add)."""
    for c in cutters:
        for q in (bm, c):
            bmesh.ops.triangulate(q, faces=q.faces, quad_method="BEAUTY", ngon_method="EAR_CLIP")
        lay = bm.faces.layers.int.get("cutid") or bm.faces.layers.int.new("cutid")
        lay = c.faces.layers.int.new("cutid")
        for f in c.faces:
            f[lay] = T[tag] + 1 if tag is not None else 0
        a, b = _obj(bm, "a"), _obj(c, "b")
        done = False
        for solver in ("MANIFOLD", "EXACT"):
            a.modifiers.clear()
            mod = a.modifiers.new("b", "BOOLEAN")
            mod.operation, mod.object, mod.solver = "DIFFERENCE", b, solver
            me = bpy.data.meshes.new_from_object(a.evaluated_get(bpy.context.evaluated_depsgraph_get()))
            out = bmesh.new()
            out.from_mesh(me)
            bpy.data.meshes.remove(me)
            if len(out.faces) and all(e.is_manifold for e in out.edges):
                done = True
                break
            if solver == "MANIFOLD":
                out.free()
        for o in (a, b):
            me = o.data
            bpy.data.objects.remove(o)
            bpy.data.meshes.remove(me)
        if not done and not len(out.faces):
            print("  BOOLEAN FAILED")
            continue
        bm.free()
        bm = out
        c.free()
    return bm


def slice_long(bm, step):
    """Cuts long faces so that vertex paint and bends have something to hold on to."""
    cos = [v.co for v in bm.verts]
    for ax in range(3):
        lo, hi = min(c[ax] for c in cos), max(c[ax] for c in cos)
        n = int((hi - lo) / step)
        for k in range(1, n + 1):
            co, no = [0, 0, 0], [0, 0, 0]
            co[ax], no[ax] = lo + (hi - lo) * k / (n + 1), 1
            bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-4, plane_co=co, plane_no=no)
    return bm


# ------------------------------------------------------------------ modules
class Part:
    __slots__ = ("bm", "tag", "share", "grain", "seed", "arg", "smooth")

    def __init__(self, bm, tag, share, grain, seed, arg, smooth_deg):
        self.bm, self.tag, self.share, self.grain, self.seed, self.arg, self.smooth = bm, tag, share, grain, seed, arg, smooth_deg


class Module:
    """density: texture space relative to the atlas mean. at: where the module stands in the finished object (paint and moss need it)."""

    def __init__(self, name, density=1.0, seed=1):
        self.name, self.density, self.rng = name, density, random.Random(seed)
        self.cull = True
        self.parts, self.hulls, self.nav, self.sockets = [], [], [], {}

    def add(self, bm, tag, share=None, grain=None, arg=0.0, smooth_deg=35):
        """grain: direction of the boards, brushing or barrel (default: the longest side). arg: number the shader may use (which picture, wear 0..1)."""
        if grain is None:
            cos = [v.co for v in bm.verts]
            grain = max(((1, 0, 0), (0, 1, 0), (0, 0, 1)), key=lambda a: max(c.dot(Vector(a)) for c in cos) - min(c.dot(Vector(a)) for c in cos))
        p = Part(bm, tag, share, Vector(grain).normalized(), self.rng.random(), arg, smooth_deg)
        self.parts.append(p)
        return p

    def bolts(self, points, normal, r=0.022, h=0.016, tag="PAINT", key="bolt"):
        n = Vector(normal).normalized()
        for p in points:
            p = Vector(p)
            self.add(lathe([(r, 0), (r * 0.82, h * 0.7), (r * 0.35, h)], 6, aim(p - n * 0.004, p + n)), tag, share="%s_%s_%.3f" % (key, tag, r))

    def hull(self, lo, hi, yaw=0.0):
        c = [(lo[i] + hi[i]) / 2 for i in range(3)]
        M = xf(c, yaw)
        h = [(hi[i] - lo[i]) / 2 for i in range(3)]
        self.hulls.append([M @ Vector((x * h[0], y * h[1], z * h[2])) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)])

    def hull_pts(self, pts):
        self.hulls.append([Vector(p) for p in pts])

    def nav_box(self, cx, cy, hx, hy, yaw=0.0, z0=-1.0, z1=3.0):
        self.nav.append([cx, cy, z0, z1, hx, hy, yaw])
