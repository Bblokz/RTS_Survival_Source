"""Headless: a review-only copy of DA_VeterancyCamo with the German pit gun camos added, for in-game captures.

The shared DA_VeterancyCamo is only read. The copy (/Game/RTS_Survival/_Prototypes/PitGunVetCamo/
DA_VeterancyCamo_PitDrafts) is used by a capture run through
-ini:Game:[/Script/RTS_Survival.VeterancyFXSettings]:M_VeterancyCamoData=<copy>, so the pits wear the camo through the
real level-up swap. Marked materials only (no plain material): other meshes on these materials keep their look.
Arg: the Puppchen draft name (PlainDark or SwatchSplinter).
"""
import sys
import traceback

import unreal

DA = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/VeterancyCamo/DA_VeterancyCamo"
COPY = "/Game/RTS_Survival/_Prototypes/PitGunVetCamo/DA_VeterancyCamo_PitDrafts"
CAMO = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/VeterancyCamo/"
PITS = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/"
FLAK_MATERIALS = "/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/Flak88/Materials/"
FLAK_GUN = PITS + "Meshes/Flak88/SK_GerFlak88Pit_Gun"
SCHRECK_GUN = PITS + "Meshes/Panzerschreck/SK_GerPanzerschreckPit_Gun"
PUPP_GUN = PITS + "Meshes/Puppchen/SK_GerPuppchenPit_Gun"
RAIL_GUN = PITS + "RailPakBunker/Mesh/SK_Pak40Rail"
PAK40 = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak40_75MM/Material/M_Pak40"


def wanted(puppchen_draft):
    return {
        FLAK_MATERIALS + "M_Flak88_01": {FLAK_GUN: CAMO + "Flak88Pit_01/MI_TWVet_Flak88Pit_01_EisernesKreuz"},
        FLAK_MATERIALS + "M_Flak88_02": {FLAK_GUN: CAMO + "Flak88Pit_02/MI_TWVet_Flak88Pit_02_EisernesKreuz"},
        PITS + "Meshes/M_GerSmallPit_Gun": {
            SCHRECK_GUN: CAMO + "Panzerschreck/MI_TWVet_Panzerschreck_EisernesKreuz",
            PUPP_GUN: CAMO + "Puppchen/MI_TWVet_Puppchen_" + puppchen_draft},
        # The Rail Pak gun keeps the Pak 40's M_Pak40 triangles and UVs; its barrel (where the rings are) is gone.
        PAK40: {RAIL_GUN: CAMO + "Pak40/MI_TWVet_Pak40_EisernesKreuz"},
    }


def run(puppchen_draft):
    eal = unreal.EditorAssetLibrary
    if eal.does_asset_exist(COPY):
        eal.delete_asset(COPY)
    copy = eal.duplicate_asset(DA, COPY)
    swaps = list(copy.get_editor_property("m_swaps"))
    before = len(swaps)
    for camo_path, per_mesh in wanted(puppchen_draft).items():
        camo = unreal.load_asset(camo_path)
        meshes = {unreal.load_asset(mesh): unreal.load_asset(material) for mesh, material in per_mesh.items()}
        if camo is None or None in meshes or None in meshes.values():
            unreal.log_error("TWCAMO missing asset for %s: %s" % (camo_path, per_mesh))
            continue
        existing = [s for s in swaps if s.get_editor_property("camo_material")
                    and s.get_editor_property("camo_material").get_path_name() == camo.get_path_name()]
        if existing:
            merged = dict(existing[0].get_editor_property("marked_material_per_mesh"))
            merged.update(meshes)
            existing[0].set_editor_property("marked_material_per_mesh", merged)
            continue
        swap = unreal.VeterancyCamoSwap()
        swap.set_editor_property("camo_material", camo)
        swap.set_editor_property("marked_material_per_mesh", meshes)
        swaps.append(swap)
    copy.set_editor_property("m_swaps", swaps)
    eal.save_loaded_asset(copy)
    unreal.log("TWCAMO draft DA %s: %d -> %d entries" % (COPY, before, len(copy.get_editor_property("m_swaps"))))


def log_rail_slots():
    """Read-back of the Rail Pak slot fix from a fresh editor process."""
    mesh = unreal.load_asset(RAIL_GUN)
    slots = [(str(s.material_slot_name), s.material_interface.get_path_name() if s.material_interface else None)
             for s in mesh.get_editor_property("materials")]
    unreal.log("TWCAMO rail slots read back %s" % slots)


try:
    log_rail_slots()
    run(sys.argv[1] if len(sys.argv) > 1 else "SwatchSplinter")
except Exception:
    unreal.log_error("TWCAMO draft DA failed: %s" % traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
