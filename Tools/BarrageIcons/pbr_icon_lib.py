"""Shared Blender (4.0, Cycles CPU) library for the PBR barrage action icons (look "D2", picked 2026-11-29).

Look: shells dive at -135 deg (down-left) onto a glowing orange crosshair, flame plumes behind them, one big lead
shell close to camera and smaller ones behind, key light upper left, warm rim lower right, shadow catcher on z=0.
Each icon has a design script in designs/<IconName>.py that imports this module, builds its scene with the
helpers here (lathe, shell, reticle, trail, aim, make_camera, MATS) and calls run().

Run a design: blender.exe -b --factory-startup --python designs/<IconName>.py -- <out_dir> [samples] [res]
It writes <out_dir>/<IconName>.png (transparent, 1024 px by default). pbr_icon_compose.py puts it in the hex.
"""
import bpy, math, sys, os
from mathutils import Vector, Matrix

WORLD_EXR = r"D:/Blender/BlenderSoftware/4.0/4.0/datafiles/studiolights/world/studio.exr"
SAMPLES = 96
RES = 1024


# ---------------------------------------------------------------- scene
def reset_scene():
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    sc.cycles.device = 'CPU'
    sc.cycles.samples = SAMPLES
    sc.cycles.use_denoising = True
    sc.cycles.denoiser = 'OPENIMAGEDENOISE'
    sc.cycles.max_bounces = 8
    sc.render.film_transparent = True
    sc.render.resolution_x = RES
    sc.render.resolution_y = RES
    sc.render.image_settings.file_format = 'PNG'
    sc.render.image_settings.color_mode = 'RGBA'
    sc.view_settings.view_transform = 'Standard'
    sc.view_settings.look = 'None'
    return sc


def setup_world():
    w = bpy.data.worlds.new("World")
    bpy.context.scene.world = w
    w.use_nodes = True
    nt = w.node_tree
    bg = nt.nodes["Background"]
    env = nt.nodes.new("ShaderNodeTexEnvironment")
    env.image = bpy.data.images.load(WORLD_EXR)
    mapping = nt.nodes.new("ShaderNodeMapping")
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mapping.inputs["Rotation"].default_value = (0, 0, math.radians(135))
    nt.links.new(tc.outputs["Generated"], mapping.inputs["Vector"])
    nt.links.new(mapping.outputs["Vector"], env.inputs["Vector"])
    nt.links.new(env.outputs["Color"], bg.inputs["Color"])
    bg.inputs["Strength"].default_value = 0.45


def add_area(name, loc, energy, size, color=(1, 1, 1), target=(0, 0, 0)):
    ld = bpy.data.lights.new(name, 'AREA')
    ld.energy = energy
    ld.size = size
    ld.color = color
    o = bpy.data.objects.new(name, ld)
    bpy.context.scene.collection.objects.link(o)
    o.location = loc
    d = Vector(target) - Vector(loc)
    o.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    return o


def setup_rig(rim=(1.0, 0.55, 0.4)):
    # Key upper left (UI highlight side), warm red-orange rim lower right (matches the red hex), soft fill.
    add_area("Key", (-4.0, 4.5, 6.5), 900, 2.5, (1.0, 0.96, 0.9))
    add_area("Rim", (4.5, -3.0, 2.0), 420, 1.5, rim)
    add_area("Fill", (-6.0, -2.0, 3.0), 140, 4.0)
    me = bpy.data.meshes.new("Catcher")
    s = 8
    me.from_pydata([(-s, -s, 0), (s, -s, 0), (s, s, 0), (-s, s, 0)], [], [(0, 1, 2, 3)])
    o = bpy.data.objects.new("Catcher", me)
    bpy.context.scene.collection.objects.link(o)
    o.is_shadow_catcher = True


def make_camera(name, ortho, scale_or_lens, loc=(0, 0, 12), target=(0, 0, 0)):
    cd = bpy.data.cameras.new(name)
    if ortho:
        cd.type = 'ORTHO'
        cd.ortho_scale = scale_or_lens
    else:
        cd.lens = scale_or_lens
    cam = bpy.data.objects.new(name, cd)
    bpy.context.scene.collection.objects.link(cam)
    cam.location = loc
    d = Vector(target) - Vector(loc)
    cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    return cam


