"""Pictures of the current plan on the real Ger_Warschau, from the game camera. The map is changed in memory only and NEVER saved.

  python ../run_locked.py gpu tenements --debuggame -- sh ten_test.sh street [timeout]
Loads the map, takes the stand-ins STAND_tenements_* away, runs place.py, shoots at scalability 3. TEN_VIEWS=marsz_mid,praga_far: only these.
Then the shell-hole test with pictures runs in the same editor (TEN_THEN=none: not, TEN_THEN=death|death2|look: that one).
Pictures: Saved/Warsaw/tenements/test/street/<window>_<view>.png
"""
import importlib.util
import math
import os
import sys
import time

import unreal

SAVED = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/tenements/'
OUT = SAVED + 'test/street/'
os.makedirs(OUT, exist_ok=True)
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain')
import warsaw_common as pc  # noqa: E402

TANK = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C'
WINDOWS = {'marsz': (-24500, -17700), 'praga': (-8500, 22000), 'oldtown': (-1500, -14700), 'court': (24500, 32000), 'royal': (-14500, -10200), 'jeroz': (-17400, -24500)}
VIEWS = {'mid': (3500, 55, -90), 'far': (5200, 58, -90), 'north': (3500, 55, 0)}                                   # arm, pitch down, yaw
ORDER = (os.environ.get('TEN_VIEWS') or 'marsz_mid,praga_mid,oldtown_far,marsz_far,court_far,jeroz_far,royal_far,marsz_north,praga_far').split(',')
S = {'t': 0.0, 'mark': 0.0, 'phase': 'load', 'jobs': [n.rsplit('_', 1) for n in ORDER]}


def prepare():
    unreal.EditorLoadingAndSavingUtils.load_map(pc.MAP_PATH)
    pc.load_layout()
    sub = pc.actors_sub()
    gone = [a for a in sub.get_all_level_actors() if a.get_actor_label().startswith(('STAND_tenements', 'GREY_tenements'))]
    for a in gone:
        sub.destroy_actor(a)
    spec = importlib.util.spec_from_file_location('ten_place', SAVED + 'place.py')
    place = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(place)
    unreal.log_warning('WAR_TEN MAP stand-ins removed %d, placed %s' % (len(gone), place.run(pc.world())))
    for w in ('marsz', 'praga'):
        x, y = WINDOWS[w]
        for i, (dx, dy) in enumerate(((-600, 120), (900, -150))):
            a = sub.spawn_actor_from_class(unreal.load_class(None, TANK), unreal.Vector(x + dx, y + dy, pc.ground_z(x + dx, y + dy) + 40), pc.rot(10 + 170 * i))
            a.set_actor_label('WAR_TEN_Tank_%s_%d' % (w, i))
    sub.clear_actor_selection_set()
    for command in ('ShowFlag.Selection 0', 'r.ScreenPercentage 100', 'scalability 3'):
        unreal.SystemLibrary.execute_console_command(pc.world(), command)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)


def aim(window, view):
    x, y = WINDOWS[window]
    arm, pitch, yaw = VIEWS[view]
    back, a = arm * math.cos(math.radians(pitch)), math.radians(yaw)
    eye = unreal.Vector(x - back * math.cos(a), y - back * math.sin(a), pc.ground_z(x, y) + arm * math.sin(math.radians(pitch)))
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(eye, pc.rot(yaw, -pitch))


def tick(delta):
    S['t'] += delta
    wait = S['t'] - S['mark']
    if S['phase'] in ('busy', 'done'):
        return
    try:
        if S['phase'] == 'load' and S['t'] > 12:
            S['phase'] = 'busy'
            prepare()
            aim(*S['jobs'][0])
            S['phase'], S['mark'], S['settle'], S['clock'] = 'settle', S['t'], 90, time.time()
        elif S['phase'] == 'settle' and wait > S['settle']:
            S['phase'] = 'busy'
            unreal.AutomationLibrary.finish_loading_before_screenshot()
            S['phase'], S['mark'] = 'shoot', S['t']
        elif S['phase'] == 'shoot' and wait > 3:
            w, v = S['jobs'].pop(0)
            unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + '%s_%s.png' % (w, v))
            S['phase'], S['mark'] = 'next', S['t']
        elif S['phase'] == 'next' and wait > 5:
            if not S['jobs']:
                S['phase'] = 'done'
                unreal.log_warning('WAR_TEN MAP pictures done')
                # a job that already waits in the queue can still get another second half: one word in then.txt
                late = open(SAVED + 'then.txt').read().strip() if os.path.exists(SAVED + 'then.txt') else ''
                os.environ['TEN_THEN'] = late or os.environ.get('TEN_THEN') or 'holes'
                if os.environ['TEN_THEN'] == 'none':
                    unreal.SystemLibrary.quit_editor()
                    return
                # same editor, second half: shell holes and falling with pictures on the test map (that script closes the editor)
                unreal.EditorLoadingAndSavingUtils.load_map('/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall')
                os.environ['TEN_TEST'] = os.environ['TEN_THEN']
                test = 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/tenements/war_headless_test.py'
                exec(compile(open(test, encoding='utf8').read(), test, 'exec'), {'__name__': '__main__', '__file__': test})
                return
            aim(*S['jobs'][0])
            S['phase'], S['mark'], S['settle'] = 'settle', S['t'], 14
    except Exception as error:  # noqa: BLE001
        unreal.log_error('WAR_TEN failed %r' % error)
        S['phase'] = 'done'
        unreal.SystemLibrary.quit_editor()


unreal.register_slate_post_tick_callback(tick)
