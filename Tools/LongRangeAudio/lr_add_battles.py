"""UT_SoundRange: add three live battles at different distances from the camera start (WRITES the test map).

Throwaway FULL editor (landscape map save), from PowerShell:
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject -ExecutePythonScript=<this> -unattended -nosplash
      -DisablePlugins=Fab -NoLiveCoding
Zones (opposing lines ~35 m apart = inside direct-fire range, so they fight as soon as the game starts):
  Infantry  ~70 m E   : 4 German squads vs Mosin x2, PTRS, Maxim
  Tanks     ~180 m N  : Tiger E, Panther G, Pz IV G, Pz II F, JgPz IV/70 vs T-34/85, T-34/76 x2, IS-2, SU-85
  Heavy+art ~250 m SE : Tiger II, Brummbaer, Jagdpanther + 8 cm mortar, leFH vs KV-1E, SU-100, ZiS-3 + 120 mm mortar,
                        M1938 howitzer (artillery behind its own line, within range of the other line)
Also switches every BP_SoundRangeEmitter station off (ke * Solo All turns them back on). Idempotent: actors in the
"Battles" outliner folder are replaced. Report: Saved/LongRangeAudio/rollout/battles.json
"""
import json

import unreal

MAP = '/Game/RTS_Survival/Maps/UnitTests/UT_SoundRange'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout/battles.json'
B = '/Game/RTS_Survival/Blueprints/'
GV = B + 'GroundVehicles/TrackBasedVehicle/'
CX, CY = -2600.0, -1701.0  # camera / player start of UT_SoundRange
R = {'placed': [], 'errors': [], 'emitters_off': 0}

GER = {
    'jager': B + 'Squads/Ger/Barracks_Infantry/JagerTrupp/Squad_Ger_JagerTrupp',
    'lmg': B + 'Squads/Ger/Barracks_Infantry/LMGSquad/Squad_Ger_LMG',
    'grenadiers': B + 'Squads/Ger/T2/PanzerGrenadiers/Squad_Ger_PanzerGrenadiers',
    'tiger': GV + 'Ger_Heavy/Tiger/Ger_Vehicle_TigerE',
    'panther': GV + 'Ger_Heavy/PantherG/Ger_Vehicle_PantherG',
    'pz4': GV + 'Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G',
    'pz2': GV + 'Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F',
    'jgpz4': GV + 'Ger_Medium/JagdPanzerIV70/Ger_Vehicle_JagdPanzerIV70',
    'tiger2': GV + 'Ger_Heavy/TigerII/Ger_Vehicle_TigerII',
    'brummbar': GV + 'Ger_Medium/Brumbar/Ger_Vehicle_Brummbar',
    'jagdpanther': GV + 'Ger_Heavy/JagdPanther/Ger_Vehicle_JagdPanther',
    'mortar80': B + 'Squads/TeamWeapons/WheeledMortar/Ger_SquadTW_80mmMortar',
    'lefh': B + 'Squads/TeamWeapons/LefhHowitzer/Ger_SquadTW_Lefh',
}
SOV = {
    'mosin': B + 'Squads/Rus/Rus_Squad_Mosin_Soviet',
    'ptrs': B + 'Squads/Rus/Rus_Squad_PTRS_Soviet',
    'maxim': B + 'Squads/TeamWeapons/Soviet/MaximMG/Rus_TWSquad_Maxim_Soviet',
    't3485': GV + 'Rus_Medium/T34/Rus_Vehicle_T3485_Soviet',
    't3476': GV + 'Rus_Medium/T34/Rus_Vehicle_T3476_Soviet',
    'is2': GV + 'Rus_Heavy/IS-1And-2/Rus_Vehicle_IS-2_Soviet',
    'su85': GV + 'Rus_Medium/SU85/Rus_Vehicle_Su85_Soviet',
    'kv1': GV + 'Rus_Heavy/KV1/Rus_Vehicle_KV-1E_Soviet',
    'su100': GV + 'Rus_Medium/Su100/Rus_Vehicle_Su100_Soviet',
    'zis3': B + 'Squads/TeamWeapons/Soviet/Zis_76MM/Rus_TWSquad_Zis3_76_Soviet',
    'mortar120': B + 'Squads/TeamWeapons/Soviet/120Mortar/Rus_SquadTW_120mmMortar_Soviet',
    'm1938': B + 'Squads/TeamWeapons/Soviet/SovietHowitzer/Rus_SquadTW_M1938_Soviet',
}


