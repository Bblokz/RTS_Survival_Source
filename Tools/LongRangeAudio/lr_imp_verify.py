"""Long-range IMPACT rollout, in-engine check (never saves).

Throwaway editor, deterministic audio (nothing reaches the speakers):
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_SoundRange
      -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio/lr_imp_verify.py" -unattended -nosplash
      -nullrhi -deterministicaudio -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=<log>
1. If DA_FarLaunchAudio has no impact entries yet (it could not be saved while another editor held it), puts them on
   the loaded asset IN MEMORY (same data as lr_imp_build.py stage data); nothing is saved.
2. PIE + battle start. Static checks through UFarLaunchAudioSubsystem: PlayImpactSound of test cues at 10/60/200 m from
   the attenuation listener (world origin in -nullrhi PIE) with au.Debug.ListWaves after each; PlayImpactFarLayer's returned
   attenuation for a cannon (near attenuation), a small-arms weapon on a shared cue (own attenuation, no far layer) and
   with RTS.Audio.FarImpactLayers 0 (own attenuation).
3. Real weapons: for ~40 s of the map's battles, counts far impact waves (SW_FarImp_) in au.Debug.ListWaves and checks
   the attenuation on the weapons' pooled impact audio components.
Result: Saved/LongRangeAudio/rollout_impacts/verify.json (+ ListWaves lines in the log)
"""
import json
import os
import time

import unreal

IMP = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout_impacts/'
OUT = IMP + os.environ.get('LR_VERIFY_OUT', 'verify.json')
CAT = {e['id']: e for e in json.load(open(IMP + 'catalog.json'))}
FAR_LAYERS = '/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers'
SETTINGS = FAR_LAYERS + '/Impacts/Settings'
CLASS_ENUM = {'SmallCaliber': 'SMALL_CALIBER', 'Medium': 'MEDIUM', 'Heavy': 'HEAVY', 'SuperHeavy': 'SUPER_HEAVY'}
SMALL_ARMS_ATT = '/Game/RTS_Survival/Sounds/Settings/SmallArms/Att_SmallArms_WeaponImpact'
WEAPON_ATT = {'Medium': '/Game/RTS_Survival/Sounds/Settings/MediumCaliber/Att_MediumCaliber_WeaponImpact'}
TEST = os.environ.get('LR_VERIFY_TEST', 'MediumCaliber_SandImpact,SuperHeavy_SandImpact,SmallCaliber_SandImpact').split(',')
DISTS = [int(d) for d in os.environ.get('LR_VERIFY_DISTS', '10,60,200').split(',')]
REPEAT = int(os.environ.get('LR_VERIFY_REPEAT', '1'))
S = {'phase': 'start', 't0': time.time(), 'mark': 0.0, 'i': 0, 'n': 0, 'log': [], 'res': {}}


def log(msg):
    S['log'].append('%.1f %s' % (time.time() - S['t0'], msg))
    unreal.log_warning('LR_IMPCHECK ' + str(msg))


def gw():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def cmd(c):
    unreal.SystemLibrary.execute_console_command(gw(), c)


def cue(cid):
    return unreal.load_asset(CAT[cid]['cue'].split('.')[0])


def sub():
    if 'sub' not in S:
        for o in unreal.ObjectIterator(unreal.FarLaunchAudioSubsystem):
            if o.get_world() == gw():
                S['sub'] = o
    return S['sub']


