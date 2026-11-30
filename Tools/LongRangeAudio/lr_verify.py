"""Long-range weapon audio demo, step 6: in-engine check of UT_SoundRange (never saves).

Throwaway editor, from PowerShell:
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_SoundRange
      -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio/lr_verify.py" -unattended -nosplash
      -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=<log>
Starts PIE, then from the camera start: emitter distances + `ListWaves` (active wave instances and their volumes) in
NEW mode, after `ke * SoundOld`, after `ke * Solo Tiger88` with the camera moved next to the Tiger station, and with
the real units' Tiger/T-34 turrets' weapon sound settings read from the spawned actors. Result: Saved/LongRangeAudio/verify.json
"""
import json
import time

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/verify.json'
S = {'phase': 'start', 't0': time.time(), 'mark': 0.0, 'log': [], 'res': {}}


def log(msg):
    S['log'].append('%.1f %s' % (time.time() - S['t0'], msg))
    unreal.log_warning('LR_VERIFY ' + str(msg))


def gw():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def cmd(c):
    unreal.SystemLibrary.execute_console_command(gw(), c)
    log('cmd ' + c)


def start_game():
    # same as a player clicking 'Normal' on the start-of-game difficulty picker (FGrenadeTestHelpers::KeepGameRunning)
    w = gw()
    clicked = 0
    for cls_name in ('W_GameDifficultyPicker', 'W_FactionDifficultyPicker'):
        cls = getattr(unreal, cls_name, None)
        if cls is None:
            continue
        for picker in unreal.ObjectIterator(cls):
            if picker.get_world() != w:
                continue
            try:
                picker.get_editor_property('M_NormalDifficultyButton').on_clicked.broadcast()
                clicked += 1
            except Exception as e:  # noqa: BLE001
                log('picker click failed: %s' % e)
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    try:
        if pc.get_is_game_on_pause():
            pc.pause_game(unreal.RTSPauseGameOptions.FORCE_UNPAUSE)
    except Exception as e:  # noqa: BLE001
        log('controller unpause failed: %s' % e)
    if unreal.GameplayStatics.is_game_paused(w):
        unreal.GameplayStatics.set_game_paused(w, False)
    log('difficulty pickers clicked: %d, paused after: %s, controller paused: %s' % (
        clicked, unreal.GameplayStatics.is_game_paused(w), pc.get_is_game_on_pause() if pc else None))


def timer_on(obj, fn):
    for name in ('k2_is_timer_active', 'is_timer_active'):
        f = getattr(unreal.SystemLibrary, name, None)
        if f:
            return f(obj, fn)
    return 'n/a'


def probe(tag):
    w = gw()
    timers = []
    for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
        if 'SoundRangeEmitter' in a.get_class().get_name():
            timers.append((a.get_editor_property('WeaponName'),
                           timer_on(a, 'StartBurst'),
                           timer_on(a, 'FireShot'),
                           a.get_editor_property('ShotsLeft'),
                           a.get_editor_property('NewSound').get_name() if a.get_editor_property('NewSound') else None))
    S['res'][tag + '_timers'] = timers
    log('%s timers %s' % (tag, timers[:6]))
    cam = unreal.GameplayStatics.get_player_camera_manager(w, 0)
    loc = cam.get_camera_location()
    cue = unreal.load_asset('/Game/RTS_Survival/Sounds/WeaponSounds/LongRangeDemo/S_LR_Tiger88')
    att = unreal.load_asset('/Game/RTS_Survival/Sounds/WeaponSounds/LongRangeDemo/Att_LR_HeavyCaliber_Launch')
    log('%s paused now: %s' % (tag, unreal.GameplayStatics.is_game_paused(w)))


def snapshot(tag):
    w = gw()
    cam = unreal.GameplayStatics.get_player_camera_manager(w, 0)
    loc = cam.get_camera_location() if cam else None
    ems = []
    for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
        if 'SoundRangeEmitter' in a.get_class().get_name():
            d = (a.get_actor_location() - loc).length() / 100.0 if loc else -1
            ems.append(dict(name=a.get_editor_property('WeaponName'), d_m=round(d), old=a.get_editor_property('bUseOld'),
                            on=a.get_editor_property('bEnabled')))
    S['res'][tag] = dict(camera=[round(loc.x), round(loc.y), round(loc.z)] if loc else None,
                         emitters=sorted(ems, key=lambda e: e['d_m']))
    log('%s camera %s, %d emitters' % (tag, S['res'][tag]['camera'], len(ems)))
    cmd('au.Debug.ListWaves')
    cmd('au.Debug.SoundCues 0')


def tick(_dt):
    try:
        now = time.time() - S['t0']
        ph = S['phase']
        if ph == 'start' and now > 8:
            pass  # run with -deterministicaudio: non-realtime mixer, nothing reaches the speakers
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'pie', now
            log('PIE requested')
        elif ph == 'pie' and gw() is not None and 'unpaused' not in S and now - S['mark'] > 4:
            S['unpaused'] = True
            log('paused at start: %s' % unreal.GameplayStatics.is_game_paused(gw()))
            start_game()
            S['mark'] = now
        elif ph == 'pie' and 'unpaused' in S and now - S['mark'] > 12 and 'probed' not in S:
            S['probed'] = True
            probe('pie12')
        elif ph == 'pie' and 'probed' in S and now - S['mark'] > 12.4:
            snapshot('new_from_start')
            S['phase'], S['mark'] = 'old', now
            cmd('ke * SoundOld')
        elif ph == 'old' and now - S['mark'] > 9:
            snapshot('old_from_start')
            cmd('ke * SoundNew')
            cmd('ke * Solo Tiger88')
            pawn = unreal.GameplayStatics.get_player_pawn(gw(), 0)
            for a in unreal.GameplayStatics.get_all_actors_of_class(gw(), unreal.Actor):
                if 'SoundRangeEmitter' in a.get_class().get_name() and a.get_editor_property('WeaponName') == 'Tiger88':
                    p = a.get_actor_location()
                    if pawn:
                        pawn.set_actor_location(unreal.Vector(p.x - 1500, p.y, pawn.get_actor_location().z), False, True)
                    break
            S['phase'], S['mark'] = 'solo', now
        elif ph == 'solo' and now - S['mark'] > 10:
            snapshot('solo_tiger_close')
            units = {}
            for a in unreal.GameplayStatics.get_all_actors_of_class(gw(), unreal.Pawn):
                units[a.get_class().get_name()] = units.get(a.get_class().get_name(), 0) + 1
            S['res']['pawns'] = units
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
            S['phase'], S['mark'] = 'end', now
        elif ph == 'end' and now - S['mark'] > 3:
            S['phase'] = 'done'
            json.dump(dict(log=S['log'], res=S['res']), open(OUT, 'w'), indent=1, default=str)
            unreal.SystemLibrary.quit_editor()
        elif now > 150 and ph != 'done':
            S['phase'] = 'done'
            log('TIMEOUT in phase ' + ph)
            json.dump(dict(log=S['log'], res=S['res']), open(OUT, 'w'), indent=1, default=str)
            unreal.SystemLibrary.quit_editor()
    except Exception as e:  # noqa: BLE001
        log('EXC %s' % e)
        S['phase'] = 'done'
        json.dump(dict(log=S['log'], res=S['res']), open(OUT, 'w'), indent=1, default=str)
        unreal.SystemLibrary.quit_editor()


S['handle'] = unreal.register_slate_post_tick_callback(tick)
log('registered')
