"""Headless (TWCAMO_RHI=-RenderOffscreen): lists SK_FlakwithWheels' LODs and exports them all to one FBX."""
import unreal

MESH = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Flak88Wheels/Mesh/SK_FlakwithWheels"
OUT = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/flak88/mesh/flak88_tw_lods.fbx"
try:
    mesh = unreal.load_asset(MESH)
    subsystem = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    count = subsystem.get_lod_count(mesh)
    unreal.log(f"TWCAMO lods={count}")
    for lod in range(count):
        info = mesh.get_editor_property("lod_info")[lod]
        reduction = info.get_editor_property("reduction_settings")
        unreal.log(f"TWCAMO lod{lod} screen={info.get_editor_property('screen_size').default} "
                   f"tri%={reduction.get_editor_property('num_of_triangles_percentage')} "
                   f"base={info.get_editor_property('has_been_simplified')} "
                   f"uvs={subsystem.get_num_uv_channels(mesh, lod) if hasattr(subsystem, 'get_num_uv_channels') else '?'}")
    task = unreal.AssetExportTask()
    task.object = mesh
    task.filename = OUT
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    options = unreal.FbxExportOption()
    options.set_editor_property("bake_material_inputs", unreal.FbxMaterialBakeMode.DISABLED)
    options.set_editor_property("level_of_detail", True)
    task.options = options
    unreal.log("TWCAMO export ok=" + str(unreal.Exporter.run_asset_export_task(task)))
except Exception as error:
    unreal.log_error("TWCAMO failed " + repr(error))
finally:
    unreal.SystemLibrary.quit_editor()
