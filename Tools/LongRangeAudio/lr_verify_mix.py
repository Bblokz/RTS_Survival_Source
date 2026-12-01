"""Battle mix check (ground ear, glue/limiter, ducking) by measurement. Never saves.

Throwaway RENDERED editor (the listener only updates with a renderer), deterministic audio (nothing to speakers):
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_SoundRange
      -ExecCmds="py <this>" -unattended -nosplash -RenderOffscreen -ResX=1280 -ResY=720 -deterministicaudio
      -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=<log>
Clears the map's units, then plays through UFarLaunchAudioSubsystem: a Kar98 every 0.6 s 5 m from the camera's ground
point and a Tiger 88 every 2.5 s at 15 m (or 180 m). Each phase records the SFX and Bus submixes to
Saved/LongRangeAudio/mixcheck/<phase>_<submix>.wav; lr_mix_analyze.py measures them.
"""
import json
import os
import time

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/mixcheck/'
MIX = '/Game/RTS_Survival/Sounds/Settings/Mix/'
KAR = '/Game/RTS_Survival/Sounds/WeaponSounds/SmallArms/Rifles/German/Kar/S_FireWeapon_Kar'
TIGER = '/Game/RTS_Survival/Sounds/WeaponSounds/HeavyCaliber/Flak88/S_FireWeapon_Flak88'
PHASE_SECONDS = 8.0
# name, cvars, tiger distance (m), camera arm length (cm), kar distance (m)
PHASES_ALL = [
    ('duck_near', {'RTS.Audio.Ducking': 1, 'RTS.Audio.MixGlue': 1, 'RTS.Audio.GroundEar': 1}, 15, 3000, 5),
    ('noduck_near', {'RTS.Audio.Ducking': 0, 'RTS.Audio.MixGlue': 1, 'RTS.Audio.GroundEar': 1}, 15, 3000, 5),
    ('duck_far', {'RTS.Audio.Ducking': 1, 'RTS.Audio.MixGlue': 1, 'RTS.Audio.GroundEar': 1}, 180, 3000, 5),
    ('noglue_near', {'RTS.Audio.Ducking': 0, 'RTS.Audio.MixGlue': 0, 'RTS.Audio.GroundEar': 1}, 15, 3000, 5),
    ('ear_on_zoomout', {'RTS.Audio.Ducking': 0, 'RTS.Audio.MixGlue': 1, 'RTS.Audio.GroundEar': 1}, 0, 5200, 30),
    ('ear_off_zoomout', {'RTS.Audio.Ducking': 0, 'RTS.Audio.MixGlue': 1, 'RTS.Audio.GroundEar': 0}, 0, 5200, 30),
]
# one phase per editor launch: in long -deterministicaudio sessions the audio clock falls behind and recordings go
# silent, single short phases record cleanly
PHASES = [p for p in PHASES_ALL if p[0] == os.environ.get('LR_MIX_PHASE')] or PHASES_ALL[:1]
S = {'phase': 'start', 't0': time.time(), 'i': -1, 'mark': 0.0, 'next_kar': 0.0, 'next_tiger': 0.0, 'log': [],
     'events': {}}


def log(msg):
    S['log'].append('%.2f %s' % (time.time() - S['t0'], msg))
    unreal.log_warning('LR_MIXCHECK ' + str(msg))


def gw():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def cmd(c):
    unreal.SystemLibrary.execute_console_command(gw(), c)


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
    pawn = unreal.GameplayStatics.get_player_pawn(w, 0)
    n = 0
    for p in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Pawn):
        if p != pawn:
            p.destroy_actor()
            n += 1
    for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
        if 'SoundRangeEmitter' in a.get_class().get_name():
            a.set_editor_property('bEnabled', False)
    log('started; removed %d units' % n)


def pawn_loc():
    return unreal.GameplayStatics.get_player_pawn(gw(), 0).get_actor_location()


def set_arm(length):
    pawn = unreal.GameplayStatics.get_player_pawn(gw(), 0)
    for c in pawn.get_components_by_class(unreal.SpringArmComponent):
        c.set_editor_property('target_arm_length', float(length))


def play(path, dist_m):
    p = pawn_loc() + unreal.Vector(dist_m * 100.0, 0, 0)
    unreal.FarLaunchAudioSubsystem.play_launch_sound_at_location(gw(), unreal.load_asset(path), p, None, None)


