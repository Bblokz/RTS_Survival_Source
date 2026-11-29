"""Review sheet for the PBR barrage icons: each icon large, at 96/72/48 px and its cancel version, on the dark UI grey.
Usage: python pbr_icon_sheet.py <out_dir> [names...]  -> <out_dir>/BarrageIcons_Review.png"""
import os, sys
from PIL import Image, ImageDraw, ImageFont

out = sys.argv[1]
names = sys.argv[2:] or ["HEBarrage", "APBarrage", "HugeShellBarrage", "MortarBarrage", "SmallRocketBarrage"]
names = [n for n in names if os.path.exists(os.path.join(out, "preview", f"{n}_540.png"))]
try:
    f = ImageFont.truetype("arialbd.ttf", 22)
except OSError:
    f = ImageFont.load_default()
RH = 300
sheet = Image.new("RGBA", (1180, RH * len(names) + 20), (40, 41, 44, 255))
d = ImageDraw.Draw(sheet)
for i, n in enumerate(names):
    y = 10 + i * RH
    big = Image.open(os.path.join(out, "preview", f"{n}_540.png")).resize((280, 280), Image.LANCZOS)
    sheet.alpha_composite(big, (10, y))
    game = Image.open(os.path.join(out, "preview", f"{n}_540.png")).resize((180, 180), Image.LANCZOS)
    x = 310
    for s in (96, 72, 48):
        sheet.alpha_composite(game.resize((s, s), Image.LANCZOS), (x, y + 140 - s // 2))
        x += s + 20
    canc = Image.open(os.path.join(out, "preview", f"{n}_Cancel_540.png")).resize((280, 280), Image.LANCZOS)
    sheet.alpha_composite(canc, (x + 10, y))
    cg = Image.open(os.path.join(out, "preview", f"{n}_Cancel_540.png")).resize((72, 72), Image.LANCZOS)
    sheet.alpha_composite(cg, (x + 300, y + 104))
    d.text((x + 390, y + 128), n, fill=(255, 214, 120), font=f)
sheet.convert("RGB").save(os.path.join(out, os.environ.get("SHEET", "BarrageIcons_Review.png")))
print("sheet", len(names))
