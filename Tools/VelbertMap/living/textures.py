"""T_VEL_LIV_Atlas_BC / _N / _ORM (2048, 4 x 4 cells of 512; alpha of BC = cut-out), written to V:/RR_Velbert/living/textures/.
    python textures.py            then: python ../pbr_gate.py V:/RR_Velbert/living/textures/sets.json --sheet .../gate.jpg
Height first: every cell is built as layers (metal, primer, paint, rust, tar, moss) with a height each; colour, normal, roughness and metal all come from
the same layer masks, so a chip in the paint is also a step in the relief and a glint of steel. The cells are named in textures_layout.py."""
import json
import math

import numpy as np
from PIL import Image, ImageFilter

from textures_layout import CELLS

import os
OUT = os.environ.get("VEL_LIV_OUT", "V:/RR_Velbert/living/") + "textures/"      # a trial goes to living/r7/
N = 512
YY, XX = np.mgrid[0:N, 0:N] / N
LUM = np.array((0.3, 0.59, 0.11))


def noise(scale, seed, octaves=5, stretch=(1, 1)):
    """0..1, scale = size of the largest spots in pixels; stretch (x, y) makes them long."""
    rng, total, amp, norm = np.random.default_rng(seed), np.zeros((N, N)), 1.0, 0.0
    for o in range(octaves):
        kx, ky = (min(max(2, int(N / (scale * s) * 2 ** o) + 1), N) for s in stretch)
        img = Image.fromarray((rng.random((ky, kx)) * 255).astype("uint8")).resize((N, N), Image.BICUBIC)
        total += amp * np.asarray(img) / 255.0
        norm, amp = norm + amp, amp * 0.55
    return total / norm


def ramp(x, lo, hi):
    return np.clip((x - lo) / (hi - lo), 0, 1)


def blur(a, r):
    """Gaussian of radius r pixels, wrapping round the cell."""
    reach = max(1, int(math.ceil(3 * r)))
    weights = np.exp(-0.5 * (np.arange(-reach, reach + 1) / r) ** 2)
    weights /= weights.sum()
    for axis in (0, 1):
        a = sum(w * np.roll(a, k - reach, axis) for k, w in enumerate(weights))
    return a


class Cell:
    def __init__(self, colour, rough, metal=0.0, spread=0.12, seed=1):
        self.c = np.ones((N, N, 3)) * np.array(colour, float) / 255 * (1 - spread + 2 * spread * noise(60, seed))[..., None]
        self.r = np.full((N, N), float(rough)) + (noise(22, seed + 1) - 0.5) * 0.14
        self.m, self.h = np.full((N, N), float(metal)), (noise(26, seed + 2) - 0.5) * 0.6
        self.a, self.ao = np.ones((N, N)), np.ones((N, N))

    def layer(self, mask, colour=None, rough=None, metal=None, height=0.0, spread=0.12, seed=7):
        mask = np.clip(mask, 0, 1)
        if colour is not None:
            tone = np.array(colour, float) / 255 * (1 - spread + 2 * spread * noise(40, seed))[..., None]
            self.c = self.c * (1 - mask[..., None]) + tone * mask[..., None]
        if rough is not None:
            self.r = self.r * (1 - mask) + (rough + (noise(18, seed + 3) - 0.5) * 0.12) * mask
        if metal is not None:
            self.m = self.m * (1 - mask) + metal * mask
        self.h = self.h + height * mask
        return self

    def dark(self, mask, amount):
        self.c = self.c * (1 - amount * np.clip(mask, 0, 1))[..., None]
        return self

    def crevice(self, mask, depth, dark=0.75, ao=0.6):
        """A joint: deep, dark, rough."""
        self.h = self.h - depth * mask
        self.ao = self.ao * (1 - ao * mask)
        self.m = self.m * (1 - mask)
        self.r = self.r * (1 - mask) + 0.95 * mask
        return self.dark(mask, dark)

    def put(self, other, x0, y0, x1, y1):
        x0, y0, x1, y1 = (int(round(v * N)) for v in (x0, y0, x1, y1))
        for name in ("c", "r", "m", "h", "a", "ao"):
            source = getattr(other, name)
            getattr(self, name)[y0:y1, x0:x1] = source[y0:y1, x0:x1]


def streaks(seed, width=9):
    """Runs of rain and rust, down the cell."""
    return noise(width, seed, 3, (1, 26)) * (0.55 + 0.45 * noise(160, seed + 1))


def rusted_iron(paint, primer, seed, wear=0.5, paint_rough=0.52):
    """Machine iron: steel, rust, red-lead primer, paint; each layer sits on the one below."""
    big, small = noise(120, seed), noise(26, seed + 1)
    field = 0.34 * big + 0.36 * small + 0.30 * noise(9, seed + 16, 3)
    edge = np.quantile(field, wear)
    painted = ramp(field, edge, edge + 0.018)
    primed = ramp(field, edge - 0.035, edge - 0.02)
    bare = ramp(noise(34, seed + 2), 0.55, 0.60) * (1 - primed) + ramp(noise(5, seed + 3, 3, (14, 1)), 0.70, 0.74) * 0.8
    cell = Cell((92, 52, 32), 0.90, 0.05, 0.30, seed)                                  # rust
    cell.h = cell.h + (noise(7, seed + 4) - 0.5) * 1.6
    cell.layer(ramp(noise(16, seed + 5), 0.5, 0.62), (48, 31, 25), 0.95, 0.0, 0.25, 0.2, seed + 6)
    cell.layer(primed, primer, 0.74, 0.0, 0.55, 0.14, seed + 7)
    cell.layer(painted, paint, paint_rough, 0.0, 0.75, 0.13, seed + 8)
    cell.layer(np.clip(bare, 0, 1), (146, 140, 132), 0.34, 0.95, -0.25, 0.10, seed + 9)
    cell.layer(ramp(streaks(seed + 10), 0.50, 0.66) * 0.65 * painted, (104, 62, 38), 0.85, 0.0, 0.05, 0.2, seed + 11)
    grime = ramp(noise(90, seed + 12), 0.50, 0.75) * 0.6
    cell.layer(grime, (38, 35, 32), 0.93, None, 0.0, 0.2, seed + 13)
    cell.m = cell.m * (1 - ramp(grime, 0.2, 0.45))
    cell.h += (noise(5, seed + 14, 3) - 0.5) * 2.6                                        # cast and hand-painted, never smooth
    pits = ramp(noise(8, seed + 15, 2), 0.70, 0.78)
    cell.crevice(pits * 0.8, 2.2, 0.45, 0.5)
    return cell


