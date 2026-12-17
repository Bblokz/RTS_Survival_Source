"""Draft A as production masks (owner's pick 2026-12-17: "Go with A but keep the stars red"): the existing red paint
takes the team colour; red stars (insignia), bare metal (metallic > 0.5) and everything else keep their look.
Works at each diffuse's own resolution, writes masks/T_<Aircraft>_TeamMask.png (8-bit grey, 1 = team colour) at most
2048 px, and previews/<Aircraft>.png (stock with a blue team colour through the mask, for render_sheet.py).
The Il-2 is left out: its only red is the stars."""
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage
from scipy.spatial import ConvexHull

import aircraft as ac

OUT = ac.WORK + "/masks"
PREVIEW = ac.WORK + "/mask_preview"
TEAM = np.array([0.12, 0.32, 0.95])
MAX_SIZE = 2048
AIRCRAFT = ["Su2", "Yak3", "MiG21", "Po2", "Pe2", "Pe8"]
# red paint in sRGB: red clearly above green and blue, and saturated
RED_G, RED_B, RED_CHROMA = 1.8, 1.6, 0.12


def red_key(d):
    chroma = d.max(2) - d.min(2)
    return (d[..., 0] > d[..., 1] * RED_G) & (d[..., 0] > d[..., 2] * RED_B) & (chroma > RED_CHROMA)


def star_mask(red, scale):
    """Red components shaped like a star: low solidity (area / convex hull) and not a large band."""
    lab, n = ndimage.label(ndimage.binary_closing(red, iterations=max(1, int(2 * scale))))
    out = np.zeros_like(red)
    total = red.size
    found = []
    for i, sl in enumerate(ndimage.find_objects(lab), 1):
        comp = lab[sl] == i
        area = comp.sum()
        if area < 150 * scale * scale or area > 0.004 * total:
            continue
        ys, xs = np.nonzero(comp)
        try:
            solidity = area / ConvexHull(np.stack([xs, ys], 1)).volume
        except Exception:
            continue
        if solidity < 0.72:
            out[sl] |= comp
            found.append((int(area), round(float(solidity), 2)))
    return ndimage.binary_dilation(out, iterations=max(2, int(3 * scale))), found


def markings(red, scale, edge):
    """Small red components (lettering, numbers; the Pe-8 slogan) are markings: they keep their red so text is never
    half red, half team colour. Measured after a closing, so a chipped band stays one big component."""
    lab, n = ndimage.label(ndimage.binary_closing(red, iterations=max(1, int(2 * scale))))
    sizes = ndimage.sum(np.ones_like(lab), lab, np.arange(n + 1))
    small = (sizes < 0.0012 * red.size)
    # a band piece on a narrow UV island runs into the island edge (the seam); lettering sits inside the paint
    touches = np.bincount(lab[edge].ravel(), minlength=n + 1) > 0
    small &= ~touches
    small[0] = False
    return ndimage.binary_dilation(small[lab], iterations=max(2, int(3 * scale))), int(small.sum())


def fill_seams(red, scale):
    """Panel lines and rivets inside a red band are darker and fail the key: small non-red holes inside the paint
    (closing gaps, enclosed specks) are filled so the band takes the colour evenly; the overlay keeps their darkness."""
    closed = ndimage.binary_closing(red, iterations=max(1, int(2 * scale)))
    holes, n = ndimage.label(~closed)
    sizes = ndimage.sum(np.ones_like(holes), holes, np.arange(n + 1))
    small = sizes < 60 * scale * scale
    small[0] = False
    return closed | small[holes]


def overlay(base, team, weight, lift=0.25):
    lum = base @ np.array([0.299, 0.587, 0.114])
    a = (lum * (1 - lift) + 0.5 * lift)[..., None]
    t = team[None, None, :]
    ov = np.where(a < 0.5, 2 * a * t, 1 - 2 * (1 - a) * (1 - t))
    return base * (1 - weight[..., None]) + ov * weight[..., None]


def build(name):
    mesh, dif, nor, pbr, order, mat = ac.FRAMES[name]
    d = ac.tex(dif)
    h, w = d.shape[:2]
    scale = w / 2048.0
    red = red_key(d)
    stars, found = star_mask(red, scale)
    used = np.load(os.path.join(ac.tw.folder(name), "maps.npz"))["used"]
    used = np.asarray(Image.fromarray(used.astype(np.uint8) * 255).resize((w, h), Image.NEAREST)) > 127
    edge = ndimage.binary_dilation(~used, iterations=max(2, int(4 * scale)))
    marks, mark_count = markings(red, scale, edge)
    paint = fill_seams(red, scale)
    bare = np.zeros((h, w), bool)
    if pbr and name != "Pe8":  # the Pe-8's metallic texture is a panel-line map, not bare metal
        p = ac.tex(pbr, "RGBA")
        if p.shape[:2] != (h, w):
            p = np.asarray(Image.fromarray((p * 255).astype(np.uint8)).resize((w, h), Image.BILINEAR)) / 255.0
        bare = p[..., order[0]] > 0.5
    mask = (paint & ~stars & ~marks & ~bare).astype(np.float32)
    # power of two, so the mask gets compressed and mipped (the Pe-2 / Pe-8 diffuses are 1254 px)
    size = min(MAX_SIZE, 1 << int(np.floor(np.log2(w))))
    os.makedirs(OUT, exist_ok=True)
    img = Image.fromarray((mask * 255).astype(np.uint8), "L")
    if size != w:
        img = img.resize((size, size), Image.BOX)
    path = OUT + "/T_%s_TeamMask.png" % name
    img.save(path)
    # preview: what the shader does, with the mask as the engine samples it (bilinear back to the diffuse size)
    m = np.asarray(img.resize((w, h), Image.BILINEAR)).astype(np.float32) / 255.0
    os.makedirs(PREVIEW, exist_ok=True)
    prev = overlay(d, TEAM, m * 0.95)
    Image.fromarray((np.clip(prev, 0, 1) * 255).astype(np.uint8)).resize((2048, 2048), Image.LANCZOS).save(
        PREVIEW + "/%s.png" % name)
    print("%-6s %dpx red %.3f filled %.3f stars %d markings %d (%.4f) -> mask %.3f" % (
        name, size, red.mean(), paint.mean(), len(found), mark_count, (marks & red).mean(), mask.mean()))


def write_none():
    """4x4 black: the shared master's TeamMask default (a linear Masks texture, so the Masks sampler compiles)."""
    os.makedirs(OUT, exist_ok=True)
    Image.new("L", (4, 4), 0).save(OUT + "/T_TeamMask_None.png")


if __name__ == "__main__":
    write_none()
    for n in (sys.argv[1:] or AIRCRAFT):
        build(n)
