"""Textures of the Warsaw pockets: one 2048 prop atlas (4 x 4 cells) and a clay pantile roof (colour + normal).

    python Source/Tools/WarsawMap/pockets/pockets_textures_gen.py     -> Saved/Warsaw/pockets/textures/*.png

Atlas alpha = roughness for the prop material and opacity for the cloth material, so it stays above 0.5 everywhere except
in the torn edges of the flags. The cell order is ATLAS_CELLS in pocketlib.py (Blender side).
"""
import math
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/pockets/textures/"
EMBLEM = "D:/Blender/BlenderProjects/BlenderTanks/UI/PropagandaPosters/DirectoriatePosters/DirectorOfHarvest/T_Propaganda_DirectorOfHarvest.png"
N = 512
RNG = np.random.default_rng(1944)
Y, X = np.mgrid[0:N, 0:N] / N


def noise(scale, octaves=4, n=N, seed=None):
    """Tileable value noise 0..1."""
    rng = np.random.default_rng(seed) if seed is not None else RNG
    out, amp, tot = np.zeros((n, n)), 1.0, 0.0
    for o in range(octaves):
        c = max(1, int(scale * 2 ** o))
        g = rng.random((c, c))
        t = np.arange(n) * c / n
        i = t.astype(int)
        f = t - i
        f = f * f * (3 - 2 * f)
        a, b = i % c, (i + 1) % c
        gx = g[:, a] * (1 - f) + g[:, b] * f
        out += amp * (gx[a, :] * (1 - f)[:, None] + gx[b, :] * f[:, None])
        tot += amp
        amp *= 0.55
    out /= tot
    return np.clip((out - out.mean()) / (out.std() * 5) + 0.5, 0, 1)


def paint(rgb, value, var=0.35, dirt=0.25):
    base = np.array(rgb)[None, None, :] * (1 - var / 2 + var * value)[..., None]
    d = noise(3, 5) ** 2 * dirt * 2
    return base * (1 - d)[..., None] + np.array((0.20, 0.17, 0.14)) * d[..., None]


def cell(rgb, rough=0.95):
    a = np.full((N, N, 1), rough) if np.isscalar(rough) else rough[..., None]
    return np.concatenate([np.clip(rgb, 0, 1), a], 2)


def planks(rgb, count, seed, gap=0.35):
    grain = noise(4, 5, seed=seed)
    streak = np.repeat(np.random.default_rng(seed).random((1, N)), N, 0)
    streak = 0.5 * streak + 0.5 * np.roll(streak, 1, 1)
    k = np.floor(X * count).astype(int)
    tone = np.random.default_rng(seed + 1).uniform(0.68, 1.12, count + 1)[k]
    edge = np.abs((X * count) % 1 - 0.5) * 2
    img = paint(rgb, 0.5 * grain + 0.5 * streak, 0.55) * tone[..., None]
    return img * (1 - gap * 2 * np.clip((edge - 0.90) / 0.10, 0, 1))[..., None]


def weave(rgb, threads, seed, stripe=None):
    w = 0.5 + 0.25 * np.sin(X * threads * 2 * math.pi) + 0.25 * np.sin(Y * threads * 2 * math.pi)
    img = paint(rgb, 0.4 * w + 0.6 * noise(5, 5, seed=seed), 0.5, 0.18)
    if stripe is not None:
        m = (np.abs(X - 0.5) < 0.05) | (np.abs(X - 0.36) < 0.015) | (np.abs(X - 0.64) < 0.015)
        img[m] = img[m] * 0.35 + np.array(stripe) * 0.65
    return img


def folds(seed):
    return 0.80 + 0.20 * np.sin(X * 15 + 3 * noise(3, 3, seed=seed) * 2) * (0.35 + 0.65 * X)


def torn(seed):
    """1 inside the cloth, 0 beyond a frayed right edge."""
    e = 0.965 - 0.10 * noise(9, 4, seed=seed)[:, :1] - 0.05 * (np.random.default_rng(seed).random((N, 1)) > 0.8)
    return np.where(X < e, 0.95, 0.0)


