"""T_WAR_LCT_Atlas (2048 x 1024, 8 x 4 cells of 256, alpha = cut-out). Pillow + numpy, no outside sources.
    python textures.py [out folder]   ->  Saved/Warsaw/livingcity/textures/T_WAR_LCT_Atlas.png (+ _view.jpg)
The mesh generator reads CELLS and SWATCHES from here."""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/livingcity/textures/"
N, COLS, ROWS = 256, 8, 4
CELLS = ["rust", "steel", "wood", "brick", "swatch", "brass", "plaster", "enamel",
         "linen", "ticking", "shirt", "armband", "velvet", "canvas", "music", "leaves",
         "tram", "tramroof", "dial", "cabbage", "bean", "nettle", "straw", "tin",
         "notice", "sack", "copper", "glass", "gauge", "keys", "stone", "soot"]
SWATCHES = {"ivory": (178, 166, 142), "red": (118, 34, 30), "gold": (138, 104, 48), "black": (26, 25, 25),
            "rubber": (40, 38, 36), "leather": (72, 48, 32), "blue": (44, 60, 82), "white": (190, 186, 176),
            "pigeon": (96, 98, 104), "pigeon_neck": (58, 72, 74), "pigeon_dark": (44, 45, 50), "pigeon_pale": (140, 140, 142),
            "beak": (110, 84, 70), "earth": (52, 42, 33), "stem": (70, 82, 44), "rope": (96, 82, 62)}


def img_noise(shape, seed, how=Image.BICUBIC):
    return np.asarray(Image.fromarray((np.random.default_rng(seed).random(shape) * 255).astype("uint8")).resize((N, N), how)) / 255.0


def noise(scale, seed, octaves=4):
    total, amp, norm = np.zeros((N, N)), 1.0, 0.0
    for o in range(octaves):
        size = min(max(2, int(N / scale * 2 ** o)), N)
        total += amp * img_noise((size, size), seed + 97 * o)
        norm += amp
        amp *= 0.55
    return total / norm


def fill(rgb):
    return np.ones((N, N, 3)) * np.array(rgb, float)


def mix(a, b, m):
    return a * (1 - m[..., None]) + np.array(b, float) * m[..., None]


def ramp(x, lo, hi):
    return np.clip((x - lo) / (hi - lo), 0, 1)


Y, X = np.mgrid[0:N, 0:N] / N


def weather(c, seed, dust=0.35, streak=0.35):
    """Soot running down, dust, fine grain: everything here stood outside for years."""
    c = c * (0.72 + 0.56 * noise(90, seed)[..., None])
    c = mix(c, (38, 35, 32), streak * ramp(img_noise((3, N), seed + 1) * noise(60, seed + 2), 0.28, 0.6))
    c = mix(c, (134, 124, 108), dust * ramp(noise(50, seed + 3), 0.5, 0.75))
    return c * (0.93 + 0.14 * np.random.default_rng(seed + 4).random((N, N, 1)))


def rusted(base, seed, amount):
    r = ramp(noise(46, seed), 1 - amount, 1 - amount + 0.10)
    c = mix(fill(base), (92, 52, 30), r)
    c = mix(c, (52, 32, 24), ramp(noise(24, seed + 9), 0.56, 0.7) * r)
    return weather(c, seed + 20, 0.25)


def weave(c, seed, amount=0.05):
    return c * (1 - amount + 2 * amount * np.random.default_rng(seed).random((N, N, 1))) * (0.97 + 0.03 * np.sign(np.sin(X * N * 1.6) * np.sin(Y * N * 1.6))[..., None])


def cloth(base, seed, dirt=0.4):
    c = weave(fill(base), seed)
    c = c * (0.82 + 0.34 * noise(110, seed + 1)[..., None])
    c = mix(c, (92, 78, 58), dirt * ramp(noise(40, seed + 2) + 0.35 * (Y - 0.5), 0.55, 0.95))
    return mix(c, (52, 46, 40), dirt * 0.7 * ramp(noise(22, seed + 5), 0.66, 0.8))