def ensure_impact_data():
    da = unreal.load_asset(FAR_LAYERS + '/DA_FarLaunchAudio')
    have = len(da.get_editor_property('far_layers_by_impact_sound'))
    S['res']['da_impact_layers_on_disk'] = have
    S['res']['da_launch_layers'] = len(da.get_editor_property('far_layers_by_launch_sound'))
    if have:
        return
    layers = unreal.Map(unreal.SoundBase, unreal.FarLaunchSound)
    for cid, e in CAT.items():
        spec = json.load(open(IMP + 'specs/%s.json' % cid))
        far_id = spec.get('same_as') or cid
        far = unreal.load_asset('%s/Impacts/%s/S_FarImp_%s' % (FAR_LAYERS, far_id, far_id))
        entry = unreal.FarLaunchSound()
        entry.set_editor_property('far_sound', far)
        entry.set_editor_property('size_class', getattr(unreal.FarLaunchSizeClass, CLASS_ENUM[e['cls']]))
        layers[unreal.load_asset(e['cue'].split('.')[0])] = entry
    da.set_editor_property('far_layers_by_impact_sound', layers)
    sizes = unreal.Map(unreal.FarLaunchSizeClass, unreal.FarLaunchSizeClassAudio)
    for cls, en in CLASS_ENUM.items():
        a = unreal.FarLaunchSizeClassAudio()
        a.set_editor_property('near_attenuation', unreal.load_asset(SETTINGS + '/Att_ImpactNear_' + cls))
        a.set_editor_property('far_attenuation', unreal.load_asset(SETTINGS + '/Att_ImpactFar_' + cls))
        a.set_editor_property('far_concurrency', unreal.load_asset(SETTINGS + '/SC_FarImpact_' + cls))
        sizes[getattr(unreal.FarLaunchSizeClass, en)] = a
    da.set_editor_property('impact_size_classes', sizes)
    excl = unreal.Set(unreal.SoundAttenuation)
    excl.add(unreal.load_asset(SMALL_ARMS_ATT))
    da.set_editor_property('impact_attenuations_without_far_layer', excl)
    S['res']['da_impact_layers_in_memory'] = len(layers)
    log('impact data set in memory: %d layers' % len(layers))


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
    if pawn:
        log('pawn at %s' % pawn.get_actor_location())
    for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
        if 'SoundRangeEmitter' in a.get_class().get_name():
            a.set_editor_property('bEnabled', False)


def listener_loc():
    """In -nullrhi PIE the attenuation listener stays at the world origin (no viewport; RTSAudioMixSubsystem's ground
    ear does not apply): measured, the near layers fall silent exactly at their class distance from the origin."""
    return unreal.Vector(0.0, 0.0, 0.0)


def name_of(obj):
    return obj.get_name() if obj else None


def static_checks():
    s = sub()
    r = {}
    medium_att = unreal.load_asset(WEAPON_ATT['Medium'])
    small_att = unreal.load_asset(SMALL_ARMS_ATT)
    loc = unreal.Vector(30000.0, 0, 0)
    r['has_far_layer'] = {cid: bool(s.has_impact_far_layer(cue(cid))) for cid in CAT}
    r['cannon_returns'] = name_of(s.play_impact_far_layer(cue('MediumCaliber_SandImpact'), loc, medium_att))
    r['small_arms_shared_cue_returns'] = name_of(s.play_impact_far_layer(cue('SmallCaliber_StoneImpact'), loc,
                                                                         small_att))
    r['small_arms_cue_has_far_layer'] = bool(s.has_impact_far_layer(
        unreal.load_asset('/Game/RTS_Survival/ImpactSfxVfx/0Bulllet/Bounce/Cue_SmallArms_Bounce')))
    cmd('RTS.Audio.FarImpactLayers 0')
    r['cvar_off_returns'] = name_of(s.play_impact_far_layer(cue('MediumCaliber_SandImpact'), loc, medium_att))
    r['cvar_off_has_far_layer'] = bool(s.has_impact_far_layer(cue('MediumCaliber_SandImpact')))
    cmd('RTS.Audio.FarImpactLayers 1')
    r['launch_still_has_far_layer'] = bool(s.has_far_layer(unreal.load_asset(
        '/Game/RTS_Survival/Sounds/WeaponSounds/HeavyCaliber/Flak88/S_FireWeapon_Flak88')))
    S['res']['static'] = r
    log('static %s' % {k: v for k, v in r.items() if k != 'has_far_layer'})
    log('has_far_layer false for: %s' % [k for k, v in r['has_far_layer'].items() if not v])


def pool_attenuations():
    """Attenuation on pooled impact audio components (owned by WorldSettings) per sound."""
    w = gw()
    out = {}
    for comp in unreal.ObjectIterator(unreal.AudioComponent):
        if comp.get_world() != w or comp.get_owner() is None or 'WorldSettings' not in comp.get_owner().get_name():
            continue
        snd = comp.get_editor_property('sound')
        att = comp.get_editor_property('attenuation_settings')
        if snd is None:
            continue
        key = '%s -> %s' % (snd.get_name(), name_of(att))
        out[key] = out.get(key, 0) + 1
    return out


