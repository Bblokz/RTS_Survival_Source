"""Shared parts for the combat command icons (Attack, TargetGround, Stop, Pickup), built 2026-11-29.
Helpers on top of pbr_icon_lib (import after it): curve-extruded bevelled slabs from 2D outlines (holes allowed),
2D outline makers (circle, polygon, X, arrow, chevron), extra materials (enamel, wood along X, soil, dark lens
glass), an orbit camera, a Kar98k rifle and an earth disc. Not a design script: it never calls run().
Create materials only inside the builders (pbr_icon_lib.COLL / MATS exist only once run() has started)."""
import math
import os
import sys
import bpy
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
if ROOT not in sys.path:
    sys.path.insert(0, ROOT)
import pbr_icon_lib as L

RIM_BLUE = (0.72, 0.86, 1.0)   # cool rim (matches the hex, less separation)
RIM = (1.0, 0.86, 0.72)        # warm-neutral rim: the default for these icons, separates better on blue


# ---------------------------------------------------------------- 2D outlines
def area(pts):
    return 0.5 * sum(pts[i][0] * pts[(i + 1) % len(pts)][1] - pts[(i + 1) % len(pts)][0] * pts[i][1]
                     for i in range(len(pts)))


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
        m = n1 + n2
        m = m.normalized() if m.length > 1e-6 else n1
        s = d / max(m.dot(n1), 0.35)
        q = p1 + m * s
        out.append((q.x, q.y))
    return out


def circle(R, n=96, cx=0.0, cy=0.0, rot=0.0):
    return ccw([(cx + R * math.cos(rot + 2 * math.pi * i / n), cy + R * math.sin(rot + 2 * math.pi * i / n))
                for i in range(n)])


def rot2(pts, deg, cx=0.0, cy=0.0):
    a = math.radians(deg)
    c, s = math.cos(a), math.sin(a)
    return [(cx + (x - cx) * c - (y - cy) * s, cy + (x - cx) * s + (y - cy) * c) for x, y in pts]


def xform(pts, sx=1.0, sy=None, tx=0.0, ty=0.0):
    sy = sx if sy is None else sy
    return [(x * sx + tx, y * sy + ty) for x, y in pts]


def x_shape(L_, w, chamfer=0.0):
    """Diagonal cross: a plus sign of half length L_ and half width w turned 45 deg. chamfer cuts the arm ends."""
    p = [(w, w), (L_, w), (L_, -w), (w, -w), (w, -L_), (-w, -L_), (-w, -w), (-L_, -w), (-L_, w), (-w, w),
         (-w, L_), (w, L_)]
    if chamfer > 0:
        q = []
        for x, y in p:
            q.append((x, y))
        p = [(w, w), (L_ - chamfer, w), (L_, w - chamfer), (L_, -w + chamfer), (L_ - chamfer, -w), (w, -w),
             (w, -L_ + chamfer), (w - chamfer, -L_), (-w + chamfer, -L_), (-w, -L_ + chamfer), (-w, -w),
             (-L_ + chamfer, -w), (-L_, -w + chamfer), (-L_, w - chamfer), (-L_ + chamfer, w), (-w, w),
             (-w, L_ - chamfer), (-w + chamfer, L_), (w - chamfer, L_), (w, L_ - chamfer)]
    return ccw(rot2(p, 45.0))


def up_arrow(h, shaft_w, head_w, head_h, y0=0.0):
    """Up arrow, base at y0, tip at y0 + h."""
    s, hw = shaft_w / 2, head_w / 2
    yb = y0 + h - head_h
    return ccw([(-s, y0), (s, y0), (s, yb), (hw, yb), (0.0, y0 + h), (-hw, yb), (-s, yb)])


def chevron(w, h, t, y0=0.0):
    """Upward chevron: outer apex at y0 + h, arm thickness t (measured vertically)."""
    hw = w / 2
    return ccw([(-hw, y0), (0.0, y0 + h - t), (hw, y0), (hw, y0 + t), (0.0, y0 + h), (-hw, y0 + t)])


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
    """Extruded, round-bevelled solid in the XY plane from 2D loops (loops after the first = holes), from z0 up.
    The outline size is kept (the loops are inset by the bevel)."""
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


