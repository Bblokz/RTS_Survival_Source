"""Draws the plan of atmo_place.py over the map dump, outside the editor -> Saved/Paris/atmo/plan.png"""
import collections
import json
import math

from PIL import Image, ImageDraw

import atmo_place as p

S = 38.0
layout = json.load(open(p.LAYOUT, encoding="utf-8"))
ruins, busy = [], []
for a in json.load(open(p.SAVED + "map.json")):
    if a["label"].startswith(p.LIVING):
        busy.append(tuple(a["at"]))
    if a["cls"].startswith("BP_ParisHaus_") or a["cls"].startswith("BP_ParisHeap_"):
        m = [q for q in a["parts"] if q[0].startswith("SM_ParisHaus_")][0]
        ruins.append(dict(label=a["label"], mesh=m[0], x=m[1], y=m[2], z=m[3], yaw=m[6], scale=m[7]))
ruins.sort(key=lambda r: r["label"])
r = p.plan(ruins, json.load(open(p.SAVED + "mounts.json")), layout, busy)
im = Image.new("RGB", (int(70000 / S), int(45000 / S)), (50, 50, 50))
d = ImageDraw.Draw(im, "RGBA")
q = lambda x, y: ((y + 35000) / S, (22500 - x) / S)      # noqa: E731
for path in layout["paths"]:
    d.line([q(*v) for v in path["points"]], fill=(85, 85, 85), width=int(path["width"] / S))
for x, y, rad, _n in p.keep_clear(layout):
    u, v = q(x, y)
    d.ellipse([u - rad / S, v - rad / S, u + rad / S, v + rad / S], outline=(90, 200, 255))
for h in ruins:
    u, v = q(h["x"], h["y"])
    d.rectangle([u - 4, v - 4, u + 4, v + 4], fill=(130, 125, 110))


def plume(x, y, kind, colour):
    along, _up, half = p.PLUME[kind]
    for k in range(8):
        s = k / 7.0
        u, v = q(x + p.WIND[0] * along * s, y + p.WIND[1] * along * s)
        w = half * (0.3 + 0.7 * s) / S
        d.ellipse([u - w, v - w, u + w, v + w], fill=colour)


for s in r["smoke"]:
    plume(s["x"], s["y"], s["kind"], (220, 220, 220, 40))
    d.text(q(s["x"], s["y"]), s["kind"][0], fill=(255, 255, 255))
for f in r["fires"]:
    plume(f["column"][0], f["column"][1], p.SIZE[f["size"]]["column"], (255, 140, 40, 60))
    d.text(q(f["column"][0], f["column"][1]), "%s %s" % (f["key"], f["size"]), fill=(255, 200, 60))
im.save(p.SAVED + "plan.png")
print(collections.Counter(s["kind"] for s in r["smoke"]), "fires", len(r["fires"]), "living places", len(busy))
print("\n".join(r["report"]))
for f in r["fires"]:
    print(f["key"], f["size"], f["host"], f["at"], "off", f["off_wish"], "flames z", [round(v[2]) for v in f["flames"]], "column", [round(v) for v in f["column"]])
near = [min(math.hypot(a["column"][0] - b["column"][0], a["column"][1] - b["column"][1]) for b in r["fires"] if b is not a) for a in r["fires"]]
print("nearest other fire, m:", [round(n / 100) for n in near])
