"""Shared helpers for the infantry veterancy camo tool: the Pepel colours, 3D value noise, blends, leak-safe stamps
(a mark only lands on texels no other part of the mesh samples) and the Soviet star.

Copied from the 2026-12-16 Soviet camo scripts (Saved/T34RankCamo: sets.py, kit/vetcamo.py, b4/scripts/b4paint.py,
inf/scripts/infpaint.py) so this tool runs on its own; the numbers are unchanged, so the Mosin and hazmat textures
come out the same. Painting runs on twcamo canvases (Source/Tools/TeamWeaponCamo/twcamo.py, imported, not changed).
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "TeamWeaponCamo"))
import twcamo  # noqa: E402

PROJECT = os.path.abspath(os.path.join(HERE, "..", "..", "..")).replace("\\", "/")
WORK = PROJECT + "/Saved/InfantryVetCamo"
twcamo.ROOT = WORK + "/parts"

# Pepel palette (linear-ish sRGB 0..1), as the vehicle and team weapon camos use it
C = {
    "ash": np.array([0.44, 0.42, 0.38]),
    "char": np.array([0.18, 0.18, 0.14]),
    "amber": np.array([0.76, 0.43, 0.10]),
    "ember": np.array([0.93, 0.66, 0.22]),
    "gold": np.array([0.88, 0.68, 0.24]),
    "darkgold": np.array([0.50, 0.36, 0.10]),
    "red": np.array([0.60, 0.10, 0.07]),
    "black": np.array([0.075, 0.075, 0.07]),
    "white": np.array([0.86, 0.86, 0.83]),
}


def smoothstep(edge0, edge1, x):
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def mix(layer, colour, alpha):
    a = np.clip(alpha, 0, 1)[:, None]
    return layer * (1 - a) + colour * a


def noise3(P, cell_cm, seed, octaves=3, stretch=(1.0, 1.0, 1.0)):
    """Smooth 3D value noise in [0, 1] at the given points (cm); stretch > 1 makes features longer on that axis."""
    rng = np.random.default_rng(seed)
    Q = P / (cell_cm * np.asarray(stretch, np.float32))
    lo = Q.min(0) - 2
    total = np.zeros(len(P), np.float32)
    amp, wsum = 1.0, 0.0
    for octave in range(octaves):
        q = (Q - lo) * (2 ** octave)
        shape = np.ceil(q.max(0)).astype(int) + 4
        grid = rng.random(shape).astype(np.float32)
        total += amp * ndimage.map_coordinates(grid, q.T, order=3, mode="nearest")
        wsum += amp
        amp *= 0.5
    t = total / wsum
    lo_q, hi_q = np.percentile(t, [1, 99])
    return np.clip((t - lo_q) / (hi_q - lo_q), 0, 1)


def put(c, layer, image, centre, normal, up, width, height=None, max_offset=0.08, min_facing=0.6, mask=None):
    """Project an RGBA image onto the canvas texels near a plane (width, height in m). Returns texels changed."""
    height = height or width * image.size[1] / image.size[0]
    normal = np.asarray(normal, np.float64) / np.linalg.norm(normal)
    up = np.asarray(up, np.float64)
    up = up - normal * (up @ normal)
    up /= np.linalg.norm(up)
    right = np.cross(up, normal)
    rel = c.pos - np.asarray(centre)
    u = rel @ right / width + 0.5
    v = 0.5 - rel @ up / height
    hit = (u >= 0) & (u < 1) & (v >= 0) & (v < 1) & (np.abs(rel @ normal) < max_offset) & (c.nrm @ normal > min_facing)
    if mask is not None:
        hit &= mask
    px = np.asarray(image.convert("RGBA")).astype(np.float32) / 255.0
    ph, pw = px.shape[:2]
    sample = px[np.clip((v[hit] * ph).astype(int), 0, ph - 1), np.clip((u[hit] * pw).astype(int), 0, pw - 1)]
    a = sample[:, 3:4]
    layer[hit] = layer[hit] * (1 - a) + sample[:, :3] * a
    changed = np.zeros(c.count, bool)
    changed[np.flatnonzero(hit)[a[:, 0] > 0.02]] = True
    return changed


MARKS = {}  # (design, part) -> {name: (mask, intended)} for the leak report


def mark(design, c, layer, stamp, centre, normal, up, width_m, radius=None, name="mark", **kw):
    """Stamp where no other surface samples the texels; recorded for the leak report."""
    centre = np.asarray(centre, np.float64)
    radius = radius or width_m * 0.75
    intended = lambda p, ce=centre, r=radius: np.linalg.norm(p - ce, axis=1) < r  # noqa: E731
    clean = ~c.texels_seen_outside(intended)
    changed = put(c, layer, stamp, centre, normal, up, width_m, mask=clean, **kw)
    MARKS.setdefault((design, c.weapon), {})["%s@%s" % (name, np.round(centre, 2).tolist())] = (changed, intended)
    return changed


def star_image(px=512, fill="red", rim="gold", rim_frac=0.12, points=5):
    """A five-point star with a gold rim (PIL RGBA)."""
    img = Image.new("RGBA", (px, px), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    def pts(r_out, r_in):
        out = []
        for k in range(points * 2):
            a = -np.pi / 2 + k * np.pi / points
            r = r_out if k % 2 == 0 else r_in
            out.append((px / 2 + r * np.cos(a), px / 2 + r * np.sin(a)))
        return out

    def col(name):
        return tuple(int(x * 255 + 0.5) for x in C[name]) + (255,)
    if rim:
        d.polygon(pts(px * 0.49, px * 0.49 * 0.42), fill=col(rim))
    d.polygon(pts(px * 0.49 * (1 - rim_frac * 1.6), px * 0.49 * 0.42 * (1 - rim_frac * 1.6)), fill=col(fill))
    return img


def flames_low(Pk, seed, crest=60.0, amp=14.0, boots_top=36.0):
    """Worn amber flames up the lower legs (cm): a ragged crest with tongues, yellow core near the boots."""
    z = Pk[:, 2]
    crest_z = crest + (noise3(Pk, 22, 900 + seed, 2) - 0.5) * 2 * amp + (noise3(Pk, 6, 901 + seed, 1) - 0.5) * 5
    fl = smoothstep(crest_z + 2, crest_z - 2, z) * smoothstep(boots_top - 4, boots_top + 2, z)
    co = smoothstep(crest_z - 10, crest_z - 20, z) * fl
    return fl, co
