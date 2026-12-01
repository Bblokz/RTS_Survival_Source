"""BS-3 impacts, verification (read-only, from disk) + re-runs mi_verify for the medium rollout. Headless:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
Result: Saved/ImpactLayers/bs3/verify.json (+ medium/verify.json)
"""
import json
import os
import sys

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/ImpactLayers/bs3/'
P = json.load(open(OUT + 'plan.json'))
R = {'errors': [], 'waves': {}, 'cues_ok': 0, 'far_ok': 0, 'pins_ok': 0}


def bridge(action, **p):
    return json.loads(unreal.UECPScriptBridge.dispatch('blueprint', action, json.dumps(p)), strict=False)


for name, w in P['waves'].items():
    a = unreal.load_asset(w['asset'])
    if not isinstance(a, unreal.SoundWave):
        R['errors'].append('wave missing ' + name)
        continue
    d = a.get_editor_property('duration')
    R['waves'][name] = dict(duration=round(d, 3), volume=round(a.get_editor_property('volume'), 4),
                            channels=a.get_editor_property('num_channels'))
    if d < 0.3 or abs(a.get_editor_property('volume') - w['volume']) > 1e-3:
        R['errors'].append('wave %s %s' % (name, R['waves'][name]))

da = unreal.load_asset('/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers/DA_FarLaunchAudio')
far = {k.get_path_name().split('.')[0]: v for k, v in da.get_editor_property('far_layers_by_impact_sound').items()}
for sid, c in P['cues'].items():
    cue = unreal.load_asset(c['asset'])
    rnd = list(cue.get_editor_property('first_node').get_editor_property('child_nodes'))[0]
    got = sorted(p.get_editor_property('sound_wave_asset_ptr').get_path_name().split('.')[0]
                 for p in rnd.get_editor_property('child_nodes'))
    if got != sorted(c['waves']) or abs(cue.get_editor_property('volume_multiplier') - c['volume']) > 1e-3 \
            or cue.get_editor_property('duration') < 0.3:
        R['errors'].append('cue %s %s dur %s' % (c['name'], got, cue.get_editor_property('duration')))
    else:
        R['cues_ok'] += 1
    f, src = far.get(c['asset']), far.get(c['far_source'])
    if f is None or src is None or f.get_editor_property('far_sound') != src.get_editor_property('far_sound'):
        R['errors'].append('far ' + c['name'])
    else:
        R['far_ok'] += 1

for bp, swaps in P['swaps'].items():
    for g in sorted({s['graph'] for s in swaps}):
        graph = bridge('get_blueprint_graph', blueprint_path=bp, graph_name=g, detail='full', include_unconnected_pins=True)
        pins = {(n['id'], p['name']): str(p.get('default')) for n in graph.get('nodes', []) or [] for p in n.get('pins', [])}
        for s in [s for s in swaps if s['graph'] == g]:
            if pins.get((s['node'], s['pin'])) == s['new']:
                R['pins_ok'] += 1
            else:
                R['errors'].append('pin %s %s = %s' % (bp.split('/')[-1], s['node'], pins.get((s['node'], s['pin']))))
json.dump(R, open(OUT + 'verify.json', 'w'), indent=1)
unreal.log_warning('BS3_VERIFY waves %d cues %d far %d pins %d errors %d' % (
    len(R['waves']), R['cues_ok'], R['far_ok'], R['pins_ok'], len(R['errors'])))

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mi_verify  # noqa: E402,F401  (runs the medium verification, logs MI_VERIFY)
