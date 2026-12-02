"""Nav probe v2 for the 2026-12-02 arrival change (after arrival_behind_crater_probe.py): the three columns spawn
2100 apart behind the start crater so the +-SpawnSideOffset spawn spots of neighbouring columns never overlap.
Checks each spawn spot (centre and +-350 along the column's right) on every agent, and the path from each side spot to
every slot of its entry (the larger of the two faction lists per entry: 4/4/5 units).

    python ../berlin_cmd.py mission/arrival_spread_spawn_probe.py
"""
import math

import unreal

exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/mission/alarm_route_probe.py').read().split(
    'RESULTS = []')[0])

HQ_XY = (13542.0, 44444.0)
BACK_ROW_Y = HQ_XY[1] - 850.0 - 1200.0
SLOT_SPACING = 900.0
SLOTS_PER_ROW = 3
SIDE_OFFSET = 350.0
# entry: (spawn, gather x, unit count)
ENTRIES = [((17300.0, 49600.0), 13542.0, 4), ((19400.0, 49500.0), 16242.0, 4), ((15200.0, 49500.0), 10842.0, 5)]
ALL_AGENTS = ['Character', 'LightTank', 'MediumTank', 'HeavyTank']


def bad_agents(x, y):
    bad = []
    for agent in ALL_AGENTS:
        point = project(agent, x, y, extent=150.0)
        if point is None or math.hypot(point.x - x, point.y - y) > 150.0:
            bad.append(agent)
    return bad


for index, (spawn, gather_x, count) in enumerate(ENTRIES):
    rows = math.ceil(count / SLOTS_PER_ROW)
    gather = (gather_x, BACK_ROW_Y - (rows - 1) * SLOT_SPACING)
    drive = (gather[0] - spawn[0], gather[1] - spawn[1])
    length = math.hypot(*drive)
    drive = (drive[0] / length, drive[1] / length)
    right = (-drive[1], drive[0])
    sides = [(spawn[0] + right[0] * s, spawn[1] + right[1] * s) for s in (-SIDE_OFFSET, 0.0, SIDE_OFFSET)]
    print('entry %d spawn %s gather (%.0f, %.0f)' % (index, spawn, gather[0], gather[1]))
    for side in sides:
        print('   spawn spot (%.0f, %.0f) bad %s' % (side[0], side[1], bad_agents(*side)))
    forward, line_right = (0.0, -1.0), (1.0, 0.0)
    for slot_index in range(count):
        row, column = slot_index // SLOTS_PER_ROW, slot_index % SLOTS_PER_ROW
        side_shift = (column - (SLOTS_PER_ROW - 1) / 2.0) * SLOT_SPACING
        slot = (gather[0] + line_right[0] * side_shift - forward[0] * row * SLOT_SPACING,
                gather[1] + line_right[1] * side_shift - forward[1] * row * SLOT_SPACING)
        worst = []
        for start in (sides[0], sides[2]):
            for agent in ALL_AGENTS:
                status, path_length = query(agent, start, slot)
                if status != 'ok':
                    worst.append('%s from (%.0f,%.0f): %s' % (agent, start[0], start[1], status))
        print('   slot (%.0f, %.0f) bad %s %s' % (slot[0], slot[1], bad_agents(*slot), worst or 'all paths ok'))
