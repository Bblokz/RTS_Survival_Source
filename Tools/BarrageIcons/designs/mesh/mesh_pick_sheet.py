"""Pick sheet for the mesh action icons (sibling of pbr_pick_sheet.py, which assumes refs named T_AB_<Icon>.png).
One row per icon: Original | A | B | C, each large plus at 72 px and 48 px, on the UI grey #28292C.
Usage: python mesh_pick_sheet.py <out_dir> <sheet.png> <Icon>=<ref.png> [<Icon>=<ref.png> ...]
  <Icon> is the design short name (Harvest, DigIn, ...); variants are read from <out_dir>/preview/<Icon>_<V>_540.png.
  Append :cancel to the icon to show the cancel previews (<Icon>_<V>_Cancel_540.png) instead."""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

out_dir, sheet_path = sys.argv[1:3]
rows = [a.split("=", 1) for a in sys.argv[3:]]
try:
    F = ImageFont.truetype("arialbd.ttf", 22)
    f = ImageFont.truetype("arial.ttf", 16)
except OSError:
    F = f = ImageFont.load_default()
BIG, PAD = 230, 16
COL = BIG + PAD
RH = 64 + BIG + 72 + 30
BG = (40, 41, 44, 255)
sheet = Image.new("RGBA", (PAD + COL * 4, PAD + RH * len(rows)), BG)
d = ImageDraw.Draw(sheet)
for r, (icon, ref) in enumerate(rows):
    cancel = icon.endswith(":cancel")
    name = icon.split(":")[0]
    y = PAD + r * RH
    d.text((PAD, y), name + ("  (cancel)" if cancel else ""), fill=(255, 214, 120), font=F)
    for c, lab in enumerate(["Original", "A", "B", "C"]):
        x = PAD + c * COL
        p = ref if c == 0 else os.path.join(out_dir, "preview", "%s_%s%s_540.png" % (name, lab, "_Cancel" if cancel else ""))
        d.text((x + 4, y + 32), lab, fill=(210, 210, 210), font=f)
        if not os.path.exists(p):
            d.rectangle((x, y + 56, x + BIG, y + 56 + BIG), outline=(90, 90, 90))
            d.text((x + 60, y + 56 + BIG // 2), "missing", fill=(150, 150, 150), font=f)
            continue
        im = Image.open(p).convert("RGBA")
        sheet.alpha_composite(im.resize((BIG, BIG), Image.LANCZOS), (x, y + 56))
        sheet.alpha_composite(im.resize((72, 72), Image.LANCZOS), (x + 40, y + 60 + BIG))
        sheet.alpha_composite(im.resize((48, 48), Image.LANCZOS), (x + 130, y + 72 + BIG))
sheet.convert("RGB").save(sheet_path)
print("sheet", sheet_path)
