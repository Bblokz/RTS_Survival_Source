"""Blender headless: converts the exported Flak 88 FBX into an OBJ (triangles, UVs, normals, one group per material).
Run: blender.exe -b --factory-startup -P fbx_to_obj.py -- <in.fbx> <out.obj>"""
import sys
import bpy

source, target = sys.argv[sys.argv.index("--") + 1:][:2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=source)
bpy.ops.wm.obj_export(filepath=target, export_uv=True, export_normals=True, export_materials=False,
                      export_triangulated_mesh=True, export_material_groups=True, forward_axis='Y', up_axis='Z')
