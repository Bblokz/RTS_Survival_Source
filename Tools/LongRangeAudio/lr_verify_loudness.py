"""In-engine check of Calibre Loudness (never saves).

Throwaway editor:
  UnrealEditor.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_SoundRange
      -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio/lr_verify_loudness.py" -unattended -nosplash
      -nullrhi -deterministicaudio -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=<log>
Starts PIE and asks UFarLaunchAudioSubsystem::GetLaunchVolumeMultiplier for every analysed cue (default calibre and a
few forced weapon calibres), with RTS.Audio.CalibreLoudness 1 and 0, and compares with the expected value from
analysis.json + the settings. Plays a few cues through PlayLaunchSound so a crash would show. Result:
Saved/LongRangeAudio/loudness/verify.json.
"""
import json
import math
import time

import unreal

R = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/loudness/'
S = {'phase': 'start', 't0': time.time(), 'mark': 0.0, 'log': []}


def log(msg):
    S['log'].append('%.1f %s' % (time.time() - S['t0'], msg))
    unreal.log_warning('LR_LOUDCHECK ' + str(msg))


def gw():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def cmd(c):
    unreal.SystemLibrary.execute_console_command(gw(), c)


def sub():
    w = gw()
    for o in unreal.ObjectIterator(unreal.FarLaunchAudioSubsystem):
        if o.get_world() == w:
            return o
    return None


DEFAULTS = dict(reference_shot_level_db=-5.0, non_cannon_offset_db=0.0, min_boost_calibre_mm=20.0,
                max_boost_calibre_mm=152.0, top_calibre_boost_db=13.5, calibre_boost_exponent=1.4,
                autocannon_offset_db=2.0, large_calibre_threshold_mm=50.0, large_calibre_extra_db=3.0)


def expected(entry, settings, calibre):
    grp = entry.get_editor_property('loudness_group')
    G = unreal.LaunchLoudnessGroup
    if grp == G.NONE:
        return 1.0
    t = settings.get('reference_shot_level_db') + entry.get_editor_property('level_offset_db')
    if grp == G.NON_CANNON:
        t += settings.get('non_cannon_offset_db')
    else:
        cal = calibre if calibre > 0 else entry.get_editor_property('default_calibre_mm')
        mn, mx = settings.get('min_boost_calibre_mm'), settings.get('max_boost_calibre_mm')
        a = min(max((cal - mn) / max(1.0, mx - mn), 0.0), 1.0)
        t += settings.get('top_calibre_boost_db') * a ** settings.get('calibre_boost_exponent')
        if cal >= settings.get('large_calibre_threshold_mm'):
            t += settings.get('large_calibre_extra_db')
        if grp == G.AUTOCANNON:
            t += settings.get('autocannon_offset_db')
    return 10 ** ((t - entry.get_editor_property('measured_shot_level_db')) / 20)


def run_checks():
    s = sub()
    cues = json.load(open(R + 'cues.json'))
    # URTSAudioDeveloperSettings is not BlueprintType, so Python only sees its DeveloperSettings base: use the C++
    # defaults (Config/*.ini overrides none of them).
    settings = DEFAULTS
    da = unreal.load_asset('/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers/DA_FarLaunchAudio')
    layers = da.get_editor_property('far_layers_by_launch_sound')
    by_path = {k.get_path_name(): k for k in layers.keys() if k is not None}
    res = {'cues': {}, 'mismatch': [], 'off_not_one': []}
    for cid, c in cues.items():
        key = by_path.get(c['cue'])
        if key is None:
            continue
        entry = layers[key]
        row = {}
        for cal in (0.0, 20.0, 88.0, 152.0):
            got = s.get_launch_volume_multiplier(key, cal)
            exp = expected(entry, settings, cal)
            row['cal%d' % cal] = [round(got, 4), round(exp, 4)]
            if abs(got - exp) > 1e-3 * max(1.0, exp):
                res['mismatch'].append([cid, cal, got, exp])
        row['group'] = str(entry.get_editor_property('loudness_group'))
        res['cues'][cid] = row
    cmd('RTS.Audio.CalibreLoudness 0')
    for cid, c in cues.items():
        key = by_path.get(c['cue'])
        if key is not None and abs(s.get_launch_volume_multiplier(key, 88.0) - 1.0) > 1e-6:
            res['off_not_one'].append(cid)
    cmd('RTS.Audio.CalibreLoudness 1')
    pawn = unreal.GameplayStatics.get_player_pawn(gw(), 0)
    loc = pawn.get_actor_location() if pawn else unreal.Vector(0, 0, 0)
    for cid in ('Flak88', 'BrummbarFire', '20MM_Auto', 'PanzerFaust'):
        key = by_path.get(cues[cid]['cue'])
        unreal.FarLaunchAudioSubsystem.play_launch_sound_at_location(gw(), key, loc + unreal.Vector(2000, 0, 0), None,
                                                                       None, 88.0)
    res['n'] = len(res['cues'])
    res['impact_entries'] = len(da.get_editor_property('far_layers_by_impact_sound'))
    res['launch_entries'] = len(layers)
    log('checked %d cues, mismatches %d, off!=1 %d' % (res['n'], len(res['mismatch']), len(res['off_not_one'])))
    return res


def tick(_dt):
    try:
        now = time.time() - S['t0']
        if S['phase'] == 'start' and now > 8:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'pie', now
        elif S['phase'] == 'pie' and gw() is not None and sub() is not None and now - S['mark'] > 6:
            res = run_checks()
            res['log'] = S['log']
            json.dump(res, open(R + 'verify.json', 'w'), indent=1)
            S['phase'], S['mark'] = 'end', now
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
        elif S['phase'] == 'end' and now - S['mark'] > 3:
            S['phase'] = 'done'
            unreal.SystemLibrary.quit_editor()
        elif now > 180 and S['phase'] != 'done':
            S['phase'] = 'done'
            log('TIMEOUT')
            json.dump(dict(log=S['log']), open(R + 'verify.json', 'w'), indent=1)
            unreal.SystemLibrary.quit_editor()
    except Exception as e:  # noqa: BLE001
        log('EXC %s' % e)
        S['phase'] = 'done'
        json.dump(dict(log=S['log']), open(R + 'verify.json', 'w'), indent=1)
        unreal.SystemLibrary.quit_editor()


S['handle'] = unreal.register_slate_post_tick_callback(tick)
log('registered')
