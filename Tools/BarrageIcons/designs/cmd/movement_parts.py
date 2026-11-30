"""Shared helpers for the movement command icons (Move, Reverse, RotateTowards, Patrol), designs/cmd/*.py.
Plate geometry (ccw / offset / slab) follows ../MissionObjectivePlates/build_emblems_blender.py.
Everything reads L.COLL / L.MATS at call time, so only call these from inside build()."""
import bpy, math, os, sys
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
import pbr_icon_lib as L

# Cool near-white rim for the blue command hex (all 12 movement icons use it).
RIM_BLUE = (0.78, 0.88, 1.0)
FONT = r"C:/Windows/Fonts/arialbd.ttf"


# ---------------------------------------------------------------- materials (call inside build)
def enamel(name, color, rough=0.2):
    m, nt, b = L.new_mat(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Metallic"].default_value = 0.0
    L.rough_from_noise(nt, b, rough, rough + 0.12, 12.0)
    L.bsdf_set(b, "Coat Weight", 0.6)
    L.bsdf_set(b, "Coat Roughness", 0.12)
    L.bump(nt, b, 0.015, 50.0)
    return m


def glow(name, color, strength):
    """Pure emitter: dark base so the key light does not wash the orange out to yellow."""
    m = L.mat_emit(name, color, strength)
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.04, 0.012, 0.002, 1)
    b.inputs["Roughness"].default_value = 0.6
    return m


def mats():
    """Extra materials on top of L.MATS; returns the dict for convenience."""
    M = L.MATS
    if "enamel_red" not in M:
        M["enamel_red"] = enamel("EnamelRed", (0.62, 0.03, 0.025))
        M["bakelite"] = enamel("Bakelite", (0.012, 0.012, 0.012), 0.12)
        M["dial"] = enamel("Dial", (0.025, 0.027, 0.03), 0.35)
        M["leather"] = L.mat_paint("Leather", (0.06, 0.035, 0.02), 0.5, 0.7, (0.12, 0.08, 0.05))
        M["emit_orange_hot"] = L.mat_emit("EmitOrangeHot", (1.0, 0.5, 0.1), 2.2)
        M["dark_steel"] = L.mat_metal("DarkSteel", (0.36, 0.37, 0.4), 0.22, 0.38)
        M["satin"] = L.mat_metal("SatinSteel", (0.74, 0.75, 0.78), 0.3, 0.46)
        M["emit_orange_dim"] = L.mat_emit("EmitOrangeDim", (1.0, 0.45, 0.08), 0.8)
        # wide glowing plates clip to pale yellow at the crosshair's 1.6; these stay orange
        M["glow"] = glow("GlowOrange", (1.0, 0.3, 0.03), 1.1)
        M["glow_dim"] = glow("GlowOrangeDim", (1.0, 0.28, 0.025), 0.55)
        m, nt, b = L.new_mat("LensGlass")
        b.inputs["Base Color"].default_value = (0.02, 0.02, 0.02, 1)
        b.inputs["Roughness"].default_value = 0.04
        L.bsdf_set(b, "Coat Weight", 1.0)
        M["lens"] = m
    return M


# ---------------------------------------------------------------- 2D outlines
def area(pts):
    return 0.5 * sum(pts[i][0] * pts[(i + 1) % len(pts)][1] - pts[(i + 1) % len(pts)][0] * pts[i][1] for i in range(len(pts)))


def ccw(pts):
    return pts if area(pts) > 0 else pts[::-1]


def offset(pts, d):
    """Miter offset; d > 0 moves inward for a CCW loop."""
    pts = ccw(pts)
    n = len(pts)
    out = []
    for i in range(n):
        p0, p1, p2 = Vector(pts[i - 1]), Vector(pts[i]), Vector(pts[(i + 1) % n])
        e1, e2 = (p1 - p0), (p2 - p1)
        if e1.length < 1e-9 or e2.length < 1e-9:
            out.append(tuple(p1))
            continue
        e1, e2 = e1.normalized(), e2.normalized()
        n1, n2 = Vector((-e1.y, e1.x)), Vector((-e2.y, e2.x))
        m = (n1 + n2)
        m = m.normalized() if m.length > 1e-6 else n1
        s = d / max(m.dot(n1), 0.35)
        q = p1 + m * s
        out.append((q.x, q.y))
    return out


