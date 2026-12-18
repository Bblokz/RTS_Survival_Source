"""Headless (needs TWCAMO_RHI=-RenderOffscreen): exports the Flak 88 team weapon skeletal mesh to FBX for its UVs."""
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/flak88/mesh/"
MESH = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Flak88Wheels/Mesh/SK_FlakwithWheels"
try:
    task = unreal.AssetExportTask()
    task.object = unreal.load_asset(MESH)
    task.filename = OUT + "flak88_tw.fbx"
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    options = unreal.FbxExportOption()
    options.set_editor_property("bake_material_inputs", unreal.FbxMaterialBakeMode.DISABLED)
    task.options = options
    unreal.log("TWCAMO export ok=" + str(unreal.Exporter.run_asset_export_task(task)))
finally:
    unreal.SystemLibrary.quit_editor()
