"""Headless dump of Mission_Berlin_Arrival graphs (nodes + non-default input pins) for the Zoo tour retake.
Run: UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab"""
import json
import unreal

BP = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/Mission_Berlin_Arrival"
OUT = unreal.Paths.project_saved_dir() + "BerlinZooRetake/arrival_graphs.json"
br = unreal.UECPScriptBridge
res = {}
bp = unreal.load_asset(BP)
names = []
try:
    for g in unreal.BlueprintEditorLibrary.find_graph(bp, "EventGraph"), :
        pass
except Exception as e:
    res["find_graph_err"] = str(e)
res["docs"] = br.action_docs("blueprint", "get_blueprint_graph")
res["list"] = br.dispatch("blueprint", "list_blueprint_graphs", json.dumps({"blueprint_path": BP}))
for g in ["EventGraph", "PlayZooTour", "PlayLeitturmTour"]:
    res[g] = br.dispatch("blueprint", "get_blueprint_graph", json.dumps(
        {"blueprint_path": BP, "graph_name": g, "detail": "full", "include_unconnected_pins": False}))
open(OUT, "w").write(json.dumps(res, indent=1))
unreal.log("ARRIVAL_DUMP done")
