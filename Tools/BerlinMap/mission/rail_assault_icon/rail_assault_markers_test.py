"""Throwaway-editor PIE test (2026-11-29) of the counterattack's rail assault markers and per-wave timer, run on the
Intro map with the Intro counterattack's data asset set up like Berlin's response force (in memory, nothing saved):
every unit by train, train groups marked with one Train roundel (heading icon None), remaining units marked per group,
and the per-wave timer with Berlin's labels.

    UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject
      -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/GerMissions/Ger_IntroMission
      -ExecCmds="py <this file>" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
    env RAIL_TEST_OUT = result json path

Checks: the countdown restarts per train with "Next train (N/3) in" and ends with "Last train: hold out" at the old
survive end; each train group has one marker at its units' centre; in the kill-the-remaining phase the groups keep their
markers and no unit has its own icon; trains still coming after the survive end get a marker too.
"""
import json
import os
import time

import unreal

OUT = os.environ.get('RAIL_TEST_OUT', 'D:/UE5Projects/RTS_Survival/Saved/RailAssaultIcon/test_result.json')
SHOT_DIR = 'D:/UE5Projects/RTS_Survival/Saved/RailAssaultIcon'
DIR = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/IntroMission/'
BP = 'Mission_Intro_SovietCounterattack'
ICONS = '/Game/RTS_Survival/Blueprints/GameUI/MiniMap/MiniMapIcons/DA_MinimapIcon'
TRAIN_TEXTURE = '/Game/RTS_Survival/Blueprints/GameUI/MiniMap/MiniMapIcons/T_MinimapIcon_Train'
PREP, WAVES, BETWEEN, UNITS = 15, 3, 40, 3
NEXT_TEXT, LAST_TEXT = 'Next train ({Next}/{Total}) in', 'Last train: hold out'
S = {'wall0': time.time(), 'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'checks': {}, 'timers': [],
     'markers': [], 'shots': set()}


def wall():
    return time.time() - S['wall0']


def log(message):
    S['log'].append(f"{wall():7.1f} {message}")
    unreal.log_warning('RAILTEST ' + message)


def check(name, ok, detail=''):
    S['checks'][name] = {'ok': bool(ok), 'detail': str(detail)}
    log(f"CHECK {name}: {'PASS' if ok else 'FAIL'} {detail}")


def finish():
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    passed = sum(1 for c in S['checks'].values() if c['ok'])
    json.dump({'passed': passed, 'total': len(S['checks']), 'checks': S['checks'], 'log': S['log'],
               'timers': S['timers'], 'markers': S['markers'][-60:]}, open(OUT, 'w'), indent=1)
    log(f'RESULT {passed}/{len(S["checks"])}')
    S['phase'] = 'done'
    unreal.SystemLibrary.quit_editor()


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def d2(a, b):
    return ((a.x - b.x) ** 2 + (a.y - b.y) ** 2) ** 0.5


def mission(world):
    for obj in unreal.ObjectIterator(unreal.MissionBase):
        if obj.get_class().get_name() == BP + '_C' and obj.get_world() == world:
            return obj
    return None


def timer_parts(world):
    for widget in unreal.ObjectIterator(unreal.W_MissionTimer):
        if widget.get_world() == world and widget.is_in_viewport():
            label = widget.get_editor_property('m_timer_text')
            clock = widget.get_editor_property('m_clock_text')
            text = str(clock.get_text()) if clock else ''
            digits = ''.join(ch for ch in text.replace('</>', '').split('>')[-1] if ch.isdigit() or ch == ':')
            seconds = None
            if digits:
                parts = digits.split(':')
                seconds = int(parts[0]) * 60 + int(parts[1]) if len(parts) == 2 else int(parts[0])
            return (str(label.get_text()) if label else ''), seconds
    return None, None


def objective_title(m):
    return str(m.get_editor_property('mission_widget_state').get_editor_property('mission_title'))


def shot(name):
    if name in S['shots']:
        return
    S['shots'].add(name)
    unreal.SystemLibrary.execute_console_command(game_world(), 'shot showui')
    log('shot ' + name)


def look_at(world, x, y):
    pawn = unreal.GameplayStatics.get_player_controller(world, 0).get_controlled_pawn()
    if pawn is not None:
        z = pawn.get_actor_location().z
        pawn.set_actor_location(unreal.Vector(x - 2500.0, y, z), False, True)


