"""Headless: imports the German pit gun veterancy camos (make_Flak88Pit_vet.py, make_SmallPit_vet.py), fixes the Rail
Pak gun's material slots and reports what DA_VeterancyCamo already holds for these materials (read only).

Per draft: T_TWVet_<Part>_<draft> (the camo), T_TWVet_<Part>_RAOM (the gun's roughness / metallic packed R rough,
G AO, B metal from its separate maps or the infantry MetRouAO atlas) and MI_TWVet_<Part>_<draft>, an instance of
MM_Ger_PostApoTank_NoBlend_FullUV with the gun's own normal map, atlas decal icons off and the veterancy red keyed to
team colour. Nothing is registered in DA_VeterancyCamo here.

Rail Pak: SK_Pak40Rail's slots were WorldGridMaterial (the build script edited copies of the slot structs). Each slot
gets the material named by its slot name, as build_railpak_bunker.py intended.
Args: "--rail" also fixes the Rail Pak slots ("--rail-only": only that); "--dest=<folder>".
"""
import sys
import traceback

import unreal

W = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/weapons/"
DEST = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/VeterancyCamo"
FULL_MASTER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/JagdPanzerIV70/Materials/" \
              "MM_Ger_PostApoTank_NoBlend_FullUV"
DA = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/VeterancyCamo/DA_VeterancyCamo"
FLAK = "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/Flak88/Textures/"
INF = "/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/MMaterial/"
PARTS = {
    "Flak88Pit_01": dict(drafts=["EisernesKreuz"], diffuse=FLAK + "Flak88_01_BC", normal=FLAK + "Flak88_01_N"),
    "Flak88Pit_02": dict(drafts=["EisernesKreuz"], diffuse=FLAK + "Flak88_02_BC", normal=FLAK + "Flak88_02_N"),
    "Panzerschreck": dict(drafts=["EisernesKreuz"], diffuse=INF + "T_Ger_InfWeapons_Base_atlas",
                          normal=INF + "T_Ger_InfWeapons_Normal_Atlas"),
    "Puppchen": dict(drafts=["PlainDark", "SwatchSplinter"], diffuse=INF + "T_Ger_InfWeapons_Base_atlas",
                     normal=INF + "T_Ger_InfWeapons_Normal_Atlas"),
}
RAIL_MESH = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/RailPakBunker/Mesh/SK_Pak40Rail"
RAIL_MATERIALS = {
    "M_Pak40": "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak40_75MM/Material/M_Pak40",
    "Pak_40_Wheel_D_Mat": "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak40_75MM/Material/Pak_40_Wheel_D_Mat",
    "RailMaterial": "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/Meshes/H1/Textures/"
                    "MI_Tiger1H_PostApo_Rail",
}
KEY_VECTORS = {"TC_KeyColor": unreal.LinearColor(0.2140, 0.0070, 0.0044, 1.0),
               "TC_KeyColor2": unreal.LinearColor(0, 0, 0, 0)}
KEY_SCALARS = {"TC_KeyMin": 0.08, "TC_KeyMax": 0.15, "TC_Strength": 0.95}

tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def import_texture(png, folder, name, like, linear=False):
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
    if linear:
        texture.set_editor_property("srgb", False)
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    eal.save_loaded_asset(texture)
    return texture


