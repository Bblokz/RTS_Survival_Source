"""Blender (4.0, -b): joint face depth maps of the Soviet walkable wall pieces, Unreal axes and centimetres.

blender -b --factory-startup -P joint_face_maps.py -- <fbx folder> <out json>
For every joint face a piece has, rays are cast along the walk axis from outside the piece toward it on a 5 cm grid of
(across, up). Each cell holds the coordinate along the cast axis where the ray first meets the mesh, or null.
Two faces that meet fit when, after placing both pieces, the hit coordinates of the shared cells coincide.
The FBX import is in metres with Unreal Y flipped (x_ue = x_bl * 100, y_ue = -y_bl * 100, z_ue = z_bl * 100).
"""
import json
import os
import sys

import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:]
FBX_FOLDER, OUT_JSON = args[0], args[1]
CELL_CM = 5.0
FAR_CM = 2000.0
# (mesh, face name, cast axis 'x'|'y', cast sign (+1 casts toward +axis), across range, up range, start coordinate)
FACES = [
    ("SM_RustedRefinery_WalkableWall", "start", "y", 1, (-350, 350), (0, 780), -1400.0),
    ("SM_RustedRefinery_WalkableWall", "end", "y", -1, (-350, 350), (0, 780), 200.0),
    ("SM_RustedRefinery_WalkableWallConnection_Left", "start", "y", 1, (-350, 350), (0, 780), -200.0),
    ("SM_RustedRefinery_WalkableWallConnection_Left", "stub_end", "x", 1, (800, 1400), (0, 780), -600.0),
    ("SM_RustedRefinery_WalkableWallConnection_Right", "stub_start", "x", 1, (-1400, -800), (0, 780), -600.0),
    ("SM_RustedRefinery_WalkableWallConnection_Right", "end", "y", -1, (-350, 350), (0, 780), 200.0),
    ("SM_RustedRefinery_WalkableGate", "start", "y", 1, (-350, 350), (0, 780), -1100.0),
    ("SM_RustedRefinery_WalkableGate", "end", "y", -1, (-350, 350), (0, 780), 1100.0),
]


def to_blender(x_ue, y_ue, z_ue):
    return Vector((x_ue / 100.0, -y_ue / 100.0, z_ue / 100.0))


def cast_face(scene, depsgraph, axis, sign, across_range, up_range, start):
    cells = []
    across_values = [across_range[0] + i * CELL_CM for i in range(int((across_range[1] - across_range[0]) / CELL_CM) + 1)]
    up_values = [up_range[0] + i * CELL_CM for i in range(int((up_range[1] - up_range[0]) / CELL_CM) + 1)]
    for up in up_values:
        row = []
        for across in across_values:
            if axis == "y":
                origin = to_blender(across, start, up)
                direction = to_blender(0.0, float(sign), 0.0)
            else:
                origin = to_blender(start, across, up)
                direction = to_blender(float(sign), 0.0, 0.0)
            hit, location, _normal, _index, _obj, _matrix = scene.ray_cast(depsgraph, origin, direction.normalized(),
                                                                           distance=FAR_CM / 100.0)
            if not hit:
                row.append(None)
                continue
            row.append(round(location.x * 100.0, 1) if axis == "x" else round(-location.y * 100.0, 1))
        cells.append(row)
    return {"across": across_values, "up": up_values, "hits": cells}


def main():
    result = {}
    for mesh_name in sorted({face[0] for face in FACES}):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=os.path.join(FBX_FOLDER, mesh_name + ".fbx"), global_scale=1.0)
        scene = bpy.context.scene
        depsgraph = bpy.context.evaluated_depsgraph_get()
        for name, face, axis, sign, across_range, up_range, start in FACES:
            if name != mesh_name:
                continue
            result[name + ":" + face] = dict(axis=axis, sign=sign,
                                             **cast_face(scene, depsgraph, axis, sign, across_range, up_range, start))
    with open(OUT_JSON, "w") as handle:
        json.dump(result, handle)


main()
