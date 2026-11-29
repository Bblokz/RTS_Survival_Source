"""Leitturm relay mission wiring (owner picks 2026-11-29). Headless, UECP bridge (BpGeneratorUltimate must be enabled):

    UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi -DisablePlugins=Fab

Changes:
- Mission_Berlin_SupplyPoint.FindSupplyPoint: GetAllActorsOfClass takes BP_SupplyPoint_TowerCrane instead of any
  ASupplyPoint, so the relay flag (a capture-only ASupplyPoint child) is never picked as "the supply point".
- Mission_Berlin_HoldRelay:
  - IsInfantryInBunker: FindActorInRange gets ActorClasses = SquadUnit. Without a class every unit or building on the
    player/enemy channel inside 15 m counted (a roof DShK pit would stall the transfer; player tanks counted as
    "player inside"); the design (BerlinMissionScripting 4.4 / 7.3) says infantry.
  - new function SetRelayFlagOwner(NewOwner): ForceCaptureByPlayer on the map's BP_Berlin_RelayFlag.
    Called with 0 right after bTransferStarted is set (the Forge flag comes down) and with 1 after the transfer
    timer is cancelled, before the DataSecured line (the German flag goes up).
- Mission_Berlin_ReachLeitturm:
  - variable RoofGunsPerDifficulty (ERTSGameDifficulty -> int, instance editable) and function SetUpRelayDefences:
    destroys the actors tagged BerlinRelayRoofGun beyond the count for the game's difficulty (missing entry = keep all).
    Called first from BP_OnMissionStart, before CreateZooApproachTrigger.
Logs LTR_BP lines; saves a Blueprint only when it compiles with 0 errors.
"""
import json
import traceback

import unreal

B = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/"
SUPPLY = B + "Mission_Berlin_SupplyPoint"
HOLD = B + "Mission_Berlin_HoldRelay"
REACH = B + "Mission_Berlin_ReachLeitturm"
CRANE_CLASS = "/Game/RTS_Survival/Blueprints/Environment/SupplyPoint/BP_SupplyPoint_TowerCrane.BP_SupplyPoint_TowerCrane_C"
FLAG_CLASS = "/Game/RTS_Survival/Blueprints/Environment/Berlin/LeitturmRelay/BP_Berlin_RelayFlag.BP_Berlin_RelayFlag_C"
GUN_TAG = "BerlinRelayRoofGun"
DEFAULT_GUNS = {"NEW_TO_RTS": 0}     # every other difficulty: 1 (one gun is placed)


def log(*a):
    unreal.log("LTR_BP " + " ".join(str(x) for x in a))


