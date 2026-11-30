"""Static route probe for the 2026-11-30 Berlin alarm rework (BerlinMissionScripting.md section 17). Runs in my editor's
command loop (berlin_editor_server.py) with Ger_Berlin open and the navmesh built:

    python ../berlin_cmd.py alarm_route_probe.py

For every route the Reichstag waves, the air patrols, the early patrols, the alarm response and the runners use, it
asks each nav agent (with its RTS nav filter) for a full path, leg by leg the way FEnemyAttackRoute builds them
(<= 250 m legs, regroup point 70 m short of the HQ). Prints one line per leg that is not a full path for an agent that
must use it, and writes Saved/BerlinAlarm/route_probe.json.
"""
import json
import math

import unreal

W = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
FILTERS = '/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_'
AGENTS = [('Character', 'Characters'), ('LightTank', 'LightTanks'), ('MediumTank', 'MediumTanks'),
          ('HeavyTank', 'HeavyTanks')]
HQ = (13542.0, 44444.0)
RALLY = (2600.0, -15994.0)
LEG = 25000.0
STAGING = 7000.0
OUT = 'D:/UE5Projects/RTS_Survival/Saved/BerlinAlarm/route_probe.json'


def actors():
    return unreal.GameplayStatics.get_all_actors_of_class(W, unreal.Actor)


