"""Adds the Ambience volume row to the escape menu settings widget (BP_W_EscapeMenuSettings): a row built like the
"UI Volume" row, with the label M_TextAmbienceVolumeLabel and the slider M_SliderAmbienceVolume, which
UW_EscapeMenuSettings binds as optional widgets.

The four widgets are added one by one and their properties copied from the UI Volume row. Do NOT use UECP's
duplicate_widget on a panel: the copy shares the children of the original, and renaming them renames the originals.

Headless (the UECP plugin must stay enabled, so only Fab is disabled):
  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script=D:/UE5Projects/RTS_Survival/Source/Tools/Ambience/add_ambience_slider.py -unattended -nullrhi
      -DisablePlugins=Fab
Set AMBIENCE_SLIDER_SAVE=1 to save; without it the script only reports (nothing is written). It saves only when the
Widget Blueprint compiles without errors.
"""
import json
import os

import unreal

BLUEPRINT = "/Game/RTS_Survival/Blueprints/GameUI/EscapeMenu/BP_W_EscapeMenuSettings"
LABEL_TEXT = "<Text_Armor>Ambience Volume</>"
# (new widget, type, parent, widget of the UI Volume row it copies)
WIDGETS = [
    ("AmbienceVolume", "HorizontalBox", "M_VerticalBoxAudioSection", "UIVolume"),
    ("M_TextAmbienceVolumeLabel", "RichTextBlock", "AmbienceVolume", "M_TextUiVolumeLabel"),
    ("AmbienceVolumeSliderBox", "SizeBox", "AmbienceVolume", "SizeBox_4"),
    ("M_SliderAmbienceVolume", "Slider", "AmbienceVolumeSliderBox", "M_SliderUiVolume"),
]
# Not copied: the slot object is per widget, the text is set on its own.
SKIPPED_PROPERTIES = {"Slot", "Text", "Navigation", "ToolTipWidget"}
PYTHON_PROPERTY_NAMES = {"WidgetStyle": "widget_style"}
SAVE = os.environ.get("AMBIENCE_SLIDER_SAVE") == "1"
bridge = unreal.UECPScriptBridge


def log(message):
    unreal.log("RTS_AMBIENCE_SLIDER " + str(message)[:3000])


def call(action, **arguments):
    result = json.loads(bridge.dispatch("widget", action, json.dumps(arguments)))
    if not result.get("ok"):
        log("FAILED %s(%s) -> %s" % (action, arguments, result))
    elif action != "get_widget_properties":
        log("%s %s -> %s" % (action, arguments.get("widget_name"), str(result)[:400]))
    return result


def copy_slot(new_name, source_name):
    """Slots are set through their own setters: set_widget_slot does not take the exported padding text."""
    source_slot, new_slot = tree_widget(source_name).slot, tree_widget(new_name).slot
    if source_slot is None or new_slot is None or source_slot.get_class() != new_slot.get_class():
        log("slot of %s: %s, of %s: %s" % (source_name, source_slot, new_name, new_slot))
        return
    new_slot.set_padding(source_slot.get_editor_property("padding"))
    new_slot.set_horizontal_alignment(source_slot.get_editor_property("horizontal_alignment"))
    new_slot.set_vertical_alignment(source_slot.get_editor_property("vertical_alignment"))
    if hasattr(new_slot, "set_size"):
        new_slot.set_size(source_slot.get_editor_property("size"))


def tree_widget(name):
    return unreal.find_object(None, "%s.BP_W_EscapeMenuSettings:WidgetTree.%s" % (BLUEPRINT, name))


def read(name):
    return call("get_widget_properties", widget_path=BLUEPRINT, widget_name=name)


def differing(source_values, new_values):
    return {key: value for key, value in source_values.items()
            if key not in SKIPPED_PROPERTIES and new_values.get(key) != value}


