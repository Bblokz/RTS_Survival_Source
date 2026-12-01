"""Throwaway-editor test for Rus_Building_AirControlTower (never the shared editor). Launch:
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    -ExecCmds="py <this file>" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding

Spawns the tower, plays, and checks: building mesh + subtype + health, the radar turning (yaw over 3 s), shell holes from
debug hits on the drum, porch, hut, core and cab (slots swapped to the holes instances), then kills it and follows the
death (vertical sink, radar falling off with physics, actor gone). Pictures + result JSON in Saved/AirControlTower/.
Template: Tools/RusFactoryA2/rusfactory_a2_holes_headless_test.py.
"""
import json
import os

import unreal

OUT = unreal.Paths.project_saved_dir() + 'AirControlTower/'
BP = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/AirControlTower/Rus_Building_AirControlTower.Rus_Building_AirControlTower_C'
CLASS_NAME = 'Rus_Building_AirControlTower_C'
SPOT = unreal.Vector(0, 0, 0)
EYE_DIR = unreal.Vector(-0.55, -0.62, 0.56)
# debug hits in actor space (cm): start, direction, calibre mm. Door/porch = +Y, radio hut = -Y.
HITS = [((1400, 0, 150), (-1, 0, 0), 76), ((-1400, 150, 220), (1, 0, 0), 122), ((300, 1400, 120), (0, -1, 0), 100),
        ((620, -1400, 150), (0, 1, 0), 85), ((1400, -300, 2000), (-1, 0, 0), 100), ((900, 900, 1580), (-0.7, -0.7, 0), 152),
        ((-1400, -200, 900), (1, 0, 0), 152)]
S = {'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'result': {}}


def log(message):
    S['log'].append(message)
    unreal.log('ACTTEST ' + message)


def finish():
    os.makedirs(OUT, exist_ok=True)
    with open(OUT + 'headless_result.json', 'w') as f:
        json.dump({'log': S['log'], 'result': S['result']}, f, indent=1)
    S['phase'] = 'done'
    unreal.SystemLibrary.quit_editor()


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def tower(world):
    found = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
             if a.get_class().get_name() == CLASS_NAME]
    return found[0] if found else None


def comp(actor, name):
    for c in actor.get_components_by_class(unreal.ActorComponent):
        if c.get_name() == name:
            return c
    return None


def aim(distance, look_local, eye_dir=None):
    world = game_world()
    cam = S['camera']
    look = SPOT + unreal.Vector(*look_local)
    eye = look + (eye_dir or EYE_DIR) * distance
    cam.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    cam.set_actor_location(eye, False, True)
    cam.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, look), True)
    unreal.GameplayStatics.get_player_controller(world, 0).set_view_target_with_blend(cam, 0.0)


def capture(name):
    S['busy'] = True
    try:
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 1000, f'{OUT}{name}.png', camera=S['camera'])
    finally:
        S['busy'] = False
    log(f'shot {name}')


def shot(name, distance, look_local):
    aim(distance, look_local)
    capture(name)


def inspect(world):
    a = tower(world)
    mesh = comp(a, 'BuildingMeshComponent')
    radar = comp(a, 'Radar')
    spin = comp(a, 'RadarSpin')
    health = a.get_component_by_class(unreal.HealthComponent)
    rts = a.get_component_by_class(unreal.RTSComponent)
    S['result']['mesh'] = mesh.static_mesh.get_name() if mesh.static_mesh else None
    S['result']['health_max'] = health.get_max_health() if health else None
    S['result']['owner'] = rts.get_editor_property('owning_player') if rts else None
    S['result']['radar_visible'] = radar.is_visible()
    S['result']['radar_world_z'] = round(radar.get_world_location().z - SPOT.z)
    S['result']['spin_active'] = spin.is_active()
    S['result']['spin_updated'] = spin.get_editor_property('updated_component').get_name() if spin.get_editor_property('updated_component') else None
    S['yaw0'] = radar.get_world_rotation().yaw
    bar = comp(a, 'ProgressBarWidget')
    sel = comp(a, 'bpSelectionArea')
    S['result']['progress_bar_z'] = round(bar.get_world_location().z - SPOT.z) if bar else None
    S['result']['selection_box'] = (str(sel.get_scaled_box_extent()), round(sel.get_world_location().z - SPOT.z)) if sel else None
    o, e, r = unreal.SystemLibrary.get_component_bounds(sel) if sel else (None, None, None)
    S['result']['actor_bounds_z'] = round(a.get_actor_bounds(True)[1].z * 2)
    log(f'inspect {S["result"]}')


def hits(world):
    a = tower(world)
    mesh = comp(a, 'BuildingMeshComponent')
    holes = a.get_component_by_class(unreal.WallHoleDamageComponent)
    xf = a.get_actor_transform()
    before = [mesh.get_material(i).get_name() for i in range(mesh.get_num_materials())]
    out = []
    for start, d, cal in HITS:
        ws = xf.transform_location(unreal.Vector(*start))
        dv = unreal.Vector(*d)
        we = ws + dv * 4000
        r = mesh.line_trace_component(ws, we, False, False, False)
        if not r:
            out.append(f'{start} missed')
            continue
        local = xf.inverse_transform_location(r[0])
        removed = holes.debug_fire_test_hit(r[0], dv, float(cal))
        out.append(f'{start} {cal}mm at ({local.x:.0f},{local.y:.0f},{local.z:.0f}) removed {removed:.2f} m2')
    after = [mesh.get_material(i).get_name() for i in range(mesh.get_num_materials())]
    S['result']['hits'] = out
    S['result']['hole_count'] = holes.get_hole_count()
    S['result']['slots_before'] = before
    S['result']['slots_after'] = after
    log(f'hits {out} holes {holes.get_hole_count()} slots {after}')


