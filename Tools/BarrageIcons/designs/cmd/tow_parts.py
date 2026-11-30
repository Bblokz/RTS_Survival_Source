"""Shared parts for the LeaveCargo / Attach / Detach command icons (designs/cmd/<Icon>_<V>.py).
Builds on pbr_icon_lib (L). Models are built upright (Z up, side profile in the XZ plane, seen from -Y) and then
tipped toward the lib's near top-down camera with stand(), so the key/rim rig stays as on the barrage icons.

Pair rule: every Attach shows the coupling closed/engaged with an emissive-orange arrow pointing INTO the joint;
every Detach shows the same coupling pulled apart (visible gap) with a red-enamel arrow pointing AWAY."""
import bpy, math
from mathutils import Vector, Matrix, Quaternion
import pbr_icon_lib as L

RIM_BLUE = (0.72, 0.86, 1.0)     # cool rim for the blue hex (same on all nine icons)
EXTRA = {}


def mats():
    """Extra materials on top of L.MATS (call inside build())."""
    EXTRA["olive"] = L.mat_paint("OliveDrab", (0.1, 0.1, 0.045), 0.4, 0.55)
    EXTRA["emit_orange"] = emit_plate()
    EXTRA["grey"] = L.mat_paint("PanzerGrey", (0.17, 0.18, 0.18), 0.4, 0.55)
    EXTRA["enamel_red"] = L.mat_paint("EnamelRed", (0.42, 0.018, 0.012), 0.22, 0.32, wear_metal=(0.7, 0.7, 0.72))
    EXTRA["rubber"] = L.mat_paint("Rubber", (0.025, 0.025, 0.025), 0.6, 0.75, wear_metal=(0.05, 0.05, 0.05))
    EXTRA["canvas"] = canvas_mat()
    EXTRA["dunkelgelb"] = L.mat_paint("Dunkelgelb", (0.36, 0.28, 0.12), 0.42, 0.58)
    EXTRA["void"] = void_mat()
    EXTRA["steel"] = L.mat_metal("SteelLight", (0.7, 0.71, 0.74), 0.2, 0.34, 0.03)
    return EXTRA


def emit_plate():
    """Glowing orange enamel for arrow plates: dark base so the emission stays orange instead of clipping yellow."""
    m, nt, b = L.new_mat("EmitOrangePlate")
    b.inputs["Base Color"].default_value = (0.25, 0.05, 0.005, 1)
    b.inputs["Roughness"].default_value = 0.3
    L.bsdf_set(b, "Emission Color", (1.0, 0.26, 0.02, 1))
    L.bsdf_set(b, "Emission Strength", 0.75)
    return m


def void_mat():
    m, nt, b = L.new_mat("Void")
    b.inputs["Base Color"].default_value = (0.004, 0.004, 0.004, 1)
    b.inputs["Roughness"].default_value = 0.95
    L.bsdf_set(b, "Specular IOR Level", 0.1)
    L.bsdf_set(b, "Specular", 0.1)
    return m


