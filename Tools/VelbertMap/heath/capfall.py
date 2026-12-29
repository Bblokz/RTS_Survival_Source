"""How much brighter is the cap than its own ground? python -B capfall.py <tag> <placement> [views]. Each point 1 and 2 m behind the lip is compared with the ground 5 to 9 m behind the SAME point (median of the differences; limit of critic 3: 10).
Round 7 pooled all points per distance; far walls and tree shadows then made rim2 look 24 points too pale. Points whose line inland crosses another wall's drop are not masked."""
import json, math, sys
import numpy as np
from PIL import Image
from lip_light import project, D
tag, place, only = sys.argv[1], sys.argv[2], sys.argv[3:]
W = json.load(open(D + 'walls.json')); acts = [a for a in json.load(open(D + place))['actors'] if 'BP_VEL_Wall_' in a['class']]
cams = json.load(open(D + 'ue_%s/cameras.json' % tag))
out = {}
for v, cam in cams.items():
    if only and v not in only: continue
    try: im = np.asarray(Image.open(D + 'ue_%s/%s.png' % (tag, v)).convert('L'), float)
    except OSError: continue
    h, w = im.shape; rows = {1: [], 2: []}; at = lambda p: (lambda q: im[int(q[1]) - 1:int(q[1]) + 2, int(q[0]) - 1:int(q[0]) + 2].mean() if q and 3 < q[0] < w - 3 and 3 < q[1] < h - 3 else None)(project(p, cam, w, h))
    for a in acts:
        if math.hypot(a['at'][0] - cam[0][0], a['at'][1] - cam[0][1]) > 9000: continue
        n = 'SM_VEL_Wall_' + a['class'].split('.')[-1][len('BP_VEL_Wall_'):-2][:-3]; L, b, yaw = W[n]['length'] * a['scale'][0], math.radians(W[n]['bend']), math.radians(a['yaw'])
        for s in np.arange(25, L, 60):
            t = b * s / L; lx, ly = (L / b * math.sin(t), L / b * (1 - math.cos(t))) if b else (s, 0)
            x, y, f = a['at'][0] + lx * math.cos(yaw) - ly * math.sin(yaw), a['at'][1] + lx * math.sin(yaw) + ly * math.cos(yaw), yaw + t + math.pi / 2
            val = {d: at((x - math.cos(f) * d * 100, y - math.sin(f) * d * 100, a['at'][2] + 5)) for d in (1, 2, 5, 6, 7, 8, 9)}
            inner = [val[d] for d in (5, 6, 7, 8, 9) if val[d] is not None]
            if len(inner) >= 3:
                for d in (1, 2):
                    if val[d] is not None: rows[d].append(val[d] - np.median(inner))
    if len(rows[1]) >= 8: print('%-16s' % v, 'points %3d  cap minus own ground: 1 m %+.0f  2 m %+.0f  share over +10: %.0f %%' % (len(rows[1]), np.median(rows[1]), np.median(rows[2]), 100 * np.mean(np.array(rows[1]) > 10)))
