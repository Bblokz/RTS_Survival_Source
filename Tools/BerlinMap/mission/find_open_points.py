"""Finds open, connected ground near hand-picked route points (2026-11-30 Berlin path fixes, section 17). A point is
good when every nav agent projects onto it within 1 m (not on a ruin's floor or a rubble island), no collision is
within CLEAR cm, and every agent has a full path from the route's previous point and on to its next point.
Runs in my editor's command loop: python ../berlin_cmd.py find_open_points.py
"""
import math

import unreal

exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/mission/alarm_route_probe.py').read().split(
    'RESULTS = []')[0])

CLEAR = 500.0
AGENT_NAMES = ['Character', 'LightTank', 'MediumTank', 'HeavyTank']


def is_open(x, y):
    for agent in AGENT_NAMES:
        point = project(agent, x, y, extent=100.0)
        if point is None or math.hypot(point.x - x, point.y - y) > 100.0:
            return False
    for dx, dy in ((0, 0), (CLEAR, 0), (-CLEAR, 0), (0, CLEAR), (0, -CLEAR), (CLEAR * .7, CLEAR * .7),
                   (-CLEAR * .7, CLEAR * .7), (CLEAR * .7, -CLEAR * .7), (-CLEAR * .7, -CLEAR * .7)):
        hits = unreal.SystemLibrary.line_trace_multi(W, unreal.Vector(x + dx, y + dy, 6000),
                                                     unreal.Vector(x + dx, y + dy, -6000),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                     unreal.DrawDebugTrace.NONE, True)
        first = hits[0].to_tuple()[9] if hits else None
        if first is None or 'Landscape' not in first.get_class().get_name():
            return False
    return True


def connected(point, previous, following, agents):
    for agent in agents:
        for a, b in ((previous, point), (point, following)):
            if a is None or b is None:
                continue
            status, _ = query(agent, a, b)
            if status != 'ok':
                return False
    return True


def find(name, desired, previous, following, agents=AGENT_NAMES, max_radius=4000.0):
    for radius in [0.0] + [r for r in range(400, int(max_radius) + 1, 400)]:
        steps = 1 if radius == 0 else max(8, int(2 * math.pi * radius / 600))
        for k in range(steps):
            angle = 2 * math.pi * k / steps
            x, y = desired[0] + radius * math.cos(angle), desired[1] + radius * math.sin(angle)
            if is_open(x, y) and connected((x, y), previous, following, agents):
                print('%s: (%.0f, %.0f) -> (%.0f, %.0f), %.0f m off' % (name, desired[0], desired[1], x, y,
                                                                       radius / 100))
                return x, y
    print('%s: NOTHING within %.0f m of %s' % (name, max_radius / 100, desired))
    return None


GATE_OUT = (-1307.0, 18500.0)       # outside the rail yard's north gate C
find('response midpoint', (5400.0, 29300.0), GATE_OUT, (13542.0 - 5000, 44444.0 - 5000))
find('air patrol 0', (-15004.0, 24028.0), (-17000.0, 14400.0), (-11470.0, 14509.0))
find('air patrol 1', (-11470.0, 14509.0), (-15500.0, 6500.0), (-21500.0, 9500.0))
find('wave spawn 1', (3800.0, -15100.0), None, (2800.0, -9500.0))
find('wave spawn 2', (3800.0, -16900.0), None, (2800.0, -9500.0))
find('wave exit', (2800.0, -9500.0), (2900.0, -15995.0), (4000.0, 1000.0))
