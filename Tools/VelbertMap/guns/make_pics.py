"""Pictures that the painter puts on parts: switch panel of 1941, heat photographs, Shield road signs, dials.   python make_pics.py [panel|photo|sign|dial]"""
import math
import os
import sys

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = "V:/RR_Velbert/blender/guns/pics/"
os.makedirs(OUT, exist_ok=True)
F = "C:/Windows/Fonts/"
font = lambda n, s: ImageFont.truetype(F + n, s)  # noqa: E731
WANT = sys.argv[1:] or ["panel", "photo", "sign", "dial"]


def field(w, h, scale, seed, octaves=5):
    rng = np.random.default_rng(seed)
    out, amp, tot = np.zeros((h, w), np.float32), 1.0, 0
    for k in range(octaves):
        n = max(2, int(scale * 2 ** k))
        a = rng.random((max(2, int(n * h / w) + 1), n + 1)).astype(np.float32)
        out += amp * cv2.resize(a, (w, h), interpolation=cv2.INTER_CUBIC)
        tot += amp
        amp *= 0.5
    return out / tot


def hrm(name, h, r, m):
    cv2.imwrite(OUT + name + "_hrm.png", cv2.cvtColor((np.clip(np.stack([h, r, m], -1), 0, 1) * 255).astype(np.uint8), cv2.COLOR_RGB2BGR))


class Board:
    """Colour, height, roughness and metal drawn together."""

    def __init__(self, w, h, rgb, rough=0.55):
        self.s = (w, h)
        self.c = Image.new("RGB", self.s, rgb)
        self.h, self.r, self.m = Image.new("L", self.s, 60), Image.new("L", self.s, int(rough * 255)), Image.new("L", self.s, 0)
        self.d = [ImageDraw.Draw(i) for i in (self.c, self.h, self.r, self.m)]

    def shape(self, kind, xy, rgb, h=None, r=None, m=None, **kw):
        for d, v in zip(self.d, (rgb, h, None if r is None else int(r * 255), None if m is None else int(m * 255))):
            if v is not None:
                getattr(d, kind)(xy, fill=v, **kw)

    def text(self, xy, t, f, rgb, anchor="mm"):
        self.d[0].text(xy, t, font=f, fill=rgb, anchor=anchor)

    def save(self, name, dirt=0.25, seed=1):
        a = np.asarray(self.c, np.float32) / 255
        H, W = a.shape[:2]
        n = field(W, H, 5, seed)
        a = a * (0.72 + 0.5 * n)[..., None]
        k = np.clip((field(W, H, 9, seed + 1) - 0.56) * 6, 0, 1) * dirt
        a = a * (1 - k[..., None]) + np.float32([0.24, 0.19, 0.14]) * k[..., None]
        cv2.imwrite(OUT + name + ".png", cv2.cvtColor((np.clip(a, 0, 1) * 255).astype(np.uint8), cv2.COLOR_RGB2BGR))
        hh = np.asarray(self.h.filter(ImageFilter.GaussianBlur(1.2)), np.float32) / 255
        hrm(name, hh, np.asarray(self.r, np.float32) / 255 + 0.12 * (n - 0.5), np.asarray(self.m, np.float32) / 255 * (1 - k))


