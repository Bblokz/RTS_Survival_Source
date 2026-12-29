"""Preview under the map's light rig (Blender 5, EEVEE). Scene: +X north, +Y WEST, as the export.

    blender -b -P vg_preview.py -- <scene> <night|day|both> [view ...]       scenes: vg_scenes.py; pictures: V:/RR_Velbert/guns/pics/<scene>_<view>_<light>.jpg
"""
import importlib
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix

sys.path[:0] = [os.path.dirname(os.path.abspath(__file__)), "V:/RR_Velbert/terrain"]
import light_rig  # noqa: E402

WORK, TEX, PICS = "V:/RR_Velbert/blender/guns/", os.environ.get("VG_TEX", "V:/RR_Velbert/guns/tex/"), os.environ.get("VG_PICS", "V:/RR_Velbert/guns/pics/")


def image(path, colour):
    im = bpy.data.images.load(path, check_existing=True)
    im.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    return im


def material(atlas, glow=0.0):
    """BC, N (DirectX), ORM as the game's master reads them: vertex red darkens, vertex green glows."""
    name = "M_%s_%d" % (atlas, int(glow * 10))
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    new, link = nt.nodes.new, nt.links.new
    out, bs = new("ShaderNodeOutputMaterial"), new("ShaderNodeBsdfPrincipled")
    link(bs.outputs[0], out.inputs[0])
    t = {}
    for k in ("BC", "N", "ORM"):
        t[k] = new("ShaderNodeTexImage")
        t[k].image = image(TEX + "T_VEL_GUN_%s_%s.png" % (atlas, k), k == "BC")
    vc = new("ShaderNodeVertexColor")
    vc.layer_name = "Col"
    sv = new("ShaderNodeSeparateColor")
    link(vc.outputs[0], sv.inputs[0])
    mul = new("ShaderNodeMix")
    mul.data_type, mul.blend_type = "RGBA", "MULTIPLY"
    mul.inputs[0].default_value = 1.0
    link(t["BC"].outputs[0], mul.inputs[6])
    link(sv.outputs[0], mul.inputs[7])
    so = new("ShaderNodeSeparateColor")
    link(t["ORM"].outputs[0], so.inputs[0])
    ao = new("ShaderNodeMix")
    ao.data_type, ao.blend_type = "RGBA", "MULTIPLY"
    ao.inputs[0].default_value = 0.55
    link(mul.outputs[2], ao.inputs[6])
    link(so.outputs[0], ao.inputs[7])
    link(ao.outputs[2], bs.inputs["Base Color"])
    link(so.outputs[1], bs.inputs["Roughness"])
    link(so.outputs[2], bs.inputs["Metallic"])
    sn, inv, cn, nm = new("ShaderNodeSeparateColor"), new("ShaderNodeMath"), new("ShaderNodeCombineColor"), new("ShaderNodeNormalMap")
    inv.operation = "SUBTRACT"
    inv.inputs[0].default_value = 1.0
    link(t["N"].outputs[0], sn.inputs[0])
    link(sn.outputs[1], inv.inputs[1])
    link(sn.outputs[0], cn.inputs[0])
    link(inv.outputs[0], cn.inputs[1])
    link(sn.outputs[2], cn.inputs[2])
    link(cn.outputs[0], nm.inputs["Color"])
    link(nm.outputs[0], bs.inputs["Normal"])
    if glow > 0:
        g = new("ShaderNodeMath")
        g.operation = "MULTIPLY"
        g.inputs[1].default_value = glow
        link(sv.outputs[1], g.inputs[0])
        bs.inputs["Emission Color"].default_value = (1.0, 0.60, 0.25, 1)
        link(g.outputs[0], bs.inputs["Emission Strength"])
    return m


