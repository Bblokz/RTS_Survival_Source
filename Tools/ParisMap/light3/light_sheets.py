"""Sheets of the light designs: one 2 x 2 per view, one overview, and numbers (brightness, how much violet).   python light_sheets.py [raw folder] [out folder]"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
R = "D:/UE5Projects/RTS_Survival/Saved/Paris/light3/"
RAW, OUT = (sys.argv[1] if len(sys.argv) > 1 else R + "raw/"), (sys.argv[2] if len(sys.argv) > 2 else R)
NAMES = [("today", "Today"), ("A", "A  Low sun"), ("B", "B  Violet dusk"), ("C", "C  Dead storm light")]
VIEWS = [("1_street", "1 Street, game camera"), ("2_arc", "2 The Arc at the start"), ("3_tower", "3 Towards the Tower"), ("4_nest", "4 Open nest"), ("5_low", "5 Low street view")]
FONT = lambda n: ImageFont.truetype("C:/Windows/Fonts/segoeuib.ttf", n)


def picture(view, name, size, prefix=""):
    p = RAW + "%s%s_%s.png" % (prefix, view, name)
    im = Image.open(p).convert("RGB") if os.path.exists(p) else Image.new("RGB", (1920, 1080), (60, 0, 0))
    return im if im.size == size else im.resize(size, Image.LANCZOS)


def label(im, text, n):
    d = ImageDraw.Draw(im)
    w = d.textlength(text, font=FONT(n))
    d.rectangle((0, 0, w + n, n * 1.7), fill=(0, 0, 0))
    d.text((n * .5, n * .15), text, font=FONT(n), fill=(255, 255, 255))
    return im


for prefix, view, title in [("", v, t) for v, t in VIEWS] + [("720_", v, t) for v, t in VIEWS if v in ("1_street", "4_nest")]:
    w, h = (1280, 720) if prefix else (1920, 1080)
    s = Image.new("RGB", (2 * w + 8, 2 * h + 8), (255, 255, 255))
    for i, (name, words) in enumerate(NAMES):
        s.paste(label(picture(view, name, (w, h), prefix), words, h // 27), ((i % 2) * (w + 8), (i // 2) * (h + 8)))
    s.save(OUT + "sheet_%s%s.jpg" % (prefix, view), quality=90)
s = Image.new("RGB", (4 * 800 + 24, 5 * 450 + 32), (255, 255, 255))
for r, (view, title) in enumerate(VIEWS):
    for c, (name, words) in enumerate(NAMES):
        s.paste(label(picture(view, name, (800, 450)), words if r == 0 else title if c == 0 else words[:1] if c else "", 24), (c * 808, r * 458))
s.save(OUT + "overview.jpg", quality=90)
print("mean brightness 0..255 (darkest tenth, brightest tenth), mean violet = (R+B)/2 - G")
for view, _t in VIEWS:
    for name, _w in NAMES:
        a = np.asarray(picture(view, name, (1920, 1080)), float)
        y = a @ (.2126, .7152, .0722)
        print("%-9s %-6s %5.1f (%5.1f %5.1f)  violet %+5.1f" % (view, name, y.mean(), np.percentile(y, 10), np.percentile(y, 90), ((a[..., 0] + a[..., 2]) / 2 - a[..., 1]).mean()))
