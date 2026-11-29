"""In-game pictures of the ridge town (PIE in the throwaway editor, fog-of-war post process off, camera pawn moved to
each spot), plus one ortho top-down capture of the whole ridge. exec after rear_lib + town_build.
Writes Saved/IntroTown/shots/ig_*.png and top_town.png. Set SPOTS_ONLY = [names] before exec to retake a few."""
import os
import time

SHOTS = 'D:/UE5Projects/RTS_Survival/Saved/IntroTown/shots/'
os.makedirs(SHOTS, exist_ok=True)
shot_top('top_town', (-4000.0, -20000.0), 24000.0, 2048, unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
unreal.SystemLibrary.execute_console_command(world(), 't.IdleWhenNotForeground 0')
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
les.editor_request_begin_play()
_s = {'n': 0, 't': time.time(), 'stage': 1, 'i': 0}
# (name, x, y, yaw): yaw 0 = the game's own camera direction (looking +X); -90 looks at the map edge
SPOTS = [('ig_gate', -5780.0, -18200.0, 0.0), ('ig_east_street', 1200.0, -20600.0, 0.0),
         ('ig_east_far', 4300.0, -20700.0, 0.0), ('ig_west_top', -10900.0, -20700.0, 0.0),
         ('ig_stug', -2300.0, -21300.0, 0.0), ('ig_farm_lane', -13900.0, -18800.0, 0.0),
         ('ig_ridge_north', -2000.0, -16400.0, 0.0), ('ig_edge_view', 1400.0, -19200.0, -60.0),
         ('ig_plain_gate', -5800.0, -14000.0, 0.0)]
try:
    SPOTS = [s for s in SPOTS if s[0] in SPOTS_ONLY]
except NameError:
    pass


def _defer():
    _s['n'] += 1
    now = time.time()
    gw = ues.get_game_world()
    if gw is None:
        return now - _s['t'] > 180
    if unreal.GameplayStatics.is_game_paused(gw) and _s['n'] % 50 == 0:
        unreal.GameplayStatics.set_game_paused(gw, False)
    game_t = unreal.GameplayStatics.get_time_seconds(gw)
    if _s['stage'] == 1 and game_t > 12.0:
        unreal.SystemLibrary.execute_console_command(gw, 'ShowFlag.PostProcessMaterial 0')
        _s['stage'], _s['mark'], _s['moved'] = 2, game_t, False
        return False
    if _s['stage'] == 2:
        i = _s['i']
        if i >= len(SPOTS):
            les.editor_request_end_play()
            return True
        name, x, y, yaw = SPOTS[i]
        if not _s['moved']:
            pawn = unreal.GameplayStatics.get_player_pawn(gw, 0)
            pawn.set_actor_location(unreal.Vector(x, y, gz(x, y) + 43.0), False, False)
            pawn.set_actor_rotation(unreal.Rotator(0.0, 0.0, yaw), False)
            _s['moved'], _s['mark'] = True, game_t
            return False
        if game_t - _s['mark'] > 3.0 and not _s.get('shot'):
            unreal.SystemLibrary.execute_console_command(gw, 'HighResShot 1600x900 filename=' + SHOTS + name + '.png')
            _s['shot'], _s['mark'] = True, game_t
            return False
        if _s.get('shot') and game_t - _s['mark'] > 1.5:
            _s['i'] += 1
            _s['moved'], _s['shot'] = False, False
    return False
