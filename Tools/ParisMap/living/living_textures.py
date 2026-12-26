"""T_ParisLiving_Atlas (1024, 4 x 4 cells, alpha = cut-out of torn cloth). Pillow + numpy, no outside sources.
    python living_textures.py    ->  Saved/Paris/living/textures/T_ParisLiving_Atlas.png
Cells, left to right, top to bottom: CELLS below; the mesh generator reads the same names."""
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living/textures/T_ParisLiving_Atlas.png"
N = 256
CELLS = ["rust", "green", "shutter", "brass",
         "awning", "canopy", "quarantine", "pennant",
         "metro", "arret", "steel", "hazard",
         "wood", "glass", "swatch", "mirror"]
RNG = np.random.default_rng(19441)


def noise(scale, seed, octaves=4):
    rng = np.random.default_rng(seed)
    total = np.zeros((N, N))
    amp, norm = 1.0, 0.0
    for o in range(octaves):
        size = max(2, int(N / scale * 2 ** o))
        size = min(size, N)
        img = Image.fromarray((rng.random((size, size)) * 255).astype("uint8")).resize((N, N), Image.BICUBIC)
        total += amp * np.asarray(img) / 255.0
        norm += amp
        amp *= 0.55
    return total / norm


def fill(rgb):
    return np.ones((N, N, 3)) * np.array(rgb, float)


def mix(a, b, m):
    return a * (1 - m[..., None]) + np.array(b, float) * m[..., None]


def ramp(x, lo, hi):
    return np.clip((x - lo) / (hi - lo), 0, 1)


def weather(c, seed, dust=0.35, streak=0.35):
    """Soot running down, dust, fine grain: everything here stood outside since 1945."""
    c = c * (0.72 + 0.56 * noise(90, seed)[..., None])
    s = np.asarray(Image.fromarray((np.random.default_rng(seed + 1).random((3, N)) * 255).astype("uint8")).resize((N, N), Image.BICUBIC)) / 255.0
    c = mix(c, (38, 35, 32), streak * ramp(s * noise(60, seed + 2), 0.28, 0.6))
    c = mix(c, (134, 124, 108), dust * ramp(noise(50, seed + 3), 0.5, 0.75))
    return c * (0.93 + 0.14 * np.random.default_rng(seed + 4).random((N, N, 1)))


def rusted(base, seed, amount):
    c = fill(base)
    r = ramp(noise(46, seed), 1 - amount, 1 - amount + 0.10)
    c = mix(c, (92, 52, 30), r)
    c = mix(c, (52, 32, 24), ramp(noise(24, seed + 9), 0.56, 0.7) * r)
    return weather(c, seed + 20, 0.25)


def stripes(a, b, count, seed):
    x = np.arange(N) / N * count
    m = ((x % 1.0) > 0.5).astype(float)[None, :].repeat(N, 0)
    return weather(mix(fill(a), b, m), seed, 0.45, 0.5)


def torn(alpha_seed, hem=0.10, holes=0.0, sides=0.0):
    """1 = cloth. V runs down the image: the hem is at the bottom."""
    y = (np.arange(N) / N)[:, None].repeat(N, 1)
    x = (np.arange(N) / N)[None, :].repeat(N, 0)
    edge = np.asarray(Image.fromarray((np.random.default_rng(alpha_seed).random((1, 26)) * 255).astype("uint8")).resize((N, N), Image.BILINEAR)) / 255.0
    a = (y < 1 - hem * (0.15 + 1.6 * edge ** 2)).astype(float)
    if sides:
        e2 = np.asarray(Image.fromarray((np.random.default_rng(alpha_seed + 5).random((22, 1)) * 255).astype("uint8")).resize((N, N), Image.BILINEAR)) / 255.0
        a *= (x < 1 - sides * (0.1 + 1.7 * e2 ** 2))
    if holes:
        a *= (noise(52, alpha_seed + 7) < 1 - holes)
    return a


def font(size, name="ariblk.ttf"):
    return ImageFont.truetype("C:/Windows/Fonts/" + name, size)


def lettered(c, draw_fn):
    img = Image.fromarray(np.clip(c, 0, 255).astype("uint8"))
    draw_fn(ImageDraw.Draw(img))
    return np.asarray(img).astype(float)


