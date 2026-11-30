"""Shared parts for the BackToBase / FallBackToHQ / EnterCargo / ExitCargo command icons (blue hex).
Import after pbr_icon_lib; call extra_mats() first thing inside build() (L.MATS / L.COLL only exist there).
Coordinates: icons lying on z=0 are seen from the near-top-down camera (screen up = +Y)."""
import bpy, math
from mathutils import Vector, Matrix
import pbr_icon_lib as L

RIM_BLUE = (0.62, 0.8, 1.0)      # cool rim to sit with the blue hex (pass to L.run)
FONT = r"C:/Windows/Fonts/arialbd.ttf"


# ---------------------------------------------------------------- materials
def extra_mats():
    M = L.MATS
    M["cream"] = L.mat_paint("Cream", (0.72, 0.66, 0.5), 0.35, 0.5)
    M["greypaint"] = L.mat_paint("GreyPaint", (0.24, 0.25, 0.24), 0.35, 0.5)
    M["planealu"] = L.mat_metal("PlaneAlu", (0.42, 0.43, 0.45), 0.32, 0.46, 0.015)
    M["planegrey"] = L.mat_paint("PlaneGrey", (0.13, 0.14, 0.135), 0.32, 0.48)
    M["white"] = L.mat_paint("WhitePaint", (0.62, 0.62, 0.58), 0.4, 0.55)
    M["corrugated"] = corrugated_mat()
    M["darkgrey"] = L.mat_paint("DarkGreyPaint", (0.1, 0.105, 0.1), 0.35, 0.5)
    M["olive2"] = L.mat_paint("Olive2", (0.2, 0.19, 0.1), 0.4, 0.55)
    M["dark"] = L.mat_metal("Interior", (0.02, 0.02, 0.022), 0.6, 0.8, 0.0)
    M["canvas"] = canvas_mat()
    M["glass"] = glass_mat()
    M["rubber"] = L.mat_metal("Rubber", (0.03, 0.03, 0.03), 0.75, 0.9, 0.0)
    M["rubber"].node_tree.nodes["Principled BSDF"].inputs["Metallic"].default_value = 0.0
    M["concrete"] = concrete_mat()
    M["emit_orange2"] = L.mat_emit("EmitOrange2", (1.0, 0.42, 0.06), 2.2)
    return M


def canvas_mat():
    m, nt, b = L.new_mat("Canvas")
    b.inputs["Base Color"].default_value = (0.2, 0.19, 0.11, 1)
    b.inputs["Roughness"].default_value = 0.85
    L.bump(nt, b, 0.12, 25.0)
    return m


def corrugated_mat():
    """Olive painted corrugated sheet: wave bump along local X."""
    m, nt, b = L.new_mat("Corrugated")
    b.inputs["Base Color"].default_value = (0.13, 0.13, 0.08, 1)
    b.inputs["Metallic"].default_value = 0.35
    L.rough_from_noise(nt, b, 0.4, 0.6, 10.0)
    tc = nt.nodes.new("ShaderNodeTexCoord")
    wave = nt.nodes.new("ShaderNodeTexWave")
    wave.wave_profile = 'SIN'
    wave.bands_direction = 'Z'
    wave.inputs["Scale"].default_value = 9.0
    nt.links.new(tc.outputs["Object"], wave.inputs["Vector"])
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = 0.6
    bp.inputs["Distance"].default_value = 0.05
    nt.links.new(wave.outputs["Fac"], bp.inputs["Height"])
    nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    return m


