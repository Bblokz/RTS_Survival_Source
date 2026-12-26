"""The game views (42 m up, looking west, 1080p) with most of my effects in the picture, weighted by what they cost: prints two cameras and their names."""
import json
import math

D = json.load(open("D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/placed.json"))
WEIGHT = {"Heavy": 3.0, "Shell": 2.0, "Wisp": 1.0, "Bank": 3.0, "big": 6.0, "mid": 4.0, "small": 2.0}
things = [(s["x"], s["y"], WEIGHT[s["kind"]]) for s in D["smoke"]] + [(f["column"][0], f["column"][1], WEIGHT[f["size"]]) for f in D["fires"]]


def worth(cx, cy):
    """Ground in the picture: 58 degrees down, 90 degrees wide, 16:9.  Rows from 13 m behind the target line to 60 m before it."""
    total = 0.0
    for x, y, w in things:
        depth = (cy + 2620.0) - y                       # along the view, from under the camera
        if 200.0 < depth < 8800.0 and abs(x - cx) < math.hypot(depth, 4200.0) * 0.95:
            total += w
    return total


best = []
for total, x, y in sorted(((worth(x, y), x, y) for x in range(-20000, 20001, 500) for y in range(-31000, 31001, 500)), reverse=True):
    if all(math.hypot(x - b[1], y - b[2]) > 9000.0 for b in best):
        best.append((total, x, y))
    if len(best) == 2:
        break
print(";".join("%d,%d,4400,-58,-90" % (x, y + 2620) for _t, x, y in best))
print(" ".join("%d/%d(weight %.0f)" % (x, y, t) for t, x, y in best))
