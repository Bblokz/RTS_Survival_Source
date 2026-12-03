"""B-4 fire sound: find where the B-4 team weapon and gun pits set their launch sound (read only, headless).
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
Writes Saved/B4Sound/probe.json.
"""
import json

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/B4Sound/probe.json'
BPS = ['/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/BP_TW_B4',
       '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/BP_TW_B4_Soviet',
       '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/Pit/RTS_BP_EmbTurret_B4Pit',
       '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/Pit/RTS_BP_EmbTurret_B4Pit_Concrete']
KEYS = ('S_BrummbarFire', 'Cue_Morser_Mortar')
out = {'actions': {}, 'bps': {}}


def bridge(category, action, **params):
    return json.loads(unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params)), strict=False)


for q in ('graph', 'blueprint summary', 'list graphs'):
    try:
        out['actions'][q] = unreal.UECPScriptBridge.search_actions(q)
    except Exception as e:  # noqa: BLE001
        out['actions'][q] = 'ERR ' + str(e)

for bp in BPS:
    info = {}
    asset = unreal.load_asset(bp)
    info['loaded'] = asset is not None
    graphs = []
    try:
        graphs = [g.get_name() for g in unreal.BlueprintEditorLibrary.get_graphs(asset)] if hasattr(
            unreal.BlueprintEditorLibrary, 'get_graphs') else []
    except Exception as e:  # noqa: BLE001
        info['graphs_err'] = str(e)
    for name in ['EventGraph', 'UserConstructionScript'] + graphs:
        try:
            graph = bridge('blueprint', 'get_blueprint_graph', blueprint_path=bp, graph_name=name, detail='full',
                           include_unconnected_pins=True)
        except Exception as e:  # noqa: BLE001
            info['graph_err_' + name] = str(e)
            continue
        hits = []
        for node in graph.get('nodes', []) if isinstance(graph, dict) else []:
            for pin in node.get('pins', []):
                value = str(pin.get('default_value') or pin.get('default') or '')
                if any(k in value for k in KEYS):
                    hits.append(dict(node=node.get('id') or node.get('node_id'), title=node.get('title'),
                                     pin=pin.get('name'), value=value))
        info['graph_' + name] = dict(nodes=len(graph.get('nodes', [])) if isinstance(graph, dict) else None,
                                     hits=hits, error=graph.get('error') if isinstance(graph, dict) else None)
    out['bps'][bp] = info

with open(OUT, 'w') as handle:
    json.dump(out, handle, indent=1, default=str)
unreal.log_warning('B4_PROBE done')
