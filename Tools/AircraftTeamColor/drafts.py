"""First procedural team colour drafts for the Soviet aircraft (offline preview of what a shader mask would do).
Writes drafts/<variant>/<Aircraft>.png (stock texture with the team colour applied through the mask, at the bake
resolution) and drafts/masks/<variant>/<Aircraft>.png.

Masks (all leave bare metal (metallic > 0.5) and panel-line cavities alone; the colour is a gamma-space overlay on the
paint's brightness, so wear, grime and panel shading stay, like MF_TeamColor_GreyGlaze / CamoSwap):
  A_red      existing red paint (chroma key) -> team colour; stars included
  B_panels   whole panels (cut along the normal-map panel lines) chosen by place on the airframe: engine cowl/nose,
             fin + rudder, wing tips; the existing red stays
  C_both     B plus the red bands; red stars stay red (insignia)
"""
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage
from scipy.spatial import ConvexHull

import aircraft as ac
import panels as pn

N = ac.tw.N
TEAM = np.array([0.12, 0.32, 0.95])  # test team colour (blue, far from the stock red)


def overlay(base, team, weight, lift=0.25):
    lum = base @ np.array([0.299, 0.587, 0.114])
    a = (lum * (1 - lift) + 0.5 * lift)[..., None]
    t = team[None, None, :]
    ov = np.where(a < 0.5, 2 * a * t, 1 - 2 * (1 - a) * (1 - t))
    return base * (1 - weight[..., None]) + ov * weight[..., None]


def red_key(d):
    chroma = d.max(2) - d.min(2)
    return (d[..., 0] > d[..., 1] * 1.8) & (d[..., 0] > d[..., 2] * 1.6) & (chroma > 0.12)


def stars(red, used):
    """red components that are star shaped (low solidity) and small"""
    lab, n = ndimage.label(ndimage.binary_closing(red, iterations=2))
    out = np.zeros_like(red)
    total = used.sum()
    for i, sl in enumerate(ndimage.find_objects(lab), 1):
        comp = lab[sl] == i
        area = comp.sum()
        if area < 150 or area > 0.02 * total:
            continue
        ys, xs = np.nonzero(comp)
        try:
            hull = ConvexHull(np.stack([xs, ys], 1)).volume
        except Exception:
            continue
        if area / hull < 0.72:
            out[sl] |= comp
    return ndimage.binary_dilation(out, iterations=3)


def regions(name, bake):
    used, pos, nrm = bake["used"], bake["pos"], bake["nrm"]
    P = pos[used]
    x0, x1 = np.percentile(P[:, 0], [0.5, 99.5])
    L = x1 - x0
    half = np.percentile(np.abs(P[:, 1]), 99.5)
    body = np.abs(P[:, 1]) < 0.08 * half
    zc = np.median(P[body, 2])
    ztop = np.percentile(P[:, 2], 99.5)
    x, y, z = pos[..., 0], np.abs(pos[..., 1]), pos[..., 2]
    nose = (x > x1 - 0.13 * L) & (y < 0.12 * half)
    fin = (x < x0 + 0.3 * L) & (z > zc + 0.15 * (ztop - zc)) & (np.abs(nrm[..., 1]) > 0.5) & (y < 0.15 * half)
    tips = y > 0.83 * half
    return {"nose": nose & used, "fin": fin & used, "tips": tips & used}


def panel_pick(labels, region, share=0.55):
    n = labels.max() + 1
    cnt = np.bincount(labels.ravel(), minlength=n).astype(np.float64)
    hit = np.bincount(labels.ravel(), weights=region.ravel().astype(np.float64), minlength=n)
    pick = (hit / np.maximum(cnt, 1)) >= share
    pick[0] = False
    return pick[labels]


def run(name):
    d, n, metal, ao, bake = pn.load(name)
    used = bake["used"]
    pz = np.load(os.path.join(ac.tw.folder(name), "panels.npz"))
    labels, lines = pz["labels"], pz["lines"]
    bare = metal > 0.5
    red = red_key(d) & used
    st = stars(red, used)
    reg = regions(name, bake)
    picked = np.zeros_like(used)
    for k, r in reg.items():
        picked |= panel_pick(labels, r, 0.4 if k == "fin" else 0.55)
    # glazing / dark frames: low-chroma dark texels never take the colour
    glass = (d.max(2) < 0.35) & ((d.max(2) - d.min(2)) < 0.08)
    if name in ("Pe2",):  # dark camo (Il-2) would read as glass; only the Pe-2 nose glazing needs it
        picked &= ~glass
    # soften: panel lines keep half the colour (cavity reads as a seam), metal none
    seam = np.where(lines, 0.5, 1.0)
    masks = {"A_red": red & ~bare,
             "B_panels": picked & ~bare,
             "C_both": (picked | (red & ~st)) & ~bare}
    for v, m in masks.items():
        w = ndimage.gaussian_filter(m.astype(np.float32), 0.8) * 0.95 * np.where(m, seam, 1.0)
        img = overlay(d, TEAM, w)
        for sub, im in (("drafts/" + v, img), ("drafts/masks/" + v, np.repeat(w[..., None], 3, 2))):
            os.makedirs(ac.WORK + "/" + sub, exist_ok=True)
            Image.fromarray((np.clip(im, 0, 1) * 255).astype(np.uint8)).save(ac.WORK + "/%s/%s.png" % (sub, name))
    print(name, "red %.3f stars %.3f panels %.3f (nose %.3f fin %.3f tips %.3f)" % (
        red[used].mean(), st[used].mean(), picked[used].mean(), reg["nose"][used].mean(), reg["fin"][used].mean(),
        reg["tips"][used].mean()))


if __name__ == "__main__":
    for name in (sys.argv[1:] or ac.FRAMES):
        run(name)
