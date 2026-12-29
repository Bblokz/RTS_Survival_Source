"""Build the timing-only FBX with Blender's background Python."""

from pathlib import Path

import bpy

HERE = Path(__file__).resolve().parent
OUT = HERE / "out" / "r3" / "SM_CobbleTiming.fbx"


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    points, faces = [], []
    for i in range(6):
        x = -16.8 + i * 5.6
        first = len(points)
        points.extend(((x, -12, 0), (x + 5.6, -12, 0), (x + 5.6, 12, 0), (x, 12, 0)))
        faces.extend(((first, first + 1, first + 2), (first, first + 2, first + 3)))
    mesh = bpy.data.meshes.new("CobbleTiming")
    mesh.from_pydata(points, [], faces)
    uv = mesh.uv_layers.new(name="UVMap")
    # Keep one metre of UV0 equal to one metre of geometry, repeating the D_A
    # carriageway strip inside the gutter and away from the manhole.
    # UE flips V on FBX import, so author the complementary V here.
    corners = ((1 / 3, 0.8), (2 / 3, 0.8), (2 / 3, 0.2), (1 / 3, 0.2))
    for loop in mesh.loops:
        uv.data[loop.index].uv = corners[loop.vertex_index % 4]
    obj = bpy.data.objects.new("SM_CobbleTiming", mesh)
    bpy.context.collection.objects.link(obj)
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    OUT.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.fbx(filepath=str(OUT), use_selection=True, axis_forward="-Y", axis_up="Z",
                             apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
                             add_leaf_bones=False, bake_anim=False)


if __name__ == "__main__":
    main()
