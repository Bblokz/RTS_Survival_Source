"""Adds the COOP button to the start menu (StartGameUI): built like SKIRMISH, in the same vertical box, its On Clicked
calls URTSCoopLauncher::OpenCoop with the owning player (opens the LAN lobby browser). Same method and rules as
Tools/SkirmishLobby/add_skirmish_button.py: widgets one by one, never duplicate_widget.

  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script=D:/UE5Projects/RTS_Survival/Source/Tools/Multiplayer/coop/lobby/add_coop_button.py -unattended -nullrhi
      -DisablePlugins=Fab
Set COOP_BUTTON_SAVE=1 to save; without it the script only reports.
"""
import json
import os

import unreal

BLUEPRINT = "/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGameUI"
GRAPH = "EventGraph"
LABEL_TEXT = "<Text_Title>Coop</>"
# (new widget, type, parent, widget of the SURVIVAL button it copies)
WIDGETS = [
    ("ButtonCoop", "Button", "VerticalBox_35", "ButtonSkirmish"),
    ("CoopModeText", "RichTextBlock", "ButtonCoop", "SkirmishModeText"),
]
ORIGINALS = ("ButtonNewGame", "ButtonLoadGame", "ButtonLoadMission1", "LoadBerlin", "ButtonQuit", "ButtonSurvival",
             "SurvivalModeText", "ButtonSkirmish", "SkirmishModeText")
# The box keeps its buttons the same height with one more in it.
BOX_TOP, BOX_HEIGHT = -440.0, 937.0
SKIPPED_PROPERTIES = {"Slot", "Text", "Navigation", "ToolTipWidget"}
PYTHON_PROPERTY_NAMES = {"WidgetStyle": "widget_style"}
SAVE = os.environ.get("COOP_BUTTON_SAVE") == "1"
bridge = unreal.UECPScriptBridge
failures = []


def log(message):
    unreal.log_warning("RTS_COOP_BUTTON " + str(message)[:3000])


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
    call("widget", "edit_widget_property", widget_path=BLUEPRINT, widget_name="CoopModeText",
         property_name="Text", value=LABEL_TEXT)
    log("label text now: %s" % read("CoopModeText").get("properties", {}).get("Text"))
    call("widget", "set_widget_is_variable", widget_path=BLUEPRINT, widget_name="ButtonCoop", is_variable=True)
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
    call("blueprint", "place_node", blueprint_path=BLUEPRINT, graph_name=GRAPH, handle="ev.ButtonCoop.OnClicked",
         id="co1", x=400, y=4180)
    call("blueprint", "place_node", blueprint_path=BLUEPRINT, graph_name=GRAPH,
         handle="fn.RTSCoopLauncher.OpenCoop", id="co2", x=832, y=4206)
    call("blueprint", "connect_pins", blueprint_path=BLUEPRINT, graph_name=GRAPH, from_node="co1", from_pin="then",
         to_node="co2", to_pin="execute")
    # OpenCoop does nothing without a local player, so the owning player must be wired.
    call("blueprint", "place_node", blueprint_path=BLUEPRINT, graph_name=GRAPH,
         handle="fn.UserWidget.GetOwningPlayer", id="co3", x=592, y=4330)
    call("blueprint", "connect_pins", blueprint_path=BLUEPRINT, graph_name=GRAPH, from_node="co3",
         from_pin="ReturnValue", to_node="co2", to_pin="Player")
    graph = call("blueprint", "get_blueprint_graph", blueprint_path=BLUEPRINT, graph_name=GRAPH, detail="full")
    for node in graph.get("nodes", []):
        if "Coop" in json.dumps(node):
            log("node %s" % json.dumps(node)[:600])


def graph_links():
    """Node id -> sorted links of every pin, to prove the existing graph is unchanged apart from the three new nodes."""
    graph = call("blueprint", "get_blueprint_graph", blueprint_path=BLUEPRINT, graph_name=GRAPH, detail="full")
    # Ids are not unique (two SetPreGameLaunchRequest nodes share one), so the position is part of the key.
    return {"%s@%s,%s" % (node["id"], node.get("position", {}).get("x"), node.get("position", {}).get("y")): sorted("%s>%s.%s" % (pin["name"], link["node_id"], link["pin"])
                               for pin in node.get("pins", []) for link in pin.get("connected_to", []))
            for node in graph.get("nodes", [])}


blueprint = unreal.load_asset(BLUEPRINT)
links_before = graph_links()
if tree_widget("ButtonCoop") is not None:
    log("already has ButtonCoop; nothing to do")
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
    button_matches = button_matches and not changed and [key.split("@")[0] for key in added] == ["co1", "co2", "co3"]
    errors = status.get("error_count", status.get("errors"))
    compiled = status.get("ok") is not False and errors in (0, None, [])
    log("compile + validate: %s" % str(status)[:800])
    if compiled and button_matches and not failures and SAVE:
        log("saved=%s" % unreal.EditorAssetLibrary.save_loaded_asset(blueprint, False))
    else:
        log("not saved (compiled=%s matches=%s failures=%s save=%s)" % (compiled, button_matches, failures, SAVE))
log("done")
