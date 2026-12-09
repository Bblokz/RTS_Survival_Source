"""Offline planning / review render for Field_DesertFelsentor round 6+: hillshade of a height raw, keep-out zones,
existing actors (pre_r6/dump_pre.json) and, if given, the round-6 data (r6/DFS_r6.json).

    python dfs_r6_plan.py [height.raw] [out.png] [--r6]
"""
import json
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

import dfs_r6_common as C


def hillshade(z, az=315.0, alt=40.0, exag=3.0):
    gy, gx = np.gradient(z * exag, C.Q)
    slope = np.pi / 2 - np.arctan(np.hypot(gx, gy))
    aspect = np.arctan2(-gx, gy)
    a, b = np.radians(az), np.radians(alt)
    return np.clip(np.sin(b) * np.sin(slope) + np.cos(b) * np.cos(slope) * np.cos(a - aspect), 0, 1)


def to_px(x, y, size):
    # image: top = +X (north), right = +Y (east); window = map bounds +-35000
    u = (y + 35000.0) / 70000.0 * size
    v = (35000.0 - x) / 70000.0 * size
    return u, v


def render(height_path, out, r6=False, size=1600, layers_base=None):
    z = C.load_height(height_path)
    hs = hillshade(z)
    # crop to the play area +-350 m: grid index of -35000 = (−35000+44100)/100 = 91
    i0, i1 = 91, 791
    hs = hs[i0:i1 + 1, i0:i1 + 1]
    zc = z[i0:i1 + 1, i0:i1 + 1]
    # array [j=y, i=x] -> image rows = -x, cols = y  => transpose then flip rows
    img = np.transpose(hs)[::-1, :]
    zimg = np.transpose(zc)[::-1, :]
    base = np.stack([img * 210 + 30] * 3, axis=-1)
    tint = np.clip((zimg - zimg.min()) / max(1.0, np.percentile(zimg, 99.5) - zimg.min()), 0, 1)
    base[..., 0] = base[..., 0] * (0.75 + 0.35 * tint)
    base[..., 2] = base[..., 2] * (0.95 - 0.35 * tint)
    if layers_base:
        sc = np.transpose(C.load_layer("ScorchConcrete", layers_base)[i0:i1 + 1, i0:i1 + 1])[::-1, :] / 255.0
        gr = np.transpose(C.load_layer("DesertGravel", layers_base)[i0:i1 + 1, i0:i1 + 1])[::-1, :] / 255.0
        base = base * (1 - 0.55 * sc[..., None]) + np.array([20, 20, 20]) * 0.55 * sc[..., None]
        base = base * (1 - 0.25 * gr[..., None]) + np.array([200, 200, 120]) * 0.25 * gr[..., None]
    im = Image.fromarray(np.clip(base, 0, 255).astype(np.uint8)).resize((size, size), Image.BILINEAR)
    dr = ImageDraw.Draw(im, "RGBA")
    lay = C.layout()
    for p in lay["paths"]:
        pts = [to_px(x, y, size) for x, y in p["points"]]
        col = (60, 60, 60, 255) if p["kind"] == "road" else (120, 90, 40, 200)
        dr.line(pts, fill=col, width=6 if p["kind"] == "road" else 2)
    for f in lay["features"]:
        x, y = f["points"][0]
        u, v = to_px(x, y, size)
        dr.ellipse([u - 5, v - 5, u + 5, v + 5], outline=(255, 0, 0, 255), width=2)
        dr.text((u + 6, v - 6), f["id"], fill=(120, 0, 0, 255))
    dump = json.load(open(C.PRE + "dump_pre.json"))
    for e in dump:
        if "ism" in e or not e["label"].startswith("DFS_"):
            continue
        u, v = to_px(e["loc"][0], e["loc"][1], size)
        col = (0, 120, 0, 200) if "Cact" in e["path"] or "Cactus" in e["label"] else (40, 40, 200, 200)
        dr.ellipse([u - 2, v - 2, u + 2, v + 2], fill=col)
    if r6:
        data = json.load(open(C.R6 + "DFS_r6.json"))
        for e in data["actors"]:
            u, v = to_px(e["x"], e["y"], size)
            k = e.get("kind", "")
            col = {"house": (255, 220, 0, 255), "city": (20, 20, 20, 255), "cactus": (0, 200, 0, 255),
                   "poi": (255, 0, 255, 255)}.get(k, (255, 128, 0, 255))
            r = 5 if k in ("house", "city", "poi") else 2
            dr.ellipse([u - r, v - r, u + r, v + r], fill=col)
        for zname, zone in data.get("zones", {}).items():
            u, v = to_px(zone["x"], zone["y"], size)
            dr.text((u + 8, v + 8), zname, fill=(0, 0, 0, 255))
    # grid every 50 m
    for g in range(-300, 301, 50):
        u, _ = to_px(0, g * 100, size)
        _, v = to_px(g * 100, 0, size)
        dr.line([(u, 0), (u, 8)], fill=(0, 0, 0, 255))
        dr.text((u + 2, 10), str(g), fill=(0, 0, 0, 255))
        dr.line([(0, v), (8, v)], fill=(0, 0, 0, 255))
        dr.text((10, v - 6), str(g), fill=(0, 0, 0, 255))
    im.save(out)
    print("wrote", out)


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    h = args[0] if args else C.PRE + "DF_height.raw"
    o = args[1] if len(args) > 1 else C.R6 + "plan_pre.png"
    render(h, o, r6="--r6" in sys.argv, layers_base=C.TERRAIN if "--r6" in sys.argv else C.PRE)
