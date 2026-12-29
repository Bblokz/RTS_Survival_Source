"""dust_compare.py <out.jpg> <folder>=<label> ...: the same fall (tank_sheet.py folders) with different dust, one column each, and how bright the dust is."""
import re, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, str(Path(__file__).parent))
import tank_sheet as ts
font = ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf', 26)
W, H, BOX = 800, 600, (420, 420, 1220, 1020)
cols = []
for arg in sys.argv[2:]:
    folder, label = arg.split('=')
    log = (Path(folder) / 'game.log').read_text(encoding='utf-8', errors='replace')
    pics = {int(p.name[2:7]): p for p in sorted(Path(folder).glob('f_*.png'))}
    fall = ts.first_falls(log); crack, land = fall['loosened'][0], fall['landed'][0]
    near = lambda f: min(pics, key=lambda k: abs(k - f))
    before = np.asarray(Image.open(pics[min(pics)]).convert('RGB').crop(BOX)).astype(float)
    col = []
    for name, f in (('0.8 s', crack + 51), ('impact', land + 2), ('1 s later', land + 32), ('after', max(pics))):
        im = Image.open(pics[near(f)]).convert('RGB').crop(BOX); a = np.asarray(im).astype(float)
        light = a.mean(2); top = light >= np.percentile(light, 97)
        print(label, name, pics[near(f)].name, 'brightest 3 %:', a[top].mean(0).round().astype(int), 'before:', np.percentile(before.mean(2), 97).round())
        ImageDraw.Draw(im).text((12, 8), '%s, %s' % (label, name), font=font, fill='white', stroke_width=3, stroke_fill='black'); col.append(im)
    cols.append(col)
sheet = Image.new('RGB', ((W + 8) * len(cols) - 8, (H + 8) * 4 - 8), 'black')
for x, col in enumerate(cols):
    for y, im in enumerate(col): sheet.paste(im, (x * (W + 8), y * (H + 8)))
sheet.save(sys.argv[1], quality=88); print(sys.argv[1], sheet.size)
