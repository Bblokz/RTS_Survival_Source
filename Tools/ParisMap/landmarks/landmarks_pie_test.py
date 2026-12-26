"""Throwaway-editor test of the Paris landmarks on RTS_ToCopySmall (never saved): run through landmarks_test.sh.

Places the four landmarks with the metal piles of the map build in Orsay and Palais, rebuilds the editor navmesh, starts PIE:
1. nav: nav boxes off the navmesh, HeavyTank paths from outside each opening to the middle of the hall;
2. drive: one Tiger H1 per hall goes in through one opening, stops inside, leaves through another, comes back in and
   leaves again (ROUTES); the log says how close it got and how long it took;
3. shells: a Panzer IV fires at Ecole and Chaillot; every hole section then gets one test hit (Debug_FireTestHit);
4. deadly damage must leave the building standing;
5. pictures from the game camera and closer.
Results: Saved/Paris/landmarks/test/result.json + PNGs.
"""
import json
import math
import os

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/Paris/landmarks/test/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/Paris/Landmarks/'
RES = '/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/Resource_Metal_'
VEH = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/'
TIGER = VEH + 'Ger_Heavy/Tiger/Ger_Vehicle_TigerH1'
PZ4 = VEH + 'Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G'
AT = {'Palais': (-9000, 0), 'Orsay': (-3000, 0), 'Chaillot': (2500, 0), 'Ecole': (8000, 0)}
HALL = [("Rails", 110, -1330, 90), ("Rails", -200, -1300, 91), ("Barrels", -600, -1150, 0), ("Ruin1", -420, 1330, 0)]     # see check_hall.py
TURN = {'Palais': 0.0, 'Orsay': 180.0}
OUT = {'east': (0, 3600), 'west': (0, -3600), 'north': (2400, 0), 'south': (-2400, 0)}
INSIDE = (0, 0)
ROUTES = {'Palais': ['in', 'north', 'in', 'south', 'in', 'east'], 'Orsay': ['in', 'north', 'in', 'south', 'in', 'west', 'in', 'north', 'in', 'east']}      # starts outside the east end
LEG_SECONDS = 45.0
VIEWS = {   # name: (landmark, eye offset, look offset)
    'palais_game': ('Palais', (0, 3300, 3900), (0, 0, 200)), 'palais_north': ('Palais', (3300, 0, 3900), (0, 0, 200)),
    'palais_low': ('Palais', (2600, 4600, 1300), (0, 0, 700)), 'orsay_game': ('Orsay', (0, 3300, 3900), (0, 0, 200)),
    'orsay_north': ('Orsay', (3300, 0, 3900), (0, 0, 200)), 'orsay_low': ('Orsay', (4600, 2300, 1300), (0, 0, 700)),
    'chaillot_game': ('Chaillot', (-3100, 1000, 3900), (0, 0, 200)), 'chaillot_low': ('Chaillot', (-3900, 1500, 1200), (0, 0, 600)),
    'skyline_300': ('Orsay', (3000, -17000, 3500), (3000, -47000, 900)), 'skyline_420': ('Orsay', (15000, -5000, 6000), (5000, -47000, 1000)),
    'skyline_800': ('Orsay', (3000, 16000, 9000), (3000, -50000, 500)), 'skyline_church': ('Orsay', (12000, -12000, 4500), (18000, -66000, 4500)),
    'ecole_game': ('Ecole', (3300, 0, 3900), (0, 0, 400)), 'ecole_low': ('Ecole', (4800, 2200, 1500), (0, 0, 800)),
}
def north_edge():
    """The real skyline of the map's north side, turned to the west of the test row: (name, x, y, yaw, scale)."""
    out = []
    for a in json.load(open('D:/UE5Projects/RTS_Survival/Saved/Paris/landmarks/placement.json'))['actors']:
        if '_Sky_' in a['label'] and a['at'][0] > 44000:
            out.append((a['class'].rsplit('BP_ParisLmk_Far_', 1)[1][:-2], a['at'][1], -a['at'][0], a['yaw'] - 90, a['scale']))
    return out