def torn(seed, hem=0.10, holes=0.0, sides=0.0):
    """1 = cloth; the hem is at the bottom of the cell."""
    a = (Y < 1 - hem * (0.15 + 1.6 * img_noise((1, 26), seed, Image.BILINEAR) ** 2)).astype(float)
    if sides:
        a *= X < 1 - sides * (0.1 + 1.7 * img_noise((22, 1), seed + 5, Image.BILINEAR) ** 2)
    if holes:
        a *= noise(52, seed + 7) < 1 - holes
    return a


def font(size, name="arialbd.ttf"):
    return ImageFont.truetype("C:/Windows/Fonts/" + name, size)


def drawn(c, fn):
    img = Image.fromarray(np.clip(c, 0, 255).astype("uint8"))
    fn(ImageDraw.Draw(img))
    return np.asarray(img).astype(float)


def mask(fn):
    """Draws at 4x and shrinks: soft but crisp cut-outs."""
    img = Image.new("L", (N * 4, N * 4), 0)
    fn(ImageDraw.Draw(img))
    return np.asarray(img.resize((N, N), Image.LANCZOS)) / 255.0


def leaf(d, x, y, size, ang, wide=0.5, value=255):
    pts = []
    for k in range(15):
        q = k / 14
        pts.append((q, wide * 0.5 * np.sin(np.pi * q ** 0.8)))
    pts += [(q, -w) for q, w in pts[::-1]]
    ca, sa = np.cos(ang), np.sin(ang)
    d.polygon([((x + size * (q * ca - w * sa)) * N * 4, (y + size * (q * sa + w * ca)) * N * 4) for q, w in pts], fill=value)


