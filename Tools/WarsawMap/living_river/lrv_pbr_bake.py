"""T_WAR_LRV_Atlas_ORM (R AO, G roughness, B metallic, 1024), aligned to T_WAR_LRV_Atlas.
    python lrv_pbr_bake.py [out folder]   ->  Saved/Warsaw/living_river/textures/ (+ _view.jpg)
The regions come from lrv_textures.py itself: the same noise seeds give the same rust and peeled paint.
M_WAR_LivingRiver brightens the base colour where metallic is above 0.5."""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lrv_textures as T      # noqa: E402

N, noise, ramp = T.N, T.noise, T.ramp
YY, XX = np.mgrid[0:N, 0:N]


class Region:
    def __init__(self, rough, metal=0.0):
        self.r, self.m, self.ao = np.full((N, N), float(rough)), np.full((N, N), float(metal)), np.ones((N, N))
        self.glass = np.zeros((N, N))

    def put(self, mask, rough=None, metal=None):
        mask = np.clip(np.asarray(mask, float), 0, 1)
        if rough is not None:
            self.r = self.r * (1 - mask) + rough * mask
        if metal is not None:
            self.m = self.m * (1 - mask) + metal * mask


def rusted(seed, amount, paint=0.45, metal=0.0):
    """The patches of lrv_textures.rusted(); its pale rim around the rust is bare steel."""
    reg, edge = Region(paint, metal), 1 - amount
    r = ramp(noise(92, seed), edge, edge + 0.10)
    ring = ramp(noise(92, seed), edge - 0.03, edge) * (1 - r)
    reg.put(ring * ramp(noise(24, seed + 61), 0.40, 0.56), 0.36, 0.9)
    reg.put(r, 0.88, 0.08)
    reg.put(ramp(noise(40, seed + 9), 0.5, 0.66) * r, 0.94, 0.0)
    dust(reg, seed + 23, 0.7)
    return reg


def dust(reg, seed, strength=0.8):
    d = ramp(noise(100, seed), 0.5, 0.75) * strength
    reg.put(d * 0.7, 0.92)
    reg.m *= 1 - ramp(d, 0.30, 0.45)


def boards(count, seed, gap=0.05, nails=True, rough=0.80):
    reg = Region(rough)
    rng = np.random.default_rng(seed)
    x = np.arange(N) / N * count
    reg.r += (rng.uniform(-0.06, 0.06, count + 1)[x.astype(int)])[None, :]
    g = np.asarray(Image.fromarray((np.random.default_rng(seed).random((6, N)) * 255).astype("uint8")).resize((N, N), Image.BICUBIC)) / 255.0
    reg.r += (g - 0.5) * 0.16
    f = x % 1.0
    g_mask = np.repeat(((f < gap) | (f > 1 - gap))[None, :], N, 0).astype(float)
    reg.put(g_mask, 0.96)
    reg.ao = 1 - 0.35 * g_mask
    if nails:
        img = Image.new("L", (N, N), 0)
        d = ImageDraw.Draw(img)
        for k in range(count):
            for y in (30, 250, 470):
                for s in (0.28, 0.72):
                    px = (k + s) * N / count
                    d.ellipse((px - 4, y - 4, px + 4, y + 4), fill=255)
        reg.put(np.asarray(img) / 255.0, 0.55, 0.0)      # nail heads: old iron, not bare metal
    return reg


# order of T.SWATCHES: (roughness, metallic). "copper" is the green patina of the roofs, "iron" dark old iron
SWATCH = dict(soot=(0.90, 0), rope=(0.95, 0), iron=(0.55, 0), tar=(0.45, 0), white=(0.50, 0), red=(0.48, 0), blue=(0.48, 0), yellow=(0.48, 0),
              copper=(0.74, 0), brass=(0.36, 0.9), rubber=(0.85, 0), chaff=(0.95, 0), flower=(0.90, 0), green=(0.52, 0), glassred=(0.18, 0), bone=(0.70, 0))