NO_PICS = '-lmknopics' in unreal.SystemLibrary.get_command_line().lower()     # logic only, for a -nullrhi run
PROBE = '-lmkprobe' in unreal.SystemLibrary.get_command_line().lower()      # only the navmesh maps of both halls
if not NO_PICS:                             # the graphics card is shared: the long drive is for the logic run
    ROUTES = {k: v[:2] for k, v in ROUTES.items()}
S = {'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'pics': [], 'lm': {}, 'drive': {}, 'busy': False}
os.makedirs(ROOT, exist_ok=True)
CH = unreal.CollisionChannel


def log(m):
    S['log'].append('%.1f %s' % (S['t'], m))
    unreal.log('LMKT ' + m)


def go(phase):
    S['phase'], S['mark'] = phase, S['t']


def finish():
    json.dump(S['log'], open(ROOT + ('result_logic.json' if NO_PICS else 'result.json'), 'w'), indent=1)
    S['phase'] = 'done'
    unreal.SystemLibrary.quit_editor()


ues = lambda: unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
V = unreal.Vector


def cls(path):
    c = unreal.EditorAssetLibrary.load_blueprint_class(path)
    assert c, path
    return c


def ground_z(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, V(x, y, 20000), V(x, y, -20000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 False, [], unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit and hit.to_tuple()[0] else 0.0


def put(world, c, x, y, z, yaw=0.0):
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    spawn = sub.spawn_actor_from_class
    if isinstance(c, str):                      # from the asset: the class route divides by zero under -nullrhi
        c, spawn = unreal.load_asset(c), sub.spawn_actor_from_object
    return spawn(c, V(x, y, z), unreal.Rotator(0, 0, yaw))


def place():
    world = ues().get_editor_world()
    log('map ' + world.get_path_name())

    def spawn(path, x, y, yaw=0.0, up=0.0, label=None):
        a = put(world, path, x, y, ground_z(world, x, y) + up, yaw)
        log('placed %s' % (label or path))
        if label:
            a.set_actor_label(label)
        return a

    def tank(path, x, y, yaw, label):
        a = spawn(path, x, y, yaw, 60, label)
        r = a.get_component_by_class(unreal.RTSComponent)
        if r:
            r.set_editor_property('owning_player', 1)
    for name, (x, y) in AT.items():
        spawn(HOME + 'BP_ParisLmk_' + name, x, y, label='LMK_' + name)
        if name in TURN:
            t = math.radians(TURN[name])
            for k, (r, dx, dy, yaw) in enumerate(HALL):
                spawn(RES + r, x + dx * math.cos(t) - dy * math.sin(t), y + dx * math.sin(t) + dy * math.cos(t), yaw + TURN[name], label='RES_%s_%d' % (name, k))
            tank(TIGER, x + OUT['east'][0], y + OUT['east'][1], -90, 'TANK_' + name)
    tank(PZ4, AT['Ecole'][0] + 4200, 1500, 180, 'TANK_Ecole')
    tank(PZ4, AT['Chaillot'][0] - 1700, -900 - 1500, 60, 'TANK_Chaillot')
    for n, x, y, yaw, scale in north_edge():
        put(world, HOME + 'BP_ParisLmk_Far_' + n, x, y, 100, yaw).set_actor_scale3d(V(scale, scale, scale))
    if not NO_PICS:                             # placing a native class divides by zero under -nullrhi
        put(world, unreal.CameraActor, 0, 6000, 3000).set_actor_label('LMK_Cam')


def find(world):
    tanks = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.TankMaster)
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.DestructableEnvActor):
        n = a.get_class().get_name()
        for k in AT:
            if n == 'BP_ParisLmk_%s_C' % k:
                S['lm'][k] = a
    S['tanks'] = {}
    for k, p in (('Palais', (AT['Palais'][0], 3600)), ('Orsay', (AT['Orsay'][0], 3600)), ('Ecole', (AT['Ecole'][0] + 4200, 1500)),
                 ('Chaillot', (AT['Chaillot'][0] - 1700, -2400))):
        near = [t for t in tanks if (t.get_actor_location() - V(p[0], p[1], t.get_actor_location().z)).length() < 700]
        if near:
            S['tanks'][k] = near[0]
    for t in S['tanks'].values():               # the test map has enemy aircraft
        t.set_editor_property('can_be_damaged', False)
    cams = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.CameraActor)
    S['camera'] = min(cams, key=lambda c: (c.get_actor_location() - V(0, 6000, 3000)).length()) if cams else None
    log('landmarks %s tanks %s' % (sorted(S['lm']), sorted(S['tanks'])))
    for k, a in S['lm'].items():
        comps = a.get_components_by_class(unreal.StaticMeshComponent)
        log('%s health %.0f meshes %d holes %d nav %d aims %d' % (k, a.get_editor_property('Health'), len(comps), len(a.get_components_by_class(unreal.WallHoleDamageComponent)),
            len(a.get_components_by_class(unreal.BoxComponent)), len(a.get_editor_property('AimOffsetPoints'))))


