"""The swapped climbable ruins in the running game: is the way up in the saved navmesh, do squads get up, and does the collapse take them along?

    sh Source/Tools/BerlinMap/ruinkit/run_climbable_map_play.sh </Game map> <name>        (through ParisMap/run_locked.py ue <owner>)

An editor would not do: it builds the navigation again on load and hides a map saved without it.
1. the way from yard and street to every upstairs cover point; no way up for tanks; the points are known to the cover finder.
2. a German squad, spawned in every yard, climbs to the top of its ruin.
3. every ruin is brought down: all floors fall, nobody lives upstairs, no way up is left.
CLIMB_PICTURES=1 (graphics card: run_locked.py gpu ...) also takes pictures of the ruins in PICTURES, the men upstairs, and of one collapse.
Result: Saved/Berlin/climb/swap/play_<name>.json, log lines CLIMB_PLAY."""
import json
import math
import os
import traceback

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/'
SQUAD = '/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C'
TABLE = json.load(open('D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinRuinKit/Model/Climbable/climbable.json'))
OUT = ROOT + 'Saved/Berlin/climb/swap/play_%s.json' % os.environ['CLIMB_NAME']
FILTERS = {a: '/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_%s.RTS_NavFilter_%s_C' % (n, n)
           for a, n in (('Character', 'Characters'), ('LightTank', 'LightTanks'), ('MediumTank', 'MediumTanks'), ('HeavyTank', 'HeavyTanks'))}
# Also right behind the ruin and on its ground floor, where men end who step past the foot of the stairs.
STARTS = (('yard', (-1300, 0, 0), 500), ('street', (900, 0, 0), 500)) + tuple(
    ('%s %d' % (name, y), (x, y, 0), 60) for name, x in (('behind', -620), ('inside', -230)) for y in (-200, 0, 200))
CLIMB_SECONDS, FALL_SECONDS, UPSTAIRS = float(os.environ.get('CLIMB_SECONDS', 75.0)), 40.0, 250.0
S = {'phase': 'load', 'mark': 0.0, 'began': None, 'ruins': {}, 'squads': {}, 'checks': []}


def check(key, what, good, detail=''):
    S['checks'].append([key, what, bool(good), str(detail)])
    if not good:
        unreal.log_warning('CLIMB_PLAY FAIL %s %s %s' % (key, what, str(detail)[:300]))


def alive(actor):
    try:
        return actor is not None and unreal.SystemLibrary.is_valid(actor)
    except Exception:  # noqa: BLE001
        return False


def of_class(kind):
    return unreal.GameplayStatics.get_all_actors_of_class(S['world'], kind)


def find_world():
    for world in unreal.ObjectIterator(unreal.World):
        if world.get_name() == os.environ['CLIMB_WORLD'] and unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PlayerStart):
            return world
    return None


def at(key, local, lift=0.0):
    return S['ruins'][key]['place'].transform_location(unreal.Vector(local[0], local[1], local[2] + lift))


def covers(key):
    return [c['at'] for zone in S['ruins'][key]['row']['zones'] for c in zone['cover']]


def ground(key, local, agent, reach=500):
    return unreal.NavigationSystemV1.project_point_to_navigation(S['world'], at(key, local), S['nav'][agent], unreal.load_class(None, FILTERS[agent]),
                                                                 unreal.Vector(reach, reach, 300 if reach > 100 else 90))


def way_up(key, start, point, agent='Character'):
    goal = at(key, point, 10)
    path = unreal.NavigationSystemV1.find_path_to_location_synchronously(S['world'], start, goal, S['nav'][agent], unreal.load_class(None, FILTERS[agent]))
    points = list(path.path_points) if path else []
    return bool(points) and not path.is_partial() and (points[-1] - goal).length() < 100.0


def men(key):
    return [u for u in S['squads'].get(key, []) if alive(u) and (u.get_component_by_class(unreal.HealthComponent).get_editor_property('CurrentHealth') > 0)]


def heights(key):
    return [round(u.get_actor_location().z - S['ruins'][key]['place'].translation.z - 98) for u in men(key)]