def ground_material(kind="grass"):
    m = bpy.data.materials.new("Ground_" + kind)
    m.use_nodes = True
    nt = m.node_tree
    bs = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    n1, n2, r = nt.nodes.new("ShaderNodeTexNoise"), nt.nodes.new("ShaderNodeTexNoise"), nt.nodes.new("ShaderNodeValToRGB")
    co = nt.nodes.new("ShaderNodeTexCoord")
    n1.inputs["Scale"].default_value, n1.inputs["Detail"].default_value = 0.35, 12
    n2.inputs["Scale"].default_value, n2.inputs["Detail"].default_value = 9, 6
    nt.links.new(co.outputs["Object"], n1.inputs["Vector"])
    nt.links.new(co.outputs["Object"], n2.inputs["Vector"])
    a, b = {"grass": ((0.060, 0.062, 0.028), (0.165, 0.140, 0.075)), "soil": ((0.055, 0.040, 0.026), (0.155, 0.115, 0.075))}[kind]
    r.color_ramp.elements[0].position, r.color_ramp.elements[1].position = 0.35, 0.68
    r.color_ramp.elements[0].color, r.color_ramp.elements[1].color = (*a, 1), (*b, 1)
    nt.links.new(n1.outputs[0], r.inputs[0])
    nt.links.new(r.outputs[0], bs.inputs["Base Color"])
    bs.inputs["Roughness"].default_value = 0.95
    bu = nt.nodes.new("ShaderNodeBump")
    bu.inputs["Strength"].default_value, bu.inputs["Distance"].default_value = 0.6, 0.12
    nt.links.new(n2.outputs[0], bu.inputs["Height"])
    nt.links.new(bu.outputs[0], bs.inputs["Normal"])
    return m


LIB = {}


def module(atlas, name):
    """Mesh of a module, mirrored into the scene frame, with vertex colour: red = 1, green = lamp."""
    if (atlas, name) in LIB:
        return LIB[atlas, name]
    with bpy.data.libraries.load(WORK + "atlas_%s.blend" % atlas) as (src, dst):
        dst.meshes = ["MOD_" + name.rstrip("!")]
    me = dst.meshes[0]
    tags = [str(t) for t in np.load(WORK + "atlas_%s.npz" % atlas)["tags"]]
    tag = np.zeros(len(me.polygons), np.int32)
    me.attributes["tag"].data.foreach_get("value", tag)
    if name.endswith("!"):
        import vg_soft
        vg_soft.bare_dud(me, tag, tags)
        tag = np.zeros(len(me.polygons), np.int32)
        me.attributes["tag"].data.foreach_get("value", tag)
    col = me.color_attributes.new("Col", "BYTE_COLOR", "CORNER")
    c = np.ones((len(me.loops), 4), np.float32)
    dim = np.zeros(len(me.polygons), np.float32)
    me.attributes["arg"].data.foreach_get("value", dim)
    c[:, 1] = np.repeat(np.isin(tag, [tags.index(t) for t in ("LAMP", "PANE") if t in tags]) * (1 - np.clip(dim, 0, 1)), 3)
    c[:, 2] = 0
    col.data.foreach_set("color", c.ravel())
    me.transform(Matrix.Diagonal((1, -1, 1, 1)))
    me.flip_normals()
    LIB[atlas, name] = me
    return me


def put(atlas, name, at=(0, 0, 0), yaw=0.0, glow=0.0, scale=1.0):
    """Places a module: Unreal frame in metres and degrees."""
    me = module(atlas, name)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    ob.matrix_world = Matrix.Translation((at[0], -at[1], at[2])) @ Matrix.Rotation(-math.radians(yaw), 4, "Z") @ Matrix.Scale(scale, 4)
    if not me.materials:
        me.materials.append(None)
    ob.material_slots[0].link = "OBJECT"
    ob.material_slots[0].material = material(atlas, glow)
    return ob


def _objects(bm, name, mat):
    me = bpy.data.meshes.new(name)
    bm.transform(Matrix.Diagonal((1, -1, 1, 1)))
    bm.to_mesh(me)
    bm.free()
    me.flip_normals()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    me.materials.append(mat)
    return ob