def nav_data(world, name):
    for n in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.RecastNavMesh):
        if name in n.get_name():
            return n


def path_len(world, a, b, data):
    p = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, a, b, data)
    pts = list(p.get_editor_property('path_points')) if p else []
    if not pts:
        return None
    return sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1)), p.is_partial(), (pts[-1] - b).length()


def spot(name, key):
    x, y = AT[name]
    d = INSIDE if key == 'in' else OUT[key]
    return V(x + d[0], y + d[1], S['gz'][name] + 20)


def nav_checks(world):
    datas = [n.get_name() for n in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.RecastNavMesh)]
    log('nav data %s' % datas)
    for name in ('Palais', 'Orsay'):
        for kind in ('LightTank', 'MediumTank', 'HeavyTank'):
            data = nav_data(world, kind)
            if not data:
                continue
            for side in OUT:
                r = path_len(world, spot(name, side), spot(name, 'in'), data)
                straight = (spot(name, side) - spot(name, 'in')).length()
                log('nav %s %s from %s: %s (straight %.0f)' % (name, kind, side, 'NO PATH' if r is None else 'path %.0f partial %s end gap %.0f' % r, straight))
    nav = unreal.NavigationSystemV1
    fn = getattr(nav, 'k2_project_point_to_navigation', None) or getattr(nav, 'project_point_to_navigation', None)
    for k, a in S['lm'].items():
        inside = 0
        boxes = a.get_components_by_class(unreal.BoxComponent)
        for b in boxes:
            c = b.get_world_location()
            r = fn(world, V(c.x, c.y, S['gz'][k] + 20), None, None, V(20, 20, 80))
            inside += bool(r[0]) if isinstance(r, tuple) else r is True or (r is not None and r is not False)
        log('nav %s: %d of %d nav box centres still on the navmesh' % (k, inside, len(boxes)))


def gates(world):
    """Heavy tank paths with their corner points, and whether the path cost says more than its length."""
    data = nav_data(world, 'HeavyTank')
    for name in ('Palais', 'Orsay'):
        for side in OUT:
            p = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, spot(name, side), spot(name, 'in'), data)
            pts = [(round(q.x - AT[name][0]), round(q.y - AT[name][1])) for q in p.get_editor_property('path_points')] if p else []
            log('gate %s %s length %.0f cost %.0f %s' % (name, side, p.get_path_length(), p.get_path_cost(), pts))


