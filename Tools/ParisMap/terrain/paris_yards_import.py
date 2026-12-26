"""Commandlet step: Saved/Paris/terrain/yards/FBX (blender/gen_yards.py) -> .../Paris/Terrain/Meshes/SM_Paris_{SquareSetts,BasinRim,YardSlabs}.  No collision."""
import unreal

SRC, DIR, NAME = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/yards/FBX", "/Game/RTS_Survival/Blueprints/Environment/Paris/Terrain/Meshes", ("SM_Paris_SquareSetts", "SM_Paris_BasinRim", "SM_Paris_YardSlabs", "SM_Paris_ExitKerbs")
SEINE = "/Game/RTS_Survival/Blueprints/Environment/Paris/Seine/Materials/"
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
ui = unreal.FbxImportUI()
for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
    ui.set_editor_property(k, v)
for k, v in dict(auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, vertex_color_import_option=unreal.VertexColorImportOption.REPLACE,
                 combine_meshes=True, build_nanite=False, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
    ui.static_mesh_import_data.set_editor_property(k, v)
editor = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
for name in NAME:
    t = unreal.AssetImportTask()
    for k, v in dict(filename="%s/%s.fbx" % (SRC, name), destination_path=DIR, destination_name=name, automated=True, save=False, replace_existing=True, options=ui).items():
        t.set_editor_property(k, v)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    mesh = unreal.load_asset(DIR + "/" + name)
    for i in range(len(mesh.static_materials)):
        mesh.set_material(i, unreal.load_asset(SEINE + "MI_PSeine_Stone"))
    mesh.set_editor_property("light_map_coordinate_index", 1)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(mesh, False)
    box = mesh.get_bounding_box()
    unreal.log_warning("PARIS_YARDS %s saved %s tris %d box %s %s" % (name, ok, mesh.get_num_triangles(0), box.min, box.max))
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
