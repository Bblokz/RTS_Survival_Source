"""birdfix_sheet.py: old and new bird side by side from the pictures of birdfix.sh. Writes shots/sheet_birdfix_lanes.png, _real.jpg and _fog.jpg."""
import os
from PIL import Image, ImageDraw
from birdtest_sheet import pixel
R = "D:/UE5Projects/RTS_Survival/Saved/"; OUT = R + "Paris/living2/shots/"
SIZES = [("100 %", (0, 1, 2)), ("87 %", (4, 5, 6)), ("71 %", (8, 9, 10)), ("50 % lowest", (12, 13, 14))]
LANES = [("pigeon", 0, 1), ("stork", 2, 3), ("river bird", 4, 5)]


def shot(view, var): return Image.open(R + "PerfAudit/Shots/birdfix_view%d%s.png" % (view, "_var%d" % var if var else "")).convert("RGB")


def cut(img, lane, w=300, h=215):
    x, y, s = pixel(13000 - 3450 + 2300 * (lane % 4), 21700 + 2000 * (lane // 4), 1450); a = 1000 * s; b = a * h / w
    return img.crop((int(x - a), int(y - b), int(x + a), int(y + b))).resize((w, h), 0)


def lanes():
    W = Image.new("RGB", (12 * 304, 6 * 230)); d = ImageDraw.Draw(W); col = 0
    for size, variants in SIZES:
        for f, v in enumerate(variants):
            img = shot(0, v)
            for r, (name, old, new) in enumerate(LANES):
                for k, lane in enumerate((old, new)):
                    x, y = col * 304, (r * 2 + k) * 230; W.paste(cut(img, lane), (x, y + 14)); d.text((x + 3, y + 1), "%s %s | %s frame %d" % (name, "NEW" if k else "today", size, f + 1), fill=(120, 255, 120) if k else (255, 255, 0))
            col += 1
    W.save(OUT + "sheet_birdfix_lanes.png"); print("lanes", W.size)


def grid(name, rows, w=800):
    h = w * 9 // 16; W = Image.new("RGB", (w * len(rows[0]), (h + 16) * len(rows))); d = ImageDraw.Draw(W)
    for r, row in enumerate(rows):
        for c, (text, view, var) in enumerate(row): W.paste(shot(view, var).resize((w, h), Image.LANCZOS), (c * w, r * (h + 16) + 16)); d.text((c * w + 4, r * (h + 16) + 2), text, fill=(255, 255, 0))
    W.save(OUT + name, quality=90); print(name, W.size)


if __name__ == "__main__":
    lanes(); V = {1: "base 1", 2: "Champ de Mars", 3: "river, Metro"}
    grid("sheet_birdfix_real.jpg", [[("%s | %s" % (V[v], s), v, k[1]) for s, k in SIZES] for v in V])
    grid("sheet_birdfix_fog.jpg", [[("%s | fog of war on, %s" % (n, s), v, k) for s, k in (("50 %", 16), ("100 %", 17))] for v, n in ((0, "lanes over base 2, never seen"), (1, "base 1, own vision"))])
    grid("sheet_birdfix_panels.jpg", [[("panel " + s, 0, k) for s, k in (("100", 3), ("87", 7), ("71", 11), ("50", 15))]])
