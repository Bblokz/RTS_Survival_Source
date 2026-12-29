"""Small preview (Cycles). blender --background --python dth_preview.py -- <scene> <out.png> [night|day] [arm_m] [pitch] [yaw]"""
import math
import os
import sys

import bpy
sys.path.insert(0, "V:/RR_Velbert/terrain")
import light_rig

ARGS = sys.argv[sys.argv.index("--") + 1:]
SCENE, OUT, LIGHT = ARGS[0], ARGS[1], ARGS[2]
ARM, PITCH, YAW = (float(a) for a in (ARGS[3:6] + ["12", "50", "0"][len(ARGS) - 3:]))
D = "V:/RR_Velbert/death/"
bpy.ops.wm.read_factory_settings(use_empty=True)


def material(name, glow=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    t, s = m.node_tree, m.node_tree.nodes["Principled BSDF"]
    new, link = t.nodes.new, t.links.new

    def image(kind, data=True):
        n = new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(D + (os.environ.get("DTH_TEX", "textures/") if name in ("Hard", "Story") else "textures/") + "T_VEL_DTH_%s_%s.png" % (name, kind))
        if data:
            n.image.colorspace_settings.name = "Non-Color"
        return n
    link(image("BC", False).outputs[0], s.inputs["Base Color"])
    orm, a = new("ShaderNodeSeparateColor"), image("ORM")
    link(a.outputs[0], orm.inputs[0])
    link(orm.outputs[1], s.inputs["Roughness"])
    link(orm.outputs[2], s.inputs["Metallic"])
    sep, com, inv, bump, b = new("ShaderNodeSeparateColor"), new("ShaderNodeCombineColor"), new("ShaderNodeMath"), new("ShaderNodeNormalMap"), image("N")
    inv.operation, inv.inputs[0].default_value = "SUBTRACT", 1
    link(b.outputs[0], sep.inputs[0])
    link(sep.outputs[0], com.inputs[0])
    link(sep.outputs[1], inv.inputs[1])
    link(inv.outputs[0], com.inputs[1])
    link(sep.outputs[2], com.inputs[2])
    link(com.outputs[0], bump.inputs["Color"])
    link(bump.outputs[0], s.inputs["Normal"])
    if glow:
        e, k = image("E"), new("ShaderNodeMath")
        k.operation, k.inputs[1].default_value = "MULTIPLY", glow
        link(e.outputs[0], k.inputs[0])
        link(k.outputs[0], s.inputs["Emission Strength"])
        s.inputs["Emission Color"].default_value = (.72, .95, 1, 1)
    geo, mix, clear, end = new("ShaderNodeNewGeometry"), new("ShaderNodeMixShader"), new("ShaderNodeBsdfTransparent"), t.nodes["Material Output"]
    link(geo.outputs["Backfacing"], mix.inputs[0])                # like the game: a face seen from behind is not drawn
    link(s.outputs[0], mix.inputs[1])
    link(clear.outputs[0], mix.inputs[2])
    link(mix.outputs[0], end.inputs["Surface"])
    return m


def load(name, at=(0, 0, 0), yaw=0, scale=1.0, mat=None):
    bpy.ops.import_scene.fbx(filepath=D + "fbx/SM_VEL_DTH_%s.fbx" % name, axis_forward="X", axis_up="Z", use_custom_normals=True)
    for o in list(bpy.context.selected_objects):
        if o.name.startswith("UCX"):
            bpy.data.objects.remove(o)
            continue
        o.location, o.rotation_mode = at, "XYZ"
        o.rotation_euler, o.scale = (0, 0, math.radians(yaw)), [v * scale for v in o.scale]
        o.data.materials.clear()
        o.data.materials.append(mat)
        kept = o
    return kept


def ground():
    """The burnt soil of the map (9 m tile) with its tint; dth_paint_growth.py writes the picture."""
    bpy.ops.mesh.primitive_plane_add(size=160)
    m = bpy.data.materials.new("g")
    m.use_nodes = True
    t = m.node_tree
    at, scale, image, tint = (t.nodes.new("ShaderNode" + k) for k in ("TexCoord", "Mapping", "TexImage", "MixRGB"))
    scale.inputs["Scale"].default_value = (1 / 9, 1 / 9, 1)
    image.image = bpy.data.images.load("V:/RR_Velbert/death/previews/ground_burnt.png")
    tint.blend_type, tint.inputs[0].default_value, tint.inputs[2].default_value = "MULTIPLY", 1, (1, 1, 1, 1)
    for a, b in ((at.outputs["Object"], scale.inputs[0]), (scale.outputs[0], image.inputs[0]), (image.outputs[0], tint.inputs[1]), (tint.outputs[0], t.nodes["Principled BSDF"].inputs["Base Color"])):
        t.links.new(a, b)
    m.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = .95
    bpy.context.object.data.materials.append(m)


getattr(light_rig, "night" if LIGHT == "night" else "daylight")()
ground()
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/death/dth_scenes.py").read())
SCENES[SCENE]()
light_rig.camera(TARGET.get(SCENE, (0, 0, .8)), arm_m=ARM, pitch=PITCH, yaw=YAW, fov=60 if ARM < 30 else 90)
scene = bpy.context.scene
scene.render.engine, scene.cycles.device, scene.cycles.samples = "CYCLES", "CPU", 48
scene.cycles.use_denoising = True
scene.render.resolution_x, scene.render.resolution_y, scene.render.filepath = 1280, 720, OUT
bpy.ops.render.render(write_still=True)
