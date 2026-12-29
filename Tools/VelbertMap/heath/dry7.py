"""Round 7: plants of the heath that stand in terrain's water, or whose leaves reach into it, get the nearest free dry place. Writes round7_dry.json (label -> new x, y); make_round7.py applies it.
    python -B dry7.py"""
import json, math
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt as edt
from shapely.geometry import Point
O = 'V:/RR_Velbert/heath/'
src = open('D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath/make_placement.py').read()
g = {}
exec(src[:src.index("def walls():")], g)                      # FREE: roads and what the others have placed
FREE, LIPS, lanes, KEEP, flat = [g[k] for k in ('FREE', 'LIPS', 'lanes', 'KEEP', 'flat')]
PX = 1009 / 2048
wet = np.asarray(Image.open('V:/RR_Velbert/terrain/gen_r7/T_VEL_GroundTone.png'))[..., 0] < 29
far = edt(~wet) * PX                                          # metres to the nearest water
acts = json.load(open(O + 'placement_r6.json'))['actors']


def water(x, y):
    i, j = int((504.5 - x / 100) / PX), int((y / 100 + 504.5) / PX)
    return float(far[i, j]) if 0 <= i < 2048 and 0 <= j < 2048 else 99.0


def ok(x, y, rad, me):
    p = Point(x, y)
    return (abs(x) < 29500 and abs(y) < 37000 and FREE.distance(p) > rad * 100 and not lanes.contains(p) and LIPS.distance(p) > 480 and flat(x, y, 300, 75)
            and all(math.hypot(x - a, y - b) > c for a, b, c in KEEP) and all(math.hypot(b['at'][0] - x, b['at'][1] - y) > 100 * rad + 150 for b in acts if b is not me and '_Wall_' not in b['label'] and 'RadCrust' not in b['label']))


out = {}
for a in acts:
    if '_Veg_' not in a['label']:
        continue
    x, y, _ = a['at']
    rad = (5.9 if 'Veg_Patch' in a['label'] else 3.2) * (a['scale'] if not isinstance(a['scale'], list) else max(a['scale']))
    was = water(x, y)
    if was >= rad:
        continue
    want = rad + (6.0 if was == 0 else 1.0)                   # terrain asked for 6 m for the two that stood in the pool
    best = min(((r, water(X, Y), X, Y) for r in range(50, 4001, 50) for t in range(0, 360, 10) for X, Y in [(round(x + r * math.cos(math.radians(t))), round(y + r * math.sin(math.radians(t))))] if water(X, Y) >= want and ok(X, Y, rad, a)), default=None)
    print(a['label'], (x, y), 'radius %.1f m, was %.1f m from the water ->' % (rad, was), best)
    out[a['label']] = None if best is None else [best[2], best[3]]
json.dump(out, open(O + 'round7_dry.json', 'w'), indent=1)
