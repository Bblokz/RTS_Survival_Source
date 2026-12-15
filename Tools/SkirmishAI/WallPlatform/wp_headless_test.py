"""Throwaway-editor test of the wall gun platforms (never the shared editor). Launch (see run_wp_game.sh):
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    -ExecCmds="py <this file>" -unattended -nosplash -DisablePlugins=Fab -NoLiveCoding
Env WP_TEST_DESIGNS (default ABCDE). Per design, side by side 30 m apart on a Rus wall straight:
  spawn the wall straight + the platform (player 1), start the platform's construction, picture at ~10 / 50 / 100 %,
  check the turrets (53-K, DShKs, mortar) are hidden while it builds and shown when built, shell holes from debug hits,
  then kill it and follow the sink. Pictures + result JSON in Saved/SkirmishAI/WallPlatform/test/.
"""
import json
import os

import unreal

OUT = unreal.Paths.project_saved_dir() + 'SkirmishAI/WallPlatform/test/'
ROOT = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusWallPlatform/'
WALL = os.environ.get('WP_WALL_BP', '')
DESIGNS = os.environ.get('WP_TEST_DESIGNS', 'ABCDE')
PLATFORM_MOUNT = unreal.Vector(130, -590, 0)
SPACING = 3000.0
EYE = unreal.Vector(0.75, -0.45, 0.48)
S = {'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'result': {}, 'actors': {}}


def log(message):
    S['log'].append(message)
    unreal.log('WPTEST ' + message)


def finish():
    os.makedirs(OUT, exist_ok=True)
    json.dump({'log': S['log'], 'result': S['result']}, open(OUT + 'result.json', 'w'), indent=1, default=str)
    S['phase'] = 'done'
    unreal.SystemLibrary.quit_editor()


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def spot(i):
    return unreal.Vector(i * SPACING - SPACING * (len(DESIGNS) - 1) / 2, 0, S['z'])


def platform(world, d):
    name = 'Rus_BXP_WallPlatform_%s_C' % d
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if a.get_class().get_name() == name:
            return a
    return None


def child_turrets(a):
    out = {}
    for c in a.get_components_by_class(unreal.ChildActorComponent):
        child = c.get_editor_property('child_actor')
        out[c.get_name()] = {'hidden': child.get_editor_property('hidden') if child else None, 'class': child.get_class().get_name() if child else None, 'visible': c.is_visible()}
    return out


def aim(target, distance, eye=None):
    cam = S['camera']
    look = target
    pos = look + (eye or EYE) * distance
    cam.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    cam.set_actor_location(pos, False, True)
    cam.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(pos, look), True)
    unreal.GameplayStatics.get_player_controller(game_world(), 0).set_view_target_with_blend(cam, 0.0)


def capture(name):
    S['busy'] = True  # the screenshot pumps engine ticks: never run the next step inside it
    try:
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 1000, OUT + name + '.png', camera=S['camera'])
    finally:
        S['busy'] = False
    log('shot ' + name)


def all_aim():
    mid = unreal.Vector(0, -590, S['z'] + 600)
    aim(mid, 2.4 * SPACING * max(len(DESIGNS), 2) / 2.5, unreal.Vector(0.35, -0.75, 0.55))


def start_all(world):
    lib = unreal.NomadicDeployEditorLibrary
    for i, d in enumerate(DESIGNS):
        a = platform(world, d)
        if a is None:
            log('%s: platform not in the game world' % d)
            continue
        xf = unreal.Transform(spot(i), unreal.Rotator(0, 0, 0), unreal.Vector(1, 1, 1))
        site = xf.transform_location(PLATFORM_MOUNT)
        lib.test_start_bxp_construction(a, site, unreal.Rotator(0, 0, 0))
        S['result'].setdefault(d, {})['status_start'] = lib.test_get_bxp_status(a)
        S['result'][d]['turrets_building'] = child_turrets(a)
    log('construction started ' + json.dumps({d: S['result'].get(d, {}).get('status_start') for d in DESIGNS}))


def status(world, label):
    lib = unreal.NomadicDeployEditorLibrary
    for d in DESIGNS:
        a = platform(world, d)
        if a is None:
            S['result'].setdefault(d, {})[label] = 'gone'
            continue
        S['result'].setdefault(d, {})[label] = {'status': lib.test_get_bxp_status(a), 'turrets': child_turrets(a)}
    log(label + ' ' + json.dumps({d: S['result'][d][label] if isinstance(S['result'][d][label], str)
                                  else S['result'][d][label]['status'] for d in DESIGNS}))


