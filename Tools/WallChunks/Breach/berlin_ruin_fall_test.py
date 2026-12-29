"""Pictures and numbers of Berlin ruin walls that lose a section to shells, tanks and their death (throwaway editor only).
Launch (graphics card, through ParisMap/run_locked.py gpu <owner> --debuggame):
  BREACH_SCRIPT=berlin_ruin_fall_test.py BREACH_EXTRA="-RenderOffscreen -UseFixedTimeStep -FPS=30" sh run_breach_test.sh <run> [timeout_s]
One lane after the other: shells in a row until a section falls, a Tiger through the wall, a wall that is killed. A picture every
STEP game seconds. Results: Saved/WallChunks/Breach/<run>/result.json + <lane>_<nn>.png. FALL_LANES=a,b runs only those.
FALL_SETUP=1 applies FALL_BUILD_SCRIPT (or the installed build script) in memory, with optional FALL_SMOKE JSON values.
FALL_GAME_CAMERA=1 adds <lane>_game_<nn>.png at the same moments. FALL_PROFILE=17,19 logs ProfileGPU at those pictures."""
import json
import math
import os

import unreal

SOURCE = open('D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/Breach/berlin_ruin_breach_test.py').read()
exec(SOURCE.split('unreal.register_slate_post_tick_callback')[0])

# lane: (x, piece, what, seconds of pictures). shells: (mm, height, half width, step along the wall)
ALL = {
    'shells_B2': (-9000, 'B2_Facade2St_A', dict(shells=(88, 190, 240, 80)), 9.0),
    'shells_B1': (-6000, 'B1_Facade1St_A', dict(shells=(88, 170, 240, 80)), 8.0),
    'shells_B3': (-3000, 'B3_Facade4St', dict(shells=(122, 650, 300, 100)), 9.0),
    'tank_B2': (0, 'B2_Facade2St_B', dict(tank='TigerH1'), 14.0),
    'tank_B3': (3000, 'B3_Facade4St', dict(tank='TigerH1'), 14.0),
    'tank_B1': (6000, 'B1_Facade1St_B', dict(tank='TigerH1'), 12.0),
    'kill_B4': (9000, 'B4_Firewall', dict(kill=True), 8.0),
    'kill_E5': (12000, os.environ.get('FALL_SLOT', 'E5_Shell1St_A'), dict(kill=True), 7.0),
}
only = os.environ.get('FALL_LANES')
ALL = {k: v for k, v in ALL.items() if not only or k in only.split(',')}
LANES = {k: (x, piece, 0, what.get('tank', 'TigerH1'), 'look') for k, (x, piece, what, _) in ALL.items()}
STEP = 0.2
START_Y = 1500.0
HEAVY_DUST = 'NS_BerlinFallSmoke'
LANE_HALF_WIDTH = 1500.0
GAME_CAMERA = os.environ.get('FALL_GAME_CAMERA') == '1'
# Match the gameplay framing used in Round5FixesTestSubsystem.cpp: 3600 cm at 55 degrees down.
GAME_ARM = 3600.0
GAME_PITCH = math.radians(55.0)
BUILD_SCRIPT = 'D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit/ruin_fall_build.py'
S.update(order=list(ALL), lane=None, frames=0)


def place_all():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if os.environ.get('FALL_SETUP'):
        build_script = os.environ.get('FALL_BUILD_SCRIPT', BUILD_SCRIPT)
        setup = {'__name__': 'berlin_fall_library', '__file__': build_script}
        with open(build_script, encoding='utf-8-sig') as source:
            exec(compile(source.read(), build_script, 'exec'), setup)
        setup['configure_ruin_falls']([piece for _, piece, _, _ in ALL.values()], save=False)
    for key, (x, piece, what, _) in ALL.items():
        cls = unreal.load_class(None, f'{BP}BP_BerlinRuin_{piece}.BP_BerlinRuin_{piece}_C')
        if cls is None:
            log('no class ' + piece)
            continue
        actors.spawn_actor_from_class(cls, unreal.Vector(x, 0, ground_z(world, x, 1500)), unreal.Rotator(0, 0, 90))
        if 'tank' in what:
            tank = actors.spawn_actor_from_class(unreal.load_class(None, VEHICLES[what['tank']]),
                                                 unreal.Vector(x, START_Y, ground_z(world, x, START_Y) + 50), unreal.Rotator(0, 0, -90))
            set_owner(tank, 1)
    actors.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 3000, 2000))
    actors.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 3100, 2000))


def now():
    return unreal.GameplayStatics.get_time_seconds(game_world())


def begin(key):
    x, _, what, _ = ALL[key]
    S.update(lane=key, began=now(), next_picture=now(), frames=0, next_shell=now() + 0.5, shot=0)
    S['result'][key] = dict(max_active_heavy_dust=0, first_blow_seconds=None)
    camera = unreal.GameplayStatics.get_all_actors_of_class(game_world(), unreal.CameraActor)[0]
    camera.set_actor_location(unreal.Vector(x, 2600, S['ground'][key] + 1500), False, True)
    camera.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(camera.get_actor_location(), unreal.Vector(x, 0, S['ground'][key] + 200)), True)
    unreal.GameplayStatics.get_player_controller(game_world(), 0).set_view_target_with_blend(camera)
    if 'tank' in what:
        S['tank_start_health'] = S['walls'][key].get_editor_property('health')
        S['tanks'][key].move_to_location(unreal.Vector(x, -START_Y - 600, S['ground'][key] + 20), True, unreal.Rotator(0, 0, -90), False)
    if what.get('kill'):
        S['result'][key]['first_blow_seconds'] = 0.0
        unreal.GameplayStatics.apply_damage(S['walls'][key], 1.0e7, None, None, unreal.DamageType)
    log(f'{key} begins at {now():.2f} {json.dumps(wall_state(key))}')


