"""Blender (4.0, -b): measures the joint faces of the Soviet walkable wall pieces in Unreal axes and centimetres.

blender -b --factory-startup -P measure_wall_joints.py -- <fbx folder> <out json>
Per piece: all vertices (Unreal axes, cm), the extremes, and the cross-section of every flat end face: the vertices
within 1 cm of the extreme plane, reported as (across, up) points with their bounds. Joints line up when two faces
that meet share the same bounds across and up.
The FBX import is in metres with Unreal Y flipped (x_ue = x_bl * 100, y_ue = -y_bl * 100, z_ue = z_bl * 100).
"""
import json
import os
import sys

import bpy

args = sys.argv[sys.argv.index("--") + 1:]
FBX_FOLDER, OUT_JSON = args[0], args[1]
PLANE_TOLERANCE_CM = 1.0


def read_vertices():
    points = []
    for obj in bpy.context.scene.objects:
        if obj.type != "MESH":
            continue
        for vertex in obj.data.vertices:
            world = obj.matrix_world @ vertex.co
            points.append((world.x * 100.0, -world.y * 100.0, world.z * 100.0))
    return points


def face_section(points, axis, value):
    across_axis = 1 if axis == 0 else 0
    section = [(p[across_axis], p[2]) for p in points if abs(p[axis] - value) <= PLANE_TOLERANCE_CM]
    if not section:
        return None
    return {
        "count": len(section),
        "across": [min(s[0] for s in section), max(s[0] for s in section)],
        "up": [min(s[1] for s in section), max(s[1] for s in section)],
    }


def main():
    result = {}
    for file_name in sorted(os.listdir(FBX_FOLDER)):
        if not file_name.endswith(".fbx"):
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=os.path.join(FBX_FOLDER, file_name), global_scale=1.0)
        points = read_vertices()
        extremes = {
            "x": [min(p[0] for p in points), max(p[0] for p in points)],
            "y": [min(p[1] for p in points), max(p[1] for p in points)],
            "z": [min(p[2] for p in points), max(p[2] for p in points)],
        }
        faces = {
            "y_min": face_section(points, 1, extremes["y"][0]),
            "y_max": face_section(points, 1, extremes["y"][1]),
            "x_min": face_section(points, 0, extremes["x"][0]),
            "x_max": face_section(points, 0, extremes["x"][1]),
        }
        result[os.path.splitext(file_name)[0]] = {"extremes": extremes, "faces": faces, "vertices": points}
    with open(OUT_JSON, "w") as handle:
        json.dump(result, handle)


main()