def circle(R, n=96, cx=0.0, cy=0.0):
    return ccw([(cx + R * math.cos(2 * math.pi * i / n), cy + R * math.sin(2 * math.pi * i / n)) for i in range(n)])


def knurled(R, depth, teeth=72):
    pts = []
    for i in range(teeth * 2):
        a = 2 * math.pi * i / (teeth * 2)
        rr = R if i % 2 == 0 else R - depth
        pts.append((rr * math.cos(a), rr * math.sin(a)))
    return ccw(pts)


def gear(R, depth, teeth=40):
    """Spur-gear outline with trapezoid teeth."""
    pts = []
    for i in range(teeth):
        a = 2 * math.pi * i / teeth
        da = 2 * math.pi / teeth
        for f, rr in ((0.0, R - depth), (0.18, R - depth), (0.3, R), (0.55, R), (0.67, R - depth)):
            pts.append((rr * math.cos(a + f * da), rr * math.sin(a + f * da)))
    return ccw(pts)


def xform(pts, sx=1.0, sy=None, tx=0.0, ty=0.0, rot=0.0):
    sy = sx if sy is None else sy
    c, s = math.cos(rot), math.sin(rot)
    out = []
    for x, y in pts:
        x, y = x * sx, y * sy
        out.append((x * c - y * s + tx, x * s + y * c + ty))
    return out


def arc(cx, cy, R, a0, a1, n=48):
    return [(cx + R * math.cos(a0 + (a1 - a0) * i / n), cy + R * math.sin(a0 + (a1 - a0) * i / n)) for i in range(n + 1)]


def quad_bez(a, c, b, n=32):
    return [((1 - t) ** 2 * a[0] + 2 * (1 - t) * t * c[0] + t * t * b[0],
             (1 - t) ** 2 * a[1] + 2 * (1 - t) * t * c[1] + t * t * b[1]) for t in [i / n for i in range(n + 1)]]


def _frame(pts, i):
    p = Vector(pts[i])
    a = Vector(pts[max(i - 1, 0)])
    b = Vector(pts[min(i + 1, len(pts) - 1)])
    t = (b - a).normalized()
    return p, t, Vector((-t.y, t.x))


def ribbon(center, w, head_w=0.0, head_len=0.0, tail_head=False, notch=0.0):
    """Arrow outline along a centre polyline: shaft width w, arrowhead (head_w x head_len) beyond the last point;
    tail_head adds a head at the start too (double arrow); notch cuts a swallow-tail into a plain tail."""
    left, right = [], []
    for i in range(len(center)):
        p, t, n = _frame(center, i)
        left.append(p + n * w / 2)
        right.append(p - n * w / 2)
    loop = []
    p0, t0, n0 = _frame(center, 0)
    if tail_head and head_len > 0:
        loop += [p0 - n0 * head_w / 2, p0 - t0 * head_len, p0 + n0 * head_w / 2]
    elif notch > 0:
        loop += [p0 - n0 * w / 2, p0 + t0 * notch, p0 + n0 * w / 2]
    loop += left
    if head_len > 0:
        p1, t1, n1 = _frame(center, len(center) - 1)
        loop += [p1 + n1 * head_w / 2, p1 + t1 * head_len, p1 - n1 * head_w / 2]
    loop += list(reversed(right))
    # drop doubles
    out = []
    for v in loop:
        if not out or (Vector(out[-1]) - v).length > 1e-5:
            out.append((v.x, v.y))
    return ccw(out)


def straight_arrow(length, shaft_w, head_w, head_len, cx=0.0, cy=0.0, rot=0.0):
    """Arrow pointing +x (before rot), centred on (cx, cy)."""
    x0, x1 = -length / 2, length / 2 - head_len
    pts = [(x0, -shaft_w / 2), (x1, -shaft_w / 2), (x1, -head_w / 2), (length / 2, 0), (x1, head_w / 2),
           (x1, shaft_w / 2), (x0, shaft_w / 2)]
    return ccw(xform(pts, tx=cx, ty=cy, rot=rot))


