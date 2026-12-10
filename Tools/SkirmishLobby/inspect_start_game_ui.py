"""Read-only dump of StartGameUI's widget tree and the SURVIVAL button's click graph (for add_skirmish_button.py)."""
import json

import unreal

BP = "/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGameUI"
OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishLobby/start_game_ui_dump.json"
bridge = unreal.UECPScriptBridge
dump = {}
unreal.load_asset(BP)
dump["tree"] = json.loads(bridge.dispatch("widget", "get_widget_tree", json.dumps({"widget_path": BP})))
for name in ("ButtonSurvival", "SurvivalModeText"):
    dump["props_" + name] = json.loads(bridge.dispatch("widget", "get_widget_properties",
                                                       json.dumps({"widget_path": BP, "widget_name": name})))
dump["graph"] = json.loads(bridge.dispatch("blueprint", "get_blueprint_graph", json.dumps(
    {"blueprint_path": BP, "graph_name": "EventGraph", "detail": "full", "include_unconnected_pins": True})))
import os
os.makedirs(os.path.dirname(OUT), exist_ok=True)
with open(OUT, "w", encoding="utf-8") as handle:
    json.dump(dump, handle, indent=1)
unreal.log_warning("SKIRMISH_UI_INSPECT wrote " + OUT)
