"""Throwaway-editor test for the HQ trucks' 4x20 mm flak scavenger crew (RTS_BP_EmbTurret_HQTruck_Flak4).
Run in a throwaway DebugGame editor, never the shared one:
  UnrealEditor.exe RTS_Survival.uproject -DebugGame
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    -ExecCmds="py <this file>" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding

Spawns Ger_HQ_Truck and Ger_HQ_Truck_Breakthrough, starts PIE, then checks each truck's Turret child: two PitCrew meshes
on SK_PostApoSoldier attached to the gun, that gun and crew turn to three yaws together, feet height against the truck
deck, and the loader's reload montage after OnReloadStarted. Pictures (not with -nullrhi): Saved/HQFlakCrew/hq_truck_flak_<view>.png. Log: Saved/HQFlakCrew/truck_result.json
"""
import json
import math
import os
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/HQFlakCrew/'
os.makedirs(OUT, exist_ok=True)
ROOT = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/'
TRUCKS = {'Ger_HQ_Truck_C': ROOT + 'SKDFZ-7/Ger_HQ_Truck.Ger_HQ_Truck_C',
          'Ger_HQ_Truck_Breakthrough_C': ROOT + 'BreakthroughHQ/Ger_HQ_Truck_Breakthrough.Ger_HQ_Truck_Breakthrough_C'}
