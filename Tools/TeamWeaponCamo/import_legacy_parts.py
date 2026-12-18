"""Headless: imports the veterancy camos of the older German defense guns and, with --draft, writes a review-only copy
of DA_VeterancyCamo with them for in-game captures (the shared DA is only read).

  * Flak37Old (SK_Flak37mm, MI_Flak38): T_TWVet_Flak37Old_EisernesKreuz (make_Flak37Old_vet.py) in a copy of the
    Flak 37 team weapon gun's MI_TWVet_Flak37_Gun_EisernesKreuz (same normal / RAOM / team colour key).
  * Flakvierling_Mount / Flakvierling_Barrels (SK_Flak4_20mm, slots Building_03_HP_Glass_M / M_Metall_Barrel_Grey):
    camo + flat RAOM (make_Flakvierling_vet.py) in MM_Ger_PostApoTank_NoBlend_FullUV instances with the engine flat
    normal (the mesh had no textures).
  * Old Pak 38 (SK_Pak38) and old Flak 88 (S_FLak88) reuse existing camos: the team weapon Pak 38 and the pit Flak 88
    (same UV layout, checked by setup_legacy_parts.py / leak checks).
Marked materials only: other meshes on these materials keep their look.
Args: --draft (write the DA copy), --dest=<folder>.
"""
import sys
import traceback

import unreal

W = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/weapons/"
DEST = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/VeterancyCamo"
CAMO = DEST + "/"
FULL_MASTER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/JagdPanzerIV70/Materials/" \
              "MM_Ger_PostApoTank_NoBlend_FullUV"