def copy_properties(new_name, source_name):
    source, new = read(source_name), read(new_name)
    for key, value in differing(source.get("properties", {}), new.get("properties", {})).items():
        call("edit_widget_property", widget_path=BLUEPRINT, widget_name=new_name, property_name=key, value=value)
    copy_slot(new_name, source_name)
    new = read(new_name)
    for key in differing(source.get("properties", {}), new.get("properties", {})):
        # Big structs (the slider style with its material brushes) do not survive the text round trip; copy the value.
        python_name = PYTHON_PROPERTY_NAMES.get(key)
        if python_name:
            tree_widget(new_name).set_editor_property(python_name,
                                                      tree_widget(source_name).get_editor_property(python_name))
    new = read(new_name)
    left = differing(source.get("properties", {}), new.get("properties", {}))
    for key, value in left.items():
        other = new.get("properties", {}).get(key, "")
        first = next((i for i in range(min(len(value), len(other))) if value[i] != other[i]), min(len(value), len(other)))
        log("  %s differs at %d: source ...%s | new ...%s" % (key, first, value[max(0, first - 60):first + 120],
                                                             other[max(0, first - 60):first + 120]))
    left_slot = differing(source.get("slot", {}), new.get("slot", {}))
    log("%s copied from %s; still different: properties %s, slot %s" % (
        new_name, source_name, {key: (value[:80], new.get("properties", {}).get(key, "")[:80])
                                for key, value in left.items()}, left_slot))
    return not left and not left_slot


def build_row():
    matches = True
    for new_name, widget_type, parent_name, source_name in WIDGETS:
        added = call("add_widget_to_user_widget", widget_path=BLUEPRINT, widget_type=widget_type,
                     widget_name=new_name, parent_name=parent_name)
        added_name = added.get("widget_name", new_name)
        if added_name != new_name:
            # A name that matches a C++ BindWidget property counts as taken when adding ("_0" is appended); renaming
            # to it is allowed, as in the designer.
            call("rename_widget", widget_path=BLUEPRINT, widget_name=added_name, new_name=new_name)
        widget = tree_widget(new_name)
        if widget is None:
            log("could not add %s; hierarchy: %s" % (new_name, bridge.dispatch(
                "widget", "get_widget_tree", json.dumps({"widget_path": BLUEPRINT, "widget_name": "AmbienceVolume"}))))
            return False
        parent = widget.get_parent()
        log("added %s (%s) under %s" % (new_name, widget.get_class().get_name(),
                                        parent.get_name() if parent else None))
        matches = copy_properties(new_name, source_name) and matches
    call("edit_widget_property", widget_path=BLUEPRINT, widget_name="M_TextAmbienceVolumeLabel",
         property_name="Text", value=LABEL_TEXT)
    for name in ("M_TextAmbienceVolumeLabel", "M_SliderAmbienceVolume"):
        # C++ binds both by name (BindWidgetOptional), which needs them exposed as variables.
        call("set_widget_is_variable", widget_path=BLUEPRINT, widget_name=name, is_variable=True)
    log("label text now: %s" % read("M_TextAmbienceVolumeLabel").get("properties", {}).get("Text"))
    # The originals must be untouched.
    for name in ("UIVolume", "M_TextUiVolumeLabel", "SizeBox_4", "M_SliderUiVolume"):
        widget = tree_widget(name)
        log("original %s: %s, parent %s" % (name, "present" if widget else "MISSING",
                                            widget.get_parent().get_name() if widget else None))
        matches = matches and widget is not None
    return matches


blueprint = unreal.load_asset(BLUEPRINT)
if tree_widget("M_SliderAmbienceVolume") is not None:
    log("already has M_SliderAmbienceVolume; nothing to do")
else:
    row_matches = build_row()
    compiled = json.loads(bridge.dispatch("asset_management", "compile_blueprint",
                                          json.dumps({"blueprint_path": BLUEPRINT})))
    log("compile: ok=%s errors=%s warnings=%s" % (compiled.get("ok"), compiled.get("errors"),
                                                  compiled.get("warnings")))
    if compiled.get("ok") and row_matches and SAVE:
        log("saved=%s" % unreal.EditorAssetLibrary.save_loaded_asset(blueprint, False))
    else:
        log("not saved (compiled=%s row_matches=%s save=%s)" % (compiled.get("ok"), row_matches, SAVE))
log("done")
