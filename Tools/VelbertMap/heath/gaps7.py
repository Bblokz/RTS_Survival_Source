"""Bare stretches of a rim (no edge stone in sight), from a picture: python gaps7.py <tag> <view> <wall labels, last 4 digits>...   The tag must be the first argument (lip_light reads it)."""
import json, math, sys
import numpy as np
from PIL import Image
from lip_light import project, D
tag, view, labs = sys.argv[1], sys.argv[2], sys.argv[3:]
W = json.load(open(D + 'walls.json')); acts = json.load(open(D + 'placement_r6.json'))['actors']
v = json.load(open(D + 'ue_%s/cameras.json' % tag))[view]
A = np.asarray(Image.open(D + 'ue_%s/%s.png' % (tag, view)).convert('L'), float); h, w = A.shape
for lab in labs:
    a = next(x for x in acts if x['label'].endswith(lab)); n = a['class'].split('.')[-1][len('BP_VEL_Wall_'):-2]
    p = W['SM_VEL_Wall_' + n[:-3]]; L = p['length'] * a['scale'][0]; b = math.radians(p['bend']); yaw = math.radians(a['yaw'])
    print(a['label'], a['at'])
    for s in np.arange(25, L, 50):
        t = b * s / L; lx, ly = (L / b * math.sin(t), L / b * (1 - math.cos(t))) if b else (s, 0)
        f = yaw + t; m = (math.cos(f + math.pi / 2), math.sin(f + math.pi / 2))
        x, y = a['at'][0] + lx * math.cos(yaw) - ly * math.sin(yaw), a['at'][1] + lx * math.sin(yaw) + ly * math.cos(yaw)
        q = project((x, y, a['at'][2] + 15), v, w, h)
        if q is None or not (60 < q[0] < w - 60 and 60 < q[1] < h - 60): continue
        def k(d):
            c = project((x + m[0] * d, y + m[1] * d, a['at'][2] + 15), v, w, h)
            return A[int(c[1]) - 1:int(c[1]) + 2, int(c[0]) - 1:int(c[0]) + 2].mean()
        line = max(np.mean([k(d + e) for e in range(-20, 21, 10)]) for d in range(-90, 31, 10))
        near, far = np.mean([k(d) for d in range(-300, -140, 10)]), np.mean([k(d) for d in range(90, 241, 10)])
        print('  x %7.0f y %7.0f  px %4d %4d  line-ground %4.0f  outward %4.0f' % (x, y, q[0], q[1], line - max(near, far), math.degrees(math.atan2(m[1], m[0]))))
