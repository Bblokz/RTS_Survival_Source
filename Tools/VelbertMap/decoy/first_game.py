"""first_game.sh, step 2, in the running game (-game): is a wall grey, or is something in front of the camera, in the 5 s after lighting, a hit and the fire?
Window captures every 0.25 s. The log says for each: real time since the change, world, camera, view target and every mesh or effect within 3 m of the camera.
Pictures V:/RR_Velbert/decoy/game/. Saves nothing."""
import math
import os
import time
import traceback
import unreal
OUT, V, NEAR = 'V:/RR_Velbert/decoy/game/', unreal.Vector, 300.0
os.makedirs(OUT, exist_ok=True)
S = dict(i=0, last=time.time(), world=None, a={}, mark=0.0)
log = lambda m: unreal.log_warning('DECOY ' + m)  # noqa: E731
live = lambda cls: [o for o in unreal.ObjectIterator(cls) if 'Default__' not in o.get_path_name() and 'PersistentLevel' in o.get_path_name()]  # noqa: E731
cmd = lambda text: unreal.SystemLibrary.execute_console_command(S['world'], text)  # noqa: E731


START = {'__name__': 'start_view_parts'}                              # of package terrain, read only: how the start plate is pressed
_src = open('D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/start_view.py', encoding='utf-8').read()
exec(compile(_src[:_src.index('STEPS = [')], 'start_view.py', 'exec'), START)


def begin():
    for a in live(unreal.Actor):
        if a.get_class().get_name() in ('BP_VelbertDirector_C', 'BP_MissionManager_C'):
            a.destroy_actor()                                    # in this game only: nobody else changes the states
            continue
        for t in a.get_editor_property('tags'):
            if str(t).startswith(('VEL_Lie_1', 'VEL_Dummy_1_')):
                S['a'][str(t)] = a
    log('actors %s, class %s' % (sorted(S['a']), S['a']['VEL_Dummy_1_2'].get_class().get_path_name()))
    for text in ('ShowFlag.PostProcessMaterial 0', 'DisableAllScreenMessages', 'showhud'):
        cmd(text)
    S['cam'] = unreal.MissionMapTestLibrary.map_test_spawn_actor(S['world'], unreal.CameraActor, V(0, 0, 4000), unreal.Rotator())
    S['cam'].camera_component.set_editor_property('constrain_aspect_ratio', False)
    S['cam'].camera_component.set_field_of_view(90.0)
    put(0, 1, True)
    log('paused: %s' % unreal.GameplayStatics.is_game_paused(S['world']))


def put(lie, dummy, instant):
    for t, a in S['a'].items():
        a.call_method('SetVelbertState', args=(lie if 'Lie' in t else dummy, instant))
    S['mark'] = time.time()


def view(tag, arm, pitch=50.0):
    p = S['a'][tag].get_actor_location()
    S['cam'].set_actor_location(p + V(-arm * math.cos(math.radians(pitch)), 0, 300 + arm * math.sin(math.radians(pitch))), False, True)
    S['cam'].set_actor_rotation(unreal.Rotator(0.0, -pitch, 0.0), True)
    unreal.GameplayStatics.get_player_controller(S['world'], 0).set_view_target_with_blend(S['cam'], 0.0)


def beside(at):
    """Visible meshes and effects whose box reaches within 3 m of the camera."""
    t0, out, n = time.time(), [], 0
    for cls in (unreal.StaticMeshComponent, unreal.SkeletalMeshComponent, unreal.NiagaraComponent):
        for c in unreal.ObjectIterator(cls):
            try:
                if c.get_world() != S['world'] or not c.is_visible():
                    continue
                n += 1
                o, e, _ = unreal.SystemLibrary.get_component_bounds(c)
                gap = max(abs(at.x - o.x) - e.x, abs(at.y - o.y) - e.y, abs(at.z - o.z) - e.z)
                if gap < NEAR:
                    what = c.get_editor_property('asset') if cls is unreal.NiagaraComponent else c.get_editor_property('static_mesh' if cls is unreal.StaticMeshComponent else 'skeletal_mesh_asset')
                    out.append('%s of %s %s box %.0fx%.0fx%.0f gap %.0f' % (what.get_name() if what else None, c.get_owner().get_name() if c.get_owner() else None, c.get_name(), 2 * e.x, 2 * e.y, 2 * e.z, gap))
            except Exception as x:  # noqa: BLE001
                out.append('unread %s %s' % (cls.__name__, str(x)[:60]))
                break
    return out, n, (time.time() - t0) * 1000