def hits(world):
    for i, d in enumerate(DESIGNS):
        a = platform(world, d)
        if a is None:
            continue
        holes = a.get_component_by_class(unreal.WallHoleDamageComponent)
        mesh = [c for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == 'BuildingMeshComponent'][0]
        xf = a.get_actor_transform()
        out = []
        for start, direction, cal in (((1600, 0, 790), (-1, 0, 0), 76), ((1600, 200, 600), (-1, 0, 0), 122),
                                      ((-1800, -200, 900), (1, 0, 0), 100), ((0, -1800, 850), (0, 1, 0), 85)):
            ws = xf.transform_location(unreal.Vector(*start))
            dv = xf.transform_direction(unreal.Vector(*direction))
            r = mesh.line_trace_component(ws, ws + dv * 4000, False, False, False)
            if not r:
                out.append('%s missed' % (start,))
                continue
            removed = holes.debug_fire_test_hit(r[0], dv, float(cal))
            local = xf.inverse_transform_location(r[0])
            out.append('%dmm at (%.0f,%.0f,%.0f) removed %.2f m2' % (cal, local.x, local.y, local.z, removed))
        S['result'][d]['hits'] = out
        S['result'][d]['hole_count'] = holes.get_hole_count()
        S['result'][d]['slots_after'] = [mesh.get_material(k).get_name() if mesh.get_material(k) else None
                                         for k in range(mesh.get_num_materials())]
    log('hits ' + json.dumps({d: S['result'][d].get('hole_count') for d in DESIGNS}))


def kill(world):
    S['z0'] = {}
    for d in DESIGNS:
        a = platform(world, d)
        if a is not None:
            S['z0'][d] = a.get_actor_location().z
            unreal.GameplayStatics.apply_damage(a, 1.0e7, None, None, None)
    log('lethal damage applied')


def follow(world, label):
    for d in DESIGNS:
        a = platform(world, d)
        S['result'][d].setdefault('death', []).append(
            '%s: %s' % (label, 'gone' if a is None else 'dz %.0f' % (a.get_actor_location().z - S['z0'].get(d, 0))))
    log('death ' + label)


def close_aim(d, height=850, dist=2600):
    aim(spot(DESIGNS.index(d)) + unreal.Vector(0, -590, height), dist)


def shots(tag, height=850, dist=2600, first_wait=0.5):
    out = []
    for k, d in enumerate(DESIGNS):
        out.append((first_wait if k == 0 else 0.2, (lambda d: lambda w: close_aim(d, height, dist))(d)))
        out.append((1.0, (lambda d: lambda w: capture('%s_%s' % (d, tag)))(d)))
    return out


STEPS = [(1.0, lambda w: start_all(w)), (0.5, lambda w: all_aim()), (1.0, lambda w: capture('all_build_early')),
         (0.2, lambda w: status(w, 'early'))]
STEPS += shots('build_early', first_wait=0.2)
STEPS += [(4.0, lambda w: all_aim()), (1.0, lambda w: (capture('all_build_mid'), status(w, 'mid')))]
STEPS += shots('build_mid', first_wait=0.2)
STEPS += [(1.0, lambda w: wait_built(w)), (1.0, lambda w: all_aim()), (1.0, lambda w: (capture('all_built'), status(w, 'built')))]
STEPS += shots('built')
STEPS += [(0.5, lambda w: hits(w))]
STEPS += shots('holes', 750, 2000, 1.5)
STEPS += [(0.5, lambda w: kill(w)), (0.2, lambda w: all_aim()), (2.0, lambda w: (follow(w, '2s'), capture('all_death_2s'))),
          (4.0, lambda w: (follow(w, '6s'), capture('all_death_6s'))), (8.0, lambda w: follow(w, '14s'))]


def wait_built(world):
    """Repeats this step (up to 90 s) until every platform reports BXS_Built; logs the build time."""
    lib = unreal.NomadicDeployEditorLibrary
    states = [lib.test_get_bxp_status(platform(world, d)) for d in DESIGNS if platform(world, d)]
    S.setdefault('wait_t0', S['t'])
    if all(x == 'BXS_Built' for x in states) or S['t'] - S['wait_t0'] > 90.0:
        log('built after %.1f s more: %s' % (S['t'] - S['wait_t0'], states))
        return
    S['step'] -= 1


def tick(delta):
    S['t'] += delta
    if S.get('busy') or S['phase'] == 'done':
        return
    phase = S['phase']
    try:
        if phase == 'wait_load' and S['t'] > 15.0:
            world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(0, 0, 20000), unreal.Vector(0, 0, -20000),
                                                         unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                         unreal.DrawDebugTrace.NONE, True)
            S['z'] = hit.to_tuple()[4].z if hit else 0.0
            actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
            for i, d in enumerate(DESIGNS):
                if WALL:
                    actors.spawn_actor_from_class(unreal.load_class(None, WALL), spot(i))
                cls = unreal.load_class(None, ROOT + 'Rus_BXP_WallPlatform_%s.Rus_BXP_WallPlatform_%s_C' % (d, d))
                a = actors.spawn_actor_from_class(cls, spot(i) + PLATFORM_MOUNT)
                rts = a.get_component_by_class(unreal.RTSComponent)
                if rts:
                    rts.set_editor_property('owning_player', 1)
            actors.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(-6000, -9000, S['z'] + 5000))
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'wait_pie', S['t']
            log('spawned, wall %s' % (WALL or 'none'))
        elif phase == 'wait_pie':
            world = game_world()
            if world is not None and S['t'] - S['mark'] > 10.0:
                unreal.GameplayStatics.set_game_paused(world, False)
                S['camera'] = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.CameraActor)[0]
                status(world, 'pie_start')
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
        import traceback
        log('ERROR %s step %s: %s' % (phase, S.get('step'), traceback.format_exc()))
        finish()


unreal.register_slate_post_tick_callback(tick)
log('script loaded')