def nav_maps(world):
    """Prints both halls as the heavy tank's navmesh sees them (1 m cells, north up, east right; '#' = closed) and the metal boxes."""
    for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if a.get_class().get_name().startswith('Resource_Metal_'):
            p = a.get_actor_location()
            for c in a.get_components_by_class(unreal.PrimitiveComponent):
                if c.get_editor_property('can_ever_affect_navigation') and c.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION:
                    o, e, _ = unreal.SystemLibrary.get_component_bounds(c)
                    log('metal %s at (%.0f, %.0f) %s: box centre (%.0f, %.0f) half (%.0f, %.0f, %.0f)' % (a.get_class().get_name(), p.x, p.y, c.get_name(), o.x - p.x, o.y - p.y, e.x, e.y, e.z))
        if a.get_class().get_name() == 'Resource_Metal_Ruin1_C':
            for c in a.get_components_by_class(unreal.ActorComponent):
                t = '%s %s' % (c.get_class().get_name(), c.get_name())
                for q in ('can_ever_affect_navigation', 'area_class', 'fill_collision_underneath_for_navmesh'):
                    try:
                        t += ' %s=%s' % (q, c.get_editor_property(q))
                    except Exception:  # noqa: BLE001
                        pass
                if isinstance(c, unreal.PrimitiveComponent):
                    o, e, _ = unreal.SystemLibrary.get_component_bounds(c)
                    t += ' coll %s half (%.0f, %.0f, %.0f) off (%.0f, %.0f)' % (c.get_collision_enabled(), e.x, e.y, e.z, o.x - a.get_actor_location().x, o.y - a.get_actor_location().y)
                log('ruin1 ' + t)
    gates(world)
    data = nav_data(world, 'HeavyTank')
    fn = getattr(unreal.NavigationSystemV1, 'k2_project_point_to_navigation', None) or unreal.NavigationSystemV1.project_point_to_navigation
    for name in ('Palais', 'Orsay'):
        log('MAP %s y -3000..3000' % name)
        for x in range(1900, -2000, -100):
            row = ''
            for y in range(-3000, 3001, 100):
                r = fn(world, V(AT[name][0] + x, AT[name][1] + y, S['gz'][name] + 20), data, None, V(30, 30, 120))
                ok = bool(r[0]) if isinstance(r, tuple) else r is True or (r is not None and r is not False)
                row += '.' if ok else '#'
            log('MAP %6d %s' % (x, row))


def drive(world):
    """Advances both tanks along their routes; True when both are done."""
    done = True
    for name, route in ROUTES.items():
        d = S['drive'].setdefault(name, dict(i=-1, t=0, last=None, still=0))
        tank = S['tanks'].get(name)
        if tank is None or d['i'] >= len(route):
            continue
        if not unreal.SystemLibrary.is_valid(tank):
            log('drive %s LOST the tank on leg %d' % (name, d['i']))
            S['tanks'].pop(name)
            continue
        done = False
        loc = tank.get_actor_location()
        if d['last'] is not None and (loc - d['last']).length() < 2.0:
            d['still'] += 1
        else:
            d['still'] = 0
        d['last'] = loc
        if d['i'] >= 0:
            goal = spot(name, route[d['i']])
            gap = math.hypot(loc.x - goal.x, loc.y - goal.y)
            el = S['t'] - d['t']
            ai = tank.get_controller()              # a tank ends its order up to about 5 m from the goal
            if d['still'] == 12:                # about 3 s without moving
                log('drive %s leg %d stands still since %.1f s, gap %.0f cm, at (%.0f, %.0f) local' % (name, d['i'], el - 3, gap, loc.x - AT[name][0], loc.y - AT[name][1]))
                kinds = [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2]
                near = unreal.SystemLibrary.sphere_overlap_components(world, loc, 420, kinds, None, [tank]) or []
                log('   heading %.0f, near: %s' % (tank.get_actor_rotation().yaw, sorted({'%s.%s' % (c.get_owner().get_class().get_name(), c.get_name()) for c in near})[:12]))
                log('   move status %s' % (ai.get_move_status() if ai else None))
            ended = gap < 600 and d['still'] >= 4 and ai is not None and ai.get_move_status() == unreal.PathFollowingStatus.IDLE
            if not (gap < 350 or ended or el > LEG_SECONDS):
                continue
            log('drive %s leg %d to %s: %s, gap %.0f cm after %.1f s, at (%.0f, %.0f) local' % (
                name, d['i'], route[d['i']], 'ARRIVED' if gap < 350 else 'ARRIVED, order ended' if ended else 'FAILED', gap, el, loc.x - AT[name][0], loc.y - AT[name][1]))
        d['i'] += 1
        if d['i'] < len(route):
            r = tank.move_to_location(spot(name, route[d['i']]), True, unreal.Rotator(0, 0, 0), False)
            d['t'] = S['t']
            log('drive %s order %s -> %s' % (name, route[d['i']], r))
    return done


