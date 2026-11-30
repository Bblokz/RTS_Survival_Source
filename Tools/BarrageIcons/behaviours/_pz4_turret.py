"""Loads the game's Panzer IV turret (SK_PanzerIV_Turret LOD0, ref pose) exported read-only as OBJ by
export_pz4_obj.py (Geometry Scripting copy; the FBX skeletal exporter asserts under -nullrhi) plus its PBR textures
(Panzer_IV_G_* PNG exports) from Saved/ActionIconDesigns/turret_src, and builds a Principled material:
  D  = base colour (sRGB)                       -> Panzer_IV_G_DesertCamo_1 (what the turret's MI uses) or _D
  N  = DirectX normal map (non-colour, G flipped for Blender/OpenGL)
  S  = greyscale specular/gloss in RGB (non-colour): drives roughness (bright = glossy worn metal edges) and a little
       metallic, like MM_Ger_PostApoTank_NoBlend's TankRoughnessScalar 0.5 / TankMetallicScalar 0.75 multipliers.
UE axes (X fwd, Y right, Z up, cm) are converted to Blender (Y mirrored, metres * scale).
Local frame after load: +X = gun direction, Z up, origin = turret ring centre."""
import math, os
import bpy
from mathutils import Vector
import pbr_icon_lib as L

SRC = "D:/UE5Projects/RTS_Survival/Saved/ActionIconDesigns/turret_src/"


def load_tex(nt, name, non_color, interp="Smart"):
    n = nt.nodes.new("ShaderNodeTexImage")
    n.image = bpy.data.images.load(SRC + name + ".png", check_existing=True)
    if non_color:
        n.image.colorspace_settings.name = "Non-Color"
    n.interpolation = interp
    return n


def mat_pz4(diffuse="Panzer_IV_G_DesertCamo_1", rough_lo=0.32, rough_hi=0.82, metal=0.25, normal_strength=1.4,
            tint=(1.0, 1.0, 1.0), dust=0.0):
    m, nt, b = L.new_mat("PzIV_" + diffuse)
    nodes, links = nt.nodes, nt.links
    d = load_tex(nt, diffuse, False)
    s = load_tex(nt, "Panzer_IV_G_S", True)
    n = load_tex(nt, "Panzer_IV_G_N", True)
    col = d.outputs["Color"]
    if tint != (1.0, 1.0, 1.0):
        mul = nodes.new("ShaderNodeMixRGB"); mul.blend_type = 'MULTIPLY'; mul.inputs["Fac"].default_value = 1.0
        mul.inputs["Color2"].default_value = (*tint, 1)
        links.new(col, mul.inputs["Color1"]); col = mul.outputs["Color"]
    if dust > 0:
        geo = nodes.new("ShaderNodeNewGeometry")
        sep = nodes.new("ShaderNodeSeparateXYZ"); links.new(geo.outputs["Normal"], sep.inputs["Vector"])
        mr = nodes.new("ShaderNodeMapRange"); mr.inputs["From Min"].default_value = 0.5; mr.inputs["To Max"].default_value = dust
        links.new(sep.outputs["Z"], mr.inputs["Value"])
        nz = L.noise(nt, 6.0, 6.0)
        dm = nodes.new("ShaderNodeMath"); dm.operation = 'MULTIPLY'
        links.new(mr.outputs["Result"], dm.inputs[0]); links.new(nz.outputs["Fac"], dm.inputs[1])
        mix = nodes.new("ShaderNodeMixRGB"); mix.inputs["Color2"].default_value = (0.42, 0.36, 0.27, 1)
        links.new(dm.outputs["Value"], mix.inputs["Fac"]); links.new(col, mix.inputs["Color1"]); col = mix.outputs["Color"]
    links.new(col, b.inputs["Base Color"])
    sv = nodes.new("ShaderNodeRGBToBW"); links.new(s.outputs["Color"], sv.inputs["Color"])
    r = nodes.new("ShaderNodeMapRange")
    r.inputs["To Min"].default_value = rough_hi
    r.inputs["To Max"].default_value = rough_lo
    links.new(sv.outputs["Val"], r.inputs["Value"])
    links.new(r.outputs["Result"], b.inputs["Roughness"])
    mt = nodes.new("ShaderNodeMath"); mt.operation = 'MULTIPLY'; mt.inputs[1].default_value = metal
    links.new(sv.outputs["Val"], mt.inputs[0])
    links.new(mt.outputs["Value"], b.inputs["Metallic"])
    # DirectX -> OpenGL: invert green
    sep = nodes.new("ShaderNodeSeparateColor"); links.new(n.outputs["Color"], sep.inputs["Color"])
    inv = nodes.new("ShaderNodeMath"); inv.operation = 'SUBTRACT'; inv.inputs[0].default_value = 1.0
    links.new(sep.outputs["Green"], inv.inputs[1])
    comb = nodes.new("ShaderNodeCombineColor")
    links.new(sep.outputs["Red"], comb.inputs["Red"]); links.new(inv.outputs["Value"], comb.inputs["Green"])
    links.new(sep.outputs["Blue"], comb.inputs["Blue"])
    nm = nodes.new("ShaderNodeNormalMap"); nm.inputs["Strength"].default_value = normal_strength
    links.new(comb.outputs["Color"], nm.inputs["Color"])
    links.new(nm.outputs["Normal"], b.inputs["Normal"])
    return m


