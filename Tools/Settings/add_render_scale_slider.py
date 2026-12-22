"""Adds the Render Resolution row to the escape menu settings widget (BP_W_EscapeMenuSettings): a row built like the
"Frame Rate Limit" row, with the label M_TextRenderScaleLabel and the slider M_SliderRenderScale, which
UW_EscapeMenuSettings binds as optional widgets. Placed right after the frame rate row.

Widgets are added one by one and their properties copied (never duplicate_widget a panel: the copy shares the
original's children). Based on Source/Tools/Ambience/add_ambience_slider.py.

Headless (UECP plugin must stay enabled):
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script=D:/UE5Projects/RTS_Survival/Source/Tools/Settings/add_render_scale_slider.py -unattended -nullrhi
      -DisablePlugins=Fab
Set RENDER_SCALE_SLIDER_SAVE=1 to save; it saves only when the Widget Blueprint compiles without errors.
"""
import json
import os

import unreal

BLUEPRINT = "/Game/RTS_Survival/Blueprints/GameUI/EscapeMenu/BP_W_EscapeMenuSettings"
SOURCE_LABEL = "M_TextFrameRateLimitLabel"
SOURCE_SLIDER = "M_SliderFrameRateLimit"
NEW_ROW = "RenderScale"
NEW_LABEL = "M_TextRenderScaleLabel"
NEW_SLIDER = "M_SliderRenderScale"
LABEL_TEXT = "<Text_Armor>Render Resolution 100%</>"
SKIPPED_PROPERTIES = {"Slot", "Text", "Navigation", "ToolTipWidget"}
PYTHON_PROPERTY_NAMES = {"WidgetStyle": "widget_style"}
SAVE = os.environ.get("RENDER_SCALE_SLIDER_SAVE") == "1"
bridge = unreal.UECPScriptBridge


def log(message):
    # Warning level: the commandlet filters plain log lines out of its output.
    unreal.log_warning("RTS_RENDER_SCALE_SLIDER " + str(message)[:3000])


def call(action, **arguments):
    result = json.loads(bridge.dispatch("widget", action, json.dumps(arguments)))
    if not result.get("ok"):
        log("FAILED %s(%s) -> %s" % (action, arguments, result))
    elif action != "get_widget_properties":
        log("%s %s -> %s" % (action, arguments.get("widget_name"), str(result)[:400]))
    return result


def tree_widget(name):
    return unreal.find_object(None, "%s.BP_W_EscapeMenuSettings:WidgetTree.%s" % (BLUEPRINT, name))


def read(name):
    return call("get_widget_properties", widget_path=BLUEPRINT, widget_name=name)


def differing(source_values, new_values):
    return {key: value for key, value in source_values.items()
            if key not in SKIPPED_PROPERTIES and new_values.get(key) != value}


def copy_slot(new_name, source_name):
    source_slot, new_slot = tree_widget(source_name).slot, tree_widget(new_name).slot
    if source_slot is None or new_slot is None or source_slot.get_class() != new_slot.get_class():
        log("slot of %s: %s, of %s: %s" % (source_name, source_slot, new_name, new_slot))
        return
    new_slot.set_padding(source_slot.get_editor_property("padding"))
    new_slot.set_horizontal_alignment(source_slot.get_editor_property("horizontal_alignment"))
    new_slot.set_vertical_alignment(source_slot.get_editor_property("vertical_alignment"))
    if hasattr(new_slot, "set_size"):
        new_slot.set_size(source_slot.get_editor_property("size"))


def copy_properties(new_name, source_name):
    source, new = read(source_name), read(new_name)
    for key, value in differing(source.get("properties", {}), new.get("properties", {})).items():
        call("edit_widget_property", widget_path=BLUEPRINT, widget_name=new_name, property_name=key, value=value)
    copy_slot(new_name, source_name)
    new = read(new_name)
    for key in differing(source.get("properties", {}), new.get("properties", {})):
        python_name = PYTHON_PROPERTY_NAMES.get(key)
        if python_name:
            tree_widget(new_name).set_editor_property(python_name,
                                                      tree_widget(source_name).get_editor_property(python_name))
    new = read(new_name)
    left = differing(source.get("properties", {}), new.get("properties", {}))
    left_slot = differing(source.get("slot", {}), new.get("slot", {}))
    log("%s copied from %s; still different: properties %s, slot %s" % (
        new_name, source_name, {key: (value[:80], new.get("properties", {}).get(key, "")[:80])
                                for key, value in left.items()}, left_slot))
    return not left and not left_slot


def ancestors(widget_name):
    result = []
    widget = tree_widget(widget_name)
    while widget is not None:
        result.append(widget)
        widget = widget.get_parent()
    return result


def chain_to_row(widget_name, other_name):
    """Widgets from widget_name up to (not including) the first panel that also holds other_name, and that panel."""
    other_names = [w.get_name() for w in ancestors(other_name)]
    chain = []
    for widget in ancestors(widget_name):
        if widget.get_name() in other_names:
            return chain, widget
        chain.append(widget)
    return chain, None


