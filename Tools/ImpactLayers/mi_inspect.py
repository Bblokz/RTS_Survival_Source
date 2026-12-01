"""Medium impact rollout, step 0 (read-only): cue layout, wave properties, how the cannon BPs hold the medium cue
references, and the far-layer entries of the three medium cues. Headless:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
Result: Saved/ImpactLayers/medium/inspect.json
"""
import json

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/ImpactLayers/medium/inspect.json'
BASE = '/Game/RTS_Survival/ImpactSfxVfx/2MediumCalibre/'
CUES = [BASE + 'Sand/Cue_MediumCaliber_SandImpact', BASE + 'Stone/Cue_MediumCaliber_StoneImpact',
        BASE + 'Metal/Cue_MediumCaliber_MetalImapact']
R = {'cues': {}, 'waves': {}, 'bps': {}, 'far': {}, 'docs': {}, 'errors': []}
SAMPLE_BPS = ['/Game/RTS_Survival/Blueprints/Turrets/German/Medium/PZIV/Ger_Turret_PanzerIV_F2']


def bridge(category, action, **p):
    return json.loads(unreal.UECPScriptBridge.dispatch(category, action, json.dumps(p)), strict=False)


def props(obj, names):
    out = {}
    for n in names:
        try:
            v = obj.get_editor_property(n)
            out[n] = v.get_path_name() if hasattr(v, 'get_path_name') else str(v)
        except Exception as e:  # noqa: BLE001
            out[n] = 'ERR ' + str(e)[:80]
    return out


def walk(node, depth=0):
    if node is None:
        return None
    d = dict(cls=node.get_class().get_name(), name=node.get_name())
    if isinstance(node, unreal.SoundNodeWavePlayer):
        w = node.get_editor_property('sound_wave')
        d['wave'] = w.get_path_name() if w else None
    if isinstance(node, unreal.SoundNodeModulator):
        d.update(props(node, ['pitch_min', 'pitch_max', 'volume_min', 'volume_max']))
    if isinstance(node, unreal.SoundNodeRandom):
        d.update(props(node, ['weights', 'randomize_without_replacement', 'preselect_at_level_load']))
    d['children'] = [walk(c, depth + 1) for c in node.get_editor_property('child_nodes')]
    return d


for c in CUES:
    cue = unreal.load_asset(c)
    R['cues'][c] = dict(props(cue, ['volume_multiplier', 'pitch_multiplier', 'sound_class_object', 'attenuation_settings',
                                    'concurrency_set', 'override_attenuation', 'virtualization_mode']),
                        graph=walk(cue.get_editor_property('first_node')))
    try:
        R['cues'][c]['uecp_summary'] = bridge('audio', 'get_sound_cue_summary', sound_cue_path=c)
    except Exception as e:  # noqa: BLE001
        R['errors'].append('summary %s' % e)

reg = unreal.AssetRegistryHelpers.get_asset_registry()
for folder in ('Sand', 'Stone', 'Metal'):
    for a in reg.get_assets_by_path(BASE + folder, recursive=False):
        if str(a.asset_class_path.asset_name) != 'SoundWave':
            continue
        w = a.get_asset()
        R['waves'][str(a.package_name)] = props(w, ['volume', 'pitch', 'sound_class_object', 'compression_quality',
                                                    'loading_behavior', 'virtualization_mode', 'duration',
                                                    'sample_rate', 'num_channels', 'sound_asset_compression_type',
                                                    'looping'])

for action in ('add_sound_node', 'connect_sound_nodes', 'set_pin_default', 'get_sound_cue_summary'):
    for cat in ('audio', 'blueprint'):
        try:
            R['docs'][cat + '/' + action] = unreal.UECPScriptBridge.action_docs(cat, action)[:2500]
        except Exception as e:  # noqa: BLE001
            R['docs'][cat + '/' + action] = 'ERR ' + str(e)[:100]

# How cannon BPs hold the medium cue references: every input pin whose default mentions a medium cue.
inv = json.load(open('D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout_impacts/inventory.json'))
bps = sorted({u['bp'] for u in inv['uses'] if isinstance(u.get('sound'), str) and 'MediumCaliber_' in u['sound']
              and u['role'] != 'dep'})
for bp in bps:
    try:
        skel = bridge('blueprint', 'get_blueprint_skeleton', blueprint_path=bp)
        hits = []
        for g in [g['name'] for g in skel.get('graphs', []) if g.get('type') in ('function', 'event_graph')]:
            graph = bridge('blueprint', 'get_blueprint_graph', blueprint_path=bp, graph_name=g, detail='full',
                           include_unconnected_pins=True)
            for n in graph.get('nodes', []) or []:
                for p in n.get('pins', []):
                    dv = str(p.get('default') or '')
                    if 'MediumCaliber_' in dv and p.get('direction') == 'input':
                        hits.append(dict(graph=g, node=n['id'], title=n.get('title'), pin=p['name'],
                                         type=p.get('type'), connected=bool(p.get('connected_to')),
                                         default=dv[:400]))
        R['bps'][bp] = dict(parent=skel.get('parent_class'), hits=hits)
    except Exception as e:  # noqa: BLE001
        R['errors'].append('bp %s %s' % (bp, str(e)[:200]))

da = unreal.load_asset('/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers/DA_FarLaunchAudio')
layers = da.get_editor_property('far_layers_by_impact_sound')
for k in layers.keys():
    if 'MediumCali' in k.get_name():
        v = layers[k]
        R['far'][k.get_path_name()] = dict(far=v.get_editor_property('far_sound').get_path_name(),
                                          size=str(v.get_editor_property('size_class')))
R['far_total'] = len(layers)
with open(OUT, 'w') as f:
    json.dump(R, f, indent=1)
unreal.log_warning('MI_INSPECT done bps=%d errors=%d' % (len(R['bps']), len(R['errors'])))