def concrete_mat():
    m, nt, b = L.new_mat("Concrete")
    n = L.noise(nt, 30.0, 8.0)
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (0.2, 0.2, 0.19, 1)
    ramp.color_ramp.elements[1].color = (0.36, 0.35, 0.33, 1)
    nt.links.new(n.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.8
    L.bump(nt, b, 0.15, 50.0)
    return m


def glass_mat():
    m, nt, b = L.new_mat("CanopyGlass")
    b.inputs["Base Color"].default_value = (0.05, 0.06, 0.07, 1)
    b.inputs["Metallic"].default_value = 0.6
    b.inputs["Roughness"].default_value = 0.06
    return m


# ---------------------------------------------------------------- 2D outlines
def arc(cx, cy, r, a0, a1, n=48):
    return [(cx + r * math.cos(a0 + (a1 - a0) * i / n), cy + r * math.sin(a0 + (a1 - a0) * i / n)) for i in range(n + 1)]


def curved_arrow(cx, cy, R, width, a0, a1, head_len, head_w, n=48):
    """Arc arrow from angle a0 to a1 (radians, ccw if a1 > a0); the head starts at a1 and points along the tangent."""
    sgn = 1.0 if a1 > a0 else -1.0
    outer = arc(cx, cy, R + width / 2, a0, a1, n)
    inner = arc(cx, cy, R - width / 2, a1, a0, n)
    c, s = math.cos(a1), math.sin(a1)
    radial = Vector((c, s))
    tang = Vector((-s, c)) * sgn
    base = Vector((cx, cy)) + radial * R
    tip = base + tang * head_len
    # slight sweep-back of the barbs for a forged look
    ho = base + radial * (head_w / 2) - tang * head_len * 0.12
    hi = base - radial * (head_w / 2) - tang * head_len * 0.12
    head = [tuple(ho), tuple(tip), tuple(hi)]
    return outer + head + inner


def straight_arrow(x0, y0, x1, y1, width, head_len, head_w):
    d = Vector((x1 - x0, y1 - y0))
    L_ = d.length
    d.normalize()
    nrm = Vector((-d.y, d.x))
    p0 = Vector((x0, y0))
    hb = p0 + d * (L_ - head_len)
    pts = [p0 + nrm * width / 2, hb + nrm * width / 2, hb + nrm * head_w / 2 - d * head_len * 0.1, p0 + d * L_,
           hb - nrm * head_w / 2 - d * head_len * 0.1, hb - nrm * width / 2, p0 - nrm * width / 2]
    return [tuple(p) for p in pts]


def rect(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def rounded_rect(x0, y0, x1, y1, r, n=6):
    pts = []
    for cx, cy, a in ((x1 - r, y0 + r, -math.pi / 2), (x1 - r, y1 - r, 0), (x0 + r, y1 - r, math.pi / 2), (x0 + r, y0 + r, math.pi)):
        pts += arc(cx, cy, r, a, a + math.pi / 2, n)
    return pts


# ---------------------------------------------------------------- solids
def _finish(name, me, mat, smooth=35.0):
    o = bpy.data.objects.new(name, me)
    me.materials.append(mat)
    for p in me.polygons:
        p.use_smooth = True
    if hasattr(me, "use_auto_smooth"):
        me.use_auto_smooth = True
        me.auto_smooth_angle = math.radians(smooth)
    return L.link(o)


def slab(name, loops, depth, bevel, mat, z0=0.0, res=4):
    """Extruded, round-bevelled solid from 2D loops (first = outline, rest = holes), bottom at z0 (local)."""
    cd = bpy.data.curves.new(name, 'CURVE')
    cd.dimensions = '2D'
    cd.fill_mode = 'BOTH'
    cd.extrude = max(depth / 2 - bevel, 0.0005)
    cd.bevel_depth = bevel
    cd.bevel_resolution = res
    for loop in loops:
        sp = cd.splines.new('POLY')
        sp.points.add(len(loop) - 1)
        for p, (x, y) in zip(sp.points, loop):
            p.co = (x, y, 0, 1)
        sp.use_cyclic_u = True
    tmp = bpy.data.objects.new(name + "_crv", cd)
    bpy.context.scene.collection.objects.link(tmp)
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(tmp.evaluated_get(dg))
    bpy.data.objects.remove(tmp)
    me.transform(Matrix.Translation((0, 0, z0 + depth / 2)))
    return _finish(name, me, mat)


def text(name, body, size, depth, bevel, mat, font=FONT, loc=(0, 0, 0), spacing=1.0):
    cd = bpy.data.curves.new(name, 'FONT')
    cd.body = body
    cd.font = bpy.data.fonts.load(font)
    cd.size = size
    cd.extrude = depth / 2
    cd.bevel_depth = bevel
    cd.bevel_resolution = 3
    cd.align_x = 'CENTER'
    cd.align_y = 'CENTER'
    cd.space_character = spacing
    o = L.link(bpy.data.objects.new(name, cd))
    o.data.materials.append(mat)
    o.location = (loc[0], loc[1], loc[2] + depth / 2 + bevel)
    return o


def sphere(name, r, loc, mat, scale=(1, 1, 1)):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=24, radius=r, location=loc)
    o = bpy.context.active_object
    L.rehome(o)
    o.name = name
    o.scale = scale
    o.data.materials.append(mat)
    bpy.ops.object.shade_smooth()
    return o


def cylinder(name, r, depth, loc, mat, rot=(0, 0, 0), verts=64, bevel=0.01):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=depth, location=loc, rotation=rot)
    o = bpy.context.active_object
    L.rehome(o)
    o.name = name
    o.data.materials.append(mat)
    bpy.ops.object.shade_smooth()
    if hasattr(o.data, "use_auto_smooth"):
        o.data.use_auto_smooth = True
        o.data.auto_smooth_angle = math.radians(40)
    if bevel:
        m = o.modifiers.new("Bevel", 'BEVEL')
        m.width = bevel
        m.segments = 3
        m.limit_method = 'ANGLE'
    return o