def canvas_mat():
    m, nt, b = L.new_mat("Canvas")
    n = L.noise(nt, 40.0, 4.0)
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (0.2, 0.19, 0.11, 1)
    ramp.color_ramp.elements[1].color = (0.3, 0.28, 0.17, 1)
    nt.links.new(n.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.85
    L.bump(nt, b, 0.12, 120.0)
    return m


# ---------------------------------------------------------------- helpers
def empty(name, parent=None, loc=(0, 0, 0)):
    e = bpy.data.objects.new(name, None)
    L.link(e)
    e.location = loc
    if parent:
        e.parent = parent
    return e


def parent_all(objs, p):
    for o in objs:
        o.parent = p
    return objs


def stand(name="Root", tilt=72.0, lift=0.5, yaw=0.0):
    """Root empty that tips an upright model (Z up, front = -Y) toward the top-down camera.
    tilt 90 = side profile flat to the camera, smaller = see more of the top."""
    r = empty(name)
    r.rotation_euler = (-math.radians(tilt), 0, 0)
    r.location = (0, 0, lift)
    if yaw:
        y = empty(name + "_Yaw", r)
        y.rotation_euler = (0, 0, math.radians(yaw))
        return y
    return r


def tube(name, pts, radius, mat, radii=None, cyclic=False, res=8, caps=True):
    """Round bar along a polyline of 3D points (optional per-point radius scale)."""
    cd = bpy.data.curves.new(name, 'CURVE')
    cd.dimensions = '3D'
    cd.bevel_depth = radius
    cd.bevel_resolution = res
    cd.use_fill_caps = caps
    sp = cd.splines.new('POLY')
    sp.points.add(len(pts) - 1)
    for i, p in enumerate(pts):
        sp.points[i].co = (p[0], p[1], p[2], 1)
        sp.points[i].radius = radii[i] if radii else 1.0
    sp.use_cyclic_u = cyclic
    sp.use_smooth = True
    cd.materials.append(mat)
    return L.link(bpy.data.objects.new(name, cd))


def arc(c, R, a0, a1, n, plane="XZ"):
    out = []
    for i in range(n + 1):
        a = math.radians(a0 + (a1 - a0) * i / n)
        if plane == "XZ":
            out.append((c[0] + R * math.cos(a), c[1], c[2] + R * math.sin(a)))
        else:
            out.append((c[0] + R * math.cos(a), c[1] + R * math.sin(a), c[2]))
    return out


def stadium(L_, W, n=14):
    """Chain-link centreline in the XY plane: straight length L_ between semicircles of radius W/2."""
    r = W / 2
    h = L_ / 2
    pts = arc((h, 0, 0), r, -90, 90, n, "XY") + arc((-h, 0, 0), r, 90, 270, n, "XY")
    return pts


def poly_prism(name, outline, thick, mat, bevel=0.025):
    """Extrude a 2D outline (XY, counter-clockwise) to thickness along Z (centred), bevelled."""
    n = len(outline)
    v = [(x, y, -thick / 2) for x, y in outline] + [(x, y, thick / 2) for x, y in outline]
    f = [tuple(reversed(range(n))), tuple(range(n, 2 * n))]
    for i in range(n):
        j = (i + 1) % n
        f.append((i, j, n + j, n + i))
    me = bpy.data.meshes.new(name)
    me.from_pydata(v, [], f)
    me.validate()
    me.update()
    me.materials.append(mat)
    o = L.link(bpy.data.objects.new(name, me))
    m = o.modifiers.new("Bevel", 'BEVEL')
    m.width = bevel
    m.segments = 4
    m.limit_method = 'ANGLE'
    o.modifiers.new("WN", 'WEIGHTED_NORMAL')
    for p in me.polygons:
        p.use_smooth = True
    if hasattr(me, "use_auto_smooth"):
        me.use_auto_smooth = True
        me.auto_smooth_angle = math.radians(35)
    return o


def arrow(name, length, mat, shaft_w=0.22, head_w=0.5, head_len=0.36, thick=0.1, bevel=0.03):
    """Thick bevelled arrow plate pointing +X, tail at x 0, lying in XY (face toward +Z)."""
    s, h = shaft_w / 2, head_w / 2
    xb = length - head_len
    outline = [(0, -s), (xb, -s), (xb, -h), (length, 0), (xb, h), (xb, s), (0, s)]
    return poly_prism(name, outline, thick, mat, bevel)


def face_cam(o, loc, angle_deg, parent=None):
    """Place an XY-lying plate (e.g. arrow) so it lies flat toward the camera, pointing at angle_deg on screen."""
    o.location = loc
    o.rotation_euler = (0, 0, math.radians(angle_deg))
    if parent:
        o.parent = parent
    return o


def plate_xz(o, loc, ang_deg, parent):
    """Stand an XY-lying plate (arrow) up in the model's XZ plane facing -Y (the camera), pointing ang_deg."""
    e = empty(o.name + "_XZ", parent, loc)
    e.rotation_euler = (math.pi / 2, 0, 0)
    o.parent = e
    o.rotation_euler = (0, 0, math.radians(ang_deg))
    return o


def attach_arrow(name, length, loc, ang_deg, parent, **kw):
    return plate_xz(arrow(name, length, EXTRA["emit_orange"], **kw), loc, ang_deg, parent)


def detach_arrow(name, length, loc, ang_deg, parent, **kw):
    return plate_xz(arrow(name, length, EXTRA["enamel_red"], **kw), loc, ang_deg, parent)


def cyl(name, r, depth, loc, mat, rot=(0, 0, 0), verts=48):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=depth, location=loc, rotation=rot)
    o = bpy.context.active_object
    L.rehome(o)
    o.name = name
    o.data.materials.append(mat)
    m = o.modifiers.new("Bevel", 'BEVEL')
    m.width = min(r, depth) * 0.12
    m.segments = 3
    m.limit_method = 'ANGLE'
    bpy.ops.object.shade_smooth()
    if hasattr(o.data, "use_auto_smooth"):
        o.data.use_auto_smooth = True
        o.data.auto_smooth_angle = math.radians(40)
    return o


