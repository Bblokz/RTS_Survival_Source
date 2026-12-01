"""Medium impact rollout, verification (read-only, from disk). Headless:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
Checks against Saved/ImpactLayers/medium/plan.json: wave volumes, every cue's 6 players, far-layer entries, and every
ImpactSound pin in the cannon BPs (new cue as planned, no old medium cue left) + infantry weapons untouched.
Result: Saved/ImpactLayers/medium/verify.json
"""
import json

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/ImpactLayers/medium/'
P = json.load(open(OUT + 'plan.json'))
INSP = json.load(open(OUT + 'inspect.json'))
OLD = set(P['far_source'].values())
R = {'errors': [], 'waves_ok': 0, 'cues_ok': 0, 'far_ok': 0, 'bps_ok': 0, 'infantry_ok': 0, 'pins_new': 0}


def bridge(action, **p):
    return json.loads(unreal.UECPScriptBridge.dispatch('blueprint', action, json.dumps(p)), strict=False)


def err(m):
    R['errors'].append(m)


for n, w in P['waves'].items():
    a = unreal.load_asset(w['asset'])
    if not isinstance(a, unreal.SoundWave) or abs(a.get_editor_property('volume') - w['volume']) > 1e-3:
        err('wave ' + n)
    else:
        R['waves_ok'] += 1

da = unreal.load_asset('/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers/DA_FarLaunchAudio')
far = {k.get_path_name().split('.')[0]: v for k, v in da.get_editor_property('far_layers_by_impact_sound').items()}
for sid, cues in P['cues'].items():
    src_far = far[P['far_source'][sid].split('.')[0]].get_editor_property('far_sound')
    for c in cues:
        cue = unreal.load_asset(c['asset'])
        try:
            rnd = list(cue.get_editor_property('first_node').get_editor_property('child_nodes'))[0]
            got = sorted(p.get_editor_property('sound_wave_asset_ptr').get_path_name().split('.')[0]
                         for p in rnd.get_editor_property('child_nodes'))
            if got != sorted(c['waves']) or abs(cue.get_editor_property('volume_multiplier') - 0.65) > 1e-3:
                err('cue %s waves %s' % (c['name'], got))
            else:
                R['cues_ok'] += 1
        except Exception as e:  # noqa: BLE001
            err('cue %s %s' % (c['name'], e))
        f = far.get(c['asset'])
        if f is None or f.get_editor_property('far_sound') != src_far:
            err('far ' + c['name'])
        else:
            R['far_ok'] += 1

expected = {bp: {(s['graph'], s['node']): s['new'] for s in sw} for bp, sw in P['swaps'].items()}
for bp, v in INSP['bps'].items():
    if bp.split('/')[-1] in P.get('own_cues', []):
        continue
    skel = bridge('get_blueprint_skeleton', blueprint_path=bp)
    pins = {}
    for g in [g['name'] for g in skel.get('graphs', []) if g.get('type') in ('function', 'event_graph')]:
        graph = bridge('get_blueprint_graph', blueprint_path=bp, graph_name=g, detail='full', include_unconnected_pins=True)
        for n in graph.get('nodes', []) or []:
            for p in n.get('pins', []):
                if p['name'] == 'ImpactSound' and p.get('direction') == 'input':
                    pins[(g, n['id'])] = str(p.get('default'))
    if bp in expected:
        bad = [k for k, new in expected[bp].items() if pins.get(k) != new]
        left = [k for k, val in pins.items() if val in OLD]
        if bad or left:
            err('bp %s mismatched %d old-left %d' % (bp.split('/')[-1], len(bad), len(left)))
        else:
            R['bps_ok'] += 1
            R['pins_new'] += len(expected[bp])
    else:
        olds = [val for val in pins.values() if val in OLD]
        if len(olds) != sum(1 for h in v['hits'] if h['pin'] == 'ImpactSound'):
            err('infantry changed ' + bp.split('/')[-1])
        else:
            R['infantry_ok'] += 1
json.dump(R, open(OUT + 'verify.json', 'w'), indent=1)
unreal.log_warning('MI_VERIFY waves %d cues %d far %d bps %d pins %d infantry %d errors %d' % (
    R['waves_ok'], R['cues_ok'], R['far_ok'], R['bps_ok'], R['pins_new'], R['infantry_ok'], len(R['errors'])))
