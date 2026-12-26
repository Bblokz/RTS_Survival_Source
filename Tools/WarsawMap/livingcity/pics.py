"""Sheets of the picture pairs that test_look.py takes, with the share of pixels that changed between the two:  python pics.py objects|map  ->  shots/sheet_<what>_<n>.jpg"""
import glob, os, sys
from PIL import Image, ImageChops, ImageDraw
D = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/livingcity/shots/"; what = sys.argv[1]; src = D + (what + "/" if what in ("map", "city") else ""); cols, rows, w = (1, 3, 1000) if what in ("map", "city") else (2, 4, 480)
pairs = [f[:-6] for f in sorted(glob.glob(src + "*_a.png")) if os.path.exists(f[:-6] + "_b.png")]
for n in range(0, len(pairs), cols * rows):
    h = w * 9 // 16; sheet = Image.new("RGB", (cols * 2 * w, rows * h))
    for k, p in enumerate(pairs[n:n + cols * rows]):
        a, b = (Image.open(p + t).convert("RGB") for t in ("_a.png", "_b.png")); diff = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 16 else 0); share = 100 * sum(diff.histogram()[255:]) / (a.width * a.height); x, y = (k % cols) * 2 * w, (k // cols) * h
        for i, q in enumerate((a, b)): sheet.paste(q.resize((w, h), Image.LANCZOS), (x + i * w, y))
        ImageDraw.Draw(sheet).text((x + 8, y + 6), "%s  %.2f %%" % (os.path.basename(p), share), fill=(255, 255, 0)); small = ImageChops.difference(a.resize((640, 360)), b.resize((640, 360))).convert("L").histogram(); print("%-28s changed %.2f %%, as the map's critic measures (640 x 360, over 25) %.2f %%" % (os.path.basename(p), share, 100 * sum(small[26:]) / 230400))
    sheet.save(D + "sheet_%s_%d.jpg" % (what, n // (cols * rows)), quality=86)
if what in ("map", "city"):      # does smoke hide what stands under it?  Contrast of 40 px tiles (a tank from 52 m is about that big) with smoke (b) against without (c)
    import numpy as np
    for c in sorted(glob.glob(src + ("*_c.png" if what == "map" else "*_nosmoke.png"))):
        b, n = (np.asarray(Image.open(q).convert("L"), dtype=float) for q in (c.rsplit("_", 1)[0] + "_b.png", c)); h, w40 = n.shape[0] // 40 * 40, n.shape[1] // 40 * 40; t = lambda q: q[:h, :w40].reshape(h // 40, 40, w40 // 40, 40).std(axis=(1, 3))      # noqa: E731
        tb, tn = t(b), t(n); keep = tn > 6; r = tb[keep] / tn[keep]; print("%-28s tiles that lose over half their contrast: %5.2f %%   worst tile keeps %3.0f %%" % (os.path.basename(c).rsplit("_", 1)[0], 100 * (r < 0.5).mean(), 100 * r.min()))