def setup_assets():
    """Berlin-like settings on the Intro data asset and the Train row in DA_MinimapIcon, in memory only."""
    da = unreal.load_asset(DIR + 'DA_Intro_SovietCounterattack')
    for field in ('new_to_rts', 'normal', 'hard', 'brutal', 'ironman'):
        block = da.get_editor_property(field)
        block.set_editor_property('seconds_until_soviets_arrive', PREP)
        block.set_editor_property('wave_count', WAVES)
        block.set_editor_property('seconds_between_waves', BETWEEN)
        block.set_editor_property('min_units_first_wave', UNITS)
        block.set_editor_property('max_units_first_wave', UNITS)
        block.set_editor_property('units_added_per_wave', 0)
        da.set_editor_property(field, block)
    for field in ('dig_in_intro', 'arrival_cinematic', 'base_reinforcements'):
        block = da.get_editor_property(field)
        block.set_editor_property('enabled', False)
        da.set_editor_property(field, block)
    da.set_editor_property('heavy_wave', None)
    spawns = da.get_editor_property('spawns')
    spawns.set_editor_property('all_units_by_train', True)
    da.set_editor_property('spawns', spawns)
    train = da.get_editor_property('train')
    train.set_editor_property('group_heading_icon', unreal.MinimapIconType.NONE)
    train.set_editor_property('group_badge_icon', unreal.MinimapIconType.TRAIN)
    da.set_editor_property('train', train)
    da.set_editor_property('mark_attack_groups_on_mini_map', True)
    da.set_editor_property('mark_remaining_per_group', True)
    da.set_editor_property('per_wave_timer', True)
    da.set_editor_property('next_wave_timer_text', unreal.Text(NEXT_TEXT))
    da.set_editor_property('last_wave_timer_text', unreal.Text(LAST_TEXT))

    icons_asset = unreal.load_asset(ICONS)
    icons = icons_asset.get_editor_property('m_minimap_icons')
    row = unreal.MinimapIcon()
    row.import_text('(M_SizeXY=32.000000,M_Texture="%s")' % (TRAIN_TEXTURE + '.T_MinimapIcon_Train'))
    icons[unreal.MinimapIconType.TRAIN] = row
    icons_asset.set_editor_property('m_minimap_icons', icons)
    log('train row ' + icons_asset.get_editor_property('m_minimap_icons')[unreal.MinimapIconType.TRAIN].export_text())
    return da


def sample_markers(world, m):
    """Living group markers and, per marker, the distance to the centre of the living units nearest to it."""
    ids = [i for i in (m.call_method('GetGroupMarkerIds') or [])]
    living = m.call_method('GetLivingSovietUnitLocations') or []
    rows = []
    for marker_id in ids:
        loc = m.call_method('GetUnitGroupMarkerLocation', (marker_id,))
        if loc is None or (loc.x == 0.0 and loc.y == 0.0):
            continue
        rows.append((str(marker_id), round(loc.x), round(loc.y)))
    rec = {'t': round(wall() - S.get('waves_start', wall()), 1), 'phase': m.call_method('GetPhase'),
           'tracked': m.call_method('GetTrackedUnitGroupCount'), 'markers': rows, 'living': len(living),
           'unit_icons': m.call_method('GetRemainingUnitIconCount'),
           'undelivered': m.call_method('GetUndeliveredUnitCount'), 'title': objective_title(m)}
    S['markers'].append(rec)
    return rec


def centred(m):
    """Every living marker sits within 15 m of the centre of the units within 40 m of it (one train group)."""
    living = m.call_method('GetLivingSovietUnitLocations') or []
    worst = 0.0
    for marker_id in m.call_method('GetGroupMarkerIds') or []:
        loc = m.call_method('GetUnitGroupMarkerLocation', (marker_id,))
        if loc is None or (loc.x == 0.0 and loc.y == 0.0):
            continue
        near = [p for p in living if d2(p, loc) < 4000.0]
        if not near:
            continue
        cx = sum(p.x for p in near) / len(near)
        cy = sum(p.y for p in near) / len(near)
        worst = max(worst, ((cx - loc.x) ** 2 + (cy - loc.y) ** 2) ** 0.5)
    return worst