def begin():
    pieces = {'BP_BerlinRuin_%s_C' % row['piece']: row for row in TABLE.values()}
    for actor in of_class(unreal.Actor):
        row = pieces.get(actor.get_class().get_name())
        if row:
            place = actor.get_actor_transform()
            key = '%s@%d,%d' % (row['piece'].split('_')[0], place.translation.x, place.translation.y)
            S['ruins'][key] = {'actor': actor, 'row': row, 'place': place}
    S['nav'] = {}
    for nav in of_class(unreal.RecastNavMesh):
        for agent in FILTERS:
            if agent in nav.get_name():
                S['nav'][agent] = nav
    check('map', '14 climbable ruins', len(S['ruins']) == 14, sorted(S['ruins']))
    check('map', 'four navmeshes', len(S['nav']) == 4, sorted(S['nav']))
    S['known'] = {u.get_name() for u in of_class(unreal.SquadUnit)}
    for key, ruin in S['ruins'].items():
        yard = ground(key, (-1300, 0, 0), 'Character')
        check(key, 'open ground in the yard', yard is not None)
        ruin['squad'] = unreal.MissionMapTestLibrary.map_test_spawn_actor(S['world'], unreal.load_class(None, SQUAD), yard + unreal.Vector(0, 0, 100),
                                                                         ruin['place'].rotation.rotator())
        ruin['squad'].get_component_by_class(unreal.RTSComponent).set_editor_property('owning_player', 1)


def gather():
    near = lambda u: min(S['ruins'], key=lambda k: (S['ruins'][k]['place'].translation - u.get_actor_location()).length())  # noqa: E731
    for unit in of_class(unreal.SquadUnit):
        key = near(unit)
        if unit.get_name() not in S['known'] and (S['ruins'][key]['place'].translation - unit.get_actor_location()).length() < 2600:
            S['squads'].setdefault(key, []).append(unit)
            health = unit.get_component_by_class(unreal.HealthComponent)
            health.set_max_health(50000.0)       # Berlin's own Soviets may see them
            health.set_current_health(50000.0)


def before():
    finder = [s for s in unreal.ObjectIterator(unreal.RTSCoverFinderWorldSubsystem) if s.get_world() == S['world']][0]
    for key, ruin in S['ruins'].items():
        points = covers(key)
        for name, local, reach in STARTS:
            start = ground(key, local, 'Character', reach)
            if start is None and reach < 100:
                continue        # rubble or a wall: nobody stands there
            lost = [p for p in points if start is None or not way_up(key, start, p)]
            check(key, 'way up from the ' + name, not lost, '%d/%d %s' % (len(points) - len(lost), len(points), lost[:3]))
        for agent in ('LightTank', 'MediumTank', 'HeavyTank'):
            high = [p for p in points if unreal.NavigationSystemV1.project_point_to_navigation(
                S['world'], at(key, p, 10), S['nav'][agent], None, unreal.Vector(60, 60, 60))]
            check(key, 'no %s upstairs' % agent, not high, high[:3])
        there = [p.get_editor_property('location') for p in finder.find_cover_points_in_radius(at(key, (-250, 0, 360)), 1600.0)]
        missing = [p for p in points if not any((l - at(key, p)).length() < 60 for l in there)]
        check(key, 'cover points known', not missing, '%d/%d' % (len(points) - len(missing), len(points)))
        if alive(ruin['squad']):
            # Without a controller he was shot in the yard, before the order.
            ruin['men'] = len([u for u in men(key) if u.get_controller()])
            top = [c['at'] for c in ruin['row']['zones'][-1]['cover']]
            middle = [sum(p[i] for p in top) / len(top) for i in range(3)]
            goal = min(top, key=lambda p: math.hypot(p[0] - middle[0], p[1] - middle[1]))
            ruin['goal'] = goal
            check(key, 'squad takes the order', unreal.MissionMapTestLibrary.map_test_order_planned_squad_move(ruin['squad'], at(key, goal, 5)), goal)


def walk_of(ruin, unit):
    """What path following thinks: its state, and the path point it heads for in the ruin's frame."""
    brain = unit.get_controller()
    if not brain:
        return ['no controller']
    aim = ruin['place'].inverse_transform_location(brain.get_immediate_move_destination())
    return [str(brain.get_move_status())[22:32], [round(v) for v in (aim.x, aim.y, aim.z)]]


def follow(now):
    """Every 2 s where every man is, in the ruin's own frame: tells slow from stuck."""
    if now < S.get('next_look', 0.0):
        return
    S['next_look'] = now + 2.0
    for key, ruin in S['ruins'].items():
        for unit in men(key):
            loc = ruin['place'].inverse_transform_location(unit.get_actor_location())
            S.setdefault('trail', {}).setdefault(key, {}).setdefault(unit.get_name(), []).append(
                [round(now - S['mark']), round(loc.x), round(loc.y), round(loc.z - 98), round(unit.get_velocity().length()),
                 str(unit.character_movement.movement_mode)[14:22]] + walk_of(ruin, unit))


