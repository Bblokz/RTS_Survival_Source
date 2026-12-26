"""Headless editor job (2026-12-25): the assets of the Berlin reinforcement and relay changes. Re-runnable.

- DA_Berlin_ForgeStationRescueDrop: created; the T-34s dropped round the Forge station when its first part falls.
- DA_Berlin_ResponseForce: the last railway wave comes again every 12 minutes until both rail yard targets are gone.
- DA_Berlin_HeavyTankBattalion: checked, the next battalion takes 25% longer (C++ default).
- Mission_Berlin_HoldRelay: StartRelayDefence after the flag comes down, ShowRelayProgress every second (at the end of
  UpdateTransfer), StopRelayDefence after the flag goes up.

    UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi
        -unattended -DisablePlugins=Fab
Results: BERLIN_UPDATE lines; a Blueprint is only saved when it compiles without errors.
"""
import json
import traceback

import unreal

ROOT = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/"
DATA = ROOT + "DataAssets/"
HOLD = ROOT + "Mission_Berlin_HoldRelay"
TARGETS = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RailYardTarget/"
STATION = "/Game/RTS_Survival/Blueprints/Environment/Berlin/ForgeStation/"
LIBRARY = "fn.BerlinRelayDefenceSubsystem."


def log(*parts):
    unreal.log_warning("BERLIN_UPDATE " + " ".join(str(part) for part in parts))


def save(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
        raise RuntimeError("not saved: " + asset.get_path_name())
    log("saved", asset.get_name())


def rescue_drop():
    name = "DA_Berlin_ForgeStationRescueDrop"
    # Not in DATA: Coop_Berlin uses the station too and refuses to start with GerCampaign assets.
    asset = unreal.load_asset(STATION + name) if unreal.EditorAssetLibrary.does_asset_exist(STATION + name) else None
    if not asset:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.BerlinForgeRescueDropData)
        asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, STATION.rstrip("/"), unreal.BerlinForgeRescueDropData, factory)
    for level in ("new_to_rts", "normal", "hard", "brutal"):
        rows = asset.get_editor_property(level).get_editor_property("vehicles")
        log(name, level, [(str(row.get_editor_property("vehicle")), row.get_editor_property("count")) for row in rows])
    save(asset)


def rail_repeat():
    asset = unreal.load_asset(DATA + "DA_Berlin_ResponseForce")
    classes = [unreal.load_class(None, "%s%s.%s_C" % (TARGETS, name, name))
               for name in ("BP_Berlin_RailRamp_Sabotage", "BP_Berlin_SwitchTower_Sabotage")]
    if not all(classes):
        raise RuntimeError("rail yard target class missing")
    asset.modify()
    asset.set_editor_property("repeat_last_wave_seconds", 720.0)
    asset.set_editor_property("railway_target_classes", classes)
    log("rail repeat", asset.get_editor_property("repeat_last_wave_seconds"),
        [c.get_name() for c in asset.get_editor_property("railway_target_classes")])
    save(asset)


def check_battalion():
    asset = unreal.load_asset(DATA + "DA_Berlin_HeavyTankBattalion")
    log("next battalion factor", asset.get_editor_property("next_battalion_period_multiplier"))


def call(action, graph="EventGraph", **params):
    params.update(blueprint_path=HOLD, graph_name=graph)
    result = json.loads(unreal.UECPScriptBridge.dispatch("blueprint", action, json.dumps(params)), strict=False)
    if "error" in result or not result.get("ok", result.get("success", True)):
        raise RuntimeError("%s %s: %s" % (action, params, json.dumps(result)[:600]))
    return result


def nodes(graph="EventGraph"):
    result = call("get_blueprint_graph", graph, detail="full", include_unconnected_pins=True)
    return {node["id"]: node for node in result["nodes"]}


def insert_after(before, after, node):
    call("disconnect_pins", from_node=before, from_pin="then", to_node=after, to_pin="execute")
    call("connect_pins", connections=[
        dict(from_node=before, from_pin="then", to_node=node, to_pin="execute"),
        dict(from_node=node, from_pin="then", to_node=after, to_pin="execute")])


def place(handle, node, x, y, graph="EventGraph"):
    call("place_node", graph, handle=handle, id=node, x=x, y=y)


def show_seconds():
    """The inside flags are local variables of UpdateTransfer: the seconds are shown right before its Return node."""
    graph = "UpdateTransfer"
    before = nodes(graph)
    end = [key for key, node in before.items() if key.startswith("20FF813D")][0]
    ends = [link.get("node_id") if isinstance(link, dict) else str(link).split(".")[0]
            for pin in before[end]["pins"] if pin["name"] == "execute" for link in pin["connected_to"]]
    if sorted(ends) != ["s13", "s19", "s21"]:
        raise RuntimeError("UpdateTransfer has changed: " + str(ends))
    place(LIBRARY + "ShowRelayProgress", "showProgress", 2384, -16, graph)
    links = [dict(from_node="showProgress", from_pin="then", to_node=end, to_pin="execute")]
    for node in ends:
        call("disconnect_pins", graph, from_node=node, from_pin="then", to_node=end, to_pin="execute")
        links.append(dict(from_node=node, from_pin="then", to_node="showProgress", to_pin="execute"))
    pins = (("TransferProgressSeconds", "Seconds"), ("TransferSeconds", "TotalSeconds"),
            ("bPlayerInside", "bPlayerInside"), ("bEnemyInside", "bEnemyInside"))
    for index, (name, pin) in enumerate(pins):
        place("var.get." + name, "getShow%d" % index, 2100, 620 + 60 * index, graph)
        links.append(dict(from_node="getShow%d" % index, from_pin=name, to_node="showProgress", to_pin=pin))
    call("connect_pins", graph, connections=links)
    call("arrange_blueprint_nodes", graph)


def hold_relay():
    if "defenceStart" in nodes():
        log("HoldRelay is wired already")
    else:
        place(LIBRARY + "StartRelayDefence", "defenceStart", 1430, 540)
        place("var.get.RelayBunkerLocation", "getBunker", 1200, 600)
        insert_after("flagDown", "playStart", "defenceStart")
        show_seconds()
        place(LIBRARY + "StopRelayDefence", "defenceStop", 1820, 990)
        insert_after("flagUp", "playSecured", "defenceStop")
        call("connect_pins", connections=[
            dict(from_node="getBunker", from_pin="RelayBunkerLocation", to_node="defenceStart",
                 to_pin="BunkerLocation")])
    compiled = json.loads(unreal.UECPScriptBridge.dispatch("blueprint", "compile_blueprint",
                                                           json.dumps(dict(blueprint_path=HOLD))), strict=False)
    log("compile", json.dumps(compiled)[:500])
    errors = compiled.get("error_count", compiled.get("errors", 0))
    if errors:
        raise RuntimeError("HoldRelay does not compile; not saved")
    wanted = ("flagDown", "defenceStart", "playStart", "update", "brDone", "flagUp", "defenceStop", "playSecured",
              "s13", "s19", "s21", "showProgress")
    for graph in ("EventGraph", "UpdateTransfer"):
        for node_id, node in nodes(graph).items():
            if node_id in wanted or node_id.startswith("20FF813D"):
                log("node", graph, node_id, node.get("position"),
                    [(pin["name"], pin["connected_to"]) for pin in node["pins"] if pin.get("connected_to")])
    save(unreal.load_asset(HOLD))


for step in (rescue_drop, rail_repeat, check_battalion, hold_relay):
    try:
        step()
    except Exception:  # noqa: the other steps still run
        log("ERROR", step.__name__, traceback.format_exc())
log("done")