def play_at(cid, d):
    # distances from the attenuation listener (world origin in -nullrhi PIE), along -Y
    p = listener_loc()
    loc = unreal.Vector(p.x, p.y - d * 100.0, p.z)
    weapon_att = unreal.load_asset(WEAPON_ATT['Medium'])
    if os.environ.get('LR_VERIFY_MODE') == 'skip':
        # far layer at the player controller's ear (the camera pawn): inside the silent radius -> skipped; the
        # -nullrhi audio listener is at the origin (~50 m away), where the far layer would be audible if it played
        pawn = unreal.GameplayStatics.get_player_pawn(gw(), 0).get_actor_location()
        cmd('RTS.Audio.SkipSilentFarLayers %d' % (0 if S['i'] % 2 == 0 else 1))
        sub().play_impact_far_layer(cue(cid), pawn, weapon_att)
        S['last'] = '%s at the ear, skip cvar %d' % (cid, 0 if S['i'] % 2 == 0 else 1)
        log('PLAY ' + S['last'])
        return
    if os.environ.get('LR_VERIFY_MODE') == 'pool':
        # like FWeaponImpactPool: far layer from the subsystem, close-up sound on an audio component with the returned
        # attenuation
        att = sub().play_impact_far_layer(cue(cid), loc, weapon_att)
        comp = unreal.GameplayStatics.spawn_sound_at_location(gw(), cue(cid), loc, unreal.Rotator(), 1, 1, 0, att)
        log('pool-style near on %s playing=%s' % (name_of(att), comp.is_playing() if comp else None))
    else:
        unreal.FarLaunchAudioSubsystem.play_impact_sound(sub(), cue(cid), loc, weapon_att, None)
    S['last'] = '%s at %d m' % (cid, d)
    log('PLAY ' + S['last'])


def steps():
    out = [('data', ensure_impact_data), ('static', static_checks)]
    for cid in TEST:
        for d in DISTS:
            out += [('play', (cid, d))] * REPEAT
    out.append(('battle', start_game))
    return out


STEPS = steps()


def finish():
    S['phase'] = 'done'
    json.dump(dict(log=S['log'], res=S['res']), open(OUT, 'w'), indent=1, default=str)
    unreal.SystemLibrary.quit_editor()


def tick(_dt):
    try:
        now = time.time() - S['t0']
        ph = S['phase']
        if ph == 'start' and now > 8:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'pie', now
        elif ph == 'pie' and gw() is not None and now - S['mark'] > 8:
            if unreal.GameplayStatics.is_game_paused(gw()):
                unreal.GameplayStatics.set_game_paused(gw(), False)
            S['res']['listener_pawn'] = str(listener_loc())
            S['phase'], S['mark'] = 'steps', now
        elif ph == 'steps' and now - S['mark'] > float(os.environ.get('LR_VERIFY_GAP', '2.5')):
            if S['i'] >= len(STEPS):
                S['phase'], S['mark'] = 'battle', now
                return
            kind, arg = STEPS[S['i']]
            S['i'] += 1
            S['mark'] = now
            if kind == 'play':
                play_at(*arg)
                S['phase'] = 'list'
            else:
                arg()
        elif ph == 'list' and now - S['mark'] > 0.3:
            log('LIST after ' + S['last'])
            cmd('au.Debug.ListWaves')
            S['phase'] = 'steps'
        elif ph == 'battle' and now - S['mark'] > 4:
            S['n'] += 1
            S['mark'] = now
            log('BATTLE sample %d' % S['n'])
            cmd('au.Debug.ListWaves')
            if S['n'] in (5, 10):
                S['res']['pool_attenuations_%d' % S['n']] = pool_attenuations()
            if S['n'] >= 10:
                unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
                S['phase'], S['mark'] = 'end', now
        elif ph == 'end' and now - S['mark'] > 3:
            finish()
        elif now > 300 and ph != 'done':
            log('TIMEOUT in ' + ph)
            finish()
    except Exception as e:  # noqa: BLE001
        log('EXC %s' % e)
        finish()


S['handle'] = unreal.register_slate_post_tick_callback(tick)
log('registered')