def bolt_row(prefix, pts, r, mat, axis_rot=(math.pi / 2, 0, 0)):
    out = []
    for i, p in enumerate(pts):
        out.append(cyl(f"{prefix}{i}", r, r * 0.8, p, mat, axis_rot, 6))
    return out


# ---------------------------------------------------------------- tow hook + lunette (Attach/Detach A)
def hook_coupling(coupled, root, ring_yaw=35):
    """Vehicle pintle (J hook horn up) on an olive rear plate; lunette eye + drawbar of a gun.
    Built upright in XZ, hook bowl centred near x 0."""
    E, M = EXTRA, L.MATS
    parts = []
    # rear plate of the towing vehicle (right)
    parts.append(L.bar("Plate", (0.28, 0.9, 1.25), (1.12, 0.0, 1.05), E["olive"], bevel=0.04))
    parts += bolt_row("PBolt", [(0.97, -0.46, z) for z in (0.6, 1.5)], 0.06, M["steel"])
    # shank + collar nut
    parts.append(cyl("Shank", 0.15, 0.75, (0.62, 0, 1.25), E["steel"], (0, math.pi / 2, 0)))
    parts.append(cyl("Collar", 0.22, 0.14, (0.93, 0, 1.25), M["gunmetal"], (0, math.pi / 2, 0), 6))
    # hook horn: down around the bowl and up to a tapering point
    R = 0.36
    c = (0.0, 0.0, 0.98)
    pts = [(0.36, 0, 1.25), (0.36, 0, 1.1)] + arc(c, R, -2, -180, 40) + [(-0.37, 0, 1.12), (-0.36, 0, 1.24)]
    radii = [1.0, 1.0] + [1.0 + 0.18 * math.sin(math.pi * i / 40) for i in range(41)] + [0.78, 0.5]
    parts.append(tube("Horn", pts, 0.13, E["steel"], radii))
    # spring latch across the mouth (closed) or flipped up (open)
    piv = empty("LatchPivot", None, (0.36, 0, 1.42))
    lat = L.bar("Latch", (0.78, 0.2, 0.13), (-0.36, 0, 0), M["gunmetal"], bevel=0.025)
    lat.parent = piv
    piv.rotation_euler = (0, math.radians(-22 if coupled else 68), 0)
    parts.append(cyl("LatchPin", 0.07, 0.24, (0.36, 0, 1.42), M["brass"], (math.pi / 2, 0, 0), 24))
    parts.append(piv)
    # lunette eye: hangs on the bowl when coupled, lifted up-left out of the hook when not
    eye = empty("Eye")
    Rr, rr = 0.3, 0.085
    ring = L.torus("Ring", Rr, rr, (0, 0, 0), M["steel"], (math.pi / 2, 0, 0))
    ring.parent = eye
    # drawbar radial in the ring plane, toward the lower left (toward the gun)
    a = math.radians(-145)
    dirv = Vector((math.cos(a), 0, math.sin(a)))
    p0 = dirv * (Rr + rr * 0.6)
    db = L.lathe("Drawbar", [(0.0, 1.5), (0.1, 1.5), (0.1, 0.25), (0.14, 0.2), (0.14, 0.0), (0.0, 0.0)], E["olive"], 48)
    L.aim(db, p0, dirv)
    db.parent = eye
    parts.append(eye)
    if coupled:
        eye.location = (0.0, 0, (0.98 - R) + 0.13 * 1.18 - (Rr - rr))   # inner top of the ring on the bowl
        eye.rotation_euler = (0, 0, math.radians(ring_yaw))
    else:
        eye.location = (-1.0, 0, 1.85)
        eye.rotation_euler = (0, math.radians(-12), math.radians(ring_yaw))
    parent_all([o for o in parts if o.parent is None], root)
    return parts


