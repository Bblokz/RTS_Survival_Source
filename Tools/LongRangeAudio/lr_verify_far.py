"""Long-range rollout, in-engine check of the far-layer system (never saves).

Throwaway editor, from PowerShell (deterministic audio: nothing reaches the speakers):
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_SoundRange
      -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio/lr_verify_far.py" -unattended -nosplash
      -nullrhi -deterministicaudio -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=<log>
Starts PIE, silences the map's demo emitters, then plays launch cues through UFarLaunchAudioSubsystem at 8 m and
300 m from the camera and dumps au.Debug.ListWaves after each, plus HasFarLayer for every catalog cue and with
RTS.Audio.FarLaunchLayers 0. Result: Saved/LongRangeAudio/rollout/verify_far.json (+ ListWaves lines in the log).
"""
import json
import time

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout/verify_far.json'
CAT = json.load(open('D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout/catalog.json'))
TEST = ['Kar', 'PumaMG', 'Flak88', 'E75_Donnerschlag']
DISTS = [8, 40, 150, 300]
S = {'phase': 'start', 't0': time.time(), 'mark': 0.0, 'i': 0, 'log': [], 'res': {}}


def log(msg):
    S['log'].append('%.1f %s' % (time.time() - S['t0'], msg))
    unreal.log_warning('LR_FARCHECK ' + str(msg))


def gw():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def cmd(c):
    unreal.SystemLibrary.execute_console_command(gw(), c)


def sub():
    if 'sub' not in S:
        w = gw()
        for o in unreal.ObjectIterator(unreal.FarLaunchAudioSubsystem):
            if o.get_world() == w:
                S['sub'] = o
    return S['sub']


def cue(cid):
    e = [c for c in CAT if c['id'] == cid][0]
    return unreal.load_asset(e['cue'].split('.')[0])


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
    for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
        if 'SoundRangeEmitter' in a.get_class().get_name():
            a.set_editor_property('bEnabled', False)
    log('started, paused=%s' % unreal.GameplayStatics.is_game_paused(w))


def camera_loc():
    cam = unreal.GameplayStatics.get_player_camera_manager(gw(), 0)
    return cam.get_camera_location()


def play(cid, dist_m):
    c = cue(cid)
    # -nullrhi PIE: the audio listener stays at the world origin, so distances are measured from there
    loc = unreal.Vector(dist_m * 100.0, 0, 0)
    unreal.FarLaunchAudioSubsystem.play_launch_sound(sub(), c, loc, None, None)
    log('play %s at %d m (has far layer %s)' % (cid, dist_m, sub().has_far_layer(c)))
    cmd('au.Debug.ListWaves')


def tick(_dt):
    try:
        now = time.time() - S['t0']
        ph = S['phase']
        if ph == 'start' and now > 8:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'pie', now
        elif ph == 'pie' and gw() is not None and now - S['mark'] > 5:
            start_game()
            S['res']['has_far_layer'] = {c['id']: bool(sub().has_far_layer(unreal.load_asset(c['cue'].split('.')[0])))
                                         for c in CAT}
            S['res']['camera'] = str(camera_loc())
            S['phase'], S['mark'] = 'play', now
        elif ph == 'play' and now - S['mark'] > 0.6:
            if S['i'] >= len(TEST) * len(DISTS):
                cmd('RTS.Audio.FarLaunchLayers 0')
                S['res']['has_far_layer_cvar_off'] = bool(sub().has_far_layer(cue('Flak88')))
                cmd('RTS.Audio.FarLaunchLayers 1')
                S['phase'], S['mark'] = 'end', now
                unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
                return
            cid = TEST[S['i'] // len(DISTS)]
            play(cid, DISTS[S['i'] % len(DISTS)])
            S['i'] += 1
            S['mark'] = now
        elif ph == 'end' and now - S['mark'] > 3:
            S['phase'] = 'done'
            json.dump(dict(log=S['log'], res=S['res']), open(OUT, 'w'), indent=1, default=str)
            unreal.SystemLibrary.quit_editor()
        elif now > 200 and ph != 'done':
            S['phase'] = 'done'
            log('TIMEOUT in ' + ph)
            json.dump(dict(log=S['log'], res=S['res']), open(OUT, 'w'), indent=1, default=str)
            unreal.SystemLibrary.quit_editor()
    except Exception as e:  # noqa: BLE001
        log('EXC %s' % e)
        S['phase'] = 'done'
        json.dump(dict(log=S['log'], res=S['res']), open(OUT, 'w'), indent=1, default=str)
        unreal.SystemLibrary.quit_editor()


S['handle'] = unreal.register_slate_post_tick_callback(tick)
log('registered')
