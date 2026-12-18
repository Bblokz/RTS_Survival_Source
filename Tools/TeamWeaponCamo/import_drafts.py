"""Headless: imports Flak 88 veterancy camo draft textures and makes one material instance per draft.

Each instance copies MI_Brumbar_Hull_DesertAPO (the material the Flak 88 team weapon wears), swaps TankDiffuse and
keys team colour on the drafts' red, like the Panzer III rank camo prototypes. Only the prototype folder changes.
Args: draft names (PNG file names in Saved/TeamWeaponCamo/flak88/drafts without .png).
"""
import sys
import unreal

SRC = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/flak88/drafts/"
DEST = "/Game/RTS_Survival/_Prototypes/Flak88VetCamo"
SOURCE_MI = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/Brumbar/Materials/MI_Brumbar_Hull_DesertAPO"
SOURCE_TEXTURE = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/Brumbar/Materials/Brummbar_Yelow_Camo"
# The drafts' red, sRGB (0.50, 0.075, 0.055), in linear for TC_KeyColor (same red as the Panzer III camo).
RED_LINEAR = unreal.LinearColor(0.2140, 0.0070, 0.0044, 1.0)
names = sys.argv[1:]
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary
try:
    source_texture = unreal.load_asset(SOURCE_TEXTURE)
    for name in names:
        task = unreal.AssetImportTask()
        task.filename = SRC + name + ".png"
        task.destination_path = DEST + "/Textures"
        task.destination_name = "T_Flak88_VetCamo_" + name
        task.automated = True
        task.replace_existing = True
        task.save = False
        tools.import_asset_tasks([task])
        texture = unreal.load_asset(DEST + "/Textures/T_Flak88_VetCamo_" + name)
        for prop in ("compression_settings", "lod_group", "srgb", "mip_gen_settings", "max_texture_size"):
            texture.set_editor_property(prop, source_texture.get_editor_property(prop))
        unreal.EditorAssetLibrary.save_loaded_asset(texture)
        mi_path = DEST + "/MI_Flak88_VetCamo_" + name
        if unreal.EditorAssetLibrary.does_asset_exist(mi_path):
            unreal.EditorAssetLibrary.delete_asset(mi_path)
        mi = unreal.EditorAssetLibrary.duplicate_asset(SOURCE_MI, mi_path)
        lib.set_material_instance_texture_parameter_value(mi, "TankDiffuse", texture)
        lib.set_material_instance_vector_parameter_value(mi, "TC_KeyColor", RED_LINEAR)
        lib.set_material_instance_vector_parameter_value(mi, "TC_KeyColor2", unreal.LinearColor(0, 0, 0, 0))
        lib.set_material_instance_scalar_parameter_value(mi, "TC_Strength", 0.95)
        lib.set_material_instance_scalar_parameter_value(mi, "TC_KeyMin", 0.08)
        lib.set_material_instance_scalar_parameter_value(mi, "TC_KeyMax", 0.15)
        lib.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)
        unreal.log("TWCAMO imported " + mi.get_path_name())
finally:
    unreal.SystemLibrary.quit_editor()
