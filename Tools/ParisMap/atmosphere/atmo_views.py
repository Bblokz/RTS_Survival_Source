"""Cameras for the pictures, from the placed fires and smoke: line 1 "x,y,z,pitch,yaw;...", line 2 names.  Every view twice (ONCE=1: once): the second shot comes about 2.5 s later.
    python atmo_views.py <placed json> [names...]"""
import json
import math
import os
import sys

DATA = json.load(open(sys.argv[1]))
cams = {}
PAIR = ("_a",) if os.environ.get("ONCE") else ("_a", "_b")


def look(name, x, y, z, far, pitch, yaw):
    a, b = math.radians(pitch), math.radians(yaw)
    cams[name] = (x - far * math.cos(a) * math.cos(b), y - far * math.cos(a) * math.sin(b), z + far * math.sin(a), -pitch, yaw)


for f in DATA["fires"]:
    x, y, z = f["at"]
    look("G_" + f["key"], x, y, z, 5000, 58, -90)                       # the game camera, 42 m up, looking west
    mx, my, mz, _ = f["flames"][0]
    look("N_" + f["key"], mx, my, mz, 1900, 32, f["yaw"] + 180 - 38)    # close, from the street
near = sorted((s for s in DATA["smoke"]), key=lambda s: s["kind"])
seen = {}
for s in near:
    seen[s["kind"]] = seen.get(s["kind"], 0) + 1
    if seen[s["kind"]] <= 2:
        look("S_%s%d" % (s["kind"], seen[s["kind"]]), s["x"], s["y"], s["z"], 5000, 58, -90)
want = sys.argv[2:] or list(cams)
names = [n for n in cams if any(n == w or (w.endswith("*") and n.startswith(w[:-1])) for w in want)] if sys.argv[2:] else list(cams)
print(";".join("%.0f,%.0f,%.0f,%.1f,%.1f" % cams[n] for n in names for _ in PAIR))
print(" ".join(n + k for n in names for k in PAIR))