def panel(lit):
    b = Board(1024, 1024, (88, 98, 96), 0.42)
    f1, f2, f3 = font("bahnschrift.ttf", 40), font("bahnschrift.ttf", 27), font("bahnschrift.ttf", 58)
    b.shape("rectangle", (14, 14, 1010, 1010), (112, 122, 117), 90, 0.4)
    b.shape("rectangle", (60, 40, 964, 120), (30, 31, 31), 120, 0.3)
    b.text((512, 80), "ROTTBERG   LICHTANLAGE", f3, (214, 204, 172))
    # map of the hill: ring, sheds, gasometer
    b.shape("rectangle", (60, 150, 560, 520), (196, 184, 148), 110, 0.55)
    b.d[0].ellipse((95, 200, 525, 470), outline=(62, 54, 44), width=9)
    for k in range(40):
        a = k / 40 * 2 * math.pi
        x, y = 310 + 215 * math.cos(a), 335 + 135 * math.sin(a)
        b.d[0].line((x - 8 * math.cos(a), y - 8 * math.sin(a), x + 8 * math.cos(a), y + 8 * math.sin(a)), fill=(62, 54, 44), width=4)
    for x, y, w, h in ((180, 255, 130, 46), (190, 365, 120, 44), (345, 380, 90, 36)):
        b.d[0].rectangle((x, y, x + w, y + h), outline=(120, 50, 34), width=6, fill=(178, 142, 108))
    b.d[0].ellipse((370, 245, 460, 335), outline=(120, 50, 34), width=6, fill=(178, 142, 108))
    for x in (325, 345, 365):
        b.d[0].ellipse((x - 7, 262, x + 7, 276), fill=(60, 40, 34))
    on, off = ((255, 196, 96), (150, 60, 36))
    lamps = [(180, 240), (345, 240), (200, 430), (415, 440), (100, 335), (520, 335), (310, 205), (310, 465)]
    for k, (x, y) in enumerate(lamps):
        b.shape("ellipse", (x - 15, y - 15, x + 15, y + 15), (54, 52, 48), 170, 0.3, 0.9)
        b.shape("ellipse", (x - 10, y - 10, x + 10, y + 10), on if lit else off, 200, 0.15, 0)
    # two meters
    for k, (cx, t) in enumerate(((680, "VOLT"), (860, "AMPERE"))):
        b.shape("ellipse", (cx - 82, 170, cx + 82, 334), (38, 38, 37), 190, 0.3, 0.7)
        b.shape("ellipse", (cx - 68, 184, cx + 68, 320), (222, 214, 190), 130, 0.2)
        for q in range(11):
            a = math.radians(210 - 24 * q)
            b.d[0].line((cx + 46 * math.cos(a), 252 - 46 * math.sin(a), cx + 60 * math.cos(a), 252 - 60 * math.sin(a)), fill=(40, 36, 32), width=4)
        a = math.radians(80 if lit else 205)
        b.d[0].line((cx, 252, cx + 52 * math.cos(a), 252 - 52 * math.sin(a)), fill=(150, 30, 24), width=6)
        b.text((cx, 290), t, font("bahnschrift.ttf", 20), (50, 46, 40))
    b.shape("rectangle", (600, 370, 950, 520), (45, 47, 46), 130, 0.35)
    for k, t in enumerate(("FLAMMEN", "OFENGLUT", "SCHWEISSER")):
        b.shape("ellipse", (640 + 105 * k - 24, 400, 640 + 105 * k + 24, 448), (150, 142, 128), 210, 0.3, 1.0)
        b.shape("ellipse", (640 + 105 * k - 16, 408, 640 + 105 * k + 16, 440), on if lit else (110, 26, 20), 230, 0.2)
        b.text((640 + 105 * k, 480), t, font("bahnschrift.ttf", 19), (208, 198, 168))
    # two rows of knife switches
    names = ["RING", "BAHN", "HALLE 1", "HALLE 2", "HALLE 3", "KESSEL", "KAMINE", "GRUBE", "FEUER 1", "FEUER 2", "FEUER 3", "ALLES AUS"]
    for k, t in enumerate(names):
        x, y = 120 + (k % 6) * 157, 625 + (k // 6) * 200
        b.shape("rectangle", (x - 56, y - 72, x + 56, y + 72), (52, 47, 43), 150, 0.5)
        up = lit and k < 9
        for dx in (-26, 26):
            b.shape("rectangle", (x + dx - 8, y - 56, x + dx + 8, y - 36), (196, 138, 74), 210, 0.28, 1.0)
            b.shape("rectangle", (x + dx - 8, y + 36, x + dx + 8, y + 56), (196, 138, 74), 210, 0.28, 1.0)
            b.shape("rectangle", (x + dx - 5, y - 48 if up else y - 8, x + dx + 5, y + 10 if up else y + 48), (206, 150, 86), 235, 0.25, 1.0)
        yb = y - 26 if up else y + 22
        b.shape("rectangle", (x - 34, yb - 9, x + 34, yb + 9), (26, 23, 22), 250, 0.35)
        b.shape("ellipse", (x - 11, yb - 16, x + 11, yb + 16), (140, 30, 22) if k == 11 else (30, 27, 25), 255, 0.3)
        b.shape("rectangle", (x - 54, y + 78, x + 54, y + 108), (206, 196, 164), 160, 0.5)
        b.text((x, y + 93), t, font("bahnschrift.ttf", 22), (32, 29, 26))
    for x, y in ((34, 34), (990, 34), (34, 990), (990, 990), (512, 34), (512, 990)):
        b.shape("ellipse", (x - 13, y - 13, x + 13, y + 13), (160, 154, 142), 230, 0.35, 1.0)
        b.d[0].line((x - 9, y - 5, x + 9, y + 5), fill=(60, 56, 50), width=4)
    b.save("panel_%d" % lit, 0.35, 11)


def heat_map(v):
    """Night-vision plate palette: black, violet, red, orange, white."""
    stops = np.float32([[0.02, 0.02, 0.06], [0.13, 0.07, 0.34], [0.50, 0.08, 0.42], [0.86, 0.26, 0.16], [0.99, 0.68, 0.18], [1.0, 0.97, 0.82]])
    x = np.clip(v, 0, 1) * (len(stops) - 1)
    i = np.clip(x.astype(int), 0, len(stops) - 2)
    t = (x - i)[..., None]
    return stops[i] * (1 - t) + stops[i + 1] * t


def photo(k, year):
    """The same hill every year: a cold hill, then warm threads that reach for the ring where the fires once burned."""
    W, H = 512, 384
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    x, y = (x - W / 2) / 190, (y - H / 2) / 190
    n = field(W, H, 6, 5)
    r = np.hypot(x * 0.95, y * 1.35) * (1 + 0.45 * (field(W, H, 3, 8) - 0.5))
    hill = 0.30 - 0.12 * np.clip(r, 0, 2) + 0.16 * (n - 0.5)
    hill += 0.10 * (np.abs(r - 0.92) < 0.025)
    dry = np.abs(x - 1.05 - 0.15 * np.sin(y * 4)) < 0.10
    hill = np.where(dry, 0.06 + 0.1 * n, hill)
    a = k / 11
    # threads grow from the ravine and the south edge towards the ring
    rng = np.random.default_rng(21)
    glow = np.zeros((H, W), np.float32)
    canvas = np.zeros((H, W), np.uint8)
    for q in range(26):
        ang = rng.uniform(-0.9, 1.4) if q % 2 else rng.uniform(0.6, 2.6)
        p = np.array([W / 2 + 330 * math.cos(ang), H / 2 + 260 * math.sin(ang)])
        aim = np.array([W / 2 + rng.uniform(-70, 70), H / 2 + rng.uniform(-45, 45)])
        steps = int(60 * np.clip(a * 1.25 - rng.uniform(0, 0.35), 0, 1))
        pts = [p.copy()]
        for _ in range(steps):
            d = aim - p
            d = d / max(np.linalg.norm(d), 1) + rng.normal(0, 0.55, 2)
            p = p + d * 5.6
            pts.append(p.copy())
        for i in range(len(pts) - 1):
            cv2.line(canvas, tuple(int(v) for v in pts[i]), tuple(int(v) for v in pts[i + 1]), 255, max(1, int(4 - 3 * i / 60)))
    glow = cv2.GaussianBlur(canvas.astype(np.float32) / 255, (0, 0), 1.6) + 1.6 * cv2.GaussianBlur(canvas.astype(np.float32) / 255, (0, 0), 11)
    core = np.exp(-((x + 0.02) ** 2 + (y * 1.3) ** 2) * 5) * max(0, a - 0.55) * 1.5
    v = np.clip(hill + (0.25 + 0.55 * a) * glow + core, 0, 1)
    v = v + np.random.default_rng(k).normal(0, 0.02, v.shape)
    im = (np.clip(heat_map(v), 0, 1) * 255).astype(np.uint8)
    p = Image.new("RGB", (600, 520), (186, 178, 156))
    p.paste(Image.fromarray(im), (44, 40))
    d = ImageDraw.Draw(p)
    d.rectangle((44, 40, 44 + W, 40 + H), outline=(40, 36, 32), width=3)
    for q in range(1, 4):
        d.line((44 + q * 128, 40, 44 + q * 128, 52), fill=(230, 230, 220), width=2)
        d.line((44, 40 + q * 96, 56, 40 + q * 96), fill=(230, 230, 220), width=2)
    d.text((300, 474), str(year), font=font("courbd.ttf", 74), fill=(36, 32, 36), anchor="mm")
    p.save(OUT + "photo_%d.png" % k)
    h = np.full((520, 600), 0.35, np.float32)
    h[36:430, 40:560] = 0.45
    r = np.full((520, 600), 0.75, np.float32)
    r[40:424, 44:556] = 0.24
    hrm("photo_%d" % k, h, r, np.zeros_like(h))


def cork():
    a = np.float32([0.50, 0.36, 0.22]) * (0.6 + 0.8 * field(512, 512, 90, 3, 3))[..., None]
    cv2.imwrite(OUT + "photo_12.png", cv2.cvtColor((np.clip(a, 0, 1) * 255).astype(np.uint8), cv2.COLOR_RGB2BGR))
    # hand-drawn map of the same hill with a red ring round it
    p = Image.new("RGB", (768, 576), (164, 154, 126))
    d = ImageDraw.Draw(p)
    n = field(768, 576, 4, 17)
    for lev in np.arange(0.3, 0.75, 0.035):
        e = (np.abs(n - lev) < 0.0022)
        ys, xs = np.nonzero(e)
        for xx, yy in zip(xs[::2], ys[::2]):
            d.point((int(xx), int(yy)), fill=(136, 104, 66))
    d.line([(560 + 30 * math.sin(t / 60), t) for t in range(0, 576, 8)], fill=(86, 112, 128), width=12)
    d.ellipse((210, 170, 470, 360), outline=(168, 34, 26), width=9)
    d.line((40, 520, 330, 330), fill=(168, 34, 26), width=6)
    d.text((340, 390), "СЮДА ТЯНЕТ", font=font("courbd.ttf", 38), fill=(168, 34, 26), anchor="mm")
    p.save(OUT + "photo_13.png")


STAR = [(0.0, -1.0)]


def emblem(d, cx, cy, r, col, bg):
    """Director of Shield in one colour of stencil: shield outline with a star."""
    pts = [(-0.80, -0.92), (0.80, -0.92), (0.80, 0.10), (0.52, 0.62), (0.0, 1.0), (-0.52, 0.62), (-0.80, 0.10)]
    d.polygon([(cx + x * r, cy + y * r) for x, y in pts], fill=col)
    d.polygon([(cx + x * r * 0.80, cy + y * r * 0.82) for x, y in pts], fill=bg)
    st = []
    for k in range(10):
        a, q = -math.pi / 2 + k * math.pi / 5, 0.52 if k % 2 == 0 else 0.21
        st.append((cx + q * r * math.cos(a), cy - 0.05 * r + q * r * math.sin(a)))
    d.polygon(st, fill=col)
    d.rectangle((cx - 0.05 * r, cy + 0.66 * r, cx + 0.05 * r, cy + 1.02 * r), fill=bg)      # bridges of the stencil
    d.rectangle((cx - 0.05 * r, cy - 0.95 * r, cx + 0.05 * r, cy - 0.70 * r), fill=bg)


def signs():
    grey, ochre, white, dark = (92, 104, 84), (170, 138, 74), (218, 212, 192), (38, 37, 34)

    def base(w, h, bg, rim):
        p = Image.new("RGB", (w, h), bg)
        ImageDraw.Draw(p).rectangle((14, 14, w - 15, h - 15), outline=rim, width=8)
        return p, ImageDraw.Draw(p)
    p, d = base(1024, 384, grey, white)                                                     # 0 way to the guns
    emblem(d, 150, 188, 128, white, grey)
    d.text((570, 130), "БАТАРЕЯ 3", font=font("bahnschrift.ttf", 124), fill=white, anchor="mm")
    d.text((520, 280), "0,4 КМ", font=font("bahnschrift.ttf", 92), fill=ochre, anchor="mm")
    d.polygon([(760, 262), (900, 262), (900, 232), (982, 282), (900, 332), (900, 302), (760, 302)], fill=white)
    p.save(OUT + "sign_0.png")
    p, d = base(768, 512, ochre, dark)                                                      # 1 ammunition, no fire
    d.text((384, 120), "СНАРЯДЫ", font=font("bahnschrift.ttf", 138), fill=dark, anchor="mm")
    d.text((384, 270), "ОГОНЬ И ФАРЫ", font=font("bahnschrift.ttf", 88), fill=dark, anchor="mm")
    d.text((384, 380), "ЗАПРЕЩЕНЫ", font=font("bahnschrift.ttf", 92), fill=dark, anchor="mm")
    p.save(OUT + "sign_1.png")
    p, d = base(512, 512, grey, white)                                                      # 2 emblem alone
    emblem(d, 256, 246, 200, white, grey)
    p.save(OUT + "sign_2.png")
    p, d = base(1024, 256, white, dark)                                                     # 3 place name, Cyrillic, old name shines through
    d.text((512, 116), "ФЕЛЬБЕРТ", font=font("bahnschrift.ttf", 142), fill=dark, anchor="mm")
    d.text((512, 214), "Velbert", font=font("bahnschrift.ttf", 46), fill=(120, 116, 104), anchor="mm")
    p.save(OUT + "sign_3.png")
    p, d = base(512, 640, white, (140, 60, 40))                                             # 4 duds
    d.text((256, 110), "ACHTUNG", font=font("bahnschrift.ttf", 96), fill=(140, 40, 28), anchor="mm")
    d.text((256, 200), "BLINDGÄNGER", font=font("bahnschrift.ttf", 70), fill=dark, anchor="mm")
    d.ellipse((186, 270, 326, 400), fill=dark)
    d.rectangle((216, 380, 296, 440), fill=dark)
    d.ellipse((208, 318, 244, 354), fill=white)
    d.ellipse((268, 318, 304, 354), fill=white)
    d.line((120, 450, 392, 560), fill=dark, width=24)
    d.line((392, 450, 120, 560), fill=dark, width=24)
    p.save(OUT + "sign_4.png")
    p, d = base(768, 384, grey, ochre)                                                      # 5 lights out
    d.text((384, 120), "СВЕТ ГАСИТЬ", font=font("bahnschrift.ttf", 112), fill=white, anchor="mm")
    d.text((384, 262), "ЩИТ ВИДИТ", font=font("bahnschrift.ttf", 98), fill=ochre, anchor="mm")
    p.save(OUT + "sign_5.png")
    p, d = base(640, 384, grey, white)                                                      # 6 post
    emblem(d, 120, 190, 92, white, grey)
    d.text((410, 135), "ПОСТ 7", font=font("bahnschrift.ttf", 110), fill=white, anchor="mm")
    d.text((410, 265), "ТЕПЛО", font=font("bahnschrift.ttf", 90), fill=ochre, anchor="mm")
    p.save(OUT + "sign_6.png")
    p, d = base(640, 384, grey, white)                                                      # 8 the bunker
    emblem(d, 120, 190, 92, white, grey)
    d.text((410, 135), "БУНКЕР 2", font=font("bahnschrift.ttf", 92), fill=white, anchor="mm")
    d.text((410, 265), "СВЕТ", font=font("bahnschrift.ttf", 100), fill=ochre, anchor="mm")
    p.save(OUT + "sign_8.png")
    p, d = base(640, 640, ochre, dark)                                                      # 7 weight limit of the pad road
    d.ellipse((90, 90, 550, 550), fill=white, outline=dark, width=22)
    d.text((320, 300), "60", font=font("bahnschrift.ttf", 260), fill=dark, anchor="mm")
    d.text((320, 450), "Т", font=font("bahnschrift.ttf", 90), fill=dark, anchor="mm")
    p.save(OUT + "sign_7.png")


def dials():
    for k in range(4):
        b = Board(256, 256, (36, 37, 36), 0.35)
        b.shape("ellipse", (12, 12, 244, 244), (150, 140, 120), 190, 0.3, 0.9)
        b.shape("ellipse", (30, 30, 226, 226), (218, 210, 184) if k % 2 == 0 else (32, 34, 33), 120, 0.18)
        ink = (30, 28, 26) if k % 2 == 0 else (206, 200, 170)
        for q in range(24 if k > 1 else 12):
            a = math.radians(q * (15 if k > 1 else 30))
            b.d[0].line((128 + 74 * math.cos(a), 128 + 74 * math.sin(a), 128 + 92 * math.cos(a), 128 + 92 * math.sin(a)), fill=ink, width=5)
        a = math.radians(40 + 97 * k)
        b.d[0].line((128, 128, 128 + 78 * math.cos(a), 128 + 78 * math.sin(a)), fill=(176, 44, 30), width=8)
        b.shape("ellipse", (118, 118, 138, 138), (160, 150, 130), 230, 0.3, 1.0)
        b.save("dial_%d" % k, 0.3, 30 + k)


if "panel" in WANT:
    panel(0), panel(1)
if "photo" in WANT:
    for k in range(12):
        photo(k, 1953 + 2 * k + (1 if k == 11 else 0))
    cork()
if "sign" in WANT:
    signs()
if "dial" in WANT:
    dials()
print("pics", len(os.listdir(OUT)))