# ---------------------------------------------------------------- forged chain (Attach/Detach B)
LINK_L, LINK_W, LINK_R = 0.62, 0.56, 0.135
PITCH = LINK_L + LINK_W - 2 * LINK_R


def link(name, mat, loc, standing, gap=None):
    """One chain link along X. standing: in the XZ plane, else flat in XY. gap: (a0, a1) degrees cut out of the
    right-hand round end (an opened/broken link)."""
    if gap:
        r = LINK_W / 2
        h = LINK_L / 2
        pts = arc((h, 0, 0), r, gap[1], 90, 10, "XY") + arc((-h, 0, 0), r, 90, 270, 16, "XY") +             arc((h, 0, 0), r, -90, gap[0], 10, "XY")
        o = tube(name, pts, LINK_R, mat, cyclic=False)
    else:
        o = tube(name, stadium(LINK_L, LINK_W), LINK_R, mat, cyclic=True)
    o.location = loc
    if standing:
        o.rotation_euler = (math.pi / 2, 0, 0)
    return o


def chain(coupled, root, mat=None, mid_mat=None):
    """Three links; the middle one is the accent (brass when coupled, red enamel and broken open when not)."""
    mat = mat or EXTRA["steel"]
    out = [link("Link0", mat, (-PITCH, 0, 0), False)]
    if coupled:
        out.append(link("Link1", mid_mat or L.MATS["brass"], (0.0, 0, 0), True))
        out.append(link("Link2", mat, (PITCH, 0, 0), False))
    else:
        out.append(link("Link1", mid_mat or EXTRA["enamel_red"], (0.0, 0, 0), True, gap=(-42, 42)))
        l2 = link("Link2", mat, (PITCH + 0.7, 0.12, 0.0), False)
        l2.rotation_euler = (0, 0, math.radians(-14))
        out.append(l2)
    parent_all(out, root)
    return out


# ---------------------------------------------------------------- field gun + truck (Attach/Detach C)
def beam(name, a, b, w, h, mat, bevel=0.015):
    a, b = Vector(a), Vector(b)
    d = b - a
    o = L.bar(name, (d.length, w, h), (a + b) / 2, mat, bevel=bevel)
    o.rotation_mode = 'QUATERNION'
    o.rotation_quaternion = d.to_track_quat('X', 'Z')
    return o


def wheel(prefix, R, w, loc, tyre, rim, hub, back=False):
    hw = w / 2
    t = L.lathe(prefix + "_Tyre", [(R * 0.7, hw * 0.9), (R * 0.93, hw), (R, hw * 0.6), (R, -hw * 0.6), (R * 0.93, -hw),
                                     (R * 0.7, -hw * 0.9)], tyre, 64)
    r = L.lathe(prefix + "_Rim", [(R * 0.72, hw * 0.85), (R * 0.45, hw * 0.55), (R * 0.22, hw * 0.75), (R * 0.22, -hw * 0.6),
                                    (R * 0.72, -hw * 0.8)], rim, 48)
    h = L.lathe(prefix + "_Hub", [(0.0, hw * 1.25), (R * 0.12, hw * 1.2), (R * 0.2, hw * 0.8), (R * 0.2, 0.0), (0.0, 0.0)], hub, 24)
    e = empty(prefix, None, loc)
    for o in (t, r, h):
        o.parent = e
    e.rotation_euler = ((math.pi / 2) if back else (-math.pi / 2), 0, 0)   # hub cap faces outward
    return e


