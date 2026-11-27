# Objective emblem concepts (major star / bonus diamond), PBR rendered in Blender 4.0 Cycles (CPU).
# Run: blender.exe -b --factory-startup --python build_emblems.py -- <out_dir> <ids comma separated | all>
import bpy, math, sys, os
from mathutils import Vector

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT_DIR = ARGS[0] if ARGS else os.path.dirname(os.path.abspath(__file__))
IDS = ARGS[1].split(",") if len(ARGS) > 1 and ARGS[1] != "all" else None
SAMPLES = int(ARGS[2]) if len(ARGS) > 2 else 160
RES = int(ARGS[3]) if len(ARGS) > 3 else 640
WORLD_EXR = r"D:\Blender\BlenderSoftware\4.0\4.0\datafiles\studiolights\world\studio.exr"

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
    sc.cycles.max_bounces = 10
    sc.cycles.transmission_bounces = 10
    sc.render.film_transparent = True
    sc.render.resolution_x = RES
    sc.render.resolution_y = RES
    sc.render.image_settings.file_format = 'PNG'
    sc.render.image_settings.color_mode = 'RGBA'
    sc.view_settings.view_transform = 'Standard'
    sc.view_settings.look = 'None'
    sc.view_settings.exposure = 0.0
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
    bg.inputs["Strength"].default_value = 0.4

def add_area(name, loc, energy, size, color=(1, 1, 1)):
    ld = bpy.data.lights.new(name, 'AREA')
    ld.energy = energy
    ld.size = size
    ld.color = color
    o = bpy.data.objects.new(name, ld)
    bpy.context.scene.collection.objects.link(o)
    o.location = loc
    d = Vector((0, 0, 0)) - Vector(loc)
    o.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    return o

def setup_rig():
    cd = bpy.data.cameras.new("Cam")
    cd.type = 'ORTHO'
    cd.ortho_scale = 2.75
    cam = bpy.data.objects.new("Cam", cd)
    bpy.context.scene.collection.objects.link(cam)
    cam.location = (0, 0, 10)
    bpy.context.scene.camera = cam
    # key from upper left (matches UI highlight side), soft fill, cool rim lower right
    add_area("Key", (-4.0, 4.5, 6.0), 750, 2.5, (1.0, 0.97, 0.92))
    add_area("Rim", (4.5, -3.5, 2.2), 260, 1.5, (0.75, 0.85, 1.0))
    add_area("Fill", (-6.0, -2.0, 3.0), 120, 4.0)
    # shadow catcher for the drop shadow (alpha)
    me = bpy.data.meshes.new("Catcher")
    s = 6
    me.from_pydata([(-s, -s, 0), (s, -s, 0), (s, s, 0), (-s, s, 0)], [], [(0, 1, 2, 3)])
    o = bpy.data.objects.new("Catcher", me)
    bpy.context.scene.collection.objects.link(o)
    o.location.z = -0.002
    o.is_shadow_catcher = True

# ---------------------------------------------------------------- materials
def bsdf_set(b, name, val):
    if name in b.inputs:
        b.inputs[name].default_value = val

def new_mat(name):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    return m, nt, b

def noise(nt, scale, detail=6.0):
    n = nt.nodes.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value = scale
    n.inputs["Detail"].default_value = detail
    return n

