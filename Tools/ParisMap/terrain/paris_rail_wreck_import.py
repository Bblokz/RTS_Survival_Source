"""Commandlet step: Saved/Paris/terrain/rail_wreck/FBX (blender/gen_rail_wreck.py) -> .../Paris/Terrain/Meshes/SM_Paris_RailWreck.  No collision: the yard stays free."""
import unreal

SRC, DIR, NAME = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/rail_wreck/FBX", "/Game/RTS_Survival/Blueprints/Environment/Paris/Terrain/Meshes", "SM_Paris_RailWreck"
STONE = "/Game/RTS_Survival/Blueprints/Environment/Paris/ArcInvalides/Materials/"
SEINE = "/Game/RTS_Survival/Blueprints/Environment/Paris/Seine/Materials/"
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
ui = unreal.FbxImportUI()
for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
    ui.set_editor_property(k, v)
for k, v in dict(auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, vertex_color_import_option=unreal.VertexColorImportOption.REPLACE,
                 combine_meshes=True, build_nanite=False, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
    ui.static_mesh_import_data.set_editor_property(k, v)
t = unreal.AssetImportTask()
for k, v in dict(filename="%s/%s.fbx" % (SRC, NAME), destination_path=DIR, destination_name=NAME, automated=True, save=False, replace_existing=True, options=ui).items():
    t.set_editor_property(k, v)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
mesh = unreal.load_asset(DIR + "/" + NAME)
slots = [str(s.material_slot_name) for s in mesh.static_materials]
for i, slot in enumerate(slots):
    mesh.set_material(i, unreal.load_asset(SEINE + ("MI_PSeine_Steel" if "Bronze" in slot else "MI_PSeine_Rubble")) if "Stone" not in slot else unreal.load_asset(STONE + "MI_ParisStone_Wall"))
mesh.set_editor_property("light_map_coordinate_index", 1)
ok = unreal.EditorAssetLibrary.save_loaded_asset(mesh, False)
box = mesh.get_bounding_box()
unreal.log_warning("PARIS_WRECK saved %s slots %s hulls %d box %s %s" % (ok, slots, unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).get_convex_collision_count(mesh), box.min, box.max))
