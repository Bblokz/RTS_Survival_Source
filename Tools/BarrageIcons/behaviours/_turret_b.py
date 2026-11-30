"""Procedural WWII German-style tank turret for the CrewStunned icons (no insignia).
Faceted sloped armour shell (convex hull + bevel), turret ring, box mantlet with bolts, long barrel with a sleeve and a
double-baffle muzzle brake, commander's cupola with vision blocks and a split hatch, roof hatch, rear stowage bin.
Paint: worn field grey with chipped edges (Cycles pointiness + noise) and dust on up-facing surfaces.
Local frame: +X = gun direction, +Z up, turret roof at z ~0.55. Only call inside build()."""
import math
import bpy, bmesh
from mathutils import Vector, Matrix
import pbr_icon_lib as L
import _beh_helpers_b as H


def mat_turret_paint(name, color=(0.075, 0.08, 0.075), dust=(0.3, 0.26, 0.2)):
    m, nt, b = L.new_mat(name)
    nodes, links = nt.nodes, nt.links
    geo = nodes.new("ShaderNodeNewGeometry")
    # chipped edges: pointiness boosted by noise
    bev = nodes.new("ShaderNodeBevel")
    bev.inputs["Radius"].default_value = 0.05
    bev.samples = 8
    dot = nodes.new("ShaderNodeVectorMath"); dot.operation = 'DOT_PRODUCT'
    links.new(bev.outputs["Normal"], dot.inputs[0]); links.new(geo.outputs["Normal"], dot.inputs[1])
    pr = nodes.new("ShaderNodeMapRange")
    pr.inputs["From Min"].default_value = 0.995
    pr.inputs["From Max"].default_value = 0.94
    links.new(dot.outputs["Value"], pr.inputs["Value"])
    nz = L.noise(nt, 22.0, 8.0)
    mul = nodes.new("ShaderNodeMath"); mul.operation = 'MULTIPLY'
    links.new(pr.outputs["Result"], mul.inputs[0]); links.new(nz.outputs["Fac"], mul.inputs[1])
    nz2 = L.noise(nt, 9.0, 10.0)
    spots = nodes.new("ShaderNodeMapRange")
    spots.inputs["From Min"].default_value = 0.66
    spots.inputs["From Max"].default_value = 0.69
    links.new(nz2.outputs["Fac"], spots.inputs["Value"])
    chip = nodes.new("ShaderNodeMath"); chip.operation = 'MAXIMUM'
    links.new(mul.outputs["Value"], chip.inputs[0]); links.new(spots.outputs["Result"], chip.inputs[1])
    ch = nodes.new("ShaderNodeMapRange")
    ch.inputs["From Min"].default_value = 0.32
    ch.inputs["From Max"].default_value = 0.4
    links.new(chip.outputs["Value"], ch.inputs["Value"])
    # dust on up-facing surfaces, broken by noise
    sep = nodes.new("ShaderNodeSeparateXYZ")
    links.new(geo.outputs["Normal"], sep.inputs["Vector"])
    up = nodes.new("ShaderNodeMapRange")
    up.inputs["From Min"].default_value = 0.4
    up.inputs["From Max"].default_value = 1.0
    up.inputs["To Max"].default_value = 0.6
    links.new(sep.outputs["Z"], up.inputs["Value"])
    nz3 = L.noise(nt, 4.0, 6.0)
    dm = nodes.new("ShaderNodeMath"); dm.operation = 'MULTIPLY'
    links.new(up.outputs["Result"], dm.inputs[0]); links.new(nz3.outputs["Fac"], dm.inputs[1])
    # grime: slight darkening noise
    paint = nodes.new("ShaderNodeMixRGB"); paint.blend_type = 'MULTIPLY'
    paint.inputs["Fac"].default_value = 0.35
    paint.inputs["Color1"].default_value = (*color, 1)
    links.new(L.noise(nt, 3.0, 5.0).outputs["Color"], paint.inputs["Color2"])
    dusty = nodes.new("ShaderNodeMixRGB")
    links.new(dm.outputs["Value"], dusty.inputs["Fac"])
    links.new(paint.outputs["Color"], dusty.inputs["Color1"])
    dusty.inputs["Color2"].default_value = (*dust, 1)
    ao = nodes.new("ShaderNodeAmbientOcclusion")
    ao.inputs["Distance"].default_value = 0.15
    grime = nodes.new("ShaderNodeMixRGB"); grime.blend_type = 'MULTIPLY'
    aor = nodes.new("ShaderNodeMapRange")
    aor.inputs["To Min"].default_value = 0.45
    links.new(ao.outputs["AO"], aor.inputs["Value"])
    grime.inputs["Fac"].default_value = 1.0
    links.new(dusty.outputs["Color"], grime.inputs["Color1"])
    gcol = nodes.new("ShaderNodeCombineRGB")
    links.new(aor.outputs["Result"], gcol.inputs["R"]); links.new(aor.outputs["Result"], gcol.inputs["G"]); links.new(aor.outputs["Result"], gcol.inputs["B"])
    links.new(gcol.outputs["Image"], grime.inputs["Color2"])
    final = nodes.new("ShaderNodeMixRGB")
    links.new(ch.outputs["Result"], final.inputs["Fac"])
    links.new(grime.outputs["Color"], final.inputs["Color1"])
    final.inputs["Color2"].default_value = (0.4, 0.4, 0.42, 1)
    links.new(final.outputs["Color"], b.inputs["Base Color"])
    links.new(ch.outputs["Result"], b.inputs["Metallic"])
    rr = nodes.new("ShaderNodeMapRange")
    rr.inputs["To Min"].default_value = 0.55
    rr.inputs["To Max"].default_value = 0.3
    links.new(ch.outputs["Result"], rr.inputs["Value"])
    links.new(rr.outputs["Result"], b.inputs["Roughness"])
    L.bump(nt, b, 0.05, 30.0)
    return m