def describe_source_row():
    slider_chain, row = chain_to_row(SOURCE_SLIDER, SOURCE_LABEL)
    label_chain, _ = chain_to_row(SOURCE_LABEL, SOURCE_SLIDER)
    section = row.get_parent() if row else None
    log("row=%s (%s) section=%s (%s)" % (row.get_name() if row else None, row.get_class().get_name() if row else None,
                                          section.get_name() if section else None,
                                          section.get_class().get_name() if section else None))
    log("slider chain (inner->outer): %s" % [(w.get_name(), w.get_class().get_name()) for w in slider_chain])
    log("label chain (inner->outer): %s" % [(w.get_name(), w.get_class().get_name()) for w in label_chain])
    if row:
        log("row children: %s" % [(row.get_child_at(i).get_name(), row.get_child_at(i).get_class().get_name())
                                  for i in range(row.get_children_count())])
    if section:
        log("section children: %s" % [section.get_child_at(i).get_name() for i in range(section.get_children_count())])
    return row, section, list(reversed(slider_chain)), list(reversed(label_chain))


def add(new_name, widget_type, parent_name):
    added = call("add_widget_to_user_widget", widget_path=BLUEPRINT, widget_type=widget_type,
                 widget_name=new_name, parent_name=parent_name)
    added_name = added.get("widget_name", new_name)
    if added_name != new_name:
        call("rename_widget", widget_path=BLUEPRINT, widget_name=added_name, new_name=new_name)
    return tree_widget(new_name)


def build_row(row, section, slider_chain, label_chain):
    # Row panel, then the label chain and slider chain in the order the source row holds them.
    matches = True
    if add(NEW_ROW, row.get_class().get_name(), section.get_name()) is None:
        log("could not add the row")
        return False
    matches = copy_properties(NEW_ROW, row.get_name()) and matches
    outer_order = sorted([label_chain, slider_chain], key=lambda chain: row.get_child_index(chain[0]))
    for chain in outer_order:
        parent_name = NEW_ROW
        for source in chain:
            if source.get_name() == SOURCE_LABEL:
                new_name = NEW_LABEL
            elif source.get_name() == SOURCE_SLIDER:
                new_name = NEW_SLIDER
            else:
                new_name = "RenderScale" + source.get_class().get_name()
            if add(new_name, source.get_class().get_name(), parent_name) is None:
                log("could not add %s" % new_name)
                return False
            matches = copy_properties(new_name, source.get_name()) and matches
            parent_name = new_name
    call("edit_widget_property", widget_path=BLUEPRINT, widget_name=NEW_LABEL, property_name="Text", value=LABEL_TEXT)
    for name in (NEW_LABEL, NEW_SLIDER):
        call("set_widget_is_variable", widget_path=BLUEPRINT, widget_name=name, is_variable=True)
    # Move the new row right after the frame rate row.
    new_row = tree_widget(NEW_ROW)
    target_index = section.get_child_index(row) + 1
    if section.get_child_index(new_row) != target_index:
        # No insert in the python API or the bridge: move the rows below the target to the end, in order, and give
        # each its old slot values back.
        to_move = [section.get_child_at(i) for i in range(target_index, section.get_children_count())
                   if section.get_child_at(i) != new_row]
        for widget in to_move:
            old_slot = widget.slot
            values = (old_slot.get_editor_property("padding"), old_slot.get_editor_property("horizontal_alignment"),
                      old_slot.get_editor_property("vertical_alignment"), old_slot.get_editor_property("size"))
            section.remove_child(widget)
            new_slot = section.add_child_to_vertical_box(widget)
            new_slot.set_padding(values[0])
            new_slot.set_horizontal_alignment(values[1])
            new_slot.set_vertical_alignment(values[2])
            new_slot.set_size(values[3])
        blueprint.modify()
    log("section children now: %s" % [section.get_child_at(i).get_name() for i in range(section.get_children_count())])
    for source in [row] + slider_chain + label_chain:
        log("original %s parent %s" % (source.get_name(), source.get_parent().get_name() if source.get_parent() else None))
    return matches


blueprint = unreal.load_asset(BLUEPRINT)
if tree_widget(NEW_SLIDER) is not None:
    log("already has %s; nothing to do" % NEW_SLIDER)
else:
    row, section, slider_chain, label_chain = describe_source_row()
    valid = row is not None and section is not None and slider_chain and label_chain
    row_matches = build_row(row, section, slider_chain, label_chain) if valid else False
    compiled = json.loads(bridge.dispatch("asset_management", "compile_blueprint",
                                          json.dumps({"blueprint_path": BLUEPRINT})))
    log("compile: ok=%s errors=%s warnings=%s" % (compiled.get("ok"), compiled.get("errors"), compiled.get("warnings")))
    if compiled.get("ok") and row_matches and SAVE:
        log("saved=%s" % unreal.EditorAssetLibrary.save_loaded_asset(blueprint, False))
    else:
        log("not saved (compiled=%s row_matches=%s save=%s)" % (compiled.get("ok"), row_matches, SAVE))
log("done")
