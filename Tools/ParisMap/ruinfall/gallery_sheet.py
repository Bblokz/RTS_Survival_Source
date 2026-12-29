"""gallery_sheet.py <gallery folder> <out.jpg>: every cut before and after, with shells to the first fall and to half the front."""
import glob
import os
import re
import sys

from PIL import Image, ImageDraw, ImageFont

folder, out = sys.argv[1:3]
log = open(os.path.join(folder, 'game.log'), encoding='utf-8', errors='replace').read()
half = {}
for kind, first, shells in re.findall(r'RTS_RUINFALL HALF \S+ kind=(\S+) first=(\d+) half=(\d+)', log):
    half.setdefault(kind, []).append((first, shells))
W, H, BAR, COLS = 400, 225, 26, 3
font = ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf', 16)
cuts = sorted(os.path.basename(f)[:-len('_0before.png')] for f in glob.glob(os.path.join(folder, '*_0before.png')))
rows = (len(cuts) + COLS - 1) // COLS
sheet = Image.new('RGB', (COLS * (2 * W + 10), rows * (H + BAR + 6)), (24, 24, 26))
draw = ImageDraw.Draw(sheet)
for i, cut in enumerate(cuts):
    x, y = i % COLS * (2 * W + 10), i // COLS * (H + BAR + 6)
    kind = cut if cut in half else cut[:-1]
    second = kind != cut
    shots = half.get(kind, [])
    text = 'first fall after %s shells, half after %s' % shots[min(int(second), len(shots) - 1)] if shots else 'no result'
    draw.text((x + 6, y + 4), '%s: %s' % (cut, text), fill=(235, 228, 210), font=font)
    for side, name in enumerate(('_0before', '_1after')):
        path = os.path.join(folder, cut + name + '.png')
        if os.path.exists(path):
            sheet.paste(Image.open(path).convert('RGB').resize((W, H), Image.LANCZOS), (x + side * W, y + BAR))
        else:
            draw.text((x + side * W + 20, y + 100), 'picture missing', fill=(255, 90, 60), font=font)
sheet.save(out, quality=90)
print('%d cuts, %d pictures missing, %s' % (len(cuts), sum(not os.path.exists(os.path.join(folder, c + '_1after.png')) for c in cuts), sheet.size))
