"""atmo_contact.py <folder under Saved/Paris/atmo> <out> <columns> <names...>   labelled picture sheet (jpg)"""
import os
import sys

from PIL import Image, ImageDraw

D = "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/%s/" % sys.argv[1]
cols, names, w, h = int(sys.argv[3]), sys.argv[4:], 800, 450
s = Image.new("RGB", (w * cols, h * ((len(names) + cols - 1) // cols)))
d = ImageDraw.Draw(s)
for i, n in enumerate(names):
    x, y = i % cols * w, i // cols * h
    if os.path.exists(D + n + ".png"):
        s.paste(Image.open(D + n + ".png").convert("RGB").resize((w, h), Image.LANCZOS), (x, y))
    d.text((x + 8, y + 6), n + ("" if os.path.exists(D + n + ".png") else "  MISSING"), fill=(255, 255, 0))
s.save(D + sys.argv[2] + ".jpg", quality=88)
