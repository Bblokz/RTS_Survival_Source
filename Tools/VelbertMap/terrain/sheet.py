"""python sheet.py <folder>   contact sheet and mean brightness of the pictures of vel_views.py"""
import os, sys
import numpy as np
from PIL import Image, ImageDraw
from vel_views import VIEWS
D = sys.argv[1].rstrip("/") + "/"
rows, lines = [], []
for v in VIEWS:
    if not os.path.exists(D + v[0] + ".png"): continue
    im = Image.open(D + v[0] + ".png").convert("RGB")
    a = np.asarray(im).astype(float) @ [.299, .587, .114]
    line = "%-14s mean %5.1f  darker than 12: %4.1f %%  brighter than 200: %4.1f %%%s" % (v[0], a.mean(), 100 * (a < 12).mean(), 100 * (a > 200).mean(), "" if not v[6] else "  ok" if 45 <= a.mean() <= 70 else "  OUT OF 45-70")
    lines.append(line); rows.append((v[0], a.mean(), im.resize((800, 450), 1)))
print("\n".join(lines)); open(D + "brightness.txt", "w").write("\n".join(lines) + "\n")
for k in range(0, len(rows), 6):
    part = rows[k:k + 6]
    W = Image.new("RGB", (1600, 450 * ((len(part) + 1) // 2)))
    for i, (n, m, im) in enumerate(part):
        ImageDraw.Draw(im).text((8, 6), "%s  %.0f" % (n, m), fill=(255, 230, 90)); W.paste(im, (i % 2 * 800, i // 2 * 450))
    W.save(D + "sheet_%d.jpg" % (k // 6 + 1), quality=88)
