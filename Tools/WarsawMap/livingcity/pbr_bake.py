"""T_WAR_LCT_Atlas_ORM (R AO, G roughness, B metallic) and T_WAR_LCT_Atlas_N (DirectX), aligned to T_WAR_LCT_Atlas.
    python pbr_bake.py [out folder]   ->  Saved/Warsaw/livingcity/textures/ (+ _view.jpg)
The regions come from textures.py itself: the same noise seeds give the same rust, chips, verdigris and windows.
M_WAR_LCT_Shader brightens the base colour where metallic is above 0.5 (atlas metals are too dark to reflect)."""
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import textures as T      # noqa: E402

N, X, Y = T.N, T.X, T.Y
noise, ramp, img_noise = T.noise, T.ramp, T.img_noise


def blur(a, r):
    return np.asarray(Image.fromarray((np.clip(a, 0, 1) * 255).astype("uint8")).filter(ImageFilter.GaussianBlur(r))) / 255.0


class Region:
    """Roughness / metallic / height of one cell, built up in layers."""

    def __init__(self, rough, metal=0.0):
        self.r, self.m = np.full((N, N), float(rough)), np.full((N, N), float(metal))
        self.h, self.ao, self.glass = np.zeros((N, N)), np.ones((N, N)), np.zeros((N, N))

    def put(self, mask, rough=None, metal=None, height=0.0):
        mask = np.clip(np.asarray(mask, float), 0, 1)
        if rough is not None:
            self.r = self.r * (1 - mask) + rough * mask
        if metal is not None:
            self.m = self.m * (1 - mask) + metal * mask
        self.h = self.h + height * mask


def rust(reg, seed, amount, chips=True):
    """The patches of textures.rusted(); a thin ring of bare steel where the paint has just come off."""
    edge = 1 - amount
    r = ramp(noise(46, seed), edge, edge + 0.10)
    if chips:
        ring = ramp(noise(46, seed), edge - 0.035, edge - 0.005) * (1 - ramp(noise(46, seed), edge, edge + 0.03))
        reg.put(ring * ramp(noise(14, seed + 61), 0.42, 0.58), 0.36, 0.9)
    reg.put(r, 0.88, 0.08, 0.35)
    reg.put(ramp(noise(24, seed + 9), 0.56, 0.7) * r, 0.94, 0.0, 0.3)
    reg.h += (noise(6, seed + 62) - 0.5) * 0.5 * r
    return r


def dust(reg, seed, strength=0.8):
    d = ramp(noise(50, seed), 0.5, 0.75) * strength
    reg.put(d * 0.7, 0.92)
    reg.m *= 1 - ramp(d, 0.30, 0.45)


def scratches(reg, seed, mask, count=26):
    rng = np.random.default_rng(seed)

    def art(d):
        for _ in range(count):
            x, y = rng.uniform(0, N * 4, 2)
            a, length = rng.uniform(-0.5, 0.5) + 0.3, rng.uniform(30, 160)
            d.line((x, y, x + length * np.cos(a), y + length * np.sin(a)), fill=int(rng.uniform(150, 255)), width=int(rng.integers(5, 10)))
    s = T.mask(art) * mask
    reg.put(s, 0.38, 0.85, -0.12)


def grain(seed, cols=10, rows=N):
    g = img_noise((rows, cols), seed)
    return g


