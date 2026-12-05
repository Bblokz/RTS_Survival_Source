"""2026-12-05: the Scavenger repair crew on the intro's "Secure the Line" stage (re-runnable).

When Mission_Intro_ClearSovietRig's camera tour ends (both tank waves beaten, the player sent to the ridge), two
Scavenger squads parachute in beside the player's tanks (UMissionBase::ParadropPlayerSquadsNearPlayerTanks), the
Scavengers' portrait plays IntroMission_ScavengersRepair, and RepairTakeoverDelaySeconds after the last man is down the
Repair field manual opens (Show Repair Takeover). One new row under the existing event graph; nothing else changes.

Run headless so the UECP script bridge loads (do NOT disable BpGeneratorUltimate):
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<this file> -nullrhi -unattended -nosplash
  -DisablePlugins=Fab -NoLiveCoding
SCAV_DROP_MODE=inspect only writes the graph snapshot and the add_variable docs. Report:
Saved/IntroMission/scavenger_repair_drop.txt. The map instance never overrode these new variables, so the class
defaults apply; the map is not saved.
"""
import json
import os

import unreal

BP_PATH = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/IntroMission/Mission_Intro_ClearSovietRig"
OUT = unreal.Paths.project_saved_dir() + "IntroMission/scavenger_repair_drop.txt"
LINE = ("/Game/RTS_Survival/Sounds/VoiceLines/GerFaction/Anouncer/AAAGerMissions/IntroMission/"
        "IntroMission_ScavengersRepair.IntroMission_ScavengersRepair")
DROP_FUNCTION = "ParadropPlayerSquadsNearPlayerTanks"
TAKEOVER = "fn.AsyncShowRepairTakeover.ShowRepairTakeover"
# Below the lowest existing node, so the new row never overlaps the stage's own flows.
ROW_GAP_BELOW_GRAPH = 300
NODE_GAP = 50
LINES = []


def log(msg):
    LINES.append(str(msg))
    unreal.log("SCAV_DROP " + str(msg))


def dispatch(category, action, args):
    return json.loads(unreal.UECPScriptBridge.dispatch(category, action, json.dumps(args)))


def snapshot():
    return dispatch("blueprint", "get_graph_snapshot", {
        "blueprint_path": BP_PATH, "graph_name": "EventGraph", "view": "compact", "include_hashes": True})


def node_mentions(node, text):
    return text in json.dumps(node)


def node_y(node):
    """The node's top in graph units, wherever this bridge build puts it."""
    for key in ("position", "pos", "location"):
        position = node.get(key)
        if isinstance(position, dict) and "y" in position:
            return int(position["y"])
        if isinstance(position, (list, tuple)) and len(position) > 1:
            return int(position[1])
    for key in ("y", "node_pos_y", "pos_y"):
        if key in node:
            return int(node[key])
    return 0


def graph_bottom(nodes):
    # A tall node (the repeat scheduler) is about 300 units; 300 more keeps the new row clear of it.
    return max([node_y(node) + 300 for node in nodes] or [0])


def full_graph():
    return dispatch("blueprint", "get_blueprint_graph", {
        "blueprint_path": BP_PATH, "graph_name": "EventGraph", "detail": "full", "include_unconnected_pins": False})


def inspect():
    graph = full_graph()
    nodes = graph.get("nodes", [])
    if nodes:
        log("first node raw: " + json.dumps(nodes[0])[:1500])
    for node in nodes:
        log("node %s | %s | %s | y=%d" % (node.get("id") or node.get("node_id"), node.get("title"),
                                          node.get("handle"), node_y(node)))
    return graph


def add_variables():
    variables = [
        {"variable_name": "ScavengerRepairLine", "variable_type": "object:SoundBase", "default_value": LINE,
         "instance_editable": True, "category": "Intro|Repair Crew",
         "tooltip": "The Scavengers' portrait line as their planes come in."},
        {"variable_name": "RepairTakeoverDelaySeconds", "variable_type": "float", "default_value": "2.0",
         "instance_editable": True, "category": "Intro|Repair Crew",
         "tooltip": "Seconds after the last Scavenger is down before the Repair field manual opens."},
    ]
    for item in variables:
        result = dispatch("blueprint", "add_variable", dict(item, blueprint_path=BP_PATH))
        log("add_variable %s: %s" % (item["variable_name"], json.dumps(result)[:400]))
        if not result.get("ok"):
            raise RuntimeError("add_variable failed")
    # The bridge's spelling for an enum array is not documented: try the likely ones until one takes.
    for squad_type in ("Array:SquadSubtype", "Array:ESquadSubtype", "Array:enum:SquadSubtype"):
        result = dispatch("blueprint", "add_variable", {
            "blueprint_path": BP_PATH, "variable_name": "RepairCrewSquads", "variable_type": squad_type,
            "instance_editable": True, "category": "Intro|Repair Crew",
            "tooltip": "The squads parachuted in beside the player's tanks after the tour."})
        log("add_variable RepairCrewSquads as %s: %s" % (squad_type, json.dumps(result)[:400]))
        if result.get("ok"):
            return
    raise RuntimeError("no enum array spelling worked")


