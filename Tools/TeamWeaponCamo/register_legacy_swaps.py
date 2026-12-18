"""Headless (run with "shared"): registers the older German defense gun veterancy camos in the shared DA_VeterancyCamo.

Same entries as import_legacy_parts.py --draft (owner asked 2026-12-17 for the Flakvierling, the old 37 mm Flak, the old
Flak 88 and the old Pak 38): SK_Flak37mm, SK_Pak38 and S_FLak88 join the existing MI_Flak38, M_Pak38 and
M_Flak88_01/02 entries as marked meshes; Building_03_HP_Glass_M and M_Metall_Barrel_Grey get new entries with a marked
material for SK_Flak4_20mm only (no plain material, so buildings and props on those kit materials are untouched).
Existing entries are only merged into, never dropped: the count before and after is logged. Then removes the
review-only DA copy.
"""
import traceback

import unreal

CAMO = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/VeterancyCamo/"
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

eal = unreal.EditorAssetLibrary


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



try:
    data = unreal.load_asset(DA)
    swaps = list(data.get_editor_property("m_swaps"))
    before = len(swaps)
    data.set_editor_property("m_swaps", merge_into(swaps))
    saved = eal.save_loaded_asset(data, only_if_is_dirty=False)
    unreal.log("TWCAMO shared DA %d -> %d entries, saved=%s" % (before, len(data.get_editor_property("m_swaps")), saved))
    if saved and eal.does_asset_exist(DRAFT_DA):
        unreal.log("TWCAMO removed %s: %s" % (DRAFT_DA, eal.delete_asset(DRAFT_DA)))
except Exception:
    unreal.log_error("TWCAMO register failed: %s" % traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
