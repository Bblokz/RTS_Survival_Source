"""Finds the places in each Haussmann ruin where a fire can sit, from the triangles written by atmo_dump.py.  Runs outside the editor.
A ruin is drawn flat from the front (+X, street side), 5 cm per pixel, keeping how far forward the wall stands.  A window is a hole in that
wall with stone on both sides and under it.  From above the same is done for the heights: burnt floors, roofs and heap tops.
Writes Saved/Paris/atmo/mounts.json (local cm of the mesh) and a picture of every piece in Saved/Paris/atmo/mounts/."""
import json
import os

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/"
PX = 5.0


def raster(tri, u, v, w, lo, size):
    """Largest w over the (u, v) grid. tri: (n, 3, 3)."""
    img = np.full(size, -np.inf)
    for t in tri:
        a, b, c = t[:, [u, v]]
        det = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(det) < 1e-3:
            continue
        i0, j0 = np.maximum(np.floor((t[:, [u, v]].min(0) - lo) / PX).astype(int), 0)
        i1, j1 = np.minimum(np.ceil((t[:, [u, v]].max(0) - lo) / PX).astype(int) + 1, size)
        if i1 <= i0 or j1 <= j0:
            continue
        U, V = np.meshgrid(lo[0] + (np.arange(i0, i1) + 0.5) * PX, lo[1] + (np.arange(j0, j1) + 0.5) * PX, indexing="ij")
        k = ((b[1] - c[1]) * (U - c[0]) + (c[0] - b[0]) * (V - c[1])) / det
        m = ((c[1] - a[1]) * (U - c[0]) + (a[0] - c[0]) * (V - c[1])) / det
        inside = (k >= -1e-6) & (m >= -1e-6) & (k + m <= 1 + 1e-6)
        W = k * t[0, w] + m * t[1, w] + (1 - k - m) * t[2, w]
        part = img[i0:i1, j0:j1]
        part[inside] = np.maximum(part[inside], W[inside])
    return img


