"""Landing agent: crop sheet from demo frames.  python film_crops.py <label> <first> <last> <step> <x0> <y0> <x1> <y1> [cols] [scale]"""
import glob
import sys
from PIL import Image, ImageDraw
label, a, b, step = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
box = tuple(int(v) for v in sys.argv[5:9])
cols = int(sys.argv[9]) if len(sys.argv) > 9 else 8
scale = float(sys.argv[10]) if len(sys.argv) > 10 else 1.0
root = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Demo/' + label + '/'
idx = list(range(a, b + 1, step))
w, h = int((box[2] - box[0]) * scale), int((box[3] - box[1]) * scale)
rows = (len(idx) + cols - 1) // cols
sheet = Image.new('RGB', (cols * w, rows * h), (0, 0, 0))
d = ImageDraw.Draw(sheet)
for j, i in enumerate(idx):
    im = Image.open(root + f'frame_{i:04d}.png').crop(box).resize((w, h))
    x, y = (j % cols) * w, (j // cols) * h
    sheet.paste(im, (x, y))
    d.text((x + 3, y + 2), str(i), fill=(255, 255, 0))
out = f'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/landing/films/{label}_{a}_{b}_{step}.png'
sheet.save(out)
print(out)
