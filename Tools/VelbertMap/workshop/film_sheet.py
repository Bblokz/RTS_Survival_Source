"""One sheet of the big fall and the measured brightness of the dark view.    python film_sheet.py <folder with <tag>_<shot>.png> <tag>"""
import glob
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

folder, tag = sys.argv[1:3]
SHOTS = [("m1_0s8", "Fall, 0.8 s"), ("m1_1s6", "1.6 s"), ("m1_3s", "3 s"), ("m1_6s", "6 s"), ("m1_10s", "10 s"), ("all_22s", "22 s, widest camera"), ("m1_30s_near", "30 s, near"), ("m1_100s", "100 s, late state"), ("works_lit", "Works lit"), ("works_dark", "Works dark"),
         ("yard_1", "Yard, south"), ("yard_2", "Yard, north")]
W, H, font = 1000, 562, ImageFont.truetype("C:/Windows/Fonts/arialbd.ttf", 26)
sheet = Image.new("RGB", (3 * W, 4 * (H + 36)), (20, 20, 20))
for i, (shot, title) in enumerate(SHOTS):
    hit = glob.glob("%s/*%s*%s.png" % (folder, tag, shot)) or glob.glob("%s/%s/*%s.png" % (folder, tag, shot))
    at = (i % 3 * W, i // 3 * (H + 36))
    ImageDraw.Draw(sheet).text((at[0] + 8, at[1] + 3), title + ("" if hit else "  MISSING"), (235, 225, 205), font)
    if hit:
        im = Image.open(hit[0]).convert("RGB")
        sheet.paste(im.resize((W, H), Image.LANCZOS), (at[0], at[1] + 36))
        grey = np.asarray(im).astype(float) @ (.2126, .7152, .0722)
        print("%-14s mean %5.1f  over 130: %.2f %%  over 200: %.2f %%" % (shot, grey.mean(), 100 * (grey > 130).mean(), 100 * (grey > 200).mean()))
sheet.save("V:/RR_Velbert/workshop/pics/sheet_%s.jpg" % tag, quality=90)