def field_gun(prefix, parent, loc=(0, 0, 0), trail_lift=0.0, scale=1.0):
    """Small PaK-style AT gun, muzzle toward -X, axle at wheel height, closed trail toward +X ending in a lunette.
    trail_lift: degrees the gun is rocked about the axle (positive raises the trail end)."""
    E, M = EXTRA, L.MATS
    R = 0.3
    g = empty(prefix, parent, loc)
    g.scale = (scale, scale, scale)
    rock = empty(prefix + "_Rock", g, (0, 0, R))
    rock.rotation_euler = (0, -math.radians(trail_lift), 0)
    paint = E["dunkelgelb"]
    parts = []
    for side, y in (("F", -0.34), ("B", 0.34)):
        parts.append(wheel(f"{prefix}_W{side}", R, 0.12, (0, y, 0), E["rubber"], paint, M["steel"], side == "B"))
    parts.append(cyl(prefix + "_Axle", 0.04, 0.62, (0, 0, 0), M["gunmetal"], (math.pi / 2, 0, 0), 16))
    sh = L.bar(prefix + "_Shield", (0.04, 0.9, 0.62), (-0.1, 0, 0.3), paint, bevel=0.015)
    sh.rotation_euler = (0, math.radians(-14), 0)
    parts.append(sh)
    parts.append(beam(prefix + "_Cradle", (-0.3, 0, 0.18), (0.3, 0, 0.16), 0.16, 0.14, paint))
    br = L.lathe(prefix + "_Barrel", [(0.0, 1.45), (0.095, 1.45), (0.095, 1.28), (0.06, 1.28), (0.052, 1.25), (0.046, 0.5),
                                       (0.068, 0.42), (0.068, 0.0), (0.0, 0.0)], paint, 32)
    L.aim(br, (0.1, 0, 0.2), (-1, 0, 0.06))
    parts.append(br)
    for y in (-0.1, 0.1):
        parts.append(beam(f"{prefix}_Trail{y}", (0.05, y * 2.2, -0.05), (1.22, y * 0.25, -0.2), 0.08, 0.1, paint))
    parts.append(beam(prefix + "_Spade", (1.15, -0.09, -0.24), (1.15, 0.09, -0.24), 0.07, 0.14, M["gunmetal"]))
    parts.append(L.torus(prefix + "_Lunette", 0.085, 0.03, (1.32, 0, -0.2), M["steel"]))
    parent_all(parts, rock)
    return g


def truck(prefix, parent, loc=(0, 0, 0), gate_open=False):
    """Compact Opel-Blitz-like truck, rear (with pintle) at local x 0, cab toward +X."""
    E, M = EXTRA, L.MATS
    t = empty(prefix, parent, loc)
    P, C = E["olive"], E["canvas"]
    parts = []
    R = 0.3
    for x in (0.55, 1.65):
        for side, y in (("F", -0.42), ("B", 0.42)):
            parts.append(wheel(f"{prefix}_W{x}{side}", R, 0.16, (x, y, R), E["rubber"], P, M["steel"], side == "B"))
    parts.append(L.bar(prefix + "_Chassis", (1.95, 0.6, 0.12), (1.0, 0, 0.42), M["gunmetal"], bevel=0.02))
    parts.append(L.bar(prefix + "_Bed", (1.25, 1.0, 0.3), (0.66, 0, 0.66), P, bevel=0.025))
    parts.append(L.bar(prefix + "_Tilt", (1.27, 1.02, 0.56), (0.66, 0, 1.06), C, bevel=0.14))
    for i, x in enumerate((0.08, 0.66, 1.24)):     # tilt hoops / straps over the canvas
        parts.append(L.bar(f"{prefix}_Hoop{i}", (0.05, 1.05, 0.58), (x, 0, 1.06), C, bevel=0.14))
    if gate_open:
        gp = empty(prefix + "_GateHinge", None, (0.03, 0, 0.52))
        gate = L.bar(prefix + "_Gate", (0.045, 1.0, 0.3), (0, 0, 0.15), P, bevel=0.015)
        gate.parent = gp
        for i, y in enumerate((-0.32, 0.0, 0.32)):
            rib = L.bar(f"{prefix}_GateRib{i}", (0.03, 0.05, 0.28), (-0.03, y, 0.15), P, bevel=0.01)
            rib.parent = gp
        gp.rotation_euler = (0, -math.radians(100), 0)
        parts.append(gp)
        # open back of the canvas: dark load space + rolled-up rear flap
        parts.append(L.bar(prefix + "_Hold", (0.02, 0.86, 0.66), (0.02, 0, 0.98), EXTRA["void"], bevel=0.005))
        parts.append(L.bar(prefix + "_HoldFloor", (0.3, 0.9, 0.02), (0.15, 0, 0.815), EXTRA["void"], bevel=0.005))
        parts.append(cyl(prefix + "_Roll", 0.07, 1.0, (-0.02, 0, 1.3), C, (math.pi / 2, 0, 0), 24))
    else:
        parts.append(L.bar(prefix + "_Gate", (0.04, 1.0, 0.3), (0.02, 0, 0.66), P, bevel=0.015))
    parts.append(L.bar(prefix + "_Cab", (0.55, 0.92, 0.62), (1.6, 0, 0.92), P, bevel=0.06))
    parts.append(L.bar(prefix + "_Hood", (0.55, 0.7, 0.36), (2.1, 0, 0.8), P, bevel=0.08))
    parts.append(L.bar(prefix + "_Glass", (0.03, 0.78, 0.22), (1.87, 0, 1.1), M["gunmetal"], bevel=0.01))
    parts.append(L.bar(prefix + "_Rear", (0.1, 1.0, 0.14), (0.02, 0, 0.42), M["gunmetal"], bevel=0.02))
    parts.append(cyl(prefix + "_Pintle", 0.05, 0.22, (-0.1, 0, 0.4), E["steel"], (0, math.pi / 2, 0), 24))
    parts.append(tube(prefix + "_Hook", [(-0.2, 0, 0.4)] + arc((-0.25, 0, 0.4), 0.06, 0, -180, 10) + [(-0.31, 0, 0.47)],
                      0.035, E["steel"]))
    parent_all(parts, t)
    return t


