"""Adds the SKIRMISH button to the start menu (StartGameUI): a button built like SURVIVAL, under it in the same
vertical box, whose On Clicked calls USkirmishLauncher::OpenSkirmishSetup (opens the skirmish lobby).

The widgets are added one by one and their properties copied from the SURVIVAL button. Do NOT use UECP's
duplicate_widget on a panel: the copy shares the children of the original.

Headless (the UECP plugin must stay enabled, so only Fab is disabled), with an editor binary that has the
SkirmishLauncher class:
  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script=D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishLobby/add_skirmish_button.py -unattended -nullrhi
      -DisablePlugins=Fab
Set SKIRMISH_BUTTON_SAVE=1 to save; without it the script only reports. It saves only when every step worked and the
Widget Blueprint compiles without errors.
"""
import json
import os

import unreal

BLUEPRINT = "/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGameUI"
GRAPH = "EventGraph"
LABEL_TEXT = "<Text_Title>Skirmish</>"
# (new widget, type, parent, widget of the SURVIVAL button it copies)
WIDGETS = [
    ("ButtonSkirmish", "Button", "VerticalBox_35", "ButtonSurvival"),
    ("SkirmishModeText", "RichTextBlock", "ButtonSkirmish", "SurvivalModeText"),
]
ORIGINALS = ("ButtonNewGame", "ButtonLoadGame", "ButtonLoadMission1", "LoadBerlin", "ButtonQuit", "ButtonSurvival",
             "SurvivalModeText")
# The box keeps its buttons the same height with one more in it.
BOX_TOP, BOX_HEIGHT = -350.0, 820.0
SKIPPED_PROPERTIES = {"Slot", "Text", "Navigation", "ToolTipWidget"}
PYTHON_PROPERTY_NAMES = {"WidgetStyle": "widget_style"}
SAVE = os.environ.get("SKIRMISH_BUTTON_SAVE") == "1"
bridge = unreal.UECPScriptBridge
failures = []


def log(message):
    unreal.log_warning("RTS_SKIRMISH_BUTTON " + str(message)[:3000])


def call(category, action, **arguments):
    raw = bridge.dispatch(category, action, json.dumps(arguments))
    try:
        result = json.loads(raw, strict=False)
    except ValueError:
        result = {"ok": False, "raw": raw}
    if result.get("ok") is False or "error" in result:
        failures.append(action)
        log("FAILED %s(%s) -> %s" % (action, arguments, result))
    elif action not in ("get_widget_properties", "get_blueprint_graph"):
        log("%s %s -> %s" % (action, arguments.get("widget_name", arguments.get("id", "")), str(result)[:400]))
    return result


def tree_widget(name):
    return unreal.find_object(None, "%s.StartGameUI:WidgetTree.%s" % (BLUEPRINT, name))


def read(name):
    return call("widget", "get_widget_properties", widget_path=BLUEPRINT, widget_name=name)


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
    source = read(source_name)
    new = read(new_name)
    for key, value in differing(source.get("properties", {}), new.get("properties", {})).items():
        call("widget", "edit_widget_property", widget_path=BLUEPRINT, widget_name=new_name, property_name=key,
             value=value)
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
        new_name, source_name, {key: value[:80] for key, value in left.items()}, left_slot))
    return not left and not left_slot


def build_button():
    matches = True
    for new_name, widget_type, parent_name, source_name in WIDGETS:
        added = call("widget", "add_widget_to_user_widget", widget_path=BLUEPRINT, widget_type=widget_type,
                     widget_name=new_name, parent_name=parent_name)
        added_name = added.get("widget_name", new_name)
        if added_name != new_name:
            call("widget", "rename_widget", widget_path=BLUEPRINT, widget_name=added_name, new_name=new_name)
        widget = tree_widget(new_name)
        if widget is None:
            log("could not add %s" % new_name)
            return False
        parent = widget.get_parent()
        log("added %s (%s) under %s" % (new_name, widget.get_class().get_name(), parent.get_name() if parent else None))
        matches = copy_properties(new_name, source_name) and matches
    call("widget", "edit_widget_property", widget_path=BLUEPRINT, widget_name="SkirmishModeText",
         property_name="Text", value=LABEL_TEXT)
    log("label text now: %s" % read("SkirmishModeText").get("properties", {}).get("Text"))
    call("widget", "set_widget_is_variable", widget_path=BLUEPRINT, widget_name="ButtonSkirmish", is_variable=True)
    box_slot = tree_widget("VerticalBox_35").slot
    offsets = box_slot.get_offsets()
    log("box offsets before: %s" % offsets)
    offsets.top = BOX_TOP
    offsets.bottom = BOX_HEIGHT
    box_slot.set_offsets(offsets)
    log("box offsets after: %s" % box_slot.get_offsets())
    return matches