SPOTS = {'Ger_HQ_Truck_C': unreal.Vector(0, 0, 0), 'Ger_HQ_Truck_Breakthrough_C': unreal.Vector(0, 2500, 0)}
YAWS = [0.0, 60.0, 150.0]
TARGET_DISTANCE = 3000.0
SECONDS_TO_TURN = 10.0
LOADER_MONTAGE = 'Montage_GerFlak4Truck_Loader_Reload'
MAX_YAW_ERROR = 8.0
VIEWS = {'left': (-420, 330, 760), 'right': (300, 300, 760), 'top': (-140, 60, 1100)}
S = {'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'views': [] if 'nullrhi' in unreal.SystemLibrary.get_command_line().lower() else list(VIEWS.items()), 'ok': True, 'yaw_i': 0}


def log(message):
    S['log'].append(message)
    unreal.log('HQTRUCKFLAK ' + message)


def check(condition, message):
    if not condition:
        S['ok'] = False
    log(('PASS ' if condition else 'FAIL ') + message)


def finish():
    log('RESULT ' + ('PASS' if S['ok'] else 'FAIL'))
    json.dump(S['log'], open(OUT + 'truck_result.json', 'w'), indent=1)
    unreal.SystemLibrary.quit_editor()
    S['phase'] = 'done'


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def find(world, class_name):
    return [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
            if a.get_class().get_name() == class_name]


def turret_of(truck):
    child = [c for c in truck.get_components_by_class(unreal.ChildActorComponent) if c.get_name() == 'Turret'][0]
    return child.get_editor_property('child_actor')


def crew_of(gun_actor):
    return sorted([c for c in gun_actor.get_components_by_class(unreal.SkeletalMeshComponent)
                   if 'PitCrew' in [str(t) for t in c.component_tags]], key=lambda c: c.get_name())


def deck_height(world, location, ignore):
    hit = unreal.SystemLibrary.line_trace_single(world, location + unreal.Vector(0, 0, 120),
                                                 location - unreal.Vector(0, 0, 600),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, ignore,
                                                 unreal.DrawDebugTrace.NONE, True)
    if not hit:
        return None, None
    data = hit.to_tuple()
    return data[4].z, data[9].get_name() if data[9] else None


def check_static(world):
    S['guns'] = {}
    for name in TRUCKS:
        truck = find(world, name)[0]
        gun_actor = turret_of(truck)
        check(gun_actor is not None and gun_actor.get_class().get_name() == 'RTS_BP_EmbTurret_HQTruck_Flak4_C',
              f'{name} turret is {gun_actor.get_class().get_name() if gun_actor else None}')
        gun = [c for c in gun_actor.get_components_by_class(unreal.SkeletalMeshComponent) if c.get_name() == 'Turret'][0]
        crew = crew_of(gun_actor)
        check(len(crew) == 2, f'{name} {len(crew)} crew meshes')
        for mesh_component in [gun] + crew:  # bones do not move while no camera sees them
            mesh_component.set_editor_property('visibility_based_anim_tick_option',
                                               unreal.VisibilityBasedAnimTickOption.ALWAYS_TICK_POSE_AND_REFRESH_BONES)
        for member in crew:
            mesh = member.get_editor_property('skinned_asset')
            check(mesh is not None and mesh.get_name() == 'SK_PostApoSoldier',
                  f'{name} {member.get_name()} mesh {mesh.get_name() if mesh else None}')
            check(member.get_attach_parent() == gun and str(member.get_attach_socket_name()) == 'PitOrigin',
                  f'{name} {member.get_name()} attached to {member.get_attach_parent().get_name() if member.get_attach_parent() else None}'
                  f':{member.get_attach_socket_name()}')
        S['guns'][name] = (truck, gun_actor, crew)


def check_feet(world, yaw):
    for name, (truck, gun_actor, crew) in S['guns'].items():
        for member in crew:
            foot = min(member.get_socket_location('foot_l').z, member.get_socket_location('foot_r').z)
            root = member.get_world_location()
            deck, hit_comp = deck_height(world, root, [gun_actor])
            log(f'{name} yaw {yaw:.0f} {member.get_name()} root {root.x:.0f},{root.y:.0f},{root.z:.1f} '
                f'foot {foot:.1f} deck {deck} on {hit_comp}')
            check(deck is not None and abs(foot - deck) < 20.0,
                  f'{name} yaw {yaw:.0f} {member.get_name()} feet within 20 cm of deck (foot {foot:.1f}, deck {deck})')


def aim_at_yaw(yaw):
    """A real ground target: SetTurretAngle on the gun alone does not turn its mesh."""
    for name, (truck, gun_actor, crew) in S['guns'].items():
        angle = math.radians(yaw + truck.get_actor_rotation().yaw)
        spot = truck.get_actor_location() + unreal.Vector(TARGET_DISTANCE * math.cos(angle), TARGET_DISTANCE * math.sin(angle), 0)
        gun_actor.set_engage_ground_location(spot)


def crew_yaws(truck, crew):
    """Direction of each man's pelvis from the gun's origin, seen from the truck."""
    yaws = []
    for member in crew:
        socket = member.get_attach_parent().get_socket_location('PitOrigin')
        pelvis = member.get_socket_location('pelvis')
        yaws.append(math.degrees(math.atan2(pelvis.y - socket.y, pelvis.x - socket.x)) - truck.get_actor_rotation().yaw)
    return yaws


def check_turn(yaw):
    """The gun faces its target and both men have turned by the same angle as the gun."""
    for name, (truck, gun_actor, crew) in S['guns'].items():
        socket_yaw = crew[0].get_attach_parent().get_socket_rotation('PitOrigin').yaw - truck.get_actor_rotation().yaw
        now = [socket_yaw] + crew_yaws(truck, crew)
        first = S.setdefault('first_yaws', {}).setdefault(name, now)
        turned = [(at - start + 180.0) % 360.0 - 180.0 for at, start in zip(now, first)]
        if yaw:
            check(abs(turned[0]) > 30.0, f'{name} target at {yaw:.0f}: gun turned {turned[0]:.1f}')
        for member, angle in zip(crew, turned[1:]):
            error = abs((angle - turned[0] + 180.0) % 360.0 - 180.0)
            check(error < MAX_YAW_ERROR, f'{name} target at {yaw:.0f}: {member.get_name()} turned {angle:.1f}, gun turned {turned[0]:.1f}')


def start_reload():
    S['loading'] = {}
    for name, (truck, gun_actor, crew) in S['guns'].items():
        pit_crew = gun_actor.get_component_by_class(unreal.GunPitCrewComponent)
        pit_crew.on_reload_started(5.0)
        S['loading'][name] = pit_crew.get_is_loading()


def check_reload():
    for name, (truck, gun_actor, crew) in S['guns'].items():
        check(S['loading'][name], f'{name} PitCrew reports a loading drill after OnReloadStarted(5 s)')
        montages = []
        for member in crew:
            instance = member.get_anim_instance()
            montage = instance.get_current_active_montage() if instance else None
            montages.append(montage.get_name() if montage else None)
        check(LOADER_MONTAGE in montages, f'{name} crew montages {montages}')


def aim_camera(world, eye_local):
    truck = S['guns']['Ger_HQ_Truck_C'][0]
    target = truck.get_actor_location() + unreal.Vector(-80, 0, 560)
    if 'camera' not in S:
        S['camera'] = find(world, 'CameraActor')[0]
        S['camera'].root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    eye = truck.get_actor_location() + unreal.Vector(*eye_local)
    S['camera'].set_actor_location(eye, False, True)
    S['camera'].set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, target), True)
    unreal.GameplayStatics.get_player_controller(world, 0).set_view_target_with_blend(S['camera'], 0.0)