def cell(k, name):
    if name in ("rust", "steel", "tin"):
        seed, amount = {"rust": (11, 0.55), "steel": (31, 0.34), "tin": (241, 0.22)}[name]
        reg = Region(*{"rust": (0.55, 0.0), "steel": (0.46, 0.0), "tin": (0.44, 0.75)}[name])
        r = rust(reg, seed, amount, chips=name != "tin")
        dust(reg, seed + 23, 0.7)
        if name != "rust":
            scratches(reg, seed + 63, 1 - r)
    elif name == "tramroof":
        reg = Region(0.52); r = rust(reg, 181, 0.3); dust(reg, 204)
        seam = (np.abs((X * 8) % 1 - 0.5) > 0.46).astype(float); reg.put(seam, height=0.8); scratches(reg, 182, np.maximum(seam * 0.8, 0.25) * (1 - r), 40)
    elif name == "wood":
        reg = Region(0.80); g = grain(221); reg.r += (g - 0.5) * 0.22; reg.h = g * 0.3 + noise(30, 223) * 0.2; dust(reg, 225, 0.6)
    elif name == "brick":
        reg = Region(0.84)
        row = np.floor(Y * 16); off = (row % 2) * 0.5; col = np.floor(X * 8 + off)
        joint = ((np.abs((Y * 16) % 1 - 0.5) > 0.42) | (np.abs((X * 8 + off) % 1 - 0.5) > 0.45)).astype(float)
        tone = np.random.default_rng(5).random((17, 10))[row.astype(int), col.astype(int)]
        reg.r += (tone - 0.5) * 0.18; reg.put(joint, 0.96, height=-0.8); reg.h += noise(10, 42) * 0.3; reg.ao = 1 - 0.3 * joint
    elif name == "swatch":
        # order of T.SWATCHES: (roughness, metallic)
        values = dict(ivory=(0.38, 0), red=(0.45, 0), gold=(0.36, 0.85), black=(0.48, 0), rubber=(0.85, 0), leather=(0.62, 0), blue=(0.45, 0), white=(0.42, 0),
                      pigeon=(0.82, 0), pigeon_neck=(0.55, 0), pigeon_dark=(0.82, 0), pigeon_pale=(0.82, 0), beak=(0.5, 0), earth=(0.96, 0), stem=(0.88, 0), rope=(0.95, 0))
        reg = Region(0.8)
        for i, key in enumerate(T.SWATCHES):
            y, x = divmod(i, 4); reg.r[y * 64:(y + 1) * 64, x * 64:(x + 1) * 64], reg.m[y * 64:(y + 1) * 64, x * 64:(x + 1) * 64] = values[key]
    elif name == "brass":
        reg = Region(0.34, 0.9); t = ramp(noise(40, 71), 0.45, 0.62); reg.put(t * 0.85, 0.72, 0.25, 0.2); dust(reg, 75, 0.5); reg.h += noise(8, 76) * 0.12
    elif name == "copper":
        reg = Region(0.40, 0.85); v = ramp(noise(56, 271), 0.42, 0.58); reg.put(v, 0.80, 0.08, 0.3); dust(reg, 275, 0.4)
    elif name == "plaster":
        reg = Region(0.90); p = ramp(noise(60, 62), 0.60, 0.64); reg.put(p, 0.84, height=-0.6); reg.h += noise(8, 63) * 0.2
    elif name == "enamel":
        reg = Region(0.30); p = ramp(noise(34, 82), 0.64, 0.68)
        reg.put(ramp(noise(34, 82), 0.605, 0.64) * (1 - p) * ramp(noise(12, 83), 0.4, 0.6), 0.36, 0.9, -0.2); reg.put(p, 0.88, 0.08, -0.45); dust(reg, 104, 0.5)
    elif name == "tram":
        reg = Region(0.42); reg.r += (noise(70, 175) - 0.5) * 0.22
        belt = (np.abs(Y - 0.53) < 0.014).astype(float); reg.put(belt, 0.38, 0.85, 0.5); dust(reg, 174, 0.7)
        r = T.ramp(noise(46, 172), 0.70, 0.78); reg.put(r, 0.90, 0.08, 0.3)
        win = ((Y > 0.10) & (Y < 0.45) & (np.abs((X * 5) % 1 - 0.5) < 0.36)).astype(float); reg.put(win, 0.16, 0.0); reg.h -= win * 0.8
        reg.put(win * (noise(30, 173) > 0.60), 0.55)
        reg.glass = win * (noise(30, 173) <= 0.60)
        reg.put(ramp(X + 0.5 * noise(40, 174), 0.95, 1.2), 0.90, 0.0)
    elif name in ("dial", "gauge"):
        reg = Region(0.26 if name == "gauge" else 0.30); reg.r += (noise(60, 192) - 0.5) * 0.14
        rad = np.hypot(X * N - 128, Y * N - 128)
        rim = ((rad > 108) & (rad < 123)) if name == "gauge" else ((rad > 118) & (rad < 126))
        reg.put(rim.astype(float), 0.36 if name == "gauge" else 0.42, 0.85 if name == "gauge" else 0.0, 0.7); dust(reg, 194 if name == "dial" else 294, 0.5)
    elif name == "keys":
        reg = Region(0.36); gap = (np.abs((X * 14) % 1 - 0.5) > 0.45).astype(float); black = ((np.abs((X * 14 + 0.5) % 1 - 0.5) < 0.28) & (Y < 0.6) & np.isin(np.floor(X * 14 + 0.5).astype(int) % 7, (1, 2, 4, 5, 6))).astype(float)
        reg.put(gap, 0.85, height=-0.8); reg.put(black, 0.28, height=0.8); dust(reg, 305, 0.6)
    elif name == "notice":
        reg = Region(0.40); reg.r += (noise(70, 252) - 0.5) * 0.20; dust(reg, 254, 0.6); scratches(reg, 255, ramp(noise(30, 256), 0.5, 0.65), 18)
    elif name == "glass":
        reg = Region(0.14); reg.r += (noise(70, 281) - 0.5) * 0.14; reg.glass[:] = 1
    elif name == "stone":
        reg = Region(0.88); g = noise(20, 312); reg.r += (g - 0.5) * 0.2; reg.h = g * 0.7; dust(reg, 314, 0.5)
    elif name == "soot":
        reg = Region(0.78); reg.r += (noise(60, 322) - 0.5) * 0.3
    else:       # cloth, paper, leaves, straw, plants
        reg = Region(0.93); reg.r += (noise(40, 400 + k) - 0.5) * 0.08
    if name not in ("swatch",):
        reg.r += (noise(90, 500 + k) - 0.5) * 0.16 * (name not in ("glass",)) + (noise(12, 600 + k) - 0.5) * 0.07
    else:
        reg.r += (noise(30, 241) - 0.5) * 0.14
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


def normal(h, strength=3.5):
    p = np.pad(h, 1, mode="edge"); h = sum(p[i:i + N, j:j + N] for i in range(3) for j in range(3)) / 9      # per cell: no bleeding into the neighbour
    gy, gx = np.gradient(h)
    n = np.dstack([-gx * strength, -gy * strength, np.ones_like(h)])
    return n / np.linalg.norm(n, axis=2, keepdims=True)


def main():
    orm = np.zeros((N * T.ROWS, N * T.COLS, 3)); nrm = np.zeros_like(orm)
    for k, name in enumerate(T.CELLS):
        reg = cell(k, name); y, x = divmod(k, T.COLS); s = (slice(y * N, (y + 1) * N), slice(x * N, (x + 1) * N))
        orm[s] = np.dstack([reg.ao, *finish(reg)]); nrm[s] = normal(reg.h) * 0.5 + 0.5
        stats(name, orm[s])
    out = (sys.argv[1] + "/") if len(sys.argv) > 1 else T.OUT
    for name, a in (("T_WAR_LCT_Atlas_ORM", orm), ("T_WAR_LCT_Atlas_N", nrm)):
        img = Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype("uint8"), "RGB"); img.save(out + name + ".png")
        img.resize((1600, 800)).save(out + name + "_view.jpg", quality=90)
    print("wrote", out)


if __name__ == "__main__":
    main()
