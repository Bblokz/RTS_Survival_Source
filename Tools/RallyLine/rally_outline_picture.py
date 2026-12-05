"""Throwaway-editor picture test for the rally point's outlined line and marker, over two plain backdrops
(dark olive under the line's start, light sand under the marker) because the landscape renders black here.
Run in a throwaway editor (never the shared one), on a unit-test map:
  UnrealEditor.exe RTS_Survival.uproject
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    -ExecCmds="py <this file>" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding

Places BP_RallyPoint, the backdrops and a quad with the marker material (a Niagara-free material check) before PIE.
In PIE it draws the line from a point 25 m away, spawns the original move marker 8 m to the side for a size
comparison, and takes HighResShot pictures from an RTS-like camera, six of the animated marker.
Pictures and a log go to Saved/RallyOutline/.
"""
import json
import os

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/RallyOutline/'
BP = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/RallyPoint/BP_RallyPoint.BP_RallyPoint_C'
SPOT = unreal.Vector(0, 0, 0)
LINE_START_OFFSET = unreal.Vector(-2500, -900, 0)
# (picture name, camera eye relative to its target, target): high and pulled back, like the RTS camera.
# The marker is animated, so it gets a burst of six.
VIEWS = [('rts', (-1600, -400, 2600), 'middle'), ('close', (-700, -300, 900), 'middle')] + [
    (f'marker{i}', (-1300, -400, 1700), 'marker') for i in range(6)]
LINE_MAT = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/RallyPoint/M_RallyPointLine'
# (offset from the marker, colour): dark olive under the line's start half, light sand under the marker.
BACKDROPS = [(unreal.Vector(-2200, -800, 2), (0.05, 0.06, 0.03)), (unreal.Vector(0, 0, 3), (0.35, 0.30, 0.20))]
BACKDROP_SCALE = unreal.Vector(24, 24, 1)
MARKER_MI = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/RallyPoint/MI_RallyPointMarker_Circle'
S = {'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'views': list(VIEWS)}


def log(message):
    S['log'].append(message)
    unreal.log('RALLYOUTLINE ' + message)


def finish():
    json.dump(S['log'], open(ROOT + 'rally_outline_result.json', 'w'), indent=1)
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
    S['marker'] = rally.get_actor_location()
    # Size check: the original movement marker 8 m to the side of the rally marker, at the same camera distance.
    teal = unreal.LinearColor(0.017578, 0.795508, 0.84375, 0.519)
    for path, offset in [('/Game/RTS_Survival/SpecialEffects/RPG/TargetingDecals/NS_Targeting_Player_Movement_INF', unreal.Vector(0, -800, 0))]:
        spawned = unreal.NiagaraFunctionLibrary.spawn_system_at_location(world, unreal.load_asset(path), rally.get_actor_location() + offset, unreal.Rotator(0, 0, 0))
        if spawned:
            spawned.set_variable_linear_color('Color', teal)
        log(f'spawned {path.split("/")[-1]} ok={spawned is not None}')
    for niagara in rally.get_components_by_class(unreal.NiagaraComponent):
        log(f'niagara asset={niagara.get_asset().get_name() if niagara.get_asset() else None} '
            f'location={niagara.get_world_location()} rotation={niagara.get_world_rotation()} scale={niagara.get_world_scale()} '
            f'active={niagara.is_active()} visible={niagara.is_visible()} hidden_in_game={niagara.get_editor_property("hidden_in_game")}')



def colour_backdrops(world):
    material = unreal.load_asset(LINE_MAT)
    for index, (_, colour) in enumerate(BACKDROPS):
        found = unreal.GameplayStatics.get_all_actors_with_tag(world, 'RallyBackdrop%d' % index)
        if not found:
            log('backdrop %d missing' % index)
            continue
        mesh = found[0].static_mesh_component
        dynamic = mesh.create_dynamic_material_instance(0, material)
        dynamic.set_vector_parameter_value('Color', unreal.LinearColor(colour[0], colour[1], colour[2], 1.0))
        dynamic.set_scalar_parameter_value('OutlineOpacity', 0.0)
        # Translucent like the dashes and the marker: draw first so it never covers them.
        mesh.set_translucent_sort_priority(-100)
        log('backdrop %d coloured' % index)


def aim_camera(world, eye_local, target_key):
    camera = S['camera_actor']
    camera.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    target = S[target_key]
    eye = target + unreal.Vector(*eye_local)
    camera.set_actor_location(eye, False, True)
    camera.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, target), True)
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
            plane = unreal.load_asset('/Engine/BasicShapes/Plane')
            for index, (offset, _) in enumerate(BACKDROPS):
                backdrop = actors.spawn_actor_from_class(unreal.StaticMeshActor, SPOT + offset)
                backdrop.static_mesh_component.set_static_mesh(plane)
                backdrop.set_actor_scale3d(BACKDROP_SCALE)
                backdrop.tags = ['RallyBackdrop%d' % index]
            # Material check without Niagara: the circle marker material on a plain quad beside the marker.
            quad = actors.spawn_actor_from_class(unreal.StaticMeshActor, SPOT + unreal.Vector(0, 700, 12))
            quad.static_mesh_component.set_static_mesh(plane)
            quad.set_actor_scale3d(unreal.Vector(4, 4, 1))
            quad.static_mesh_component.set_material(0, unreal.load_asset(MARKER_MI))
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'wait_pie', S['t']
        elif phase == 'wait_pie':
            world = game_world()
            if world is not None and S['t'] - S['mark'] > 12.0:
                unreal.GameplayStatics.set_game_paused(world, False)
                colour_backdrops(world)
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
                name, eye, target_key = S['views'].pop(0)
                aim_camera(world, eye, target_key)
                S['pending'] = name
                S['phase'], S['mark'] = 'settle', S['t']
        elif phase == 'settle' and S['t'] - S['mark'] > 2.5 and 'pending' in S:
            name = S.pop('pending')
            S['phase'], S['mark'] = 'shots', S['t']
            S['busy'] = True
            try:
                unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, f'{ROOT}rally_outline_{name}.png',
                                                                  camera=S['camera_actor'])
            finally:
                S['busy'] = False
            log(f'shot picture {name}')
    except Exception as error:  # noqa: BLE001 - report and quit, never hang the throwaway editor
        log(f'ERROR {phase}: {error!r}')
        finish()


unreal.register_slate_post_tick_callback(tick)
log('script loaded')
