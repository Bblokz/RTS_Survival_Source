"""Compares the in-game pictures: before/after without a colour (against the noise of two shots of the same gun) and a
contact sheet per group. Usage: compare_captures.py"""
import glob, os
import numpy as np
from PIL import Image, ImageDraw
C = "D:/UE5Projects/RTS_Survival/Saved/SovietGunTeamColor/cap/all/"
pics = lambda n: {os.path.basename(p): p for p in glob.glob(C + n + "/**/*.png", recursive=True)}
load = lambda p: np.asarray(Image.open(p).convert("RGB"), float)
for n in ("Maxim", "BS3", "ML20", "Zis3_Soviet", "Bofors"):
    now, again, old = pics(n + "_None"), pics(n + "_None2"), pics(n + "_Before")
    d = lambda x, y: "mean %.3f, over 8: %.2f %%" % (np.abs(x - y).mean(), 100 * (np.abs(x - y).max(2) > 8).mean())
    for v, p in sorted(now.items()):
        view = v.split("_None_")[-1]; o, b = old.get(n + "_Before_" + view), again.get(n + "_None2_" + view)
        print("%-12s %-20s before/after: %s | two shots: %s" % (n, view, d(load(p), load(o)) if o else "missing", d(load(p), load(b)) if b else "-"))
