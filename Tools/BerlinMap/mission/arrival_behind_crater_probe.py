"""Nav probe for the 2026-12-02 arrival change: every starting unit (except the HQ) drives in from behind the start
Radixite crater (east map band, Y > 49100) to a line ~12 m in front of the HQ's front wall (west of the HQ).
Runs in the throwaway editor's command loop with Ger_Berlin open and the navmesh built:

    python ../berlin_cmd.py arrival_behind_crater_probe.py

Prints, per candidate spawn, whether every agent projects there with open ground around it, and per entry the path
status from the spawn to each of its slots (the GetSlotLocation layout of UMissionArrivalForceSubsystem).
"""
import math

import unreal

exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/mission/alarm_route_probe.py').read().split(
    'RESULTS = []')[0])

HQ_XY = (13542.0, 44444.0)
# Nearest row 12 m past the HQ collision's front face (SM_GerHQ_Collision max X 850 at yaw -90 = 8.5 m west).
BACK_ROW_Y = HQ_XY[1] - 850.0 - 1200.0
SLOT_SPACING = 900.0
SLOTS_PER_ROW = 3
ENTRY_UNIT_COUNTS = [4, 4, 5]
GATHER_X = [13542.0, 16242.0, 10842.0]
SPAWN_CANDIDATES = [
    (17300.0, 49600.0), (16400.0, 49500.0), (18200.0, 49500.0),
    (17300.0, 49300.0), (16000.0, 49400.0), (18600.0, 49400.0), (15200.0, 49500.0), (19400.0, 49500.0),
]
VEHICLE_AGENTS = ['LightTank', 'MediumTank', 'HeavyTank']
ALL_AGENTS = ['Character'] + VEHICLE_AGENTS


def projects_well(x, y):
    bad = []
    for agent in ALL_AGENTS:
        point = project(agent, x, y, extent=150.0)
        if point is None or math.hypot(point.x - x, point.y - y) > 150.0:
            bad.append(agent)
    return bad


def slots_for(entry_index, spawn):
    rows = math.ceil(ENTRY_UNIT_COUNTS[entry_index] / SLOTS_PER_ROW)
    gather_y = BACK_ROW_Y - (rows - 1) * SLOT_SPACING
    gather = (GATHER_X[entry_index], gather_y)
    # bUseLineYaw on, LineYaw -90: the line faces west (-Y) like the HQ, whatever the drive direction.
    forward = (0.0, -1.0)
    right = (-forward[1], forward[0])
    result = []
    for index in range(ENTRY_UNIT_COUNTS[entry_index]):
        row = index // SLOTS_PER_ROW
        column = index % SLOTS_PER_ROW
        side = (column - (SLOTS_PER_ROW - 1) / 2.0) * SLOT_SPACING
        result.append((gather[0] + right[0] * side - forward[0] * row * SLOT_SPACING,
                       gather[1] + right[1] * side - forward[1] * row * SLOT_SPACING))
    return gather, result


print('back row y %.0f' % BACK_ROW_Y)
for spawn in SPAWN_CANDIDATES:
    print('spawn %s bad agents %s' % (spawn, projects_well(*spawn)))

for entry_index, spawn in enumerate([(17300.0, 49600.0), (18200.0, 49500.0), (16400.0, 49500.0)]):
    gather, slots = slots_for(entry_index, spawn)
    print('entry %d spawn %s gather (%.0f, %.0f)' % (entry_index, spawn, gather[0], gather[1]))
    for slot in slots:
        statuses = []
        for agent in ALL_AGENTS:
            status, length = query(agent, spawn, slot)
            statuses.append('%s:%s %.0fm' % (agent, status, length))
        print('   slot (%.0f, %.0f) open-bad %s | %s' % (slot[0], slot[1], projects_well(*slot), ' | '.join(statuses)))
