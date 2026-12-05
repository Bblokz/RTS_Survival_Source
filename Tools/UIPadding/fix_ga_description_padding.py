"""Clear the Frontstahl frame rim and corner screws in the global ability tooltip.

Frame MI9_Theme01_T_Panel08_Dark (ArtScale 2) draws ~10 units of drop-shadow inset, then a ~19-unit rim with
corner screws reaching ~24 units: rim ends ~28 units in, screws ~34. The old 14-unit content padding put the icon,
red status lines, description and cost box on the rim. 30 was still tight in the designer; 38/36 leaves ~10.

Run headless:
UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script=<this file> -nullrhi -DisablePlugins=Fab
"""
import unreal

WIDGET_BP = "/Game/RTS_Survival/Blueprints/GameUI/GlobalAbilities/W_BP_GlobalAbiiltyDescription"
PANEL_BP = "/Game/RTS_Survival/Blueprints/GameUI/GlobalAbilities/W_BP_GlobalAbilityPanel"

FRAME_PADDING = unreal.Margin(38.0, 36.0, 38.0, 32.0)
DESCRIPTION_TO_COST_GAP = 16.0


def log(msg):
    unreal.log_warning("[GAPAD] " + str(msg))


def widget(bp_path, name):
    short = bp_path.rsplit("/", 1)[1]
    return unreal.find_object(None, "{}.{}:WidgetTree.{}".format(bp_path, short, name))


def margin_str(m):
    return "({:.0f},{:.0f},{:.0f},{:.0f})".format(m.left, m.top, m.right, m.bottom)


def describe_panel_slot():
    unreal.load_asset(PANEL_BP)
    desc = widget(PANEL_BP, "Description")
    if not desc:
        log("panel: Description widget not found")
        return
    slot = desc.get_editor_property("slot")
    log("panel Description slot: {} {}".format(slot.get_class().get_name(), slot))
    for prop in ["layout_data", "auto_size", "padding"]:
        try:
            log("  {} = {}".format(prop, slot.get_editor_property(prop)))
        except Exception:
            pass


def main():
    bp = unreal.load_asset(WIDGET_BP)
    frame = widget(WIDGET_BP, "Border_56")
    description = widget(WIDGET_BP, "Description")
    if not frame or not description:
        log("ABORT: widgets missing")
        return

    log("before frame padding " + margin_str(frame.get_editor_property("padding")))
    frame.set_editor_property("padding", FRAME_PADDING)

    desc_slot = description.get_editor_property("slot")
    old = desc_slot.get_editor_property("padding")
    log("before description slot padding " + margin_str(old))
    desc_slot.set_editor_property("padding", unreal.Margin(old.left, old.top, DESCRIPTION_TO_COST_GAP, old.bottom))

    unreal.BlueprintEditorLibrary.compile_blueprint(bp)

    # Re-read after compile: the template objects must still be there with the new values.
    frame = widget(WIDGET_BP, "Border_56")
    description = widget(WIDGET_BP, "Description")
    for name in ["Title", "Cooldown", "CostDisplay", "AbilityIcon"]:
        if not widget(WIDGET_BP, name):
            log("ABORT: {} missing after compile".format(name))
            return
    log("after frame padding " + margin_str(frame.get_editor_property("padding")))
    log("after description slot padding " + margin_str(description.get_editor_property("slot").get_editor_property("padding")))

    saved = unreal.EditorAssetLibrary.save_asset(WIDGET_BP, only_if_is_dirty=False)
    log("saved = {}".format(saved))

    # No Slate layout pass here: analyze_widget_layout asserts on FSlateApplication in a -nullrhi commandlet.
    describe_panel_slot()


main()
