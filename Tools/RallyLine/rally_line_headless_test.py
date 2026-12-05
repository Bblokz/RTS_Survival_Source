"""Throwaway-editor picture test for the rally point's dashed line.
Run in a throwaway editor (never the shared one), on a unit-test map:
  UnrealEditor.exe RTS_Survival.uproject
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    -ExecCmds="py <this file>" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding

Places BP_RallyPoint before PIE, then in PIE draws its line from a point 25 m away and takes HighResShot pictures
from an RTS-like camera. Pictures and a log go to Saved/RallyLine/.
"""
import json
import os

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/RallyLine/'
BP = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/RallyPoint/BP_RallyPoint.BP_RallyPoint_C'
SPOT = unreal.Vector(0, 0, 0)
LINE_START_OFFSET = unreal.Vector(-2500, -900, 0)
# Camera eye relative to the line's middle: high and pulled back, like the RTS camera.
VIEWS = {'rts': (-1600, -400, 2600), 'close': (-700, -300, 900)}
S = {'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'views': list(VIEWS.items())}


def log(message):
    S['log'].append(message)
    unreal.log('RALLYLINE ' + message)


def finish():
    json.dump(S['log'], open(ROOT + 'rally_line_result.json', 'w'), indent=1)
    unreal.SystemLibrary.quit_editor()
    S['phase'] = 'done'


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def find(world, class_name):
    return [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
            if a.get_class().get_name() == class_name]


def draw_line(world):
    rally = find(world, 'BP_RallyPoint_C')[0]
    start = rally.get_actor_location() + LINE_START_OFFSET
    rally.update_line_from(start)
    dashes = rally.get_component_by_class(unreal.InstancedStaticMeshComponent)
    count = dashes.get_instance_count()
    log(f'rally at {rally.get_actor_location()} hidden={rally.is_hidden_ed()} start {start} dashes {count} '
        f'material {dashes.get_material(0).get_name() if dashes.get_material(0) else None}')
    if count:
        first = dashes.get_instance_transform(0, True)
        last = dashes.get_instance_transform(count - 1, True)
        log(f'first dash {first.translation} scale {first.scale3d}; last dash {last.translation}')
    S['middle'] = (rally.get_actor_location() + start) * 0.5


def aim_camera(world, eye_local):
    camera = S['camera_actor']
    camera.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    eye = S['middle'] + unreal.Vector(*eye_local)
    camera.set_actor_location(eye, False, True)
    camera.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, S['middle']), True)
    unreal.GameplayStatics.get_player_controller(world, 0).set_view_target_with_blend(camera, 0.0)


def tick(delta):
    S['t'] += delta
    if S.get('busy'):
        return
    phase = S['phase']
    try:
        if phase == 'wait_load' and S['t'] > 15.0:
            os.makedirs(ROOT, exist_ok=True)
            world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            log(f'editor map {world.get_path_name()}')
            ground = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(SPOT.x, SPOT.y, 20000),
                                                            unreal.Vector(SPOT.x, SPOT.y, -20000),
                                                            unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                            unreal.DrawDebugTrace.NONE, True)
            if ground:
                SPOT.z = ground.to_tuple()[4].z
            actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
            actors.spawn_actor_from_class(unreal.load_class(None, BP), SPOT)
            actors.spawn_actor_from_class(unreal.CameraActor, SPOT + unreal.Vector(-3000, 0, 2500))
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'wait_pie', S['t']
        elif phase == 'wait_pie':
            world = game_world()
            if world is not None and S['t'] - S['mark'] > 12.0:
                unreal.GameplayStatics.set_game_paused(world, False)
                draw_line(world)
                placed_at = SPOT + unreal.Vector(-3000, 0, 2500)
                S['camera_actor'] = min(find(world, 'CameraActor'),
                                        key=lambda c: (c.get_actor_location() - placed_at).length())
                S['phase'], S['mark'] = 'shots', S['t']
            elif S['t'] - S['mark'] > 120.0:
                log('pie never started')
                finish()
        elif phase == 'shots':
            world = game_world()
            if not S['views']:
                if S['t'] - S['mark'] > 4.0:
                    finish()
                return
            if S['t'] - S['mark'] > 2.0:
                name, eye = S['views'].pop(0)
                aim_camera(world, eye)
                S['pending'] = name
                S['phase'], S['mark'] = 'settle', S['t']
        elif phase == 'settle' and S['t'] - S['mark'] > 2.5 and 'pending' in S:
            name = S.pop('pending')
            S['phase'], S['mark'] = 'shots', S['t']
            S['busy'] = True
            try:
                unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, f'{ROOT}rally_line_{name}.png',
                                                                  camera=S['camera_actor'])
            finally:
                S['busy'] = False
            log(f'shot picture {name}')
    except Exception as error:  # noqa: BLE001 - report and quit, never hang the throwaway editor
        log(f'ERROR {phase}: {error!r}')
        finish()


unreal.register_slate_post_tick_callback(tick)
log('script loaded')
