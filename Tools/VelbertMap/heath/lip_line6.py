"""The critic's number for point 4: along every drop that faces away from the camera, is there a line 0.5 m wide that is 25 points brighter than both sides?
    python lip_line6.py <tag> [placement file]      pictures and cameras.json of req_pics*.py. Units standing on the line are not masked."""
import json, math, sys
import numpy as np
from PIL import Image
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath")
from lip_light import project, D
tag, place = sys.argv[1], (sys.argv[2:] + ["placement_r3_live.json"])[0]
W = json.load(open(D + "walls.json"))
acts = [a for a in json.load(open(D + place))["actors"] if "BP_VEL_Wall_" in a["class"]]
cams = json.load(open(D + "ue_%s/cameras.json" % tag))
total = {}
for name, view in cams.items():
    if name.startswith("day") or name.endswith("_again"):
        continue
    try:
        im = np.asarray(Image.open(D + "ue_%s/%s.png" % (tag, name)).convert("L"), float)
    except OSError:
        continue
    h, w = im.shape
    look = lambda p: (lambda q: None if q is None else im[int(q[1]) - 1:int(q[1]) + 2, int(q[0]) - 1:int(q[0]) + 2].mean())(project(p, view, w, h))
    res = {"away": [], "side": []}
    for a in acts:
        n = a["class"].split(".")[-1][len("BP_VEL_Wall_"):-2]
        shape = "SM_VEL_Wall_" + (n[:-3] if n[-3:] in ("_r6", "_n6", "_n7") else n)
        if math.hypot(a['at'][0] - view[0][0], a['at'][1] - view[0][1]) > 9000:
            continue
        L, bend = W[shape]["length"] * a["scale"][0], math.radians(W[shape]["bend"])
        x0, y0, z = a["at"]; yaw = math.radians(a["yaw"])
        for s in np.arange(25, L, 50):                                     # every half metre along the lip
            t = bend * s / L
            lx, ly = (L / bend * math.sin(t), L / bend * (1 - math.cos(t))) if bend else (s, 0.0)
            face = yaw + t
            normal = (math.cos(face + math.pi / 2), math.sin(face + math.pi / 2))
            v = math.radians(view[2]); toward = normal[0] * math.cos(v) + normal[1] * math.sin(v)          # 1 = looks away from the camera
            k = "away" if toward > 0.6 else "side" if toward > -0.35 else None
            if not k:
                continue
            x, y = x0 + lx * math.cos(yaw) - ly * math.sin(yaw), y0 + lx * math.sin(yaw) + ly * math.cos(yaw)
            row = {d: look((x + normal[0] * d, y + normal[1] * d, z + 15)) for d in range(-300, 241, 10)}
            if any(q is None for q in row.values()):
                continue
            line = max(np.mean([row[d + e] for e in range(-20, 21, 10)]) for d in range(-90, 31, 10))
            near, far = np.mean([row[d] for d in range(-300, -140, 10)]), np.mean([row[d] for d in range(90, 241, 10)])
            res[k].append((line, near, far))
    for k, r in res.items():
        if len(r) > 12:
            r = np.array(r)
            ok = (r[:, 0] - np.maximum(r[:, 1], r[:, 2]) >= 25)
            print("%-20s %-5s %4.0f m of edge  line %3.0f  inland %3.0f  past it %3.0f   25 points above both sides on %3.0f %%  (15 points: %3.0f %%)" % (name, k, len(r) / 2, *np.median(r, 0), 100 * ok.mean(), 100 * (r[:, 0] - np.maximum(r[:, 1], r[:, 2]) >= 15).mean()))
            total.setdefault(k, []).extend(ok)
for k, r in total.items():
    print("ALL", k, "%.0f %% of %.0f m" % (100 * np.mean(r), len(r) / 2))