# ---------------------------------------------------------------- sculpted soldier miniature (LeaveCargo)
def _cap(mb, a, b, r, stiff=2.0):
    a, b = Vector(a), Vector(b)
    d = b - a
    e = mb.elements.new()
    e.type = 'CAPSULE'
    e.co = (a + b) / 2
    e.size_x = max(d.length / 2, 1e-3)
    e.radius = r
    e.stiffness = stiff
    e.rotation = d.normalized().to_track_quat('X', 'Z')
    return e


def _ball(mb, c, r, stiff=2.0):
    e = mb.elements.new()
    e.type = 'BALL'
    e.co = c
    e.radius = r
    e.stiffness = stiff
    return e


def _mirror_y(p):
    return (p[0], -p[1], p[2])


POSES = {
    # joints in figure space (height ~1, facing +X, feet on z 0); L = +Y side
    "walk": dict(pelvis=(0.0, 0, 0.5), chest=(0.04, 0, 0.74), head=(0.07, 0, 0.92),
                 hipL=(0.0, 0.06, 0.48), kneeL=(0.12, 0.06, 0.28), ankleL=(0.17, 0.06, 0.05),
                 hipR=(0.0, -0.06, 0.48), kneeR=(-0.05, -0.06, 0.27), ankleR=(-0.17, -0.06, 0.07),
                 shL=(0.03, 0.13, 0.76), elL=(-0.06, 0.15, 0.6), haL=(-0.08, 0.15, 0.45),
                 shR=(0.03, -0.13, 0.76), elR=(0.13, -0.15, 0.62), haR=(0.22, -0.13, 0.52)),
    "stepdown": dict(pelvis=(0.0, 0, 0.5), chest=(0.06, 0, 0.73), head=(0.1, 0, 0.9),
                     hipL=(0.0, 0.06, 0.48), kneeL=(0.16, 0.06, 0.3), ankleL=(0.2, 0.06, 0.04),
                     hipR=(0.0, -0.06, 0.48), kneeR=(-0.02, -0.06, 0.3), ankleR=(-0.16, -0.06, 0.2),
                     shL=(0.05, 0.13, 0.75), elL=(-0.02, 0.17, 0.58), haL=(0.02, 0.18, 0.44),
                     shR=(0.05, -0.13, 0.75), elR=(0.17, -0.16, 0.66), haR=(0.3, -0.15, 0.62)),
    "climb": dict(pelvis=(0.0, 0, 0.5), chest=(0.02, 0, 0.74), head=(0.03, 0, 0.93),
                  hipL=(0.0, 0.06, 0.48), kneeL=(0.08, 0.06, 0.3), ankleL=(0.05, 0.06, 0.05),
                  hipR=(0.0, -0.06, 0.48), kneeR=(0.08, -0.06, 0.3), ankleR=(0.05, -0.06, 0.05),
                  shL=(0.02, 0.13, 0.77), elL=(0.06, 0.2, 0.62), haL=(0.16, 0.22, 0.56),
                  shR=(0.02, -0.13, 0.77), elR=(0.05, -0.2, 0.96), haR=(0.08, -0.2, 1.13)),
}


