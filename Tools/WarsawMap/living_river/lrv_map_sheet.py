"""Measures the pictures of the running map (lrv_test.sh look): what moved between two pictures 1 s apart, and how much the fog hides.

    python lrv_map_sheet.py     -> test/views_*.jpg, test/near_*.jpg, test/fog.jpg, test/result_pictures.json
A pixel counts as changed from 16 of 255 on, in the average of 3 x 3 pixels (that takes out the flicker of the edge smoothing)."""
import json
import math
import os

import numpy as np
from PIL import Image, ImageDraw

import lrv_coverage as cov

T = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/living_river/test/"
R = json.load(open(T + "result_look.json"))
sizes, out = cov.load_sizes(), {}


def load(name):
    path = T + name + ".png"
    return Image.open(path).convert("RGB").resize((1600, 900)) if os.path.exists(path) and name in R.get("taken", {}) else None


def soft(im):
    a = np.asarray(im).astype(float)
    a = np.pad(a, ((1, 1), (1, 1), (0, 0)), "edge")
    return sum(a[i:900 + i, j:1600 + j] for i in range(3) for j in range(3)) / 9


def pairs(names, title):
    for page in range(0, len(names), 4):
        rows = names[page:page + 4]
        sheet = Image.new("RGB", (3 * 640, 360 * len(rows)))
        for r, n in enumerate(rows):
            a, b = load(n + "_a"), load(n + "_b")
            if a is None or b is None:
                out[n] = "missing"
                continue
            d = np.abs(soft(b) - soft(a)).max(2) > 16
            row = dict(seconds_apart=round(R["taken"][n + "_b"] - R["taken"][n + "_a"], 2), changed_percent=round(100 * float(d.mean()), 3))
            mark = Image.fromarray(np.where(d[..., None], np.array([255, 60, 40]), np.asarray(b) // 3).astype(np.uint8))
            draw, moved = ImageDraw.Draw(mark), {}
            for label, x, y, half in R.get("boxes", {}).get(n[5:], []) if n.startswith("view_") else []:
                box = d[max(0, y - half):max(0, y + half), max(0, x - half):max(0, x + half)]
                if box.size:
                    moved[label[8:]] = int(box.sum())
                    draw.rectangle((x - half, y - half, x + half, y + half), outline=(90, 200, 255))
                    draw.text((x - half + 3, y - half + 2), "%s %d" % (label[8:], box.sum()), fill=(255, 255, 255))
            if moved:
                row.update(ours_changed_pixels=moved, ours_moving=sorted(k for k, v in moved.items() if v >= 60))
            out[n] = row
            print(n, json.dumps(row))
            for c, q in enumerate((a, b, mark)):
                sheet.paste(q.resize((640, 360)), (640 * c, 360 * r))
            ImageDraw.Draw(sheet).text((8, 6 + 360 * r), "%s  %.1f s apart, changed %.2f %%" % (n, row["seconds_apart"], row["changed_percent"]), fill=(255, 255, 0))
        sheet.save(T + "%s_%d.jpg" % (title, page // 4), quality=88)


def detail(im, box):
    """How strongly the box stands out: spread of brightness, and mean step between neighbours."""
    a = np.asarray(im.convert("L")).astype(float)[box[1]:box[3], box[0]:box[2]]
    return float(a.std()), float(np.abs(np.diff(a, axis=1)).mean() + np.abs(np.diff(a, axis=0)).mean())


def fog():
    f = R.get("fog")
    if not f:
        return
    crops = []
    for zoom, arm in (("usual", 3000.0), ("widest", 5200.0)):
        p, k = math.radians(58), 800
        eye = (f["at"][0], f["at"][1] + arm * math.cos(p), f["at"][2] + arm * math.sin(p))

        def px(q):
            dx, dy, dz = q[0] - eye[0], q[1] - eye[1], q[2] - eye[2]
            depth = -dy * math.cos(p) - dz * math.sin(p)
            return 800 + k * dx / depth, 450 - k * (-dy * math.sin(p) + dz * math.cos(p)) / depth, k / depth
        for n in range(9):
            a, b = load("fog_%s_%d_with" % (zoom, n)), load("fog_%s_%d_without" % (zoom, n))
            if a is None or b is None:
                continue
            row = dict(fog_lightens=round(float(np.abs(soft(a) - soft(b)).max()), 1))
            for who, spots, half in (("men", f["men"], 60), ("tank", f["tank"][:1], 330)):
                kept = []
                for q in spots:
                    x, y, s = px(q)
                    box = [int(v) for v in (x - half * s - 2, y - 1.6 * half * s - 2, x + half * s + 3, y + 1.3 * half * s + 3)]
                    (s0, e0), (s1, e1) = detail(b, box), detail(a, box)
                    kept.append(min(s1 / max(s0, 1e-3), e1 / max(e0, 1e-3)))
                if kept:
                    row[who + "_contrast_kept_percent"] = [round(100 * min(kept)), round(100 * sum(kept) / len(kept))]
            out["fog_%s_%d" % (zoom, n)] = row
            print("fog", zoom, n, row)
            w = 330 if zoom == "usual" else 200
            crops.append([q.crop((800 - w, 450 - w // 2, 800 + w, 450 + w // 2)).resize((660, 330)) for q in (a, b)])
    if crops:
        sheet = Image.new("RGB", (1320, 330 * len(crops)))
        for r, (a, b) in enumerate(crops):
            sheet.paste(a, (0, 330 * r))
            sheet.paste(b, (660, 330 * r))
        ImageDraw.Draw(sheet).text((8, 6), "left with fog, right without", fill=(255, 255, 0))
        sheet.save(T + "fog.jpg", quality=90)


taken = R.get("taken", {})
pairs(sorted({n[:-2] for n in taken if n.startswith("view_")}), "views")
pairs(sorted({n[:-2] for n in taken if n.startswith("near_")}), "near")
fog()
json.dump(out, open(T + "result_pictures.json", "w"), indent=1)
