"""Sheets of pairs out of one run: sheet_pairs.py <run folder>. Left approved (or live), right cheap (or trial), the middle of each picture in full size,
and the mean difference per pair, so that no pair is overlooked. Writes <run folder>/pairs_<group>.jpg."""
import os, sys
from PIL import Image, ImageDraw, ImageChops, ImageStat
D = sys.argv[1]
GROUPS = {"house_healthy": [("wall0_%d_approved" % d, "wall0_%d_cheap" % d) for d in (12, 25, 45, 70)], "house_weak": [("wall1_%d_approved" % d, "wall1_%d_cheap" % d) for d in (12, 25, 45, 70)],
          "ground": [("ground_%d_wet" % d, "ground_%d_cheap" % d) for d in (12, 30, 60)], "heaps": [("heap_%s_%s" % (h, a), "heap_%s_cheap" % h) for h in ("a9", "a25", "near") for a in ("live", "trial")],
          "tank": [("tank%d_%d_approved" % (s, d), "tank%d_%d_cheap" % (s, d)) for s in (6, 9) for d in (12, 25)], "spine": [("tusk1_live", "tusk1_trial"), ("tusk2_live", "tusk2_trial"), ("root_live", "root_trial")]}
W, H = 1100, 620
for group, pairs in GROUPS.items():
    sheet, missing = Image.new("RGB", (2 * W + 10, len(pairs) * (H + 6)), "white"), []
    for row, pair in enumerate(pairs):
        cut = []
        for col, name in enumerate(pair):
            f = [os.path.join(D, name + e) for e in (".png", ".jpg") if os.path.exists(os.path.join(D, name + e))]
            if not f:
                missing.append(name); continue
            p = Image.open(f[0]).convert("RGB"); x, y = (p.width - W) // 2, (p.height - H) // 2
            p = p.crop((x, y, x + W, y + H)); cut.append(p); p = p.copy()
            q = ImageDraw.Draw(p); q.rectangle((0, 0, 12 + 7 * len(name), 18), fill="black"); q.text((6, 3), name, fill="white")
            sheet.paste(p, (col * (W + 10), row * (H + 6)))
        if len(cut) == 2:
            d = ImageStat.Stat(ImageChops.difference(*cut)); a, b = (ImageStat.Stat(c).mean for c in cut)
            print("%-34s mean difference %.1f of 255, brightness %.1f -> %.1f" % (pair[1], sum(d.mean) / 3, sum(a) / 3, sum(b) / 3))
    sheet.save(os.path.join(D, "pairs_%s.jpg" % group), quality=88)
    if missing: print(group, "MISSING", missing)