def soldier(name, mat, loc=(0, 0, 0), yaw=0.0, scale=1.0, pose="walk", parent=None, rifle=None):
    """Statue-like soldier miniature (metaball body, lathed Stahlhelm, rifle) in one material, facing +X."""
    P = POSES[pose]
    mb = bpy.data.metaballs.new(name)
    mb.resolution = 0.02
    mb.render_resolution = 0.006
    mb.threshold = 0.6
    body = L.link(bpy.data.objects.new(name, mb))
    mb.materials.append(mat)
    # torso: pelvis -> chest, shoulders, neck, head
    _cap(mb, P["pelvis"], P["chest"], 0.13)
    _ball(mb, P["pelvis"], 0.14)
    _cap(mb, P["shL"], P["shR"], 0.085)
    _cap(mb, P["chest"], P["head"], 0.055)
    _ball(mb, P["head"], 0.11, 3.0)
    for s in "LR":
        _cap(mb, P["hip" + s], P["knee" + s], 0.085)
        _cap(mb, P["knee" + s], P["ankle" + s], 0.07)
        a = Vector(P["ankle" + s])
        _cap(mb, a + Vector((-0.02, 0, -0.01)), a + Vector((0.08, 0, -0.025)), 0.06)   # boot
        _cap(mb, P["sh" + s], P["el" + s], 0.062)
        _cap(mb, P["el" + s], P["ha" + s], 0.055)
        _ball(mb, P["ha" + s], 0.06)
    root = empty(name + "_Root", parent, loc)
    root.rotation_euler = (0, 0, math.radians(yaw))
    root.scale = (scale, scale, scale)
    body.parent = root
    # Stahlhelm: dome + flared neck guard
    h = Vector(P["head"])
    helm = L.lathe(name + "_Helm", [(0.0, 0.085), (0.035, 0.083), (0.06, 0.07), (0.075, 0.045), (0.08, 0.015),
                                    (0.088, -0.01), (0.1, -0.03), (0.095, -0.036), (0.07, -0.01), (0.0, -0.01)], mat, 48)
    helm.location = h + Vector((-0.005, 0, 0.022))
    helm.rotation_euler = (0, math.radians(-8), 0)
    helm.parent = root
    out = [body, helm]
    if rifle is None:
        rifle = pose != "climb"
    if rifle:
        ha = Vector(P["haR"])
        rf = L.lathe(name + "_Rifle", [(0.0, 0.62), (0.012, 0.62), (0.012, 0.3), (0.022, 0.25), (0.024, 0.0), (0.0, 0.0)],
                     mat, 16)
        L.aim(rf, ha + Vector((-0.12, 0, -0.08)), Vector((0.55, 0, 0.9)))
        rf.parent = root
        out.append(rf)
    return root


# ---------------------------------------------------------------- armoured rear door (LeaveCargo A)
def rear_door_hull(prefix, parent, open_deg=112):
    """Half-track-like hull block, rear face at x 0 with an open door (hinge on the far side, leaf swung back)."""
    E, M = EXTRA, L.MATS
    P = E["olive"]
    parts = []
    parts.append(L.bar(prefix + "_Hull", (1.0, 1.25, 0.82), (-0.5, 0, 0.62), P, bevel=0.03))
    parts.append(L.bar(prefix + "_Skirt", (1.0, 1.3, 0.22), (-0.5, 0, 0.13), M["gunmetal"], bevel=0.03))
    # opening: dark interior + frame
    parts.append(L.bar(prefix + "_Dark", (0.02, 0.62, 0.66), (0.006, -0.02, 0.6), M["black"], bevel=0.005))
    for nm, sz, lc in (("FrT", (0.06, 0.74, 0.07), (0.02, -0.02, 0.95)), ("FrB", (0.08, 0.74, 0.07), (0.03, -0.02, 0.26)),
                       ("FrL", (0.06, 0.07, 0.72), (0.02, 0.34, 0.6)), ("FrR", (0.06, 0.07, 0.72), (0.02, -0.38, 0.6))):
        parts.append(L.bar(prefix + "_" + nm, sz, lc, P, bevel=0.012))
    piv = empty(prefix + "_Hinge", None, (0.03, 0.37, 0.6))
    leaf = L.bar(prefix + "_Leaf", (0.06, 0.64, 0.68), (0.03, -0.33, 0), P, bevel=0.015)
    leaf.parent = piv
    handle = L.bar(prefix + "_Handle", (0.04, 0.03, 0.16), (0.08, -0.52, 0.0), M["steel"], bevel=0.01)
    handle.parent = piv
    for z in (-0.22, 0.22):
        c = cyl(f"{prefix}_HingeK{z}", 0.03, 0.1, (0, 0, z), M["steel"], (0, 0, 0), 16)
        c.parent = piv
    piv.rotation_euler = (0, 0, math.radians(open_deg))
    parts.append(piv)
    parent_all([o for o in parts if o.parent is None], parent)
    return parts


