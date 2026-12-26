"""python sheet.py <out.jpg> <columns> <width of one> <picture>...   contact sheet for looking at pictures cheaply"""
import sys
from PIL import Image
out, cols, w = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
pics = [Image.open(p).convert('RGB') for p in sys.argv[4:]]
h = max(round(p.height * w / p.width) for p in pics)
s = Image.new('RGB', (cols * w, h * -(-len(pics) // cols)))
for i, p in enumerate(pics):
    s.paste(p.resize((w, round(p.height * w / p.width))), (i % cols * w, i // cols * h))
s.save(out, quality=88)