def earth_material():
    """Stand-in for M_VEL_GUN_Earth: terrain's soil, vertex red against the colour of the ground, blue dark to light."""
    m = bpy.data.materials.get("Earth")
    if m:
        return m
    m = ground_material("soil")
    m.name = "Earth"
    nt = m.node_tree
    new, link = nt.nodes.new, nt.links.new
    bs = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    src = bs.inputs["Base Color"].links[0].from_socket
    co, mp = new("ShaderNodeTexCoord"), new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (1 / 3.2,) * 3
    link(co.outputs["Object"], mp.inputs[0])
    d, mm = new("ShaderNodeTexImage"), new("ShaderNodeTexImage")
    d.image, mm.image = image("V:/RR_Velbert/terrain/texsrc/T_VEL_Field_D.png", True), image("V:/RR_Velbert/terrain/texsrc/T_VEL_Field_N.png", False)
    link(mp.outputs[0], d.inputs[0])
    link(mp.outputs[0], mm.inputs[0])
    vc, sp = new("ShaderNodeVertexColor"), new("ShaderNodeSeparateColor")
    vc.layer_name = "Col"
    link(vc.outputs[0], sp.inputs[0])
    lit = new("ShaderNodeMapRange")
    lit.inputs[3].default_value, lit.inputs[4].default_value = 0.30, 1.75
    link(sp.outputs[2], lit.inputs[0])
    mul, mx, nm = new("ShaderNodeMix"), new("ShaderNodeMix"), new("ShaderNodeNormalMap")
    mul.data_type, mul.blend_type, mx.data_type = "RGBA", "MULTIPLY", "RGBA"
    mul.inputs[0].default_value = 1
    link(d.outputs[0], mul.inputs[6])
    link(lit.outputs[0], mul.inputs[7])
    link(sp.outputs[0], mx.inputs[0])
    link(src, mx.inputs[6])
    link(mul.outputs[2], mx.inputs[7])
    link(mx.outputs[2], bs.inputs["Base Color"])
    return m


def bank_material():
    """Stand-in for M_FieldTrench_Bank: colour of the ground, vertex red = fresh spoil."""
    m = bpy.data.materials.get("Bank")
    if m:
        return m
    m = ground_material("grass")
    m.name = "Bank"
    nt = m.node_tree
    bs = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    src = bs.inputs["Base Color"].links[0].from_socket
    vc, sp, mx, no, mu = [nt.nodes.new("ShaderNode" + k) for k in ("VertexColor", "SeparateColor", "Mix", "TexNoise", "Math")]
    vc.layer_name, no.inputs["Scale"].default_value = "Col", 2.2
    mx.data_type = "RGBA"
    mu.operation = "MULTIPLY_ADD"
    nt.links.new(vc.outputs[0], sp.inputs[0])
    nt.links.new(sp.outputs[0], mu.inputs[0])
    nt.links.new(no.outputs[0], mu.inputs[1])
    mu.inputs[2].default_value = 0.0
    nt.links.new(mu.outputs[0], mx.inputs[0])
    nt.links.new(src, mx.inputs[6])
    mx.inputs[7].default_value = (0.045, 0.032, 0.021, 1)
    nt.links.new(mx.outputs[2], bs.inputs["Base Color"])
    return m


def net_material():
    m = bpy.data.materials.get("Net")
    if m:
        return m
    m = bpy.data.materials.new("Net")
    m.use_nodes = True
    nt = m.node_tree
    bs = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    v, r, a, gt = [nt.nodes.new("ShaderNode" + k) for k in ("TexVoronoi", "ValToRGB", "TexNoise", "Math")]
    v.inputs["Scale"].default_value, a.inputs["Scale"].default_value, a.inputs["Detail"].default_value = 4.0, 5.0, 4
    r.color_ramp.elements[0].color, r.color_ramp.elements[1].color = (0.035, 0.045, 0.018, 1), (0.13, 0.11, 0.055, 1)
    nt.links.new(v.outputs["Color"], r.inputs[0])
    nt.links.new(r.outputs[0], bs.inputs["Base Color"])
    gt.operation = "GREATER_THAN"
    gt.inputs[1].default_value = 0.47
    nt.links.new(a.outputs[0], gt.inputs[0])
    nt.links.new(gt.outputs[0], bs.inputs["Alpha"])
    bs.inputs["Roughness"].default_value = 0.95
    m.surface_render_method = "DITHERED"
    return m