def pill(cx, cy, length, w, ang, n=10):
    r = w / 2
    h = max(length / 2 - r, 0.0)
    pts = [(h + r * math.cos(a), r * math.sin(a)) for a in [-math.pi / 2 + math.pi * i / n for i in range(n + 1)]]
    pts += [(-h + r * math.cos(a), r * math.sin(a)) for a in [math.pi / 2 + math.pi * i / n for i in range(n + 1)]]
    return ccw(xform(pts, tx=cx, ty=cy, rot=ang))


def chevron(L_, H, T, cx=0.0, cy=0.0, rot=0.0):
    """'>' chevron: arm reach L_ in x, half height H, thickness T (in x)."""
    pts = [(-L_ / 2, H), (-L_ / 2 + T, H), (L_ / 2 + T * 0.0, 0.0), (-L_ / 2 + T, -H), (-L_ / 2, -H), (L_ / 2 - T, 0.0)]
    return ccw(xform(pts, tx=cx, ty=cy, rot=rot))


def resample(pts, step):
    """Even spacing along a polyline; returns list of (point Vector, tangent Vector)."""
    segs = [(Vector(a), Vector(b)) for a, b in zip(pts, pts[1:])]
    total = sum((b - a).length for a, b in segs)
    out, d = [], 0.0
    n = max(int(total / step), 1)
    for k in range(n + 1):
        target = total * k / n
        acc = 0.0
        for a, b in segs:
            l = (b - a).length
            if acc + l >= target - 1e-9:
                t = (target - acc) / l if l > 0 else 0
                out.append((a.lerp(b, t), (b - a).normalized()))
                break
            acc += l
    return out, total


# ---------------------------------------------------------------- 3D builders
def finalize(name, me, mat, smooth_angle=35.0):
    o = bpy.data.objects.new(name, me)
    me.materials.append(mat)
    for p in me.polygons:
        p.use_smooth = True
    if hasattr(me, "use_auto_smooth"):
        me.use_auto_smooth = True
        me.auto_smooth_angle = math.radians(smooth_angle)
    return L.link(o)


def slab(name, loops, z0, depth, bevel, mat, res=4):
    """Extruded, round-bevelled solid from 2D loops (nested loops = holes), bottom at z0."""
    cd = bpy.data.curves.new(name, 'CURVE')
    cd.dimensions = '2D'
    cd.fill_mode = 'BOTH'
    cd.extrude = max(depth / 2 - bevel, 0.0005)
    cd.bevel_depth = bevel
    cd.bevel_resolution = res
    for li, loop in enumerate(loops):
        lp = offset(loop, bevel) if li == 0 else offset(loop, -bevel)
        sp = cd.splines.new('POLY')
        sp.points.add(len(lp) - 1)
        for p, (x, y) in zip(sp.points, lp):
            p.co = (x, y, 0, 1)
        sp.use_cyclic_u = True
    tmp = bpy.data.objects.new(name + "_crv", cd)
    bpy.context.scene.collection.objects.link(tmp)
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(tmp.evaluated_get(dg))
    bpy.data.objects.remove(tmp)
    o = finalize(name, me, mat)
    o.location.z = z0 + depth / 2
    return o


def bordered_plate(name, loop, z0, border_mat, top_mat, border=0.07, base_d=0.14, top_d=0.16, bevel=0.035):
    """Two-tier emblem relief: an enamel border slab with the metal plate on top (old icon's outlined look)."""
    a = slab(name + "_Border", [offset(loop, -border)], z0, base_d, bevel * 0.8, border_mat)
    b = slab(name + "_Top", [loop], z0 + base_d * 0.6, top_d + base_d * 0.4, bevel, top_mat)
    return a, b


def dome_rivet(name, x, y, z0, r, mat):
    return_obj = L.lathe(name, [(0.0, z0 + r * 0.55), (r * 0.5, z0 + r * 0.48), (r * 0.85, z0 + r * 0.3), (r, z0 + r * 0.05), (r, z0), (0.0, z0)], mat, segs=32)
    return_obj.location.x, return_obj.location.y = x, y
    return return_obj


