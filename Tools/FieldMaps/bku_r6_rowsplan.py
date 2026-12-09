"""Preview a bku_r6_rows output (r6/rows_<tag>.json) over the hillshade + layout before it goes into the editor.

    python bku_r6_rowsplan.py <rows tag> [--crop x0 x1 y0 y1] [--cm 25]
"""
import argparse
import json
import math

from PIL import Image, ImageDraw, ImageFont

import bku_r6_plan as P

ap = argparse.ArgumentParser()
ap.add_argument("tag")
ap.add_argument("--crop", nargs=4, type=float, default=[-34000, 34000, -34000, 34000])
ap.add_argument("--cm", type=float, default=40.0)
ap.add_argument("--out", default=None)
ap.add_argument("--flat", action="store_true")
a = ap.parse_args()
x0, x1, y0, y1 = a.crop
import numpy as np
W, H = int((y1 - y0) / a.cm), int((x1 - x0) / a.cm)
Z = P.heights()
ys = y0 + (np.arange(W) + 0.5) * a.cm
xs = x1 - (np.arange(H) + 0.5) * a.cm
I = np.floor(np.clip((xs + 44100.0) / 100.0, 0, P.V - 1.001)).astype(int)
J = np.floor(np.clip((ys + 44100.0) / 100.0, 0, P.V - 1.001)).astype(int)
img_z = Z[J[None, :], I[:, None]]
gy, gx = np.gradient(img_z, a.cm)
shade = (0.0 * gx + 1.0) if a.flat else np.clip(0.8 + (gx * 0.6 - gy * 0.6) * 1.5, 0.3, 1.2)
img = Image.fromarray(np.clip(np.stack([210 * shade, 205 * shade, 195 * shade], -1), 0, 255).astype(np.uint8))
d = ImageDraw.Draw(img, "RGBA")


def px(x, y):
    return ((y - y0) / a.cm, (x1 - x) / a.cm)


L = json.load(open(P.SAVED + "terrain/BKU_layout.json"))
for p in L["paths"]:
    d.line([px(q[0], q[1]) for q in p["points"]], fill=(80, 80, 80, 130), width=max(1, int((p.get("width") or 600.0) / a.cm)))
d.line([px(q[0], q[1]) for q in L["canal"]["axis"]], fill=(50, 70, 140, 200), width=int(2400 / a.cm))
R = json.load(open(P.R6 + "rows_%s.json" % a.tag))
for bid, poly in R["rects"]:
    d.polygon([px(q[0], q[1]) for q in poly], fill=(200, 70, 50, 120), outline=(150, 30, 20, 255))
for w in R["walls"]:
    half = 400.0 if "Long" in w["piece"] else (30.0 if "Pier" in w["piece"] else 200.0)
    half *= w.get("sx", 1.0)
    t = math.radians(w["yaw"])
    p0 = px(w["x"] - math.cos(t) * half, w["y"] - math.sin(t) * half)
    p1 = px(w["x"] + math.cos(t) * half, w["y"] + math.sin(t) * half)
    c = (20, 110, 40, 255) if "Med" in w["piece"] else (90, 170, 60, 255)
    d.line([p0, p1], fill=c, width=3 if "Pier" in w["piece"] else 2)
for ar in R.get("arches", []):          # r7 garden archways: a thick blue bar across the passage
    t = math.radians(ar["yaw"])
    p0 = px(ar["x"] - math.cos(t) * 200.0, ar["y"] - math.sin(t) * 200.0)
    p1 = px(ar["x"] + math.cos(t) * 200.0, ar["y"] + math.sin(t) * 200.0)
    d.line([p0, p1], fill=(40, 60, 200, 255), width=5)
for pr in R["props"]:
    q = px(pr["x"], pr["y"])
    r = 3
    d.ellipse([q[0] - r, q[1] - r, q[0] + r, q[1] + r], fill=(30, 90, 30, 255) if pr["kind"] == "tree" else (120, 90, 60, 255))
font = ImageFont.load_default()
for reg in L["regions"]:
    if reg["id"].startswith("blk_"):
        d.polygon([px(q[0], q[1]) for q in reg["points"]], outline=(0, 0, 0, 90))
        q = px(reg["centre"][0], reg["centre"][1])
        d.text(q, reg["id"][4:], fill=(0, 0, 0, 255), font=font)
out = P.R6 + (a.out or "rowsplan_%s.png" % a.tag)
img.save(out)
print(out, img.size)