def put_set(s, at=(0, 0, 0), yaw=0.0, glow=0.0):
    """One set of vg_places.py: modules, banks and nets."""
    import vg_soft
    c, q = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    for atlas, name, p, y, tint in s.items:
        ob = put(atlas, name, (at[0] + p[0] * c - p[1] * q, at[1] + p[0] * q + p[1] * c, at[2] + p[2]), yaw + y, glow)
        k = importlib.import_module("vg_places").WIDE.get(name, 1)
        ob.scale = (k, k, 1)
    M = Matrix.Translation(at) @ Matrix.Rotation(math.radians(yaw), 4, "Z")
    for b in s.banks:
        bm = vg_soft.bank(**b)
        bm.transform(M)
        _objects(bm, "Bank", bank_material())
    for n, make in [(n, vg_soft.ruts) for n in s.ruts] + [(n, vg_soft.mound) for n in s.mounds] + [(n, vg_soft.bowl) for n in s.bowls]:
        bm = make(**n)
        bm.transform(M)
        _objects(bm, "Bank", bank_material())
    for n in s.pits:
        bm = vg_soft.dud_pit(**n)
        bm.transform(M)
        _objects(bm, "Earth", earth_material())
    for n in s.nets:
        bm = vg_soft.net(**n)
        bm.transform(M)
        _objects(bm, "Net", material("Works"))


def ground(size=140, kind="grass", hole=None):
    bpy.ops.mesh.primitive_plane_add(size=size)
    ob = bpy.context.object
    ob.data.materials.append(ground_material(kind))
    return ob


def man(at, yaw=0):
    """Stand-in soldier, 1.8 m, for the scale."""
    bpy.ops.mesh.primitive_cylinder_add(radius=0.22, depth=1.5, location=(at[0], -at[1], at[2] + 0.75))
    a = bpy.context.object
    bpy.ops.mesh.primitive_uv_sphere_add(radius=0.14, location=(at[0], -at[1], at[2] + 1.64))
    m = bpy.data.materials.get("Man") or bpy.data.materials.new("Man")
    m.diffuse_color = (0.1, 0.12, 0.1, 1)
    m.use_nodes = True
    next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED").inputs["Base Color"].default_value = (0.10, 0.12, 0.09, 1)
    for o in (a, bpy.context.object):
        o.data.materials.append(m)


def render(path, w=1280, h=720):
    s = bpy.context.scene
    s.render.engine = "BLENDER_EEVEE"
    s.eevee.taa_render_samples = 32
    s.render.resolution_x, s.render.resolution_y, s.render.resolution_percentage = w, h, 100
    s.render.image_settings.file_format, s.render.image_settings.quality = "JPEG", 92
    s.render.filepath = path
    bpy.ops.render.render(write_still=True)
    print("PIC", path, flush=True)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:]
    import vg_scenes
    name, light, views = args[0], args[1], args[2:]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    V = getattr(vg_scenes, name)()
    for L in (("night", "day") if light == "both" else (light,)):
        (light_rig.night if L == "night" else light_rig.daylight)()
        if L == "night":
            for q in V.get("lamps", ()):
                light_rig.lamp((q[0], -q[1], q[2]), *q[3:])
        for k, (at, arm, pitch, yaw) in V["views"].items():
            if views and k not in views:
                continue
            light_rig.camera((at[0], -at[1], at[2]), arm, pitch, -yaw)
            render(PICS + "%s_%s_%s.jpg" % (name, k, L))
