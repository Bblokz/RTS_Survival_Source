"""Throwaway-editor PIE test of the counterattack heavy wave (DA_Intro_SovietCounterattackHeavyWave). 2026-11-26.

    UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject
      -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/GerMissions/Ger_IntroMission
      -ExecCmds="py <this file>" -unattended -nosplash -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
    env HEAVYWAVE_OUT = result json path

Uses BP_IntroTest_StartAtCounterattack (spawned in the editor world, never saved) with bSkipCounterattackPreparation,
then SpawnHeavyWaveNow once the waves run. Checks: the heavy wave is scheduled at half the Survive countdown; the
group spawns with the difficulty's counts (KV-1 L-11 and IS-1 classes, IS-1 in the middle of the front row, Mosin
escorts); the IS-1 gets its minimap icon; the shot plays and gives the view back; both info takeovers are queued and
the announcer line plays after they are closed; the group attack-moves; the icon goes when the IS-1 dies.
"""
import json
import os
import time

import unreal

OUT = os.environ.get('HEAVYWAVE_OUT', 'D:/UE5Projects/RTS_Survival/Saved/IntroMission/heavy_wave_result.json')
COUNTER_DA = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/IntroMission/DA_Intro_SovietCounterattack'
TESTER = '/Game/RTS_Survival/Maps/GerMissions/Ger_IntroMission/BP_IntroTest_StartAtCounterattack'
COUNTER = 'Mission_Intro_SovietCounterattack_C'
S = {'wall0': time.time(), 'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'checks': {}, 'closed': 0}


def wall():
    return time.time() - S['wall0']


def log(message):
    S['log'].append(f"{wall():7.1f} {message}")
    unreal.log_warning('HEAVYWAVE ' + message)


def check(name, ok, detail=''):
    S['checks'][name] = {'ok': bool(ok), 'detail': str(detail)}
    log(f"CHECK {name}: {'PASS' if ok else 'FAIL'} {detail}")


def finish():
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    passed = sum(1 for c in S['checks'].values() if c['ok'])
    json.dump({'passed': passed, 'total': len(S['checks']), 'checks': S['checks'], 'log': S['log']},
              open(OUT, 'w'), indent=1)
    log(f'RESULT {passed}/{len(S["checks"])}')
    S['phase'] = 'done'
    unreal.SystemLibrary.quit_editor()


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def counterattack(world):
    for obj in unreal.ObjectIterator(unreal.MissionBase):
        if obj.get_class().get_name() == COUNTER and obj.get_world() == world:
            return obj
    return None


def open_takeovers(world):
    return [p for p in unreal.ObjectIterator(unreal.W_InfoTakeover) if p.get_world() == world and p.is_in_viewport()]


def close_takeovers(world, record=False):
    for panel in open_takeovers(world):
        name = panel.get_class().get_name()
        panel.call_method('HandleUnderstoodClicked')
        if record:
            S['closed'] += 1
            S.setdefault('closed_names', []).append(name)
        log('closed takeover ' + name)


def xy(actor):
    loc = actor.get_actor_location()
    return (loc.x, loc.y)


def tick(delta):
    S['t'] += delta
    phase = S['phase']
    elapsed = S['t'] - S['mark']
    world = game_world()
    if phase == 'wait_load':
        if S['t'] < 15.0:
            return
        # 2026-12-04 (owner): the Intro is won once the counterattack's last Soviet is dead.
        settings = unreal.load_asset(COUNTER_DA)
        settings.set_editor_property('trigger_victory_on_complete', True)
        saved = unreal.EditorAssetLibrary.save_loaded_asset(settings, only_if_is_dirty=False)
        check('victory_flag_saved', saved and settings.get_editor_property('trigger_victory_on_complete'),
              f"saved {saved}, delay {settings.get_editor_property('victory_delay_seconds')}")
        # -nullrhi has no level viewport (EditorActorSubsystem placement divides by its zero size), so no test-start
        # actor: as counterattack_headless_test.py, the manager keeps only the counterattack, without its trigger.
        editor_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        manager = [a for a in unreal.GameplayStatics.get_all_actors_of_class(editor_world, unreal.Actor)
                   if a.get_class().get_name() == 'BP_MissionManager_C'][0]
        found = [mi for mi in manager.get_editor_property('missions')
                 if mi is not None and mi.get_class().get_name() == COUNTER][0]
        found.set_editor_property('mission_trigger', None)
        manager.set_editor_property('missions', [found])
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        S['phase'], S['mark'] = 'wait_pie', S['t']
        return
    if phase == 'wait_pie':
        if world is not None and elapsed > 8.0:
            pc = unreal.GameplayStatics.get_player_controller(world, 0)
            if pc is not None:
                pc.call_method('ClickedStartGameButton')
                S['phase'], S['mark'] = 'wait_waves', S['t']
        elif elapsed > 150.0:
            check('pie_started', False)
            finish()
        return
    if world is None:
        return
    m = counterattack(world)
    if phase == 'wait_waves':
        close_takeovers(world)
        if m is not None and m.get_phase() == 0 and 'skipped' not in S and elapsed > 3.0:
            S['skipped'] = True
            m.skip_preparation()
        if m is not None and m.get_phase() == 1:
            delay = m.get_heavy_wave_spawn_delay_seconds()
            check('heavy_wave_scheduled_mid_survive', delay > 0.0, f'{delay:.0f} s after the first wave')
            S['delay'] = delay
            m.spawn_heavy_wave_now()
            S['phase'], S['mark'] = 'wait_group', S['t']
        elif elapsed > 120.0:
            check('waves_started', False, m.get_phase() if m else None)
            finish()
        return
    if phase == 'wait_group':
        units = m.get_heavy_wave_units()
        shot = m.get_is_heavy_wave_cinematic_playing()
        if shot and 'shot_seen' not in S:
            S['shot_seen'] = wall()
            pc = unreal.GameplayStatics.get_player_controller(world, 0)
            check('view_on_shot_camera', pc.get_view_target().get_class().get_name() == 'CameraActor',
                  pc.get_view_target().get_class().get_name())
        if m.get_heavy_wave_priority_tank() is not None and len(units) >= 5:
            names = [u.get_class().get_name() for u in units]
            log('units in slot order: ' + str(names))
            tanks = [n for n in names if 'Rus_Vehicle' in n]
            squads = [n for n in names if 'Rus_Vehicle' not in n]
            check('tank_classes', all(n in ('Rus_Vehicle_KV-1_L11_C', 'Rus_Vehicle_IS-1_C') for n in tanks)
                  and tanks.count('Rus_Vehicle_IS-1_C') == 1, tanks)
            check('is1_in_middle', tanks and tanks[len(tanks) // 2] == 'Rus_Vehicle_IS-1_C', tanks)
            check('four_escort_squads', len(squads) == 4, squads)
            check('priority_icon_added', str(m.get_heavy_wave_priority_icon_id()) != 'None',
                  m.get_heavy_wave_priority_icon_id())
            S['start_xy'] = {u.get_name(): xy(u) for u in units if 'Rus_Vehicle' in u.get_class().get_name()}
            # 2026-12-04: escorts on the row ends spawned off the navmesh and never moved. Remember each escort's
            # soldiers (squad units of the AI player within 6 m of the squad's spawn point).
            soldiers = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.SquadUnit)]
            S['escort_soldiers'] = []
            for u in units:
                if 'Rus_Vehicle' in u.get_class().get_name():
                    continue
                c = xy(u)
                mine = [(a, xy(a)) for a in soldiers
                        if ((xy(a)[0] - c[0]) ** 2 + (xy(a)[1] - c[1]) ** 2) ** 0.5 < 600.0]
                S['escort_soldiers'].append((u.get_name(), c, mine))
                log(f'escort {u.get_name()} at {round(c[0])},{round(c[1])} with {len(mine)} soldiers')
            # The first wave's centre group spawns at the same moment at the +Y edge (15500, 23900).
            centre = (15500.0, 23900.0)
            ground = soldiers + list(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.TankMaster))
            S['centre_units'] = [(a, xy(a)) for a in ground
                                 if ((xy(a)[0] - centre[0]) ** 2 + (xy(a)[1] - centre[1]) ** 2) ** 0.5 < 4000.0]
            log(f"centre spawn: {len(S['centre_units'])} soldiers/vehicles: "
                + str([(a.get_class().get_name(), round(p[0]), round(p[1])) for a, p in S['centre_units']]))
            # User 2026-11-27: from the middle of the east edge on the EastFade road, well inside the edge blocker.
            spots = [xy(u) for u in units]
            near = [p for p in spots if ((p[0] - 21000) ** 2 + (p[1] + 1000) ** 2) ** 0.5 < 2500.0]
            check('spawned_at_east_edge_road', len(near) == len(spots), [(round(p[0]), round(p[1])) for p in spots])
            check('clear_of_edge_blocker', all(p[0] < 24175 - 2000 for p in spots),
                  max(round(p[0]) for p in spots))
            S['phase'], S['mark'] = 'shot', S['t']
        elif elapsed > 90.0:
            check('group_spawned', False, f'{len(units)} units, priority {m.get_heavy_wave_priority_tank()}')
            finish()
        return
    if phase == 'shot':
        if not m.get_is_heavy_wave_cinematic_playing() and m.get_heavy_wave_cinematic_result() > 0:
            check('shot_played_and_ended', 'shot_seen' in S, f'result {m.get_heavy_wave_cinematic_result() - 1}')
            pc = unreal.GameplayStatics.get_player_controller(world, 0)
            view = pc.get_view_target().get_class().get_name()
            check('view_back_to_player', view != 'CameraActor', view)
            check('two_info_takeovers_queued', m.get_heavy_wave_queued_info_takeovers() == 2,
                  m.get_heavy_wave_queued_info_takeovers())
            check('line_waits_for_takeovers', not m.get_has_heavy_wave_voice_line_played())
            S['phase'], S['mark'] = 'takeovers', S['t']
        elif elapsed > 30.0:
            check('shot_played_and_ended', False, f"seen {'shot_seen' in S}, result {m.get_heavy_wave_cinematic_result()}")
            S['phase'], S['mark'] = 'takeovers', S['t']
        return
    if phase == 'takeovers':
        if elapsed > 1.0:
            close_takeovers(world, record=True)
        if S['closed'] >= 2 and not open_takeovers(world):
            S['phase'], S['mark'] = 'line', S['t']
        elif elapsed > 60.0:
            check('both_takeovers_opened', False, S.get('closed_names'))
            S['phase'], S['mark'] = 'line', S['t']
        return
    if phase == 'line':
        if m.get_has_heavy_wave_voice_line_played():
            check('both_takeovers_opened', S['closed'] >= 2, S.get('closed_names'))
            check('line_after_takeovers', True)
            S['phase'], S['mark'] = 'move', S['t']
        elif elapsed > 10.0:
            check('line_after_takeovers', False, 'not played 10 s after the takeovers closed')
            S['phase'], S['mark'] = 'move', S['t']
        return
    if phase == 'move':
        if elapsed < 40.0:
            return
        moved = []
        for u in m.get_heavy_wave_units():
            start = S['start_xy'].get(u.get_name())
            if start:
                now = xy(u)
                moved.append(((now[0] - start[0]) ** 2 + (now[1] - start[1]) ** 2) ** 0.5)
        check('group_attack_moves', moved and max(moved) > 500.0, [round(d) for d in moved])
        escort_moves = []
        for name, start, mine in S.get('escort_soldiers', []):
            alive = [(a, p) for a, p in mine if a is not None and unreal.SystemLibrary.is_valid(a)]
            dists = sorted(((xy(a)[0] - p[0]) ** 2 + (xy(a)[1] - p[1]) ** 2) ** 0.5 for a, p in alive)
            escort_moves.append((name, round(start[0]), round(start[1]), round(dists[len(dists) // 2]) if dists else -1))
        centre_moves = []
        for a, p in S.get('centre_units', []):
            if a is None or not unreal.SystemLibrary.is_valid(a):
                continue
            now = xy(a)
            centre_moves.append((a.get_class().get_name(), round(p[0]), round(p[1]),
                                 round(((now[0] - p[0]) ** 2 + (now[1] - p[1]) ** 2) ** 0.5)))
        stuck = [m for m in centre_moves if m[3] <= 500]
        check('centre_wave_all_move', len(centre_moves) > 0 and not stuck,
              f'{len(centre_moves)} units, stuck {stuck}')
        check('every_escort_moves', len(escort_moves) == 4 and all(d > 500 for *_, d in escort_moves),
              escort_moves)
        tank = m.get_heavy_wave_priority_tank()
        unreal.GameplayStatics.apply_damage(tank, 1.0e7, None, None, unreal.DamageType)
        S['phase'], S['mark'] = 'icon_gone', S['t']
        return
    if phase == 'icon_gone' and elapsed > 3.0:
        check('icon_removed_on_death', str(m.get_heavy_wave_priority_icon_id()) == 'None',
              m.get_heavy_wave_priority_icon_id())
        finish()


def guarded(delta):
    if S['phase'] == 'done':
        return
    try:
        tick(delta)
    except Exception as exc:  # noqa: BLE001
        import traceback
        log('EXCEPTION ' + traceback.format_exc())
        check('no_exception', False, str(exc))
        finish()


unreal.register_slate_post_tick_callback(guarded)
log('heavy wave test loaded')