def uecp(action, category="blueprint", **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        res = json.loads(raw, strict=False)
    except ValueError:
        res = {"raw": raw}
    return res


def check(res, what):
    ok = res.get("ok", res.get("success", True)) and "error" not in res
    log(what, "OK" if ok else "FAIL", json.dumps(res)[:900])
    if not ok:
        raise RuntimeError(what + " failed")
    return res


def compile_ok(path):
    res = uecp("compile_blueprint", blueprint_path=path)
    errors = res.get("error_count", res.get("errors", 0))
    if isinstance(errors, list):
        errors = len(errors)
    log("compile", path.rsplit("/", 1)[1], "errors", errors, json.dumps(res)[:700])
    return errors == 0


def save(path):
    if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
        raise RuntimeError("save failed " + path)
    log("saved", path)


def nodes(path, graph):
    res = uecp("get_blueprint_graph", blueprint_path=path, graph_name=graph, detail="full", include_unconnected_pins=True)
    return {n.get("id"): n for n in res.get("nodes", [])}


def pos(node):
    p = node.get("position") or {}
    return p.get("x", 0), p.get("y", 0)


def supply_point():
    check(uecp("set_pin_default", blueprint_path=SUPPLY, graph_name="FindSupplyPoint", node_id="s1",
               pin_name="ActorClass", value=CRANE_CLASS), "supply ActorClass")
    if not compile_ok(SUPPLY):
        raise RuntimeError("SupplyPoint does not compile")
    pin = [p for p in nodes(SUPPLY, "FindSupplyPoint")["s1"]["pins"] if p.get("name") == "ActorClass"][0]
    log("supply ActorClass now", pin.get("default_value"))
    save(SUPPLY)


def hold_relay():
    check(uecp("set_pin_default", blueprint_path=HOLD, graph_name="IsInfantryInBunker", node_id="s1",
               pin_name="ActorClasses", value="/Script/RTS_Survival.SquadUnit"), "hold ActorClasses")
    existing = uecp("get_blueprint_graph", blueprint_path=HOLD, graph_name="EventGraph").get("graphs_available", [])
    if "SetRelayFlagOwner" not in existing:
        check(uecp("synthesize_graph", blueprint_path=HOLD, function="SetRelayFlagOwner",
                   inputs=[{"name": "NewOwner", "type": "byte"}],
                   intent="Hand the relay flag to a player: 0 lowers the Forge flag, 1 raises the German flag",
                   body=[
                       {"op": "call", "func": "GetMissionManagerChecked", "as": "Mgr"},
                       {"op": "call", "func": "GameplayStatics.GetActorOfClass",
                        "args": {"WorldContextObject": "$Mgr", "ActorClass": FLAG_CLASS}, "as": "Found"},
                       {"op": "cast", "value": "$Found", "to": "SupplyPoint", "as": "Flag", "then": [
                           {"op": "call", "func": "SupplyPoint.ForceCaptureByPlayer", "target": "$Flag",
                            "args": {"NewOwningPlayer": "$NewOwner"}}]},
                   ]), "hold synthesize SetRelayFlagOwner")
    if not compile_ok(HOLD):
        raise RuntimeError("HoldRelay does not compile after the function")
    g = nodes(HOLD, "EventGraph")
    if "flagDown" not in g:
        x, y = pos(g["setStarted"])
        check(uecp("place_node", blueprint_path=HOLD, graph_name="EventGraph", handle="fn.Self.SetRelayFlagOwner",
                   id="flagDown", x=x + 60, y=y + 170), "place flagDown")
        x, y = pos(g["cancelTick"])
        check(uecp("place_node", blueprint_path=HOLD, graph_name="EventGraph", handle="fn.Self.SetRelayFlagOwner",
                   id="flagUp", x=x + 60, y=y + 170), "place flagUp")
        for a, b in (("setStarted", "playStart"), ("cancelTick", "playSecured")):
            check(uecp("disconnect_pins", blueprint_path=HOLD, graph_name="EventGraph", from_node=a, from_pin="then",
                       to_node=b, to_pin="execute"), "disconnect " + a)
        check(uecp("connect_pins", blueprint_path=HOLD, graph_name="EventGraph", connections=[
            {"from_node": "setStarted", "from_pin": "then", "to_node": "flagDown", "to_pin": "execute"},
            {"from_node": "flagDown", "from_pin": "then", "to_node": "playStart", "to_pin": "execute"},
            {"from_node": "cancelTick", "from_pin": "then", "to_node": "flagUp", "to_pin": "execute"},
            {"from_node": "flagUp", "from_pin": "then", "to_node": "playSecured", "to_pin": "execute"}]), "connect flags")
        check(uecp("set_pin_default", blueprint_path=HOLD, graph_name="EventGraph", node_id="flagDown",
                   pin_name="NewOwner", value="0"), "flagDown 0")
        check(uecp("set_pin_default", blueprint_path=HOLD, graph_name="EventGraph", node_id="flagUp",
                   pin_name="NewOwner", value="1"), "flagUp 1")
    if not compile_ok(HOLD):
        raise RuntimeError("HoldRelay does not compile")
    g = nodes(HOLD, "EventGraph")
    chain = {k: [(p["name"], p.get("default_value"), [c.get("node_id") if isinstance(c, dict) else c
                                                      for c in (p.get("connected_to") or [])])
                 for p in g[k]["pins"] if p.get("connected_to") or p.get("name") == "NewOwner"]
             for k in ("setStarted", "flagDown", "cancelTick", "flagUp")}
    log("hold chain", json.dumps(chain))
    save(HOLD)


def difficulty_enum():
    return type(unreal.RTSGameDifficulty().get_editor_property("difficulty_level"))


def reach_leitturm():
    have = uecp("get_blueprint_variable", blueprint_path=REACH, variable_name="RoofGunsPerDifficulty")
    if not have.get("ok", False) or "error" in have:
        check(uecp("add_variable", blueprint_path=REACH, variable_name="RoofGunsPerDifficulty", variable_type="int",
                   map_key_type="ERTSGameDifficulty", map_value_type="int", instance_editable=True,
                   category="Relay defences",
                   tooltip="Roof guns on the Leitturm relay per difficulty (actors tagged BerlinRelayRoofGun); "
                           "guns beyond the count are removed when this stage starts. Missing entry = keep all."),
              "reach add_variable")
    existing = uecp("get_blueprint_graph", blueprint_path=REACH, graph_name="EventGraph").get("graphs_available", [])
    if "SetUpRelayDefences" not in existing:
        check(uecp("synthesize_graph", blueprint_path=REACH, function="SetUpRelayDefences",
                   intent="Remove the relay roof guns the difficulty does not want",
                   body=[
                       {"op": "call", "func": "GetGameDifficulty", "as": "Diff"},
                       {"op": "break_struct", "value": "$Diff", "into": {"DifficultyLevel": "Level"}},
                       {"op": "map_find", "map": "$RoofGunsPerDifficulty", "key": "$Level", "as": "Count",
                        "found": "bFound"},
                       {"op": "branch", "condition": "$bFound", "then": [
                           {"op": "call", "func": "GetMissionManagerChecked", "as": "Mgr"},
                           {"op": "call", "func": "GameplayStatics.GetAllActorsWithTag",
                            "args": {"WorldContextObject": "$Mgr", "Tag": GUN_TAG}, "as": "Guns"},
                           {"op": "for_each", "array": "$Guns", "as": "Gun", "index": "i", "body": [
                               {"op": "branch", "condition": "=$i >= $Count", "then": [
                                   {"op": "call", "func": "Actor.K2_DestroyActor", "target": "$Gun"}]}]},
                       ]},
                   ]), "reach synthesize SetUpRelayDefences")
    if not compile_ok(REACH):
        raise RuntimeError("ReachLeitturm does not compile after the function")
    g = nodes(REACH, "EventGraph")
    if "setupGuns" not in g:
        check(uecp("place_node", blueprint_path=REACH, graph_name="EventGraph", handle="fn.Self.SetUpRelayDefences",
                   id="setupGuns", x=170, y=-170), "place setupGuns")
        check(uecp("disconnect_pins", blueprint_path=REACH, graph_name="EventGraph", from_node="evStart",
                   from_pin="then", to_node="mkTrigger", to_pin="execute"), "disconnect evStart")
        check(uecp("connect_pins", blueprint_path=REACH, graph_name="EventGraph", connections=[
            {"from_node": "evStart", "from_pin": "then", "to_node": "setupGuns", "to_pin": "execute"},
            {"from_node": "setupGuns", "from_pin": "then", "to_node": "mkTrigger", "to_pin": "execute"}]),
              "connect setupGuns")
    if not compile_ok(REACH):
        raise RuntimeError("ReachLeitturm does not compile")
    # map defaults on the class default object
    bp = unreal.load_asset(REACH)
    cdo = unreal.get_default_object(bp.generated_class())
    enum = difficulty_enum()
    values = {}
    for name in dir(enum):
        if name.isupper() and not name.startswith("_"):
            member = getattr(enum, name)
            if isinstance(member, enum):
                values[member] = DEFAULT_GUNS.get(name, 1)
    cdo.set_editor_property("RoofGunsPerDifficulty", values)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    got = unreal.get_default_object(bp.generated_class()).get_editor_property("RoofGunsPerDifficulty")
    log("reach defaults", {str(k): v for k, v in got.items()})
    g = nodes(REACH, "EventGraph")
    log("reach chain", json.dumps({k: [(p["name"], [c.get("node_id") if isinstance(c, dict) else c
                                                    for c in (p.get("connected_to") or [])])
                                       for p in g[k]["pins"] if p.get("connected_to")]
                                   for k in ("evStart", "setupGuns", "mkTrigger")}))
    save(REACH)


for step in (supply_point, hold_relay, reach_leitturm):
    try:
        step()
    except Exception:
        log("STEP FAIL", step.__name__, traceback.format_exc())
log("DONE")