def stones(rgb, nx, ny, seed):
    rng = np.random.default_rng(seed)
    row = np.floor(Y * ny).astype(int)
    xs = X * nx + 0.5 * (row % 2)
    col = np.floor(xs).astype(int) % nx
    tone = rng.uniform(0.62, 1.15, (ny, nx))[row, col]
    ex, ey = np.abs(xs % 1 - 0.5) * 2, np.abs((Y * ny) % 1 - 0.5) * 2
    joint = np.clip((np.maximum(ex, ey) - 0.88) / 0.10, 0, 1)
    return paint(rgb, noise(10, 4, seed=seed), 0.45) * tone[..., None] * (1 - 0.68 * joint)[..., None]


SWATCH = [(0.80, 0.78, 0.72), (0.56, 0.07, 0.07), (0.70, 0.62, 0.46), (0.05, 0.05, 0.05),          # white, red, ivory, black
          (0.075, 0.065, 0.060), (0.55, 0.40, 0.15), (0.16, 0.27, 0.40), (0.14, 0.24, 0.13),       # char, brass, blue enamel, bottle green
          (0.42, 0.26, 0.13), (0.50, 0.36, 0.22), (0.20, 0.23, 0.32), (0.60, 0.44, 0.20),          # bread, clay, navy cloth, ochre cloth
          (1.0, 0.66, 0.26), (0.40, 0.39, 0.37), (0.50, 0.30, 0.28), (0.24, 0.20, 0.17)]           # lamp, grey cloth, rose cloth, dark earth


def swatches():
    img = np.zeros((N, N, 3))
    for i, c in enumerate(SWATCH):
        r, k = divmod(i, 4)
        img[r * 128:(r + 1) * 128, k * 128:(k + 1) * 128] = c
    return img * (0.88 + 0.24 * noise(24, 3, seed=5))[..., None]


def window():
    im = Image.new("RGB", (N, N), (30, 22, 16))
    d = ImageDraw.Draw(im)
    for i in range(2):
        for j in range(3):
            x0, y0 = 26 + i * 240, 20 + j * 162
            d.rectangle([x0, y0, x0 + 218, y0 + 146], fill=(255, 190 - 12 * j, 96 - 10 * j))
    img = np.asarray(im.filter(ImageFilter.GaussianBlur(3)), float) / 255
    return img * (0.72 + 0.45 * noise(4, 4, seed=77))[..., None]


def polish_flag():
    img = np.where((Y < 0.5)[..., None], np.array((0.80, 0.78, 0.73)), np.array((0.60, 0.055, 0.07)))
    img = img * folds(31)[..., None]
    d = noise(5, 5, seed=32) ** 3 * 0.9
    return img * (1 - d)[..., None] + np.array((0.30, 0.25, 0.20)) * d[..., None]