def ground(x, y):
    hits = unreal.SystemLibrary.line_trace_multi(W, unreal.Vector(x, y, 8000), unreal.Vector(x, y, -8000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    for hit in hits or []:
        t = hit.to_tuple()
        if t[9] and 'Landscape' in t[9].get_class().get_name():
            return t[4].z
    return 0.0


NAVS = {a.get_actor_label().replace('RecastNavMesh-', ''): a for a in actors() if isinstance(a, unreal.RecastNavMesh)}
FILTER_CLASSES = {agent: unreal.EditorAssetLibrary.load_blueprint_class(FILTERS + name) for agent, name in AGENTS}


def project(agent, x, y, extent=1500.0):
    point = unreal.NavigationSystemV1.project_point_to_navigation(
        W, unreal.Vector(x, y, ground(x, y) + 30.0), NAVS[agent], FILTER_CLASSES[agent],
        unreal.Vector(extent, extent, 1000.0))
    return point


def query(agent, a, b):
    """Full path between the agent's navmesh projections of a and b (as the C++ projects every leg point)."""
    start = project(agent, *a)
    end = project(agent, *b)
    if start is None or end is None:
        return 'noproj(%s)' % ('start' if start is None else 'end'), 0
    path = unreal.NavigationSystemV1.find_path_to_location_synchronously(W, start, end, NAVS[agent],
                                                                       FILTER_CLASSES[agent])
    if path is None or not path.is_valid() or len(path.path_points) < 2:
        return 'X', 0
    last = path.path_points[-1]
    miss = math.hypot(last.x - end.x, last.y - end.y) / 100.0
    if path.is_partial() or miss > 3.0:
        return 'partial(%.0fm short, stops %.0f,%.0f)' % (miss, last.x, last.y), path.get_path_length() / 100.0
    return 'ok', path.get_path_length() / 100.0


def legged(a, b):
    """The FEnemyAttackRoute legs (without its sideways nudges)."""
    dist = math.hypot(b[0] - a[0], b[1] - a[1])
    count = max(1, math.ceil(dist / LEG))
    points = [(a[0] + (b[0] - a[0]) * k / count, a[1] + (b[1] - a[1]) * k / count) for k in range(1, count)]
    if dist > STAGING * 1.5:
        while points and math.hypot(points[-1][0] - b[0], points[-1][1] - b[1]) < STAGING:
            points.pop()
        n = math.hypot(b[0] - a[0], b[1] - a[1])
        points.append((b[0] - (b[0] - a[0]) / n * STAGING, b[1] - (b[1] - a[1]) / n * STAGING))
    return [a] + points + [b]


def world_points(actor, prop):
    tf = actor.get_actor_transform()
    return [(p.x, p.y) for p in (tf.transform_location(v) for v in actor.get_editor_property(prop))]


RESULTS = []
PROBLEMS = []


def probe(route, points, agents):
    for index in range(len(points) - 1):
        a, b = points[index], points[index + 1]
        row = {}
        for agent in agents:
            status, length = query(agent, a, b)
            row[agent] = (status, round(length))
            straight = math.hypot(b[0] - a[0], b[1] - a[1]) / 100.0
            if status != 'ok':
                PROBLEMS.append('%s leg %d (%.0f,%.0f)->(%.0f,%.0f) %s: %s' % (route, index, a[0], a[1], b[0], b[1],
                                                                              agent, status))
            elif length > straight * 2.2 + 40:
                PROBLEMS.append('%s leg %d (%.0f,%.0f)->(%.0f,%.0f) %s: detour %.0f m for %.0f m straight' % (
                    route, index, a[0], a[1], b[0], b[1], agent, length, straight))
        RESULTS.append({'route': route, 'leg': index, 'from': a, 'to': b, 'row': row})


ALL = [agent for agent, _ in AGENTS]
by_label = {a.get_actor_label(): a for a in actors()}

# 1. Reichstag attack waves: spawn points -> exit waypoint -> legs to the HQ (every wave carries heavy tanks on Brutal).
waves = by_label['RT_AttackWaves']
exit_point = world_points(waves, 'waypoints')[0]
for k, spawn in enumerate(world_points(waves, 'spawn_points')):
    probe('waves spawn%d->exit' % k, [spawn, exit_point], ALL)
probe('waves exit->HQ', legged(exit_point, HQ), ALL)

# 2. Air patrols: pads -> each patrol point, the loop, and the attack on the HQ after the alarm.
air = by_label['AirPatrol_South']
pads = world_points(air, 'landing_points')
patrol = world_points(air, 'patrol_points')
for k, pad in enumerate(pads):
    probe('air pad%d->patrol0' % k, [pad, patrol[0]], ALL)
for i in range(len(patrol)):
    for j in range(len(patrol)):
        if i != j:
            probe('air patrol%d->%d' % (i, j), [patrol[i], patrol[j]], ALL)
centre = (sum(p[0] for p in patrol) / len(patrol), sum(p[1] for p in patrol) / len(patrol))
probe('air patrol->HQ', legged(centre, HQ), ALL)
probe('air pads->HQ', legged(pads[0], HQ), ALL)

# 3. Early patrols near the start: their loops and the attack on the HQ.
for label in ('BerlinPatrol_Central', 'BerlinPatrol_North', 'BerlinPatrol_South'):
    spawner = by_label[label]
    points = world_points(spawner, 'waypoints')
    spawn = world_points(spawner, 'spawn_points')[0]
    probe(label + ' spawn->p0', [spawn, points[0]], ALL)
    for i in range(len(points)):
        probe(label + ' loop%d' % i, [points[i], points[(i + 1) % len(points)]], ALL)
    probe(label + ' ->HQ', legged(points[0], HQ), ALL)

# 4. Reichstag route patrols: loops and the attack on the HQ from each point.
for label, actor in by_label.items():
    if label.startswith('RT_PatrolRoute_'):
        points = world_points(actor, 'patrol_points')
        for i in range(len(points)):
            probe(label + ' loop%d' % i, [points[i], points[(i + 1) % len(points)]], ALL)
        probe(label + ' ->HQ', legged(points[0], HQ), ALL)

# 5. Runners (infantry, one plain move): from where fights happen to the Reichstag alarm.
for name, start in (('HQ', HQ), ('airpad', pads[0]), ('central patrol', (11000.0, 30000.0)),
                    ('south patrol', (-3116.0, 33915.0)), ('rail ramp', (-2800.0, 14200.0)),
                    ('forge', (-581.0, 2447.0)), ('air patrol', centre)):
    probe('runner ' + name, [start, RALLY], ['Character'])
    probe('runner legged ' + name, legged(start, RALLY), ['Character'])

# 6. Response force: the train ramp to the HQ.
probe('response train->HQ', legged((-2800.0, 14200.0), HQ), ALL)
probe('response train->HQ (one move)', [(-2800.0, 14200.0), HQ], ALL)

json.dump({'results': RESULTS, 'problems': PROBLEMS}, open(OUT, 'w'), indent=1)
print('LEGS %d PROBLEMS %d' % (len(RESULTS), len(PROBLEMS)))
for line in PROBLEMS:
    print('  ' + line)