def make_part(part_name, dest):
    part = PARTS[part_name]
    folder = dest + "/" + part_name
    master = unreal.load_asset(FULL_MASTER)
    raom = import_texture(W + part_name + "/out/RAOM.png", folder, "T_TWVet_%s_RAOM" % part_name,
                          unreal.load_asset(part["diffuse"]), linear=True)
    for draft in part["drafts"]:
        texture = import_texture(W + part_name + "/out/" + draft + ".png", folder,
                                 "T_TWVet_%s_%s" % (part_name, draft), unreal.load_asset(part["diffuse"]))
        path = folder + "/MI_TWVet_%s_%s" % (part_name, draft)
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
        instance = tools.create_asset(path.rsplit("/", 1)[1], folder, unreal.MaterialInstanceConstant,
                                      unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(instance, master)
        mel.set_material_instance_texture_parameter_value(instance, "TankDiffuse", texture)
        mel.set_material_instance_texture_parameter_value(instance, "TankNormal", unreal.load_asset(part["normal"]))
        mel.set_material_instance_texture_parameter_value(instance, "Tank_R_AO_M", raom)
        for index in range(1, 5):
            mel.set_material_instance_scalar_parameter_value(instance, "EnableIcon%d" % index, 0.0)
        for name, value in KEY_VECTORS.items():
            mel.set_material_instance_vector_parameter_value(instance, name, value)
        for name, value in KEY_SCALARS.items():
            mel.set_material_instance_scalar_parameter_value(instance, name, value)
        mel.update_material_instance(instance)
        eal.save_loaded_asset(instance)
        unreal.log("TWCAMO imported %s" % instance.get_path_name())


def fix_rail_slots():
    mesh = unreal.load_asset(RAIL_MESH)
    fixed = []
    for slot in mesh.get_editor_property("materials"):
        name = str(slot.get_editor_property("material_slot_name"))
        path = RAIL_MATERIALS.get(name)
        material = unreal.load_asset(path) if path else slot.get_editor_property("material_interface")
        copy = unreal.SkeletalMaterial()
        copy.set_editor_property("material_interface", material)
        copy.set_editor_property("material_slot_name", slot.get_editor_property("material_slot_name"))
        try:
            copy.set_editor_property("imported_material_slot_name",
                                     slot.get_editor_property("imported_material_slot_name"))
        except Exception:
            pass
        fixed.append(copy)
    mesh.modify()
    mesh.set_editor_property("materials", fixed)
    saved = eal.save_asset(RAIL_MESH, only_if_is_dirty=False)
    now = [(str(s.material_slot_name), s.material_interface.get_path_name() if s.material_interface else None)
           for s in mesh.get_editor_property("materials")]
    unreal.log("TWCAMO rail slots saved=%s %s" % (saved, now))


def report_da():
    data = unreal.load_asset(DA)
    names = ("M_Flak88_01", "M_Flak88_02", "M_Pak40", "M_GerSmallPit_Gun", "MI_Tiger1H_PostApo_Rail",
             "Pak_40_Wheel_D_Mat")
    swaps = data.get_editor_property("m_swaps")
    unreal.log("TWCAMO DA entries %d" % len(swaps))
    for swap in swaps:
        camo = swap.get_editor_property("camo_material")
        camo_path = camo.get_path_name() if camo else ""
        if not any(camo_path.endswith("." + name) for name in names):
            continue
        plain = swap.get_editor_property("plain_veterancy_material")
        marked = dict(swap.get_editor_property("marked_material_per_mesh"))
        unreal.log("TWCAMO DA has %s: plain=%s marked=%s" % (
            camo_path, plain.get_path_name() if plain else None,
            {str(k.get_path_name() if k else k): str(v.get_path_name() if v else v) for k, v in marked.items()}))


try:
    dest = DEST
    rail = False
    for argument in sys.argv[1:]:
        if argument.startswith("--dest="):
            dest = argument.split("=", 1)[1]
        if argument in ("--rail", "--rail-only"):
            rail = True
    for part_name in ([] if "--rail-only" in sys.argv else PARTS):
        try:
            make_part(part_name, dest)
        except Exception:
            unreal.log_error("TWCAMO failed %s: %s" % (part_name, traceback.format_exc()))
    if rail:
        try:
            fix_rail_slots()
        except Exception:
            unreal.log_error("TWCAMO rail failed: %s" % traceback.format_exc())
    try:
        report_da()
    except Exception:
        unreal.log_error("TWCAMO DA report failed: %s" % traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