def parent_all(name, objs, loc=(0, 0, 0), rot=(0, 0, 0), scale=1.0):
    root = L.link(bpy.data.objects.new(name, None))
    for o in objs:
        o.parent = root
    root.location = loc
    root.rotation_euler = rot
    root.scale = (scale, scale, scale)
    return root


# ---------------------------------------------------------------- fighter plane (nose +Y, wings along X, top +Z)
def plane(prefix, paint="planealu", trim="darkgrey"):
    M = L.MATS
    parts = []
    # fuselage: lathe along Z (nose at +1.0), then laid along +Y
    prof = [(0.0, 1.05), (0.03, 1.04), (0.07, 1.0), (0.1, 0.95), (0.115, 0.9),
            (0.135, 0.86), (0.155, 0.75), (0.162, 0.55), (0.16, 0.3), (0.15, 0.05), (0.125, -0.3),
            (0.095, -0.6), (0.065, -0.85), (0.04, -1.0), (0.0, -1.03)]
    fus = L.lathe(prefix + "_Fus", prof, M[paint], segs=64)
    fus.scale = (1.0, 1.12, 1.0)
    fus.rotation_euler = (-math.pi / 2, 0, 0)   # +Z -> +Y
    parts.append(fus)
    spin = L.lathe(prefix + "_Spinner", [(0.0, 1.13), (0.04, 1.11), (0.08, 1.05), (0.11, 0.97), (0.0, 0.97)], M["chrome"], segs=48)
    spin.rotation_euler = (-math.pi / 2, 0, 0)
    parts.append(spin)
    # 3-blade prop (blades in the XZ plane)
    for i in range(3):
        a = i * 2 * math.pi / 3 + 0.3
        bl = slab(f"{prefix}_Blade{i}", [[(-0.025, 0.06), (0.03, 0.06), (0.04, 0.2), (0.03, 0.33), (-0.015, 0.35), (-0.035, 0.2)]],
                  0.02, 0.008, M["gunmetal"], z0=-0.01)
        bl.rotation_euler = (math.pi / 2, a, 0)
        bl.location = (0, 1.03, 0)
        parts.append(bl)
    # wings: one slab, elliptic-ish planform, slight dihedral via two halves
    for side in (1, -1):
        pts = [(0.0, 0.42), (0.35, 0.40), (0.7, 0.33), (0.95, 0.24), (1.05, 0.15), (1.06, 0.06), (1.0, 0.0),
               (0.7, -0.03), (0.35, -0.06), (0.0, -0.08)]
        pts = [(x * side, y) for x, y in pts]
        if side < 0:
            pts.reverse()
        w = slab(f"{prefix}_Wing{side}", [pts], 0.06, 0.022, M[paint], z0=-0.03)
        w.rotation_euler = (0, math.radians(-5 * side), 0)
        w.location = (0, 0.05, -0.04)
        parts.append(w)
        # wing guns / trim stripe at the tip
        tip = slab(f"{prefix}_WingTip{side}", [[(x * side, y) for x, y in ([(0.86, 0.29), (1.05, 0.15), (1.06, 0.06), (1.0, 0.0), (0.86, -0.02)] if side > 0 else
                                                                            [(0.86, -0.02), (1.0, 0.0), (1.06, 0.06), (1.05, 0.15), (0.86, 0.29)])]],
                   0.064, 0.022, M[trim], z0=-0.032)
        tip.rotation_euler = w.rotation_euler
        tip.location = w.location
        parts.append(tip)
    # tailplane
    tp = slab(prefix + "_Tail", [[(-0.4, -0.8), (-0.42, -0.87), (-0.36, -0.96), (0.0, -0.98), (0.36, -0.96), (0.42, -0.87), (0.4, -0.8), (0.0, -0.74)]],
              0.04, 0.015, M[paint], z0=-0.02)
    tp.location.z = 0.02
    parts.append(tp)
    # fin (vertical): drawn in the YZ plane
    fin = slab(prefix + "_Fin", [[(-0.72, 0.0), (-0.85, 0.24), (-0.95, 0.3), (-1.04, 0.26), (-1.06, 0.0)]], 0.035, 0.012, M[paint], z0=-0.0175)
    fin.rotation_euler = (math.pi / 2, 0, math.pi / 2)
    fin.location = (0, 0, 0.08)
    parts.append(fin)
    # canopy
    can = sphere(prefix + "_Canopy", 0.1, (0, 0.28, 0.12), M["glass"], scale=(0.9, 2.6, 0.9))
    parts.append(can)
    frame = L.torus(prefix + "_CanopyFrame", 0.088, 0.012, (0, 0.38, 0.12), M[trim], rot=(math.pi / 2, 0, 0))
    parts.append(frame)
    return parts