def shorten_x(x, x0=150.0, x1=330.0, k=0.45):
    """Icon stylisation: compress the plain barrel tube between x0 and x1 (UE cm), keep mantlet and muzzle brake."""
    if x <= x0:
        return x
    if x <= x1:
        return x0 + (x - x0) * k
    return x - (x1 - x0) * (1 - k)


def read_obj(scale, barrel_k=1.0):
    vs, ts, ns, fs = [], [], [], []
    with open(SRC + "SK_PanzerIV_Turret.obj") as f:
        for line in f:
            if line.startswith("v "):
                x, y, z = map(float, line.split()[1:4])
                if barrel_k < 1.0:
                    x = shorten_x(x, k=barrel_k)
                vs.append((x * scale, -y * scale, z * scale))
            elif line.startswith("vt "):
                u, v = map(float, line.split()[1:3]); ts.append((u, v))
            elif line.startswith("vn "):
                x, y, z = map(float, line.split()[1:4]); ns.append((x, -y, z))
            elif line.startswith("f "):
                fs.append([int(p.split("/")[0]) - 1 for p in line.split()[1:4]])
    return vs, ts, ns, fs


def build_mesh(name, vs, ts, ns, faces, mat):
    """faces: corner-index triples into the per-corner arrays (the GeometryScript winding is already outward after the Y mirror)."""
    used = sorted({i for f in faces for i in f})
    remap = {o: k for k, o in enumerate(used)}
    verts = [vs[i] for i in used]
    tris = [(remap[f[0]], remap[f[1]], remap[f[2]]) for f in faces]
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], tris)
    uv = me.uv_layers.new(name="UV0")
    loop_normals = []
    for poly, f in zip(me.polygons, faces):
        for li, ci in zip(poly.loop_indices, (f[0], f[1], f[2])):
            uv.data[li].uv = ts[ci]
            loop_normals.append(ns[ci])
    # weld duplicate corner verts by position so the normal smoothing / bevel-free mesh is closed
    me.validate()
    for p in me.polygons:
        p.use_smooth = True
    if hasattr(me, "use_auto_smooth"):
        me.use_auto_smooth = True
    me.normals_split_custom_set(loop_normals)
    me.materials.append(mat)
    return L.link(bpy.data.objects.new(name, me))


def turret(mat, scale=0.0075, split_gun_x=None, barrel_k=1.0):
    """Returns (body, gun_or_None). split_gun_x (UE cm): triangles fully in front of it become a separate 'Gun' object
    whose origin sits at that x on the bore axis, so it can be pitched/yawed."""
    vs, ts, ns, fs = read_obj(scale, barrel_k)
    if split_gun_x is None:
        return build_mesh("PzIV_Turret", vs, ts, ns, fs, mat), None
    xs = split_gun_x * scale
    gun_f = [f for f in fs if all(vs[i][0] > xs for i in f)]
    body_f = [f for f in fs if not all(vs[i][0] > xs for i in f)]
    body = build_mesh("PzIV_Turret", vs, ts, ns, body_f, mat)
    gun = build_mesh("PzIV_Gun", vs, ts, ns, gun_f, mat)
    zs = [vs[i][2] for f in gun_f for i in f]
    ys = [vs[i][1] for f in gun_f for i in f]
    pivot = Vector((xs, (min(ys) + max(ys)) / 2, (min(zs) + max(zs)) / 2))
    gun.data.transform(__import__("mathutils").Matrix.Translation(-pivot))
    gun.location = pivot
    gun.parent = body
    return body, gun