def cell(name):
    a = np.ones((N, N))
    if name == "rust": c = rusted((74, 58, 48), 11, 0.55)
    elif name == "steel": c = rusted((82, 84, 80), 31, 0.34)
    elif name == "wood": c = weather(mix(fill((104, 88, 70)), (62, 50, 40), img_noise((N, 10), 221)), 222, 0.3)
    elif name == "brick":
        row = np.floor(Y * 16); off = (row % 2) * 0.5; col = np.floor(X * 8 + off)
        joint = (np.abs((Y * 16) % 1 - 0.5) > 0.42) | (np.abs((X * 8 + off) % 1 - 0.5) > 0.45)
        tone = np.random.default_rng(5).random((17, 10))[row.astype(int), col.astype(int)]
        c = fill((104, 58, 44)) * (0.7 + 0.55 * tone[..., None]); c = weather(mix(c, (110, 102, 90), joint * 0.8), 41, 0.4)
    elif name == "swatch":
        c = np.zeros((N, N, 3))
        for k, rgb in enumerate(SWATCHES.values()):
            y, x = divmod(k, 4); c[y * 64:(y + 1) * 64, x * 64:(x + 1) * 64] = rgb
        c = c * (0.86 + 0.28 * noise(30, 241)[..., None])
    elif name == "brass": c = weather(mix(fill((126, 96, 46)), (74, 92, 74), 0.7 * ramp(noise(40, 71), 0.45, 0.62)), 72, 0.2)
    elif name == "plaster": c = mix(weather(fill((146, 130, 104)), 61, 0.3, 0.6), (104, 60, 46), ramp(noise(60, 62), 0.60, 0.64))
    elif name == "enamel": c = mix(weather(fill((52, 74, 92)), 81, 0.2, 0.3), (88, 50, 30), ramp(noise(34, 82), 0.64, 0.68))
    elif name == "linen": c, a = cloth((186, 180, 164), 91, 0.45), torn(92, 0.05)
    elif name == "ticking":
        c, a = mix(cloth((172, 164, 146), 101, 0.4), (62, 72, 96), ((X * 11) % 1.0 > 0.62) * 0.85), torn(102, 0.06)
    elif name == "shirt":       # shirt hung by its hem, sleeves down, cut out
        c = cloth((74, 88, 104), 111, 0.45)

        def art(d):
            s = N * 4
            d.polygon([(int(px * s), int(py * s)) for px, py in ((.24, 0), (.76, 0), (.76, .62), (.97, .96), (.83, 1), (.70, .80), (.62, .86), (.5, .80), (.38, .86), (.30, .80), (.17, 1), (.03, .96), (.24, .62))], fill=255)
        a = mask(art); c = drawn(c, lambda d: [d.line((128, 0, 128, 205), fill=(50, 58, 70), width=2)] + [d.ellipse((126, y, 131, y + 5), fill=(150, 146, 130)) for y in range(20, 200, 36)])
    elif name == "armband":     # white over red, frayed: small bands sewn on a line
        c = np.where((Y < 0.5)[..., None], cloth((190, 184, 170), 121, 0.35), cloth((134, 34, 32), 122, 0.25)); a = torn(123, 0.10, 0, 0.06)
    elif name == "velvet":      # stage curtain, bleached by five years of weather to a dirty brown: from above a red one looks like two flags
        fold = 0.55 + 0.45 * np.sin(X * 2 * np.pi * 7 + 1.4 * np.sin(Y * 5))
        c = cloth((84, 68, 52), 131, 0.45) * (0.45 + 0.75 * fold[..., None]); c = mix(c, (98, 82, 58), ((Y > 0.90) & ((X * 64) % 1 > 0.3)) * 0.9); c = mix(c, (62, 50, 38), (np.abs(Y - 0.88) < 0.018) * 0.9)
        c = mix(c, (34, 26, 24), ramp(noise(50, 133), 0.62, 0.74) * 0.8); a = torn(134, 0.05, 0.27, 0.05)
    elif name == "canvas": c, a = cloth((92, 90, 66), 141, 0.6), torn(142, 0.04)
    elif name == "music":       # four loose pages, staves and note heads that spell nothing
        c = cloth((176, 166, 138), 151, 0.4); rng = np.random.default_rng(152)

        def art(d):
            for px in (0, 128):
                for py in (0, 128):
                    for s in range(4):
                        y0 = py + 16 + s * 27
                        for l in range(5): d.line((px + 12, y0 + l * 3, px + 116, y0 + l * 3), fill=(70, 62, 52))
                        for x0 in range(px + 18, px + 112, 9):
                            if rng.random() < 0.7: yy = y0 + int(rng.integers(-2, 13)); d.ellipse((x0, yy, x0 + 4, yy + 3), fill=(34, 30, 28)); d.line((x0 + 4, yy + 1, x0 + 4, yy - 9), fill=(34, 30, 28))
        c = drawn(c, art); a = ((np.abs(X * 2 % 1 - 0.5) < 0.47) & (np.abs(Y * 2 % 1 - 0.5) < 0.47)).astype(float)
    elif name == "leaves":      # 2 x 2 clusters of dead lime and chestnut leaves
        rng = np.random.default_rng(161); tone = np.zeros((N, N, 3)); a = np.zeros((N, N))
        for q in range(4):
            for k in range(3):
                cx, cy = (q % 2) * 0.5 + 0.25, (q // 2) * 0.5 + 0.25; ang = rng.uniform(0, 6.28); size = rng.uniform(0.18, 0.26)
                m = mask(lambda d: leaf(d, cx + rng.uniform(-.06, .06) - size * 0.4 * np.cos(ang), cy + rng.uniform(-.06, .06) - size * 0.4 * np.sin(ang), size, ang, 0.55))
                rgb = np.array([(118, 74, 34), (136, 100, 44), (88, 56, 34), (104, 88, 42)][int(rng.integers(4))], float)
                tone = tone * (1 - m[..., None]) + rgb * m[..., None]; a = np.maximum(a, m)
        c = np.where(a[..., None] > 0.02, tone / np.maximum(a, 0.3)[..., None], 100.0) * (0.75 + 0.5 * noise(14, 163)[..., None])
    elif name == "tram":        # cream over red, five windows, a belt line; blistered by fire at one end
        c = np.where((Y < 0.52)[..., None], fill((166, 150, 116)), fill((112, 34, 30))); win = (Y > 0.10) & (Y < 0.45) & (np.abs((X * 5) % 1 - 0.5) < 0.36)
        c = mix(c, (128, 100, 52), (np.abs(Y - 0.53) < 0.014) * 1.0); c = rust_over(weather(c, 171, 0.35, 0.5), 172, 0.30); c = mix(c, (24, 24, 25), win * 1.0)
        c = mix(c, (120, 122, 116), (win & (noise(30, 173) > 0.60)) * 0.5); c = mix(c, (30, 27, 25), ramp(X + 0.5 * noise(40, 174), 0.95, 1.2))
    elif name == "tramroof": c = mix(rusted((104, 100, 88), 181, 0.3), (40, 36, 34), (np.abs((X * 8) % 1 - 0.5) > 0.46) * 0.6)
    elif name == "dial":
        c = weather(fill((180, 172, 150)), 191, 0.25, 0.4)

        def art(d):
            d.ellipse((3, 3, 252, 252), outline=(34, 32, 30), width=7)
            for h in range(12):
                t = np.radians(30 * h - 90); d.line([(128 + r * np.cos(t), 128 + r * np.sin(t)) for r in (92, 112)], fill=(30, 28, 27), width=9 if h % 3 == 0 else 5)
            for k in range(60): t = np.radians(6 * k); d.line([(128 + r * np.cos(t), 128 + r * np.sin(t)) for r in (106, 112)], fill=(40, 38, 36), width=1)
        c = drawn(c, art); c = drawn(c, lambda d: [d.line(p, fill=(92, 88, 78), width=2) for p in (((150, 90), (252, 30)), ((150, 90), (200, 200), (190, 256)), ((150, 90), (60, 60)))])
    elif name in ("cabbage", "bean", "nettle"):
        rng = np.random.default_rng({"cabbage": 201, "bean": 211, "nettle": 221}[name]); a = np.zeros((N, N)); val = np.zeros((N, N))
        if name == "cabbage":   # one broad leaf, rib from the bottom middle, eaten by slugs
            a = mask(lambda d: (leaf(d, 0.5, 0.99, 0.97, -np.pi / 2, 0.92))) * (noise(26, 202) < 0.70); vein = np.abs(X - 0.5) < 0.022 * (1.3 - (1 - Y)); val = 0.55 + 0.6 * noise(30, 203)
            c = fill((86, 106, 74)) * val[..., None]; c = mix(c, (150, 156, 124), vein * 0.8)
            for k in range(6): c = mix(c, (128, 138, 106), 0.5 * (np.abs((1 - Y) - 0.12 * k - 0.62 * np.abs(X - 0.5) - 0.1) < 0.008))
        else:
            def art(d):
                s = N * 4; d.line((s // 2, s, s // 2, int(0.05 * s)), fill=255, width=14)
                for k in range(9 if name == "bean" else 8):
                    y = 0.10 + 0.095 * k
                    for sg in (-1, 1): leaf(d, 0.5, y + 0.03, rng.uniform(.26, .40) * (1 if name == "bean" else 0.55 + 0.07 * k), -np.pi / 2 + sg * rng.uniform(1.1, 1.7), 0.72 if name == "bean" else 0.42)
            a = mask(art); c = fill((92, 104, 48) if name == "bean" else (66, 84, 42)) * (0.6 + 0.75 * noise(20, 215)[..., None]); c = mix(c, (134, 112, 54), 0.7 * ramp(noise(34, 216), 0.60, 0.72))
    elif name == "straw":
        c = fill((142, 118, 70)) * (0.55 + 0.8 * img_noise((6, N), 231)[..., None]); c = weather(c, 232, 0.2); a = (Y < 0.80 + 0.2 * img_noise((1, 60), 233, Image.NEAREST)).astype(float)
    elif name == "tin": c = rusted((128, 126, 116), 241, 0.22)
    elif name == "notice":
        c = weather(fill((168, 156, 124)), 251, 0.2, 0.3)

        def art(d):
            d.rectangle((8, 8, 247, 247), outline=(110, 32, 28), width=6)
            for y, s, t in ((52, 38, "KUCHNIA"), (104, 62, "ZUPA"), (158, 40, "12 – 14"), (206, 22, "wlasna miska!".replace("wl", "wł"))): d.text((128, y), t, font=font(s), fill=(34, 30, 28), anchor="mm")
        c = drawn(c, art)
    elif name == "sack": c = weave(cloth((134, 112, 76), 261, 0.5), 262, 0.16)
    elif name == "copper": c = weather(mix(fill((104, 62, 42)), (72, 112, 96), ramp(noise(56, 271), 0.42, 0.58)), 272, 0.15, 0.5)
    elif name == "glass": c = fill((52, 60, 58)) * (0.7 + 0.7 * noise(70, 281)[..., None])
    elif name == "gauge":
        c = weather(fill((182, 176, 156)), 291, 0.2, 0.2)

        def art(d):
            d.ellipse((6, 6, 249, 249), outline=(120, 92, 44), width=14)
            for k in range(11): t = np.radians(135 + 27 * k); d.line([(128 + r * np.cos(t), 128 + r * np.sin(t)) for r in (78, 100)], fill=(150, 30, 26) if k > 7 else (30, 28, 27), width=6)
        c = drawn(c, art)
    elif name == "keys":        # piano keys, some gone
        k = np.floor(X * 14).astype(int); white = np.random.default_rng(301).random(15)[k] > 0.2; c = np.where(white[..., None], fill((176, 166, 140)), fill((44, 34, 26)))
        c = mix(c, (20, 19, 19), np.abs((X * 14) % 1 - 0.5) > 0.45); black = (np.abs((X * 14 + 0.5) % 1 - 0.5) < 0.28) & (Y < 0.6) & np.isin(np.floor(X * 14 + 0.5).astype(int) % 7, (1, 2, 4, 5, 6)); c = weather(mix(c, (18, 17, 17), black * 1.0), 302, 0.3)
    elif name == "stone": c = weather(fill((112, 106, 94)), 311, 0.4, 0.4)
    else: c = weather(fill((34, 31, 29)), 321, 0.2, 0.2)
    return np.dstack([np.clip(c, 0, 255), a * 255])


def rust_over(c, seed, amount):
    return mix(c, (88, 50, 30), ramp(noise(46, seed), 1 - amount, 1 - amount + 0.08))


def main():
    sheet = np.zeros((N * ROWS, N * COLS, 4))
    for k, name in enumerate(CELLS):
        y, x = divmod(k, COLS); sheet[y * N:(y + 1) * N, x * N:(x + 1) * N] = cell(name)
    out = (sys.argv[1] + "/") if len(sys.argv) > 1 else OUT
    os.makedirs(out, exist_ok=True)
    Image.fromarray(sheet.astype("uint8"), "RGBA").save(out + "T_WAR_LCT_Atlas.png")
    view = Image.new("RGB", (N * COLS, N * ROWS), (255, 0, 255)); img = Image.open(out + "T_WAR_LCT_Atlas.png"); view.paste(img, mask=img.split()[3]); view.save(out + "T_WAR_LCT_Atlas_view.jpg", quality=88)
    print("wrote", out)


if __name__ == "__main__":
    main()
