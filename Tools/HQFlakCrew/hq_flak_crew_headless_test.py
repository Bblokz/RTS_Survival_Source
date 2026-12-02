"""Throwaway-editor test for the HQ flak platform's scavenger crew (RTS_BP_EmbTurret_HQ_Flak37).
Run in a throwaway DebugGame editor, never the shared one:
  UnrealEditor.exe RTS_Survival.uproject -DebugGame
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    -ExecCmds="py <this file>" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding

Spawns Ger_Bxp_HQPlatform, starts PIE, then checks the Flak child turret: three PitCrew meshes on SK_PostApoSoldier,
attached to the gun, feet height against the platform deck, and the loader's reload montage on OnReloadStarted.
Pictures: Saved/HQFlakCrew/hq_flak_<view>.png. Log: Saved/HQFlakCrew/result.json
"""
import json
import os
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/HQFlakCrew/'
os.makedirs(OUT, exist_ok=True)
BP = ('/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/HQ/HQFlakDefense/'
      'Ger_Bxp_HQPlatform.Ger_Bxp_HQPlatform_C')
SPOT = unreal.Vector(0, 0, 0)
VIEWS = {'rear_left': (-700, -600, 650), 'side': (200, -900, 500), 'front': (1100, 250, 600)}
S = {'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'views': list(VIEWS.items()), 'ok': True}


def log(message):
    S['log'].append(message)
    unreal.log('HQFLAKCREW ' + message)


def check(condition, message):
    if not condition:
        S['ok'] = False
    log(('PASS ' if condition else 'FAIL ') + message)


def finish():
    log('RESULT ' + ('PASS' if S['ok'] else 'FAIL'))
    json.dump(S['log'], open(OUT + 'result.json', 'w'), indent=1)
    unreal.SystemLibrary.quit_editor()
    S['phase'] = 'done'


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def find(world, class_name):
    return [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
            if a.get_class().get_name() == class_name]


def platform(world):
    return find(world, 'Ger_Bxp_HQPlatform_C')[0]


def turret(world):
    flak = [c for c in platform(world).get_components_by_class(unreal.ChildActorComponent) if c.get_name() == 'Flak'][0]
    return flak.get_editor_property('child_actor')


def crew_of(gun_actor):
    return sorted([c for c in gun_actor.get_components_by_class(unreal.SkeletalMeshComponent)
                   if 'PitCrew' in [str(t) for t in c.component_tags]], key=lambda c: c.get_name())


def deck_height(world, location, ignore):
    hit = unreal.SystemLibrary.line_trace_single(world, location + unreal.Vector(0, 0, 150),
                                                 location - unreal.Vector(0, 0, 600),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, ignore,
                                                 unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit else None


def check_crew(world):
    gun_actor = turret(world)
    check(gun_actor is not None and gun_actor.get_class().get_name() == 'RTS_BP_EmbTurret_HQ_Flak37_C',
          f'child turret is {gun_actor.get_class().get_name() if gun_actor else None}')
    gun = [c for c in gun_actor.get_components_by_class(unreal.SkeletalMeshComponent) if c.get_name() == 'Turret'][0]
    crew = crew_of(gun_actor)
    check(len(crew) == 3, f'{len(crew)} crew meshes')
    for member in crew:
        mesh = member.get_editor_property('skinned_asset')
        parent = member.get_attach_parent()
        check(mesh is not None and mesh.get_name() == 'SK_PostApoSoldier', f'{member.get_name()} mesh {mesh.get_name() if mesh else None}')
        check(parent == gun and str(member.get_attach_socket_name()) == 'B_Shield',
              f'{member.get_name()} attached to {parent.get_name() if parent else None}:{member.get_attach_socket_name()}')
        foot = member.get_socket_location('foot_l')
        root = member.get_world_location()
        deck = deck_height(world, root, [gun_actor])
        log(f'{member.get_name()} root {root} foot_l z {foot.z:.1f} deck under root {deck}')
        if deck is not None:
            check(abs(min(foot.z, root.z) - deck) < 25.0, f'{member.get_name()} feet within 25 cm of the deck '
                                                          f'(foot {foot.z:.1f}, deck {deck:.1f})')
    S['crew'], S['gun_actor'] = crew, gun_actor


def start_reload():
    pit_crew = S['gun_actor'].get_component_by_class(unreal.GunPitCrewComponent)
    pit_crew.on_reload_started(5.0)
    S['loading_at_start'] = pit_crew.get_is_loading()


def check_reload():
    loader = S['crew'][0]
    instance = loader.get_anim_instance()
    montage = instance.get_current_active_montage() if instance else None
    check(S.get('loading_at_start', False), 'PitCrew reports a loading drill after OnReloadStarted(5 s)')
    check(montage is not None and montage.get_name() == 'Montage_937_Loader_Reload',
          f'loader plays {montage.get_name() if montage else None}')


def aim_camera(world, eye_local):
    target = platform(world).get_actor_location() + unreal.Vector(206, 0, 330)
    if 'camera' not in S:
        S['camera'] = min(find(world, 'CameraActor'),
                          key=lambda c: (c.get_actor_location() - (SPOT + unreal.Vector(-700, -600, 650))).length())
        S['camera'].root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    eye = platform(world).get_actor_location() + unreal.Vector(*eye_local)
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
            ground = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(0, 0, 20000), unreal.Vector(0, 0, -20000),
                                                            unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                            unreal.DrawDebugTrace.NONE, True)
            if ground:
                SPOT.z = ground.to_tuple()[4].z
            actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
            bxp = actors.spawn_actor_from_class(unreal.load_class(None, BP), SPOT)
            bxp.get_component_by_class(unreal.RTSComponent).set_editor_property('owning_player', 1)
            actors.spawn_actor_from_class(unreal.CameraActor, SPOT + unreal.Vector(-700, -600, 650))
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'wait_pie', S['t']
        elif phase == 'wait_pie':
            world = game_world()
            if world is not None and S['t'] - S['mark'] > 10.0:
                unreal.GameplayStatics.set_game_paused(world, False)
                check_crew(world)
                start_reload()
                S['phase'], S['mark'] = 'reload', S['t']
            elif S['t'] - S['mark'] > 120.0:
                log('pie never started')
                S['ok'] = False
                finish()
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
                unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, f'{OUT}hq_flak_{name}.png',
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
