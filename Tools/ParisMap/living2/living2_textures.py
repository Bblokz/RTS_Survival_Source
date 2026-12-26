"""T_ParisLiving2_Atlas (2048, 4 x 4 cells of 512, alpha = cut-out of torn cloth). Same tools as the first set (living_textures.py).
    python living2_textures.py    ->  Saved/Paris/living2/textures/T_ParisLiving2_Atlas.png"""
import os, sys
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../living"))
import living_textures as lt
lt.N = N = 512
from living_textures import noise, fill, mix, ramp, weather, rusted, stripes, torn, font, lettered

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/textures/T_ParisLiving2_Atlas.png"
CELLS = ["qbanner", "velvet", "zinc", "silk", "tarp", "plastic", "news", "poster",
         "dial", "millred", "brick", "sticks", "steel", "rust", "wood", "swatch"]
SWATCHES = {"ivory": (178, 166, 142), "red": (112, 36, 30), "olive": (74, 76, 54), "black": (26, 25, 25), "white": (196, 192, 182), "blue": (44, 60, 82),
            "pigeon": (104, 107, 114), "pigeon_neck": (58, 74, 76), "pigeon_dark": (50, 51, 57), "pigeon_pale": (150, 150, 152), "beak": (110, 84, 70), "soot": (34, 31, 29),
            "sand": (142, 122, 92), "rope": (96, 82, 62), "storkred": (150, 52, 30), "lamp": (250, 226, 170)}
Y = (np.arange(N) / N)[:, None].repeat(N, 1)
X = (np.arange(N) / N)[None, :].repeat(N, 0)