def teardrop_pin(name, x, y, h, R, mat, collar_mat=None, z0=0.0):
    """Map-marker pin standing on its point at (x, y, z0): ball of radius R centred at height h."""
    th = math.acos(min(R / h, 0.99))
    prof = []
    n = 28
    a_end = math.pi - th
    for i in range(n + 1):
        a = a_end * i / n
        prof.append((max(R * math.sin(a), 0.0) if i else 0.0, h + R * math.cos(a)))
    prof += [(R * math.sin(th) * 0.5, (h - R * math.cos(th)) * 0.5), (0.012, 0.01), (0.0, 0.0)]
    o = L.lathe(name, prof, mat, segs=64, smooth=40)
    o.location = (x, y, z0)
    parts = [o]
    if collar_mat:
        t = L.torus(name + "_Collar", R * 1.0, R * 0.09, (x, y, z0 + h), collar_mat)
        parts.append(t)
        cap = L.lathe(name + "_Cap", [(0.0, h + R * 1.06), (R * 0.32, h + R * 1.02), (R * 0.4, h + R * 0.94), (0.0, h + R * 0.9)], collar_mat, segs=48)
        cap.location = (x, y, z0)
        parts.append(cap)
    return parts


def text(name, body, size, loc, mat, extrude=0.06, bevel=0.012, rot=(0, 0, 0)):
    cd = bpy.data.curves.new(name, 'FONT')
    cd.body = body
    if os.path.exists(FONT):
        cd.font = bpy.data.fonts.load(FONT)
    cd.size = size
    cd.extrude = extrude
    cd.bevel_depth = bevel
    cd.bevel_resolution = 3
    cd.align_x = 'CENTER'
    cd.align_y = 'CENTER'
    o = bpy.data.objects.new(name, cd)
    L.link(o)
    o.data.materials.append(mat)
    o.location = loc
    o.rotation_euler = rot
    return o


def dashes(path, step, dash_len, w, z0, depth, mat, name="Dash", skip=None, bevel=0.02):
    """Rounded dash plates along a 2D polyline."""
    samples, _ = resample(path, step)
    out = []
    for i, (p, t) in enumerate(samples):
        if skip and skip(i, len(samples)):
            continue
        ang = math.atan2(t.y, t.x)
        out.append(slab(f"{name}{i}", [pill(p.x, p.y, dash_len, w, ang)], z0, depth, min(bevel, depth * 0.45), mat))
    return out


def tube(name, pts3, r, mat, segs=20):
    """Round tube along a 3D polyline (bevelled poly curve)."""
    cd = bpy.data.curves.new(name, 'CURVE')
    cd.dimensions = '3D'
    cd.bevel_depth = r
    cd.bevel_resolution = 4
    cd.use_fill_caps = True
    sp = cd.splines.new('POLY')
    sp.points.add(len(pts3) - 1)
    for p, v in zip(sp.points, pts3):
        p.co = (v[0], v[1], v[2], 1)
    tmp = bpy.data.objects.new(name + "_crv", cd)
    bpy.context.scene.collection.objects.link(tmp)
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(tmp.evaluated_get(dg))
    bpy.data.objects.remove(tmp)
    return finalize(name, me, mat, 50)


def tilted_top_camera(scale, tilt_deg=14.0, target=(0, 0, 0), dist=14.0):
    """Ortho 'emblem relief' camera: looks down, tilted tilt_deg toward +y so plate thickness shows."""
    t = math.radians(tilt_deg)
    loc = (target[0], target[1] - dist * math.sin(t), target[2] + dist * math.cos(t))
    return L.make_camera("Cam", True, scale, loc, target)


def persp_camera(lens, elev_deg, dist, target=(0, 0, 0), az_deg=0.0):
    """Perspective camera on the -y side, elev_deg above the ground, az_deg swung toward +x."""
    e, a = math.radians(elev_deg), math.radians(az_deg)
    loc = (target[0] + dist * math.cos(e) * math.sin(a), target[1] - dist * math.cos(e) * math.cos(a), target[2] + dist * math.sin(e))
    return L.make_camera("Cam", False, lens, loc, target)