def harvest_flag():
    """For Warsaw only: Harvest's shield as an ochre and white stencil on grey-green sacking. The official poster (dark shield on a red field) stays as it is;
    a red cloth with a dark emblem must not hang over a burnt Warsaw square."""
    e = np.asarray(Image.open(EMBLEM).convert("RGB").crop((470, 105, 1070, 915)), float) / 255
    h, w = e.shape[:2]
    # The crystals are drawn anew as pointed, two-faced shards with gaps: the flat outline of the painted cluster reads as a rude hand.
    shards = Image.new("L", (w, h), 0)
    pen = ImageDraw.Draw(shards)
    for lean, length, half in ((-62, 215, 26), (62, 215, 26), (-41, 300, 33), (41, 300, 33), (-20, 395, 40), (20, 395, 40), (0, 520, 50)):
        t = math.radians(lean)
        up, side = np.array((math.sin(t), -math.cos(t))), np.array((math.cos(t), math.sin(t)))
        at = lambda u, v: tuple(np.array((300.0, 650.0)) + up * u + side * v)  # noqa: E731,B023
        pen.polygon([at(20, -half - 13), at(length - half * 1.5, -half - 13), at(length + 24, 0), at(length - half * 1.5, half + 13), at(20, half + 13)], fill=0)
        for d in (-1, 1):
            pen.polygon([at(60, 5 * d), at(60, half * 0.75 * d), at(length - half * 1.7, half * d), at(length, 5 * d)], fill=255 if d < 0 else 175)
    crystal = np.asarray(shards, float) / 255
    r, g, b = e[..., 0], e[..., 1], e[..., 2]
    frame = (g > 0.24) & (r > 1.15 * b) & (g > 0.42 * r)
    hole = Image.new("L", (w, h), 0)                                          # inside the frame nothing of the painting is left
    ImageDraw.Draw(hole).polygon([(195, 75), (405, 75), (510, 225), (510, 500), (300, 700), (90, 500), (90, 225)], fill=255)
    frame &= np.asarray(hole) == 0

    def stencil(mask):
        big = Image.new("L", (N, N), 0)
        im = Image.fromarray((mask * 255).astype(np.uint8)).filter(ImageFilter.MedianFilter(5)).resize((int(N * 0.94 * w / h * 3.4 / 3.7), int(N * 0.94)), Image.LANCZOS)
        big.paste(im, ((N - im.width) // 2 - 8, (N - im.height) // 2))
        return np.clip(np.asarray(big, float) / 255 * 1.15 - 0.55 * np.clip(noise(26, 4, seed=43) - 0.68, 0, 1) * 4, 0, 1)[..., None]          # paint that did not take everywhere
    img = weave((0.200, 0.218, 0.170), 44, 40)
    f, c = stencil(frame), stencil(crystal)
    img = img * (1 - f) + np.array((0.80, 0.56, 0.16)) * f
    img = img * (1 - c) + np.array((0.93, 0.90, 0.80)) * c
    return img * folds(41)[..., None] * (1 - 0.45 * noise(5, 5, seed=42) ** 3)[..., None]


def leaves(seed):
    im = Image.new("RGB", (N, N), (38, 31, 24))
    d = ImageDraw.Draw(im)
    rng = np.random.default_rng(seed)
    for _ in range(900):
        x, y, r = rng.integers(0, N), rng.integers(0, N), rng.integers(6, 17)
        g = rng.uniform(0.6, 1.2)
        d.ellipse([x - r, y - r * 0.7, x + r, y + r * 0.7], fill=(int(74 * g), int(98 * g), int(46 * g)))
    return np.asarray(im.filter(ImageFilter.GaussianBlur(1)), float) / 255


def atlas():
    cells = [
        cell(planks((0.40, 0.33, 0.25), 7, 1)),                                              # 0 wood
        cell(planks((0.20, 0.155, 0.12), 4, 2)),                                             # 1 beam
        cell(weave((0.44, 0.37, 0.26), 60, 3)),                                              # 2 sack
        cell(weave((0.42, 0.36, 0.26), 60, 4, (0.36, 0.09, 0.08))),                          # 3 sack_stripe
        cell(paint((0.30, 0.17, 0.10), noise(6, 6, seed=5), 0.9), 0.80),                     # 4 rust
        cell(paint((0.21, 0.25, 0.19), noise(5, 6, seed=6), 0.5, 0.45), 0.72),               # 5 green
        cell(weave((0.36, 0.35, 0.29), 90, 7)),                                              # 6 canvas
        cell(paint((0.27, 0.205, 0.145), noise(9, 6, seed=8), 0.95, 0.1)),                   # 7 soil
        cell(paint((0.060, 0.058, 0.060), noise(26, 4, seed=9), 1.5, 0.0), 0.62),            # 8 coal
        cell(stones((0.27, 0.262, 0.25), 5, 6, 10)),                                         # 9 paving
        cell(polish_flag(), torn(11)),                                                       # 10 flag_pl
        cell(harvest_flag(), torn(12)),                                                      # 11 flag_harvest
        cell(leaves(13)),                                                                    # 12 leaves
        cell(paint((0.66, 0.47, 0.17), noise(40, 3, seed=14), 0.8, 0.08)),                   # 13 grain
        cell(swatches(), 0.85),                                                              # 14 swatch
        cell(window(), 0.9),                                                                 # 15 window
    ]
    rows = [np.concatenate(cells[r * 4:r * 4 + 4], 1) for r in range(4)]
    return np.concatenate(rows, 0)


def roof(n=1024, across=16, courses=13):
    """4 m of clay pantiles: S-shaped tiles in overlapping courses, some replaced, some mossy."""
    y, x = np.mgrid[0:n, 0:n] / n
    row = np.floor(y * courses).astype(int)
    fy = (y * courses) % 1
    col = np.floor(x * across).astype(int)
    fx = (x * across) % 1
    rng = np.random.default_rng(3)
    tone = rng.uniform(0.62, 1.18, (courses, across))[row, col]
    warm = rng.uniform(-0.05, 0.05, (courses, across))[row, col]
    height = 0.5 + 0.5 * np.cos((fx - 0.35) * 2 * math.pi) + 0.55 * fy
    grain = noise(12, 5, n, 21)
    moss = np.clip((noise(4, 5, n, 22) - 0.60) * 5, 0, 1) * (0.35 + 0.65 * (1 - fy))
    rgb = np.stack([0.44 + warm, 0.185 + warm * 0.4, 0.115 + 0 * warm], 2) * (tone * (0.72 + 0.5 * grain) * (0.62 + 0.38 * height / 1.5))[..., None]
    lip = np.clip((fy - 0.90) / 0.08, 0, 1)
    rgb *= (1 - 0.6 * np.maximum(lip, np.clip((0.07 - fx) / 0.07, 0, 1)))[..., None]
    rgb = rgb * (1 - 0.7 * moss)[..., None] + np.array((0.12, 0.13, 0.07)) * (0.7 * moss)[..., None]
    soot = noise(2, 5, n, 23)
    rgb *= (0.62 + 0.55 * soot)[..., None]
    col4 = np.concatenate([np.clip(rgb, 0, 1), np.full((n, n, 1), 0.90)], 2)
    h = height * 0.6 - lip * 0.6
    gx, gy = np.roll(h, -1, 1) - np.roll(h, 1, 1), np.roll(h, -1, 0) - np.roll(h, 1, 0)
    k = 6.0
    nn = np.stack([-gx * k, -gy * k, np.ones_like(h)], 2)
    nn /= np.linalg.norm(nn, axis=2, keepdims=True)
    return col4, nn * 0.5 + 0.5


def tar():
    """2048 x 1024, sRGB values. Rows 0-575: the roof of the gun platform once, 28.35 x 8 m (left = south, top = river). Rows 600-1023: sandbag weave."""
    w, h, px = 2048, 576, 2048 / 28.35
    rng = np.random.default_rng(77)
    grain = np.random.default_rng(5).random((h, w))
    n = lambda f, seed, o=5: np.concatenate([noise(f, o, 1024, seed), noise(f, o, 1024, seed)[:, ::-1]], 1)[:h]  # noqa: E731
    y, x = np.mgrid[0:h, 0:w] / px
    strip = np.floor(x).astype(int)
    tone = rng.uniform(0.80, 1.22, 40)[strip]
    joint = rng.uniform(1.5, 6.5, 40)[strip]                                  # every strip is two lengths of felt
    tone *= np.where(y > joint, rng.uniform(0.85, 1.15, 40)[strip], 1.0)
    wob = 0.05 * (n(6, 61) - 0.5)
    v = 0.265 * tone ** 0.7 * (0.75 + 0.5 * n(5, 62)) * (0.88 + 0.24 * grain)
    seam = np.minimum(np.abs((x + wob) % 1 - 0.0), np.abs(y - joint + wob))
    v = np.where(seam < 0.045, 0.150, np.where(seam < 0.085, v * 1.25, v))     # bitumen in the seam, a worn edge beside it
    rgb = v[..., None] * np.array((1.0, 0.97, 0.94))
    for i in range(17):                                                        # patches, each brushed round with fresh tar
        cx, cy, a, b, t = rng.uniform(1, 27.4), rng.uniform(0.8, 7.2), rng.uniform(0.35, 1.1), rng.uniform(0.3, 0.75), rng.uniform(-0.25, 0.25)
        u, q = (x - cx) * math.cos(t) + (y - cy) * math.sin(t), -(x - cx) * math.sin(t) + (y - cy) * math.cos(t)
        d = np.maximum(np.abs(u) - a, np.abs(q) - b) + 2.2 * wob
        k = rng.uniform(0.21, 0.36)
        rgb = np.where((d < 0.13)[..., None], 0.150, rgb)
        rgb = np.where((d < 0)[..., None], (k * (0.8 + 0.4 * n(9, 90 + i, 3)) * (0.9 + 0.2 * grain))[..., None] * np.array((1.0, 0.95, 0.88)), rgb)
    pud = n(3, 63) + 0.10 * n(14, 64, 3)                                      # dried puddles: a dark floor and rims of silt, one inside the other
    for level, s in ((0.60, 1.0), (0.66, 0.7), (0.71, 0.5)):
        rim = np.clip(1 - np.abs(pud - level) / 0.012, 0, 1) * s
        rgb = rgb * (1 - 0.55 * rim)[..., None] + np.array((0.50, 0.46, 0.39)) * (0.55 * rim)[..., None]
    wet = np.clip((pud - 0.60) * 14, 0, 1)
    rgb *= (1 - 0.22 * wet)[..., None]
    edge = np.minimum(np.minimum(y, 8 - y), np.minimum(x, 28.35 - x))
    silt = np.clip(1 - edge / 1.1, 0, 1) * np.clip((n(10, 65) - 0.42) * 4, 0, 1)
    rgb = rgb * (1 - 0.6 * silt)[..., None] + np.array((0.31, 0.31, 0.21)) * (0.6 * silt)[..., None]        # silt and moss along the parapet
    for cx, cy, r in ((14.175 - 10.2, 4 - 0.9, 1.15), (14.175 + 3.5, 4 + 1.7, 0.75)):                         # soot and torn felt round the shell holes (generate_houses.ROOF_HOLES)
        d = np.hypot(x - cx, y - cy) / r + 0.9 * (n(7, 66) - 0.5)
        rgb *= (1 - 0.50 * np.clip((2.1 - d) / 1.0, 0, 1))[..., None]
    out = np.zeros((1024, w, 4))
    out[:h, :, :3], out[:, :, 3] = rgb, 1.0
    out[h:600, :, :3] = rgb[-1:]
    yy, xx = np.mgrid[0:424, 0:w]
    weave_ = 0.86 + 0.14 * np.sin(xx * math.pi / 4) * np.sin(yy * math.pi / 4)
    bag = np.concatenate([noise(7, 5, 1024, 71), noise(7, 5, 1024, 71)[:, ::-1]], 1)[:424]
    out[600:, :, :3] = np.array((0.46, 0.41, 0.32)) * (weave_ * (0.65 + 0.7 * bag))[..., None]               # the grey-brown of the field defences, not the pale food sacks
    return out


def write(name, a):
    Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).save(OUT + name + ".png")
    print(name, a.shape)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    a = atlas()
    write("T_WAR_Pocket_Atlas", a)
    d, nrm = roof()
    write("T_WAR_Pocket_Roof_D", d)
    write("T_WAR_Pocket_Roof_N", nrm)
    burnt = d.copy()                                                          # the same tiles after the fire: soot, scorched red, and holes down to the bare laths
    grey = burnt[..., :3].mean(2, keepdims=True)
    burnt[..., :3] = np.clip(0.022 + 0.27 * (0.75 * grey + 0.25 * burnt[..., :3]), 0, 1)
    yy = np.mgrid[0:1024, 0:1024][0] / 1024 * 13                               # one lath under every course
    gone = np.clip((noise(3, 4, 1024, 51) + 0.10 * noise(16, 3, 1024, 52) - 0.60) * 30, 0, 1)[..., None]
    lath = (np.abs(yy % 1 - 0.5) < 0.14)[..., None] * (0.55 + 0.6 * noise(20, 3, 1024, 53))[..., None]
    under = np.array((0.010, 0.009, 0.009)) + lath * np.array((0.115, 0.092, 0.075))
    burnt[..., :3] = burnt[..., :3] * (1 - gone) + under * gone
    write("T_WAR_Pocket_Tar_D", tar())
    write("T_WAR_Pocket_Roof_Burnt_D", burnt)
    sheet = Image.new("RGB", (1536, 768))
    sheet.paste(Image.fromarray((np.clip(a[..., :3], 0, 1) * 255).astype(np.uint8)).resize((768, 768)), (0, 0))
    sheet.paste(Image.fromarray((np.clip(burnt[..., :3], 0, 1) * 255).astype(np.uint8)).resize((768, 768)), (768, 0))
    sheet.save(OUT + "_view.jpg")
