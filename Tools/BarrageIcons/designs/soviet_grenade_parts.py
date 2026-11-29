"""Shared parts for the Soviet grenade icons (F1Grenade, RG42Grenade, RGD33Grenade), built 2026-11-29.
Helpers on top of pbr_icon_lib (import after it): painted cast/sheet materials with edge wear from Cycles
pointiness, a parametric lathe with a radius function r(theta, z) for grooved bodies (F-1 pineapple grid, RGD-33
diamond sleeve), a rectangular strip sweep (fuze lever) and the UZRG fuze. Not a design script: it never calls run().
Create materials only inside the builders (pbr_icon_lib.COLL / MATS exist only once run() has started)."""
import math
import bpy
from mathutils import Vector
import pbr_icon_lib as L

SOVIET_OLIVE = (0.13, 0.19, 0.07)
SOVIET_DARK = (0.07, 0.12, 0.05)


def mat_worn_paint(name, color, rough=(0.42, 0.6), wear=0.55, edge=(0.52, 0.6), bump_str=0.06, bump_scale=55.0,
                   metal=(0.5, 0.5, 0.52)):
    """Painted metal; paint chips off on sharp convex edges (pointiness) and in a few noise spots."""
    m, nt, b = L.new_mat(name)
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    pr = nt.nodes.new("ShaderNodeMapRange")
    pr.inputs["From Min"].default_value = edge[0]
    pr.inputs["From Max"].default_value = edge[1]
    nt.links.new(geo.outputs["Pointiness"], pr.inputs["Value"])
    n = L.noise(nt, 11.0, 10.0)
    nr = nt.nodes.new("ShaderNodeMapRange")
    nr.inputs["From Min"].default_value = 0.64
    nr.inputs["From Max"].default_value = 0.7
    nt.links.new(n.outputs["Fac"], nr.inputs["Value"])
    mx = nt.nodes.new("ShaderNodeMath")
    mx.operation = 'MAXIMUM'
    nt.links.new(pr.outputs["Result"], mx.inputs[0])
    nt.links.new(nr.outputs["Result"], mx.inputs[1])
    sc = nt.nodes.new("ShaderNodeMath")
    sc.operation = 'MULTIPLY'
    sc.use_clamp = True
    sc.inputs[1].default_value = wear
    nt.links.new(mx.outputs["Value"], sc.inputs[0])
    # slight value variation in the paint itself
    n2 = L.noise(nt, 4.0, 4.0)
    vr = nt.nodes.new("ShaderNodeMapRange")
    vr.inputs["To Min"].default_value = 0.85
    vr.inputs["To Max"].default_value = 1.12
    nt.links.new(n2.outputs["Fac"], vr.inputs["Value"])
    pc = nt.nodes.new("ShaderNodeMixRGB")
    pc.blend_type = 'MULTIPLY'
    pc.inputs["Fac"].default_value = 1.0
    pc.inputs["Color1"].default_value = (*color, 1)
    nt.links.new(vr.outputs["Result"], pc.inputs["Color2"])
    mix = nt.nodes.new("ShaderNodeMixRGB")
    nt.links.new(pc.outputs["Color"], mix.inputs["Color1"])
    mix.inputs["Color2"].default_value = (*metal, 1)
    nt.links.new(sc.outputs["Value"], mix.inputs["Fac"])
    nt.links.new(mix.outputs["Color"], b.inputs["Base Color"])
    nt.links.new(sc.outputs["Value"], b.inputs["Metallic"])
    L.rough_from_noise(nt, b, rough[0], rough[1], 9.0)
    L.bump(nt, b, bump_str, bump_scale)
    return m


def param_lathe(name, z0, z1, radius_fn, mat, segs=256, rings=200, cap_bottom=None, cap_top=None):
    """Surface of revolution with a radius r(theta, z) for z in [z0, z1], closed by poles at cap_bottom / cap_top
    (z of the pole, None = open)."""
    verts, faces = [], []
    for j in range(rings + 1):
        z = z0 + (z1 - z0) * j / rings
        for s in range(segs):
            a = 2 * math.pi * s / segs
            r = radius_fn(a, z)
            verts.append((r * math.cos(a), r * math.sin(a), z))
    for j in range(rings):
        for s in range(segs):
            t = (s + 1) % segs
            a0, a1 = j * segs + s, j * segs + t
            faces.append((a0, a1, a1 + segs, a0 + segs))
    if cap_bottom is not None:
        p = len(verts)
        verts.append((0, 0, cap_bottom))
        for s in range(segs):
            faces.append((p, (s + 1) % segs, s))
    if cap_top is not None:
        p = len(verts)
        verts.append((0, 0, cap_top))
        base = rings * segs
        for s in range(segs):
            faces.append((p, base + s, base + (s + 1) % segs))
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.validate()
    me.update()
    if L._inward(me):
        me.flip_normals()
    me.materials.append(mat)
    for p in me.polygons:
        p.use_smooth = True
    return L.link(bpy.data.objects.new(name, me))