def cyl(name, r, length, mat, segs=48, bevel=0.0):
    """Cylinder along +Z from z 0 to length (lathe), small chamfer bevel on the ends."""
    b = min(bevel, r * 0.4, length * 0.3)
    prof = [(0.0, length), (r - b, length), (r, length - b), (r, b), (r - b, 0.0), (0.0, 0.0)]
    return L.lathe(name, prof, mat, segs=segs, smooth=40)


def place(o, loc, direction, roll=0.0):
    L.aim(o, Vector(loc), Vector(direction), roll)
    return o


def group(name, parts, loc=(0, 0, 0)):
    e = bpy.data.objects.new(name, None)
    L.link(e)
    for p in parts:
        p.parent = e
    e.location = loc
    return e


def orbit_camera(elev_deg, azim_deg=-90.0, dist=11.0, lens=60.0, target=(0, 0, 0), ortho_scale=None):
    """Camera on a sphere round target: elev 90 = straight down, azim -90 = from -Y (image up = +Y-ish)."""
    e, a = math.radians(elev_deg), math.radians(azim_deg)
    t = Vector(target)
    loc = t + dist * Vector((math.cos(e) * math.cos(a), math.cos(e) * math.sin(a), math.sin(e)))
    if elev_deg > 89.0:
        loc = t + Vector((0, -0.001, dist))
    if ortho_scale:
        return L.make_camera("Cam", True, ortho_scale, tuple(loc), tuple(t))
    return L.make_camera("Cam", False, lens, tuple(loc), tuple(t))


