"""System python (PIL): crop sheet of film frames. python sd_film_crops.py <dir> <out.png> <x0,y0,x1,y1> <f0> <f1> [step] [cols] [scale]"""
import sys
from PIL import Image, ImageDraw
d, out, box, f0, f1 = sys.argv[1], sys.argv[2], [int(v) for v in sys.argv[3].split(',')], int(sys.argv[4]), int(sys.argv[5])
step = int(sys.argv[6]) if len(sys.argv) > 6 else 2
cols = int(sys.argv[7]) if len(sys.argv) > 7 else 6
sc = float(sys.argv[8]) if len(sys.argv) > 8 else 1.0
fr = list(range(f0, f1 + 1, step))
w, h = int((box[2] - box[0]) * sc), int((box[3] - box[1]) * sc)
rows = (len(fr) + cols - 1) // cols
sheet = Image.new('RGB', (cols * w, rows * (h + 14)), (20, 20, 20))
dr = ImageDraw.Draw(sheet)
for i, f in enumerate(fr):
    im = Image.open(f'{d}/frame_{f:04d}.png').convert('RGB').crop(box).resize((w, h))
    x, y = (i % cols) * w, (i // cols) * (h + 14)
    sheet.paste(im, (x, y + 14))
    dr.text((x + 2, y + 1), f'f{f}', fill=(255, 255, 0))
sheet.save(out)
print(out, len(fr))
