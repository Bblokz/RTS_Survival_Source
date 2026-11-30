"""Picks the Reichstag wave exit waypoint (2026-11-30, section 17.5): open ground with room for a 3-wide formation
(every navmesh within 3 m at the centre and on a 15 m ring), full paths from the factory exit for every agent, and a
full first leg on towards the HQ. Prints the best candidates by total path length.
Runs in my editor's command loop: python ../berlin_cmd.py find_wave_exit.py
"""
import math

import unreal

exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/mission/alarm_route_probe.py').read().split(
    'RESULTS = []')[0])

FACTORY_EXIT = (6412.0, -15995.0)
FORECOURT = (2400.0, -14000.0)
# Footprints the exit must stay out of (bounds + 10 m): the Reichstag ruin (its inner courtyards jam tanks) and the
# Brandenburg Gate ruin (waves squeezed between its columns).
KEEP_OUT = [(3300.0 - 1000, 12900.0 + 1000, -21500.0 - 1000, -9500.0 + 1000),
            (-3300.0 - 1000, 3300.0 + 1000, -9700.0 - 1000, -6900.0 + 1000)]
AGENT_NAMES = ['Character', 'LightTank', 'MediumTank', 'HeavyTank']
RING = 1500.0


def roomy(x, y):
    for dx, dy in [(0, 0)] + [(RING * math.cos(a), RING * math.sin(a)) for a in
                              (k * math.pi / 4 for k in range(8))]:
        for agent in AGENT_NAMES:
            p = project(agent, x + dx, y + dy, extent=300.0)
            if p is None or math.hypot(p.x - x - dx, p.y - y - dy) > 300.0:
                return False
    return True


def total(point):
    length = 0.0
    for a, b in ((FORECOURT, point),):
        for agent in AGENT_NAMES:
            status, d = query(agent, a, b)
            if status != 'ok':
                return None
            length = max(length, d)
    # first leg towards the HQ (25 m less than the 250 m leg limit)
    n = math.hypot(HQ[0] - point[0], HQ[1] - point[1])
    nxt = (point[0] + (HQ[0] - point[0]) / n * 22000, point[1] + (HQ[1] - point[1]) / n * 22000)
    best_next = None
    for k in range(9):
        ang = (k - 4) * 0.12
        c, s = math.cos(ang), math.sin(ang)
        vx, vy = nxt[0] - point[0], nxt[1] - point[1]
        cand = (point[0] + vx * c - vy * s, point[1] + vx * s + vy * c)
        if all(query(agent, point, cand)[0] == 'ok' for agent in AGENT_NAMES):
            best_next = cand
            break
    if best_next is None:
        return None
    return length


found = []
for x in range(-6000, 16001, 600):
    for y in range(-16000, 2001, 600):
        if any(x0 <= x <= x1 and y0 <= y <= y1 for x0, x1, y0, y1 in KEEP_OUT):
            continue
        if math.hypot(x - FORECOURT[0], y - FORECOURT[1]) < 3000:
            continue
        if not roomy(x, y):
            continue
        t = total((x, y))
        if t is not None:
            found.append((t, x, y))
# score: path from the forecourt plus the straight distance still left to the HQ (progress towards the base)
scored = sorted((t + math.hypot(HQ[0] - x, HQ[1] - y) / 100.0, t, x, y) for t, x, y in found)
print('roomy connected exits: %d' % len(scored))
for score, t, x, y in scored[:15]:
    print('  (%d, %d) path from the forecourt %.0f m, score %.0f' % (x, y, t, score))