def analyse(name, sections):
    tri = np.concatenate([np.array(s["v"])[np.array(s["t"]).reshape(-1, 3)] for s in sections if s["t"]])
    low, high = tri.reshape(-1, 3).min(0), tri.reshape(-1, 3).max(0)
    result = dict(low=[round(float(x)) for x in low], high=[round(float(x)) for x in high], windows=[], tops=[])
    for side, flip in (("+X", 1), ("-X", -1)):
        t = tri.copy()
        if flip < 0:
            t[:, :, 0] *= -1
            t[:, :, 1] *= -1
        lo = np.array([t[:, :, 1].min(), 0.0]) - 40.0
        size = np.ceil((np.array([t[:, :, 1].max(), high[2]]) + 40.0 - lo) / PX).astype(int)
        front = raster(t, 1, 2, 0, lo, size)
        solid = front > -1e9
        # the plane of the wall per row and place: the forward surface in a wide neighbourhood (balconies and cornices cut off by a percentile)
        plane = np.nanpercentile(np.where(solid, front, np.nan)[solid], 60) if solid.any() else 0
        near = ndimage.percentile_filter(np.where(solid, front, plane - 400), 70, size=(61, 41))
        hole = (~solid) | (front < near - 70.0)
        hole = ndimage.binary_opening(hole, np.ones((9, 9)))
        lab, n = ndimage.label(hole)
        for k, sl in enumerate(ndimage.find_objects(lab)):
            w, h = (sl[0].stop - sl[0].start) * PX, (sl[1].stop - sl[1].start) * PX
            area = (lab[sl] == k + 1).mean()
            y0, z0 = lo[0] + sl[0].start * PX, lo[1] + sl[1].start * PX
            if not (70 <= w <= 420 and 90 <= h <= 420 and area > 0.7):
                continue
            i0, i1, j0, j1 = sl[0].start, sl[0].stop, sl[1].start, sl[1].stop
            left, right = solid[max(i0 - 8, 0):i0, j0:j1], solid[i1:i1 + 8, j0:j1]
            under, over = solid[i0:i1, max(j0 - 6, 0):j0], solid[i0:i1, j1:j1 + 8]
            if min(left.size, right.size) == 0 or left.mean() < 0.6 or right.mean() < 0.6:
                continue
            wall = np.concatenate([front[max(i0 - 8, 0):i0, j0:j1][left], front[i1:i1 + 8, j0:j1][right]])
            x = float(np.median(wall))
            row = dict(side=side, x=round(x * flip), y=round((y0 + w / 2) * flip), sill=round(z0), w=round(w), h=round(h), over=round(float(over.mean()) if over.size else 0.0, 2),
                       under=round(float(under.mean()) if under.size else 0.0, 2), deep=round(float(near[sl].mean() - np.where(solid[sl], front[sl], near[sl] - 400).mean())))
            result["windows"].append(row)
        if side == "+X":
            # the broken top of the street wall: height and forward place every 50 cm
            result["crest"] = []
            for i in range(10, size[0] - 10, 10):
                rows = np.where(solid[i - 4:i + 5].all(0) & (np.abs(front[i] - plane) < 90))[0]
                if len(rows):
                    result["crest"].append([round(lo[0] + i * PX), round(lo[1] + rows[-1] * PX), round(float(front[i, rows[-1]]))])
            shade = np.where(solid, np.clip((front - near.min()) / 700.0 * 200 + 55, 30, 255), 0).astype(np.uint8)
            pic = Image.fromarray(np.rot90(shade)).convert("RGB")
            d = ImageDraw.Draw(pic)
            for q, r in enumerate(result["windows"]):
                x0 = (r["y"] - r["w"] / 2 - lo[0]) / PX
                z1 = size[1] - (r["sill"] - lo[1]) / PX
                d.rectangle([x0, z1 - r["h"] / PX, x0 + r["w"] / PX, z1], outline=(255, 120, 0))
                d.text((x0 + 2, z1 - r["h"] / PX), str(q), fill=(255, 220, 0))
    lo = low[:2] - 20.0
    size = np.ceil((high[:2] + 20.0 - lo) / PX).astype(int)
    top = raster(tri, 0, 1, 2, lo, size)
    # places on top: flat or sloping surfaces at least 1.2 m wide that see the sky: height, how level, how large
    smooth = ndimage.median_filter(np.where(top > -1e9, top, -500), 9)
    rough = ndimage.maximum_filter(smooth, 25) - ndimage.minimum_filter(smooth, 25)
    ok = (rough < 130) & (smooth > 40)
    lab, n = ndimage.label(ok)
    for k in range(1, n + 1):
        cells = np.argwhere(lab == k)
        if len(cells) < 250:
            continue
        c = cells[np.argmin(((cells - cells.mean(0)) ** 2).sum(1))]
        result["tops"].append(dict(x=round(float(lo[0] + c[0] * PX)), y=round(float(lo[1] + c[1] * PX)), z=round(float(smooth[tuple(c)])), m2=round(len(cells) * PX * PX / 1e4, 1),
                                   zlow=round(float(smooth[lab == k].min())), zhigh=round(float(smooth[lab == k].max()))))
    plan = np.clip(np.where(top > -1e9, top, 0) / max(high[2], 1) * 225 + 30, 0, 255) * (top > -1e9)
    plan = Image.fromarray(np.rot90(plan.astype(np.uint8))).convert("RGB")      # up = +Y, right = +X
    d = ImageDraw.Draw(plan)
    for q, r in enumerate(result["tops"]):
        d.text(((r["x"] - lo[0]) / PX, size[1] - (r["y"] - lo[1]) / PX), "%d:%d" % (q, r["z"]), fill=(255, 120, 0))
    sheet = Image.new("RGB", (pic.width + plan.width + 20, max(pic.height, plan.height) + 14), (40, 50, 70))
    sheet.paste(pic, (0, 14)), sheet.paste(plan, (pic.width + 20, 14))
    ImageDraw.Draw(sheet).text((2, 1), name, fill=(255, 255, 255))
    os.makedirs(OUT + "mounts", exist_ok=True)
    sheet.save(OUT + "mounts/%s.png" % name)
    return result


if __name__ == "__main__":
    meshes = json.load(open(OUT + "meshes.json"))
    table = {n: analyse(n, s) for n, s in meshes.items()}
    json.dump(table, open(OUT + "mounts.json", "w"), indent=0)
    for n, r in table.items():
        print(n, r["low"], r["high"], "windows", len([w for w in r["windows"] if w["side"] == "+X"]), "tops", [(t["z"], t["m2"]) for t in r["tops"]][:8])
    files = [Image.open(OUT + "mounts/%s.png" % n) for n in table]
    x = y = h = 0
    sheet = Image.new("RGB", (1900, 1900))
    for f in files:
        if x + f.width > 1900:
            x, y, h = 0, y + h + 6, 0
        sheet.paste(f, (x, y))
        x, h = x + f.width + 8, max(h, f.height)
    sheet.crop((0, 0, 1900, y + h)).save(OUT + "mounts/_all.png")
