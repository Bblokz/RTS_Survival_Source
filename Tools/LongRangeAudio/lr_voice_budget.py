"""UT_SoundRange battles: how many voices play at once, and does the 96-voice cap drop any? (never saves)

Throwaway editor, no GPU, deterministic audio (nothing reaches the speakers):
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_SoundRange
      -ExecCmds="py <this>" -unattended -nosplash -nullrhi -deterministicaudio -DisablePlugins=Fab,BpGeneratorUltimate
      -NoLiveCoding -abslog=<log>
Starts PIE, clicks the difficulty picker, moves the camera pawn (and the listener) onto the densest infantry cluster so small arms
play right under the ear, then every 0.5 s for ~160 s runs ListWaves (re-aiming the ear every 15 s). In the log, the first listed index of each listing
is the number of voices the cap dropped, "Total: N" the voices playing. lr_voice_budget_parse.py reads the log.
"""
import json
import time

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/voicebudget/voice_budget.json'
INFANTRY_ZONE = (4400.0, -2201.0)
ZONES = {'Infantry': INFANTRY_ZONE, 'Tanks': (-8600.0, 15299.0), 'HeavyArtillery': (14400.0, -19701.0)}
SAMPLE_SECONDS = 0.5
SAMPLE_COUNT = 320
# re-aim the ear at the densest infantry cluster this often (samples), so it stays on the fight
REAIM_EVERY = 30
CLUSTER_RADIUS_CM = 4000.0
S = {'phase': 'start', 't0': time.time(), 'mark': 0.0, 'n': 0, 'log': [], 'alive': []}


def log(msg):
    S['log'].append('%.2f %s' % (time.time() - S['t0'], msg))
    unreal.log_warning('LR_VOICEBUDGET ' + str(msg))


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


def densest_infantry_point(camera):
    """Location of the infantry soldier with the most other pawns within CLUSTER_RADIUS_CM, plus a short summary."""
    pawns = [p for p in unreal.GameplayStatics.get_all_actors_of_class(gw(), unreal.Pawn) if p != camera]
    locs = [(p, p.get_actor_location()) for p in pawns]
    infantry = [(p, l) for p, l in locs if isinstance(p, unreal.Character)]
    best, best_n = None, -1
    for p, l in infantry:
        n = sum(1 for _, o in locs if (o - l).length() < CLUSTER_RADIUS_CM)
        if n > best_n:
            best, best_n = l, n
    return best, best_n, len(pawns), len(infantry)


def place_ear():
    """Camera pawn onto the densest infantry fight; the ground ear rides the pawn, the listener override pins the ear."""
    w = gw()
    pawn = unreal.GameplayStatics.get_player_pawn(w, 0)
    pc = unreal.GameplayStatics.get_player_controller(w, 0)
    if pawn is None or pc is None:
        log('no pawn/controller: %s %s' % (pawn, pc))
        return
    point, near, n_pawns, n_inf = densest_infantry_point(pawn)
    log('pawns %d infantry %d densest cluster %d at %s' % (n_pawns, n_inf, near, point))
    if point is None:
        return
    z = pawn.get_actor_location().z
    pawn.set_actor_location(unreal.Vector(point.x, point.y, z), False, True)
    try:
        root = pawn.get_editor_property('root_component')
        pc.set_audio_listener_override(root, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    except Exception as e:  # noqa: BLE001
        log('listener override failed: %s' % e)


def census():
    counts = {z: 0 for z in ZONES}
    for p in unreal.GameplayStatics.get_all_actors_of_class(gw(), unreal.Pawn):
        loc = p.get_actor_location()
        for z, (x, y) in ZONES.items():
            if abs(loc.x - x) < 9000 and abs(loc.y - y) < 9000:
                counts[z] += 1
    return counts


def finish(reason):
    S['phase'] = 'done'
    log('finish: %s' % reason)
    json.dump(dict(log=S['log'], alive=S['alive']), open(OUT, 'w'), indent=1, default=str)
    unreal.SystemLibrary.quit_editor()


def tick(_dt):
    try:
        now = time.time() - S['t0']
        ph = S['phase']
        if ph == 'start' and now > 8:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'pie', now
        elif ph == 'pie' and gw() is not None and now - S['mark'] > 5:
            start_game()
            place_ear()
            S['phase'], S['mark'] = 'run', now
        elif ph == 'run' and now - S['mark'] > SAMPLE_SECONDS:
            S['n'] += 1
            S['mark'] = now
            if S['n'] % REAIM_EVERY == 1:
                place_ear()
            log('LISTWAVES %d' % S['n'])
            unreal.SystemLibrary.execute_console_command(gw(), 'au.Debug.ListWaves')
            if S['n'] >= SAMPLE_COUNT:
                unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
                S['phase'], S['mark'] = 'end', now
        elif ph == 'end' and now - S['mark'] > 3:
            finish('ok')
        elif now > 420 and ph != 'done':
            finish('TIMEOUT in ' + ph)
    except Exception as e:  # noqa: BLE001
        log('EXC %s' % e)
        finish('exception')


S['handle'] = unreal.register_slate_post_tick_callback(tick)
log('registered')
