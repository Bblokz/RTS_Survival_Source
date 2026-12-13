"""Blender (4.0, -b) render of each exported Soviet wall piece: top-down and a 3/4 view, pivot marked.

blender -b --factory-startup -P render_wall_pieces.py -- <fbx folder> <out folder>
Prints RTS_WALL_PIECE <name> bounds in Unreal axes (Blender Y is flipped back to Unreal Y).
"""
import math
import os
import sys

import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:]
FBX_FOLDER, OUT_FOLDER = args[0], args[1]
os.makedirs(OUT_FOLDER, exist_ok=True)


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "OBJECT"
    scene.display.shading.show_cavity = True
    scene.render.resolution_x = 1200
    scene.render.resolution_y = 900
    world = bpy.data.worlds.new("World")
    world.color = (0.12, 0.12, 0.14)
    scene.world = world
    return scene


def add_marker(location, colour, size):
    bpy.ops.mesh.primitive_uv_sphere_add(radius=size, location=location)
    marker = bpy.context.active_object
    marker.color = colour
    return marker


def add_camera(scene, location, rotation, ortho_scale=None):
    bpy.ops.object.camera_add(location=location, rotation=rotation)
    camera = bpy.context.active_object
    if ortho_scale:
        camera.data.type = "ORTHO"
        camera.data.ortho_scale = ortho_scale
    camera.data.clip_end = 100000
    scene.camera = camera
    return camera


def render(scene, path):
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def main():
    for file_name in sorted(os.listdir(FBX_FOLDER)):
        if not file_name.endswith(".fbx"):
            continue
        name = file_name[:-4]
        scene = reset_scene()
        bpy.ops.import_scene.fbx(filepath=os.path.join(FBX_FOLDER, file_name), global_scale=1.0)
        meshes = [obj for obj in scene.objects if obj.type == "MESH"]
        for obj in meshes:
            obj.color = (0.75, 0.62, 0.5, 1.0)
        corners = [obj.matrix_world @ Vector(corner) for obj in meshes for corner in obj.bound_box]
        low = Vector((min(c.x for c in corners), min(c.y for c in corners), min(c.z for c in corners)))
        high = Vector((max(c.x for c in corners), max(c.y for c in corners), max(c.z for c in corners)))
        print("RTS_WALL_PIECE {} blender_min={} blender_max={}".format(name, tuple(round(v, 1) for v in low),
                                                                     tuple(round(v, 1) for v in high)))
        size = max(high.x - low.x, high.y - low.y)
        unit = size / 60.0
        # Pivot (red), Unreal +X (green), Unreal +Y (blue; Blender -Y after the FBX import).
        add_marker((0, 0, high.z + unit), (1, 0.1, 0.1, 1), unit * 1.5)
        add_marker((size * 0.25, 0, high.z + unit), (0.1, 1, 0.1, 1), unit)
        add_marker((0, -size * 0.25, high.z + unit), (0.2, 0.4, 1, 1), unit)
        centre = (low + high) / 2
        add_camera(scene, (centre.x, centre.y, high.z + size * 2), (0, 0, 0), ortho_scale=size * 1.4)
        render(scene, os.path.join(OUT_FOLDER, name + "_top.png"))
        distance = size * 1.6
        add_camera(scene, (centre.x + distance * 0.7, centre.y + distance * 0.7, high.z + distance * 0.6),
                   (math.radians(62), 0, math.radians(135)))
        render(scene, os.path.join(OUT_FOLDER, name + "_persp.png"))


main()