def kill(world):
    a = tower(world)
    S['radar_before'] = comp(a, 'Radar').get_world_location()
    S['actor_z0'] = a.get_actor_location().z
    unreal.GameplayStatics.apply_damage(a, 1.0e7, None, None, None)
    log('applied lethal damage')


def follow(world, label):
    a = tower(world)
    if a is None:
        S['result'].setdefault('death', []).append(f'{label}: actor gone')
        log(f'{label}: actor gone')
        return
    radar = comp(a, 'Radar')
    spin = comp(a, 'RadarSpin')
    entry = (f'{label}: actor dz {a.get_actor_location().z - S["actor_z0"]:.0f} pitch {a.get_actor_rotation().pitch:.1f} '
             f'radar sim {radar.is_simulating_physics()} radar moved '
             f'{(radar.get_world_location() - S["radar_before"]).length():.0f} cm z {radar.get_world_location().z - SPOT.z:.0f} '
             f'spin active {spin.is_active()}')
    S['result'].setdefault('death', []).append(entry)
    log(entry)


OPP = unreal.Vector(0.55, 0.62, 0.40)
STEPS = [  # (seconds after the previous step, action); aim, then capture a second later (camera settles)
    (3.0, lambda w: (S['result'].__setitem__('radar_yaw_delta_3s',
                                             round((comp(tower(w), 'Radar').get_world_rotation().yaw - S['yaw0']) % 360, 1)),
                     log(f'radar yaw delta {S["result"]["radar_yaw_delta_3s"]}'))),
    (0.5, lambda w: aim(1500, (0, 0, 250))),
    (1.0, lambda w: capture('act_intact_drum_close')),
    (0.5, lambda w: hits(w)),
    (1.5, lambda w: aim(1500, (0, 0, 250))),
    (1.0, lambda w: capture('act_holes_drum_a')),
    (0.2, lambda w: aim(1500, (0, 0, 250), OPP)),
    (1.0, lambda w: capture('act_holes_drum_b')),
    (0.2, lambda w: aim(1500, (0, 0, 1550))),
    (1.0, lambda w: capture('act_holes_cab')),
    (0.2, lambda w: aim(4200, (0, 0, 900))),
    (1.0, lambda w: capture('act_holes_wide')),
    (0.5, lambda w: kill(w)),
    (2.0, lambda w: (follow(w, '2s'), shot('act_death_2s', 5200, (0, 0, 700)))),
    (3.0, lambda w: (follow(w, '5s'), shot('act_death_5s', 5200, (0, 0, 500)))),
    (4.0, lambda w: (follow(w, '9s'), shot('act_death_9s', 5200, (0, 0, 300)))),
    (5.0, lambda w: follow(w, '14s')),
]


def tick(delta):
    S['t'] += delta
    if S.get('busy') or S['phase'] == 'done':
        return
    phase = S['phase']
    try:
        if phase == 'wait_load' and S['t'] > 15.0:
            world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            log(f'editor map {world.get_path_name()}')
            hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(0, 0, 20000), unreal.Vector(0, 0, -20000),
                                                         unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                         unreal.DrawDebugTrace.NONE, True)
            if hit:
                SPOT.z = hit.to_tuple()[4].z
            actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
            a = actors.spawn_actor_from_class(unreal.load_class(None, BP), SPOT)
            rts = a.get_component_by_class(unreal.RTSComponent)
            if rts:
                rts.set_editor_property('owning_player', 1)   # player-owned: no fog of war over the test
            actors.spawn_actor_from_class(unreal.CameraActor, SPOT + unreal.Vector(-4000, -4000, 3000))
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'wait_pie', S['t']
        elif phase == 'wait_pie':
            world = game_world()
            if world is not None and S['t'] - S['mark'] > 10.0:
                unreal.GameplayStatics.set_game_paused(world, False)
                cams = [c for c in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.CameraActor)]
                S['camera'] = min(cams, key=lambda c: (c.get_actor_location() - (SPOT + unreal.Vector(-4000, -4000, 3000))).length())
                if tower(world) is None:
                    log('tower not in the game world')
                    finish()
                    return
                inspect(world)
                S['phase'], S['mark'], S['step'] = 'steps', S['t'], 0
            elif S['t'] - S['mark'] > 150.0:
                log('pie never started')
                finish()
        elif phase == 'steps':
            if S['step'] >= len(STEPS):
                finish()
                return
            wait, action = STEPS[S['step']]
            if S['t'] - S['mark'] > wait:
                S['step'] += 1
                S['mark'] = S['t']
                action(game_world())
    except Exception as error:  # noqa: BLE001
        log(f'ERROR {phase} step {S.get("step")}: {error!r}')
        finish()


unreal.register_slate_post_tick_callback(tick)
log('script loaded')