def smoothstep(e0, e1, x):
    t = min(max((x - e0) / (e1 - e0), 0.0), 1.0)
    return t * t * (3 - 2 * t)


def sweep(name, pts, side, width, thick, mat):
    """Rectangular strip along the polyline pts; width runs along the fixed vector side, thickness along
    tangent x side."""
    side = Vector(side).normalized()
    pts = [Vector(p) for p in pts]
    verts, faces = [], []
    n = len(pts)
    for i, p in enumerate(pts):
        tan = (pts[min(i + 1, n - 1)] - pts[max(i - 1, 0)]).normalized()
        nrm = tan.cross(side).normalized()
        for dw, dt in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            verts.append(tuple(p + side * dw * width / 2 + nrm * dt * thick / 2))
    for i in range(n - 1):
        for k in range(4):
            a, b2 = i * 4 + k, i * 4 + (k + 1) % 4
            faces.append((a, b2, b2 + 4, a + 4))
    faces.append((0, 3, 2, 1))
    e = (n - 1) * 4
    faces.append((e, e + 1, e + 2, e + 3))
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.validate()
    me.update()
    me.materials.append(mat)
    o = L.link(bpy.data.objects.new(name, me))
    bv = o.modifiers.new("Bevel", 'BEVEL')
    bv.width = thick * 0.35
    bv.segments = 2
    for p in me.polygons:
        p.use_smooth = True
    return o


def uzrg(prefix, z0, lever_path, fuze_mat, lever_mat, ring_mat, scale=1.0):
    """UZRG fuze standing on z0 along +Z (threaded collar, tube body, striker cap), the spoon lever on +X that runs
    over the cap and down lever_path [(x, z), ...] along the grenade body, and the pull ring on -X with its plane
    in local XY (faces the camera in throw_scene). Returns the parts."""
    k = scale
    parts = []
    parts.append(L.lathe(prefix + "_FzCollar", [(0.0, z0 + 0.07 * k), (0.2 * k, z0 + 0.07 * k), (0.215 * k, z0 + 0.05 * k),
                                                (0.215 * k, z0), (0.0, z0)], fuze_mat, smooth=60))
    zt = z0 + 0.36 * k
    parts.append(L.lathe(prefix + "_FzBody", [(0.0, zt + 0.06 * k), (0.07 * k, zt + 0.06 * k), (0.115 * k, zt + 0.03 * k),
                                              (0.13 * k, zt), (0.13 * k, z0 + 0.12 * k), (0.15 * k, z0 + 0.1 * k),
                                              (0.15 * k, z0 + 0.06 * k), (0.0, z0 + 0.06 * k)], fuze_mat, smooth=50))
    # lever: hooked over the striker cap, down the fuze tube, then along the body
    lt = zt + 0.1 * k
    pts = [(-0.06 * k, 0, lt - 0.03 * k), (0.0, 0, lt), (0.1 * k, 0, lt), (0.16 * k, 0, lt - 0.04 * k),
           (0.185 * k, 0, zt - 0.06 * k), (0.2 * k, 0, z0 + 0.14 * k)]
    pts += [(x, 0, z) for x, z in lever_path]
    parts.append(sweep(prefix + "_Lever", pts, (0, 1, 0), 0.17 * k, 0.03 * k, lever_mat))
    # lever ears either side of the fuze tube with the pin through them
    for sgn in (-1, 1):
        parts.append(L.bar(f"{prefix}_Ear{sgn}", (0.2 * k, 0.025 * k, 0.12 * k), (0.06 * k, sgn * 0.145 * k, zt - 0.1 * k),
                           lever_mat, bevel=0.006 * k))
    zp = zt - 0.1 * k
    pin = L.lathe(prefix + "_Pin", [(0.0, 0.18 * k), (0.022 * k, 0.18 * k), (0.022 * k, -0.18 * k), (0.0, -0.18 * k)],
                  ring_mat, segs=24, smooth=60)
    pin.rotation_euler = (math.radians(90), 0, 0)
    pin.location = (0.0, 0, zp)
    parts.append(pin)
    # pin leg out to -X and the ring hanging from it
    leg = L.lathe(prefix + "_PinLeg", [(0.0, 0.0), (0.024 * k, 0.0), (0.024 * k, 0.17 * k), (0.0, 0.17 * k)],
                  ring_mat, segs=24, smooth=60)
    leg.rotation_euler = (0, math.radians(-90), 0)
    leg.location = (-0.0, -0.17 * k, zp)
    parts.append(leg)
    R = 0.23 * k
    ring = L.torus(prefix + "_Ring", R, 0.036 * k, (-0.17 * k - R * 0.92, -0.17 * k, zp - R * 0.35), ring_mat,
                   rot=(0, 0, 0))
    ring.rotation_euler = (math.radians(12), math.radians(-18), 0)
    parts.append(ring)
    return parts
