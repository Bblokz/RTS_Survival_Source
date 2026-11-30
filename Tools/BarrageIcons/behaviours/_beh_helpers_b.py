"""Shared helpers for the behaviour-icon designs 7-12 (BeingResupplied .. EngineOverclocking).
Ported from MissionObjectivePlates/build_emblems_blender.py (star/offset/slab/faceted, enamel/gold/glass mats) plus a
few extra materials and primitives. Everything links through pbr_icon_lib.COLL, so only call these inside build()."""
import math
import bpy
from mathutils import Vector
import pbr_icon_lib as L


# ---------------------------------------------------------------- materials
def mat_enamel(name, top, bottom, rough=0.4):
    m, nt, b = L.new_mat(name)
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (*bottom, 1)
    ramp.color_ramp.elements[1].color = (*top, 1)
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"])
    nt.links.new(sep.outputs["Y"], ramp.inputs["Fac"])
    n = L.noise(nt, 9.0, 4.0)
    mix = nt.nodes.new("ShaderNodeMixRGB")
    mix.blend_type = 'MULTIPLY'
    mix.inputs["Fac"].default_value = 0.12
    nt.links.new(ramp.outputs["Color"], mix.inputs["Color1"])
    nt.links.new(n.outputs["Color"], mix.inputs["Color2"])
    nt.links.new(mix.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = rough
    L.bsdf_set(b, "Coat Weight", 0.7)
    L.bsdf_set(b, "Coat Roughness", 0.04)
    L.bsdf_set(b, "Coat IOR", 1.5)
    return m


def mat_gold():
    return L.mat_metal("Gold", (1.0, 0.76, 0.33), 0.08, 0.2)


def mat_glass(name, tint=(1, 1, 1), alpha=0.12):
    """Fake glass: mostly transparent with a hard glossy coat (no transmission noise, casts no shadow)."""
    m, nt, b = L.new_mat(name)
    b.inputs["Base Color"].default_value = (*tint, 1)
    b.inputs["Roughness"].default_value = 0.02
    b.inputs["Alpha"].default_value = alpha
    L.bsdf_set(b, "Coat Weight", 1.0)
    L.bsdf_set(b, "Coat Roughness", 0.0)
    m.blend_method = 'BLEND'
    return m


def mat_wood(name, base=(0.36, 0.2, 0.09), dark=(0.16, 0.08, 0.035)):
    m, nt, b = L.new_mat(name)
    tc = nt.nodes.new("ShaderNodeTexCoord")
    wave = nt.nodes.new("ShaderNodeTexWave")
    wave.wave_type = 'BANDS'
    wave.bands_direction = 'X'
    wave.inputs["Scale"].default_value = 3.0
    wave.inputs["Distortion"].default_value = 6.0
    wave.inputs["Detail"].default_value = 3.0
    wave.inputs["Detail Scale"].default_value = 1.5
    nt.links.new(tc.outputs["Object"], wave.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (*dark, 1)
    ramp.color_ramp.elements[1].color = (*base, 1)
    nt.links.new(wave.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.62
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = 0.15
    nt.links.new(wave.outputs["Fac"], bp.inputs["Height"])
    nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    return m


def mat_hot_metal(name, axis="Z", lo=0.55, hi=0.95, base=(0.62, 0.63, 0.66), hot=(1.0, 0.32, 0.04), strength=4.0,
                  white=(1.0, 0.75, 0.35)):
    """Steel that glows toward the +axis end (Generated coordinate lo..hi -> cold..hot)."""
    m, nt, b = L.new_mat(name)
    b.inputs["Base Color"].default_value = (*base, 1)
    b.inputs["Metallic"].default_value = 1.0
    L.rough_from_noise(nt, b, 0.25, 0.45)
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"])
    nz = L.noise(nt, 6.0, 4.0)
    add = nt.nodes.new("ShaderNodeMath"); add.operation = 'MULTIPLY_ADD'
    add.inputs[1].default_value = 0.12
    nt.links.new(nz.outputs["Fac"], add.inputs[0])
    nt.links.new(sep.outputs[axis], add.inputs[2])
    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["From Min"].default_value = lo
    mr.inputs["From Max"].default_value = hi
    nt.links.new(add.outputs["Value"], mr.inputs["Value"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (0, 0, 0, 1)
    e = ramp.color_ramp.elements.new(0.45)
    e.color = (hot[0] * 0.35, hot[1] * 0.2, hot[2] * 0.1, 1)
    e2 = ramp.color_ramp.elements.new(0.8)
    e2.color = (*hot, 1)
    ramp.color_ramp.elements[-1].color = (*white, 1)
    nt.links.new(mr.outputs["Result"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Emission Color"])
    b.inputs["Emission Strength"].default_value = strength
    return m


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
        e1, e2 = (p1 - p0).normalized(), (p2 - p1).normalized()
        n1, n2 = Vector((-e1.y, e1.x)), Vector((-e2.y, e2.x))
        m = (n1 + n2)
        m = m.normalized() if m.length > 1e-6 else n1
        s = d / max(m.dot(n1), 0.35)
        q = p1 + m * s
        out.append((q.x, q.y))
    return out


def star(R, r, n=5, rot=90.0, cx=0.0, cy=0.0):
    pts = []
    for i in range(2 * n):
        a = math.radians(rot) + math.pi * i / n
        rad = R if i % 2 == 0 else r
        pts.append((cx + rad * math.cos(a), cy + rad * math.sin(a)))
    return ccw(pts)


def circle(R, n=96, cx=0.0, cy=0.0):
    return ccw([(cx + R * math.cos(2 * math.pi * i / n), cy + R * math.sin(2 * math.pi * i / n)) for i in range(n)])


def knurled(R, depth, teeth=72):
    pts = []
    for i in range(teeth * 2):
        a = 2 * math.pi * i / (teeth * 2)
        rr = R if i % 2 == 0 else R - depth
        pts.append((rr * math.cos(a), rr * math.sin(a)))
    return ccw(pts)


def plus(arm, half):
    """Plus sign outline, arm = half length, half = half width of the bars."""
    a, h = arm, half
    return ccw([(-h, -a), (h, -a), (h, -h), (a, -h), (a, h), (h, h), (h, a), (-h, a), (-h, h), (-a, h), (-a, -h), (-h, -h)])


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
    """Extruded, round-bevelled solid from 2D loops (nested loops = holes), bottom at z0. Mesh is centred on its origin
    in Z; object location.z = z0 + depth/2."""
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


def faceted(name, outline, z0, wall, apex_h, mat, apex=(0.0, 0.0), bevel=0.012, back_h=0.0):
    """Pyramid-faceted relief (star / diamond): wall then facets to a single apex. back_h > 0 adds a mirrored pyramid
    on the underside so the piece reads as a solid floating gem from any angle."""
    outline = ccw(outline)
    n = len(outline)
    verts = [(x, y, z0) for x, y in outline] + [(x, y, z0 + wall) for x, y in outline] + [(apex[0], apex[1], z0 + wall + apex_h)]
    faces = []
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n + j, n + i))
        faces.append((n + i, n + j, 2 * n))
    if back_h > 0:
        verts.append((apex[0], apex[1], z0 - back_h))
        for i in range(n):
            j = (i + 1) % n
            faces.append((j, i, 2 * n + 1))
    else:
        faces.append(tuple(reversed(range(n))))
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    o = bpy.data.objects.new(name, me)
    me.materials.append(mat)
    L.link(o)
    if bevel > 0:
        m = o.modifiers.new("Bevel", 'BEVEL')
        m.width = bevel
        m.segments = 3
        m.limit_method = 'ANGLE'
        m.angle_limit = math.radians(20)
        m.use_clamp_overlap = True
    return o


def gold_star(name, R, mat, loc=(0, 0, 0), rot=(0, 0, 0), thick=None):
    """Floating double-sided faceted star centred on its origin, face on local +Z."""
    t = R * 0.12 if thick is None else thick
    o = faceted(name, star(R, R * 0.42), -t / 2, t, R * 0.32, mat, back_h=R * 0.18, bevel=R * 0.02)
    o.location = loc
    o.rotation_euler = rot
    return o


def cyl(name, r, h, loc, mat, rot=(0, 0, 0), verts=48, bevel=0.0):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=h, location=loc, rotation=rot)
    o = bpy.context.active_object
    L.rehome(o)
    o.name = name
    o.data.materials.append(mat)
    bpy.ops.object.shade_smooth()
    if hasattr(o.data, "use_auto_smooth"):
        o.data.use_auto_smooth = True
        o.data.auto_smooth_angle = math.radians(40)
    if bevel > 0:
        m = o.modifiers.new("Bevel", 'BEVEL')
        m.width = bevel
        m.segments = 3
        m.limit_method = 'ANGLE'
    return o


def sphere(name, r, loc, mat, segs=48):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=segs, ring_count=segs // 2, radius=r, location=loc)
    o = bpy.context.active_object
    L.rehome(o)
    o.name = name
    o.data.materials.append(mat)
    bpy.ops.object.shade_smooth()
    return o


def box(name, size, loc, mat, rot=(0, 0, 0), bevel=0.02):
    """Bevelled box with the bevel applied in true size (unlike L.bar, whose bevel skews with object scale)."""
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc, rotation=rot)
    o = bpy.context.active_object
    L.rehome(o)
    o.name = name
    o.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    o.data.materials.append(mat)
    if bevel > 0:
        m = o.modifiers.new("Bevel", 'BEVEL')
        m.width = bevel
        m.segments = 3
    return o


def tube(name, pts, radius, mat, cyclic=False, res=2):
    """Polyline curve with a round bevel (wires, arcs, lightning)."""
    cd = bpy.data.curves.new(name, 'CURVE')
    cd.dimensions = '3D'
    cd.bevel_depth = radius
    cd.bevel_resolution = res
    cd.fill_mode = 'FULL'
    sp = cd.splines.new('POLY')
    sp.points.add(len(pts) - 1)
    for p, (x, y, z) in zip(sp.points, pts):
        p.co = (x, y, z, 1)
    sp.use_cyclic_u = cyclic
    o = bpy.data.objects.new(name, cd)
    cd.materials.append(mat)
    return L.link(o)


def arc_pts(R, a0, a1, n=48, z=0.0):
    return [(R * math.cos(a0 + (a1 - a0) * i / n), R * math.sin(a0 + (a1 - a0) * i / n), z) for i in range(n + 1)]


def parent_all(parent, objs):
    for o in objs:
        o.parent = parent


def empty(name, loc=(0, 0, 0), rot=(0, 0, 0)):
    e = L.link(bpy.data.objects.new(name, None))
    e.location = loc
    e.rotation_euler = rot
    return e


# ---------------------------------------------------------------- rounds
def stubby_shell(prefix, r=0.24, length=1.0, paint="fieldgrey", band="yellow"):
    """Fat, short 15 cm sIG-style HE shell, nose on +Z, base at z 0: boat tail, two copper driving bands, yellow band on
    the shoulder, heavy brass fuze with a steel cap. length = fuze tip height."""
    t = length
    k = r / 0.195
    parent = L.link(bpy.data.objects.new(prefix, None))
    parts = []
    nose0, nose1 = t * 0.5, t - 0.17 * k
    nose = L.ogive(r, nose0, nose1, 0.07 * k, n=18)
    prof = [(0.0, nose1 + 0.002)] + [(rr, z) for rr, z in reversed(nose)]
    prof += [(r, 0.2 * k), (r * 0.985, 0.19 * k), (r * 0.985, 0.06 * k), (r * 0.93, 0.025 * k), (r * 0.86, 0.01), (0.0, 0.008)]
    parts.append(L.lathe(prefix + "_Body", prof, L.MATS[paint]))
    f0 = nose1 - 0.02 * k
    parts.append(L.lathe(prefix + "_Fuze", [(0.078 * k, f0), (0.082 * k, f0 + 0.015 * k), (0.082 * k, f0 + 0.04 * k),
                                            (0.072 * k, f0 + 0.045 * k), (0.066 * k, f0 + 0.085 * k), (0.054 * k, f0 + 0.13 * k),
                                            (0.0, f0 + 0.13 * k)], L.MATS["brass"], smooth=40))
    c0 = f0 + 0.125 * k
    parts.append(L.lathe(prefix + "_FuzeCap", [(0.0, c0 + 0.06 * k), (0.02 * k, c0 + 0.056 * k), (0.038 * k, c0 + 0.042 * k),
                                               (0.05 * k, c0 + 0.02 * k), (0.054 * k, c0), (0.0, c0)], L.MATS["steel"]))
    if band:
        b0, b1 = nose0 - 0.03 * t, nose0 + 0.06 * t
        def rad(z):
            for (ra, za), (rb_, zb) in zip(prof, prof[1:]):
                if zb <= z <= za:
                    return ra + (rb_ - ra) * (za - z) / max(za - zb, 1e-6)
            return r
        zs = [b1 - (b1 - b0) * i / 8 for i in range(9)]
        bp = [(rad(z) * 1.008, z) for z in zs] + [(rad(b0) * 0.9, b0), (rad(b1) * 0.9, b1), (rad(b1) * 1.008, b1)]
        parts.append(L.lathe(prefix + "_Band", bp, L.MATS[band], smooth=80))
    for i, (z0, z1) in enumerate([(0.15 * k, 0.185 * k), (0.085 * k, 0.12 * k)]):
        parts.append(L.lathe(f"{prefix}_Drive{i}", [(r, z1 + 0.006), (r * 1.05, z1), (r * 1.05, z0), (r, z0 - 0.006),
                                                     (r * 0.9, z0 - 0.006), (r * 0.9, z1 + 0.006)], L.MATS["copper"], smooth=60))
    parent_all(parent, parts)
    return parent


def key_light(loc, energy, size=2.0, color=(1.0, 0.96, 0.9), target=(0, 0, 0.5)):
    return L.add_area("Key2", loc, energy, size, color, target)


# ---------------------------------------------------------------- helmet
def helmet(prefix, mat, R=0.72, Hd=0.56, dent=None, rivet_mat=None):
    """Generic WWII-style dome helmet (no insignia): domed shell, slightly flared rolled brim, inner shell. Opening down,
    crown on +Z, brim at z ~0. dent = (direction xyz, radius, depth) pushes a dent into the shell. Returns parent."""
    parent = L.link(bpy.data.objects.new(prefix, None))
    n = 22
    prof = []
    for i in range(n + 1):
        th = (math.pi / 2) * i / n
        prof.append((R * math.sin(th) ** 0.92, 0.1 + Hd * math.cos(th) ** 1.1))
    prof[0] = (0.0, prof[0][1])
    prof += [(R + 0.06, 0.035), (R + 0.12, 0.0), (R + 0.125, -0.025), (R + 0.09, -0.03), (R - 0.02, 0.05)]
    Ri, Hi = R - 0.045, Hd - 0.045
    for i in reversed(range(n + 1)):
        th = (math.pi / 2) * i / n
        prof.append((Ri * math.sin(th) ** 0.92, 0.1 + Hi * math.cos(th) ** 1.1))
    prof[-1] = (0.0, prof[-1][1])
    shell_o = L.lathe(prefix + "_Shell", prof, mat, segs=96, smooth=50)
    if dent:
        d, rad, depth = Vector(dent[0]).normalized(), dent[1], dent[2]
        c = Vector((0, 0, 0.1))
        for v in shell_o.data.vertices:
            p = v.co - c
            if p.length < 1e-6:
                continue
            ang = p.normalized().angle(d)
            dist = ang * p.length
            if dist < rad * 2.5:
                f = math.exp(-(dist / rad) ** 2) * depth
                v.co = v.co - p.normalized() * f
        shell_o.data.update()
    parts = [shell_o]
    if rivet_mat:
        for sx in (-1, 1):
            r = sphere(f"{prefix}_Rivet{sx}", 0.045, (sx * (R + 0.005), 0, 0.2), rivet_mat, segs=16)
            r.scale.x = 0.5
            parts.append(r)
    parent_all(parent, parts)
    return parent


def exposure(ev):
    bpy.context.scene.view_settings.exposure = ev


def mat_plain_paint(name, color, lo=0.42, hi=0.62):
    """Matte painted steel without the bright wear flecks of L.mat_paint (they read as noise on small subjects)."""
    m, nt, b = L.new_mat(name)
    n = L.noise(nt, 5.0, 6.0)
    mix = nt.nodes.new("ShaderNodeMixRGB")
    mix.blend_type = 'MULTIPLY'
    mix.inputs["Fac"].default_value = 0.25
    mix.inputs["Color1"].default_value = (*color, 1)
    nt.links.new(n.outputs["Color"], mix.inputs["Color2"])
    nt.links.new(mix.outputs["Color"], b.inputs["Base Color"])
    L.rough_from_noise(nt, b, lo, hi, 9.0)
    L.bump(nt, b, 0.04, 40.0)
    return m