def holes(a):
    return a.get_components_by_class(unreal.WallHoleDamageComponent)


def test_hits():
    for k, a in S['lm'].items():
        c0 = a.get_actor_location()
        for h in holes(a):
            n = str(h.get_editor_property('WallMeshComponentName'))
            mesh = [m for m in a.get_components_by_class(unreal.StaticMeshComponent) if m.get_name() == n][0]
            o, e, _ = unreal.SystemLibrary.get_component_bounds(mesh)
            before, removed, tries = h.get_hole_count(), 0.0, 0
            for ang in (0, 180, 90, 270, 45, 225, 135, 315):
                for zz in (350, 600, 180):
                    if removed > 0:
                        break
                    tries += 1
                    d = V(math.cos(math.radians(ang)), math.sin(math.radians(ang)), -0.05)
                    start = V(o.x, o.y, max(S['gz'][k] + zz, o.z - e.z + 60)) - d * 5000
                    hit = mesh.line_trace_component(start, start + d * 10000, False, False, False)
                    if hit:
                        removed = h.debug_fire_test_hit(hit[0], d, 88.0)
            mats = [mesh.get_material(i).get_name() for i in range(mesh.get_num_materials())]
            log('hit %s %s: holes %d -> %d, removed %.2f m2 after %d tries, slots %s' % (k, n, before, h.get_hole_count(), removed, tries, mats))


def camera(eye, look):
    c = S['camera']
    c.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_actor_location(eye, False, True)
    c.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, look), True)
    unreal.GameplayStatics.get_player_controller(ues().get_game_world(), 0).set_view_target_with_blend(c, 0.0)


def queue(prefix, names):
    if NO_PICS:
        return
    for n in names:
        lm, eye, look = VIEWS[n]
        o = V(AT[lm][0], AT[lm][1], S['gz'][lm])
        S['pics'].append((prefix + n, o + V(*eye), o + V(*look)))


def pictures(nxt):
    if S['t'] - S['mark'] < (1.5 if S.get('pending') else 2.5):
        return
    if S.get('pending'):
        name = S.pop('pending')
        S['mark'] = S['t']
        unreal.SystemLibrary.execute_console_command(ues().get_game_world(), 'ShowFlag.PostProcessMaterial 0')
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, ROOT + name + '.png', camera=S['camera'])
        return
    if S['pics']:
        name, eye, look = S['pics'].pop(0)
        camera(eye, look)
        S['pending'], S['mark'] = name, S['t']
        return
    go(nxt)


def building(world):
    try:
        return bool(unreal.NavigationSystemV1.is_navigation_being_built(world))
    except Exception:  # noqa: BLE001
        return False


def tick(delta):
    """Loading a Blueprint ticks Slate again: without the guard a step would start inside itself."""
    S['t'] += min(delta, 0.5)
    if S['busy'] or S['phase'] == 'done':
        return
    S['busy'] = True
    try:
        step()
    finally:
        S['busy'] = False