def cell(name):
    a = np.ones((N, N))
    if name == "qbanner":           # Harvest's cloth on a dead house: dirty cream, black bands, the sign of the quarantine
        c = weather(fill((184, 170, 138)), 1131, 0.30, 0.55)

        def art(d):
            k = (28, 25, 24); r = (132, 34, 26)
            d.rectangle((0, 0, 512, 34), fill=r); d.rectangle((0, 466, 512, 512), fill=r)
            for j in range(-1, 14): d.polygon([(j * 48, 512), (j * 48 + 22, 512), (j * 48 + 60, 466), (j * 48 + 38, 466)], fill=k)
            d.ellipse((126, 62, 386, 322), fill=r); d.ellipse((150, 86, 362, 298), fill=(188, 172, 138))
            d.ellipse((186, 104, 326, 232), fill=k); d.rectangle((214, 214, 298, 276), fill=k)
            for x0 in (204, 262): d.ellipse((x0, 146, x0 + 44, 196), fill=(188, 172, 138))
            for x0 in (232, 254, 276): d.line((x0, 236, x0, 276), fill=(188, 172, 138), width=5)
            d.text((256, 370), "КАРАНТИН", font=font(66), fill=k, anchor="mm"); d.text((256, 432), "ЗОНА 3", font=font(48), fill=r, anchor="mm")
        soil = np.clip(c.mean(axis=2, keepdims=True) / 165.0, 0.45, 1.15)
        c = lettered(c, art) * (0.35 + 0.65 * soil)
        c = mix(c, (40, 36, 33), 0.75 * ramp(noise(120, 1140), 0.62, 0.80))
        a = torn(1133, 0.10, 0.215, 0.06)
    elif name == "velvet":          # a curtain that hung in a drawing room: wine red, bleached in stripes along its folds
        f = 0.5 + 0.5 * np.sin(X * 2 * np.pi * 7 + 1.2 * noise(200, 1201))
        c = mix(fill((116, 28, 32)), (158, 78, 62), 0.7 * f * ramp(Y, 0.0, 0.8))
        c = weather(c * (0.62 + 0.5 * f)[..., None], 1202, 0.22, 0.45)
        c[(Y > 0.90) & (Y < 0.93)] = (150, 116, 58)
        a = torn(1204, 0.17, 0.19, 0.10)
    elif name == "zinc":            # roof sheet: standing seams run down the sheet, rust at the nails
        s = (X * 5) % 1.0
        c = mix(fill((132, 140, 146)), (176, 182, 184), ramp(noise(90, 1301), 0.4, 0.7))
        c = weather(c, 1302, 0.25, 0.5) * (1.0 - 0.50 * (s < 0.05) + 0.28 * ((s > 0.05) & (s < 0.09)))[..., None]
        c = mix(c, (104, 60, 34), 0.9 * ramp(noise(70, 1305) + 0.25 * np.maximum(0, 0.18 - Y) + 0.12 * (Y > 0.94), 0.62, 0.74))
    elif name == "silk":            # one gore of a supply parachute; V 0 = the top
        c = weather(fill((196, 186, 162)), 1401, 0.25, 0.32)
        c = mix(c, (186, 84, 34), 0.85 * ((X > 0.5) & (Y > 0.18)).astype(float))
        c *= (1 - 0.35 * (np.abs(X - 0.5) < 0.012) - 0.35 * (np.abs(X - 0.5) > 0.485) - 0.25 * (np.abs((Y * 5) % 1 - 0.5) > 0.485))[..., None]
        a = (noise(60, 1404) < 0.80).astype(float)
    elif name == "tarp":            # army canvas with sewn patches and a stencil
        c = weather(fill((92, 94, 66)), 1501, 0.42, 0.45)
        for (x0, y0, w, h, k) in ((.08, .12, .22, .18, (108, 104, 74)), (.62, .55, .26, .20, (76, 80, 58)), (.34, .74, .16, .14, (120, 110, 82))):
            m = (X > x0) & (X < x0 + w) & (Y > y0) & (Y < y0 + h); c[m] = 0.5 * c[m] + 0.5 * np.array(k)
            e = m & ((np.abs(X - x0) < .006) | (np.abs(X - x0 - w) < .006) | (np.abs(Y - y0) < .006) | (np.abs(Y - y0 - h) < .006)); c[e] *= 0.5
        c = lettered(c, lambda d: (d.text((256, 256), "7-Й ПОСТ", font=font(70), fill=(168, 158, 124), anchor="mm")))
        c *= (0.80 + 0.35 * noise(80, 1509))[..., None]
        a = torn(1505, 0.05, 0.16, 0.0)
    elif name == "plastic":         # quarantine sheeting: pale film, warning bands top and bottom
        c = weather(fill((172, 166, 140)), 1601, 0.25, 0.65)
        c = mix(c, (214, 208, 184), 0.5 * ramp(np.abs(np.sin(X * 23 + 6 * noise(160, 1603))), 0.86, 1.0))
        g = ((X * 10 + Y * 10) % 1.0) > 0.5
        for lo, hi in ((0.0, 0.14), (0.66, 0.78)):
            b = (Y >= lo) & (Y < hi); c[b & g] = (184, 140, 34); c[b & ~g] = (30, 27, 25)
        c *= (0.70 + 0.55 * noise(110, 1605))[..., None]
        a = torn(1607, 0.20, 0.235, 0.0)
    elif name == "news":            # 2 x 2 sheets of an old newspaper
        c = weather(fill((186, 176, 150)), 1701, 0.2, 0.2)

        def page(d):
            for i, head in enumerate(("PARIS FERMÉE", "LE FLÉAU", "ÉVACUATION", "DERNIER MÉTRO")):
                x0, y0 = (i % 2) * 256, (i // 2) * 256
                d.text((x0 + 128, y0 + 34), head, font=font(26), fill=(34, 31, 30), anchor="mm"); d.line((x0 + 14, y0 + 56, x0 + 242, y0 + 56), fill=(60, 55, 50), width=3)
                for col in range(4):
                    for r in range(16):
                        if col < 2 and r < 7 and i % 2 == 0: continue
                        d.line((x0 + 16 + col * 58, y0 + 70 + r * 11, x0 + 66 + col * 58 - (r * 7 + i * 5) % 17, y0 + 70 + r * 11), fill=(96, 90, 80), width=4)
                if i % 2 == 0: d.rectangle((x0 + 16, y0 + 68, x0 + 124, y0 + 140), fill=(84, 78, 72))
        c = lettered(c, page)
    elif name == "poster":          # wrap of an advertising column: layers of bills, torn
        c = weather(fill((150, 138, 112)), 1801, 0.3, 0.5)

        def bills(d):
            for (x0, y0, w, h, bg, fg, text, size) in ((6, 60, 150, 300, (142, 44, 34), (208, 188, 140), "BAL", 62), (160, 30, 160, 250, (40, 66, 84), (214, 196, 150), "CIRQUE", 34),
                                                     (326, 70, 176, 330, (176, 132, 46), (36, 30, 28), "OPÉRA", 44), (166, 292, 150, 180, (180, 168, 138), (120, 34, 28), "1945", 50), (10, 372, 140, 110, (50, 78, 62), (206, 190, 150), "VIN", 44)):
                d.rectangle((x0, y0, x0 + w, y0 + h), fill=bg); d.ellipse((x0 + w * .2, y0 + h * .36, x0 + w * .8, y0 + h * .36 + w * .6), fill=tuple(int(.6 * v + .4 * u) for v, u in zip(bg, fg)))
                d.text((x0 + w / 2, y0 + h * .17), text, font=font(size), fill=fg, anchor="mm"); d.line((x0 + 12, y0 + h * .88, x0 + w - 12, y0 + h * .88), fill=fg, width=5)
        c = lettered(c, bills)
        c = mix(c, (158, 148, 124), ramp(noise(80, 1805), 0.60, 0.63)); c = weather(c, 1806, 0.28, 0.6)
    elif name == "dial":            # station clock, broken glass at the rim
        c = weather(fill((190, 180, 152)), 1901, 0.3, 0.3)

        def face(d):
            k = (26, 24, 23)
            for h, t in enumerate(("XII", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X", "XI")):
                q = np.radians(30 * h - 90); d.text((256 + 180 * np.cos(q), 256 + 180 * np.sin(q)), t, font=font(44, "timesbd.ttf"), fill=k, anchor="mm")
            for m in range(60):
                q = np.radians(6 * m); r = 216 if m % 5 else 208
                d.line((256 + r * np.cos(q), 256 + r * np.sin(q), 256 + 232 * np.cos(q), 256 + 232 * np.sin(q)), fill=k, width=3 if m % 5 else 8)
            d.ellipse((18, 18, 494, 494), outline=k, width=7); d.ellipse((108, 108, 404, 404), outline=(90, 80, 66), width=3)
        c = lettered(c, face); c = mix(c, (92, 60, 40), 0.85 * ramp(noise(80, 1904), 0.66, 0.74)); c = weather(c, 1905, 0.15, 0.35)
    elif name == "millred":
        g = ((X * 9) % 1.0) < 0.07
        c = weather(mix(fill((128, 34, 28)), (92, 74, 58), ramp(noise(60, 2001), 0.58, 0.66)), 2002, 0.25, 0.55); c[g] *= 0.4
    elif name == "brick":
        r = np.floor(Y * 26); u = (X * 9 + 0.5 * (r % 2)); m = ((Y * 26) % 1 < 0.13) | (u % 1 < 0.05)
        tone = np.random.default_rng(2101).random((40, 40))[(r % 40).astype(int), (np.floor(u) % 40).astype(int)]
        c = weather(mix(fill((108, 60, 46)), (142, 92, 70), tone), 2102, 0.3, 0.5); c[m] = c[m] * 0.4 + np.array((120, 112, 98)) * 0.4
    elif name == "sticks":
        rng = np.random.default_rng(2201); im = Image.new("RGB", (N, N), (46, 38, 30)); d = ImageDraw.Draw(im)
        for k in range(900):
            x, y, q, l = rng.random() * N, rng.random() * N, rng.normal(0, 0.45), rng.uniform(40, 130); t = rng.uniform(.55, 1.25)
            d.line((x, y, x + l * np.cos(q), y + l * np.sin(q)), fill=tuple(int(v * t) for v in (122, 102, 76)), width=int(rng.integers(2, 6)))
        c = np.asarray(im).astype(float)
    elif name == "steel":
        c = rusted((84, 90, 74), 2301, 0.36)
    elif name == "rust":
        c = rusted((74, 58, 48), 2401, 0.55)
    elif name == "wood":
        g = np.asarray(Image.fromarray((np.random.default_rng(2501).random((N, 14)) * 255).astype("uint8")).resize((N, N), Image.BICUBIC)) / 255.0
        c = weather(mix(fill((112, 94, 74)), (62, 50, 40), g), 2502, 0.3)
    else:
        c = np.zeros((N, N, 3)); q = N // 4
        for k, rgb in enumerate(SWATCHES.values()):
            y, x = divmod(k, 4); c[y * q:(y + 1) * q, x * q:(x + 1) * q] = rgb
        c = c * (0.88 + 0.24 * noise(60, 2601)[..., None])
    return np.dstack([np.clip(c, 0, 255), a * 255])


if __name__ == "__main__":
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    sheet = np.zeros((N * 4, N * 4, 4))
    for k, name in enumerate(CELLS):
        y, x = divmod(k, 4); sheet[y * N:(y + 1) * N, x * N:(x + 1) * N] = cell(name)
    Image.fromarray(sheet.astype("uint8"), "RGBA").save(OUT)
    view = Image.new("RGB", (N * 4, N * 4), (255, 0, 255)); img = Image.open(OUT); view.paste(img, mask=img.split()[3])
    view.resize((1200, 1200)).save(OUT.replace(".png", "_view.jpg"), quality=88); print("wrote", OUT)
