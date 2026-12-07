"""Full-size crawl-exit review sheets for heavy hulls: python heavy_review.py Mesh [Mesh ...]
-> Saved/CrewEscape/Wrecks/heavy_review/<Mesh>.png (top + side + rear previews of the plan, stacked) and
   heavy_review/_numbers.json: per Belly/Rear socket the clearance up to the hull floor and the low crawl ray
   (20 cm up along X) hit distance, including hits under the hull (the plan validator skips those for Belly)."""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geomlib as g  # noqa: E402
import make_plans as mp  # noqa: E402

OUT = mp.ROOT + 'heavy_review/'


def numbers(name):
    v, t = g.load_geo(name)
    plan = json.load(open(mp.ROOT + 'plans/%s.json' % name))
    rows = []
    for s in plan:
        if s['kind'] not in ('Belly', 'Rear'):
            continue
        loc = np.array(s['location'], dtype=float)
        yaw = math.radians(s['rotation'][1])
        d = np.array([math.cos(yaw), math.sin(yaw), 0.0])
        up = g.raycast(v, t, loc + np.array([0, 0, 1.0]), (0, 0, 1))
        low = g.raycast(v, t, loc + np.array([0, 0, 20.0]), d)
        low45 = g.raycast(v, t, loc + np.array([0, 0, 45.0]), d)
        rows.append({'socket': s['socket_name'], 'location': s['location'], 'yaw': s['rotation'][1],
                     'clearance_up': None if up is None else round(up, 1),
                     'ray20_hit': None if low is None else round(low, 1),
                     'ray45_hit': None if low45 is None else round(low45, 1)})
    return rows


def sheet(name):
    prefix = mp.ROOT + 'previews/' + name
    ims = [Image.open(prefix + suffix) for suffix in ('_side.png', '_top.png', '_rear.png')]
    w = max(i.width for i in ims[:2]) + ims[2].width + 6
    h = ims[0].height + ims[1].height + 6
    out = Image.new('RGB', (w, h), (0, 0, 0))
    out.paste(ims[0], (0, 0))
    out.paste(ims[1], (0, ims[0].height + 6))
    out.paste(ims[2], (max(i.width for i in ims[:2]) + 6, 0))
    draw = ImageDraw.Draw(out)
    y = ims[2].height + 12
    for row in numbers(name):
        draw.text((max(i.width for i in ims[:2]) + 10, y), '%s up %s  ray20 %s  ray45 %s' % (
            row['socket'].replace('CrewHatch_', ''), row['clearance_up'], row['ray20_hit'], row['ray45_hit']),
            fill=(255, 255, 0), font=g._font(15))
        y += 20
    out.save(OUT + name + '.png')


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    path = OUT + '_numbers.json'
    data = json.load(open(path)) if os.path.exists(path) else {}
    for name in sys.argv[1:]:
        data[name] = numbers(name)
        sheet(name)
        print(name, data[name])
    json.dump(data, open(path, 'w'), indent=1)