def cell(k, name):
    if name == "rust":
        reg = rusted(11, 0.55, 0.55)
    elif name == "steel":
        reg = rusted(21, 0.40, 0.42)
    elif name == "planks":
        reg = boards(5, 31)
    elif name == "timber":
        reg = boards(2, 41, 0.02, False, 0.82)
    elif name == "stripe":      # painted bathing-cabin boards, peeled to grey wood
        reg = boards(8, 61, 0.03, False, 0.52); reg.put(ramp(noise(70, 66), 0.60, 0.66), 0.90); dust(reg, 67, 0.5)
    elif name == "gauge":
        reg = Region(0.28); p = ramp(noise(70, 73), 0.64, 0.70)
        reg.put(ramp(noise(70, 73), 0.61, 0.64) * (1 - p), 0.36, 0.85); reg.put(p, 0.90, 0.08); dust(reg, 77, 0.5)
    elif name == "buoy":
        a, b = rusted(81, 0.34, 0.40), rusted(83, 0.34, 0.45)
        band = ((np.arange(N) / N * 4).astype(int) % 2)[:, None]
        reg = Region(0.4); reg.r, reg.m = np.where(band == 0, a.r, b.r), np.where(band == 0, a.m, b.m)
    elif name == "signal":
        reg, white = rusted(91, 0.20, 0.32), rusted(93, 0.20, 0.34)
        s = slice(int(N * .40), int(N * .60)); reg.r[s], reg.m[s] = white.r[s], white.m[s]
    elif name == "brick":
        reg = Region(0.85)
        row = YY // 32; xx = XX + (row % 2) * 32
        joint = (((YY % 32) < 4) | ((xx % 64) < 4)).astype(float)
        reg.r += np.random.default_rng(101).uniform(-0.08, 0.08, (17, 10))[row, xx // 64]
        reg.put(joint, 0.96); reg.ao = 1 - 0.3 * joint; reg.put(ramp(noise(150, 102), 0.52, 0.56), 0.92)
        reg.ao = 1 - (1 - reg.ao) * (1 - ramp(noise(150, 102), 0.52, 0.56))
    elif name == "icon":        # painted niche with a gilded ring and rays
        reg = Region(0.55); img = Image.new("L", (N, N), 0); d = ImageDraw.Draw(img)
        for i in range(12):
            a = math.radians(180 + 15 * i)
            d.line((256 + 86 * math.cos(a), 160 + 86 * math.sin(a), 256 + 118 * math.cos(a), 160 + 118 * math.sin(a)), fill=255, width=7)
        d.ellipse((182, 86, 330, 234), outline=255, width=10)
        d.polygon([(256, 96), (330, 200), (370, 500), (142, 500), (182, 200)], fill=0)
        reg.put(np.asarray(img) / 255.0, 0.36, 0.85); dust(reg, 114, 0.4)
    elif name == "swatch":
        reg = Region(0.8)
        for i, key in enumerate(T.SWATCHES):
            y, x = divmod(i, 4); reg.glass[y * 128:(y + 1) * 128, x * 128:(x + 1) * 128] = key == "glassred"; reg.r[y * 128:(y + 1) * 128, x * 128:(x + 1) * 128], reg.m[y * 128:(y + 1) * 128, x * 128:(x + 1) * 128] = SWATCH[key]
    elif name == "wagon":       # painted boards run across, rust bleeding through
        b = boards(6, 141, 0.03, False, 0.62); reg = Region(0.6); reg.r, reg.ao = b.r.T.copy(), b.ao.T.copy()
        p = ramp(noise(90, 143), 0.52, 0.62); reg.put(p, 0.88, 0.1); dust(reg, 147, 0.6)
    elif name == "grain":
        reg = Region(0.92); reg.r += (noise(12, 133) - 0.5) * 0.12
    else:                       # tarp and other cloth
        reg = Region(0.94); reg.r += (noise(80, 400 + k) - 0.5) * 0.08
    if name == "swatch":
        reg.r += (noise(60, 121) - 0.5) * 0.14
    else:
        reg.r += (noise(180, 500 + k) - 0.5) * 0.16 + (noise(24, 600 + k) - 0.5) * 0.06
    return reg


def finish(reg):
    """Metal or not (the atlas metals are dark: in between they only lose colour), and no wet look except on glass."""
    t = ramp(reg.m, 0.40, 0.50)
    m = np.minimum(reg.m, 0.1) * (1 - t) + np.maximum(reg.m, 0.8) * t
    r = np.where(reg.r < 0.48, 0.48 - (0.48 - reg.r) * 0.4, reg.r)
    r = np.where(reg.glass > 0.5, reg.r, r)
    return np.clip(r, 0.05, 1), np.clip(m, 0, 1)


def stats(name, rgb):
    r, m = rgb[..., 1], rgb[..., 2]
    print("%-9s rough %.2f +- %.3f  p5 %.2f  metal %.2f  in-between %.1f%%" % (name, r.mean(), r.std(), np.percentile(r, 5), m.mean(), 100 * ((m > 0.15) & (m < 0.7)).mean()))


def main():
    orm = np.zeros((N * 4, N * 4, 3))
    for k, name in enumerate(T.CELLS):
        y, x = divmod(k, 4)
        if name == "banner":
            reg = Region(0.94); reg.r += (noise(80, 455) - 0.5) * 0.08
            reg_full = np.dstack([reg.ao, reg.r, reg.m])
            orm[y * N:(y + 1) * N, x * N:(x + 1) * N] = reg_full
            orm[(y + 1) * N:(y + 2) * N, x * N:(x + 1) * N] = reg_full[::-1]
        elif name != "banner2":
            reg = cell(k, name)
            orm[y * N:(y + 1) * N, x * N:(x + 1) * N] = np.dstack([reg.ao, *finish(reg)])
        else:
            continue
        stats(name, orm[y * N:(y + 1) * N, x * N:(x + 1) * N])
    out = (sys.argv[1] + "/") if len(sys.argv) > 1 else T.OUT
    img = Image.fromarray((np.clip(orm, 0, 1) * 255 + 0.5).astype("uint8"), "RGB").resize((1024, 1024), Image.LANCZOS)
    img.save(out + "T_WAR_LRV_Atlas_ORM.png")
    img.save(out + "T_WAR_LRV_Atlas_ORM_view.jpg", quality=90)
    print("wrote", out)


if __name__ == "__main__":
    main()
