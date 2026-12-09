"""Offline top-down plans of Field_BerlinKanal from an editor dump (bku_r6.dump) + the height raster: the review picture
for rounds 6-13 while the GPU is too full for scene captures.

    python bku_r6_plan.py <dump tag> [--crop x0 x1 y0 y1] [--cm 25] [--out name] [--labels]

Image axes as in the round-5 lane map: right = +Y, down = +X... no: up = +X (north), right = +Y (east).
Every static-mesh component is drawn as its world AABB; ruins / B slabs / garden walls are drawn as oriented
rectangles from their mesh bounds and yaw so rows and gaps read true.
"""
import argparse
import json
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFont

SAVED = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/BerlinKanal/"
R6 = SAVED + "r6/"
V = 883

COLORS = [
    ("BKU_Ruin_B8", (150, 120, 95)), ("BKU_Ruin_B", (200, 70, 50)), ("BKU_Ruin_E1", (120, 40, 140)),
    ("BKU_Ruin_E", (205, 105, 60)), ("BKU_Foot_", (170, 160, 140)), ("BKU_R5_GY", (110, 110, 120)),
    ("BKU_R5_Church", (90, 60, 120)), ("BKU_R6_Garden", (40, 120, 60)), ("BKU_R6_Row", (215, 60, 40)),
    ("BKU_R6_POI", (30, 90, 200)), ("BKU_R6_", (230, 150, 0)), ("BKU_P4_POI", (40, 90, 170)),
    ("BKU_Dress_Tree", (40, 110, 40)), ("BKU_Dress_", (120, 110, 80)), ("BKU_P4_Pole", (60, 60, 60)),
    ("BKU_R5_Hill", (130, 120, 70)), ("BKU_Radio", (0, 60, 255)), ("BKU_Canal", (60, 80, 160)),
    ("BKU_P4_Furn", (90, 90, 90)), ("BKU_R5_Lane", (30, 30, 30)), ("BKU_Strength", (255, 0, 0)),
]
SKIP = ("BKU_P4_Decal", "BKU_R5_Decal", "BKU_Decal", "BKU_Landscape", "BKU_Canal_Water", "BKU_Rails",
        "BKU_Convoy", "BKU_R6_Decal")


def heights(path=None):
    path = path or SAVED + "terrain/BKU_height.raw"
    a = np.fromfile(path, dtype=np.uint16).reshape(V, V).astype(np.float32)
    return (a - 32768.0) * 100.0 / 128.0          # [row = y index, col = x index] as written by the generator


