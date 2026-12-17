"""capture_sheet.py [view=RtsCamera] [crop=0.6]: in-game captures (captures/<Aircraft>_<Colour>) as a sheet,
aircraft x (Default, Red, Blue, Yellow) -> analysis/ingame_<view>.jpg"""
import os
import sys

from PIL import Image, ImageDraw

import aircraft as ac

D = ac.WORK + "/captures/"
VIEW = sys.argv[1] if len(sys.argv) > 1 else "RtsCamera"
CROP = float(sys.argv[2]) if len(sys.argv) > 2 else 0.6
NAMES = ["Su2", "Yak3", "MiG21", "Po2", "Pe2", "Pe8"]
COLS = ["Default", "Red", "Blue", "Yellow"]
S = 360
sheet = Image.new("RGB", (70 + len(COLS) * S, 24 + len(NAMES) * S), (40, 40, 40))
d = ImageDraw.Draw(sheet)
for j, c in enumerate(COLS):
    d.text((70 + j * S + 6, 6), c, fill=(255, 255, 255))
for i, n in enumerate(NAMES):
    for j, c in enumerate(COLS):
        k = "%s_%s" % (n, c)
        p = D + k + "/" + k + "_%s_idle.png" % VIEW
        if not os.path.exists(p):
            continue
        im = Image.open(p).convert("RGB")
        w, h = im.size
        m = int(min(w, h) * CROP)
        im = im.crop(((w - m) // 2, (h - m) // 2, (w + m) // 2, (h + m) // 2)).resize((S, S), Image.LANCZOS)
        sheet.paste(im, (70 + j * S, 24 + i * S))
    d.text((6, 24 + i * S + S // 2), n, fill=(255, 255, 255))
out = ac.WORK + "/analysis/ingame_%s.jpg" % VIEW
sheet.save(out, quality=88)
print(out)