# ---------------------------------------------------------------- sculpted miniature figure (skin modifier)
RUN_POSE = {
    # name: (x, y, z) side view, x = forward, z = up; y = depth (+ toward the far side)
    "pelvis": (0.0, 0.0, 0.95), "spine": (0.06, 0.0, 1.18), "chest": (0.12, 0.0, 1.38), "neck": (0.16, 0.0, 1.52),
    "hipF": (0.0, -0.09, 0.93), "kneeF": (0.27, -0.1, 0.66), "ankleF": (0.2, -0.1, 0.24), "toeF": (0.36, -0.1, 0.2),
    "hipB": (0.0, 0.09, 0.93), "kneeB": (-0.12, 0.1, 0.56), "ankleB": (-0.44, 0.1, 0.42), "toeB": (-0.5, 0.1, 0.3),
    "shF": (0.12, -0.17, 1.42), "elbF": (0.3, -0.2, 1.2), "handF": (0.46, -0.18, 1.37),
    "shB": (0.12, 0.17, 1.42), "elbB": (-0.08, 0.2, 1.2), "handB": (-0.26, 0.18, 1.02),
}
RUN_EDGES = [("pelvis", "spine"), ("spine", "chest"), ("chest", "neck"),
             ("pelvis", "hipF"), ("hipF", "kneeF"), ("kneeF", "ankleF"), ("ankleF", "toeF"),
             ("pelvis", "hipB"), ("hipB", "kneeB"), ("kneeB", "ankleB"), ("ankleB", "toeB"),
             ("chest", "shF"), ("shF", "elbF"), ("elbF", "handF"),
             ("chest", "shB"), ("shB", "elbB"), ("elbB", "handB")]
RUN_RADII = {"pelvis": 0.13, "spine": 0.12, "chest": 0.15, "neck": 0.06,
             "hipF": 0.095, "kneeF": 0.065, "ankleF": 0.045, "toeF": 0.04,
             "hipB": 0.095, "kneeB": 0.065, "ankleB": 0.045, "toeB": 0.04,
             "shF": 0.06, "elbF": 0.045, "handF": 0.045, "shB": 0.06, "elbB": 0.045, "handB": 0.045}


def figure(prefix, mat, pose=None, radii=None, helmet=True):
    """Statue-like running soldier: skin-modifier body + subdivision, head + helmet. Stands on z=0, faces +X."""
    pose = pose or RUN_POSE
    radii = radii or RUN_RADII
    names = list(pose.keys())
    idx = {n: i for i, n in enumerate(names)}
    me = bpy.data.meshes.new(prefix + "_Body")
    me.from_pydata([pose[n] for n in names], [(idx[a], idx[b]) for a, b in RUN_EDGES], [])
    o = L.link(bpy.data.objects.new(prefix + "_Body", me))
    sk = o.modifiers.new("Skin", 'SKIN')
    sk.use_smooth_shade = True
    if len(me.skin_vertices) == 0:
        me.skin_vertices.new()
    sv = me.skin_vertices[0].data
    for n, i in idx.items():
        r = radii[n]
        sv[i].radius = (r, r * 0.9)
    sv[idx["pelvis"]].use_root = True
    sub = o.modifiers.new("Sub", 'SUBSURF')
    sub.levels = 2
    sub.render_levels = 2
    me.materials.append(mat)
    parts = [o]
    hx, hy, hz = pose["neck"]
    parts.append(sphere(prefix + "_Head", 0.1, (hx + 0.04, hy, hz + 0.13), mat, scale=(1.0, 0.9, 1.1)))
    if helmet:
        h = L.lathe(prefix + "_Helmet", [(0.0, 0.135), (0.06, 0.125), (0.1, 0.09), (0.12, 0.03), (0.125, -0.01), (0.15, -0.04),
                                          (0.145, -0.05), (0.11, -0.03), (0.0, -0.03)], mat, segs=48)
        h.location = (hx + 0.03, hy, hz + 0.17)
        h.rotation_euler = (0, math.radians(12), 0)
        parts.append(h)
    return parts