def color(lab):
    for p, c in COLORS:
        if lab.startswith(p):
            return c
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("tag")
    ap.add_argument("--crop", nargs=4, type=float, default=[-34000, 34000, -34000, 34000])   # x0 x1 y0 y1
    ap.add_argument("--cm", type=float, default=50.0)
    ap.add_argument("--out", default=None)
    ap.add_argument("--labels", action="store_true")
    ap.add_argument("--height", default=None)
    ap.add_argument("--layout", action="store_true", help="draw roads / lanes from the layout")
    a = ap.parse_args()
    x0, x1, y0, y1 = a.crop
    W, H = int((y1 - y0) / a.cm), int((x1 - x0) / a.cm)
    Z = heights(a.height)
    # hillshade, sampled per pixel: raster index = (world + 44100) / 100; row = x? determine: file row-major [j][i],
    # j = y index, i = x index (Raster.z in bku_r5: a[jj * v + ii], fx from x)
    ys = y0 + (np.arange(W) + 0.5) * a.cm
    xs = x1 - (np.arange(H) + 0.5) * a.cm
    fi = np.clip((xs + 44100.0) / 100.0, 0, V - 1.001)
    fj = np.clip((ys + 44100.0) / 100.0, 0, V - 1.001)
    I = np.floor(fi).astype(int)
    J = np.floor(fj).astype(int)
    img_z = Z[J[None, :], I[:, None]]               # rows = image rows (x), cols = image cols (y)
    gy, gx = np.gradient(img_z, a.cm)
    shade = np.clip(0.75 + (gx * 0.6 - gy * 0.6) * 1.5, 0.25, 1.2)
    zn = (img_z - img_z.min()) / max(1.0, img_z.max() - img_z.min())
    base = np.stack([200 * shade * (0.85 + 0.15 * zn), 195 * shade * (0.85 + 0.15 * zn),
                     185 * shade * (0.85 + 0.15 * zn)], -1)
    img = Image.fromarray(np.clip(base, 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(img, "RGBA")

    def px(x, y):
        return ((y - y0) / a.cm, (x1 - x) / a.cm)

    if a.layout:
        L = json.load(open(SAVED + "terrain/BKU_layout.json"))
        for p in L["paths"]:
            pts = [px(q[0], q[1]) for q in p["points"]]
            wcm = p.get("width", 600.0) or 600.0
            d.line(pts, fill=(80, 80, 80, 120), width=max(1, int(wcm / a.cm)))
        ax = [px(q[0], q[1]) for q in L["canal"]["axis"]]
        d.line(ax, fill=(50, 70, 140, 200), width=int(2400 / a.cm))
    dump = json.load(open(R6 + "dump_%s.json" % a.tag))
    font = ImageFont.load_default()
    for e in dump:
        lab = e["label"]
        if lab.startswith(SKIP):
            continue
        c = color(lab)
        if c is None:
            continue
        for inst in e.get("inst", []):
            for it in inst["items"]:
                p = px(it[0], it[1])
                if 0 <= p[0] < W and 0 <= p[1] < H:
                    r = 120.0 / a.cm
                    d.ellipse([p[0] - r, p[1] - r, p[0] + r, p[1] + r], outline=c + (160,))
        for m in e.get("meshes", []):
            if not m["vis"]:
                continue
            ox, oy, _ = m["o"]
            ex, ey, _ = m["ext"]
            if ex > 20000 or ey > 20000:
                continue
            yaw = math.radians(e["rot"][2])
            if lab.startswith(("BKU_Ruin_", "BKU_R6_", "BKU_R5_GY_Wall")) and abs(math.sin(2 * yaw)) > 0.05:
                # AABB of a rotated box: recover the local half extents (approximate) for an oriented outline
                ca, sa = abs(math.cos(yaw)), abs(math.sin(yaw))
                det = ca * ca - sa * sa
                if abs(det) > 0.2:
                    hx = (ex * ca - ey * sa) / det
                    hy = (ey * ca - ex * sa) / det
                    hx, hy = max(hx, 30.0), max(hy, 30.0)
                    cy_, sy_ = math.cos(yaw), math.sin(yaw)
                    pts = [px(ox + u * hx * cy_ - v * hy * sy_, oy + u * hx * sy_ + v * hy * cy_)
                           for u, v in ((1, 1), (1, -1), (-1, -1), (-1, 1))]
                    d.polygon(pts, fill=c + (110,), outline=c + (255,))
                    continue
            p0, p1 = px(ox + ex, oy - ey), px(ox - ex, oy + ey)
            d.rectangle([p0[0], p0[1], p1[0], p1[1]], fill=c + (110,), outline=c + (255,))
        if a.labels and lab.startswith(("BKU_Ruin_", "BKU_R6_POI", "BKU_P4_POI")) and "inst" not in e:
            p = px(e["loc"][0], e["loc"][1])
            if 0 <= p[0] < W and 0 <= p[1] < H:
                short = lab.replace("BKU_Ruin_", "").replace("BKU_", "")
                d.text((p[0] + 2, p[1] + 2), short[-12:], fill=(0, 0, 0, 255), font=font)
    # grid every 50 m with world coords
    for gx_ in range(int(math.ceil(x0 / 5000.0)) * 5000, int(x1) + 1, 5000):
        p = px(gx_, y0)
        d.line([(0, p[1]), (W, p[1])], fill=(0, 0, 0, 40))
        d.text((2, p[1] + 1), "x%d" % (gx_ // 100), fill=(0, 0, 0, 200), font=font)
    for gy_ in range(int(math.ceil(y0 / 5000.0)) * 5000, int(y1) + 1, 5000):
        p = px(x1, gy_)
        d.line([(p[0], 0), (p[0], H)], fill=(0, 0, 0, 40))
        d.text((p[0] + 1, 2), "y%d" % (gy_ // 100), fill=(0, 0, 0, 200), font=font)
    out = R6 + (a.out or "plan_%s.png" % a.tag)
    img.save(out)
    print(out, img.size)


if __name__ == "__main__":
    main()
