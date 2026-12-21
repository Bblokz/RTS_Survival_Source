"""Fresh-process read-back of sw_build_ue.py: cue trees, wave durations/sample rates and the 7 DescentSound pins.
Writes Saved/ShellWhistle/verify.json. Run like sw_build_ue.py."""
import json
import unreal

D = '/Game/RTS_Survival/Sounds/WeaponSounds/Artillery/Descent/'
EXPECT = {
    'RTS_BP_EmbTurret_GerPit_LeFH18': ('/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Turrets/', 'Light'),
    'RTS_BP_EmbTurret_LeFH_105mm': ('/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/LeFH_105mm/', 'Light'),
    'RTS_BP_EmbTurret_GerPit_SFH18': ('/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Turrets/', 'Medium'),
    'RTS_BP_EmbTurret_ML20Pit': ('/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/ML20_152MM/Pit/', 'Medium'),
    'RTS_BP_EmbTurret_ML20Pit_Concrete': ('/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/ML20_152MM/Pit/', 'Medium'),
    'RTS_BP_EmbTurret_B4Pit': ('/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/Pit/', 'Heavy'),
    'RTS_BP_EmbTurret_B4Pit_Concrete': ('/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/Pit/', 'Heavy'),
}
rep = {'cues': {}, 'pins': {}, 'fail': []}
for cal, n in (('Light', 7), ('Medium', 4), ('Heavy', 3)):
    cue = unreal.load_asset(D + cal + '/Cue_ShellDescent_' + cal)
    first = cue.get_editor_property('first_node')
    kids = [c.get_editor_property('sound_wave') for c in first.get_editor_property('child_nodes')]
    rep['cues'][cal] = dict(node=first.get_class().get_name(), volume=cue.get_editor_property('volume_multiplier'),
                           duration=cue.get_editor_property('duration'),
                           weights=list(first.get_editor_property('weights')),
                           waves=[(w.get_name(), round(w.get_editor_property('duration'), 3),
                                   w.get_editor_property('sample_rate')) for w in kids])
    if len(kids) != n or any(w is None for w in kids):
        rep['fail'].append('%s has %d waves' % (cal, len(kids)))
for bp, (folder, cal) in EXPECT.items():
    g = json.loads(unreal.UECPScriptBridge.dispatch('blueprint', 'get_blueprint_graph', json.dumps(dict(
        blueprint_path=folder + bp, graph_name='EventGraph', detail='full', include_unconnected_pins=True))), strict=False)
    vals = [str(p.get('default_value') or p.get('default') or '') for nd in g.get('nodes', []) for p in nd.get('pins', [])
            if p.get('name') == 'DescentSound']
    rep['pins'][bp] = vals
    if vals != ['%sCue_ShellDescent_%s.Cue_ShellDescent_%s' % (D + cal + '/', cal, cal)]:
        rep['fail'].append('%s pin %s' % (bp, vals))
json.dump(rep, open('D:/UE5Projects/RTS_Survival/Saved/ShellWhistle/verify.json', 'w'), indent=1, default=str)
