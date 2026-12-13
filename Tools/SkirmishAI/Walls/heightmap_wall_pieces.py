"""Blender (4.0, -b): plan-view height maps of the exported Soviet wall pieces, in Unreal axes and centimetres.

blender -b --factory-startup -P heightmap_wall_pieces.py -- <fbx folder> <out json>
Rays are cast straight down on a 10 cm grid; each cell holds the top height (cm) or -1 where nothing stands.
The FBX import is in metres with Unreal Y flipped; the json is converted back (x_ue = x_bl, y_ue = -y_bl).
"""
import json
import os
import sys

import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:]
FBX_FOLDER, OUT_JSON = args[0], args[1]
CELL_CM = 10.0


def main():
    result = {}
    for file_name in sorted(os.listdir(FBX_FOLDER)):
        if not file_name.endswith(".fbx"):
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=os.path.join(FBX_FOLDER, file_name), global_scale=1.0)
        scene = bpy.context.scene
        depsgraph = bpy.context.evaluated_depsgraph_get()
        meshes = [obj for obj in scene.objects if obj.type == "MESH"]
        corners = [obj.matrix_world @ Vector(corner) for obj in meshes for corner in obj.bound_box]
        low_x = min(c.x for c in corners) * 100.0
        high_x = max(c.x for c in corners) * 100.0
        low_y = min(-c.y for c in corners) * 100.0
        high_y = max(-c.y for c in corners) * 100.0
        top = max(c.z for c in corners) + 1.0
        columns = int((high_y - low_y) / CELL_CM) + 1
        rows = int((high_x - low_x) / CELL_CM) + 1
        grid = []
        for row in range(rows):
            x_ue = low_x + row * CELL_CM
            line = []
            for column in range(columns):
                y_ue = low_y + column * CELL_CM
                hit, location, _, _, _, _ = scene.ray_cast(depsgraph, Vector((x_ue / 100.0, -y_ue / 100.0, top)),
                                                           Vector((0, 0, -1)))
                line.append(round(location.z * 100.0) if hit else -1)
            grid.append(line)
        name = file_name[:-4]
        result[name] = {"x0": low_x, "y0": low_y, "cell": CELL_CM, "rows": rows, "columns": columns, "grid": grid}
        print("RTS_WALL_HEIGHTMAP {} x={:.0f}..{:.0f} y={:.0f}..{:.0f}".format(name, low_x, high_x, low_y, high_y))
    with open(OUT_JSON, "w") as handle:
        json.dump(result, handle)


main()
