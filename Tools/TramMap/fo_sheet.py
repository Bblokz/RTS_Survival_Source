"""Contact sheet of a shot folder: python fo_sheet.py <dir> <out.jpg> [cols] [prefix]"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw
src, out = Path(sys.argv[1]), sys.argv[2]
cols = int(sys.argv[3]) if len(sys.argv) > 3 else 3
pre = sys.argv[4] if len(sys.argv) > 4 else ''
files = sorted(f for f in src.glob(pre + '*.png'))
w, h = 640, 360
rows = (len(files) + cols - 1) // cols
sheet = Image.new('RGB', (cols * w, rows * (h + 22)), (20, 20, 20))
d = ImageDraw.Draw(sheet)
for k, f in enumerate(files):
    im = Image.open(f).convert('RGB').resize((w, h))
    x, y = (k % cols) * w, (k // cols) * (h + 22)
    sheet.paste(im, (x, y + 22))
    d.text((x + 6, y + 4), f.stem, fill=(255, 220, 120))
sheet.save(out, quality=88)
print(out, len(files))
