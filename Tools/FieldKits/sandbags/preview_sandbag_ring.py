"""Blender preview of the built sandbag ring with the burlap textures (Cycles, background).
  blender.exe -b <ring.blend> --python preview_sandbag_ring.py -- <textures dir> <out.png>
"""
import math
import sys

import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:]
TEX, OUT = args[0], args[1]
ring = bpy.data.objects["SM_RifleGrenadeGunner_Sandbags"]
material = ring.data.materials[0]
material.use_nodes = True
nodes, links = material.node_tree.nodes, material.node_tree.links
bsdf = nodes["Principled BSDF"]
colour = nodes.new("ShaderNodeTexImage")
colour.image = bpy.data.images.load(TEX + "/T_RifleGrenadeGunner_Sandbags_D.png")
normal_image = nodes.new("ShaderNodeTexImage")
normal_image.image = bpy.data.images.load(TEX + "/T_RifleGrenadeGunner_Sandbags_N.png")
normal_image.image.colorspace_settings.name = "Non-Color"
# DirectX normal: flip green for Blender.
separate = nodes.new("ShaderNodeSeparateColor")
invert = nodes.new("ShaderNodeMath"); invert.operation = "SUBTRACT"; invert.inputs[0].default_value = 1.0
combine = nodes.new("ShaderNodeCombineColor")
normal_map = nodes.new("ShaderNodeNormalMap")
links.new(normal_image.outputs["Color"], separate.inputs["Color"])
links.new(separate.outputs["Red"], combine.inputs["Red"])
links.new(separate.outputs["Green"], invert.inputs[1])
links.new(invert.outputs[0], combine.inputs["Green"])
links.new(separate.outputs["Blue"], combine.inputs["Blue"])
links.new(combine.outputs["Color"], normal_map.inputs["Color"])
links.new(colour.outputs["Color"], bsdf.inputs["Base Color"])
links.new(normal_map.outputs["Normal"], bsdf.inputs["Normal"])
bsdf.inputs["Roughness"].default_value = 0.92
hatch = bpy.data.materials.get("M_RifleGrenadeGunner_Hatch")
if hatch is not None:
    hatch.use_nodes = True
    vertex_colour = hatch.node_tree.nodes.new("ShaderNodeVertexColor")
    vertex_colour.layer_name = "Col"
    hatch_bsdf = hatch.node_tree.nodes["Principled BSDF"]
    hatch.node_tree.links.new(vertex_colour.outputs["Color"], hatch_bsdf.inputs["Base Color"])
    hatch_bsdf.inputs["Roughness"].default_value = 0.6
bpy.ops.mesh.primitive_plane_add(size=6)
bpy.context.object.data.materials.append(bpy.data.materials.new("Ground"))
bpy.context.object.data.materials[0].diffuse_color = (0.25, 0.25, 0.22, 1)
# A standing figure stand-in to judge the opening.
bpy.ops.mesh.primitive_cylinder_add(radius=0.11, depth=1.4, location=(0, 0, 0.6))
sun = bpy.data.lights.new("Sun", "SUN"); sun.energy = 4.0
sun_object = bpy.data.objects.new("Sun", sun); bpy.context.collection.objects.link(sun_object)
sun_object.rotation_euler = (math.radians(50), 0, math.radians(30))
world = bpy.data.worlds.new("World"); bpy.context.scene.world = world
world.use_nodes = True; world.node_tree.nodes["Background"].inputs[1].default_value = 0.6
camera_data = bpy.data.cameras.new("Cam"); camera_data.lens = 50
camera = bpy.data.objects.new("Cam", camera_data); bpy.context.collection.objects.link(camera)
scene = bpy.context.scene
scene.camera = camera
scene.render.engine = "CYCLES"; scene.cycles.samples = 48; scene.cycles.device = "CPU"
scene.render.resolution_x, scene.render.resolution_y = 960, 540
for index, (distance, height, yaw) in enumerate(((3.2, 1.6, 35), (2.2, 1.0, 160))):
    camera.location = Vector((distance * math.cos(math.radians(yaw)), distance * math.sin(math.radians(yaw)), height))
    direction = Vector((0, 0, 0.25)) - camera.location
    camera.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = OUT.replace(".png", f"_{index}.png")
    bpy.ops.render.render(write_still=True)
print("SANDBAG_PREVIEW done")