# ---------------------------------------------------------------- tank turret with open hatch (LeaveCargo C)
def turret_hatch(prefix, parent, hatch_open=105, scale=0.6, deck=0.35):
    """Olive tank deck + turret seen from above, commander cupola with its lid flung open, gun to -X.
    Returns the hole centre (x, y, z) in parent space."""
    E, M = EXTRA, L.MATS
    P = E["olive"]
    hull = L.bar(prefix + "_Deck", (2.3, 1.6, deck), (0.15, 0, deck / 2), P, bevel=0.04)
    hull.parent = parent
    for i, y in enumerate((-0.6, 0.6)):
        g = L.bar(f"{prefix}_Grille{i}", (0.5, 0.3, 0.03), (0.98, y * 0.9, deck + 0.01), M["gunmetal"], bevel=0.01)
        g.parent = parent
    sp = empty(prefix + "_Scale", parent, (-0.15, 0, deck))
    sp.scale = (scale, scale, scale)
    parent = sp
    parts = []
    tur = L.lathe(prefix + "_Turret", [(0.0, 0.62), (0.7, 0.62), (0.86, 0.56), (0.95, 0.4), (1.0, 0.1), (1.0, 0.0), (0.0, 0.0)], P, 72, 25)
    tur.scale = (1.15, 0.95, 1.0)
    parts.append(tur)
    parts.append(L.lathe(prefix + "_Ring", [(0.0, 0.0), (1.12, 0.0), (1.12, -0.12), (0.0, -0.12)], M["gunmetal"], 72, 25))
    mant = L.bar(prefix + "_Mantlet", (0.3, 0.62, 0.36), (-1.12, 0, 0.3), P, bevel=0.06)
    parts.append(mant)
    br = L.lathe(prefix + "_Gun", [(0.0, 1.5), (0.085, 1.5), (0.085, 1.32), (0.06, 1.3), (0.055, 0.2), (0.09, 0.15), (0.09, 0.0), (0.0, 0.0)], P, 32)
    L.aim(br, (-1.2, 0, 0.3), (-1, 0, 0))
    parts.append(br)
    # cupola: raised ring with vision-block bumps, dark opening
    cx, cy = 0.35, 0.15
    parts.append(L.lathe(prefix + "_Cupola", [(0.3, 0.86), (0.4, 0.86), (0.42, 0.8), (0.42, 0.6), (0.3, 0.6)], P, 64, 25))
    parts[-1].location = (cx, cy, 0)
    for i in range(7):
        a = 2 * math.pi * i / 7
        v = L.bar(f"{prefix}_Vis{i}", (0.05, 0.12, 0.08), (cx + 0.42 * math.cos(a), cy + 0.42 * math.sin(a), 0.74), M["gunmetal"], bevel=0.012)
        v.rotation_euler = (0, 0, a)
        parts.append(v)
    hole = cyl(prefix + "_Hole", 0.31, 0.02, (cx, cy, 0.8), E["void"], (0, 0, 0), 48)
    parts.append(hole)
    hp = empty(prefix + "_LidHinge", None, (cx + 0.36, cy, 0.88))
    lid = L.lathe(prefix + "_Lid", [(0.0, 0.07), (0.25, 0.065), (0.34, 0.04), (0.35, 0.0), (0.0, 0.0)], P, 64, 25)
    lid.location = (-0.36, 0, 0)
    lid.parent = hp
    hp.rotation_euler = (0, math.radians(hatch_open), 0)
    parts.append(hp)
    parts.append(cyl(prefix + "_LidHingeK", 0.04, 0.22, (cx + 0.36, cy, 0.88), M["steel"], (math.pi / 2, 0, 0), 16))
    parent_all([o for o in parts if o.parent is None], parent)
    return (-0.15 + cx * scale, cy * scale, deck + 0.8 * scale)