def tick(delta):
    S['t'] += delta
    phase = S['phase']
    elapsed = S['t'] - S['mark']
    world = game_world()
    if phase == 'wait_load' and S['t'] <= 15.0:
        return
    if phase == 'wait_load':
        editor_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        manager = [a for a in unreal.GameplayStatics.get_all_actors_of_class(editor_world, unreal.Actor)
                   if a.get_class().get_name() == 'BP_MissionManager_C'][0]
        found = None
        for top in manager.get_editor_property('missions'):
            if top is not None and top.get_class().get_name() == BP + '_C':
                found = top
        if found is None:
            found = unreal.new_object(unreal.load_asset(DIR + BP).generated_class(), outer=manager)
        da = setup_assets()
        found.set_editor_property('settings', da)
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
                log('PIE up, start clicked')
                S['phase'], S['mark'] = 'wait_mission', S['t']
        elif elapsed > 120.0:
            check('pie_started', False)
            finish()
        return

    m = mission(world) if world is not None else None
    if phase == 'wait_mission':
        label, _ = timer_parts(world)
        if m is not None and m.call_method('GetPhase') == 0 and label:
            S['start'] = wall()
            S['phase'], S['mark'] = 'prep', S['t']
        elif elapsed > 90.0:
            check('mission_started', False, 'no prepare timer 90 s after start')
            finish()
        return

    if wall() >= S.get('next_sample', 0.0):
        S['next_sample'] = wall() + 1.0
        label, seconds = timer_parts(world)
        since_waves = wall() - S['waves_start'] if 'waves_start' in S else None
        S['timers'].append((round(wall() - S['start'], 1), m.call_method('GetPhase'), label, seconds))
        if phase in ('waves', 'remaining'):
            rec = sample_markers(world, m)
            if len(S['markers']) % 5 == 0:
                log(f"t+{since_waves:.0f} timer={label}|{seconds} {rec}")

    if phase == 'prep':
        if m.call_method('GetPhase') == 1:
            S['waves_start'] = wall()
            S['phase'], S['mark'] = 'waves', S['t']
        return

    wsince = wall() - S['waves_start']
    if phase == 'waves':
        markers = S['markers'][-1]['markers'] if S['markers'] else []
        if markers and 'first_marker' not in S:
            S['first_marker'] = wsince
            shot('minimap_train_group')
        if 'first_marker' in S and 'centre_checked' not in S and wsince - S['first_marker'] > 6:
            S['centre_checked'] = True
            worst = centred(m)
            rec = S['markers'][-1]
            check('train_group_one_centred_marker', rec['markers'] and worst < 1500.0,
                  f"{len(rec['markers'])} marker(s) for {rec['living']} units, worst offset {worst:.0f} cm")
        if m.call_method('GetPhase') == 2:
            S['remaining_start'] = wall()
            check('survive_end_unchanged', abs(wsince - WAVES * BETWEEN) < 4.0,
                  f'{wsince:.1f} s after the first wave (expected {WAVES * BETWEEN})')
            S['phase'], S['mark'] = 'remaining', S['t']
        elif wsince > WAVES * BETWEEN + 20:
            check('survive_end_unchanged', False, f'phase {m.call_method("GetPhase")} at {wsince:.1f} s')
            evaluate(m)
            finish()
        return

    if phase == 'remaining':
        rsince = wall() - S['remaining_start']
        if rsince > 3.0 and 'remaining_checked' not in S:
            S['remaining_checked'] = True
            rec = sample_markers(world, m)
            check('remaining_title_with_count', rec['title'].startswith('Kill remaining Soviet forces'), rec['title'])
            check('remaining_no_unit_icons', rec['unit_icons'] == 0 and rec['living'] > 0,
                  f"{rec['unit_icons']} unit icons for {rec['living']} living units")
            check('remaining_group_markers_kept', len(rec['markers']) >= 1 and rec['tracked'] >= 1,
                  f"{len(rec['markers'])} markers, {rec['tracked']} tracked groups, {rec['undelivered']} undelivered")
            shot('minimap_remaining')
        if rsince > 6.0 and m.call_method('GetUndeliveredUnitCount') == 0 and 'late_checked' not in S:
            S['late_checked'] = True
            rec = sample_markers(world, m)
            # Units delivered by a train that arrived after the survive end are in a marked group too.
            check('remaining_all_groups_marked', rec['unit_icons'] == 0 and (rec['living'] == 0 or rec['tracked'] >= 1),
                  rec)
        if rsince > 30.0 and m.call_method('GetPhase') == 2:
            if 'evaluated' not in S:
                S['evaluated'] = True
                evaluate(m)
            for actor in m.call_method('GetLivingSovietUnits') or []:
                actor.destroy_actor()
        if m.call_method('GetPhase') == 3 or m.call_method('GetIsMissionComplete'):
            check('completes_when_all_dead', True, f'{rsince:.1f} s into the remaining phase')
            finish()
        elif rsince > 240.0:
            check('completes_when_all_dead', False,
                  f'phase {m.call_method("GetPhase")} undelivered {m.call_method("GetUndeliveredUnitCount")}')
            finish()


def evaluate(m):
    """The timer: prepare label, then per train window the right label with the clock restarting near BETWEEN."""
    rows = S['timers']
    prep = [r for r in rows if r[1] == 0 and r[2]]
    check('prepare_label', prep and prep[-1][2], prep[-1] if prep else None)
    expected = [NEXT_TEXT.replace('{Next}', str(n + 1)).replace('{Total}', str(WAVES)) for n in range(1, WAVES)]
    expected.append(LAST_TEXT)
    waves_rows = [r for r in rows if r[1] == 1 and r[2]]
    seen = []
    for r in waves_rows:
        if not seen or seen[-1][0] != r[2]:
            seen.append([r[2], r[3], r[0]])
    check('per_train_labels', [s[0] for s in seen] == expected, [s[0] for s in seen])
    check('countdown_restarts_per_train', all(s[1] is not None and s[1] >= BETWEEN - 3 for s in seen),
          [(s[0], s[1], s[2]) for s in seen])
    check('no_survive_label', not [r for r in waves_rows if r[2].startswith('Survive')], len(waves_rows))


def guarded(delta):
    try:
        tick(delta)
    except Exception as exc:  # noqa: BLE001
        import traceback
        log('EXCEPTION ' + traceback.format_exc())
        if S['phase'] != 'done':
            check('no_exception', False, str(exc))
            finish()


unreal.register_slate_post_tick_callback(guarded)
log('rail assault test loaded')
