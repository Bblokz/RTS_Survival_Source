"""Puts the barbed wire line in the HQ Barriers tab of the saved DA_TrainingLayout, next to the field trench.

The C++ defaults in UTrainingLayoutDataAsset already list the wire, but they only seed new assets: the saved layout
keeps the slots it was saved with, so the wire never showed in game. This adds the slot to every faction's HQ.
Idempotent: a Barriers tab that already has the wire is left alone. The wire takes the first empty slot after the
trench, or is appended when the tab has no empty slot left (a tab shows at most nine).
Run: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -unattended -NullRHI
"""
import unreal

LAYOUT_ASSET_PATH = "/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DA_TrainingLayout.DA_TrainingLayout"
SLOTS_PER_SUB_SECTION = 9
BARRIERS_NAME = "Barriers"


def log(message):
    unreal.log("BARBED_WIRE_LAYOUT " + message)


def describe(layout_slot):
    unit_type = layout_slot.get_editor_property("unit_type")
    if unit_type == unreal.AllUnitType.UN_TYPE_NONE:
        return "-"
    if unit_type == unreal.AllUnitType.UN_TYPE_BUILDING_EXPANSION:
        return str(layout_slot.get_editor_property("field_defense_type"))
    return str(unit_type)


def is_empty(layout_slot):
    return layout_slot.get_editor_property("unit_type") == unreal.AllUnitType.UN_TYPE_NONE


def is_field_defense(layout_slot, expansion_type):
    return (layout_slot.get_editor_property("unit_type") == unreal.AllUnitType.UN_TYPE_BUILDING_EXPANSION
            and layout_slot.get_editor_property("field_defense_type") == expansion_type)


def make_wire_slot(wire_type):
    layout_slot = unreal.TrainingLayoutSlot()
    layout_slot.set_editor_property("unit_type", unreal.AllUnitType.UN_TYPE_BUILDING_EXPANSION)
    layout_slot.set_editor_property("field_defense_type", wire_type)
    return layout_slot


def add_wire(slots, trench_type, wire_type):
    """Returns the new slot list, or None when the wire is already there."""
    if any(is_field_defense(layout_slot, wire_type) for layout_slot in slots):
        return None
    trench_index = next((i for i, s in enumerate(slots) if is_field_defense(s, trench_type)), -1)
    new_slots = list(slots)
    for index in range(trench_index + 1, len(new_slots)):
        if is_empty(new_slots[index]):
            new_slots[index] = make_wire_slot(wire_type)
            return new_slots
    if len(new_slots) >= SLOTS_PER_SUB_SECTION:
        raise RuntimeError("Barriers tab is full; no room for the barbed wire")
    new_slots.insert(trench_index + 1, make_wire_slot(wire_type))
    return new_slots


def main():
    wire_type = unreal.BuildingExpansionType.BTX_GER_BARBED_WIRE_LINE
    trench_type = unreal.BuildingExpansionType.BTX_GER_FIELD_TRENCH
    hq = unreal.NomadicSubtype.NOMADIC_GER_HQ
    layout_asset = unreal.load_asset(LAYOUT_ASSET_PATH)
    faction_layouts = layout_asset.get_editor_property("faction_layouts")
    changed = False
    for faction in list(faction_layouts.keys()):
        faction_layout = faction_layouts[faction]
        buildings = faction_layout.get_editor_property("buildings")
        if hq not in buildings:
            continue
        building = buildings[hq]
        sub_sections = list(building.get_editor_property("sub_sections"))
        barriers_index = next(
            (i for i, s in enumerate(sub_sections) if str(s.get_editor_property("display_name")) == BARRIERS_NAME), -1)
        if barriers_index < 0:
            log(f"{faction}: HQ has no Barriers tab, skipped")
            continue
        barriers = sub_sections[barriers_index]
        slots = list(barriers.get_editor_property("slots"))
        log(f"{faction}: Barriers before = {[describe(s) for s in slots]}")
        new_slots = add_wire(slots, trench_type, wire_type)
        if new_slots is None:
            log(f"{faction}: wire already in Barriers")
            continue
        barriers.set_editor_property("slots", new_slots)
        sub_sections[barriers_index] = barriers
        building.set_editor_property("sub_sections", sub_sections)
        buildings[hq] = building
        faction_layout.set_editor_property("buildings", buildings)
        faction_layouts[faction] = faction_layout
        changed = True
        log(f"{faction}: Barriers after = {[describe(s) for s in new_slots]}")
    if not changed:
        log("nothing to change")
        return
    layout_asset.modify()
    layout_asset.set_editor_property("faction_layouts", faction_layouts)
    if not unreal.EditorAssetLibrary.save_loaded_asset(layout_asset, only_if_is_dirty=False):
        raise RuntimeError("Could not save DA_TrainingLayout")
    log("saved DA_TrainingLayout")


main()
