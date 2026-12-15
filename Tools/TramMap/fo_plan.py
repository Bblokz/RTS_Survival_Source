"""Plan check of a round's dress.json over its paint preview: python fo_plan.py <tag> [px_per_m] [x0 x1 y0 y1 (m)]"""
import json
import math
import sys

import numpy as np
from PIL import Image, ImageDraw

import fo_world as W

TAG = sys.argv[1]
PPM = float(sys.argv[2]) if len(sys.argv) > 2 else 2.5
if len(sys.argv) > 6:
    VX0, VX1, VY0, VY1 = [float(v) * 100 for v in sys.argv[3:7]]
else:
    VX0, VX1, VY0, VY1 = W.PLAY['xmin'] - 4000, W.PLAY['xmax'] + 4000, W.PLAY['ymin'] - 6000, W.PLAY['ymax'] + 6000
OUT = W.SAVED / TAG
D = json.loads((OUT / 'dress.json').read_text())
WL = json.loads((OUT / 'walls.json').read_text())
base = Image.open(OUT / 'preview_paint.png').convert('RGB')     # rows = x (north up), cols = y; 1 px = 1 m
LX0, LY0 = W.LAND['corner']
nx = W.LAND['verts_x']
crop = base.crop((int((VY0 - LY0) / 100), int(nx - 1 - (VX1 - LX0) / 100), int((VY1 - LY0) / 100),
                  int(nx - 1 - (VX0 - LX0) / 100)))
img = crop.resize((int(crop.width * PPM), int(crop.height * PPM)))
d = ImageDraw.Draw(img, 'RGBA')


def P(x, y):
    return ((y - VY0) / 100 * PPM, (VX1 - x) / 100 * PPM)


def rect(x, y, yaw, sx, sy, fill, outline=None):
    a = math.radians(yaw)
    ca, sa = math.cos(a), math.sin(a)
    pts = [P(x + ca * u - sa * v, y + sa * u + ca * v) for u, v in ((-sx, -sy), (sx, -sy), (sx, sy), (-sx, sy))]
    d.polygon(pts, fill=fill, outline=outline)


for ln in D['lanes']:
    d.line([P(p[0], p[1]) for p in ln['points']], fill=(70, 66, 62, 200), width=max(1, int(ln['width'] / 100 * PPM)))
for r in D['rails']:
    for p in r['panels']:
        d.line([P(p[0], p[1]), P(p[3], p[4])], fill=(30, 30, 30, 255), width=2)
SIZE = {'E3_CoreRow': (740, 1500), 'B7_WallCore': (640, 800), 'E5_Shell1St': (529, 630), 'E7_HalfHouse': (332, 425),
        'E4_StubRing': (475, 528), 'E6_HeapFin': (480, 530), 'B2_Facade2St': (60, 600), 'B3_Facade4St': (60, 600),
        'B4_Firewall': (60, 600), 'B6_Stub': (60, 600), 'B1_Facade1St': (60, 600), 'B8_DebrisBed': (500, 600),
        'G1_GardenArch': (40, 160)}
for e in D['bps']:
    name = e['bp'].split('/')[-1]
    sc = e.get('scale', [1, 1, 1])
    if 'BP_BerlinRuin_' in name:
        k = name.replace('BP_BerlinRuin_', '')
        key = next((s for s in SIZE if k.startswith(s)), None)
        if key:
            sx, sy = SIZE[key]
            col = (150, 60, 50, 230) if key[0] == 'E' else (190, 120, 90, 230)
            rect(e['x'], e['y'], e['yaw'], sx * sc[0], sy * sc[1], col)
    elif 'Garden' in name:
        rect(e['x'], e['y'], e['yaw'], 200 * sc[0] * (2 if 'Long' in name else 1), 25, (230, 220, 150, 255))
    elif 'Heap' in name or 'Cover' in name:
        d.ellipse([P(e['x'] + 250, e['y'] - 250), P(e['x'] - 250, e['y'] + 250)], fill=(120, 100, 80, 220))
    elif 'Scorch' in name or 'Tree' in name:
        d.ellipse([P(e['x'] + 200, e['y'] - 200), P(e['x'] - 200, e['y'] + 200)], fill=(40, 70, 30, 230))
    else:
        d.ellipse([P(e['x'] + 150, e['y'] - 150), P(e['x'] - 150, e['y'] + 150)], fill=(60, 120, 200, 230))
for m in D.get('meshes', []):
    if 'ext' in m:
        rect(m['x'], m['y'], m['yaw'], m['ext'][0], m['ext'][1], (90, 90, 140, 200), (20, 20, 60, 255))
for v in D['volumes']:
    rect(v['x'], v['y'], v['yaw'], v['scale'][0] * 32, v['scale'][1] * 32, (255, 0, 0, 40), (255, 0, 0, 160))
for w in WL['ramp_walls'] + WL['scarp_walls']:
    d.line([P(p[0], p[1]) for p in w['pts']], fill=(255, 200, 0, 255), width=3)
for g, lab in W.keep_zones():
    geoms = getattr(g, 'geoms', [g])
    for gg in geoms:
        d.line([P(x, y) for x, y in gg.exterior.coords], fill=(0, 255, 255, 150), width=1)
for k, (x, y) in enumerate([W.FEAT['charge_%d' % i]['at'] for i in range(1, 5)]):
    d.ellipse([P(x + 200, y - 200), P(x - 200, y + 200)], fill=(255, 0, 255, 255))
# play bounds
d.line([P(W.PLAY['xmin'], W.PLAY['ymin']), P(W.PLAY['xmin'], W.PLAY['ymax']), P(W.PLAY['xmax'], W.PLAY['ymax']),
        P(W.PLAY['xmax'], W.PLAY['ymin']), P(W.PLAY['xmin'], W.PLAY['ymin'])], fill=(255, 255, 255, 200), width=2)
out = OUT / ('plan%s.png' % ('' if len(sys.argv) <= 6 else '_' + '_'.join(sys.argv[3:7])))
img.save(out)
print(out, img.size)
