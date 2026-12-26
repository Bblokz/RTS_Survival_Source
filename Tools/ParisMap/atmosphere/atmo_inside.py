"""How much of a soldier in the smoke is left?  python atmo_inside.py <folder>
For every soldier in the close views: contrast of the 40 x 50 picture points round it with smoke, divided by the same without anything see-through.  Sheet: <folder>/sheet_inside.jpg"""
import ast
import re
import sys

import numpy as np
from PIL import Image, ImageDraw

F = "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/%s/" % sys.argv[1]
log = open("D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/logs/new_look.log", errors="ignore").read()
seen, sheet = {}, []
for view, rows in re.findall(r"LOOK soldiers in (\w+_close) (\[.*?\])\r?\n", log):
    seen.setdefault(view, ast.literal_eval(rows))
grey = lambda n: np.asarray(Image.open(F + n + ".png").convert("L")).astype(float)      # noqa: E731
total = {"": [], "_low": []}
for view, rows in seen.items():
    for low in ("", "_low"):
        clear, line = grey(view + low + "_none"), []
        shots = {t: grey(view + low + t) for t in (("_t0", "_t5", "_t10") if not low else ("_t0", "_t5"))}
        for _x, _y, _z, px, py in rows:
            box = np.s_[max(0, py - 20):py + 30, max(0, px - 20):px + 20]
            if clear[box].size < 1500 or clear[box].std() < 6:
                continue
            left = [min(1.5, shots[t][box].std() / clear[box].std()) for t in shots]
            line.append("%s" % "/".join("%.2f" % v for v in left))
            total[low] += left
        print(view + low, "contrast left per soldier:", "  ".join(line))
        cx, cy = np.median([r[3] for r in rows]), np.median([r[4] for r in rows])
        for t in [*list(shots)[:2], "_none"]:
            im = Image.open(F + view + low + t + ".png").convert("RGB").crop((int(cx - 320), int(cy - 240), int(cx + 320), int(cy + 240)))
            d = ImageDraw.Draw(im)
            for r in rows:
                a, b = r[3] - cx + 320, r[4] - cy + 240 + 5
                d.ellipse((a - 24, b - 28, a + 24, b + 28), outline=(255, 70, 70))
            d.text((6, 4), view + low + t, fill=(255, 255, 0))
            sheet.append(im)
for low, v in total.items():
    v = np.array(v)
    print("lowest settings" if low else "normal", "soldier moments %d: under 0.2 (gone) %d, 0.2-0.4 (weak) %d, over 0.4 (clear) %d" % (len(v), (v < .2).sum(), ((v >= .2) & (v < .4)).sum(), (v >= .4).sum()))
s = Image.new("RGB", (640 * 3, 480 * ((len(sheet) + 2) // 3)))
for i, im in enumerate(sheet):
    s.paste(im, (i % 3 * 640, i // 3 * 480))
s.save(F + "sheet_inside.jpg", quality=90)
