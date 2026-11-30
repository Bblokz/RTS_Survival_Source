"""Finish the two long-range demo edits that were blocked by file locks (another editor had the files open).
Idempotent. Run when no other editor has Ger_Turret_PZ_II_F / S_LR_MP40 loaded, from PowerShell:
  UnrealEditor-Win64-DebugGame-Cmd.exe D:\\UE5Projects\\RTS_Survival\\RTS_Survival.uproject -run=pythonscript
      -script=D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio/lr_finish_pending.py -unattended -nullrhi -DisablePlugins=Fab
1. S_LR_MP40 near Random: 4th player had weight 0 under randomize-without-replacement (can stall the no-repeat cycle)
   -> MP40_1 with weight 1.
2. Ger_Turret_PZ_II_F Make Weapon VFX -> S_LR_PzII_20mm + Att_LR_SmallCaliber_Launch.
Result: Saved/LongRangeAudio/finish_pending.json
"""
import json

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/finish_pending.json'
LR = '/Game/RTS_Survival/Sounds/WeaponSounds/LongRangeDemo/'
R = {'errors': []}

try:
    cue = unreal.load_asset(LR + 'S_LR_MP40')
    cf = cue.get_editor_property('first_node')
    near_rand = list(list(cf.get_editor_property('child_nodes'))[1].get_editor_property('child_nodes'))[0]
    players = list(near_rand.get_editor_property('child_nodes'))
    players[3].set_editor_property('sound_wave', unreal.load_asset(
        '/Game/RTS_Survival/Sounds/WeaponSounds/SmallArms/Rifles/German/MP40/MP40_1'))
    near_rand.set_editor_property('weights', [1.0] * len(players))
    R['mp40_waves'] = [p.get_editor_property('sound_wave').get_name() for p in players]
    R['mp40_saved'] = unreal.EditorAssetLibrary.save_asset(LR + 'S_LR_MP40', only_if_is_dirty=False)
except Exception as e:  # noqa: BLE001
    R['errors'].append('mp40 ' + str(e))

try:
    bp = '/Game/RTS_Survival/Blueprints/Turrets/German/Light/PZII_Turret/Ger_Turret_PZ_II_F'

    def bridge(action, **p):
        d = json.loads(unreal.UECPScriptBridge.dispatch('blueprint', action, json.dumps(p)), strict=False)
        if d.get('ok') is False or d.get('error'):
            raise RuntimeError('%s: %s' % (action, json.dumps(d)[:500]))
        return d

    g = bridge('get_blueprint_graph', blueprint_path=bp, graph_name='EventGraph', search='Make Weapon VFX',
               detail='full', include_unconnected_pins=True)
    hits = [n['id'] for n in g['nodes'] for p in n['pins'] if p['name'] == 'LaunchSound'
            and ('20MM_Auto' in str(p.get('default')) or 'S_LR_PzII_20mm' in str(p.get('default')))]
    if len(hits) != 1:
        raise RuntimeError('expected one 20 mm Make Weapon VFX, found %s' % hits)
    bridge('set_pin_default', blueprint_path=bp, graph_name='EventGraph', node_id=hits[0], pin_name='LaunchSound',
           value=LR + 'S_LR_PzII_20mm.S_LR_PzII_20mm')
    bridge('set_pin_default', blueprint_path=bp, graph_name='EventGraph', node_id=hits[0],
           pin_name='LaunchAttenuation', value=LR + 'Att_LR_SmallCaliber_Launch.Att_LR_SmallCaliber_Launch')
    c = bridge('compile_blueprint', blueprint_path=bp)
    R['pz2_compile_errors'] = c.get('error_count')
    R['pz2_saved'] = unreal.EditorAssetLibrary.save_asset(bp, only_if_is_dirty=False) if not c.get('error_count') else False
except Exception as e:  # noqa: BLE001
    R['errors'].append('pz2 ' + str(e))

json.dump(R, open(OUT, 'w'), indent=1, default=str)
unreal.log_warning('LR_FINISH %s' % json.dumps(R))