def climbed():
    for key, ruin in S['ruins'].items():
        top, now = ruin['row']['zones'][-1]['stand'][0][2], heights(key)
        ruin['up'] = len([h for h in now if h > UPSTAIRS])
        where = [tuple(round(v) for v in ruin['place'].inverse_transform_location(u.get_actor_location()).to_tuple()) for u in men(key)]
        check(key, 'all men on the top floor', ruin.get('men', 0) > 0 and len(now) == ruin.get('men') and all(h > top - 60 for h in now), '%s of %d at %s' % (now, ruin.get('men', 0), where))


def explain():
    """For everyone who did not get up: the way from where he is, as the game finds it."""
    for key, ruin in S['ruins'].items():
        goal = at(key, ruin['goal'], 10)
        for unit in men(key):
            feet = unit.get_actor_location() - unreal.Vector(0, 0, 98)
            if feet.z - ruin['place'].translation.z > UPSTAIRS:
                continue
            path = unreal.NavigationSystemV1.find_path_to_location_synchronously(S['world'], feet, goal, S['nav']['Character'],
                                                                                 unreal.load_class(None, FILTERS['Character']))
            points = [tuple(round(v) for v in ruin['place'].inverse_transform_location(q).to_tuple()) for q in path.path_points] if path else []
            unreal.log_warning('CLIMB_PLAY WAY %s %s partial %s %s | %s' % (key, unit.get_name(), path.is_partial() if path else None, points,
                               unreal.RTSStagedPathTestLibrary.describe_staged_path(S['world'], S['nav']['Character'], feet, goal)))


def bring_down():
    for ruin in S['ruins'].values():
        unreal.GameplayStatics.apply_damage(ruin['actor'], 1.0e7, None, None, unreal.DamageType)


def after():
    for key, ruin in S['ruins'].items():
        zones = len(ruin['row']['zones'])
        part = ruin['actor'].get_component_by_class(unreal.ClimbableRuinComponent) if alive(ruin['actor']) else None
        fallen = [part.get_has_zone_fallen(i) for i in range(zones)] if part else [True]
        check(key, 'all floors fell', all(fallen), fallen)
        if 'men' in ruin:
            left = heights(key)
            check(key, 'the squad fell to its death', ruin.get('up', 0) > 0 and len(left) <= ruin['men'] - ruin['up'], '%s left of %d, %d were up' % (left, ruin['men'], ruin.get('up', 0)))
        start = ground(key, (-1300, 0, 0), 'Character')
        ways = [p for p in covers(key) if start is not None and way_up(key, start, p)]
        check(key, 'no way up any more', not ways, ways[:3])


def finish():
    unreal.unregister_slate_post_tick_callback(HANDLE)
    failed = [c for c in S['checks'] if not c[2]]
    json.dump({'checks': S['checks'], 'trail': S.get('trail')}, open(OUT, 'w'))
    unreal.log_warning('CLIMB_PLAY %s done: %d pass, %d fail, %d ruins, %d squads' % (
        os.environ['CLIMB_NAME'], len(S['checks']) - len(failed), len(failed), len(S['ruins']), len(S['squads'])))
    unreal.SystemLibrary.execute_console_command(S['world'], 'quit')


def tick(_delta):
    try:
        world = S.get('world') or find_world()
        if world is None:
            return
        S['world'] = world
        if unreal.GameplayStatics.is_game_paused(world):
            unreal.GameplayStatics.set_game_paused(world, False)
        now = unreal.GameplayStatics.get_time_seconds(world)
        waited = now - S['mark']
        if S['phase'] == 'load' and now > 12.0:
            begin()
            S.update(phase='squads', mark=now)
        elif S['phase'] == 'squads' and waited > 8.0:
            gather()
            before()
            S.update(phase='climb', mark=now)
        elif S['phase'] == 'climb' and waited <= CLIMB_SECONDS:
            follow(now)
        elif S['phase'] == 'climb':
            climbed()
            explain()
            bring_down()
            S.update(phase='fall', mark=now)
        elif S['phase'] == 'fall' and waited > FALL_SECONDS:
            after()
            finish()
    except Exception:  # noqa: BLE001
        check('script', 'no error', False, traceback.format_exc()[-1500:])
        unreal.log_warning('CLIMB_PLAY ' + traceback.format_exc())
        finish()


HANDLE = unreal.register_slate_post_tick_callback(tick)
