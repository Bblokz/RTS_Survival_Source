"""Imports the torn plates of the scrap heap (vel_plates_blender.py) with two smaller LODs, no collision, the rust of the heap.   Called by vel_materials.py."""
import unreal

BASE = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Terrain"
FBX = "V:/RR_Velbert/terrain/r8/fbx/SM_VEL_ScrapPlates.fbx"


def build(folder=BASE + "/Meshes", iron=BASE + "/Scrap/MI_VEL_IronPile"):
    ui = unreal.FbxImportUI()
    for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(k, v)
    d = ui.get_editor_property("static_mesh_import_data")
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, build_nanite=False, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        d.set_editor_property(k, v)
    t = unreal.AssetImportTask()
    for k, v in dict(filename=FBX, destination_path=folder, destination_name="SM_VEL_ScrapPlates", automated=True, save=False, replace_existing=True, options=ui).items():
        t.set_editor_property(k, v)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    m = unreal.load_asset(folder + "/SM_VEL_ScrapPlates")
    o, r = unreal.StaticMeshReductionOptions(), []
    o.auto_compute_lod_screen_size = False
    for share, screen in ((1.0, 1.0), (0.37, 0.16), (0.2, 0.07)):
        s = unreal.StaticMeshReductionSettings()
        s.percent_triangles, s.screen_size = share, screen
        r.append(s)
    o.reduction_settings = r
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    sms.set_lods(m, o)
    sms.remove_collisions(m)
    m.set_material(0, unreal.load_asset(iron))
    b = m.get_bounding_box()
    print("VELBERT_ plates: slots %d, triangles %s, size %s, lowest %.1f, saved %s" % (len(m.static_materials), [m.get_num_triangles(i) for i in range(m.get_num_lods())], [round(v) for v in (b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z)], b.min.z,
                                                                       unreal.EditorAssetLibrary.save_loaded_asset(m, False)))
    old = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Paris/Tower/Mesh/SM_ParisTower_Plates")
    print("VELBERT_ the Paris plates they replace: triangles %s, slots %d" % ([old.get_num_triangles(i) for i in range(old.get_num_lods())], len(old.static_materials)))
