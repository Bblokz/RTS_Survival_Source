"""Blender side of atmo_fog_gen.py: npz -> fbx, one number = 1 cm in Unreal.  UV = (thickness, violet).
Four files per cloth, each turned or mirrored another way: atmo_build.py imports them until nine known points lie right."""
import sys

import bpy
import numpy as np

OUT = sys.argv[-1]
for level, (way, sx, sy) in [(q, w) for q in ("Low", "High") for w in (("a", 1, -1), ("b", -1, 1), ("c", 1, 1), ("d", -1, -1))]:
    m = np.load(OUT + level + ".npz")
    v = m["v"] * np.array([sx, sy, 1.0])
    name = "SM_ParisAtmo_Fog_%s_%s" % (level, way)
    me = bpy.data.meshes.new(name)
    me.from_pydata(v.tolist(), [], m["quads"].tolist())
    uv = me.uv_layers.new(name="UVMap")
    at = np.empty(len(me.loops), dtype=np.int32)
    me.loops.foreach_get("vertex_index", at)
    uv.data.foreach_set("uv", np.stack([m["t"][at], m["violet"][at]], axis=1).astype(np.float32).reshape(-1))
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.materials.append(bpy.data.materials.new("Fog"))
    me.update()
    o = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(o)
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.ops.export_scene.fbx(filepath=OUT + name + ".fbx", use_selection=True, mesh_smooth_type="FACE", apply_scale_options="FBX_SCALE_UNITS", add_leaf_bones=False,
                             bake_space_transform=True, axis_forward="-Y", axis_up="Z")
    print("FOG", name, len(me.vertices), "points", len(me.polygons), "quads, normal z", round(me.polygons[0].normal.z, 2))
