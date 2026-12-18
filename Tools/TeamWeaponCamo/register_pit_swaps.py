"""Headless (run with "shared"): registers the German pit gun veterancy camos in the shared DA_VeterancyCamo.

Same entries as make_pit_draft_da.py (owner picked them 2026-12-16, Puppchen = SwatchSplinter): M_Flak88_01/02 and
M_GerSmallPit_Gun get new entries with marked materials only; SK_Pak40Rail joins the M_Pak40 entry. Existing entries
are only merged into, never dropped: the count before and after is logged. Then removes the unpicked Puppchen
PlainDark draft and the review-only DA copy.
"""
import traceback

import unreal

DA = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/VeterancyCamo/DA_VeterancyCamo"
DRAFT_DA = "/Game/RTS_Survival/_Prototypes/PitGunVetCamo/DA_VeterancyCamo_PitDrafts"
CAMO = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/VeterancyCamo/"
PITS = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/"
FLAK_MATERIALS = "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/Flak88/Materials/"
FLAK_GUN = PITS + "Meshes/Flak88/SK_GerFlak88Pit_Gun"
WANTED = {
    FLAK_MATERIALS + "M_Flak88_01": {FLAK_GUN: CAMO + "Flak88Pit_01/MI_TWVet_Flak88Pit_01_EisernesKreuz"},
    FLAK_MATERIALS + "M_Flak88_02": {FLAK_GUN: CAMO + "Flak88Pit_02/MI_TWVet_Flak88Pit_02_EisernesKreuz"},
    PITS + "Meshes/M_GerSmallPit_Gun": {
        PITS + "Meshes/Panzerschreck/SK_GerPanzerschreckPit_Gun": CAMO + "Panzerschreck/MI_TWVet_Panzerschreck_EisernesKreuz",
        PITS + "Meshes/Puppchen/SK_GerPuppchenPit_Gun": CAMO + "Puppchen/MI_TWVet_Puppchen_SwatchSplinter"},
    "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak40_75MM/Material/M_Pak40": {
        PITS + "RailPakBunker/Mesh/SK_Pak40Rail": CAMO + "Pak40/MI_TWVet_Pak40_EisernesKreuz"},
}
REMOVE = [CAMO + "Puppchen/MI_TWVet_Puppchen_PlainDark", CAMO + "Puppchen/T_TWVet_Puppchen_PlainDark", DRAFT_DA]
eal = unreal.EditorAssetLibrary


def register():
    data = unreal.load_asset(DA)
    swaps = list(data.get_editor_property("m_swaps"))
    before = len(swaps)
    for camo_path, per_mesh in WANTED.items():
        camo = unreal.load_asset(camo_path)
        meshes = {unreal.load_asset(mesh): unreal.load_asset(material) for mesh, material in per_mesh.items()}
        if camo is None or None in meshes or None in meshes.values():
            raise RuntimeError("missing asset for %s" % camo_path)
        existing = [s for s in swaps if s.get_editor_property("camo_material")
                    and s.get_editor_property("camo_material").get_path_name() == camo.get_path_name()]
        if existing:
            merged = dict(existing[0].get_editor_property("marked_material_per_mesh"))
            merged.update(meshes)
            existing[0].set_editor_property("marked_material_per_mesh", merged)
            unreal.log("TWCAMO merged into %s (%d meshes)" % (camo.get_name(), len(merged)))
            continue
        swap = unreal.VeterancyCamoSwap()
        swap.set_editor_property("camo_material", camo)
        swap.set_editor_property("marked_material_per_mesh", meshes)
        swaps.append(swap)
        unreal.log("TWCAMO added %s" % camo.get_name())
    data.set_editor_property("m_swaps", swaps)
    saved = eal.save_loaded_asset(data, only_if_is_dirty=False)
    unreal.log("TWCAMO shared DA %d -> %d entries, saved=%s" % (before, len(data.get_editor_property("m_swaps")),
                                                                 saved))


try:
    register()
    for path in REMOVE:
        if eal.does_asset_exist(path):
            unreal.log("TWCAMO removed %s: %s" % (path, eal.delete_asset(path)))
except Exception:
    unreal.log_error("TWCAMO register failed: %s" % traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
