"""Blender (4.0, -b): renders a stepped wall ring from wall_outline_proto.py pieces with the real meshes.

blender -b --factory-startup -P render_outline_joints.py -- <fbx folder> <pieces json> <shape> <out folder>
Writes <shape>_top.png, <shape>_inner_corner.png (oblique on the first inward corner, from inside and outside) and
<shape>_gate.png. Colours: straight grey, convex corner blue, inward corner orange, gate green.
"""
import json
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

ARGS = sys.argv[sys.argv.index("--") + 1:]
FBX, PIECES, SHAPE, OUT = ARGS
MESHES = {
    "Straight": ["SM_RustedRefinery_WalkableWall"],
    "Corner": ["SM_RustedRefinery_WalkableWallConnection_Left"],
    "InnerCorner": ["SM_RustedRefinery_WalkableWallInnerCorner"],
    "Gate": ["SM_RusWallGateC_Frame", "SM_RusWallGateC_Leaf"],
}
COLOURS = {"Straight": (0.62, 0.62, 0.6, 1), "Corner": (0.25, 0.45, 0.85, 1), "InnerCorner": (0.95, 0.55, 0.15, 1),
           "Gate": (0.3, 0.75, 0.35, 1)}
UE_TO_BL = Matrix.Diagonal((0.01, -0.01, 0.01, 1.0))
BL_TO_UE = UE_TO_BL.inverted()


def ue_point(x, y, z):
    return UE_TO_BL @ Vector((x, y, z))


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "OBJECT"
    scene.display.shading.show_cavity = True
    scene.render.resolution_x = 1400
    scene.render.resolution_y = 1000
    return scene


def load_templates():
    templates = {}
    for kind, names in MESHES.items():
        objects = []
        for name in names:
            before = set(bpy.data.objects)
            bpy.ops.import_scene.fbx(filepath=os.path.join(FBX, name + ".fbx"), global_scale=1.0)
            bpy.context.view_layer.update()
            imported = set(bpy.data.objects) - before
            # Unparent with the world pose kept before the import's empties go.
            for obj in imported:
                world = obj.matrix_world.copy()
                obj.parent = None
                obj.matrix_world = world
            for obj in imported:
                lod = obj.name.rsplit("_", 1)[-1]
                if obj.type != "MESH" or obj.name.startswith("UCX") or (lod.startswith("LOD") and lod != "LOD0"):
                    bpy.data.objects.remove(obj)
                    continue
                obj.hide_render = True
                objects.append(obj)
        templates[kind] = objects
    return templates


def place(templates, piece):
    yaw = math.radians(piece["yaw"])
    s = piece["scale"]
    ue = Matrix.Translation((piece["pivot"][0], piece["pivot"][1], 0.0)) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Diagonal((s, s, s, 1.0))
    for template in templates[piece["kind"]]:
        obj = template.copy()
        bpy.context.scene.collection.objects.link(obj)
        obj.hide_render = False
        obj.matrix_world = UE_TO_BL @ ue @ BL_TO_UE @ template.matrix_world
        obj.color = COLOURS[piece["kind"]]
        corners = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
        print("PLACED", piece["kind"], [round(min(c[i] for c in corners), 1) for i in range(3)],
              [round(max(c[i] for c in corners), 1) for i in range(3)])


def camera(scene, location, target, ortho=None, lens=35):
    data = bpy.data.cameras.new("cam")
    cam = bpy.data.objects.new("cam", data)
    scene.collection.objects.link(cam)
    cam.location = location
    direction = target - location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    data.clip_end = 100000
    data.lens = lens
    if ortho:
        data.type = "ORTHO"
        data.ortho_scale = ortho
    scene.camera = cam
    return cam


def shoot(scene, name):
    scene.render.filepath = os.path.join(OUT, "%s_%s.png" % (SHAPE, name))
    bpy.ops.render.render(write_still=True)


def main():
    scene = reset()
    templates = load_templates()
    pieces = json.load(open(PIECES))[SHAPE]
    for piece in pieces:
        place(templates, piece)
    xs = [p["pivot"][0] for p in pieces]
    ys = [p["pivot"][1] for p in pieces]
    centre = ue_point((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, 0)
    size = max(max(xs) - min(xs), max(ys) - min(ys)) * 0.01 * 1.3
    camera(scene, centre + Vector((0, 0, 200)), centre, ortho=size)
    shoot(scene, "top")
    inner = next(p for p in pieces if p["kind"] == "InnerCorner")
    yaw = math.radians(inner["yaw"])
    out = Vector((math.cos(yaw), -math.sin(yaw), 0))  # outward in Blender axes (Y flipped)
    walk = Vector((-math.sin(yaw), -math.cos(yaw), 0))
    q = ue_point(inner["pivot"][0], inner["pivot"][1], 0) + walk * (-1.59)
    camera(scene, q - out * 14 - walk * 10 + Vector((0, 0, 16)), q + Vector((0, 0, 4)), lens=30)
    shoot(scene, "inner_corner_in")
    camera(scene, q + out * 22 + walk * 8 + Vector((0, 0, 14)), q + Vector((0, 0, 4)), lens=30)
    shoot(scene, "inner_corner_out")
    gate = next((p for p in pieces if p["kind"] == "Gate"), None)
    if gate:
        g = math.radians(gate["yaw"])
        along = Vector((math.cos(g), -math.sin(g), 0))
        gout = Vector((math.sin(g), math.cos(g), 0))
        c = ue_point(gate["pivot"][0], gate["pivot"][1], 0) + along * (-5.35 * gate["scale"])
        camera(scene, c + gout * 24 + along * 10 + Vector((0, 0, 12)), c + Vector((0, 0, 5)), lens=30)
        shoot(scene, "gate_out")
        camera(scene, c - gout * 22 - along * 12 + Vector((0, 0, 18)), c + Vector((0, 0, 5)), lens=30)
        shoot(scene, "gate_in")


main()
