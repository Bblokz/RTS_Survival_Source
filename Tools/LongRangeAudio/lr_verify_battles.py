"""UT_SoundRange battles: do the units fight, and do far layers play? (never saves)

Throwaway editor, deterministic audio (nothing reaches the speakers):
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_SoundRange
      -ExecCmds="py <this>" -unattended -nosplash -nullrhi -deterministicaudio -DisablePlugins=Fab,BpGeneratorUltimate
      -NoLiveCoding -abslog=<log>
Starts PIE, clicks through the difficulty picker, then every 4 s for ~40 s lists active waves (au.Debug.ListWaves in
the log) and counts units alive per zone. Result: Saved/LongRangeAudio/rollout/verify_battles.json
"""
import json
import time

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout/verify_battles.json'
S = {'phase': 'start', 't0': time.time(), 'mark': 0.0, 'n': 0, 'log': [], 'alive': []}


def log(msg):
    S['log'].append('%.1f %s' % (time.time() - S['t0'], msg))
    unreal.log_warning('LR_BATTLECHECK ' + str(msg))


def gw():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def start_game():
    w = gw()
    for cls_name in ('W_GameDifficultyPicker', 'W_FactionDifficultyPicker'):
        cls = getattr(unreal, cls_name, None)
        if cls is None:
            continue
        for picker in unreal.ObjectIterator(cls):
            if picker.get_world() == w:
                try:
                    picker.get_editor_property('M_NormalDifficultyButton').on_clicked.broadcast()
                except Exception as e:  # noqa: BLE001
                    log('picker click failed: %s' % e)
    if unreal.GameplayStatics.is_game_paused(w):
        unreal.GameplayStatics.set_game_paused(w, False)
    log('started, paused=%s' % unreal.GameplayStatics.is_game_paused(w))


def census():
    zones = {'Infantry': (4400, -2201), 'Tanks': (-8600, 15299), 'HeavyArtillery': (14400, -19701)}
    counts = {z: 0 for z in zones}
    for p in unreal.GameplayStatics.get_all_actors_of_class(gw(), unreal.Pawn):
        loc = p.get_actor_location()
        for z, (x, y) in zones.items():
            if abs(loc.x - x) < 9000 and abs(loc.y - y) < 9000:
                counts[z] += 1
    return counts


def tick(_dt):
    try:
        now = time.time() - S['t0']
        ph = S['phase']
        if ph == 'start' and now > 8:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'pie', now
        elif ph == 'pie' and gw() is not None and now - S['mark'] > 5:
            start_game()
            S['phase'], S['mark'] = 'run', now
        elif ph == 'run' and now - S['mark'] > 4:
            S['n'] += 1
            S['mark'] = now
            c = census()
            S['alive'].append(c)
            log('sample %d alive %s' % (S['n'], c))
            unreal.SystemLibrary.execute_console_command(gw(), 'au.Debug.ListWaves')
            if S['n'] >= 10:
                unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
                S['phase'], S['mark'] = 'end', now
        elif ph == 'end' and now - S['mark'] > 3:
            S['phase'] = 'done'
            json.dump(dict(log=S['log'], alive=S['alive']), open(OUT, 'w'), indent=1, default=str)
            unreal.SystemLibrary.quit_editor()
        elif now > 200 and ph != 'done':
            S['phase'] = 'done'
            log('TIMEOUT in ' + ph)
            json.dump(dict(log=S['log'], alive=S['alive']), open(OUT, 'w'), indent=1, default=str)
            unreal.SystemLibrary.quit_editor()
    except Exception as e:  # noqa: BLE001
        log('EXC %s' % e)
        S['phase'] = 'done'
        json.dump(dict(log=S['log'], alive=S['alive']), open(OUT, 'w'), indent=1, default=str)
        unreal.SystemLibrary.quit_editor()


S['handle'] = unreal.register_slate_post_tick_callback(tick)
log('registered')