def step():
    p, el = S['phase'], S['t'] - S['mark']
    try:
        world = ues().get_game_world()
        if p == 'wait_load' and S['t'] > 15:
            place()
            unreal.SystemLibrary.execute_console_command(ues().get_editor_world(), 'RebuildNavigation')
            go('editor_nav')
        elif p == 'editor_nav' and el > 4 and (not building(ues().get_editor_world()) or el > 150):
            log('editor navmesh built in %.0f s' % el)
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            go('wait_pie')
        elif p == 'wait_pie':
            if world is not None and el > 12:
                unreal.GameplayStatics.set_game_paused(world, False)
                S['gz'] = {k: ground_z(world, AT[k][0] + 3000, AT[k][1] + 3300) for k in AT}
                find(world)
                go('nav')
            elif el > 200:
                log('ERROR PIE never started')
                finish()
        elif p == 'nav' and el > 3 and (not building(world) or el > 60):
            log('PIE nav idle after %.0f s, ground %s' % (el, S['gz']))
            nav_checks(world)
            gates(world)
            if PROBE:
                nav_maps(world)
                go('probe2')
                return
            for k in ('Ecole', 'Chaillot'):
                if k in S['tanks']:
                    log('attack %s -> %s' % (k, S['tanks'][k].attack_actor(S['lm'][k], True)))
            go('drive')
        elif p == 'probe2' and el > 25:
            log('SECOND LOOK 25 s later')
            gates(world)
            for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
                if a.get_class().get_name().startswith('Resource_Metal_') and abs(a.get_actor_location().y) < 2000 and -13000 < a.get_actor_location().x < 0:
                    a.destroy_actor()
            go('probe3')
        elif p == 'probe3' and el > 25:
            log('THIRD LOOK without the metal')
            gates(world)
            finish()
        elif p == 'drive' and int(S['t'] * 4) != S.get('beat'):
            S['beat'] = int(S['t'] * 4)
            for name in ROUTES:                 # a picture while a tank stands in the hall
                d = S['drive'].get(name)
                if d and d['i'] == 1 and not S.get('pic_' + name):
                    S['pic_' + name] = True
                    queue('drive_', [name.lower() + '_game', name.lower() + '_north'])
            if S['pics'] or S.get('pending'):
                pictures('drive')
            if drive(world) or el > 420:
                go('fired')
        elif p == 'fired':
            for k, a in S['lm'].items():
                log('real fire %s: health %.0f, holes %s' % (k, a.get_editor_property('Health'), {str(h.get_editor_property('WallMeshComponentName')): h.get_hole_count() for h in holes(a) if h.get_hole_count()}))
            for t in S['tanks'].values():
                if unreal.SystemLibrary.is_valid(t) and hasattr(t, 'stop_command'):
                    t.stop_command()
            test_hits()
            queue('final_', list(VIEWS))
            go('pics')
        elif p == 'pics':
            pictures('kill')
        elif p == 'kill':
            for k, a in S['lm'].items():
                unreal.GameplayStatics.apply_damage(a, 1.0e7, None, None, unreal.DamageType)
            go('after')
        elif p == 'after' and el > 8:
            for k, a in S['lm'].items():
                ok = unreal.SystemLibrary.is_valid(a)
                vis = sum(m.is_visible() for m in a.get_components_by_class(unreal.StaticMeshComponent)) if ok else 0
                log('after deadly damage %s: valid %s, visible meshes %d, health %.0f' % (k, ok, vis, a.get_editor_property('Health') if ok else -1))
            finish()
    except Exception as error:  # noqa: BLE001
        log('ERROR %s: %r' % (p, error))
        finish()
    if S['t'] > 900 and S['phase'] != 'done':
        log('ERROR timeout in ' + S['phase'])
        finish()


unreal.register_slate_post_tick_callback(tick)
log('loaded')
