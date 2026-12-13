"""Throwaway-editor test for the escape menu hotkey (F10 / Escape) through real key presses.
Run in a throwaway DebugGame editor (no UECP endpoint), never the shared one:
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    -ExecCmds="py <this file>" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
    -log=EscapeMenuF10Test.log

Keys go through PlayerInput (Input.+key / Input.-key), so every binding on the key fires: the Enhanced Input
IA_Escape action and any legacy ini action mapping (DefaultInput.ini).
Each step taps (or holds) a key and records:
  menu_shown  - W_EscapeMenu is in the viewport and visible;
  paused      - the world is paused;
  hud_hidden  - how many MainGameUI_HUD panels the legacy "Open Menu UI" event hid (BackgroundsHiddenOnMenu +
                HoriBoxesHiddenOnMenu set to Hidden). Anything above 0 means the old F10 handler ran.
Input mode changes show up as "Viewport MouseCaptureMode Changed" lines in the log (UIOnly -> NoCapture).
Log: Saved/EscapeMenuF10Test/result.json
"""
import json
import os

import unreal

OUT_DIR = 'D:/UE5Projects/RTS_Survival/Saved/EscapeMenuF10Test/'
import time
S = {'started_at': time.time() - 5, 'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'checks': {}, 'step': 0}


def log(message):
    S['log'].append(f"{S['t']:.2f} {message}")
    unreal.log('ESCAPEMENUTEST ' + message)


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


def menu_shown(world):
    return any(menu.is_in_viewport() and menu.is_visible() for menu in find_all(unreal.W_EscapeMenu, world))


def hud_hidden_count(world):
    hidden = 0
    for hud in find_all(unreal.UserWidget, world):
        if 'MainGameUI_HUD' not in hud.get_class().get_name():
            continue
        for prop in ('BackgroundsHiddenOnMenu', 'HoriBoxesHiddenOnMenu'):
            try:
                widgets = hud.get_editor_property(prop)
            except Exception as error:  # noqa
                if not S.get('hud_error'):
                    S['hud_error'] = True
                    log(f'cannot read {prop} on {hud.get_class().get_name()}: {error!r}')
                continue
            hidden += sum(1 for w in widgets if w and w.get_visibility() == unreal.SlateVisibility.HIDDEN)
    return hidden


def viewport_capture_mode():
    """Last 'Viewport MouseCaptureMode Changed' in this run's log: NoCapture = UI-only input (game gets no clicks)."""
    log_dir = unreal.Paths.project_log_dir()
    mode = 'unknown'
    for name in os.listdir(log_dir):
        if not name.startswith('EscapeMenuF10Test') or not name.endswith('.log'):
            continue
        path = os.path.join(log_dir, name)
        if os.path.getmtime(path) < S.get('started_at', 0):
            continue
        with open(path, encoding='utf-8', errors='ignore') as handle:
            for line in handle:
                if 'MouseCaptureMode Changed' in line:
                    mode = line.rsplit('->', 1)[-1].strip()
    return mode


def page_shown(world, cls):
    return any(page.is_in_viewport() and page.is_visible() for page in find_all(cls, world))


def state(world):
    return {'menu_shown': menu_shown(world), 'paused': unreal.GameplayStatics.is_game_paused(world),
            'settings_shown': page_shown(world, unreal.W_EscapeMenuSettings),
            'bindings_shown': page_shown(world, unreal.W_EscapeMenuKeyBindings),
            'hud_hidden': hud_hidden_count(world), 'capture': viewport_capture_mode()}


# (check name, key, seconds held, expected state subset). None in an expectation = not checked.
STEPS = [
    ('f10_tap_opens', 'F10', 0.05, {'menu_shown': True, 'paused': True, 'hud_hidden': 0}),
    ('f10_tap_closes', 'F10', 0.05, {'menu_shown': False, 'paused': False, 'hud_hidden': 0, 'capture': 'CaptureDuringMouseDown'}),
    ('f10_hold_opens', 'F10', 0.6, {'menu_shown': True, 'paused': True, 'hud_hidden': 0}),
    ('f10_hold_closes', 'F10', 0.6, {'menu_shown': False, 'paused': False, 'hud_hidden': 0, 'capture': 'CaptureDuringMouseDown'}),
    ('escape_opens', 'Escape', 0.05, {'menu_shown': True, 'paused': True, 'hud_hidden': 0}),
    ('escape_closes', 'Escape', 0.05, {'menu_shown': False, 'paused': False, 'hud_hidden': 0, 'capture': 'CaptureDuringMouseDown'}),
    ('cinematic_start', None, 0.0, {}),
    ('f10_in_cinematic_no_trap', 'F10', 0.05, {'menu_shown': False, 'hud_hidden': 0}),
    ('cinematic_end', None, 0.0, {'menu_shown': False, 'capture': 'CaptureDuringMouseDown'}),
    ('f10_after_cinematic_opens', 'F10', 0.05, {'menu_shown': True, 'paused': True, 'hud_hidden': 0}),
    ('resume_button_closes', None, 0.0, {'menu_shown': False, 'paused': False, 'capture': 'CaptureDuringMouseDown'}),
    ('f10_opens_for_pages', 'F10', 0.05, {'menu_shown': True, 'paused': True}),
    ('click_settings', None, 0.0, {'menu_shown': False, 'settings_shown': True, 'paused': True}),
    ('f10_settings_back_to_menu', 'F10', 0.05, {'menu_shown': True, 'settings_shown': False, 'paused': True}),
    ('click_key_bindings', None, 0.0, {'menu_shown': False, 'bindings_shown': True, 'paused': True}),
    ('escape_bindings_back_to_menu', 'Escape', 0.05, {'menu_shown': True, 'bindings_shown': False, 'paused': True}),
    ('f10_closes_after_pages', 'F10', 0.05, {'menu_shown': False, 'paused': False, 'capture': 'CaptureDuringMouseDown'}),
]


def click_menu_button(world, button_name):
    menus = find_all(unreal.W_EscapeMenu, world)
    for button in find_all(unreal.Button, world):
        if button.get_name() == button_name and button.get_outer().get_outer() in menus:
            button.on_clicked.broadcast()
            return True
    return False


def click_resume(world):
    return click_menu_button(world, 'M_ButtonResumeGame')


def run_steps(world, pc, since):
    index = S['step']
    if index >= len(STEPS):
        return 'end'
    name, key, hold, expect = STEPS[index]
    sub = S.get('sub', 'act')
    if sub == 'act' and since > 0.6:
        if name == 'cinematic_start':
            pc.call_method('OnCinematicTakeOver', (True,))
        elif name == 'cinematic_end':
            pc.call_method('OnCinematicTakeOver', (False,))
        elif name == 'resume_button_closes':
            log(f'resume button clicked: {click_resume(world)}')
        elif name == 'click_settings':
            log(f'settings button clicked: {click_menu_button(world, "M_ButtonSettings")}')
        elif name == 'click_key_bindings':
            log(f'key bindings button clicked: {click_menu_button(world, "M_ButtonKeyBindings")}')
        else:
            console(world, f'Input.+key {key}')
            S['sub'], S['mark'] = 'release', S['t']
            return S['phase']
        S['sub'], S['mark'] = 'check', S['t']
    elif sub == 'release' and since > hold:
        console(world, f'Input.-key {key}')
        S['sub'], S['mark'] = 'check', S['t']
    elif sub == 'check' and since > 0.6:
        now = state(world)
        ok = all(now[k] == v for k, v in expect.items())
        S['checks'][name] = dict(now, expected=expect, **({'pass': ok} if expect else {}))
        log(f'{name}: {now} expected {expect} -> {"PASS" if ok else "FAIL"}')
        S['sub'], S['mark'] = 'act', S['t']
        S['step'] = index + 1
    return S['phase']


def tick(delta):
    if S['phase'] == 'done':
        return
    S['t'] += delta
    phase = S['phase']
    since = S['t'] - S['mark']
    world = None
    pc = None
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
            log(f'before presses: {state(world)}')
            S['phase'], S['mark'] = 'steps', S['t']
        elif phase == 'steps':
            new_phase = run_steps(world, pc, since)
            if new_phase != phase:
                S['phase'], S['mark'] = new_phase, S['t']
        elif phase == 'end':
            passed = sum(1 for check in S['checks'].values() if check.get('pass'))
            total = sum(1 for check in S['checks'].values() if 'pass' in check)
            log(f'passed {passed}/{total}')
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
            finish()
        if S['t'] > 240.0:
            log('timeout')
            finish()
    except Exception as error:  # noqa
        log(f'ERROR {phase}: {error!r}')
        finish()


unreal.register_slate_post_tick_callback(tick)