def set_squad_defaults():
    generated = unreal.load_object(None, BP_PATH + ".Mission_Intro_ClearSovietRig_C")
    cdo = unreal.get_default_object(generated)
    scavengers = unreal.SquadSubtype.SQUAD_GER_SCAVENGERS
    cdo.set_editor_property("RepairCrewSquads", [scavengers, scavengers])
    log("squads: %s" % cdo.get_editor_property("RepairCrewSquads"))


def build_row(bottom):
    x = 0
    nodes, connections, defaults = [], [], []
    row = [("evTour", "ev.BP_OnCameraTourFinished", 300), ("drop", "fn.MissionBase." + DROP_FUNCTION, 340),
           ("portrait", "fn.MissionBase.PlayPortrait", 300), ("evLanded", "ev.CustomEvent", 230),
           ("sched", "fn.MissionBase.ScheduleSingleCallback", 300), ("evDue", "ev.CustomEvent", 230),
           ("takeover", TAKEOVER, 300)]
    for node_id, handle, width in row:
        node = {"id": node_id, "handle": handle, "x": x, "y": bottom}
        if node_id == "evLanded":
            node["custom_name"] = "OnScavengersLanded"
        if node_id == "evDue":
            node["custom_name"] = "OnRepairTakeoverDue"
        nodes.append(node)
        x += width + NODE_GAP
    for source, target in (("evTour", "drop"), ("drop", "portrait"), ("evLanded", "sched"), ("evDue", "takeover")):
        connections.append({"from": source + ".then", "to": target + ".execute"})
    connections.append({"from": "evLanded.OutputDelegate", "to": "drop.OnLanded"})
    connections.append({"from": "evDue.OutputDelegate", "to": "sched.Callback"})
    for node_id, var_name, pin, dx in (("drop", "RepairCrewSquads", "Squads", -20),
                                       ("portrait", "ScavengerRepairLine", "VoiceLine", -20),
                                       ("sched", "RepairTakeoverDelaySeconds", "DelaySeconds", -20)):
        consumer = next(node for node in nodes if node["id"] == node_id)
        getter_id = "get" + var_name
        nodes.append({"id": getter_id, "handle": "var.get." + var_name, "x": consumer["x"] + dx,
                      "y": bottom + 190})
        connections.append({"from": getter_id + "." + var_name, "to": node_id + "." + pin})
    defaults.append({"node_id": "portrait", "pin_name": "PortraitType", "value": "GermanScavengers"})
    comments = [{"text": "After the tour: two Scavenger squads parachute in beside the player's tanks with their "
                         "portrait line; RepairTakeoverDelaySeconds after the last man is down, the Repair field "
                         "manual (owner 2026-12-05)",
                 "node_ids": [node["id"] for node in nodes]}]
    result = dispatch("blueprint", "build_blueprint_graph", {
        "blueprint_path": BP_PATH, "graph_name": "EventGraph", "clear_before_build": False,
        "nodes": nodes, "connections": connections, "defaults": defaults, "comments": comments})
    log("build: " + json.dumps(result)[:2500])
    if not result.get("ok", True) or result.get("error"):
        raise RuntimeError("build_blueprint_graph failed")


def main():
    blueprint = unreal.load_asset(BP_PATH)
    snap = inspect()
    if os.environ.get("SCAV_DROP_MODE", "") == "inspect":
        return
    if any(node_mentions(node, DROP_FUNCTION) for node in snap.get("nodes", [])):
        log("drop row already in the event graph; nothing to do")
        return
    if any(node_mentions(node, "OnCameraTourFinished") for node in snap.get("nodes", [])):
        raise RuntimeError("the graph already has BP_OnCameraTourFinished; chain the row onto it by hand")
    add_variables()
    compiled = dispatch("blueprint", "compile_blueprint", {"blueprint_path": BP_PATH})
    log("compile vars: %s" % compiled.get("error_count"))
    set_squad_defaults()
    build_row(graph_bottom(snap.get("nodes", [])) + ROW_GAP_BELOW_GRAPH)
    compiled = dispatch("blueprint", "compile_blueprint", {"blueprint_path": BP_PATH})
    log("compile: " + json.dumps(compiled)[:1500])
    if compiled.get("error_count", 1) != 0:
        raise RuntimeError("compile errors; not saved")
    set_squad_defaults()
    intent = dispatch("blueprint", "get_graph_intent", {
        "blueprint_path": BP_PATH, "graph_name": "EventGraph", "root": "BP_OnCameraTourFinished"})
    log("intent: " + str(intent.get("intent", intent))[:2000])
    log("saved: %s" % unreal.EditorAssetLibrary.save_loaded_asset(blueprint, False))


try:
    main()
except Exception as error:  # noqa: BLE001 - the log file is the only output of a headless run
    log("FAILED: %s" % error)
finally:
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8") as handle:
        handle.write("\n".join(LINES) + "\n")