# ---------------------------------------------------------------- materials
def bsdf_set(b, name, val):
    if name in b.inputs:
        b.inputs[name].default_value = val


def new_mat(name):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    return m, nt, nt.nodes["Principled BSDF"]


def noise(nt, scale, detail=6.0):
    n = nt.nodes.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value = scale
    n.inputs["Detail"].default_value = detail
    return n


def rough_from_noise(nt, b, lo, hi, scale=18.0):
    n = noise(nt, scale)
    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["To Min"].default_value = lo
    mr.inputs["To Max"].default_value = hi
    nt.links.new(n.outputs["Fac"], mr.inputs["Value"])
    nt.links.new(mr.outputs["Result"], b.inputs["Roughness"])


def bump(nt, b, strength, scale=60.0):
    n2 = noise(nt, scale, 8.0)
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = strength
    bp.inputs["Distance"].default_value = 0.02
    nt.links.new(n2.outputs["Fac"], bp.inputs["Height"])
    nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])


def mat_metal(name, color, lo, hi, bmp=0.02):
    m, nt, b = new_mat(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Metallic"].default_value = 1.0
    rough_from_noise(nt, b, lo, hi)
    if bmp:
        bump(nt, b, bmp)
    return m


def mat_paint(name, color, lo=0.38, hi=0.55, wear_metal=(0.55, 0.56, 0.58)):
    """Painted steel with worn edges: noise mask lets bare steel show through in spots."""
    m, nt, b = new_mat(name)
    n = noise(nt, 14.0, 10.0)
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.66
    ramp.color_ramp.elements[1].position = 0.72
    nt.links.new(n.outputs["Fac"], ramp.inputs["Fac"])
    mix = nt.nodes.new("ShaderNodeMixRGB")
    mix.inputs["Color1"].default_value = (*color, 1)
    mix.inputs["Color2"].default_value = (*wear_metal, 1)
    nt.links.new(ramp.outputs["Color"], mix.inputs["Fac"])
    nt.links.new(mix.outputs["Color"], b.inputs["Base Color"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Metallic"])
    rough_from_noise(nt, b, lo, hi, 9.0)
    bump(nt, b, 0.03, 40.0)
    return m


def mat_emit(name, color, strength):
    m, nt, b = new_mat(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    bsdf_set(b, "Emission Color", (*color, 1))
    bsdf_set(b, "Emission Strength", strength)
    return m


def mat_trail(name, color, strength):
    """Emissive flame trail fading out along local -Z (Generated Z goes 0 at the tail to 1 at the shell)."""
    m, nt, b = new_mat(name)
    out = nt.nodes["Material Output"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"])
    pw = nt.nodes.new("ShaderNodeMath")
    pw.operation = 'POWER'
    pw.inputs[1].default_value = 2.2
    em = nt.nodes.new("ShaderNodeEmission")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (0.6, 0.1, 0.02, 1)
    ramp.color_ramp.elements[1].position = 1.0
    ramp.color_ramp.elements[1].color = (1.0, 0.78, 0.3, 1)
    e = ramp.color_ramp.elements.new(0.55)
    e.color = (*color, 1)
    # flicker: noise breaks the flat cone up into tongues of flame
    nz = noise(nt, 3.0, 2.0)
    mul = nt.nodes.new("ShaderNodeMath")
    mul.operation = 'MULTIPLY'
    nt.links.new(sep.outputs["Z"], mul.inputs[0])
    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["To Min"].default_value = 0.93
    mr.inputs["To Max"].default_value = 1.04
    nt.links.new(nz.outputs["Fac"], mr.inputs["Value"])
    nt.links.new(mr.outputs["Result"], mul.inputs[1])
    nt.links.new(mul.outputs["Value"], ramp.inputs["Fac"])
    nt.links.new(mul.outputs["Value"], pw.inputs[0])
    nt.links.new(ramp.outputs["Color"], em.inputs["Color"])
    em.inputs["Strength"].default_value = strength
    tr = nt.nodes.new("ShaderNodeBsdfTransparent")
    mix = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(pw.outputs["Value"], mix.inputs["Fac"])
    nt.links.new(tr.outputs["BSDF"], mix.inputs[1])
    nt.links.new(em.outputs["Emission"], mix.inputs[2])
    nt.links.new(mix.outputs["Shader"], out.inputs["Surface"])
    m.blend_method = 'BLEND'
    return m


MATS = {}


def build_mats():
    MATS["brass"] = mat_metal("Brass", (0.86, 0.62, 0.30), 0.16, 0.32, 0.015)
    MATS["copper"] = mat_metal("Copper", (0.85, 0.42, 0.25), 0.2, 0.35)
    MATS["steel"] = mat_metal("Steel", (0.62, 0.63, 0.66), 0.18, 0.32)
    MATS["chrome"] = mat_metal("Chrome", (0.8, 0.8, 0.83), 0.08, 0.18)
    MATS["gunmetal"] = mat_metal("Gunmetal", (0.2, 0.21, 0.23), 0.3, 0.5, 0.04)
    MATS["alu"] = mat_metal("Alu", (0.75, 0.76, 0.78), 0.25, 0.4)
    MATS["fieldgrey"] = mat_paint("FieldGrey", (0.075, 0.08, 0.075))
    MATS["olive"] = mat_paint("Olive", (0.16, 0.15, 0.08))
    MATS["yellow"] = mat_paint("HEYellow", (0.75, 0.55, 0.05), 0.4, 0.5)
    MATS["red"] = mat_paint("BandRed", (0.5, 0.04, 0.03), 0.4, 0.5)
    MATS["black"] = mat_paint("TipBlack", (0.03, 0.03, 0.03), 0.3, 0.45)
    MATS["emit_orange"] = mat_emit("EmitOrange", (1.0, 0.45, 0.08), 1.6)
    MATS["trail"] = mat_trail("Trail", (1.0, 0.4, 0.04), 1.25)


# ---------------------------------------------------------------- geometry
COLL = None


def link(o):
    COLL.objects.link(o)
    return o


def lathe(name, profile, mat, segs=72, smooth=30.0):
    """Revolve a (radius, z) polyline about Z. Radius 0 points become a single pole."""
    verts, faces, rings = [], [], []
    for r, z in profile:
        if r < 1e-6:
            rings.append([len(verts)])
            verts.append((0, 0, z))
        else:
            ring = []
            for s in range(segs):
                a = 2 * math.pi * s / segs
                ring.append(len(verts))
                verts.append((r * math.cos(a), r * math.sin(a), z))
            rings.append(ring)
    for ra, rb in zip(rings, rings[1:]):
        if len(ra) == 1 and len(rb) == 1:
            continue
        if len(ra) == 1:
            for s in range(segs):
                faces.append((ra[0], rb[(s + 1) % segs], rb[s]))
        elif len(rb) == 1:
            for s in range(segs):
                faces.append((ra[s], ra[(s + 1) % segs], rb[0]))
        else:
            for s in range(segs):
                t = (s + 1) % segs
                faces.append((ra[s], ra[t], rb[t], rb[s]))
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.validate()
    me.update()
    # profiles run top-down; make sure normals point outward
    me.flip_normals() if _inward(me) else None
    me.materials.append(mat)
    for p in me.polygons:
        p.use_smooth = True
    if hasattr(me, "use_auto_smooth"):
        me.use_auto_smooth = True
        me.auto_smooth_angle = math.radians(smooth)
    return link(bpy.data.objects.new(name, me))


def _inward(me):
    tot = 0.0
    for p in me.polygons:
        c = p.center
        tot += p.normal.x * c.x + p.normal.y * c.y
    return tot < 0


def ogive(r, z0, z1, tip_r, n=16):
    """Tangent-ogive-ish curve from body radius r at z0 to tip_r at z1."""
    pts = []
    for i in range(n + 1):
        t = i / n
        rr = tip_r + (r - tip_r) * math.cos(t * math.pi / 2) ** 0.85
        pts.append((rr, z0 + (z1 - z0) * math.sin(t * math.pi / 2) ** 0.9 if False else z0 + (z1 - z0) * t))
    return pts


SHELL_R = 0.15


def shell(prefix, paint="fieldgrey", band="yellow", case=True, tip=None, fuze="alu", scale=1.0):
    """One round, nose along +Z, origin at the projectile base. Returns an empty parent."""
    r = SHELL_R
    parent = bpy.data.objects.new(prefix, None)
    link(parent)
    parts = []
    # projectile body + ogive (top-down profile)
    nose = ogive(r, 0.62, 0.95, 0.034)
    body = [(0.0, 0.952)] + list(reversed([(rr, z) for rr, z in nose]))[0:0]
    prof = [(0.0, 0.952)]
    prof += [(rr, z) for rr, z in reversed(nose)]
    prof += [(r, 0.2), (r * 0.985, 0.19)]
    prof += [(r * 0.985, 0.10), (r * 0.9, 0.03), (0.0, 0.02)]
    parts.append(lathe(prefix + "_Body", prof, MATS[paint]))
    # fuze cap
    parts.append(lathe(prefix + "_Fuze", [(0.0, 1.0), (0.016, 0.995), (0.03, 0.975), (0.038, 0.94), (0.044, 0.9), (0.0, 0.9)], MATS[fuze]))
    if tip:
        parts.append(lathe(prefix + "_Tip", [(0.0, 1.003), (0.02, 0.996), (0.037, 0.97), (0.047, 0.935), (0.0, 0.935)], MATS[tip]))
    if band:
        b0, b1 = 0.5, 0.58
        rb = r * 1.004
        parts.append(lathe(prefix + "_Band", [(rb, b1), (rb, b0), (r * 0.9, b0), (r * 0.9, b1), (rb, b1)], MATS[band], smooth=80))
    # copper driving band
    parts.append(lathe(prefix + "_Drive", [(r * 1.0, 0.185), (r * 1.06, 0.175), (r * 1.06, 0.12), (r * 1.0, 0.11), (r * 0.9, 0.11), (r * 0.9, 0.185)], MATS["copper"], smooth=60))
    if case:
        rc = r * 1.03
        prof = [(r * 0.99, 0.2), (r * 1.01, 0.19), (r * 1.01, 0.13), (rc, 0.09), (rc * 1.02, -0.5), (r * 1.12, -0.52),
                (r * 1.15, -0.54), (r * 1.15, -0.58), (r * 1.1, -0.6), (0.0, -0.6)]
        parts.append(lathe(prefix + "_Case", prof, MATS["brass"]))
        parts.append(lathe(prefix + "_Primer", [(0.0, -0.603), (0.035, -0.603), (0.035, -0.595), (0.0, -0.595)], MATS["copper"], smooth=80))
    for p in parts:
        p.parent = parent
    parent.scale = (scale, scale, scale)
    return parent


def aim(obj, loc, direction, roll=0.0):
    """Place obj at loc with its +Z along direction."""
    d = Vector(direction).normalized()
    q = d.to_track_quat('Z', 'Y')
    obj.rotation_mode = 'QUATERNION'
    obj.rotation_quaternion = q @ Matrix.Rotation(roll, 4, 'Z').to_quaternion()
    obj.location = loc


def rehome(o):
    for c in list(o.users_collection):
        c.objects.unlink(o)
    COLL.objects.link(o)


def torus(name, R, r, loc, mat, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_torus_add(major_radius=R, minor_radius=r, major_segments=96, minor_segments=16, location=loc, rotation=rot)
    o = bpy.context.active_object
    rehome(o)
    o.name = name
    o.data.materials.append(mat)
    bpy.ops.object.shade_smooth()
    return o


def bar(name, size, loc, mat, rot=(0, 0, 0), bevel=0.01):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc, rotation=rot)
    o = bpy.context.active_object
    rehome(o)
    o.name = name
    o.scale = size
    o.data.materials.append(mat)
    m = o.modifiers.new("Bevel", 'BEVEL')
    m.width = bevel
    m.segments = 3
    return o


def reticle(prefix, loc, R, mat, thick=0.035, tilt=0.0):
    root = bpy.data.objects.new(prefix, None)
    link(root)
    parts = [torus(prefix + "_Outer", R, thick, (0, 0, 0), mat), torus(prefix + "_Inner", R * 0.42, thick * 0.85, (0, 0, 0), mat)]
    L = R * 0.55
    for i, (x, y, sx, sy) in enumerate([(R * 1.05, 0, L, thick * 1.6), (-R * 1.05, 0, L, thick * 1.6), (0, R * 1.05, thick * 1.6, L), (0, -R * 1.05, thick * 1.6, L)]):
        parts.append(bar(f"{prefix}_Tick{i}", (sx, sy, thick * 1.4), (x, y, 0), mat))
    for p in parts:
        p.parent = root
    root.location = loc
    root.rotation_euler = (tilt, 0, 0)
    return root


def trail(name, length, radius, mat):
    """Cone that starts at the shell base (local z 0) and runs back along -Z."""
    bpy.ops.mesh.primitive_cone_add(vertices=48, radius1=radius * 0.2, radius2=radius, depth=length, location=(0, 0, -length / 2))
    o = bpy.context.active_object
    rehome(o)
    o.name = name
    o.data.materials.append(mat)
    o.visible_shadow = False
    bpy.ops.object.shade_smooth()
    return o



# ---------------------------------------------------------------- D2 dive scene helper
DIVE_DIR = Vector((-0.62, -0.62, -0.42))   # -135 deg on screen, nose tilted away from camera
DIVE_CAMERA = dict(lens=72, loc=(0.0, -0.6, 11.0), target=(-0.1, 0.0, 1.0))


def dive_scene(builder, placements, reticle_at=(-0.95, -0.95, 0.04), reticle_r=0.6, trail_len=1.7,
               trail_r=None, trail_offset=0.0, direction=DIVE_DIR, rolls=0.5):
    """The D2 layout. builder(prefix, scale) -> parent empty with the round's nose on +Z, base at z 0.
    placements: [(x, y, z, scale), ...] back to front; put the big lead shell last (high z = close to camera).
    trail_offset: local z where the plume starts (negative for a cased round's base)."""
    reticle("Ret", reticle_at, reticle_r, MATS["emit_orange"], 0.032)
    out = []
    for i, (x, y, z, s) in enumerate(placements):
        sh = builder(f"R{i}", s)
        aim(sh, (x, y, z), direction, roll=rolls * i)
        if trail_len > 0:
            tr = trail(f"Trail{i}", trail_len, trail_r if trail_r else SHELL_R * 0.95, MATS["trail"])
            tr.location.z += trail_offset
            tr.parent = sh
        out.append(sh)
    return out


def default_camera():
    return make_camera("Cam", False, DIVE_CAMERA["lens"], DIVE_CAMERA["loc"], DIVE_CAMERA["target"])


# ---------------------------------------------------------------- grenade / thrown-object scene helper
def mat_wood(name="Wood", color=(0.27, 0.14, 0.06)):
    """Worn wooden handle: grain stretched along local Z, satin finish."""
    m, nt, b = new_mat(name)
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (12.0, 12.0, 0.6)
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
    wave = nt.nodes.new("ShaderNodeTexWave")
    wave.inputs["Scale"].default_value = 3.0
    wave.inputs["Distortion"].default_value = 6.0
    nt.links.new(mp.outputs["Vector"], wave.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (color[0] * 0.55, color[1] * 0.55, color[2] * 0.55, 1)
    ramp.color_ramp.elements[1].color = (*color, 1)
    nt.links.new(wave.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.55
    bump(nt, b, 0.05, 30.0)
    return m


def quad_point(p0, p1, p2, t):
    p0, p1, p2 = Vector(p0), Vector(p1), Vector(p2)
    return (1 - t) ** 2 * p0 + 2 * (1 - t) * t * p1 + t * t * p2


def quad_tangent(p0, p1, p2, t):
    p0, p1, p2 = Vector(p0), Vector(p1), Vector(p2)
    return (2 * (1 - t) * (p1 - p0) + 2 * t * (p2 - p1)).normalized()


THROW_START = (1.45, 0.75, 1.0)
THROW_PEAK = (-0.55, 1.35, 1.6)


def throw_scene(builder, scale=1.0, at_t=0.4, reticle_at=(-0.95, -0.95, 0.04), reticle_r=0.6, dashes=14,
                tilt_deg=70.0, spin_deg=0.0, gap_t=0.12, half_len=0.0):
    """Grenade family layout: the crosshair stays where the barrages have it (lower left); a dashed orange throw
    arc runs from the upper right (behind the throw) to the crosshair centre, and the big hero object rides the arc
    at at_t, tumbling (tilt_deg off the flight tangent). Dashes near the object (gap_t either side) are left out so
    the object reads clean. builder(prefix, scale) -> parent empty, long axis on +Z.
    half_len: distance (model units, before scale) from the builder origin to the object's middle along +Z, so the
    object is centred on the arc instead of hanging off it."""
    reticle("Ret", reticle_at, reticle_r, MATS["emit_orange"], 0.032)
    end = (reticle_at[0], reticle_at[1], reticle_at[2] + 0.02)
    dash_mat = mat_emit("DashOrange", (1.0, 0.5, 0.12), 1.4)
    for i in range(dashes):
        t = (i + 0.5) / dashes
        if abs(t - at_t) < gap_t:
            continue
        pnt = quad_point(THROW_START, THROW_PEAK, end, t)
        tan = quad_tangent(THROW_START, THROW_PEAK, end, t)
        d = lathe(f"Dash{i}", [(0.0, 0.1), (0.045, 0.08), (0.048, -0.08), (0.0, -0.1)], dash_mat, segs=16, smooth=80)
        d.visible_shadow = False
        aim(d, pnt, tan)
    obj = builder("Hero", scale)
    pos = quad_point(THROW_START, THROW_PEAK, end, at_t)
    tan = quad_tangent(THROW_START, THROW_PEAK, end, at_t)
    # side-on: the object's long axis lies across the view (rotated tilt_deg about the camera axis from the flight
    # tangent), lifted a little toward the camera for a 3/4 read
    flat = Vector((tan.x, tan.y, 0.0)).normalized()
    axis = (Matrix.Rotation(math.radians(tilt_deg), 4, 'Z') @ flat.to_4d()).to_3d()
    axis = (axis + Vector((0, 0, 0.3))).normalized()
    aim(obj, pos - axis * half_len * scale, axis, roll=math.radians(spin_deg))
    return obj


# ---------------------------------------------------------------- run
def _args():
    a = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out_dir = a[0] if a else os.getcwd()
    samples = int(a[1]) if len(a) > 1 else SAMPLES
    res = int(a[2]) if len(a) > 2 else RES
    return out_dir, samples, res


def run(name, build_fn, rim=(1.0, 0.55, 0.4)):
    """build_fn() builds the scene into the active collection and returns the camera object.
    rim: colour of the lower-right rim light; match it to the hex hue (warm red-orange for the red hex)."""
    global COLL, SAMPLES, RES
    out_dir, SAMPLES, RES = _args()
    sc = reset_scene()
    setup_world()
    setup_rig(rim)
    build_mats()
    COLL = bpy.data.collections.new(name)
    sc.collection.children.link(COLL)
    cam = build_fn()
    sc.camera = cam
    os.makedirs(out_dir, exist_ok=True)
    sc.render.filepath = os.path.join(out_dir, f"{name}.png")
    bpy.ops.render.render(write_still=True)
    print("RENDERED", sc.render.filepath)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out_dir, f"{name}.blend"))