def shoot(key):
    calibre, height, half, step = ALL[key][2]['shells']
    across = -half + S['shot'] * step
    if across > half or now() < S['next_shell']:
        return
    S['shot'] += 1
    S['next_shell'] = now() + 0.7
    x, z = ALL[key][0], S['ground'][key]
    holes = S['walls'][key].get_component_by_class(unreal.WallHoleDamageComponent)
    if S['shot'] == 1:
        S['result'][key]['first_blow_seconds'] = round(now() - S['began'], 3)
    holes.debug_fire_test_hit(unreal.Vector(x + across, 30.0, z + height), unreal.Vector(0, -1, 0), float(calibre))
    log(f'{key} shell {S["shot"]} at {across} t={now() - S["began"]:.2f} {json.dumps(wall_state(key))}')


def active_heavy_dust(key):
    world = game_world()
    x = ALL[key][0]
    count = 0
    for component in unreal.ObjectIterator(unreal.NiagaraComponent):
        if not alive(component) or component.get_world() != world or not component.is_active():
            continue
        system = component.get_asset()
        if system is not None and system.get_name() == HEAVY_DUST:
            location = component.get_world_location()
            if abs(location.x - x) < LANE_HALF_WIDTH and abs(location.y) <= START_Y:
                count += 1
    return count


def take_pictures(key):
    x, z = ALL[key][0], S['ground'][key]
    number = S['frames']
    high = '3' in key or '4' in key
    count = active_heavy_dust(key)
    result = S['result'][key]
    result['max_active_heavy_dust'] = max(result['max_active_heavy_dust'], count)

    name = f'{key}_{number:02d}'
    eye = unreal.Vector(x + 900, 1700, z + (1500 if high else 1000))
    aim_and_shoot(name, eye, unreal.Vector(x, -100, z + (450 if high else 220)))
    log(f'{name} {HEAVY_DUST} active={count}')
    if GAME_CAMERA:
        # Keep the close shot's azimuth and aim at the ground by the wall.
        run = GAME_ARM * math.cos(GAME_PITCH)
        y_offset = run / math.sqrt(1.25)
        name = f'{key}_game_{number:02d}'
        eye = unreal.Vector(x + y_offset / 2, -100 + y_offset, z + GAME_ARM * math.sin(GAME_PITCH))
        aim_and_shoot(name, eye, unreal.Vector(x, -100, z))
        log(f'{name} {HEAVY_DUST} active={count}')
    S['frames'] += 1
    if str(number) in os.environ.get('FALL_PROFILE', '').split(','):       # graphics cost of the main view at these pictures
        log(f'ATM_PROFILE_BEGIN {key}_{number}_{count}')
        unreal.SystemLibrary.execute_console_command(game_world(), 'ProfileGPU')


def step():
    phase = S['phase']
    try:
        if phase == 'wait_load' and S['t'] > 15.0:
            S['phase'] = 'placing'
            place_all()
            unreal.SystemLibrary.execute_console_command(unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world(), 'RebuildNavigation')
            S['phase'], S['mark'] = 'editor_nav', S['t']
        elif phase == 'editor_nav' and S['t'] - S['mark'] > 5.0:
            editor_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            if nav_building(editor_world) and S['t'] - S['mark'] < 120.0:
                return
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'wait_pie', S['t']
        elif phase == 'wait_pie':
            world = game_world()
            if world is not None and S['t'] - S['mark'] > 25.0:
                unreal.GameplayStatics.set_game_paused(world, False)
                unreal.SystemLibrary.execute_console_command(world, 'r.TextureStreaming 0')
                find_runtime(world)
                S['ground'] = {k: ground_z(world, ALL[k][0], 1500) for k in ALL}
                S['order'] = [k for k in S['order'] if k in S['walls']]
                S['phase'], S['mark'] = 'settle', now()
            elif S['t'] - S['mark'] > 200.0:
                log('pie never started')
                finish()
        elif phase == 'settle' and now() - S['mark'] > 6.0:
            S['phase'] = 'lanes'
        elif phase == 'lanes':
            if S['lane'] is None:
                if not S['order']:
                    finish()
                    return
                begin(S['order'].pop(0))
            key = S['lane']
            _, _, what, seconds = ALL[key]
            result = S['result'][key]
            if 'shells' in what:
                shoot(key)
            if 'tank' in what and result['first_blow_seconds'] is None:
                wall = S['walls'][key]
                if not alive(wall) or wall.get_editor_property('health') < S['tank_start_health']:
                    result['first_blow_seconds'] = round(now() - S['began'], 3)
            if now() >= S['next_picture']:
                S['next_picture'] += STEP
                take_pictures(key)
            if now() - S['began'] > seconds:
                result.update(wall_state(key))
                log(f'{key} ends {json.dumps(result)}')
                S['lane'] = None
    except Exception as error:  # noqa: BLE001
        log(f'ERROR {phase}: {error!r}')
        finish()
    if S['t'] > 900.0 and S['phase'] != 'done':
        log('timeout')
        finish()


unreal.register_slate_post_tick_callback(tick)
log('script loaded')
