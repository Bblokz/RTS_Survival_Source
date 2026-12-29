"""python sheet.py   One sheet from the newest pictures of pics.py: three places in four states, below them steam and stump smoke enlarged with what my things change. -> living/ue/sheet_states.png"""
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFont

import motion_seen as seen

UE, W, H, T = seen.UE, 640, 360, 26
font = ImageFont.truetype("C:/Windows/Fonts/arial.ttf", 18)


def load(name):
    return Image.open(UE + name + ".png").convert("RGB") if os.path.exists(UE + name + ".png") else None


def differ(a, b):
    d = np.abs(np.asarray(a).astype(int) - np.asarray(b).astype(int)).max(axis=2)
    return Image.fromarray(np.clip(d * 5, 0, 255).astype("uint8")).convert("RGB")


cells = [[("%s, %s" % (p[4:], s), load(p + "_" + ("1" if s == "lit" else s))) for s in ("start", "lit", "dark", "fallen")] for p in ("map_lie1", "map_lie3", "map_works")]
for p in ("map_warm", "map_stumps"):
    one, two, bare = load(p + "_1"), load(p + "_2"), load(p + "_1_without")
    cells.append([(p[4:] + ", whole view", one), (p[4:] + ", without my things", bare), (p[4:] + ", what my things add, x5", one and bare and differ(one, bare)), (p[4:] + ", 0.9 s later, change x5", one and two and differ(one, two))])
sheet = Image.new("RGB", (4 * W, len(cells) * (H + T)), (20, 20, 20))
draw = ImageDraw.Draw(sheet)
for r, row in enumerate(cells):
    for c, (text, im) in enumerate(row):
        draw.text((c * W + 6, r * (H + T) + 3), text + ("" if im else "  (MISSING)"), font=font, fill=(235, 235, 235))
        if im:
            sheet.paste(im.resize((W, H), Image.LANCZOS), (c * W, r * (H + T) + T))
sheet.save(UE + "sheet_states.png")
print(UE + "sheet_states.png", sheet.size)