FLAT_NORMAL = "/Engine/EngineMaterials/FlatNormal"
DA = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/VeterancyCamo/DA_VeterancyCamo"
DRAFT_DA = "/Game/RTS_Survival/_Prototypes/PitGunVetCamo/DA_VeterancyCamo_LegacyDrafts"
TURRETS = "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/"
FLAK37_OLD_MESH = TURRETS + "37mmFlak/Skeleton/SK_Flak37mm"
FLAKVIERLING_MESH = TURRETS + "Flak4_20mm/Skeleton/SK_Flak4_20mm"
PAK38_OLD_MESH = TURRETS + "pak38/Mesh/SK_Pak38"
FLAK88_OLD_MESH = TURRETS + "Flak88/Meshes/S_FLak88"
WANTED = {
    TURRETS + "37mmFlak/Skeleton/Materials/MI_Flak38": {
        FLAK37_OLD_MESH: CAMO + "Flak37Old/MI_TWVet_Flak37Old_EisernesKreuz"},
    TURRETS + "pak38/Mesh/M_Pak38": {PAK38_OLD_MESH: CAMO + "Pak38/MI_TWVet_Pak38_EisernesKreuz"},
    TURRETS + "Flak88/Materials/M_Flak88_01": {FLAK88_OLD_MESH: CAMO + "Flak88Pit_01/MI_TWVet_Flak88Pit_01_EisernesKreuz"},
    TURRETS + "Flak88/Materials/M_Flak88_02": {FLAK88_OLD_MESH: CAMO + "Flak88Pit_02/MI_TWVet_Flak88Pit_02_EisernesKreuz"},
    "/Game/ApocalypticCity/Materials/Building_03_HP_Glass_M": {
        FLAKVIERLING_MESH: CAMO + "Flakvierling_Mount/MI_TWVet_Flakvierling_Mount_EisernesKreuz"},
    "/Game/IndustrialArea/Materials/M_Metall_Barrel_Grey": {
        FLAKVIERLING_MESH: CAMO + "Flakvierling_Barrels/MI_TWVet_Flakvierling_Barrels_EisernesKreuz"},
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


def make_flak37_old(dest):
    folder = dest + "/Flak37Old"
    source_texture = unreal.load_asset(CAMO + "Flak37_Gun/T_TWVet_Flak37_Gun_EisernesKreuz")
    texture = import_texture(W + "Flak37Old/out/EisernesKreuz.png", folder, "T_TWVet_Flak37Old_EisernesKreuz",
                             source_texture)
    path = folder + "/MI_TWVet_Flak37Old_EisernesKreuz"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    instance = eal.duplicate_asset(CAMO + "Flak37_Gun/MI_TWVet_Flak37_Gun_EisernesKreuz", path)
    replaced = []
    for name in mel.get_texture_parameter_names(instance):
        value = mel.get_material_instance_texture_parameter_value(instance, name)
        if value is not None and value.get_path_name() == source_texture.get_path_name():
            mel.set_material_instance_texture_parameter_value(instance, name, texture)
            replaced.append(str(name))
    mel.update_material_instance(instance)
    eal.save_loaded_asset(instance)
    unreal.log("TWCAMO imported %s (camo parameter %s)" % (instance.get_path_name(), replaced))


def make_flakvierling(part, dest):
    folder = dest + "/" + part
    like = unreal.load_asset(CAMO + "Flak37_Gun/T_TWVet_Flak37_Gun_EisernesKreuz")
    raom = import_texture(W + part + "/out/RAOM.png", folder, "T_TWVet_%s_RAOM" % part, like, linear=True)
    texture = import_texture(W + part + "/out/EisernesKreuz.png", folder, "T_TWVet_%s_EisernesKreuz" % part, like)
    path = folder + "/MI_TWVet_%s_EisernesKreuz" % part
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    instance = tools.create_asset(path.rsplit("/", 1)[1], folder, unreal.MaterialInstanceConstant,
                                  unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(instance, unreal.load_asset(FULL_MASTER))
    mel.set_material_instance_texture_parameter_value(instance, "TankDiffuse", texture)
    mel.set_material_instance_texture_parameter_value(instance, "TankNormal", unreal.load_asset(FLAT_NORMAL))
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


def merge_into(swaps):
    for camo_path, per_mesh in WANTED.items():
        camo = unreal.load_asset(camo_path)
        meshes = {unreal.load_asset(mesh): unreal.load_asset(material) for mesh, material in per_mesh.items()}
        if camo is None or None in meshes or None in meshes.values():
            raise RuntimeError("missing asset for %s: %s" % (camo_path, per_mesh))
        existing = [s for s in swaps if s.get_editor_property("camo_material")
                    and s.get_editor_property("camo_material").get_path_name() == camo.get_path_name()]
        if existing:
            plain = existing[0].get_editor_property("plain_veterancy_material")
            merged = dict(existing[0].get_editor_property("marked_material_per_mesh"))
            merged.update(meshes)
            existing[0].set_editor_property("marked_material_per_mesh", merged)
            unreal.log("TWCAMO merged into %s (%d meshes, plain=%s)" % (
                camo.get_name(), len(merged), plain.get_path_name() if plain else None))
            continue
        swap = unreal.VeterancyCamoSwap()
        swap.set_editor_property("camo_material", camo)
        swap.set_editor_property("marked_material_per_mesh", meshes)
        swaps.append(swap)
        unreal.log("TWCAMO added %s" % camo.get_name())
    return swaps


def write_draft_da():
    if eal.does_asset_exist(DRAFT_DA):
        eal.delete_asset(DRAFT_DA)
    copy = eal.duplicate_asset(DA, DRAFT_DA)
    swaps = list(copy.get_editor_property("m_swaps"))
    before = len(swaps)
    copy.set_editor_property("m_swaps", merge_into(swaps))
    eal.save_loaded_asset(copy)
    unreal.log("TWCAMO draft DA %s: %d -> %d entries" % (DRAFT_DA, before, len(copy.get_editor_property("m_swaps"))))


try:
    dest = DEST
    for argument in sys.argv[1:]:
        if argument.startswith("--dest="):
            dest = argument.split("=", 1)[1]
    for step in (lambda: make_flak37_old(dest), lambda: make_flakvierling("Flakvierling_Mount", dest),
                 lambda: make_flakvierling("Flakvierling_Barrels", dest)):
        try:
            step()
        except Exception:
            unreal.log_error("TWCAMO import failed: %s" % traceback.format_exc())
    if "--draft" in sys.argv:
        write_draft_da()
except Exception:
    unreal.log_error("TWCAMO failed: %s" % traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
