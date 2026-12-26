"""Test points for req/nav_check.py (the editor's Python has no numpy). Writes Saved/Warsaw/river/nav_points.json."""
import json
import math
import os
import sys

import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import river_line as RL  # noqa: E402


def main():
    rows, walks = {}, {}
    rows["crossings, from 6 m before to 6 m behind the deck"] = [(n, RL.cross_xy(c, c["ends"][0] - 600, 0), RL.cross_xy(c, c["ends"][1] + 600, 0), c["rule"], 1.3) for n, c in RL.CROSS.items()]
    r = rows["slipways, middle of the crossing to the street"] = []
    for n, s in RL.SLIPS.items():
        d = [(s["top"][i] - s["foot"][i]) / s["length"] for i in (0, 1)]
        r.append(("slip of " + n, RL.cross_xy(RL.CROSS[n], 0, 0), (s["top"][0] + d[0] * 700, s["top"][1] + d[1] * 700), RL.CROSS[n]["rule"], 1.4))
    r = rows["channels between the crossings: nobody"] = []
    for tag in "WE":
        fine = RL.resample(RL.CHANNEL[tag], 200.0)
        for i in range(8, len(fine) - 8, 15):
            x, y = fine[i][:2]
            a = math.atan2(fine[i + 1][1] - fine[i - 1][1], fine[i + 1][0] - fine[i - 1][0]) + math.pi / 2
            A, B = [(x + s * 1500 * math.cos(a), y + s * 1500 * math.sin(a)) for s in (-1, 1)]
            near = any(abs((x - c["at"][0]) * -c["dir"][1] + (y - c["at"][1]) * c["dir"][0]) < c["width"] / 2 + 700 and abs((x - c["at"][0]) * c["dir"][0] + (y - c["at"][1]) * c["dir"][1]) < 2600 for c in RL.CROSS.values())
            hull = any(math.hypot(p[0] - h["at"][0], p[1] - h["at"][1]) < h["length"] / 2 + 300 for h in RL.HULLS.values() for p in (A, B))
            if abs(x) > 30500 or near or hull or min(float(RL.channel_dist(*A)), float(RL.channel_dist(*B))) < 1300:
                continue
            r.append(("%s channel at x %d" % (tag, x), A, B, "nnnn", 1.1))
    mid = {}                                                                 # every 2 m of both centre lines, 2 m clear of the decks
    for tag in "WE":
        mid[tag] = [tuple(map(float, p[:2])) for p in RL.resample(RL.CHANNEL[tag], 200.0) if abs(p[0]) < 50000 and not any(
            abs((p[0] - c["at"][0]) * -c["dir"][1] + (p[1] - c["at"][1]) * c["dir"][0]) < c["width"] / 2 + 200 and abs((p[0] - c["at"][0]) * c["dir"][0] + (p[1] - c["at"][1]) * c["dir"][1]) < 2600 for c in RL.CROSS.values())]
    r = rows["quay wall, street to bed"] = []
    for x in list(RL.BREACHES) + [27000, 18000, 13000, 5500, -1500, -8500, -14000, -20500, -28000]:
        y, b = float(RL.yc(x)), x in RL.BREACHES
        r.append(("quay at x %d%s" % (x, " (breach)" if b else ""), (x, y - 7700), (x, y - 5500), "ynnn" if b else "nnnn", 1.6))
    for n, c in RL.CROSS.items():
        walks[n] = [[RL.cross_xy(c, float(u), v * c["width"]) for u in np.arange(c["ends"][0] - 700, c["ends"][1] + 700, 20)] for v in (-.42, -.2, 0, .2, .42)]
    for n, s in RL.SLIPS.items():
        dx, dy = (s["top"][0] - s["foot"][0]) / s["length"], (s["top"][1] - s["foot"][1]) / s["length"]
        walks["slip " + n] = [[(s["foot"][0] + dx * u - dy * v * s["width"], s["foot"][1] + dy * u + dx * v * s["width"]) for u in map(float, np.arange(-300, s["length"] + 500, 20))] for v in (-.42, 0, .42)]
    json.dump({"rows": rows, "walks": walks, "mid": mid}, open(RL.ROOT + "Saved/Warsaw/river/nav_points.json", "w"))
    print({k: len(v) for k, v in rows.items()}, len(walks), "walks")


if __name__ == "__main__":
    main()
