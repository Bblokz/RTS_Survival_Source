"""Throwaway-editor test for the tactical map hotkey (IA_TacticalMap, default M, rebindable).
Run in a throwaway DebugGame editor (no UECP endpoint), never the shared one:
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    -ExecCmds="py <this file>" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
    -log=TacticalMapHotkeyTest.log

Keys go through Enhanced Input (Input.+key / Input.-key):
  1. M opens the tactical map, M again closes it;
  2. the key bindings menu lists a TacticalMap entry bound to M;
  3. rebinding that entry to K (through its key selector, the menu's own path): K toggles the map, M does nothing;
  4. the entry is rebound to M again (restores the default) and M opens the map again.
  Also: M works under a regular pause (Pause key) and does nothing while the escape menu is open.
Log: Saved/TacticalMapHotkey/result.json
"""
import json
import os

import unreal

OUT_DIR = 'D:/UE5Projects/RTS_Survival/Saved/TacticalMapHotkey/'
S = {'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'checks': {}, 'steps': [], 'step': 0}


def log(message):
    S['log'].append(f"{S['t']:.2f} {message}")
    unreal.log('TACTICALMAPTEST ' + message)


def finish():
    os.makedirs(OUT_DIR, exist_ok=True)
    json.dump({'log': S['log'], 'checks': S['checks']}, open(OUT_DIR + 'result.json', 'w'), indent=1)
    S['phase'] = 'done'
    unreal.SystemLibrary.quit_editor()


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def find_all(cls, world):
    return [o for o in unreal.ObjectIterator(cls) if o.get_world() == world]


def console(world, command):
    unreal.SystemLibrary.execute_console_command(world, command)


def map_is_open(world):
    return any(view.is_visible() for view in find_all(unreal.W_FullMapView, world))


def open_key_bindings(world, pc):
    pc.call_method('OpenEscapeMenu')
    menus = find_all(unreal.W_EscapeMenu, world)
    for button in find_all(unreal.Button, world):
        if button.get_name() == 'M_ButtonKeyBindings' and button.get_outer().get_outer() in menus:
            button.on_clicked.broadcast()


def entry_child(world, cls, name, entry):
    # BindWidget members have no editor flags; find the named child whose widget tree belongs to the entry.
    for widget in find_all(cls, world):
        if widget.get_name() == name and widget.get_outer().get_outer() == entry:
            return widget
    return None


def tactical_map_entry(world):
    for entry in find_all(unreal.W_EscapeMenuKeyBindingEntry, world):
        name_widget = entry_child(world, unreal.RichTextBlock, 'M_ActionNameText', entry)
        name_text = str(name_widget.get_text()) if name_widget else ''
        if 'TacticalMap' in name_text:
            return entry, name_text
    return None, None


def entry_key_selector(world):
    entry, _ = tactical_map_entry(world)
    return entry_child(world, unreal.InputKeySelector, 'M_KeySelector', entry) if entry else None


def select_key_on_entry(world, key_name):
    selector = entry_key_selector(world)
    if selector is None:
        log('no TacticalMap entry to rebind')
        return False
    key = unreal.Key()
    key.set_editor_property('key_name', key_name)
    chord = unreal.InputChord()
    chord.set_editor_property('key', key)
    selector.on_key_selected.broadcast(chord)
    S['rebound'] = key_name != 'M'
    return True


def entry_key(world):
    _, name_text = tactical_map_entry(world)
    selector = entry_key_selector(world)
    if selector is None:
        return None, None
    chord = selector.get_editor_property('selected_key')
    return name_text, str(chord.get_editor_property('key').get_editor_property('key_name'))


# Each press step: (check name, key to tap, expected map open state after the tap).
PRESS_STEPS_DEFAULT = [('m_opens', 'M', True), ('m_closes', 'M', False)]
PRESS_STEPS_PAUSED = [('m_opens_while_paused', 'M', True), ('m_closes_while_paused', 'M', False)]
PRESS_STEPS_ESCAPE = [('m_ignored_in_escape_menu', 'M', False)]
PRESS_STEPS_REBOUND = [('k_opens', 'K', True), ('k_closes', 'K', False), ('m_ignored_after_rebind', 'M', False)]
PRESS_STEPS_RESTORED = [('m_opens_after_restore', 'M', True), ('m_closes_after_restore', 'M', False)]


def run_press_steps(world, since, steps, next_phase):
    """Taps one key per step and checks the map state; returns the phase to go to."""
    index = S['step']
    if index >= len(steps):
        S['step'] = 0
        return next_phase
    name, key, expect_open = steps[index]
    sub = S.get('sub', 'down')
    # Slate keeps ticking through a game hitch (first map open); wait on world time so the game sees press and release
    # in separate frames.
    world_since = unreal.GameplayStatics.get_real_time_seconds(world) - S.get('world_mark', 0.0)
    if world_since < 0.15:
        return S['phase']
    if sub == 'down' and since > 0.5:
        console(world, f'Input.+key {key}')
        S['sub'], S['mark'] = 'up', S['t']
        S['world_mark'] = unreal.GameplayStatics.get_real_time_seconds(world)
    elif sub == 'up' and since > 0.2:
        console(world, f'Input.-key {key}')
        S['sub'], S['mark'] = 'check', S['t']
        S['world_mark'] = unreal.GameplayStatics.get_real_time_seconds(world)
    elif sub == 'check' and since > 0.5:
        is_open = map_is_open(world)
        S['checks'][name] = {'key': key, 'open': is_open, 'pass': is_open == expect_open}
        log(f"{name}: key {key} -> open {is_open} (expected {expect_open})")
        S['sub'], S['mark'] = 'down', S['t']
        S['step'] = index + 1
    return S['phase']


def restore_default_key(world, pc):
    """The rebind goes through the real save path: never leave the owner's saved settings on K."""
    if not S.get('rebound') or world is None or pc is None:
        return
    try:
        open_key_bindings(world, pc)
        select_key_on_entry(world, 'M')
        log('restored M after abort')
    except Exception as error:  # noqa
        log(f'RESTORE FAILED {error!r}: rebind IA_TacticalMap to M by hand')


def tick(delta):
    if S['phase'] == 'done':
        return
    S['t'] += delta
    phase = S['phase']
    since = S['t'] - S['mark']
    try:
        world = game_world()
        pc = unreal.GameplayStatics.get_player_controller(world, 0) if world else None
        if phase == 'wait_load' and S['t'] > 15.0:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'wait_pie', S['t']
        elif phase == 'wait_pie' and world is not None and since > 8.0:
            pc.call_method('ClickedStartGameButton')
            S['phase'], S['mark'] = 'wait_hud', S['t']
        elif phase == 'wait_hud' and since > 6.0:
            log(f'map open before presses: {map_is_open(world)}')
            S['phase'], S['mark'] = 'press_default', S['t']
        elif phase == 'press_default':
            new_phase = run_press_steps(world, since, PRESS_STEPS_DEFAULT, 'pause')
            if new_phase != phase:
                S['phase'], S['mark'] = new_phase, S['t']
        elif phase == 'pause' and since > 0.5:
            console(world, 'Input.+key Pause')
            S['phase'], S['mark'] = 'pause_up', S['t']
        elif phase == 'pause_up' and since > 0.2:
            console(world, 'Input.-key Pause')
            S['phase'], S['mark'] = 'press_paused', S['t']
        elif phase == 'press_paused':
            if S['step'] == 0 and S.get('sub', 'down') == 'down' and 'paused_state' not in S['checks']:
                S['checks']['paused_state'] = {'paused': unreal.GameplayStatics.is_game_paused(world)}
                log(f"paused state {S['checks']['paused_state']}")
            new_phase = run_press_steps(world, since, PRESS_STEPS_PAUSED, 'unpause')
            if new_phase != phase:
                S['phase'], S['mark'] = new_phase, S['t']
        elif phase == 'unpause' and since > 0.5:
            console(world, 'Input.+key Pause')
            S['phase'], S['mark'] = 'unpause_up', S['t']
        elif phase == 'unpause_up' and since > 0.2:
            console(world, 'Input.-key Pause')
            S['phase'], S['mark'] = 'escape_open', S['t']
        elif phase == 'escape_open' and since > 0.5:
            log(f'paused after unpause: {unreal.GameplayStatics.is_game_paused(world)}')
            pc.call_method('OpenEscapeMenu')
            S['phase'], S['mark'] = 'press_escape', S['t']
        elif phase == 'press_escape':
            new_phase = run_press_steps(world, since, PRESS_STEPS_ESCAPE, 'escape_close')
            if new_phase != phase:
                S['phase'], S['mark'] = new_phase, S['t']
        elif phase == 'escape_close' and since > 0.5:
            pc.call_method('CloseEscapeMenu')
            S['phase'], S['mark'] = 'open_bindings', S['t']
        elif phase == 'open_bindings' and since > 0.5:
            open_key_bindings(world, pc)
            S['phase'], S['mark'] = 'read_entry', S['t']
        elif phase == 'read_entry' and since > 2.0:
            name_text, key_name = entry_key(world)
            S['checks']['menu_entry'] = {'label': name_text, 'key': key_name, 'pass': key_name == 'M'}
            log(f'menu entry {name_text!r} key {key_name}')
            select_key_on_entry(world, 'K')
            S['phase'], S['mark'] = 'close_menu_k', S['t']
        elif phase == 'close_menu_k' and since > 1.0:
            S['checks']['menu_entry_after_rebind'] = {'key': entry_key(world)[1]}
            pc.call_method('CloseEscapeMenu')
            S['phase'], S['mark'] = 'press_rebound', S['t']
        elif phase == 'press_rebound':
            new_phase = run_press_steps(world, since, PRESS_STEPS_REBOUND, 'restore_bindings')
            if new_phase != phase:
                S['phase'], S['mark'] = new_phase, S['t']
        elif phase == 'restore_bindings' and since > 0.5:
            open_key_bindings(world, pc)
            S['phase'], S['mark'] = 'restore_entry', S['t']
        elif phase == 'restore_entry' and since > 2.0:
            select_key_on_entry(world, 'M')
            S['phase'], S['mark'] = 'close_menu_m', S['t']
        elif phase == 'close_menu_m' and since > 1.0:
            restored_key = entry_key(world)[1]
            S['checks']['menu_entry_restored'] = {'key': restored_key, 'pass': restored_key == 'M'}
            pc.call_method('CloseEscapeMenu')
            S['phase'], S['mark'] = 'press_restored', S['t']
        elif phase == 'press_restored':
            new_phase = run_press_steps(world, since, PRESS_STEPS_RESTORED, 'end')
            if new_phase != phase:
                S['phase'], S['mark'] = new_phase, S['t']
        elif phase == 'end':
            passed = sum(1 for check in S['checks'].values() if check.get('pass'))
            total = sum(1 for check in S['checks'].values() if 'pass' in check)
            log(f'passed {passed}/{total}')
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
            finish()
        if S['t'] > 300.0:
            log('timeout')
            restore_default_key(world, pc)
            finish()
    except Exception as error:  # noqa
        log(f'ERROR {phase}: {error!r}')
        restore_default_key(world, pc)
        finish()


unreal.register_slate_post_tick_callback(tick)
