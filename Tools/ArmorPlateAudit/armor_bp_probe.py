"""2026-12-06: read-only dump of armour / aim-point graphs (SU-85 family, StuG III, Pz IV) for the armour QA.

Run headless (no GPU, UECP script bridge must load):
  UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this> <out.json> <bp>[:<graph>] ..." -nullrhi -DisablePlugins=Fab
Without a graph name every graph of the Blueprint is listed and SetupArmor, ConstructionScript and EventGraph are dumped.
"""
import json
import sys

import unreal


def uecp(action, category="blueprint", **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        return json.loads(raw, strict=False)
    except ValueError:
        return {"raw": raw}


def main(argv):
    out_path = argv[0]
    result = {"actions": json.loads(unreal.UECPScriptBridge.search_actions("graph"), strict=False)
              if hasattr(unreal.UECPScriptBridge, "search_actions") else None}
    for spec in argv[1:]:
        blueprint, _, graph = spec.partition(":")
        graphs = [graph] if graph else ["SetupArmor", "UserConstructionScript", "ConstructionScript", "EventGraph"]
        entry = result.get(blueprint)
        if entry is None:
            skeleton = uecp("get_blueprint_skeleton", blueprint_path=blueprint)
            entry = {"skeleton": {key: value for key, value in skeleton.items() if "parent" in key.lower() or "graph" in key.lower()}
                     if isinstance(skeleton, dict) else skeleton}
        for graph_name in graphs:
            entry[graph_name] = uecp("get_blueprint_graph", blueprint_path=blueprint, graph_name=graph_name,
                                     detail="full", include_unconnected_pins=True)
        result[blueprint] = entry
    with open(out_path, "w", encoding="utf-8") as handle:
        json.dump(result, handle, indent=1)
    unreal.log("ARMOR_BP_PROBE wrote %s" % out_path)


main(sys.argv[1:])