def tick(delta):
    S['t'] += delta
    if S.get('busy'):
        return
    phase = S['phase']
    try:
        if phase == 'wait_load' and S['t'] > 15.0:
            world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            log(f'editor map {world.get_path_name()}')
            actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
            for name, path in TRUCKS.items():
                spot = SPOTS[name]
                ground = unreal.SystemLibrary.line_trace_single(world, spot + unreal.Vector(0, 0, 20000),
                                                                spot - unreal.Vector(0, 0, 20000),
                                                                unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                                unreal.DrawDebugTrace.NONE, True)
                if ground:
                    spot.z = ground.to_tuple()[4].z + 30
                truck = actors.spawn_actor_from_class(unreal.load_class(None, path), spot)
                rts = truck.get_component_by_class(unreal.RTSComponent)
                if rts:
                    rts.set_editor_property('owning_player', 1)
            actors.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(-900, -700, 900))
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'wait_pie', S['t']
        elif phase == 'wait_pie':
            world = game_world()
            if world is not None and S['t'] - S['mark'] > 10.0:
                unreal.GameplayStatics.set_game_paused(world, False)
                check_static(world)
                S['phase'], S['mark'] = 'feet', S['t']
            elif S['t'] - S['mark'] > 120.0:
                log('pie never started')
                S['ok'] = False
                finish()
        elif phase == 'feet' and S['t'] - S['mark'] > (SECONDS_TO_TURN if S['yaw_i'] else 2.0):
            world = game_world()
            yaw = YAWS[S['yaw_i']]
            check_turn(yaw)
            check_feet(world, yaw)
            S['yaw_i'] += 1
            if S['yaw_i'] < len(YAWS):
                aim_at_yaw(YAWS[S['yaw_i']])
                S['mark'] = S['t']
            else:
                S['phase'], S['mark'] = 'reload_start', S['t']
        elif phase == 'reload_start' and S['t'] - S['mark'] > 2.0:
            start_reload()
            S['phase'], S['mark'] = 'reload', S['t']
        elif phase == 'reload' and S['t'] - S['mark'] > 1.0:
            check_reload()
            S['phase'], S['mark'] = 'shots', S['t']
        elif phase == 'shots':
            world = game_world()
            if not S['views']:
                if S['t'] - S['mark'] > 3.0:
                    finish()
                return
            if S['t'] - S['mark'] > 2.0:
                name, eye = S['views'].pop(0)
                aim_camera(world, eye)
                S['pending'] = name
                S['phase'], S['mark'] = 'settle', S['t']
        elif phase == 'settle' and S['t'] - S['mark'] > 2.0 and 'pending' in S:
            name = S.pop('pending')
            S['phase'], S['mark'] = 'shots', S['t']
            S['busy'] = True
            try:
                unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, f'{OUT}hq_truck_flak_{name}.png',
                                                                  camera=S['camera'])
            finally:
                S['busy'] = False
            log(f'picture {name}')
    except Exception as error:  # noqa: BLE001 - report and quit, never hang the throwaway editor
        S['ok'] = False
        log(f'ERROR {phase}: {error!r}')
        finish()


unreal.register_slate_post_tick_callback(tick)
log('script loaded')
