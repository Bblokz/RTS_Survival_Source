"""Dust effects side by side in front of a sunlit house of Coop_Paris, in a throwaway editor (never saves).
Launch: dust_sheet.sh <tag>. Reads the variants from Saved/Paris/ruins2/fall/dust_variants.json:
[[label, system path below /Game/RTS_Survival/, scale, {user parameter: number, bool or [r, g, b, a]}, {"line": 4, "step": 250, "up": 300, "again": 0.15, "times": 6}], ...], two in
each picture. The last entry is optional: so many side by side, so high above the ground, so often one after the other.
Pictures: Saved/Paris/ruins2/fall/show/<tag>/g<group>_<time in 1/100 s>.png
"""
import json
import math
import os
import unreal

R = 'D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/fall/'
OUT = R + 'show/' + os.environ.get('DUST_TAG', 'dust') + '/'
VARIANTS = json.load(open(R + os.environ.get('DUST_LIST', 'dust_variants.json')))
EYE, YAW = unreal.Vector(17340, -9460, 2423), -122.1
FWD = unreal.Vector(math.cos(math.radians(YAW)), math.sin(math.radians(YAW)), 0)
SIDE = unreal.Vector(-FWD.y, FWD.x, 0)
TIMES = [0.15, 0.4, 0.8, 1.4, 2.2, 3.2, 4.5]
PER = 2
S = {'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'group': 0}


def log(text):
    unreal.log_warning('RUINFALL DUST ' + text)


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def ground(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 700), unreal.Vector(x, y, -3000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit and hit.to_tuple()[0] else 0.0


def on_wall(world, along, up):
    """The point on the front of the house in the picture: looked for from the street, straight at the wall."""
    start = EYE + FWD * 1750 + SIDE * along
    best = None
    for turn in range(0, 360, 15):
        way = unreal.Vector(math.cos(math.radians(turn)), math.sin(math.radians(turn)), 0)
        z = ground(world, start.x, start.y) + up
        hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(start.x, start.y, z), unreal.Vector(start.x + way.x * 1800, start.y + way.y * 1800, z),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
        data = hit.to_tuple() if hit else None
        if data and data[0] and isinstance(data[9], unreal.DestructableEnvActor):
            far = (data[4] - start).length()
            if best is None or far < best[0]:
                best = (far, data[4] - way * 15.0)
    log('wall point %s' % (best,))
    return best[1] if best else start


def setup(world):
    unreal.GameplayStatics.set_game_paused(world, False)
    for command in ('ShowFlag.PostProcessMaterial 0', 'scalability 3'):
        unreal.SystemLibrary.execute_console_command(world, command)
    camera = min(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.CameraActor),
                 key=lambda c: (c.get_actor_location() - EYE).length())
    camera.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    camera.set_actor_location(EYE, False, True)
    camera.set_actor_rotation(unreal.Rotator(0, -41.3, YAW), True)
    camera.camera_component.set_editor_property('field_of_view', 60.0)
    unreal.GameplayStatics.get_player_controller(world, 0).set_view_target_with_blend(camera, 0.0)
    S['camera'] = camera


def spawn(world):
    S['comps'] = []
    group = VARIANTS[S['group'] * PER:(S['group'] + 1) * PER]
    S['later'] = []
    for index, (label, path, scale, values, *more) in enumerate(group):
        more = more[0] if more else {}
        place = EYE + FWD * 1750 + SIDE * (index * 1000 - 500)
        place.z = ground(world, place.x, place.y) + 30
        system = unreal.load_asset('/Game/RTS_Survival/' + path)
        n, wide = more.get('line', 1), more.get('step', 250)
        for k in range(n):
            spot = place + SIDE * ((k - (n - 1) / 2.0) * wide)
            spot.z += more.get('up', 0)
            if 'wall' in more:                     # on the outer face of the house wall, this far along the picture
                spot = on_wall(world, more['wall'], more.get('up', 0))
            for again in range(more.get('times', 1)):
                S['later'].append((again * more.get('again', 0.15), label, system, spot, scale, values))
    S['later'].sort(key=lambda e: e[0])
    log('group %d left to right: %s' % (S['group'], [v[0] for v in group]))
    S['t0'], S['times'], S['phase'] = unreal.GameplayStatics.get_time_seconds(world), list(TIMES), 'shoot'


def start(world, label, system, spot, scale, values):
    comp = unreal.NiagaraFunctionLibrary.spawn_system_at_location(
        world, system, spot, unreal.Rotator(0, 0, 0), unreal.Vector(scale, scale, scale), True, True)
    for name, value in values.items():
        if isinstance(value, list):
            comp.set_variable_linear_color(name, unreal.LinearColor(*value))
        elif isinstance(value, bool):
            comp.set_variable_bool(name, value)
        else:
            comp.set_variable_float(name, float(value))
    S['comps'].append((label, comp))


def shoot(world):
    t = unreal.GameplayStatics.get_time_seconds(world) - S['t0']
    while S['later'] and t >= S['later'][0][0]:
        start(world, *S['later'].pop(0)[1:])
    if S['times'] and t >= S['times'][0]:
        name = '%sg%02d_%03d.png' % (OUT, S['group'], S['times'].pop(0) * 100)
        unreal.AutomationLibrary.take_high_res_screenshot(1280, 720, name, camera=S['camera'])
    elif not S['times'] and t > 8.5:
        for label, comp in S['comps']:
            try:
                alive = comp.is_active()
            except Exception:  # noqa: BLE001  the engine has already thrown away an effect that is over
                alive = False
            log('%s active after 8.5 s: %s' % (label, alive))
            if alive:
                comp.deactivate()
                comp.set_visibility(False)
        S['group'] += 1
        S['phase'], S['mark'] = 'spawn', S['t']


def step():
    phase, since = S['phase'], S['t'] - S['mark']
    if phase == 'wait_load' and S['t'] > 20.0:
        unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(unreal.CameraActor, EYE)
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        S['phase'], S['mark'] = 'wait_pie', S['t']
    elif phase == 'wait_pie' and game_world() is not None and since > 15.0:
        setup(game_world())
        S['phase'], S['mark'] = 'settle', S['t']
    elif phase == 'settle' and since > 12.0:
        # The first effect of a session is not drawn while its shaders compile: each plays unseen first.
        for number, path in enumerate(sorted({v[1] for v in VARIANTS})):
            place = EYE + FWD * 1750 + SIDE * (number * 500 - 500)
            place.z = ground(game_world(), place.x, place.y) + 200
            unreal.NiagaraFunctionLibrary.spawn_system_at_location(game_world(), unreal.load_asset('/Game/RTS_Survival/' + path), place)
        S['phase'], S['mark'] = 'warm', S['t']
    elif phase == 'warm' and since > 50.0:
        S['phase'], S['mark'] = 'spawn', S['t']
    elif phase == 'spawn' and since > 1.5:
        if S['group'] * PER >= len(VARIANTS):
            log('DONE')
            S['phase'] = 'done'
            unreal.SystemLibrary.quit_editor()
            return
        spawn(game_world())
    elif phase == 'shoot':
        shoot(game_world())


def tick(delta):
    S['t'] += delta
    if S['phase'] == 'done':
        return
    try:
        step()
    except Exception as error:  # noqa: BLE001
        log('ERROR %r' % error)
        S['phase'] = 'done'
        unreal.SystemLibrary.quit_editor()


unreal.register_slate_post_tick_callback(tick)
log('loaded')
