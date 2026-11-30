"""Review fixes (WRITES): MP40 near Random (4th slot had weight 0 under without-replacement -> give it MP40_1, weight 1)
and UT_SoundRange emitter timings matched to the real weapon data (burst shots = BurstCooldown, pause = BaseCooldown,
reload folded into the pause). Headless -run=pythonscript -nullrhi (the map copy has bake-WPO-collision off)."""
import json
import unreal
OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/fix_round2.json'
R = {'errors': []}
CUE = '/Game/RTS_Survival/Sounds/WeaponSounds/LongRangeDemo/S_LR_MP40'
MAP = '/Game/RTS_Survival/Maps/UnitTests/UT_SoundRange'
# weapon -> shots per burst, interval inside burst, pause between bursts (emitter jitters the pause x0.75-1.3)
TIMING = {'Kar98': (1, 0.1, 3.0), 'MP40': (6, 0.1, 1.4), 'TankMG': (13, 0.1, 3.0), 'PzII20mm': (5, 0.25, 2.5),
          'T34': (1, 0.1, 7.9), 'Tiger88': (1, 0.1, 9.0)}
try:
    cue = unreal.load_asset(CUE)
    cf = cue.get_editor_property('first_node')
    near_rand = list(list(cf.get_editor_property('child_nodes'))[1].get_editor_property('child_nodes'))[0]
    players = list(near_rand.get_editor_property('child_nodes'))
    players[3].set_editor_property('sound_wave', unreal.load_asset(
        '/Game/RTS_Survival/Sounds/WeaponSounds/SmallArms/Rifles/German/MP40/MP40_1'))
    near_rand.set_editor_property('weights', [1.0, 1.0, 1.0, 1.0])
    R['mp40_near'] = dict(weights=list(near_rand.get_editor_property('weights')),
                          waves=[p.get_editor_property('sound_wave').get_name() for p in players],
                          wo_repl=near_rand.get_editor_property('randomize_without_replacement'))
    R['mp40_saved'] = unreal.EditorAssetLibrary.save_asset(CUE, only_if_is_dirty=False)
except Exception as e:  # noqa: BLE001
    R['errors'].append('mp40 ' + str(e))
try:
    unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    world = unreal.EditorLevelLibrary.get_editor_world()
    land = [a for a in unreal.EditorLevelLibrary.get_all_level_actors() if a.get_class().get_name() == 'Landscape'][0]
    if land.get_editor_property('bake_material_position_offset_into_collision'):
        raise RuntimeError('bake WPO flag is on; refusing a -nullrhi save')
    changed = []
    for a in unreal.EditorLevelLibrary.get_all_level_actors():
        if 'SoundRangeEmitter' not in a.get_class().get_name():
            continue
        new = a.get_editor_property('NewSound').get_name()
        key = {'S_LR_Kar98': 'Kar98', 'S_LR_MP40': 'MP40', 'S_LR_TankMG': 'TankMG', 'S_LR_PzII_20mm': 'PzII20mm',
               'S_LR_T34_76': 'T34', 'S_LR_Tiger88': 'Tiger88'}[new]
        shots, interval, pause = TIMING[key]
        a.set_editor_property('ShotsPerBurst', shots)
        a.set_editor_property('ShotInterval', interval)
        a.set_editor_property('BurstPause', pause)
        changed.append((a.get_actor_label(), shots, interval, pause))
    R['emitters'] = changed
    unreal.SystemLibrary.execute_console_command(world, 'RebuildNavigation')
    R['map_saved'] = unreal.EditorLoadingAndSavingUtils.save_map(world, MAP)
except Exception as e:  # noqa: BLE001
    R['errors'].append('map ' + str(e))
json.dump(R, open(OUT, 'w'), indent=1, default=str)
print('LR_FIX2 done', len(R['errors']))