def ground(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    t = hit.to_tuple() if hit is not None else None
    return float(t[4].z) if t and t[0] else 150.0


def owner_of(a):
    for comp in a.get_components_by_class(unreal.ActorComponent):
        try:
            return comp.get_editor_property('owning_player')
        except Exception:  # noqa: BLE001
            continue
    return None


def spawn(world, path, x, y, yaw, zone):
    cls = unreal.load_class(None, path + '.' + path.rsplit('/', 1)[1] + '_C')
    if cls is None:
        R['errors'].append('no class ' + path)
        return
    a = unreal.EditorLevelLibrary.spawn_actor_from_class(cls, unreal.Vector(x, y, ground(world, x, y) + 50),
                                                         unreal.Rotator(0, 0, yaw))
    if a is None:
        R['errors'].append('spawn failed ' + path)
        return
    a.set_folder_path('Battles/' + zone)
    R['placed'].append(dict(zone=zone, unit=path.rsplit('/', 1)[1], x=round(x), y=round(y), owner=owner_of(a)))


def line_y(world, zone, keys, table, x0, y, yaw, step):
    """Units side by side along x at height y."""
    for i, k in enumerate(keys):
        spawn(world, table[k], x0 + (i - (len(keys) - 1) / 2.0) * step, y, yaw, zone)


def line_x(world, zone, keys, table, x, y0, yaw, step):
    """Units side by side along y at x."""
    for i, k in enumerate(keys):
        spawn(world, table[k], x, y0 + (i - (len(keys) - 1) / 2.0) * step, yaw, zone)


def run():
    unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    world = unreal.EditorLevelLibrary.get_editor_world()
    for a in unreal.EditorLevelLibrary.get_all_level_actors():
        if str(a.get_folder_path()).startswith('Battles'):
            unreal.EditorLevelLibrary.destroy_actor(a)
        elif 'SoundRangeEmitter' in a.get_class().get_name():
            a.set_editor_property('bEnabled', False)
            R['emitters_off'] += 1
    # 1 infantry firefight, ~70 m east: Germans south (face north), Soviets north (face south)
    x1, y1 = CX + 7000, CY - 500
    line_y(world, 'Infantry', ['jager', 'lmg', 'grenadiers', 'jager'], GER, x1, y1 - 1600, 90, 1600)
    line_y(world, 'Infantry', ['mosin', 'maxim', 'ptrs', 'mosin'], SOV, x1, y1 + 1600, 270, 1600)
    # 2 tank battle, ~180 m north
    x2, y2 = CX - 6000, CY + 17000
    line_y(world, 'Tanks', ['pz2', 'pz4', 'tiger', 'panther', 'jgpz4'], GER, x2, y2 - 1750, 90, 2000)
    line_y(world, 'Tanks', ['t3476', 't3485', 'is2', 'su85', 't3476'], SOV, x2, y2 + 1750, 270, 2000)
    # 3 heavy guns + artillery, ~250 m south-east; lines along y, Germans west (face east), Soviets east
    x3, y3 = CX + 17000, CY - 18000
    line_x(world, 'HeavyArtillery', ['brummbar', 'tiger2', 'jagdpanther'], GER, x3 - 1750, y3, 0, 2400)
    line_x(world, 'HeavyArtillery', ['mortar80', 'lefh'], GER, x3 - 3750, y3, 0, 3000)
    spawn(world, GER['lefh'], x3 - 5250, y3 + 2500, 0, 'HeavyArtillery')
    line_x(world, 'HeavyArtillery', ['kv1', 'zis3', 'su100'], SOV, x3 + 1750, y3, 180, 2400)
    line_x(world, 'HeavyArtillery', ['mortar120', 'mortar120'], SOV, x3 + 3750, y3, 180, 3000)
    spawn(world, SOV['m1938'], x3 + 5250, y3, 180, 'HeavyArtillery')
    unreal.SystemLibrary.execute_console_command(world, 'RebuildNavigation')
    R['saved'] = unreal.EditorLoadingAndSavingUtils.save_map(world, MAP)


try:
    run()
except Exception as e:  # noqa: BLE001
    R['errors'].append('exception %s' % e)
json.dump(R, open(OUT, 'w'), indent=1, default=str)
unreal.log_warning('LR_BATTLES placed=%d errors=%d saved=%s' % (len(R['placed']), len(R['errors']), R.get('saved')))
unreal.SystemLibrary.quit_editor()
