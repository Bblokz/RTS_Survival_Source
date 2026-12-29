"""Brightness of the rock just below and the turf just behind the wall lips in the game-camera pictures of req_pics.py.
python lip_light.py <tag>: projects the lip line (wall_line.json via edge samples) into each picture and compares it with the ground 6 to 12 m behind it."""
import sys, json, math
import numpy as np
from PIL import Image
D = "V:/RR_Velbert/heath/"
tag = sys.argv[1]
cams = json.load(open(D + "ue_%s/cameras.json" % tag))
walls = [a for a in json.load(open(D + "placement.json"))["actors"] if "BP_VEL_Wall_" in a["class"]]


def project(p, view, w, h, fov=90.0):
    cam, pitch, yaw = view
    a, b = math.radians(-pitch), math.radians(yaw)
    f = np.array([math.cos(a) * math.cos(b), math.cos(a) * math.sin(b), -math.sin(a)]); r = np.array([-math.sin(b), math.cos(b), 0.0]); u = np.cross(f, r)
    d = np.array(p) - cam; z = d @ f
    if z < 50: return None
    k = w / 2 / math.tan(math.radians(fov / 2)); q = (w / 2 + (d @ r) / z * k, h / 2 - (d @ u) / z * k)
    return q if 12 < q[0] < w - 12 and 12 < q[1] < h - 12 else None


if __name__ == "__main__":
    for v in cams.items():
        try: im = np.asarray(Image.open(D + "ue_%s/%s.png" % (tag, v[0])).convert("L"), float)
        except OSError: continue
        h, w = im.shape
        spots = []
        out = {"rock": [], "cap": [], "behind": []}
        for a in walls:
            x, y, z = a["at"]; t = math.radians(a["yaw"]); c, s = math.cos(t), math.sin(t)
            for name, off, dz in (("rock", 40, -150), ("cap", -120, 5), ("behind", -900, 0)):
                q = project((x + 300 * c - off * s, y + 300 * s + off * c, z + dz), v[1], w, h)
                if q: out[name].append(im[int(q[1]) - 6:int(q[1]) + 7, int(q[0]) - 6:int(q[0]) + 7].mean())
                if q and name != "behind": spots += list(im[int(q[1]) - 14:int(q[1]) + 15, int(q[0]) - 14:int(q[0]) + 15].ravel())
        print("%-18s picture %3.0f  " % (v[0], im.mean()) + "  ".join("%s %3.0f (max %3.0f, %d)" % (k, np.median(o), max(o), len(o)) for k, o in out.items() if o) + ("  brightest 5 %% at the lip %3.0f, 1 %% %3.0f" % tuple(np.percentile(spots, (95, 99))) if spots else ""))
