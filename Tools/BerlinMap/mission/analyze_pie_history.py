"""Reads a pie_alarm_paths_check history dump and lists Soviet units that stood still for a long time far from the
player HQ (the stuck spots to fix on the map). Usage: python analyze_pie_history.py <history.json> [min_seconds]"""
import json
import math
import sys
from collections import defaultdict

HQ = (13542.0, 44444.0)
RALLY = (2600.0, -15994.0)


def main():
    data = json.load(open(sys.argv[1]))
    min_still = float(sys.argv[2]) if len(sys.argv) > 2 else 60.0
    spots = []
    for name, hist in data['history'].items():
        # longest window in which the unit stayed within 3 m of one spot
        best = None
        start = 0
        for end in range(len(hist)):
            while math.hypot(hist[end][1] - hist[start][1], hist[end][2] - hist[start][2]) > 300:
                start += 1
            span = hist[end][0] - hist[start][0]
            if best is None or span > best[0]:
                best = (span, hist[start][0], hist[end][0], hist[end][1], hist[end][2], hist[end][3])
        if best is None or best[0] < min_still:
            continue
        span, t0, t1, x, y, cmd = best
        hq_m = math.hypot(x - HQ[0], y - HQ[1]) / 100
        moved_total = sum(math.hypot(hist[k][1] - hist[k - 1][1], hist[k][2] - hist[k - 1][2])
                          for k in range(1, len(hist))) / 100
        spots.append((span, name, x, y, t0, t1, cmd, hq_m, moved_total, hist[0][0], hist[-1][0]))
    spots.sort(key=lambda s: -s[0])
    clusters = defaultdict(list)
    for s in spots:
        key = (round(s[2] / 2000), round(s[3] / 2000))
        clusters[key].append(s)
    print('%d units still >= %.0f s' % (len(spots), min_still))
    for s in spots:
        print('%5.0f s still  %-32s at (%6.0f,%6.0f) t %4.0f-%4.0f cmd %-26s HQ %4.0f m, moved %5.0f m, seen %4.0f-%4.0f'
              % s)


if __name__ == '__main__':
    main()
