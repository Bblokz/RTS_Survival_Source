"""Pictures of shell holes and falling houses in play, light rig 2, on RTS_ToCopySmall (in memory, never saved): run with FALL=1 vel_pics.sh. -> V:/RR_Velbert/village/ue/fall_<house>_<moment>.png"""
import sys
import traceback

import unreal

sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain']
import vel_light  # noqa: E402

OUT = 'V:/RR_Velbert/village/ue/fall_'
BP = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Village/Blueprints/BP_VEL_%s'
HOUSES = {'Farm_A': 0}
TIMES = [0.6, 1.4, 2.6, 13.0]
S = dict(phase='load', t=0.0, mark=0.0, busy=False, queue=list(HOUSES), due=[])
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def say(m):
    unreal.log_warning('VEL_VIL_PIC ' + m)


def go(p):
    S['phase'], S['mark'] = p, S['t']


def shot(name):
    unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + name + '.png', camera=S['cam'])


def ground(w, x, y):
    h = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return h.to_tuple()[4].z if h and h.to_tuple()[0] else 0.0


def step():
    w, p, d = ues.get_game_world(), S['phase'], S['t'] - S['mark']
    if p == 'load' and S['t'] > 15:
        vel_light.apply()
        say('light faults %s' % vel_light.faults())
        sub, e = unreal.get_editor_subsystem(unreal.EditorActorSubsystem), ues.get_editor_world()
        for k, x in HOUSES.items():
            sub.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(BP % k), unreal.Vector(x, 0, ground(e, x, 0)), unreal.Rotator(0, 0, 180)).set_editor_property('tags', ['F_' + k])
        c = sub.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 0, 4000))
        c.set_editor_property('tags', ['F_CAM'])
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        go('wait')
    elif p == 'wait' and w is not None and d > 25:
        unreal.GameplayStatics.set_game_paused(w, False)
        for c in ('ShowFlag.PostProcessMaterial 0', 'r.ScreenPercentage 100'):
            unreal.SystemLibrary.execute_console_command(w, c)
        S['cam'] = unreal.GameplayStatics.get_all_actors_with_tag(w, 'F_CAM')[0]
        S['cam'].root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        go('next')
    elif p == 'wait' and d > 240:
        raise RuntimeError('play never started')
    elif p == 'next':
        if not S['queue']:
            say('finished')
            S['phase'] = 'done'
            unreal.SystemLibrary.quit_editor()
            return
        S['key'] = S['queue'].pop(0)
        S['house'] = unreal.GameplayStatics.get_all_actors_with_tag(w, 'F_' + S['key'])[0]
        go('settle')
    elif p in ('settle', 'holes', 'fall'):
        o = unreal.Vector(HOUSES[S['key']], 0, ground(w, HOUSES[S['key']], -2500))
        near = p == 'holes' or p == 'settle'
        eye = o + (unreal.Vector(-1700, 0, 1500) if near else unreal.Vector(-2500, 0, 3000))
        S['cam'].set_actor_location(eye, False, True)
        S['cam'].set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, o + unreal.Vector(0, 0, 350)), True)
        unreal.GameplayStatics.get_player_controller(w, 0).set_view_target_with_blend(S['cam'], 0.0)
        if p == 'settle' and d > 10:
            h = S['house']
            m = next(c for c in h.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == 'StaticMesh')
            holes, t = h.get_component_by_class(unreal.WallHoleDamageComponent), h.get_actor_transform()
            for i, a in enumerate(list(h.get_editor_property('AimOffsetPoints')) + [unreal.Vector(300, -250, 620), unreal.Vector(300, 320, 480)]):
                goal = t.transform_location(a)
                start = goal + unreal.Vector(-2500, 400 * (i - 1), 500)
                q = (goal - start).normal()
                hit = m.line_trace_component(start, start + q * 6000, False, False, False)
                if hit:
                    holes.debug_fire_test_hit(hit[0], q, 88.0)
            say('%s: %d holes' % (S['key'], holes.get_hole_count()))
            go('holes')
        elif p == 'holes' and d > 5 and not S.get('shot'):
            S['shot'] = True
            shot(S['key'] + '_holes')
        elif p == 'holes' and d > 8:
            S['shot'], S['due'] = False, list(TIMES)
            S['phase'], S['mark'] = 'fall', S['t']
            S['t0'] = None
        elif p == 'fall':
            if S['t0'] is None:
                if d > 3:
                    unreal.GameplayStatics.apply_damage(S['house'], 1e7, None, None, unreal.DamageType)
                    S['t0'] = unreal.GameplayStatics.get_time_seconds(w)
                return
            t = unreal.GameplayStatics.get_time_seconds(w) - S['t0']
            if S['due'] and t >= S['due'][0]:
                shot('%s_%ss' % (S['key'], str(S['due'].pop(0)).replace('.', '_')))
            if not S['due'] and t > 16:
                go('next')


def tick(delta):
    S['t'] += delta
    if S['busy'] or S['phase'] == 'done':
        return
    S['busy'] = True
    try:
        step()
    except Exception:  # noqa: BLE001
        say('ERROR ' + traceback.format_exc()[-900:])
        S['phase'] = 'done'
        unreal.SystemLibrary.quit_editor()
    finally:
        S['busy'] = False


unreal.register_slate_post_tick_callback(tick)