def shot(name):
    cmd('Shot filename="%s%s.png"' % (OUT, name))
    ms, pc = (time.time() - S['mark']) * 1000, unreal.GameplayStatics.get_player_controller(S['world'], 0)
    m = unreal.GameplayStatics.get_player_camera_manager(S['world'], 0)
    at, rot, seen = m.get_camera_location(), m.get_camera_rotation(), pc.get_view_target()
    near, n, cost = beside(at)
    log('PICTURE %s | %.0f ms after the change | world %s | camera (%.0f, %.0f, %.0f) pitch %.0f fov %.0f, my camera %.0f cm away | view target %s | within 3 m: %s | %d parts looked at in %.0f ms' % (
        name, ms, S['world'].get_path_name(), at.x, at.y, at.z, rot.pitch, m.get_fov_angle(), at.distance(S['cam'].get_actor_location()), seen.get_name() if seen else None, near or 'nothing', n, cost))


def hit(tag):
    a = S['a'][tag]
    m = next(c for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == 'StaticMesh')
    h, t = a.get_component_by_class(unreal.WallHoleDamageComponent), a.get_actor_transform()
    for i, p in enumerate(a.get_editor_property('aim_offset_points')):
        goal = t.transform_location(p)
        start = goal + V(-3000, 300 * (i - 1), 250)
        d = (goal - start).normal()
        got = m.line_trace_component(start, start + d * 6000, False, False, False)
        if got:
            h.debug_fire_test_hit(got[0], d, 88.0)
    S['mark'] = time.time()
    log('holes %s: %d, materials %s' % (tag, h.get_hole_count(), [m.get_material(i).get_name() for i in range(m.get_num_materials())]))


def row(name):
    return [(0.0 if i == 0 else 0.25, lambda i=i: shot('%s_%02d' % (name, i))) for i in range(21)]


PLAN = [(20.0, lambda: START['press_start'](S['world'])), (6.0, begin), (12.0, lambda: view('VEL_Dummy_1_2', 3000)), (3.0, lambda: shot('dark')),
        (1.0, lambda: put(1, 2, False))] + row('light') + [
        (3.0, lambda: hit('VEL_Dummy_1_2'))] + row('hit') + [
        (1.0, lambda: view('VEL_Dummy_1_1', 1500, 35.0)), (2.0, lambda: hit('VEL_Dummy_1_1'))] + row('low') + [
        (1.0, lambda: view('VEL_Dummy_1_1', 3000)), (1.0, lambda: S['a']['VEL_Dummy_1_1'].call_method('SetVelbertState', args=(3, False))), (0.0, lambda: S.update(mark=time.time()))] + row('fire') + [
        (14.0, lambda: shot('burnt')), (1.0, lambda: (log('finished'), cmd('quit')))]


def tick(dt):
    try:
        if S['world'] is None:
            S['world'] = next((w for w in unreal.ObjectIterator(unreal.World) if w.get_name() == 'Decoy_Proof' and unreal.GameplayStatics.get_player_controller(w, 0)), None)
            S['last'] = time.time()
            return
        if S['i'] < len(PLAN) and time.time() - S['last'] >= PLAN[S['i']][0]:
            S['last'], do = time.time(), PLAN[S['i']][1]
            S['i'] += 1
            do()
        pc = unreal.GameplayStatics.get_player_controller(S['world'], 0)
        if S.get('cam') and pc.get_view_target() != S['cam']:
            log('view target was %s, set back' % pc.get_view_target().get_name())
            pc.set_view_target_with_blend(S['cam'], 0.0)
    except Exception:  # noqa: BLE001
        log('ERROR ' + traceback.format_exc().replace(chr(10), ' | '))
        unreal.unregister_slate_post_tick_callback(HANDLE)
        cmd('quit')


HANDLE = unreal.register_slate_post_tick_callback(tick)
