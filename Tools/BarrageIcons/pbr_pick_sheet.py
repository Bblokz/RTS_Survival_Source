"""Pick sheet: per icon one row with the ORIGINAL and the variants A/B/C, each large and at 72 px, on the UI grey.
Usage: python pbr_pick_sheet.py <ref_dir> <out_dir> <sheet.png> <Icon> [<Icon> ...]
  ref_dir: old textures T_AB_<Icon>.png; out_dir: pbr_icon_compose output (preview/<Icon>_<V>_540.png)."""
import os, sys
from PIL import Image, ImageDraw, ImageFont

ref_dir, out_dir, sheet_path = sys.argv[1:4]
icons = sys.argv[4:]
try:
    F = ImageFont.truetype("arialbd.ttf", 22)
    f = ImageFont.truetype("arial.ttf", 16)
except OSError:
    F = f = ImageFont.load_default()
BIG, SMALL, PAD = 230, 72, 16
COL = BIG + PAD
RH = 40 + BIG + SMALL + 30
cols = ["Original", "A", "B", "C"]
sheet = Image.new("RGBA", (PAD + COL * 4, PAD + RH * len(icons)), (40, 41, 44, 255))
d = ImageDraw.Draw(sheet)
for r, icon in enumerate(icons):
    y = PAD + r * RH
    d.text((PAD, y), icon, fill=(255, 214, 120), font=F)
    for c, lab in enumerate(cols):
        x = PAD + c * COL
        p = os.path.join(ref_dir, f"T_AB_{icon}.png") if c == 0 else os.path.join(out_dir, "preview", f"{icon}_{lab}_540.png")
        d.text((x + BIG - 70, y + 4), lab, fill=(210, 210, 210), font=f)
        if not os.path.exists(p):
            d.rectangle((x, y + 32, x + BIG, y + 32 + BIG), outline=(90, 90, 90))
            d.text((x + 60, y + 32 + BIG // 2), "missing", fill=(150, 150, 150), font=f)
            continue
        im = Image.open(p).convert("RGBA")
        sheet.alpha_composite(im.resize((BIG, BIG), Image.LANCZOS), (x, y + 32))
        sheet.alpha_composite(im.resize((SMALL, SMALL), Image.LANCZOS), (x + (BIG - SMALL) // 2, y + 36 + BIG))
sheet.convert("RGB").save(sheet_path)
print("sheet", sheet_path)