def submixes():
    return {'SFX': unreal.load_asset(MIX + 'SMX_RTS_SFX'), 'Bus': unreal.load_asset(MIX + 'SMX_RTS_Bus'),
            'Heavy': unreal.load_asset(MIX + 'SMX_RTS_WeaponsHeavy'),
            'Master': unreal.load_asset('/Engine/EngineSounds/Submixes/MasterSubmixDefault')}


def begin_phase(now):
    name, cvars, tiger_m, arm, kar_m = PHASES[S['i']]
    for k, v in cvars.items():
        cmd('%s %d' % (k, v))
    set_arm(arm)
    S['mark'] = now
    S['next_kar'] = now + 0.3
    S['next_tiger'] = now + 1.0 if tiger_m > 0 else 1e9
    S['events'][name] = {'kar': [], 'tiger': [], 'tiger_m': tiger_m, 'kar_m': kar_m, 'arm': arm}
    # only the engine master records in this run mode (our submixes are in the path but record silence);
    # music is muted so the master holds just the test shots
    unreal.load_asset(MIX + 'SMX_RTS_Music').set_submix_output_volume(gw(), 0.0)
    if S['i'] == 0:
        # one continuous recording; phases are told apart by the silent gaps between them
        submixes()['Master'].start_recording_output(gw(), 200.0)
    log('phase %s' % name)


def end_phase():
    name = PHASES[S['i']][0]
    if S['i'] == len(PHASES) - 1:
        submixes()['Master'].stop_recording_output(gw(), unreal.AudioRecordingExportType.WAV_FILE, '%s_Master' % name, OUT)


def tick(_dt):
    try:
        now = time.time() - S['t0']
        ph = S['phase']
        if ph == 'start' and now > 8:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'pie', now
        elif ph == 'pie' and gw() is not None and now - S['mark'] > 6:
            start_game()
            S['phase'], S['mark'] = 'settle', now
        elif ph == 'settle' and now - S['mark'] > 3:
            S['i'] = 0
            S['phase'] = 'run'
            begin_phase(now)
        elif ph == 'run':
            name, _c, tiger_m, _a, kar_m = PHASES[S['i']]
            rel = now - S['mark']
            if now >= S['next_kar']:
                play(KAR, kar_m)
                S['events'][name]['kar'].append(round(rel, 3))
                S['next_kar'] = now + 0.6
            if now >= S['next_tiger']:
                play(TIGER, tiger_m)
                S['events'][name]['tiger'].append(round(rel, 3))
                S['next_tiger'] = now + 2.5
            if 3.0 < rel < 3.1 and not S.get('listed_' + name):
                S['listed_' + name] = True
                cmd('au.Debug.ListWaves')
                kar = unreal.load_asset(KAR)
                sc = kar.get_editor_property('sound_class_object')
                log('kar class %s ear %s' % (sc.get_name() if sc else None, pawn_loc()))
            if rel > PHASE_SECONDS:
                end_phase()
                S['i'] += 1
                if S['i'] >= len(PHASES):
                    S['phase'], S['mark'] = 'end', now
                    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
                else:
                    S['phase'], S['mark'] = 'gap', now
        elif ph == 'gap' and now - S['mark'] > 4.0:
            S['phase'] = 'run'
            begin_phase(now)
        elif ph == 'end' and now - S['mark'] > 4:
            S['phase'] = 'done'
            json.dump(dict(log=S['log'], events=S['events']), open(OUT + 'events_%s.json' % PHASES[0][0], 'w'), indent=1)
            unreal.SystemLibrary.quit_editor()
        elif now > 260 and ph != 'done':
            S['phase'] = 'done'
            log('TIMEOUT in ' + ph)
            json.dump(dict(log=S['log'], events=S['events']), open(OUT + 'events_%s.json' % PHASES[0][0], 'w'), indent=1)
            unreal.SystemLibrary.quit_editor()
    except Exception as e:  # noqa: BLE001
        log('EXC %s' % e)
        S['phase'] = 'done'
        json.dump(dict(log=S['log'], events=S['events']), open(OUT + 'events_%s.json' % PHASES[0][0], 'w'), indent=1)
        unreal.SystemLibrary.quit_editor()


S['handle'] = unreal.register_slate_post_tick_callback(tick)
log('registered')
