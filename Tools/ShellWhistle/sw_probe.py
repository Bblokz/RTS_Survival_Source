"""Read-only probe for the descent cue swap. Headless:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
Writes Saved/ShellWhistle/probe.json: the current cue's node tree + settings, and every blueprint graph pin / CDO
property holding Artillery_Descent in the 7 howitzer blueprints."""
import json
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/ShellWhistle/probe.json'
CUE = '/Game/RTS_Survival/Sounds/WeaponSounds/Artillery/Descent/Artillery_Descent'
BPS = [
    '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Turrets/RTS_BP_EmbTurret_GerPit_LeFH18',
    '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Turrets/RTS_BP_EmbTurret_GerPit_SFH18',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/Pit/RTS_BP_EmbTurret_B4Pit',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/Pit/RTS_BP_EmbTurret_B4Pit_Concrete',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/ML20_152MM/Pit/RTS_BP_EmbTurret_ML20Pit',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/ML20_152MM/Pit/RTS_BP_EmbTurret_ML20Pit_Concrete',
    '/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/LeFH_105mm/RTS_BP_EmbTurret_LeFH_105mm',
]
rep = {'errors': []}


def tree(node):
    if node is None:
        return None
    out = {'class': node.get_class().get_name()}
    for k in ('sound_wave', 'pitch_min', 'pitch_max', 'volume_min', 'volume_max', 'weights', 'b_randomize_without_replacement',
              'b_looping'):
        try:
            v = node.get_editor_property(k)
            out[k] = v.get_path_name() if hasattr(v, 'get_path_name') else (list(v) if isinstance(v, unreal.Array) else v)
        except Exception:  # noqa: BLE001
            pass
    out['children'] = [tree(c) for c in node.get_editor_property('child_nodes')]
    return out


def bridge(category, action, **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    return json.loads(raw, strict=False)


try:
    cue = unreal.load_asset(CUE)
    rep['cue'] = dict(duration=cue.get_editor_property('duration'), volume=cue.get_editor_property('volume_multiplier'),
                      pitch=cue.get_editor_property('pitch_multiplier'),
                      sound_class=str(cue.get_editor_property('sound_class_object')),
                      attenuation=str(cue.get_editor_property('attenuation_settings')),
                      concurrency=str(cue.get_editor_property('concurrency_set')),
                      tree=tree(cue.get_editor_property('first_node')))
    try:
        rep['bridge_actions'] = bridge('system', 'list_actions')
    except Exception as e:  # noqa: BLE001
        rep['bridge_actions'] = 'n/a: %s' % e
    rep['bps'] = {}
    for bp in BPS:
        hits = []
        try:
            for gname in ('EventGraph', 'ConstructionScript'):
                g = bridge('blueprint', 'get_blueprint_graph', blueprint_path=bp, graph_name=gname, detail='full',
                           include_unconnected_pins=True)
                for node in g.get('nodes', []) if isinstance(g, dict) else []:
                    for pin in node.get('pins', []):
                        val = str(pin.get('default_value') or pin.get('default') or '')
                        if 'Descent' in val or 'Descent' in str(pin.get('name')):
                            hits.append(dict(graph=gname, node=node.get('id') or node.get('node_id'),
                                             title=node.get('title') or node.get('name'), pin=pin.get('name'), value=val[:600]))
        except Exception as e:  # noqa: BLE001
            hits.append('graph error %s' % e)
        rep['bps'][bp.split('/')[-1]] = hits
except Exception as e:  # noqa: BLE001
    rep['errors'].append(str(e))
json.dump(rep, open(OUT, 'w'), indent=1, default=str)
unreal.log_warning('SW_PROBE done')
