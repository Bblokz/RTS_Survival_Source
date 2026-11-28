"""Read-only probe: UECP sound-cue actions + where Ger_Turret_E75 references the KwK 43 fire cue. Headless:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
Writes Saved/E75FireSfx/probe.json."""
import json

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/E75FireSfx/probe.json'
BP = '/Game/RTS_Survival/Blueprints/Turrets/German/Heavy/E75/Ger_Turret_E75'
KWK43 = 'S_FireWeapon_KWK43'
result = {}


def call(fn, *args):
    try:
        raw = fn(*args)
        try:
            return json.loads(raw, strict=False)
        except Exception:  # noqa: BLE001
            return raw
    except Exception as error:  # noqa: BLE001
        return 'ERROR ' + str(error)


bridge = unreal.UECPScriptBridge
for query in ('sound cue', 'sound_cue', 'cue'):
    result['search_' + query] = call(bridge.search_actions, query)

graphs = {}
bp = unreal.load_asset(BP)
for graph_name in ('EventGraph', 'UserConstructionScript'):
    graphs[graph_name] = call(bridge.dispatch, 'blueprint', 'get_blueprint_graph', json.dumps(dict(
        blueprint_path=BP, graph_name=graph_name, detail='full', include_unconnected_pins=True)))
hits = []


def walk(data, path):
    if isinstance(data, dict):
        for key, value in data.items():
            walk(value, path + [str(key)])
    elif isinstance(data, list):
        for index, value in enumerate(data):
            walk(value, path + [str(index)])
    elif isinstance(data, str) and KWK43 in data:
        hits.append('/'.join(path) + ' = ' + data)


walk(graphs, [])
result['kwk43_hits'] = hits
# the node(s) that hold the hit, in full
nodes = []
for graph_name, graph in graphs.items():
    if not isinstance(graph, dict):
        result['graph_error_' + graph_name] = str(graph)[:2000]
        continue
    for node in graph.get('nodes', []):
        if KWK43 in json.dumps(node):
            nodes.append(dict(graph=graph_name, node=node))
result['kwk43_nodes'] = nodes
# CDO / component defaults that might hold it instead
try:
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(bp))
    result['cdo_text_hit'] = KWK43 in str(cdo)
except Exception as error:  # noqa: BLE001
    result['cdo_error'] = str(error)
with open(OUT, 'w') as handle:
    json.dump(result, handle, indent=1, default=str)
unreal.log_warning('E75_PROBE done ' + OUT)
