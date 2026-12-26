"""Commandlet step: Saved/Paris/terrain/roofs/FBX (blender/gen_roofs.py) -> .../Paris/Terrain/Meshes/SM_Paris_RoofFall_{A,B,C}, with the Haussmann kit's materials.  No collision.
Needs a renderer for nothing; run_cmdlet_render.sh or run_cmdlet.sh."""
import unreal

SRC, DIR = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/roofs/FBX", "/Game/RTS_Survival/Blueprints/Environment/Paris/Terrain/Meshes"
MATS = "/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Materials/MI_ParisRuin_"
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
ui = unreal.FbxImportUI()
for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
    ui.set_editor_property(k, v)
for k, v in dict(auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, vertex_color_import_option=unreal.VertexColorImportOption.REPLACE,
                 combine_meshes=True, build_nanite=False, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
    ui.static_mesh_import_data.set_editor_property(k, v)
for source, name in (("SM_ParisHaus_R1_RoofFall", "A"), ("SM_ParisHaus_R2_RoofTent", "B"), ("SM_ParisHaus_R3_RoofLean", "C")):
    t = unreal.AssetImportTask()
    for k, v in dict(filename="%s/%s.FBX" % (SRC, source), destination_path=DIR, destination_name="SM_Paris_RoofFall_" + name, automated=True, save=False, replace_existing=True, options=ui).items():
        t.set_editor_property(k, v)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    mesh = unreal.load_asset(DIR + "/SM_Paris_RoofFall_" + name)
    for i, slot in enumerate(mesh.static_materials):
        mesh.set_material(i, unreal.load_asset(MATS + ("Rubble" if "Rubble" in str(slot.material_slot_name) else "Wall")))
    mesh.set_editor_property("light_map_coordinate_index", 1)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(mesh, False)
    box = mesh.get_bounding_box()
    unreal.log_warning("PARIS_ROOF %s saved %s tris %d mats %s box %s %s" % (name, ok, mesh.get_num_triangles(0), [s.material_interface.get_name() for s in mesh.static_materials], box.min, box.max))
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
