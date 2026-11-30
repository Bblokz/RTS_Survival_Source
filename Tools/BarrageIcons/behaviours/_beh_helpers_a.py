"""Helpers for the behaviour-icon PBR designs (AdrenalineShot, ArmorPiercing, BeingCommanded(_Icon), BeingHealed,
BeingRepaired). 2D outlines + relief builders ported from MissionObjectivePlates/build_emblems_blender.py, plus a few
extra materials. Call these only inside a build() passed to pbr_icon_lib.run() (L.COLL / L.MATS are set there)."""
import math, os
import bpy
from mathutils import Vector
import pbr_icon_lib as L


# ---------------------------------------------------------------- materials
def mat_enamel(name, top, bottom, rough=0.4, coat=0.7):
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
    mix.inputs["Fac"].default_value = 0.15
    nt.links.new(ramp.outputs["Color"], mix.inputs["Color1"])
    nt.links.new(n.outputs["Color"], mix.inputs["Color2"])
    nt.links.new(mix.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = rough
    L.bsdf_set(b, "Coat Weight", coat)
    L.bsdf_set(b, "Coat Roughness", 0.04)
    L.bsdf_set(b, "Coat IOR", 1.5)
    return m


def mat_glass(name, color, rough=0.02, ior=1.5, transmission=1.0):
    m, nt, b = L.new_mat(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["IOR"].default_value = ior
    L.bsdf_set(b, "Transmission Weight", transmission)
    return m


def mat_gem(name, color, emit=0.8, transmission=0.55):
    """Lit-from-within glass: facets facing the camera glow, slanted ones darker; hard coat flashes."""
    m, nt, b = L.new_mat(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Roughness"].default_value = 0.05
    b.inputs["IOR"].default_value = 1.6
    L.bsdf_set(b, "Transmission Weight", transmission)
    L.bsdf_set(b, "Coat Weight", 1.0)
    L.bsdf_set(b, "Coat Roughness", 0.0)
    lw = nt.nodes.new("ShaderNodeLayerWeight")
    lw.inputs["Blend"].default_value = 0.45
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (color[0] * 1.2, color[1] * 1.2, color[2] * 1.2, 1)
    ramp.color_ramp.elements[1].color = (color[0] * 0.1, color[1] * 0.1, color[2] * 0.1, 1)
    nt.links.new(lw.outputs["Facing"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Emission Color"])
    b.inputs["Emission Strength"].default_value = emit
    return m


def mat_plastic(name, color, rough=0.35, coat=0.0):
    m, nt, b = L.new_mat(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    L.rough_from_noise(nt, b, rough * 0.85, rough * 1.15, 12.0)
    L.bsdf_set(b, "Coat Weight", coat)
    L.bump(nt, b, 0.02, 50.0)
    return m


def mat_leather(name, color, dark):
    """Worn leather: dark creases, lighter scuffed high spots, grain bump."""
    m, nt, b = L.new_mat(name)
    n = L.noise(nt, 6.0, 8.0)
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (*dark, 1)
    ramp.color_ramp.elements[1].color = (*color, 1)
    ramp.color_ramp.elements[0].position = 0.3
    ramp.color_ramp.elements[1].position = 0.7
    nt.links.new(n.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Base Color"])
    L.rough_from_noise(nt, b, 0.38, 0.62, 10.0)
    vor = nt.nodes.new("ShaderNodeTexVoronoi")
    vor.inputs["Scale"].default_value = 140.0
    bp = nt.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = 0.25
    bp.inputs["Distance"].default_value = 0.01
    nt.links.new(vor.outputs["Distance"], bp.inputs["Height"])
    nt.links.new(bp.outputs["Normal"], b.inputs["Normal"])
    L.bsdf_set(b, "Sheen Weight", 0.2)
    return m


def mat_wood(name, light=(0.45, 0.25, 0.11), dark=(0.2, 0.09, 0.035)):
    """Varnished hardwood handle: stretched noise grain along local X."""
    m, nt, b = L.new_mat(name)
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (1.0, 14.0, 14.0)
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
    wv = nt.nodes.new("ShaderNodeTexWave")
    wv.wave_type = 'BANDS'
    wv.bands_direction = 'Y'
    wv.inputs["Scale"].default_value = 1.2
    wv.inputs["Distortion"].default_value = 6.0
    wv.inputs["Detail"].default_value = 3.0
    nt.links.new(mp.outputs["Vector"], wv.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (*dark, 1)
    ramp.color_ramp.elements[1].color = (*light, 1)
    nt.links.new(wv.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.42
    L.bsdf_set(b, "Coat Weight", 0.4)
    L.bsdf_set(b, "Coat Roughness", 0.15)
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
        e1, e2 = (p1 - p0), (p2 - p1)
        e1 = e1.normalized() if e1.length > 1e-9 else e2.normalized()
        e2 = e2.normalized() if e2.length > 1e-9 else e1
        n1, n2 = Vector((-e1.y, e1.x)), Vector((-e2.y, e2.x))
        m = (n1 + n2)
        m = m.normalized() if m.length > 1e-6 else n1
        s = d / max(m.dot(n1), 0.35)
        q = p1 + m * s
        out.append((q.x, q.y))
    return out


def xform(pts, sx=1.0, sy=None, tx=0.0, ty=0.0, rot=0.0):
    sy = sx if sy is None else sy
    c, s = math.cos(rot), math.sin(rot)
    out = []
    for x, y in pts:
        x, y = x * sx, y * sy
        out.append((x * c - y * s + tx, x * s + y * c + ty))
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


def gear(R, depth, teeth=10, top=0.38, root=0.52, n_arc=4):
    """Spur gear outline: trapezoid teeth. top/root = share of the pitch the tip / gap spans."""
    pts = []
    pitch = 2 * math.pi / teeth
    Rr = R - depth
    for t in range(teeth):
        a0 = t * pitch
        flank = (1.0 - top - root) / 2
        # root arc
        for k in range(n_arc + 1):
            a = a0 + pitch * root * k / n_arc
            pts.append((Rr * math.cos(a), Rr * math.sin(a)))
        a1 = a0 + pitch * (root + flank)
        for k in range(n_arc + 1):
            a = a1 + pitch * top * k / n_arc
            pts.append((R * math.cos(a), R * math.sin(a)))
    return ccw(pts)


def rounded_rect(hw, hh, r, n=8):
    pts = []
    for cx, cy, a0 in ((hw - r, hh - r, 0), (-hw + r, hh - r, 90), (-hw + r, -hh + r, 180), (hw - r, -hh + r, 270)):
        for k in range(n + 1):
            a = math.radians(a0 + 90 * k / n)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return ccw(pts)


def cross(arm, half, r=0.0, n=4):
    """Plus sign: arms reach +-arm, each arm +-half wide. r rounds the outer corners."""
    pts = []
    # go CCW starting at right arm bottom
    corners = [(arm, -half), (arm, half), (half, half), (half, arm), (-half, arm), (-half, half), (-arm, half),
               (-arm, -half), (-half, -half), (-half, -arm), (half, -arm), (half, -half)]
    outer = {0, 1, 3, 4, 6, 7, 9, 10}
    if r <= 0:
        return ccw(corners)
    for i, (x, y) in enumerate(corners):
        if i not in outer:
            pts.append((x, y))
            continue
        p0, p1, p2 = Vector(corners[i - 1]), Vector((x, y)), Vector(corners[(i + 1) % 12])
        d0, d2 = (p0 - p1).normalized(), (p2 - p1).normalized()
        a, b = p1 + d0 * r, p1 + d2 * r
        for k in range(n + 1):
            t = k / n
            q = (1 - t) ** 2 * a + 2 * (1 - t) * t * p1 + t * t * b
            pts.append((q.x, q.y))
    return ccw(pts)


# ---------------------------------------------------------------- 3D builders
def finalize_mesh_obj(name, me, mat, smooth_angle=35.0):
    o = bpy.data.objects.new(name, me)
    me.materials.append(mat)
    for p in me.polygons:
        p.use_smooth = True
    if hasattr(me, "use_auto_smooth"):
        me.use_auto_smooth = True
        me.auto_smooth_angle = math.radians(smooth_angle)
    return L.link(o)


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
    L.link(o)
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
    return L.link(o)


def dome(name, x, y, z0, r, mat, flat=0.6, segs=24, rings=8):
    """Half-sphere rivet / screw head, squashed to `flat` height."""
    me = bpy.data.meshes.new(name)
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
    o.scale = (r, r, r * flat)
    return o


def tube_curve(name, pts, radius, mat, res=6, taper=None, cyclic=False):
    """Poly curve through 3D points with a round bevel (cable, glow line, swoosh)."""
    cd = bpy.data.curves.new(name, 'CURVE')
    cd.dimensions = '3D'
    cd.bevel_depth = radius
    cd.bevel_resolution = res
    cd.use_fill_caps = True
    sp = cd.splines.new('POLY')
    sp.points.add(len(pts) - 1)
    for i, (p, c) in enumerate(zip(sp.points, pts)):
        p.co = (*c, 1)
        if taper:
            p.radius = taper(i / max(len(pts) - 1, 1))
    sp.use_cyclic_u = cyclic
    o = bpy.data.objects.new(name, cd)
    cd.materials.append(mat)
    L.link(o)
    return o


def parent_all(name, objs, loc=(0, 0, 0)):
    root = bpy.data.objects.new(name, None)
    L.link(root)
    for o in objs:
        o.parent = root
    root.location = loc
    return root


def ortho_cam(scale, z=12.0, tilt_y=0.0):
    """Top-down ortho camera; tilt_y > 0 moves it toward -Y so the subject is seen a little from the front."""
    return L.make_camera("Cam", True, scale, (0, -tilt_y, z), (0, 0, 0))


# ---------------------------------------------------------------- shadow edge fade
def _edge_fade_handler(scene, *_):
    """After the PNG is written, fade alpha to 0 near the frame border so the soft catcher shadow has no hard
    rectangle edge inside the hex. Subjects are framed with margin, so only shadow pixels are touched."""
    import numpy as np
    path = bpy.path.abspath(scene.render.filepath)
    if not os.path.exists(path):
        return
    img = bpy.data.images.load(path, check_existing=False)
    w, h = img.size
    px = np.array(img.pixels[:], dtype=np.float32).reshape(h, w, 4)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    d = np.minimum(np.minimum(xx, w - 1 - xx) / w, np.minimum(yy, h - 1 - yy) / h)
    fade = np.clip(d / EDGE_FADE, 0, 1)
    fade = fade * fade * (3 - 2 * fade)
    px[..., 3] *= fade
    img.pixels[:] = px.ravel()
    img.filepath_raw = path
    img.file_format = 'PNG'
    img.save()
    bpy.data.images.remove(img)
    print("EDGE_FADED", path)


EDGE_FADE = 0.14


def install_edge_fade(share=0.14):
    global EDGE_FADE
    EDGE_FADE = share
    bpy.app.handlers.render_write.append(_edge_fade_handler)


# ---------------------------------------------------------------- wrench outline
def _open_head(R, hw, s, d, alpha, n_arc=20, n_slot=10):
    """Open-end head centred at the origin, handle toward -X, jaw slot toward angle alpha (radians).
    Returns the CCW points from the bottom handle junction round the jaw to the top handle junction."""
    g = math.asin(min(hw / R, 0.99))
    b = math.asin(min(s / R, 0.99))
    u = Vector((math.cos(alpha), math.sin(alpha)))
    pts = []
    nv = Vector((-math.sin(alpha), math.cos(alpha)))
    flat = 0.32  # blunt jaw faces: the rim stops short of the slot and a flat face runs to the slot edge
    tm = math.sqrt(R * R - s * s) * 0.84
    a0, a1 = -math.pi + g, alpha - b - flat
    for k in range(n_arc + 1):
        a = a0 + (a1 - a0) * k / n_arc
        pts.append((R * math.cos(a), R * math.sin(a)))
    pts.append(((u * tm).x - s * nv.x, (u * tm).y - s * nv.y))
    c = u * d
    for k in range(n_slot + 1):
        a = alpha - math.pi / 2 - math.pi * k / n_slot
        pts.append((c.x + s * math.cos(a), c.y + s * math.sin(a)))
    pts.append(((u * tm).x + s * nv.x, (u * tm).y + s * nv.y))
    a0, a1 = alpha + b + flat, math.pi - g
    for k in range(n_arc + 1):
        a = a0 + (a1 - a0) * k / n_arc
        pts.append((R * math.cos(a), R * math.sin(a)))
    return pts


def wrench_outline(half_len=1.0, R=0.32, hw_head=0.14, hw_mid=0.1, slot=0.15, depth=0.02, alpha=math.radians(15),
                   left="open", R_left=None, alpha_left=None):
    """Wrench along X: open jaw at +X; left end 'open' (jaw toward -X) or 'ring' (closed ring, returns hole loop too).
    Returns [outline] or [outline, hole]."""
    right = [(x + half_len, y) for x, y in _open_head(R, hw_head, slot, depth, alpha)]
    pts = right + [(0.0, hw_mid)]
    Rl = R_left or R
    hole = None
    if left == "open":
        al = alpha if alpha_left is None else alpha_left
        lh = _open_head(Rl, hw_head, slot * Rl / R, depth, al)
        pts += [(-x - half_len, -y) for x, y in lh]
    else:
        g = math.asin(min(hw_head / Rl, 0.99))
        n = 40
        for k in range(n + 1):
            a = g + (2 * math.pi - 2 * g) * k / n
            pts.append((-half_len + Rl * math.cos(a), Rl * math.sin(a)))
        hole = [(-half_len + Rl * 0.52 * math.cos(math.pi * k / 6 + math.pi / 12) * (1.0 if k % 2 == 0 else 0.93),
                 Rl * 0.52 * math.sin(math.pi * k / 6 + math.pi / 12) * (1.0 if k % 2 == 0 else 0.93)) for k in range(12)]
    pts += [(0.0, -hw_mid)]
    return [ccw(pts)] + ([ccw(hole)] if hole else [])


# ---------------------------------------------------------------- AP round (ArmorPiercing A/B)
AP_R = 0.15


def ap_mats():
    if "ap_cap" not in L.MATS:
        L.MATS["ap_cap"] = mat_plastic("APCap", (0.012, 0.012, 0.014), 0.42, coat=0.2)


def ap_round(prefix, case=True, scale=1.0):
    """Armour-piercing round: brass case, black projectile, copper band, big black ballistic cap. Nose +Z, projectile base z 0."""
    R = AP_R
    ap_mats()
    M = L.MATS
    parent = bpy.data.objects.new(prefix, None)
    L.link(parent)
    parts = []
    # projectile body with a short ogive under the cap
    parts.append(L.lathe(prefix + "_Body", [(0.0, 0.5), (R * 0.7, 0.5), (R * 0.97, 0.42), (R, 0.36), (R, 0.02), (R * 0.9, 0.0), (0.0, 0.0)], M["black"]))
    parts.append(L.lathe(prefix + "_Drive", [(R * 1.0, 0.16), (R * 1.055, 0.15), (R * 1.055, 0.08), (R * 1.0, 0.07), (R * 0.9, 0.07), (R * 0.9, 0.16)], M["copper"], smooth=60))
    # black ballistic cap: blunt AP nose under a long pointed windshield
    cap = [(0.0, 0.98), (0.014, 0.975), (0.035, 0.955), (0.06, 0.915), (0.085, 0.86), (0.108, 0.79), (0.126, 0.71), (0.139, 0.62),
           (R * 1.012, 0.52), (R * 1.012, 0.38), (R * 0.95, 0.37), (0.0, 0.37)]
    parts.append(L.lathe(prefix + "_Cap", cap, M["ap_cap"]))
    if case:
        rc = R * 1.04
        prof = [(R * 0.99, 0.12), (R * 1.01, 0.1), (R * 1.01, 0.0), (rc, -0.06), (rc * 1.02, -0.88), (R * 1.0, -0.89),
                (R * 1.0, -0.91), (R * 1.15, -0.92), (R * 1.15, -0.96), (R * 1.1, -0.97), (0.0, -0.97)]
        parts.append(L.lathe(prefix + "_Case", prof, M["brass"]))
        parts.append(L.lathe(prefix + "_Primer", [(0.0, -0.973), (0.04, -0.973), (0.04, -0.965), (0.0, -0.965)], M["copper"], smooth=80))
    for p in parts:
        p.parent = parent
    parent.scale = (scale, scale, scale)
    return parent


def mat_glow(name, color, strength):
    """Pure emitter (black base) so the hue stays saturated under the Standard view transform."""
    m, nt, b = L.new_mat(name)
    b.inputs["Base Color"].default_value = (0, 0, 0, 1)
    b.inputs["Roughness"].default_value = 0.3
    L.bsdf_set(b, "Emission Color", (*color, 1))
    L.bsdf_set(b, "Emission Strength", strength)
    return m
