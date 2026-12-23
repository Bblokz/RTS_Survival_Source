"""Contact sheet of the in-game pictures: sheet.py <out.jpg> <list folder> <view> <crop x0,y0,x1,y1 as fractions> <columns> <cell px> name [name...]"""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

out, folder, view, crop, columns, cell = sys.argv[1:7]
names, columns, cell = sys.argv[7:], int(columns), int(cell)
x0, y0, x1, y1 = map(float, crop.split(","))
height = round(cell * (y1 - y0) / (x1 - x0))
font = ImageFont.truetype("arial.ttf", 18)
sheet = Image.new("RGB", (columns * cell, -(-len(names) // columns) * height), (30, 30, 30))
draw = ImageDraw.Draw(sheet)
for i, name in enumerate(names):
    path = "%s/%s/%s_%s_idle.png" % (folder, name, name, view)
    at = (i % columns * cell, i // columns * height)
    if os.path.exists(path):
        im = Image.open(path).convert("RGB")
        w, h = im.size
        sheet.paste(im.crop((int(x0 * w), int(y0 * h), int(x1 * w), int(y1 * h))).resize((cell, height), Image.LANCZOS), at)
    else:
        print("missing", path)
    draw.text((at[0] + 6, at[1] + 4), name, fill=(255, 235, 120), font=font, stroke_width=2, stroke_fill=(0, 0, 0))
sheet.save(out, quality=92)
