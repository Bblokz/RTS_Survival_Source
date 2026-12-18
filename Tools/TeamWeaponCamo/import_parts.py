"""Headless: imports team weapon veterancy camo textures and makes one material instance per part and texture.

Args: <Part>=<png name> ... (png in Saved/TeamWeaponCamo/weapons/<Part>/out/<png name>.png), optional "--dest=<folder>".
Per part (Saved/TeamWeaponCamo/weapons/parts_unreal.json):
  * atlas parts (carriages on MI_Brumbar_Hull_DesertAPO): the instance copies that instance and swaps TankDiffuse.
  * full-UV parts (gun materials without a team colour key): a new instance of MM_Ger_PostApoTank_NoBlend_FullUV with
    TankDiffuse = the camo, TankNormal / TankSpecular / Tank_R_AO_M = the gun's own maps where it has them, and the
    atlas decal icons off.
Both get the veterancy red keyed to team colour (as the vehicle camos). Assets: <dest>/<Part>/T_TWVet_<Part>_<name>,
MI_TWVet_<Part>_<name>. Default dest: /Game/RTS_Survival/Blueprints/Squads/TeamWeapons/VeterancyCamo.
"""
import json
import sys
import traceback

import unreal

W = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/weapons/"
DEST = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/VeterancyCamo"
ATLAS_MI = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/Brumbar/Materials/" \
           "MI_Brumbar_Hull_DesertAPO"
FULL_MASTER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/JagdPanzerIV70/Materials/" \
              "MM_Ger_PostApoTank_NoBlend_FullUV"
# The veterancy red, sRGB (0.50, 0.075, 0.055), in linear: MF_TeamColor_CamoSwap recolours it to the owner.
KEY_VECTORS = {"TC_KeyColor": unreal.LinearColor(0.2140, 0.0070, 0.0044, 1.0),
               "TC_KeyColor2": unreal.LinearColor(0, 0, 0, 0)}
KEY_SCALARS = {"TC_KeyMin": 0.08, "TC_KeyMax": 0.15, "TC_Strength": 0.95}
TABLE = json.load(open(W + "parts_unreal.json"))
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def import_texture(png, folder, name, like):
    task = unreal.AssetImportTask()
    task.filename = png
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    tools.import_asset_tasks([task])
    texture = unreal.load_asset(folder + "/" + name)
    for prop in ("srgb", "compression_settings", "lod_group", "mip_gen_settings", "filter", "address_x", "address_y"):
        try:
            texture.set_editor_property(prop, like.get_editor_property(prop))
        except Exception:
            pass
    eal.save_loaded_asset(texture)
    return texture


def full_uv_instance(path, part, texture):
    folder, name = path.rsplit("/", 1)
    factory = unreal.MaterialInstanceConstantFactoryNew()
    instance = tools.create_asset(name, folder, unreal.MaterialInstanceConstant, factory)
    mel.set_material_instance_parent(instance, unreal.load_asset(FULL_MASTER))
    mel.set_material_instance_texture_parameter_value(instance, "TankDiffuse", texture)
    for key, parameter in (("normal", "TankNormal"), ("specular", "TankSpecular"), ("raom", "Tank_R_AO_M")):
        source = part["textures"].get(key)
        if source:
            mel.set_material_instance_texture_parameter_value(instance, parameter, unreal.load_asset(source))
    # The master stamps up to four decal icons at atlas UVs; a gun's own layout would put them anywhere.
    for index in range(1, 5):
        mel.set_material_instance_scalar_parameter_value(instance, "EnableIcon%d" % index, 0.0)
    return instance


def make(part_name, png_name, dest):
    part = TABLE[part_name]
    folder = dest + "/" + part_name
    like = unreal.load_asset(part["textures"]["diffuse"])
    texture = import_texture(W + part_name + "/out/" + png_name + ".png", folder,
                             "T_TWVet_%s_%s" % (part_name, png_name), like)
    path = folder + "/MI_TWVet_%s_%s" % (part_name, png_name)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    if part["atlas"]:
        instance = eal.duplicate_asset(ATLAS_MI, path)
        mel.set_material_instance_texture_parameter_value(instance, "TankDiffuse", texture)
    else:
        instance = full_uv_instance(path, part, texture)
    for name, value in KEY_VECTORS.items():
        mel.set_material_instance_vector_parameter_value(instance, name, value)
    for name, value in KEY_SCALARS.items():
        mel.set_material_instance_scalar_parameter_value(instance, name, value)
    mel.update_material_instance(instance)
    eal.save_loaded_asset(instance)
    unreal.log("TWCAMO imported %s for %s (slot material %s)" % (instance.get_path_name(), part["mesh"],
                                                                 part["material"]))


try:
    dest = DEST
    for argument in sys.argv[1:]:
        if argument.startswith("--dest="):
            dest = argument.split("=", 1)[1]
    for argument in sys.argv[1:]:
        if argument.startswith("--"):
            continue
        part_name, png_name = argument.split("=", 1)
        try:
            make(part_name, png_name, dest)
        except Exception:
            unreal.log_error("TWCAMO failed %s: %s" % (argument, traceback.format_exc()))
finally:
    unreal.SystemLibrary.quit_editor()