def cell(name):
    a = np.ones((N, N))
    if name == "rust":
        c = rusted((74, 58, 48), 11, 0.55)
    elif name == "green":
        c = rusted((44, 68, 54), 31, 0.42)
    elif name == "shutter":     # louvres run across; 14 slats with a dark gap under each
        c = rusted((150, 154, 146), 51, 0.30)
        y = (np.arange(N) / N * 14) % 1.0
        c = c * (1 - 0.62 * (y > 0.72))[:, None, None] * (0.82 + 0.25 * (1 - y))[:, None, None]
    elif name == "brass":
        c = weather(mix(fill((120, 92, 44)), (70, 104, 86), ramp(noise(40, 71), 0.45, 0.62)), 72, 0.2)
    elif name == "awning":
        c, a = stripes((104, 48, 40), (158, 147, 126), 7, 91), torn(92, 0.16, 0.30)
    elif name == "canopy":
        c, a = stripes((54, 68, 80), (158, 146, 120), 4, 111), torn(112, 0.05, 0.30)
    elif name == "quarantine":
        c = weather(fill((156, 126, 48)), 131, 0.35, 0.55)
        mean = c.mean(axis=2, keepdims=True) / 130.0

        def art(d):
            d.rectangle((0, 0, 255, 34), fill=(30, 27, 25))
            d.rectangle((0, 222, 255, 255), fill=(30, 27, 25))
            for k in range(-1, 9):          # hazard slashes in the bands
                for y0 in (0, 222):
                    d.polygon([(k * 40, y0 + 34), (k * 40 + 18, y0 + 34), (k * 40 + 38, y0), (k * 40 + 20, y0)], fill=(168, 134, 44))
            d.text((128, 72), "КАРАНТИН", font=font(38), fill=(30, 27, 25), anchor="mm")
            d.ellipse((92, 98, 164, 164), fill=(30, 27, 25))        # skull
            d.rectangle((106, 156, 150, 182), fill=(30, 27, 25))
            for x0 in (103, 134):
                d.ellipse((x0, 118, x0 + 20, 142), fill=(168, 134, 44))
            for x0 in (115, 127, 139):
                d.line((x0, 164, x0, 182), fill=(168, 134, 44), width=3)
            d.text((128, 204), "ХОД ЗАПРЕЩЁН".replace("ХОД", "ВХОД"), font=font(20), fill=(30, 27, 25), anchor="mm")
        c = lettered(c, art) * (0.75 + 0.25 * np.clip(mean, 0.4, 1.3))
        a = torn(133, 0.07, 0.24, 0.16)
    elif name == "pennant":
        c, a = stripes((116, 46, 36), (160, 150, 130), 2, 151), np.ones((N, N))
    elif name in ("metro", "arret"):
        c = rusted((30, 58, 50) if name == "metro" else (36, 44, 76), 171 if name == "metro" else 176, 0.24)
        cream = (202, 176, 112) if name == "metro" else (196, 190, 172)

        def sign(d):
            d.rectangle((5, 45, 250, 210), outline=cream, width=6)
            if name == "metro":
                d.text((128, 104), "MÉTRO", font=font(56), fill=cream, anchor="mm")
                d.text((128, 170), "POLITAIN", font=font(40), fill=cream, anchor="mm")
            else:
                d.text((128, 102), "ARRÊT", font=font(54), fill=cream, anchor="mm")
                d.text((128, 170), "TRAMWAY", font=font(36), fill=cream, anchor="mm")
        c = lettered(c, sign)
        c = mix(c, (92, 52, 30), ramp(noise(40, 179 if name == "metro" else 181), 0.68, 0.76))
        c = weather(c, 185, 0.18, 0.4)
    elif name == "steel":
        c = rusted((84, 88, 74), 201, 0.34)
    elif name == "hazard":
        g = (np.add.outer(np.arange(N), np.arange(N)) / 48.0) % 1.0
        c = weather(mix(fill((172, 136, 40)), (28, 26, 25), (g > 0.5).astype(float)), 211, 0.3, 0.4)
        c = mix(c, (88, 52, 32), ramp(noise(44, 213), 0.60, 0.68))
    elif name == "wood":
        g = np.asarray(Image.fromarray((np.random.default_rng(221).random((N, 10)) * 255).astype("uint8")).resize((N, N), Image.BICUBIC)) / 255.0
        c = weather(mix(fill((104, 88, 70)), (62, 50, 40), g), 222, 0.3)
    elif name == "glass":       # left half sickly amber (dosage glass), right half dead lamp glass
        c = fill((122, 88, 34))
        c[:, N // 2:] = (150, 146, 128)
        c = c * (0.6 + 0.7 * noise(70, 231)[..., None])
    elif name == "swatch":      # 4 x 4 flat colours, see SWATCH
        c = np.zeros((N, N, 3))
        for k, rgb in enumerate(SWATCHES.values()):
            y, x = divmod(k, 4)
            c[y * 64:(y + 1) * 64, x * 64:(x + 1) * 64] = rgb
        c = c * (0.86 + 0.28 * noise(30, 241)[..., None])
    else:                       # mirror: carousel panels, blind glass in a gilt frame
        c = weather(fill((112, 118, 116)), 251, 0.4)
        c[:26] = c[-26:] = (128, 94, 44)
        c[:, :26] = c[:, -26:] = (128, 94, 44)
        c = c * (0.7 + 0.6 * noise(26, 252)[..., None])
    return np.dstack([np.clip(c, 0, 255), a * 255])


SWATCHES = {"ivory": (178, 166, 142), "red": (112, 36, 30), "gold": (138, 100, 42), "black": (26, 25, 25),
            "rubber": (40, 38, 36), "plum": (58, 26, 48), "blue": (44, 60, 82), "white": (190, 186, 176),
            "pigeon": (96, 98, 104), "pigeon_neck": (58, 72, 74), "pigeon_dark": (44, 45, 50), "pigeon_pale": (140, 140, 142),
            "beak": (110, 84, 70), "soot": (34, 31, 29), "sand": (142, 122, 92), "rope": (96, 82, 62)}


def main():
    sheet = np.zeros((N * 4, N * 4, 4))
    for k, name in enumerate(CELLS):
        y, x = divmod(k, 4)
        sheet[y * N:(y + 1) * N, x * N:(x + 1) * N] = cell(name)
    # colour under the cut-out stays the cloth's own, so mips do not pull in a dark rim
    Image.fromarray(sheet.astype("uint8"), "RGBA").save(OUT)
    view = Image.new("RGB", (N * 4, N * 4), (255, 0, 255))
    img = Image.open(OUT)
    view.paste(img, mask=img.split()[3])
    view.save(OUT.replace(".png", "_view.jpg"), quality=88)
    print("wrote", OUT)


if __name__ == "__main__":
    main()