# ---------------------------------------------------------------- materials
def mat_enamel(name, color, rough=0.32, coat=0.8, mottle=0.14):
    m, nt, b = L.new_mat(name)
    n = L.noise(nt, 9.0, 4.0)
    mix = nt.nodes.new("ShaderNodeMixRGB")
    mix.blend_type = 'MULTIPLY'
    mix.inputs["Fac"].default_value = mottle
    mix.inputs["Color1"].default_value = (*color, 1)
    nt.links.new(n.outputs["Color"], mix.inputs["Color2"])
    nt.links.new(mix.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = rough
    L.bsdf_set(b, "Coat Weight", coat)
    L.bsdf_set(b, "Coat Roughness", 0.05)
    L.bsdf_set(b, "Coat IOR", 1.5)
    return m


def mat_worn_enamel(name, color, metal=(0.55, 0.56, 0.58), edge=(0.5, 0.56), wear=0.85, rough=0.38):
    """Painted steel: paint chips off on convex edges (Cycles pointiness) and in a few spots."""
    m, nt, b = L.new_mat(name)
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    pr = nt.nodes.new("ShaderNodeMapRange")
    pr.inputs["From Min"].default_value = edge[0]
    pr.inputs["From Max"].default_value = edge[1]
    nt.links.new(geo.outputs["Pointiness"], pr.inputs["Value"])
    n = L.noise(nt, 12.0, 10.0)
    nr = nt.nodes.new("ShaderNodeMapRange")
    nr.inputs["From Min"].default_value = 0.66
    nr.inputs["From Max"].default_value = 0.71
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
    mix = nt.nodes.new("ShaderNodeMixRGB")
    mix.inputs["Color1"].default_value = (*color, 1)
    mix.inputs["Color2"].default_value = (*metal, 1)
    nt.links.new(sc.outputs["Value"], mix.inputs["Fac"])
    nt.links.new(mix.outputs["Color"], b.inputs["Base Color"])
    nt.links.new(sc.outputs["Value"], b.inputs["Metallic"])
    rr = nt.nodes.new("ShaderNodeMapRange")
    rr.inputs["To Min"].default_value = rough
    rr.inputs["To Max"].default_value = 0.25
    nt.links.new(sc.outputs["Value"], rr.inputs["Value"])
    nt.links.new(rr.outputs["Result"], b.inputs["Roughness"])
    L.bump(nt, b, 0.03, 45.0)
    return m


def mat_wood_x(name="WoodX", color=(0.30, 0.15, 0.06), axis='X'):
    """Oiled walnut/beech with grain running along the object's local X (or Z)."""
    m, nt, b = L.new_mat(name)
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (0.5, 14.0, 14.0) if axis == 'X' else (14.0, 14.0, 0.5)
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
    wave = nt.nodes.new("ShaderNodeTexWave")
    wave.inputs["Scale"].default_value = 2.5
    wave.inputs["Distortion"].default_value = 7.0
    nt.links.new(mp.outputs["Vector"], wave.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (color[0] * 0.5, color[1] * 0.5, color[2] * 0.5, 1)
    ramp.color_ramp.elements[1].color = (*color, 1)
    nt.links.new(wave.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.42
    L.bsdf_set(b, "Coat Weight", 0.25)
    L.bsdf_set(b, "Coat Roughness", 0.2)
    L.bump(nt, b, 0.04, 30.0)
    return m


def mat_soil(name="Soil", color=(0.085, 0.058, 0.036), scorch_r=0.0):
    """Churned earth: dark brown, lumpy clods (two noise scales), rough. scorch_r > 0 blackens a burnt patch of that
    radius (object space) round the origin."""
    m, nt, b = L.new_mat(name)
    n = L.noise(nt, 7.0, 10.0)
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.35
    ramp.color_ramp.elements[0].color = (color[0] * 0.45, color[1] * 0.45, color[2] * 0.45, 1)
    ramp.color_ramp.elements[1].position = 0.7
    ramp.color_ramp.elements[1].color = (color[0] * 1.7, color[1] * 1.6, color[2] * 1.5, 1)
    nt.links.new(n.outputs["Fac"], ramp.inputs["Fac"])
    col = ramp.outputs["Color"]
    if scorch_r > 0:
        tc = nt.nodes.new("ShaderNodeTexCoord")
        ln = nt.nodes.new("ShaderNodeVectorMath")
        ln.operation = 'LENGTH'
        nt.links.new(tc.outputs["Object"], ln.inputs[0])
        n3 = L.noise(nt, 4.0, 4.0)
        add = nt.nodes.new("ShaderNodeMath")
        add.operation = 'MULTIPLY_ADD'
        add.inputs[2].default_value = 0.0
        nt.links.new(n3.outputs["Fac"], add.inputs[0])
        add.inputs[1].default_value = scorch_r * 0.5
        sm = nt.nodes.new("ShaderNodeMath")
        sm.operation = 'ADD'
        nt.links.new(ln.outputs["Value"], sm.inputs[0])
        nt.links.new(add.outputs["Value"], sm.inputs[1])
        mr = nt.nodes.new("ShaderNodeMapRange")
        mr.inputs["From Min"].default_value = scorch_r * 0.7
        mr.inputs["From Max"].default_value = scorch_r * 1.5
        mr.inputs["To Min"].default_value = 0.25
        mr.inputs["To Max"].default_value = 1.0
        nt.links.new(sm.outputs["Value"], mr.inputs["Value"])
        mul = nt.nodes.new("ShaderNodeMixRGB")
        mul.blend_type = 'MULTIPLY'
        mul.inputs["Fac"].default_value = 1.0
        nt.links.new(col, mul.inputs["Color1"])
        nt.links.new(mr.outputs["Result"], mul.inputs["Color2"])
        col = mul.outputs["Color"]
    nt.links.new(col, b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.92
    n2 = L.noise(nt, 22.0, 8.0)
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = 0.6
    bp.inputs["Distance"].default_value = 0.03
    nt.links.new(n2.outputs["Fac"], bp.inputs["Height"])
    nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    return m


def mat_lens(name="Lens"):
    """Coated optical glass seen from the front: near-black amber dielectric with a glossy clear coat."""
    m, nt, b = L.new_mat(name)
    b.inputs["Base Color"].default_value = (0.02, 0.012, 0.004, 1)
    b.inputs["Roughness"].default_value = 0.04
    L.bsdf_set(b, "Coat Weight", 1.0)
    L.bsdf_set(b, "Coat Roughness", 0.0)
    L.bsdf_set(b, "Coat Tint", (1.0, 0.75, 0.45, 1))
    L.bsdf_set(b, "Specular IOR Level", 0.8)
    return m


def mat_leather(name="Leather", color=(0.20, 0.10, 0.045)):
    m, nt, b = L.new_mat(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    L.rough_from_noise(nt, b, 0.45, 0.65, 20.0)
    L.bump(nt, b, 0.08, 120.0)
    return m


# ---------------------------------------------------------------- objects
MM = 0.002   # Kar98k: millimetres to model units (1110 mm rifle = 2.22 units)


def kar98k(prefix, scale=1.0, sling=False):
    """Kar98k lying on its right side, muzzle along +X, top of the rifle +Y, left side (bolt) facing +Z.
    Origin: butt plate heel area at x 0, bore line at y = 15 mm. Sits on z 0. Returns the parent empty."""
    s = MM
    wood = mat_wood_x(prefix + "Wood")
    steel = L.MATS["gunmetal"]
    blued = L.mat_metal(prefix + "Blued", (0.30, 0.31, 0.33), 0.2, 0.34, 0.015)
    T = 44.0   # stock thickness mm
    zc = T / 2 * s
    parts = []
    stock = [(0, -150), (18, -152), (150, -118), (262, -84), (300, -78), (330, -88), (352, -84), (372, -60),
             (392, -42), (470, -36), (700, -30), (930, -26), (985, -24), (985, 2), (800, 4), (470, 3), (440, -2),
             (330, -12), (300, -14), (150, -18), (0, -24)]
    parts.append(slab(prefix + "_Stock", [xform(stock, s)], 0.0, T * s, 9 * s, wood, res=4))
    # upper hand guard (separate darker wood over the barrel)
    hg = [(520, 4), (800, 6), (930, 6), (930, 22), (800, 27), (520, 25)]
    parts.append(slab(prefix + "_Guard", [xform(hg, s)], (T - 30) / 2 * s, 30 * s, 6 * s, wood, res=3))
    # butt plate
    bp = [(-6, -151), (2, -151), (2, -23), (-6, -23)]
    parts.append(slab(prefix + "_ButtPlate", [xform(bp, s)], 2 * s, (T - 4) * s, 2.5 * s, steel, res=2))
    # barrel + receiver along +X
    by = 15 * s
    bar = cyl(prefix + "_Barrel", 9 * s, 650 * s, blued, bevel=1.5 * s)
    place(bar, (460 * s, by, zc), (1, 0, 0))
    parts.append(bar)
    rec = cyl(prefix + "_Receiver", 17 * s, 190 * s, blued, bevel=4 * s)
    place(rec, (290 * s, by, zc), (1, 0, 0))
    parts.append(rec)
    ring = cyl(prefix + "_RecRing", 19 * s, 45 * s, blued, bevel=3 * s)
    place(ring, (430 * s, by, zc), (1, 0, 0))
    parts.append(ring)
    # rear sight base
    rs = L.bar(prefix + "_RearSight", (70 * s, 14 * s, 22 * s), (520 * s, by + 12 * s, zc), blued, bevel=3 * s)
    parts.append(rs)
    # front sight hood at the muzzle
    fs = cyl(prefix + "_Hood", 14 * s, 30 * s, blued, bevel=3 * s)
    place(fs, (1075 * s, by + 2 * s, zc), (1, 0, 0))
    parts.append(fs)
    # bands
    for nm, x, w in (("Band", 640, 18), ("NoseCap", 955, 42)):
        b = L.lathe(prefix + "_" + nm, [(0.0, w * s), (24 * s, w * s), (25 * s, (w - 2) * s), (25 * s, 2 * s),
                                        (24 * s, 0.0), (0.0, 0.0)], steel, segs=48, smooth=40)
        b.scale = (0.9, 1.0, 1.0)
        place(b, (x * s, -2 * s, zc), (1, 0, 0))
        parts.append(b)
    # bolt: body along the receiver, handle sticking out toward +Z and bent down (-Y), with a ball knob
    bolt = cyl(prefix + "_Bolt", 10 * s, 120 * s, L.MATS["steel"], bevel=2 * s)
    place(bolt, (285 * s, by + 4 * s, zc + 6 * s), (1, 0, 0))
    parts.append(bolt)
    stem = cyl(prefix + "_BoltStem", 6 * s, 62 * s, L.MATS["steel"], bevel=1.5 * s)
    place(stem, (300 * s, by, zc + 10 * s), (0.12, -0.55, 0.83))
    parts.append(stem)
    knob = L.lathe(prefix + "_Knob", [(0.0, 13 * s)] + [(12 * s * math.sin(math.pi * i / 10), 12 * s * math.cos(math.pi * i / 10))
                                                      for i in range(1, 10)] + [(0.0, -13 * s)], L.MATS["steel"], segs=32)
    knob.location = (308 * s, by - 34 * s, zc + 62 * s)
    parts.append(knob)
    # trigger guard loop + trigger
    tg = circle(30, 40)
    tg = [(x * 1.25 + 405, y * 0.75 - 62) for x, y in tg]
    tg_in = [(x * 1.0 + 405, y * 0.55 - 66) for x, y in circle(30, 40)]
    parts.append(slab(prefix + "_TrigGuard", [xform(tg, s), xform(tg_in, s)], (T / 2 - 6) * s, 12 * s, 2.5 * s, steel, res=2))
    trig = [(398, -40), (408, -40), (404, -66), (396, -64)]
    parts.append(slab(prefix + "_Trigger", [xform(trig, s)], (T / 2 - 3) * s, 6 * s, 1.5 * s, steel, res=2))
    if sling:
        sl = [(180, -122), (650, -36), (650, -26), (180, -108)]
        parts.append(slab(prefix + "_Sling", [xform(sl, s)], T * s, 3.5 * s, 1.2 * s, mat_leather(prefix + "Leather"), res=2))
    e = group(prefix, parts)
    e.scale = (scale, scale, scale)
    return e


KAR_CENTER = (555 * MM, -60 * MM)   # rough middle of the rifle silhouette in its local XY


def earth_disc(name, R, height, mat, seed=3, crater=0.0, crater_r=0.0, segs=96, rings=32, wobble=0.0):
    """A round clod of earth: a radial grid with a domed, noisy top that falls off at the rim to z 0.
    crater > 0 digs a bowl of radius crater_r with a raised lip in the middle."""
    import random
    rnd = random.Random(seed)
    verts, faces, fr = [(0.0, 0.0, 0.0)], [], [0.0]
    tex = bpy.data.textures.new(name + "_N", 'CLOUDS')
    tex.noise_scale = 0.18
    tex.noise_depth = 4
    for j in range(1, rings + 1):
        r = R * j / rings
        for i in range(segs):
            a = 2 * math.pi * i / segs
            k = 1.0 + wobble * (0.6 * math.sin(3 * a + seed) + 0.4 * math.sin(7 * a + 2 * seed)) * (j / rings) ** 2
            verts.append((r * k * math.cos(a), r * k * math.sin(a), 0.0))
            fr.append(j / rings)
    for i in range(segs):
        faces.append((0, 1 + i, 1 + (i + 1) % segs))
    for j in range(rings - 1):
        a0, b0 = 1 + j * segs, 1 + (j + 1) * segs
        for i in range(segs):
            t = (i + 1) % segs
            faces.append((a0 + i, b0 + i, b0 + t, a0 + t))
    out = []
    for (x, y, _) in verts:
        r = fr[len(out)]
        dome = height * max(0.0, 1 - r ** 2.5) ** 0.6
        if crater > 0 and crater_r > 0:
            q = math.hypot(x, y) / crater_r
            dome -= crater * max(0.0, 1 - q * q)
            dome += crater * 0.45 * math.exp(-((q - 1.1) / 0.28) ** 2)
        out.append((x, y, dome))
    # skirt down to the ground so the rim reads as a solid lump
    me = bpy.data.meshes.new(name)
    me.from_pydata(out, [], faces)
    me.update()
    o = finalize(name, me, mat, 60)
    sub = o.modifiers.new("Sub", 'SUBSURF')
    sub.levels = 1
    sub.render_levels = 1
    d = o.modifiers.new("Disp", 'DISPLACE')
    d.texture = tex
    d.strength = height * 0.6
    d.mid_level = 0.5
    d.texture_coords = 'LOCAL'
    return o


def stones(prefix, n, R, rmin, rmax, mat, seed=5, z=0.0, avoid=0.0):
    import random
    rnd = random.Random(seed)
    out = []
    for i in range(n):
        while True:
            a = rnd.uniform(0, 2 * math.pi)
            d = R * math.sqrt(rnd.uniform(0, 1))
            if d >= avoid:
                break
        r = rnd.uniform(rmin, rmax)
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=r, location=(d * math.cos(a), d * math.sin(a), z + r * 0.4))
        o = bpy.context.active_object
        L.rehome(o)
        o.name = f"{prefix}{i}"
        o.scale = (rnd.uniform(0.8, 1.3), rnd.uniform(0.7, 1.1), rnd.uniform(0.45, 0.7))
        o.rotation_euler = (0, 0, rnd.uniform(0, 6.28))
        o.data.materials.append(mat)
        out.append(o)
    return out


def knurled(R, depth, teeth=120):
    pts = []
    for i in range(teeth * 2):
        a = 2 * math.pi * i / (teeth * 2)
        rr = R if i % 2 == 0 else R - depth
        pts.append((rr * math.cos(a), rr * math.sin(a)))
    return ccw(pts)


def mat_stripes(name, c1, c2, period=0.5, axis='Z'):
    """Painted pole with hard colour bands along the object's local axis (period = one c1 + one c2 band)."""
    m, nt, b = L.new_mat(name)
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Object"], sep.inputs["Vector"])
    mul = nt.nodes.new("ShaderNodeMath")
    mul.operation = 'MULTIPLY'
    mul.inputs[1].default_value = 1.0 / period
    nt.links.new(sep.outputs[axis], mul.inputs[0])
    fr = nt.nodes.new("ShaderNodeMath")
    fr.operation = 'FRACT'
    nt.links.new(mul.outputs["Value"], fr.inputs[0])
    gt = nt.nodes.new("ShaderNodeMath")
    gt.operation = 'GREATER_THAN'
    gt.inputs[1].default_value = 0.5
    nt.links.new(fr.outputs["Value"], gt.inputs[0])
    mix = nt.nodes.new("ShaderNodeMixRGB")
    mix.inputs["Color1"].default_value = (*c1, 1)
    mix.inputs["Color2"].default_value = (*c2, 1)
    nt.links.new(gt.outputs["Value"], mix.inputs["Fac"])
    nt.links.new(mix.outputs["Color"], b.inputs["Base Color"])
    L.rough_from_noise(nt, b, 0.35, 0.55, 12.0)
    L.bsdf_set(b, "Coat Weight", 0.3)
    L.bump(nt, b, 0.03, 50.0)
    return m


def dashed_arc(prefix, p0, p1, p2, n, mat, skip=None, r=0.05, half=0.1):
    """Orange dashes along a quadratic bezier p0-p1-p2. skip(t) -> True leaves that dash out."""
    out = []
    for i in range(n):
        t = (i + 0.5) / n
        if skip and skip(t):
            continue
        pnt = L.quad_point(p0, p1, p2, t)
        tan = L.quad_tangent(p0, p1, p2, t)
        d = L.lathe(f"{prefix}{i}", [(0.0, half), (r * 0.9, half * 0.8), (r, -half * 0.8), (0.0, -half)], mat, segs=16, smooth=80)
        d.visible_shadow = False
        L.aim(d, pnt, tan)
        out.append(d)
    return out
