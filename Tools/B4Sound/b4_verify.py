"""B-4 fire sound: read back what b4_build.py saved, from disk in a fresh process (read only, headless).
Writes Saved/B4Sound/verify.json."""
import json

import unreal

import importlib.util

spec = importlib.util.spec_from_file_location('b4b', 'D:/UE5Projects/RTS_Survival/Source/Tools/B4Sound/b4_build.py')
# Only the constants are needed; b4_build.py runs its build on import, so parse them instead of importing it.
source = open('D:/UE5Projects/RTS_Survival/Source/Tools/B4Sound/b4_build.py').read()
consts = {}
exec(source.split('report = {')[0].replace('import unreal', ''), consts)  # noqa: S102

out = {}
near = unreal.load_asset(consts['NEAR_CUE'])
far = unreal.load_asset(consts['FAR_CUE'])
out['near_cue'] = near is not None and near.get_editor_property('volume_multiplier')
out['far_cue'] = far is not None and far.get_editor_property('volume_multiplier')
layers = unreal.load_asset(consts['DATA_ASSET']).get_editor_property('far_layers_by_launch_sound')
out['da_entries'] = len(layers)
hit = [v for k, v in layers.items() if k and k.get_path_name() == consts['NEAR_CUE_REF']]
out['da_entry'] = {f: str(hit[0].get_editor_property(f)) for f in consts['ENTRY_FIELDS']} if hit else None
out['old_entries_kept'] = [p for p in (consts['DA_SOURCE'], consts['MORSER'])
                           if any(k and k.get_path_name() == p for k in layers.keys())]
out['pins'] = {}
for bp, _ in consts['TARGETS']:
    graph = json.loads(unreal.UECPScriptBridge.dispatch('blueprint', 'get_blueprint_graph', json.dumps(dict(
        blueprint_path=bp, graph_name='EventGraph', detail='full', include_unconnected_pins=True))), strict=False)
    out['pins'][bp.split('/')[-1]] = [str(p.get('default_value') or p.get('default')) for n in graph.get('nodes', [])
                                      for p in n.get('pins', []) if p.get('name') == 'LaunchSound']
with open('D:/UE5Projects/RTS_Survival/Saved/B4Sound/verify.json', 'w') as handle:
    json.dump(out, handle, indent=1)
unreal.log_warning('B4_VERIFY done')