def mat_metal(name, color, rough_lo, rough_hi, bump=0.02):
    m, nt, b = new_mat(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Metallic"].default_value = 1.0
    n = noise(nt, 18.0)
    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["To Min"].default_value = rough_lo
    mr.inputs["To Max"].default_value = rough_hi
    nt.links.new(n.outputs["Fac"], mr.inputs["Value"])
    nt.links.new(mr.outputs["Result"], b.inputs["Roughness"])
    if bump > 0:
        n2 = noise(nt, 60.0, 8.0)
        bp = nt.nodes.new("ShaderNodeBump")
        bp.inputs["Strength"].default_value = bump
        bp.inputs["Distance"].default_value = 0.02
        nt.links.new(n2.outputs["Fac"], bp.inputs["Height"])
        nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    return m

def mat_enamel(name, top, bottom):
    m, nt, b = new_mat(name)
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (*bottom, 1)
    ramp.color_ramp.elements[1].color = (*top, 1)
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"])
    nt.links.new(sep.outputs["Y"], ramp.inputs["Fac"])
    # faint mottling
    n = noise(nt, 9.0, 4.0)
    mix = nt.nodes.new("ShaderNodeMixRGB")
    mix.blend_type = 'MULTIPLY'
    mix.inputs["Fac"].default_value = 0.18
    nt.links.new(ramp.outputs["Color"], mix.inputs["Color1"])
    nt.links.new(n.outputs["Color"], mix.inputs["Color2"])
    nt.links.new(mix.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.4
    bsdf_set(b, "Coat Weight", 0.7)
    bsdf_set(b, "Coat Roughness", 0.04)
    bsdf_set(b, "Coat IOR", 1.5)
    return m

def mat_glass(name, color, emit=0.0):
    m, nt, b = new_mat(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Roughness"].default_value = 0.0
    b.inputs["IOR"].default_value = 1.62
    bsdf_set(b, "Transmission Weight", 1.0)
    if emit > 0:
        bsdf_set(b, "Emission Color", (*color, 1))
        bsdf_set(b, "Emission Strength", emit)
    return m

def mat_gem(name, color):
    """Lit-from-within glass: partial transmission + inner glow + hard coat so the facets still flash."""
    m, nt, b = new_mat(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Roughness"].default_value = 0.05
    b.inputs["IOR"].default_value = 1.6
    bsdf_set(b, "Transmission Weight", 0.55)
    bsdf_set(b, "Coat Weight", 1.0)
    bsdf_set(b, "Coat Roughness", 0.0)
    # facing-ratio glow: facets facing the camera glow brighter, slanted ones darker
    lw = nt.nodes.new("ShaderNodeLayerWeight")
    lw.inputs["Blend"].default_value = 0.45
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (color[0] * 1.2, color[1] * 1.2, color[2] * 1.2, 1)
    ramp.color_ramp.elements[1].color = (color[0] * 0.08, color[1] * 0.08, color[2] * 0.08, 1)
    nt.links.new(lw.outputs["Facing"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Emission Color"])
    b.inputs["Emission Strength"].default_value = 0.8
    return m

MATS = {}
def build_mats():
    MATS["chrome"] = mat_metal("Chrome", (0.78, 0.79, 0.82), 0.1, 0.22)
    MATS["steel"] = mat_metal("Steel", (0.62, 0.64, 0.68), 0.18, 0.34)
    MATS["gunmetal"] = mat_metal("Gunmetal", (0.22, 0.23, 0.25), 0.3, 0.5, 0.04)
    MATS["brass"] = mat_metal("Brass", (0.93, 0.70, 0.36), 0.14, 0.3)
    MATS["gold"] = mat_metal("Gold", (1.0, 0.76, 0.33), 0.08, 0.2)
    MATS["blue"] = mat_enamel("EnamelBlue", (0.07, 0.26, 0.72), (0.01, 0.05, 0.2))
    MATS["green"] = mat_enamel("EnamelGreen", (0.12, 0.52, 0.12), (0.01, 0.13, 0.03))
    MATS["foil_green"] = mat_metal("FoilGreen", (0.35, 0.95, 0.4), 0.05, 0.12, 0.0)
    MATS["gem_green"] = mat_gem("GemGreen", (0.08, 0.75, 0.18))
    MATS["foil_blue"] = mat_metal("FoilBlue", (0.45, 0.7, 1.0), 0.05, 0.12, 0.0)
    MATS["gem_blue"] = mat_glass("GemBlue", (0.5, 0.75, 1.0), 0.0)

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

def xform(pts, sx=1.0, sy=None, tx=0.0, ty=0.0):
    sy = sx if sy is None else sy
    return [(x * sx + tx, y * sy + ty) for x, y in pts]

def quad_bez(a, c, b, n):
    return [((1 - t) ** 2 * a[0] + 2 * (1 - t) * t * c[0] + t * t * b[0],
             (1 - t) ** 2 * a[1] + 2 * (1 - t) * t * c[1] + t * t * b[1]) for t in [i / n for i in range(n + 1)]]

def heater_shield(w=0.8, top=0.95, shoulder=0.12, tip=-1.08, bulge=0.07):
    right = [(w, top)] + [(w, top - (top - shoulder) * i / 6) for i in range(1, 7)]
    curve = quad_bez((w, shoulder), (w * 0.98, -0.62), (0.0, tip), 22)[1:]
    half = right + curve  # from top-right down to tip
    left = [(-x, y) for x, y in reversed(half[:-1])]  # tip excluded, up to top-left
    topedge = [(-w + 2 * w * i / 14, top + bulge * math.sin(math.pi * i / 14)) for i in range(1, 14)]
    pts = half + left + topedge
    return ccw(pts)

def round_shield(w=0.72, top=0.78, shoulder=0.05):
    pts = [(w, top), (w, shoulder)]
    pts += [(w * math.cos(a), shoulder + w * 1.05 * math.sin(a)) for a in [-(math.pi * i / 30) for i in range(1, 30)]]
    pts += [(-w, shoulder), (-w, top)]
    pts += [(-w + 2 * w * i / 10, top + 0.05 * math.sin(math.pi * i / 10)) for i in range(1, 10)]
    return ccw(pts)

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

def rhombus(hw, hh, cx=0.0, cy=0.0, mids=False):
    c = [(cx, cy - hh), (cx + hw, cy), (cx, cy + hh), (cx - hw, cy)]
    if not mids:
        return ccw(c)
    out = []
    for i in range(4):
        a, b = c[i], c[(i + 1) % 4]
        out += [a, ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)]
    return ccw(out)

def chamfer_rect(hw, hh, ch):
    return ccw([(-hw + ch, -hh), (hw - ch, -hh), (hw, -hh + ch), (hw, hh - ch), (hw - ch, hh), (-hw + ch, hh), (-hw, hh - ch), (-hw, -hh + ch)])

# ---------------------------------------------------------------- 3D builders
COLL = None

def link(o):
    COLL.objects.link(o)
    return o

def finalize_mesh_obj(name, me, mat, smooth_angle=35.0):
    o = bpy.data.objects.new(name, me)
    me.materials.append(mat)
    for p in me.polygons:
        p.use_smooth = True
    if hasattr(me, "use_auto_smooth"):
        me.use_auto_smooth = True
        me.auto_smooth_angle = math.radians(smooth_angle)
    return link(o)

def slab(name, loops, z0, depth, bevel, mat, res=4):
    """Extruded, round-bevelled solid from 2D loops (nested loops = holes). Outline size preserved."""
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
    tmp.location.z = z0 + depth / 2
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(tmp.evaluated_get(dg))
    bpy.data.objects.remove(tmp)
    o = finalize_mesh_obj(name, me, mat)
    o.location.z = z0 + depth / 2
    return o

def faceted(name, outline, z0, wall, apex_h, mat, apex=(0.0, 0.0), bevel=0.012):
    """Pyramid-faceted relief (star / diamond): vertical wall then facets to a single apex."""
    outline = ccw(outline)
    n = len(outline)
    verts = [(x, y, z0) for x, y in outline] + [(x, y, z0 + wall) for x, y in outline] + [(apex[0], apex[1], z0 + wall + apex_h)]
    faces = []
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n + j, n + i))
        faces.append((n + i, n + j, 2 * n))
    faces.append(tuple(reversed(range(n))))
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    o = bpy.data.objects.new(name, me)
    me.materials.append(mat)
    link(o)
    if bevel > 0:
        m = o.modifiers.new("Bevel", 'BEVEL')
        m.width = bevel
        m.segments = 3
        m.limit_method = 'ANGLE'
        m.angle_limit = math.radians(20)
        m.use_clamp_overlap = True
    return o

def gem(name, girdle, z0, wall, crown, table_inset, mat):
    """Cut gem: wall, crown facets to an inset table (mid points pushed in for star facets)."""
    girdle = ccw(girdle)
    n = len(girdle)
    table = offset(girdle, table_inset)
    cx = sum(p[0] for p in girdle) / n
    cy = sum(p[1] for p in girdle) / n
    table = [(cx + (x - cx) * (0.8 if i % 2 else 1.0), cy + (y - cy) * (0.8 if i % 2 else 1.0)) for i, (x, y) in enumerate(table)]
    zt = z0 + wall + crown
    verts = [(x, y, z0) for x, y in girdle] + [(x, y, z0 + wall) for x, y in girdle] + [(x, y, zt) for x, y in table]
    faces = []
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n + j, n + i))
        faces.append((n + i, n + j, 2 * n + j))
        faces.append((n + i, 2 * n + j, 2 * n + i))
    faces.append(tuple(2 * n + i for i in range(n)))
    faces.append(tuple(reversed(range(n))))
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    o = bpy.data.objects.new(name, me)
    me.materials.append(mat)
    return link(o)

def rivet(name, x, y, z0, r, mat, hexnut=False):
    if hexnut:
        o = faceted(name, circle(r, 6), z0, r * 0.55, r * 0.35, mat, apex=(0, 0), bevel=r * 0.12)
        o.location.x, o.location.y = x, y
        o.rotation_euler.z = math.radians(30)
        return o
    me = bpy.data.meshes.new(name)
    rings, segs = 8, 24
    verts = [(0, 0, 1)]
    for ri in range(1, rings + 1):
        th = (math.pi / 2) * ri / rings
        for s in range(segs):
            ph = 2 * math.pi * s / segs
            verts.append((math.sin(th) * math.cos(ph), math.sin(th) * math.sin(ph), math.cos(th)))
    faces = [(0, 1 + s, 1 + (s + 1) % segs) for s in range(segs)]
    for ri in range(1, rings):
        a0, a1 = 1 + (ri - 1) * segs, 1 + ri * segs
        for s in range(segs):
            t = (s + 1) % segs
            faces.append((a0 + s, a1 + s, a1 + t, a0 + t))
    faces.append(tuple(1 + (rings - 1) * segs + s for s in reversed(range(segs))))
    me.from_pydata(verts, [], faces)
    o = finalize_mesh_obj(name, me, mat, 80)
    o.location = (x, y, z0)
    o.scale = (r, r, r * 0.6)
    return o

# ---------------------------------------------------------------- designs
def major_a():
    """Evolution of today's shield: thick steel heater, chrome bevel rim, deep blue enamel, faceted chrome star, 3 rivets."""
    sh = heater_shield()
    slab("Body", [sh], 0.0, 0.16, 0.05, MATS["gunmetal"])
    inner = offset(sh, 0.13)
    slab("Rim", [sh, inner], 0.12, 0.12, 0.04, MATS["chrome"])
    slab("Enamel", [offset(sh, 0.11)], 0.12, 0.06, 0.008, MATS["blue"])
    faceted("StarBack", offset(star(0.6, 0.25, cy=0.0), -0.04), 0.17, 0.03, 0.0, MATS["gunmetal"], bevel=0.008)
    faceted("Star", star(0.6, 0.25, cy=0.0), 0.2, 0.05, 0.2, MATS["chrome"])
    for i, (x, y) in enumerate([(-0.66, 0.84), (0.66, 0.84), (0.0, -0.9)]):
        rivet(f"Rivet{i}", x, y, 0.24, 0.045, MATS["steel"])

def major_b():
    """CoH-style break-out: oversized faceted steel star bursting past a blue enamel disc with chrome ring."""
    slab("Body", [circle(0.94)], 0.0, 0.14, 0.04, MATS["gunmetal"])
    slab("Ring", [circle(0.94), circle(0.82)], 0.1, 0.1, 0.035, MATS["chrome"])
    slab("Enamel", [circle(0.84)], 0.1, 0.05, 0.006, MATS["blue"])
    st = star(1.12, 0.4, cy=-0.02)
    faceted("StarBack", offset(st, -0.07), 0.14, 0.08, 0.0, MATS["gunmetal"], bevel=0.02)
    faceted("Star", st, 0.22, 0.06, 0.34, MATS["steel"], bevel=0.016)

def major_c():
    """Frontstahl badge: chamfered gunmetal plate, four hex nuts, recessed blue enamel roundel, faceted gold star."""
    pl = chamfer_rect(0.86, 0.86, 0.26)
    slab("Body", [pl], 0.0, 0.18, 0.05, MATS["gunmetal"])
    slab("Collar", [circle(0.7), circle(0.6)], 0.14, 0.09, 0.03, MATS["steel"])
    slab("Enamel", [circle(0.62)], 0.12, 0.08, 0.006, MATS["blue"])
    for i, (x, y) in enumerate([(-0.62, 0.62), (0.62, 0.62), (-0.62, -0.62), (0.62, -0.62)]):
        rivet(f"Nut{i}", x, y, 0.18, 0.075, MATS["steel"], hexnut=True)
    faceted("StarBack", offset(star(0.56, 0.23, cy=-0.01), -0.035), 0.19, 0.03, 0.0, MATS["gunmetal"], bevel=0.008)
    faceted("Star", star(0.56, 0.23, cy=-0.01), 0.21, 0.05, 0.2, MATS["gold"])

def bonus_a():
    """Gem shield: smaller round-bottom shield, chrome rim, green enamel, cut green glass diamond in a chrome bezel."""
    sh = xform(round_shield(), 1.0, 1.0, 0.0, 0.04)
    slab("Body", [sh], 0.0, 0.14, 0.045, MATS["gunmetal"])
    slab("Rim", [sh, offset(sh, 0.11)], 0.1, 0.11, 0.035, MATS["chrome"])
    slab("Enamel", [offset(sh, 0.09)], 0.1, 0.05, 0.006, MATS["green"])
    d = rhombus(0.36, 0.5, 0.0, 0.0, mids=True)
    slab("Bezel", [offset(d, -0.06)], 0.12, 0.08, 0.025, MATS["chrome"])
    slab("Foil", [d], 0.18, 0.02, 0.0, MATS["foil_green"])
    gem("Gem", d, 0.2, 0.04, 0.14, 0.12, MATS["gem_green"])

def bonus_b():
    """Diamond plate: rhombus standing on its point (own silhouette), chrome frame, green enamel, faceted chrome diamond, 4 rivets."""
    d = rhombus(0.78, 1.02)
    slab("Body", [d], 0.0, 0.14, 0.045, MATS["gunmetal"])
    slab("Rim", [d, offset(d, 0.13)], 0.1, 0.11, 0.035, MATS["chrome"])
    slab("Enamel", [offset(d, 0.11)], 0.1, 0.05, 0.006, MATS["green"])
    faceted("DiaBack", rhombus(0.36, 0.48), 0.14, 0.03, 0.0, MATS["gunmetal"], bevel=0.008)
    faceted("Dia", rhombus(0.31, 0.43, mids=True), 0.17, 0.04, 0.16, MATS["steel"], apex=(-0.03, 0.04))
    for i, (x, y) in enumerate([(0.0, 0.8), (0.0, -0.8), (0.58, 0.0), (-0.58, 0.0)]):
        rivet(f"Rivet{i}", x, y, 0.2, 0.04, MATS["steel"])

def bonus_c():
    """Brass medallion: knurled coin edge, green enamel field, green glass diamond set in a brass bezel."""
    slab("Body", [knurled(0.72, 0.025)], 0.0, 0.14, 0.02, MATS["brass"])
    slab("Ring", [circle(0.66), circle(0.56)], 0.1, 0.09, 0.03, MATS["brass"])
    slab("Enamel", [circle(0.58)], 0.1, 0.05, 0.006, MATS["green"])
    d = rhombus(0.3, 0.42, mids=True)
    slab("Bezel", [offset(d, -0.06)], 0.12, 0.07, 0.025, MATS["brass"])
    slab("Foil", [d], 0.17, 0.02, 0.0, MATS["foil_green"])
    gem("Gem", d, 0.19, 0.04, 0.13, 0.1, MATS["gem_green"])

DESIGNS = {
    "MajorA": major_a, "MajorB": major_b, "MajorC": major_c,
    "BonusA": bonus_a, "BonusB": bonus_b, "BonusC": bonus_c,
}

def main():
    global COLL
    sc = reset_scene()
    setup_world()
    setup_rig()
    build_mats()
    b = bpy.data.materials["Chrome"].node_tree.nodes["Principled BSDF"]
    print("BSDF inputs:", list(b.inputs.keys()))
    ids = IDS or list(DESIGNS)
    colls = {}
    for k in DESIGNS:
        COLL = bpy.data.collections.new(k)
        sc.collection.children.link(COLL)
        DESIGNS[k]()
        colls[k] = COLL
    for k in ids:
        for kk, c in colls.items():
            c.hide_render = (kk != k)
            c.hide_viewport = (kk != k)
        sc.render.filepath = os.path.join(OUT_DIR, f"Emblem_{k}.png")
        bpy.ops.render.render(write_still=True)
        print("RENDERED", sc.render.filepath)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT_DIR, "ObjectiveEmblems.blend"))

main()