def hull(name, pts, mat, bevel=0.025):
    bm = bmesh.new()
    for p in pts:
        bm.verts.new(p)
    bmesh.ops.convex_hull(bm, input=bm.verts)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    o = L.link(bpy.data.objects.new(name, me))
    me.materials.append(mat)
    if bevel:
        md = o.modifiers.new("Bevel", 'BEVEL')
        md.width = bevel
        md.segments = 3
        md.limit_method = 'ANGLE'
    return o


def mirror_y(pts):
    return pts + [(x, -y, z) for x, y, z in pts]


def turret(paint, hatch_open=False, gun_pitch=0.0, gun_yaw=0.0, barrel_len=2.0):
    """Returns (root, info) where info has 'cupola_top' (local Vector) and 'hatch' (local Vector)."""
    root = H.empty("Turret")
    dark = L.MATS["gunmetal"]
    blk = L.MATS["black"]
    parts = []
    zt = 0.55
    lower = [(0.92, 0.5, 0.0), (0.74, 0.86, 0.0), (-0.92, 0.86, 0.0), (-1.02, 0.66, 0.0)]
    upper = [(0.7, 0.38, zt), (0.55, 0.62, zt), (-0.78, 0.62, zt), (-0.88, 0.48, zt)]
    parts.append(hull("Shell", mirror_y(lower + upper), paint, 0.03))
    parts.append(H.cyl("Ring", 0.82, 0.12, (-0.05, 0, -0.04), dark, verts=64, bevel=0.01))
    # rear stowage bin
    parts.append(H.box("Bin", (0.36, 1.08, 0.36), (-1.14, 0, 0.28), paint, bevel=0.04))
    parts.append(H.box("BinLid", (0.38, 1.1, 0.04), (-1.14, 0, 0.47), paint, bevel=0.015))
    for sy in (-0.3, 0.3):
        parts.append(H.box(f"BinLatch{sy}", (0.03, 0.08, 0.1), (-1.33, sy, 0.38), dark, bevel=0.008))
    # roof: loader's hatch front right, vent
    parts.append(H.box("RoofHatch", (0.36, 0.3, 0.035), (0.18, -0.32, zt + 0.02), paint, bevel=0.012))
    parts.append(H.box("Hinge", (0.05, 0.3, 0.04), (0.0, -0.32, zt + 0.03), dark, bevel=0.01))
    parts.append(H.cyl("Vent", 0.08, 0.06, (0.42, 0.18, zt + 0.03), paint, verts=24, bevel=0.01))
    # side hatches (raised plates on the sloped sides)
    for s in (1, -1):
        hp = H.box(f"SideHatch{s}", (0.34, 0.03, 0.3), (0.05, s * 0.755, 0.27), paint, bevel=0.012)
        hp.rotation_euler = (s * math.radians(-24), 0, 0)
        parts.append(hp)
        vp = H.box(f"Visor{s}", (0.1, 0.03, 0.035), (0.4, s * 0.72, 0.36), blk, bevel=0.006)
        vp.rotation_euler = (s * math.radians(-24), 0, 0)
        parts.append(vp)
    # bolts along the front plate top edge and roof edge
    for i in range(6):
        y = -0.36 + 0.144 * i
        parts.append(H.sphere(f"BoltF{i}", 0.022, (0.74, y, zt + 0.01), dark, segs=12))
    for i in range(5):
        x = -0.65 + 0.3 * i
        for s in (1, -1):
            parts.append(H.sphere(f"BoltR{i}{s}", 0.02, (x, s * 0.58, zt + 0.01), dark, segs=12))
    # commander's cupola: drum, vision blocks, split hatch
    cx, cy = -0.5, 0.3
    parts.append(H.cyl("CupBase", 0.27, 0.06, (cx, cy, zt + 0.03), paint, verts=48, bevel=0.01))
    parts.append(H.cyl("Cupola", 0.24, 0.17, (cx, cy, zt + 0.14), paint, verts=48, bevel=0.015))
    for i in range(7):
        a = 2 * math.pi * i / 7 + 0.2
        sl = H.box(f"Slit{i}", (0.035, 0.11, 0.045), (cx + 0.238 * math.cos(a), cy + 0.238 * math.sin(a), zt + 0.15), blk, bevel=0.006)
        sl.rotation_euler = (0, 0, a)
        parts.append(sl)
        ar = H.box(f"Brow{i}", (0.05, 0.13, 0.02), (cx + 0.25 * math.cos(a), cy + 0.25 * math.sin(a), zt + 0.19), paint, bevel=0.006)
        ar.rotation_euler = (0, 0, a)
        parts.append(ar)
    ztop = zt + 0.225
    hatch_pos = Vector((cx, cy, ztop))
    for s in (1, -1):
        piv = H.empty(f"HatchPiv{s}", (cx, cy + s * 0.2, ztop), (s * (-math.radians(105) if hatch_open else 0.0), 0, 0))
        # half disc: straight edge across the cupola centre, curved edge out to the hinge (pivot frame)
        half = [(-0.2, -s * 0.2), (0.2, -s * 0.2)] + [(0.2 * math.cos(a), -s * 0.2 + s * 0.2 * math.sin(a))
                                                     for a in [math.pi * k / 16 for k in range(1, 16)]]
        lid = H.slab(f"Hatch{s}", [half], 0.0, 0.04, 0.012, paint)
        lid.parent = piv
        piv.parent = root
    # gun: mantlet + barrel on a pivot so it can droop
    gp = H.empty("GunPivot", (0.9, 0.0, 0.28), (0, gun_pitch, gun_yaw))
    gparts = [H.box("Mantlet", (0.24, 0.62, 0.36), (0.08, 0, 0), paint, bevel=0.06),
              H.box("MantletFace", (0.08, 0.5, 0.28), (0.22, 0, 0), paint, bevel=0.03),
              H.cyl("Coax", 0.025, 0.12, (0.28, 0.18, 0.04), dark, rot=(0, math.radians(90), 0), verts=12)]
    for i, (y, z) in enumerate([(-0.25, 0.13), (0.25, 0.13), (-0.25, -0.13), (0.25, -0.13)]):
        gparts.append(H.sphere(f"MBolt{i}", 0.024, (0.2, y, z), dark, segs=12))
    Lb = barrel_len
    prof = [(0.0, Lb + 0.02), (0.05, Lb + 0.02), (0.1, Lb + 0.01), (0.1, Lb - 0.07), (0.06, Lb - 0.08), (0.06, Lb - 0.13),
            (0.1, Lb - 0.14), (0.1, Lb - 0.22), (0.058, Lb - 0.23), (0.05, Lb - 0.26), (0.05, 0.42), (0.075, 0.4),
            (0.075, 0.0), (0.0, 0.0)]
    prof = [(r * 1.4, z) for r, z in prof]
    bar = L.lathe("Barrel", prof, paint, segs=40, smooth=40)
    bar.rotation_euler = (0, math.radians(90), 0)
    bar.location = (0.24, 0, 0)
    bore = H.cyl("Bore", 0.05, 0.02, (0.24 + Lb + 0.02, 0, 0), blk, rot=(0, math.radians(90), 0), verts=16)
    gparts += [bar, bore]
    H.parent_all(gp, gparts)
    gp.parent = root
    H.parent_all(root, parts)
    return root, {"cupola_top": Vector((cx, cy, ztop)), "hatch": hatch_pos}
