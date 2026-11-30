"""Per-wave arrival report from a pie_alarm_paths_check history dump: for each Reichstag attack wave (units first seen at
the RT_AttackWaves spawn ground east of the ruin) how many units came within 90 m of the HQ and when, and where the
others ended. Usage: python wave_arrival_report.py <history.json>"""
import json
import math
import sys

HQ = (13542.0, 44444.0)
SPAWN_BOX = (3500.0, 8000.0, -10000.0, -5500.0)   # x0, x1, y0, y1 round the wave spawn points
ARRIVED_CM = 9000.0


def main():
    history = json.load(open(sys.argv[1]))['history']
    waves = []
    for name, hist in history.items():
        if not hist:
            continue
        t0, x0, y0 = hist[0][0], hist[0][1], hist[0][2]
        if not (SPAWN_BOX[0] <= x0 <= SPAWN_BOX[1] and SPAWN_BOX[2] <= y0 <= SPAWN_BOX[3]):
            continue
        arrived = next((h[0] for h in hist if math.hypot(h[1] - HQ[0], h[2] - HQ[1]) < ARRIVED_CM), None)
        last = hist[-1]
        entry = (t0, name, arrived, last[0], round(last[1]), round(last[2]),
                 round(math.hypot(last[1] - HQ[0], last[2] - HQ[1]) / 100))
        for wave in waves:
            if abs(wave[0][0] - t0) < 15:
                wave.append(entry)
                break
        else:
            waves.append([entry])
    for index, wave in enumerate(sorted(waves, key=lambda w: w[0][0])):
        arrived = [e for e in wave if e[2] is not None]
        print('wave %d spawned at %.0f s: %d units, %d reached the HQ (first %s, last %s)' % (
            index + 1, wave[0][0], len(wave), len(arrived),
            '%.0f s' % min(e[2] for e in arrived) if arrived else '-',
            '%.0f s' % max(e[2] for e in arrived) if arrived else '-'))
        for e in wave:
            if e[2] is None:
                print('    not there: %-30s last seen %.0f s at (%d, %d), %d m from the HQ' % (e[1], e[3], e[4], e[5],
                                                                                         e[6]))


if __name__ == '__main__':
    main()