def rivets(cell, rows, pitch=64, radius=11, seed=3):
    for y in rows:
        for k in range(N // pitch + 1):
            d = np.hypot(XX * N - (k + 0.5) * pitch, YY * N - y) / radius
            dome = np.sqrt(np.clip(1 - d * d, 0, 1))
            cell.h += dome * 3.2
            ring = np.exp(-((d - 1.15) / 0.16) ** 2)
            cell.crevice(ring * 0.6, 0.5, 0.4, 0.5)
            cell.layer(np.clip(dome * 1.4 - 0.75, 0, 1) * 0.7, (150, 142, 130), 0.36, 0.9, 0, 0.1, seed)
    return cell


def creases(seed, count, depth):
    """Sharp folds of cloth in all directions: a steep side and a soft side each."""
    rng, h = np.random.default_rng(seed), np.zeros((N, N))
    bend = noise(150, seed + 1, 3) * 0.35
    for _ in range(count):
        a, at, wide = rng.uniform(0, math.pi), rng.uniform(-0.2, 1.2), rng.uniform(0.012, 0.05)
        d = (XX * math.cos(a) + YY * math.sin(a) + bend - at) / wide
        along = ramp(noise(140, int(rng.integers(1e6)), 2), 0.42, 0.62)
        h += depth * rng.uniform(0.5, 1) * along * np.where(d < 0, np.exp(d * 2.4), np.exp(-d * 0.8))
    return h


def planks(seed, count, colours, wear, nails=True, gap=0.012, saw=0.0, rough=0.82):
    """Boards run down the cell; each has its own age, height and grain."""
    rng = np.random.default_rng(seed)
    f = XX * count
    index = np.clip(f.astype(int), 0, count - 1)
    x = f - index
    pick = rng.integers(0, len(colours), count)
    tone = np.array(colours, float)[pick][index]
    cell = Cell((128, 128, 128), rough, 0.0, 0.0, seed)
    grain = np.zeros((N, N))
    for k in range(count):
        here = index == k
        g = noise(5, seed + 20 + k, 4, (1, 40)) * 0.6 + 0.4 * np.sin((x * (18 + 8 * rng.random()) + 1.6 * noise(150, seed + 60 + k, 3, (1, 4)) * 6) * 2) * 0.5 + 0.2
        grain[here] = g[here]
    cell.c = tone / 255 * (0.62 + 0.62 * np.clip(grain, 0, 1.2))[..., None] * rng.uniform(0.80, 1.16, count)[index][..., None] * (0.86 + 0.28 * noise(110, seed + 2))[..., None]
    cell.h = (grain - 0.5) * (1.4 + wear) + rng.uniform(-1.1, 1.1, count)[index] + (noise(120, seed + 3) - 0.5) * 1.2
    cell.r = rough + (grain - 0.5) * 0.22 + rng.uniform(-0.05, 0.05, count)[index]
    cell.h -= 2.2 * ramp(np.abs(x - 0.5), 0.45, 0.5) ** 2
    if saw:
        cell.h += saw * np.sin(YY * N / 5.0 * math.pi) * (0.6 + 0.4 * noise(80, seed + 5))
        cell.dark(ramp(np.sin(YY * N / 5.0 * math.pi), 0.5, 1) * noise(80, seed + 5), 0.10)
    cell.crevice((np.minimum(x, 1 - x) < gap * count).astype(float), 4.0)
    for k in range(count):                                                             # split ends and one butt joint per board
        y0 = rng.random()
        cell.crevice(((index == k) & (np.abs(YY - y0) < 0.004)).astype(float), 3.0)
        for y in (y0 - 0.03, y0 + 0.03):
            for sx in (0.25, 0.75):
                if nails:
                    d = np.hypot((XX - (k + sx) / count) * N, (YY - y % 1.0) * N)
                    cell.layer((d < 4.5).astype(float), (92, 84, 78), 0.45, 0.85, 0.8, 0.2, seed + k)
                    run = (np.abs(XX - (k + sx) / count) * N < 3.0) & (YY > y % 1.0) & (YY < y % 1.0 + 0.13)
                    cell.layer(run * 0.55 * (1 - ramp(YY - y % 1.0, 0, 0.13)), (72, 40, 26), 0.9, 0.0)
    return cell


def moss(cell, seed, amount, colour=(66, 66, 46)):
    m = ramp(noise(56, seed) * 0.42 + noise(9, seed + 1) * 0.58, 1 - amount, 1 - amount + 0.07)
    cell.layer(m, colour, 0.96, 0.0, 1.4, 0.35, seed + 2)
    cell.h += m * (noise(4, seed + 3, 2) - 0.5) * 2.4
    return cell


def tar(cell, mask, seed):
    cell.layer(mask, (27, 25, 25), 0.34, 0.0, 1.1, 0.25, seed)
    return cell


def weave(cell, pitch, strength):
    w = np.sin(XX * N / pitch * math.pi) * np.sin(YY * N / pitch * math.pi)
    cell.h += strength * w
    cell.dark(ramp(-w, 0, 1), 0.10)
    return cell


def torn(seed, hem=0.12, holes=0.0, sides=0.05):
    """1 = cloth; the hem is at the bottom of the cell."""
    rng = np.random.default_rng(seed)
    e = np.interp(np.arange(N), np.linspace(0, N, 34), rng.random(34) ** 2)
    e2 = np.interp(np.arange(N), np.linspace(0, N, 26), rng.random(26) ** 2)
    a = (YY < 1 - hem * (0.10 + 1.7 * e[None, :]) - 0.02 * noise(8, seed + 1)) & (XX < 1 - sides * (0.1 + 1.6 * e2[:, None])) & (XX > sides * (0.1 + 1.6 * e2[::-1][:, None]))
    return a & (noise(90, seed + 7) < 1 - holes)


# ---- the cells -------------------------------------------------------------------------------------------------------------------
def iron():
    cell = rusted_iron((74, 86, 78), (112, 66, 50), 11, 0.30)
    bead = np.exp(-((YY - 0.5 + 0.004 * np.sin(XX * 60)) / 0.011) ** 2)                    # weld between two plates
    cell.h += bead * (4.0 + 1.8 * np.sin(XX * N / 3.2))
    cell.layer(ramp(bead, 0.5, 0.8) * 0.8, (84, 70, 62), 0.6, 0.5, 0.0, 0.25, 12)
    return rivets(cell, (28, 236, 276, 484))


def steel():
    """Bare tool steel: bright where it works, scale, oil and heat colours elsewhere."""
    cell = Cell((150, 146, 140), 0.36, 0.96, 0.14, 21)
    cell.h += (noise(4, 22, 3, (18, 1)) - 0.5) * 1.3 + (noise(60, 23) - 0.5) * 2.0
    cell.h += (noise(5, 35, 3, (1, 9)) - 0.5) * 3.4 * ramp(noise(90, 36), 0.40, 0.55)      # file and wear marks across the grain
    flats = noise(24, 37, 2)
    cell.h += np.abs(flats - 0.5) * 9.0                                                    # facets of the smith's hammer
    dents = sum(np.clip(1 - np.hypot(XX - x, YY - y) / r, 0, 1) ** 2 for x, y, r in np.random.default_rng(24).uniform((0, 0, .02), (1, 1, .06), (26, 3)))
    cell.h -= dents * 3.0
    cell.layer(ramp(0.5 * noise(70, 25) + 0.5 * noise(12, 38), 0.44, 0.62) * 0.9, (74, 70, 70), 0.60, 0.80, 0.4, 0.2, 26)
    cell.layer(ramp(noise(110, 27), 0.58, 0.72) * 0.35, (118, 98, 76), 0.40, 0.9, 0.0, 0.2, 28)
    cell.layer(ramp(noise(120, 29), 0.62, 0.72) * 0.3, (86, 90, 104), 0.34, 0.95, 0.0, 0.2, 30)
    cell.layer(ramp(0.45 * noise(60, 31) + 0.55 * noise(8, 39, 3), 0.56, 0.64), (84, 56, 40), 0.90, 0.04, 0.7, 0.35, 32)
    cell.layer(ramp(noise(100, 33), 0.64, 0.74) * 0.8, (26, 24, 23), 0.30, 0.1, 0.1, 0.2, 34)
    return cell


def boards():
    cell = planks(41, 5, [(122, 114, 102), (104, 98, 90), (136, 122, 100), (92, 84, 74)], 1.0)
    cell.layer(ramp(noise(60, 42), 0.60, 0.63) * 0.9, (150, 138, 112), 0.86, 0.0, 0.35, 0.12, 43)       # rests of whitewash
    return moss(cell, 44, 0.42)


def newboards():
    cell = planks(51, 6, [(178, 138, 92), (164, 120, 76), (190, 152, 104), (112, 98, 82)], 0.5, saw=0.5, rough=0.72)
    runs = ramp(streaks(52, 14), 0.54, 0.60) * ramp(1 - YY, 0.1, 0.6)
    return tar(cell, runs, 53)


def felt():
    """Roofing felt: tarred, sanded, laps with nail rows, bitumen runs, bleached and patched."""
    cell = Cell((62, 60, 58), 0.88, 0.0, 0.22, 61)
    cell.h += (noise(3, 62, 2) - 0.5) * 1.5
    cell.layer(ramp(noise(90, 63), 0.48, 0.62) * 0.8, (106, 100, 90), 0.94, 0.0, 0.15, 0.16, 64)         # sand still on it
    for k, y in enumerate((0.06, 0.38, 0.70)):
        edge = y + 0.006 * np.sin(XX * 21 + k)
        cell.h += 2.4 * (YY > edge)
        cell.crevice(np.exp(-((YY - edge) / 0.004) ** 2), 1.0, 0.5, 0.6)
        tar(cell, ((YY > edge) & (YY < edge + 0.035 + 0.05 * noise(20, 65 + k, 2, (1, 3)))) * 0.95, 66 + k)
        for j in range(16):
            d = np.hypot(XX * N - (j + 0.5) * 32, (YY - edge - 0.018) * N)
            cell.layer((d < 5.5).astype(float), (128, 118, 108), 0.42, 0.9, 1.4, 0.2, 69 + k)
            cell.layer(((np.abs(XX * N - (j + 0.5) * 32) < 2.5) & (YY > edge + .02) & (YY < edge + .10)) * 0.5, (92, 52, 34), 0.9, 0.0)
    patch = ((XX > .56) & (XX < .92) & (YY > .44) & (YY < .64)).astype(float)
    cell.layer(patch, (84, 62, 48), 0.80, 0.0, 2.0, 0.2, 72)
    return moss(cell, 73, 0.34)


def canvas():
    """Tent cloth painted like a brick wall with a window: near it is a lie of paint and seams."""
    cell = Cell((134, 122, 96), 0.92, 0.0, 0.10, 81)
    row = np.floor(YY * 16).astype(int)
    fx = XX * 9 + (row % 2) * 0.5
    joint = (np.abs(fx - np.round(fx)) < 0.045) | (np.abs(YY * 16 - np.round(YY * 16)) < 0.07)
    tone = np.random.default_rng(82).uniform(0.78, 1.18, (17, 12))[row, fx.astype(int)]
    paint = ramp(noise(70, 83), 0.36, 0.44) * ~joint
    cell.c = cell.c * (1 - paint[..., None]) + np.array((112, 70, 54)) / 255 * (tone * paint)[..., None]
    cell.r -= 0.14 * paint
    window = (np.abs(XX - 0.5) < 0.15) & (np.abs(YY - 0.42) < 0.17)
    bars = window & ((np.abs(XX - 0.5) < 0.008) | (np.abs(np.mod(YY - 0.25, 0.085)) < 0.010))
    cell.layer(window * (0.45 + 0.5 * ramp(noise(30, 93), 0.40, 0.55)), (176, 134, 72), 0.80, 0.0, 0.2, 0.25, 84)
    cell.layer(bars * (0.4 + 0.6 * ramp(noise(14, 94), 0.40, 0.50)), (58, 52, 46), 0.8, 0.0, 0.2, 0.1, 85)
    weave(cell, 3.0, 0.45)
    cell.h += (noise(130, 86, 3) - 0.5) * 9.0 + 2.2 * np.sin(XX * 9 + 5 * noise(200, 87, 2)) * (0.5 + YY)
    cell.h += creases(92, 30, 6.5)
    for x in (0.02, 0.35, 0.68, 0.98):
        cell.h += 1.8 * np.exp(-((XX - x) / 0.012) ** 2)
        cell.dark(((np.abs(XX - x - 0.012) < 0.0025) & (np.mod(YY * 64, 1) < 0.6)).astype(float), 0.6)
    for k in range(9):
        d = np.hypot(XX - (k + 0.5) / 9, YY - 0.022) * N
        cell.layer(((d < 9) & (d > 4)).astype(float), (150, 118, 62), 0.35, 0.95, 1.6, 0.1, 88)
    cell.layer(ramp(streaks(89, 12), 0.56, 0.68) * 0.6, (58, 50, 42), 0.95, 0.0, 0.0, 0.2, 90)
    cell.a = torn(91, 0.14, 0.02).astype(float)
    return cell


def tarp():
    """Rubbered tarpaulin, camouflage of three faded greens and browns."""
    cell = Cell((76, 80, 60), 0.70, 0.0, 0.14, 101)
    cell.layer(ramp(noise(120, 102), 0.50, 0.53), (106, 88, 62), 0.76, 0.0, 0.1, 0.14, 103)
    cell.layer(ramp(noise(100, 104), 0.62, 0.65), (46, 48, 42), 0.66, 0.0, 0.1, 0.14, 105)
    weave(cell, 2.6, 0.35)
    folds = np.abs(np.sin(XX * 7 + 7 * noise(180, 106, 3))) ** 6
    cell.h += creases(111, 26, 5.5) + folds * 5.0 + (noise(120, 107, 3) - 0.5) * 9.0
    cell.layer(ramp(folds, 0.7, 0.95) * 0.7, (138, 128, 104), 0.9, 0.0, 0.0, 0.1, 108)                    # rubber worn off on the folds
    for k in range(8):
        d = np.hypot(XX - (k + 0.5) / 8, YY - 0.022) * N
        cell.layer(((d < 9) & (d > 4)).astype(float), (138, 134, 126), 0.36, 0.95, 1.6, 0.1, 109)
    cell.a = torn(110, 0.18, 0.03, 0.08).astype(float)
    return cell


def timber():
    """Tarred beams with checks, bolts and pale axe marks."""
    cell = planks(121, 2, [(78, 62, 48), (92, 74, 56)], 1.4, nails=False, gap=0.008, rough=0.80)
    # Soft wood is washed out between the hard rings: ridges and furrows, on them the fibres. Then the splits, which run along the beam and gape.
    rings = np.sin((XX * 15 + 2.2 * noise(170, 141, 3, (1, 4))) * 2 * math.pi)
    fibre = noise(4, 142, 3, (1, 34)) - 0.5
    cell.h += (0.62 * rings + 0.38 * np.sign(rings) * np.sqrt(np.abs(rings))) * 2.1 + fibre * 5.0
    cell.r += ramp(-rings, 0.0, 1.0) * 0.07 - ramp(rings, 0.4, 1.0) * 0.06
    cell.dark(ramp(-rings, 0.1, 1.0), 0.20)
    checks = ramp(noise(7, 122, 3, (1, 30)), 0.70, 0.74)
    cell.crevice(checks * 0.95, 5.5, 0.6)
    gape = np.abs(XX + 0.035 * (noise(120, 143, 3, (1, 2)) - 0.5) - 0.28), np.abs(XX + 0.05 * (noise(140, 144, 3, (1, 2)) - 0.5) - 0.71)
    for side, (y0, y1) in zip(gape, ((0.05, 0.62), (0.34, 0.97))):                         # one long split in each beam, wide in the middle
        width = 0.011 * np.sqrt(np.clip((YY - y0) * (y1 - YY), 0, 1)) * 2 / (y1 - y0) + 1e-6
        cell.crevice(ramp(1 - side / width, 0.0, 0.5) * ((YY > y0) & (YY < y1)), 8.0, 0.7)
    cell.layer(ramp(noise(44, 123, 4, (1, 2)), 0.62, 0.66), (134, 104, 70), 0.86, 0.0, -0.9, 0.16, 124)
    tar(cell, ramp(noise(80, 125, 4, (1, 3)), 0.52, 0.60) * 0.85, 126)
    for x, y in ((0.25, 0.2), (0.75, 0.2), (0.25, 0.8), (0.75, 0.8)):
        d = np.hypot(XX - x, YY - y) * N
        cell.layer((d < 26).astype(float), (118, 104, 92), 0.48, 0.85, 1.6, 0.2, 127)
        cell.layer((d < 13).astype(float), (96, 58, 38), 0.86, 0.05, 2.4, 0.2, 128)
    return moss(cell, 129, 0.30)


def slate():
    """Slates of the Bergisches Land: blue-grey, wet, hung in rows, some rusty from the nails, moss in the joints."""
    cell = Cell((78, 82, 88), 0.42, 0.0, 0.14, 131)
    row = np.floor(YY * 8).astype(int)
    fx = XX * 6 + (row % 2) * 0.5
    col, x, y = np.floor(fx).astype(int), fx % 1.0, (YY * 8) % 1.0
    rng = np.random.default_rng(132)
    key = (row * 11 + col) % 97
    cell.c = cell.c * rng.uniform(0.62, 1.30, 97)[key][..., None]
    warm = (rng.random(97) < 0.22)[key]
    cell.c = np.where(warm[..., None], cell.c * np.array((1.12, 1.00, 0.88)), cell.c)
    cell.r += rng.uniform(-0.12, 0.16, 97)[key]
    cell.h += y * 3.6 + rng.uniform(-0.8, 0.8, 97)[key] + (noise(12, 133, 3, (3, 1)) - 0.5) * 2.2 + (x - 0.5) * rng.uniform(-2, 2, 97)[key]
    cell.layer(ramp(noise(34, 137), 0.54, 0.70) * 0.5, (112, 110, 102), 0.72, 0.0, 0.2, 0.2, 138)
    cell.dark(ramp(y, 0.0, 0.5) * -1 + 1, 0.22)
    arc = y > 0.93 - 0.30 * np.abs(x - 0.5) ** 2 * 4 * 0.5
    cell.crevice(((np.minimum(x, 1 - x) < 0.03) | arc).astype(float), 2.4, 0.7)
    cell.layer(((np.abs(x - 0.5) < 0.06) & (y > .10) & (y < .5)) * 0.5 * (rng.random(97) < 0.4)[key], (112, 66, 42), 0.9, 0.0, 0, 0.2, 134)
    cell.layer((np.hypot(x - 0.5, (y - 0.08) * 0.75) < 0.045).astype(float), (134, 126, 118), 0.4, 0.9, 1.0, 0.2, 135)
    return moss(cell, 136, 0.40, (68, 68, 48))


def enamel():
    """Lamp shades: green enamel outside, chipped to black iron at the rim; lower half the white inside."""
    cell = Cell((46, 64, 56), 0.24, 0.0, 0.08, 141)
    cell.layer((YY > 0.5).astype(float), (204, 198, 180), 0.26, 0.0, 0.0, 0.06, 142)
    cell.h += 3.4 * np.abs(np.sin(XX * 16 * math.pi)) ** 0.7 + (noise(9, 152, 3) - 0.5) * 1.8   # pressed ribs, orange-peel enamel
    chips = ramp(0.45 * noise(34, 143) + 0.55 * noise(13, 153, 3) + 0.24 * ramp(np.abs(YY % 0.5 - 0.25), 0.20, 0.25), 0.66, 0.68)
    cell.layer(ramp(0.45 * noise(34, 143) + 0.55 * noise(13, 153, 3) + 0.24 * ramp(np.abs(YY % 0.5 - 0.25), 0.20, 0.25), 0.63, 0.65), (30, 29, 32), 0.4, 0.1, -0.8, 0.1, 144)
    cell.layer(chips, (102, 58, 36), 0.90, 0.05, -1.2, 0.3, 145)
    cell.layer(chips * ramp(noise(9, 146), 0.52, 0.58), (156, 148, 138), 0.36, 0.95, 0.2, 0.1, 147)
    cell.layer(ramp(noise(90, 148), 0.55, 0.75) * 0.6, (70, 60, 48), 0.86, 0.0, 0.0, 0.2, 149)
    cell.layer(ramp(streaks(150), 0.58, 0.68) * 0.5, (112, 66, 40), 0.85, 0.0, 0.0, 0.2, 151)
    return cell


def leather():
    """Bellows: ox hide in folds, cracked, oiled in the hollows, a strap with nails along each fold."""
    cell = Cell((84, 62, 46), 0.62, 0.0, 0.18, 161)
    fold = np.abs((YY * 10) % 1.0 - 0.5) * 2                      # the leather uses the upper half of the cell
    cell.h += fold * 4.5
    cell.dark(1 - ramp(fold, 0.0, 0.45), 0.55)
    a, b = noise(11, 162, 2), noise(15, 163, 2)
    cell.crevice(ramp(np.minimum(np.abs(a - 0.5), np.abs(b - 0.5)), 0.035, 0.012) * 0.6, 1.1, 0.4)
    cell.layer(ramp(fold, 0.80, 0.95) * 0.7, (152, 112, 76), 0.80, 0.0, 0.0, 0.18, 164)
    cell.layer(ramp(noise(80, 165), 0.56, 0.66), (40, 28, 24), 0.36, 0.0, 0.0, 0.2, 166)
    strap = ramp(fold, 0.90, 0.93)
    cell.layer(strap, (64, 48, 40), 0.66, 0.0, 1.6, 0.2, 167)
    studs = np.hypot((XX * 22) % 1.0 - 0.5, (1 - fold) * 4.4)
    cell.layer((studs < 0.32).astype(float), (140, 118, 78), 0.40, 0.95, 1.8, 0.1, 168)
    cell.put(silk(), 0, .5, .5, 1)
    cell.put(foil(), .5, .5, 1, 1)
    return cell


def silk():
    """Parachute of a target flare: gores with double seams, folds that run to the crown, soot of the flare, mud, burnt holes with brown rims."""
    cell = Cell((118, 112, 98), 0.66, 0.0, 0.10, 431)      # weathered silk. 196 was the brightest thing in its views at night (round 7 pictures)
    seam = np.abs((XX * 5) % 1.0 - 0.5) * 2
    folds = np.abs(np.sin(XX * 44 + (noise(120, 432, 3, (1, 3)) - 0.5) * 16))
    cell.h += folds * 5.0 + noise(18, 433, 3, (1, 4)) * 4.0
    cell.dark(1 - ramp(folds, 0.0, 0.55), 0.26)
    cell.layer(ramp(seam, 0.90, 0.93), (97, 91, 78), 0.76, 0.0, 2.6, 0.15, 434)
    cell.crevice(ramp(np.abs(seam - 0.88), 0.022, 0.006), 1.2, 0.4)
    cell.crevice(((np.abs(seam - 0.965) < 0.012) & ((YY * 90) % 1.0 < 0.55)).astype(float), 0.8, 0.35)
    cell.layer(ramp(noise(90, 435), 0.55, 0.72) * 0.55, (84, 70, 52), 0.92, 0.0, 0.3, 0.25, 436)      # mud
    cell.layer(ramp(noise(130, 437) + 0.5 * YY, 0.86, 1.1) * 0.7, (70, 64, 60), 0.94, 0.0, 0.2, 0.25, 438)      # soot at the lower hem
    burnt = noise(46, 439, 4)
    cell.layer(ramp(burnt, 0.70, 0.735), (92, 58, 34), 0.95, 0.0, 0.8, 0.2, 440)
    cell.layer(ramp(burnt, 0.75, 0.77), (22, 19, 18), 0.96, 0.0, -2.4, 0.2, 441)
    return cell


def foil():
    """Radar foil after a wet autumn: dull, crumpled aluminium on black paper. Much of the metal is rubbed off; only a few creases are still bright."""
    cell = Cell((87, 89, 92), 0.52, 0.90, 0.12, 451)
    a, b, fine = noise(60, 452, 3), noise(34, 453, 3), noise(15, 459, 3)
    dents = np.minimum(np.minimum(np.abs(a - 0.5), np.abs(b - 0.5)), np.abs(fine - 0.5) * 1.4)
    cell.h += ramp(dents, 0.0, 0.09) * 7.5 + noise(12, 454, 2) * 2.0
    cell.dark(1 - ramp(dents, 0.0, 0.025), 0.5)
    cell.layer(ramp(noise(52, 460, 3), 0.40, 0.52) * 0.9, (92, 94, 97), 0.80, 0.06, 0.0, 0.2, 461)      # bloom of oxide: no mirror of the dark sky, it takes the moonlight. 149 gave peaks of 207 in the game, limit 130
    cell.layer(ramp(noise(30, 455, 4, (1, 3)), 0.62, 0.66), (27, 26, 27), 0.90, 0.0, -1.5, 0.2, 456)      # the paper
    cell.layer(ramp(noise(70, 457), 0.60, 0.74) * 0.6, (62, 52, 41), 0.92, 0.0, 0.4, 0.2, 458)            # mud
    cell.layer(ramp(noise(20, 462, 3), 0.70, 0.74) * ramp(dents, 0.03, 0.08), (134, 137, 142), 0.40, 0.95, 0.6, 0.08, 463)      # the few creases that are still bare
    return cell


def strips():
    """Four strips side by side: hemp rope, iron chain, copper wire with rests of rubber, leather-and-canvas belt."""
    whole = Cell((90, 90, 90), 0.8, 0.0, 0.1, 171)
    x = XX * 4 % 1.0
    round_ = np.sqrt(np.clip(1 - (2 * x - 1) ** 2, 0, 1))
    rope = Cell((136, 112, 78), 0.95, 0.0, 0.2, 172)
    lay = np.abs(np.sin((x * 1.6 + YY * 26) * math.pi))
    rope.h += lay * 4 + (noise(3, 173, 2) - 0.5) * 2
    rope.dark(1 - ramp(lay, 0, 0.5), 0.6).layer(ramp(noise(70, 174), 0.52, 0.64), (52, 44, 38), 0.9, 0.0, 0.0, 0.2, 175)
    chain = rusted_iron((52, 50, 48), (92, 54, 36), 176, 0.72, 0.6)
    links = np.abs(np.sin(YY * 18 * math.pi))
    chain.h += links * 3
    chain.dark(1 - ramp(links, 0.0, 0.35), 0.6)
    wire = Cell((38, 36, 35), 0.68, 0.0, 0.2, 181)
    bare = ramp(0.4 * noise(40, 182, 4, (4, 1)) + 0.6 * noise(9, 191, 3, (3, 1)), 0.54, 0.60)
    wire.layer(bare, (150, 104, 76), 0.38, 0.95, -1.4, 0.12, 183)
    wire.h += bare * np.abs(np.sin((x * 2 + YY * 44) * math.pi)) * 2
    wire.layer(bare * ramp(noise(26, 184), 0.54, 0.60), (86, 104, 92), 0.86, 0.0, 0.3, 0.2, 185)
    belt = Cell((82, 66, 52), 0.76, 0.0, 0.18, 186)
    weave(belt, 4.0, 0.8)
    belt.layer(ramp(np.abs(x - 0.5), 0.40, 0.43), (44, 38, 34), 0.6, 0.0, 0.8, 0.2, 187)
    lace = ((np.abs(YY - 0.5) < 0.012) & (np.mod(x * 9, 1) < 0.55)) | ((np.abs(YY - 0.12) < 0.012) & (np.mod(x * 9, 1) < 0.55))
    belt.layer(lace.astype(float), (158, 150, 138), 0.36, 0.95, 1.6, 0.1, 188).layer(ramp(noise(60, 189), 0.58, 0.66), (36, 32, 30), 0.32, 0.0, 0.0, 0.2, 190)
    for k, part in enumerate((rope, chain, wire, belt)):
        if k < 3:
            part.h += round_ * 6
        whole.put(part, k / 4, 0, (k + 1) / 4, 1)
    return whole


def shutter():
    """Window shutter: slats in a frame, blue-green paint flaking off grey pine, iron straps."""
    cell = planks(201, 4, [(132, 120, 102), (116, 108, 94)], 0.8, nails=False, gap=0.004)
    slat = (YY * 15) % 1.0
    inner = (XX > 0.13) & (XX < 0.87) & (np.abs(YY - 0.26) < 0.19) | (XX > 0.13) & (XX < 0.87) & (np.abs(YY - 0.74) < 0.19)
    cell.h += np.where(inner, slat * 6.0 - 4.0, 2.0)
    cell.crevice((inner & (slat > 0.86)).astype(float), 3.0, 0.8, 0.8)
    f = 0.6 * noise(60, 202) + 0.4 * noise(12, 203, 3, (1, 3))
    paint = ramp(f, 0.46, 0.475) * (1 - (inner & (slat > 0.86)))
    cell.layer(paint, (70, 88, 84), 0.62, 0.0, 0.8, 0.20, 204)
    cell.layer(ramp(noise(80, 205), 0.52, 0.66) * 0.5, (52, 48, 42), 0.92, 0.0, 0.0, 0.2, 206)
    for y in (0.26, 0.74):
        strap = (np.abs(YY - y) < 0.028) & (XX < 0.7)
        cell.layer(strap.astype(float), (88, 56, 40), 0.86, 0.08, 1.8, 0.3, 207)
        cell.layer(strap * ramp(noise(16, 208), 0.52, 0.58), (138, 130, 122), 0.4, 0.92, 0.2, 0.1, 209)
    return moss(cell, 210, 0.26)


def skins():
    whole = Cell((90, 80, 70), 0.9, 0.0, 0.1, 221)
    # tawny owl: rows of feathers, each with a dark shaft and pale bars
    owl = Cell((132, 100, 68), 0.90, 0.0, 0.16, 222)
    row = np.floor(YY * 28).astype(int)
    fx = XX * 20 + (row % 2) * 0.5
    x, y = fx % 1.0 - 0.5, (YY * 28) % 1.0
    tip = np.clip(y + 2.4 * x * x, 0, 1)                                                   # 1 = the round end of the feather
    owl.h += tip * 3.5 - np.abs(x) * 2
    owl.dark(ramp(tip, 0.80, 0.98), 0.35).dark(np.exp(-(x / 0.10) ** 2), 0.60)
    owl.dark(noise(4, 240, 2, (1, 6)), 0.35)
    owl.layer(ramp(noise(9, 241, 2), 0.52, 0.62) * (np.abs(x) > 0.16) * 0.7, (190, 170, 138), 0.92, 0.0, 0.0, 0.1, 223)
    owl.layer(ramp(noise(40, 224), 0.56, 0.62) * 0.8, (66, 48, 38), 0.9, 0.0, 0.0, 0.2, 225)
    whole.put(owl, 0, 0, .5, .5)
    # bat: dark membrane with finger bones, brown fur in the middle
    bat = Cell((70, 54, 48), 0.58, 0.0, 0.2, 226)
    for k in range(7):
        line = np.abs((XX - 0.5) * 2 - (0.12 + 0.13 * k) - 0.18 * YY * 2 * (k / 7))
        bat.h += 3 * np.exp(-(line / 0.012) ** 2)
        bat.layer(np.exp(-(line / 0.010) ** 2), (128, 100, 82), 0.7, 0.0, 0.0, 0.1, 227)
    bat.layer((XX < 0.57) * 1.0, (100, 76, 54), 0.95, 0.0, 1.0, 0.3, 228)
    bat.h += (XX < 0.57) * (noise(3, 229, 2, (1, 4)) - 0.5) * 3
    whole.put(bat, .5, 0, 1, .5)
    # moth: one wing per half, cut out
    moth = Cell((176, 158, 126), 0.94, 0.0, 0.12, 230)
    u, v = np.abs(XX * 2 - 0.5) * 2, YY * 2 - 1
    wing = np.hypot((u - 0.45) / 0.50, (v - 0.36) / 0.30) < 1
    wing |= np.hypot((u - 0.34) / 0.36, (v - 0.70) / 0.26) < 1
    moth.layer(ramp(np.abs(np.sin(u * 9 + 3 * noise(60, 231, 2))), 0.7, 0.9) * 0.7, (104, 82, 58), 0.95, 0.0, 0.3, 0.1, 232)
    moth.layer((np.hypot(u - 0.55, v - 0.36) < 0.09).astype(float), (48, 38, 34), 0.9, 0.0, 0.2, 0.1, 233)
    moth.layer(((u < 0.07) & (v > 0.18) & (v < 0.86)).astype(float), (88, 68, 50), 0.96, 0.0, 2.0, 0.2, 234)
    moth.h += (noise(3, 235, 2) - 0.5) * 1.5
    moth.a = (wing | ((u < 0.07) & (v > 0.14) & (v < 0.9))).astype(float)
    whole.put(moth, 0, .5, .5, 1)
    straw = Cell((150, 126, 80), 0.94, 0.0, 0.2, 236)
    s = noise(3, 237, 3, (1, 30))
    straw.h += (s - 0.5) * 9
    straw.dark(1 - ramp(s, 0.3, 0.6), 0.6).layer(ramp(noise(50, 238), 0.55, 0.65) * 0.7, (92, 78, 56), 0.95, 0.0, 0.0, 0.2, 239)
    whole.put(straw, .5, .5, 1, 1)
    return whole


def lights():
    """What glows: a lens with rings, hot iron with scale, coal, a bulb. The glow program multiplies this colour."""
    whole = Cell((90, 90, 90), 0.3, 0.0, 0.1, 241)
    lens = Cell((168, 182, 190), 0.10, 0.0, 0.05, 242)
    d = np.hypot(XX * 4 - 1, YY * 4 - 1)
    lens.h += 1.6 * np.sin(d * 46)
    lens.crevice((np.abs(XX * 4 % 0.5 - 0.25) < 0.02) * 0.7, 1.0, 0.6)
    lens.layer(ramp(noise(70, 243), 0.56, 0.7) * 0.4, (110, 100, 86), 0.7, 0.0, 0.0, 0.1, 244)
    whole.put(lens, 0, 0, .5, .5)
    hot = Cell((236, 176, 110), 0.72, 0.0, 0.14, 245)
    scale = ramp(noise(36, 246), 0.54, 0.60)
    hot.layer(scale, (72, 54, 50), 0.86, 0.3, 1.2, 0.3, 247)
    hot.h += (noise(8, 248) - 0.5) * 1.6
    whole.put(hot, .5, 0, 1, .5)
    coal = Cell((44, 38, 36), 0.80, 0.0, 0.3, 249)
    rng = np.random.default_rng(250)
    seeds = rng.random((130, 2))
    dist = np.sort(np.stack([np.hypot(XX - sx, YY - sy) for sx, sy in seeds]), 0)[:2]
    lump = dist[1] - dist[0]
    coal.h += np.clip(lump * 60, 0, 1.6) * 5
    coal.layer(1 - ramp(lump, 0.0, 0.014), (240, 150, 70), 0.9, 0.0, 0.0, 0.1, 251)
    coal.layer(ramp(noise(30, 252), 0.56, 0.62) * ramp(lump, 0.01, 0.02), (150, 144, 136), 0.96, 0.0, 0.5, 0.1, 253)
    whole.put(coal, 0, .5, .5, 1)
    bulb = Cell((236, 214, 168), 0.12, 0.0, 0.06, 254)
    bulb.layer((np.abs(np.sin(XX * 40)) < 0.12) * 0.5, (150, 128, 92), 0.2, 0.0, 0.6, 0.1, 255)
    bulb.layer((YY > .94).astype(float), (150, 122, 70), 0.34, 0.95, 1.0, 0.1, 256)
    whole.put(bulb, .5, .5, 1, 1)
    return whole


def cards():
    """Loose light things on cards: 2 x 2 fields of 4 x 4 pieces: beech leaves, cotton-grass, ash flakes; the last field is plain sandstone."""
    cell = Cell((120, 104, 80), 0.92, 0.0, 0.15, 261)
    cell.a[:] = 0
    rng = np.random.default_rng(262)
    for field, (fx, fy) in enumerate(((0, 0), (1, 0), (0, 1))):
        for k in range(16):
            cx, cy = (fx * 4 + k % 4 + 0.5) / 8, (fy * 4 + k // 4 + 0.5) / 8
            a = rng.uniform(0, 6.28)
            dx, dy = (XX - cx) * 16, (YY - cy) * 16
            u, v = dx * math.cos(a) + dy * math.sin(a), -dx * math.sin(a) + dy * math.cos(a)
            d = np.hypot(u, v)
            if field == 0:
                body = (np.abs(v) < 0.42 * np.clip(np.cos(np.clip(u, -1, 1) * 1.65), 0, 1) ** 0.8 * (1 + 0.12 * np.sin(u * 26))) & (np.abs(u) < 0.92)
                tone = [(152, 96, 50), (122, 74, 42), (170, 124, 66), (94, 70, 48)][k % 4]
                cell.layer(body.astype(float), tone, 0.74, 0.0, 1.0, 0.2, 263 + k)
                cell.h += body * (np.abs(np.sin((u * 7 + np.abs(v) * 5))) * 1.6 + 2 * np.exp(-(v / 0.05) ** 2))
                cell.dark(body * np.exp(-(v / 0.04) ** 2), 0.4)
            elif field == 1:
                hair = np.abs(np.sin(np.arctan2(v, u) * (7 + k % 3) + 3 * d)) > 0.45 + 0.5 * d
                body = (d < 0.28) | (hair & (d < 0.9))
                cell.layer(body.astype(float), (214, 208, 190), 0.96, 0.0, 1.5, 0.06, 280 + k)
            elif field == 2:
                body = d < 0.62 * (0.7 + 0.6 * noise(26, 300 + k, 3))
                cell.layer(body.astype(float), [(74, 70, 68), (44, 41, 40), (128, 122, 114), (92, 60, 42)][k % 4], 0.95, 0.0, 1.0, 0.25, 320 + k)
                cell.h += body * (noise(6, 340 + k) - 0.5) * 5
            cell.a = np.maximum(cell.a, body.astype(float))
    stone = Cell((138, 122, 98), 0.90, 0.0, 0.18, 400)
    stone.h += (noise(4, 401, 3) - 0.5) * 3.4 + (noise(50, 402, 3, (4, 1)) - 0.5) * 4
    stone.layer(ramp(noise(40, 403), 0.52, 0.66) * 0.7, (92, 84, 76), 0.95, 0.0, 0.0, 0.2, 404)
    stone.layer(ramp(noise(60, 405, 4, (5, 1)), 0.56, 0.62) * 0.6, (150, 104, 68), 0.92, 0.0, 0.3, 0.2, 406)
    stone.crevice(ramp(noise(9, 407, 2), 0.72, 0.78), 2.2, 0.5)
    cell.put(stone, .5, .5, 1, 1)
    return cell


def light_sheet():
    """Soft white shapes on black: a tongue of flame, a star, a beam (bright at the lamp end), a spark."""
    n = 256
    y, x = np.mgrid[0:n, 0:n] / (n - 1)
    u = x * 2 - 1
    wob = noise(90, 501)[:n, :n] - 0.5
    lick = noise(40, 502, 4, (1, 3))[:n, :n]
    up = 1 - y
    width = np.clip(np.sin(np.pi * np.clip(up * 0.86 + 0.16, 0, 1)) ** 0.9 * (1 - 0.62 * up), 0.02, 1) * 0.78
    body = np.clip(1 - np.abs(u + wob * 0.9 * up) / width, 0, 1)
    flame = np.clip(body ** 0.8 * (1.25 - 0.9 * up) * (0.35 + 1.1 * ramp(lick + 0.35 * (1 - up), 0.42, 0.75)), 0, 1) * ramp(y, 0.0, 0.10) * ramp(up, 0.0, 0.10)
    v = y * 2 - 1
    r = np.hypot(u, v)
    star = np.exp(-(r / 0.10) ** 2) + 0.42 * np.exp(-r / 0.17)
    for a in np.radians((8, 68, 128)):
        star += 0.55 * np.exp(-np.abs(u * np.sin(a) - v * np.cos(a)) / 0.012) * np.exp(-r / 0.30)
    star *= ramp(1 - r, 0.0, 0.25)
    beam = (1 - y) ** 1.7 * (0.80 + 0.40 * noise(60, 503, 3, (1, 5))[:n, :n]) * ramp(y, 0, 0.02)
    spark = np.clip(np.exp(-(u / 0.5) ** 2 - (v / 0.32) ** 2) * 1.2 - 0.12, 0, 1) * ramp(1 - np.abs(u), 0, .1) * ramp(1 - np.abs(v), 0, .1)
    sheet = np.vstack([np.hstack([flame, star]), np.hstack([beam, spark])])
    Image.fromarray((np.clip(np.dstack([sheet] * 3), 0, 1) * 255 + 0.5).astype("uint8")).save(OUT + "T_VEL_LIV_Light.png")


def normal_of(h, strength=1.0):
    """DirectX normals as Unreal wants them: green grows down the image."""
    gy, gx = np.gradient(h)
    n = np.dstack([-gx * strength, -gy * strength, np.ones_like(h)])
    return n / np.linalg.norm(n, axis=2)[..., None]


def bleed(rgb, alpha):
    """Colour under the cut-out, so that small mips have no dark rims."""
    a = alpha[..., None]
    if alpha.min() > 0.5:
        return rgb
    soft = Image.fromarray((np.dstack([rgb * a, alpha]) * 255).astype("uint8"), "RGBA").filter(ImageFilter.GaussianBlur(9))
    s = np.asarray(soft).astype(float) / 255
    fill = s[..., :3] / np.maximum(s[..., 3:], 0.02)
    mean = (rgb * a).sum((0, 1)) / max(a.sum(), 1)
    fill = np.where(s[..., 3:] > 0.03, fill, mean)
    return rgb * a + np.clip(fill, 0, 1) * (1 - a)


def main():
    bc, nm, orm = np.zeros((4 * N, 4 * N, 4)), np.zeros((4 * N, 4 * N, 3)), np.zeros((4 * N, 4 * N, 3))
    sets = []
    for k, name in enumerate(CELLS):
        cell = globals()[name]()
        y, x = divmod(k, 4)
        area = (slice(y * N, (y + 1) * N), slice(x * N, (x + 1) * N))
        smooth = blur(cell.h, 0.7)
        hollow = np.clip((blur(cell.h, 7) - cell.h) / 7.0, 0, 0.45)
        cell.ao = np.clip(cell.ao * (1 - hollow), 0.25, 1)
        rgb = np.clip(cell.c, 0.012, 0.97) * (1 - 0.35 * hollow[..., None])
        if name not in ("lights", "cards"):
            grey = (rgb @ LUM)[..., None]
            rgb = grey + (rgb - grey) * 0.72
            fine = 0.5 * noise(3, 900 + k, 2) + 0.5 * noise(14, 930 + k, 3)
            rgb = rgb * (0.74 + 0.52 * fine)[..., None]
            cell.r = cell.r + (fine - 0.5) * 0.16
        bc[area] = np.dstack([bleed(rgb, cell.a), cell.a])
        nm[area] = normal_of(smooth, 0.42) * 0.5 + 0.5
        t = ramp(cell.m, 0.40, 0.55)                                                       # metal or not: in between renders grey
        orm[area] = np.dstack([cell.ao, np.clip(cell.r, 0.08, 0.98), np.minimum(cell.m, 0.12) * (1 - t) + np.maximum(cell.m, 0.82) * t])
        paths = {}
        for key, data in (("base", bc[area]), ("normal", nm[area]), ("orm", orm[area])):
            paths[key] = OUT + "cells/%s_%s.png" % (name, key)
            Image.fromarray((np.clip(data, 0, 1) * 255 + 0.5).astype("uint8")).save(paths[key])
        sets.append(dict(name="LIV_" + name, has_metal=name not in ("felt", "slate", "skins", "lights", "cards", "boards", "tarp", "timber", "newboards", "canvas"), **paths))
    whole = {}
    for key, tag, data in (("base", "BC", bc), ("normal", "N", nm), ("orm", "ORM", orm)):
        whole[key] = OUT + "T_VEL_LIV_Atlas_%s.png" % tag
        Image.fromarray((np.clip(data, 0, 1) * 255 + 0.5).astype("uint8")).save(whole[key])
    sets.insert(0, dict(name="T_VEL_LIV_Atlas", has_metal=True, **whole))
    json.dump(sets, open(OUT + "sets.json", "w"), indent=1)
    Image.open(whole["base"]).convert("RGB").resize((1400, 1400)).save(OUT + "view_BC.jpg", quality=88)
    Image.open(whole["normal"]).resize((1400, 1400)).save(OUT + "view_N.jpg", quality=88)
    light_sheet()
    print("wrote", OUT)


if __name__ == "__main__":
    import os
    os.makedirs(OUT + "cells", exist_ok=True)
    main()
