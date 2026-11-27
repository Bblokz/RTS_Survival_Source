"""Throwaway-editor PIE test of BP_IntroTest_StartAtCounterattack (AMissionTestStartAtStage) on Ger_IntroMission.
2026-11-26.

    UnrealEditor.exe RTS_Survival.uproject
      -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/GerMissions/Ger_IntroMission
      -ExecCmds="py <this file>" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
    env TESTSTART_OUT = result json path

The actor is spawned in the editor world before PIE (the map is never saved). Checks: the test start applied, the
counterattack runs its prepare countdown, the HQ stands at the base-building spot, the 12 vehicles of the faction
spawned, every Soviet tank and soldier is gone (also once the countdown shows), the radixite gate is wrecked.
"""
import json
import os
import time

import unreal

OUT = os.environ.get('TESTSTART_OUT', 'D:/UE5Projects/RTS_Survival/Saved/IntroMission/test_start_result.json')
TESTER = '/Game/RTS_Survival/Maps/GerMissions/Ger_IntroMission/BP_IntroTest_StartAtCounterattack'
COUNTER = 'Mission_Intro_SovietCounterattack_C'
HQ_SPOT = (1450.0, 300.0)
GATE_SPOT = (630.0, -4252.0)
S = {'wall0': time.time(), 'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'checks': {}}


def wall():
    return time.time() - S['wall0']


def log(message):
    S['log'].append(f"{wall():7.1f} {message}")
    unreal.log_warning('TESTSTART ' + message)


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


def d2(a, b):
    return ((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2) ** 0.5


def xy(actor):
    loc = actor.get_actor_location()
    return (loc.x, loc.y)


def counterattack(world):
    for obj in unreal.ObjectIterator(unreal.MissionBase):
        if obj.get_class().get_name() == COUNTER and obj.get_world() == world:
            return obj
    return None


def tester(world):
    found = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MissionTestStartAtStage)]
    return found[0] if found else None


def timer_text(world):
    for widget in unreal.ObjectIterator(unreal.W_MissionTimer):
        if widget.get_world() == world and widget.is_in_viewport():
            label = widget.get_editor_property('m_timer_text')
            return str(label.get_text()) if label else ''
    return None


def close_takeovers(world):
    for panel in unreal.ObjectIterator(unreal.W_InfoTakeover):
        if panel.get_world() == world and panel.is_in_viewport():
            panel.call_method('HandleUnderstoodClicked')
            log('closed takeover ' + panel.get_class().get_name())


def enemy_units(world):
    enemies = []
    for cls in (unreal.TankMaster, unreal.SquadUnit):
        for actor in unreal.GameplayStatics.get_all_actors_of_class(world, cls):
            component = actor.get_component_by_class(unreal.RTSComponent)
            if component is not None and component.get_owning_player() != 1:
                enemies.append(actor.get_class().get_name())
    return enemies


def tick(delta):
    S['t'] += delta
    phase = S['phase']
    elapsed = S['t'] - S['mark']
    world = game_world()
    if phase == 'wait_load':
        if S['t'] < 15.0:
            return
        editor_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        cls = unreal.load_class(None, TESTER + '.BP_IntroTest_StartAtCounterattack_C')
        actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(
            cls, unreal.Vector(0, 0, 1000))
        check('tester_spawned_in_editor_world', actor is not None, editor_world.get_name())
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        S['phase'], S['mark'] = 'wait_pie', S['t']
        return
    if phase == 'wait_pie':
        if world is not None and elapsed > 8.0:
            pc = unreal.GameplayStatics.get_player_controller(world, 0)
            if pc is not None:
                pc.call_method('ClickedStartGameButton')
                log('PIE up, start clicked')
                S['phase'], S['mark'] = 'wait_mission', S['t']
        elif elapsed > 150.0:
            check('pie_started', False)
            finish()
        return
    if world is None:
        return
    close_takeovers(world)
    m = counterattack(world)
    t = tester(world)
    if phase == 'wait_mission':
        if t is not None and t.get_has_applied():
            S['applied_wall'] = wall()
            check('test_start_applied', True)
            check('targets_and_gate_killed', t.get_killed_actor_count() >= 8,
                  f'{t.get_killed_actor_count()} killed (7 base targets + gate expected)')
            check('enemy_units_removed', t.get_removed_enemy_unit_count() > 0,
                  f'{t.get_removed_enemy_unit_count()} removed')
            hq = t.get_spawned_player_hq()
            check('hq_spawned_at_spot', hq is not None and d2(xy(hq), HQ_SPOT) < 300.0,
                  xy(hq) if hq else None)
            check('hq_starts_as_building', hq is not None and hq.get_editor_property('bStartAsConvertedToBuilding'))
            check('counterattack_active', m is not None and m.call_method('GetPhase') == 0,
                  m.call_method('GetPhase') if m else None)
            S['phase'], S['mark'] = 'settle', S['t']
        elif elapsed > 120.0:
            check('test_start_applied', False, f'tester {t}')
            finish()
        return
    if phase == 'settle':
        if elapsed < 20.0:
            return
        vehicles = t.get_spawned_vehicles()
        check('twelve_vehicles_spawned', len(vehicles) == 12 and t.get_requested_vehicle_count() == 12,
              f'{len(vehicles)} spawned of {t.get_requested_vehicle_count()}: '
              + str(sorted(v.get_class().get_name() for v in vehicles)))
        names = {v.get_class().get_name() for v in vehicles}
        # The faction comes from the game instance: either list is right, but never a mix.
        strike = {'Ger_Vehicle_PantherD_C', 'Ger_Vehicle_PanzerII_F_SpacedArmor_C', 'Ger_Vehicle_PanzerIII_J_C',
                  'Ger_Vehicle_PanzerIII_AA_Flak41_C', 'Ger_Vehicle_Wespe_C'}
        other = {'Ger_Vehicle_TigerH1_C', 'Ger_Vehicle_PanzerII_Luchs_SpacedArmor_C', 'Ger_Vehicle_PanzerIV_F1_C',
                 'Ger_Vehicle_Sdkfz7Flak_Flak36_C', 'Ger_Vehicle_Brummbar_C'}
        check('one_faction_list', names == strike or names == other, names)
        spots = [xy(v) for v in vehicles]
        close = [(a, b) for i, a in enumerate(spots) for b in spots[i + 1:] if d2(a, b) < 500.0]
        check('vehicles_spread', not close, close[:3])
        enemies = enemy_units(world)
        check('no_enemy_units_after_20s', not enemies, enemies[:10])
        gates = [g for g in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.WallGate)
                 if d2(xy(g), GATE_SPOT) < 1500.0]
        check('radixite_gate_wrecked', not gates or all(g.get_gate_state() == unreal.WallGateState.WRECKED
                                                       for g in gates),
              [str(g.get_gate_state()) for g in gates])
        S['phase'], S['mark'] = 'countdown', S['t']
        return
    if phase == 'countdown':
        text = timer_text(world)
        if text and text.startswith('Prepare'):
            check('prepare_countdown_running', True, text)
            enemies = enemy_units(world)
            check('no_enemy_units_at_countdown', not enemies, enemies[:10])
            finish()
        elif elapsed > 120.0:
            check('prepare_countdown_running', False, f'timer {text}, phase {m.call_method("GetPhase") if m else None}')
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
log('test start test loaded')