def compile_natively():
    """The engine's compile. UECP's compile_blueprint is not used: it "auto-merges" nodes it thinks are duplicates and
    merged this menu's separate SetPreGameLaunchRequest calls into one (double exec links, compile errors)."""
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    # Errors are read with UECP's validate_blueprint; the graph check after it proves it changed nothing.
    return call("asset_management", "validate_blueprint", blueprint_path=BLUEPRINT)


def wire_click():
    # The bound event needs the button variable on the generated class first.
    log("compile before wiring: %s" % compile_natively())
    call("blueprint", "place_node", blueprint_path=BLUEPRINT, graph_name=GRAPH, handle="ev.ButtonSkirmish.OnClicked",
         id="sk1", x=400, y=3900)
    call("blueprint", "place_node", blueprint_path=BLUEPRINT, graph_name=GRAPH,
         handle="fn.SkirmishLauncher.OpenSkirmishSetup", id="sk2", x=832, y=3926)
    call("blueprint", "connect_pins", blueprint_path=BLUEPRINT, graph_name=GRAPH, from_node="sk1", from_pin="then",
         to_node="sk2", to_pin="execute")
    graph = call("blueprint", "get_blueprint_graph", blueprint_path=BLUEPRINT, graph_name=GRAPH, detail="full")
    for node in graph.get("nodes", []):
        if "Skirmish" in json.dumps(node):
            log("node %s" % json.dumps(node)[:600])


def graph_links():
    """Node id -> sorted links of every pin, to prove the existing graph is unchanged apart from the two new nodes."""
    graph = call("blueprint", "get_blueprint_graph", blueprint_path=BLUEPRINT, graph_name=GRAPH, detail="full")
    # Ids are not unique (two SetPreGameLaunchRequest nodes share one), so the position is part of the key.
    return {"%s@%s,%s" % (node["id"], node.get("position", {}).get("x"), node.get("position", {}).get("y")): sorted("%s>%s.%s" % (pin["name"], link["node_id"], link["pin"])
                               for pin in node.get("pins", []) for link in pin.get("connected_to", []))
            for node in graph.get("nodes", [])}


blueprint = unreal.load_asset(BLUEPRINT)
links_before = graph_links()
if tree_widget("ButtonSkirmish") is not None:
    log("already has ButtonSkirmish; nothing to do")
else:
    button_matches = build_button()
    if button_matches:
        wire_click()
    for name in ORIGINALS:
        widget = tree_widget(name)
        log("original %s: %s, parent %s" % (name, "present" if widget else "MISSING",
                                            widget.get_parent().get_name() if widget else None))
        button_matches = button_matches and widget is not None
    status = compile_natively()
    links_after = graph_links()
    changed = [node for node, links in links_before.items() if links_after.get(node) != links]
    added = sorted(set(links_after) - set(links_before))
    log("graph: %d nodes before, %d after, added %s, existing nodes changed %s" % (
        len(links_before), len(links_after), added, changed))
    button_matches = button_matches and not changed and [key.split("@")[0] for key in added] == ["sk1", "sk2"]
    errors = status.get("error_count", status.get("errors"))
    compiled = status.get("ok") is not False and errors in (0, None, [])
    log("compile + validate: %s" % str(status)[:800])
    if compiled and button_matches and not failures and SAVE:
        log("saved=%s" % unreal.EditorAssetLibrary.save_loaded_asset(blueprint, False))
    else:
        log("not saved (compiled=%s matches=%s failures=%s save=%s)" % (compiled, button_matches, failures, SAVE))
log("done")
