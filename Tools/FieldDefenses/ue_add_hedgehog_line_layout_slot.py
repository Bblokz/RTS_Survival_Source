"""Puts the hedgehog row in the HQ Barriers tab of the saved DA_TrainingLayout, right after the barbed wire.

The C++ defaults in UTrainingLayoutDataAsset list it too, but they only seed new assets: the saved layout keeps the
slots it was saved with. This inserts the slot directly after the wire in every faction's HQ; an empty slot later in
the tab is dropped to make room, so the tab keeps at most nine slots. Idempotent: a Barriers tab that already has the
hedgehogs is left alone. A tab without the wire gets the hedgehogs after the trench (or first).
Run: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -unattended -NullRHI
"""
import unreal

LAYOUT_ASSET_PATH = "/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DA_TrainingLayout.DA_TrainingLayout"
SLOTS_PER_SUB_SECTION = 9
BARRIERS_NAME = "Barriers"


def log(message):
    unreal.log("HEDGEHOG_LINE_LAYOUT " + message)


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


def make_slot(expansion_type):
    layout_slot = unreal.TrainingLayoutSlot()
    layout_slot.set_editor_property("unit_type", unreal.AllUnitType.UN_TYPE_BUILDING_EXPANSION)
    layout_slot.set_editor_property("field_defense_type", expansion_type)
    return layout_slot


def add_hedgehogs(slots, after_types, hedgehog_type):
    """Returns the new slot list, or None when the hedgehogs are already there."""
    if any(is_field_defense(layout_slot, hedgehog_type) for layout_slot in slots):
        return None
    anchor_index = -1
    for after_type in after_types:
        anchor_index = next((i for i, s in enumerate(slots) if is_field_defense(s, after_type)), -1)
        if anchor_index >= 0:
            break
    new_slots = list(slots)
    new_slots.insert(anchor_index + 1, make_slot(hedgehog_type))
    if len(new_slots) > SLOTS_PER_SUB_SECTION:
        # Drop the first empty slot after the new one; the tab shows at most nine.
        empty_index = next((i for i in range(anchor_index + 2, len(new_slots)) if is_empty(new_slots[i])), -1)
        if empty_index < 0:
            raise RuntimeError("Barriers tab is full; no room for the hedgehogs")
        del new_slots[empty_index]
    return new_slots


def main():
    hedgehog_type = unreal.BuildingExpansionType.BTX_GER_HEDGEHOG_LINE
    after_types = [unreal.BuildingExpansionType.BTX_GER_BARBED_WIRE_LINE,
                   unreal.BuildingExpansionType.BTX_GER_FIELD_TRENCH]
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
        new_slots = add_hedgehogs(slots, after_types, hedgehog_type)
        if new_slots is None:
            log(f"{faction}: hedgehogs already in Barriers")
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
