"""Pick sheet for behaviour icons: per icon, today's texture next to options A and B (large + 72 px + 48 px).
Usage: python pbr_beh_sheet.py <out_dir> <ref_dir> <sheet.png> <Icon> [<Icon> ...]
Reads <ref_dir>/T_Beh_<Icon>.png and <out_dir>/preview/<Icon>_<A|B>_540.png."""
import os, sys
from PIL import Image, ImageDraw, ImageFont

out_dir, ref_dir, sheet_path = sys.argv[1:4]
icons = sys.argv[4:]


def font(sz, bold=True):
    for f in (["arialbd.ttf"] if bold else []) + ["arial.ttf"]:
        try:
            return ImageFont.truetype(f, sz)
        except OSError:
            pass
    return ImageFont.load_default()


BIG, COLW, RH = 220, 400, 290
W = 320 + 2 * COLW + 20
sheet = Image.new("RGBA", (W, 70 + RH * len(icons)), (34, 35, 37, 255))
d = ImageDraw.Draw(sheet)
d.text((24, 20), "Behaviour icons batch: today vs PBR option A / B", fill=(235, 228, 210), font=font(28))
for i, n in enumerate(icons):
    y = 70 + i * RH
    d.rectangle((14, y + 6, W - 14, y + RH - 6), fill=(54, 56, 59, 255))
    d.text((30, y + 24), f"{i + 1}. {n}", fill=(255, 214, 120), font=font(22))
    cols = [("Now", os.path.join(ref_dir, f"T_Beh_{n}.png")),
            ("A", os.path.join(out_dir, "preview", f"{n}_A_540.png")),
            ("B", os.path.join(out_dir, "preview", f"{n}_B_540.png"))]
    for c, (label, p) in enumerate(cols):
        x = 30 if c == 0 else 320 + (c - 1) * COLW
        if not os.path.exists(p):
            d.text((x, y + 130), f"{label}: missing", fill=(255, 90, 90), font=font(20))
            continue
        im = Image.open(p).convert("RGBA")
        yy = y + 58 if c == 0 else y + 30
        sz = 150 if c == 0 else BIG
        sheet.alpha_composite(im.resize((sz, sz), Image.LANCZOS), (x, yy))
        sx = x + sz + 14
        for s in (72, 48):
            sheet.alpha_composite(im.resize((s, s), Image.LANCZOS), (sx, yy + sz // 2 - s // 2 - 30 + (0 if s == 72 else 70)))
        if c > 0:
            d.text((x + 6, y + 30), label, fill=(255, 255, 255), font=font(30))
sheet.convert("RGB").save(sheet_path)
print("sheet", sheet_path)
