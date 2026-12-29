"""grid.py <run folder> <out.jpg> <columns> <names...>: a contact sheet, names written in."""
import sys, os
from PIL import Image, ImageDraw
D, out, cols, names = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4:]
w = 1920 // cols if cols > 1 else 1920; h = w * 9 // 16
s = Image.new("RGB", (w * cols, h * -(-len(names) // cols)))
for i, n in enumerate(names):
    p = "%s/%s.png" % (D, n)
    if os.path.exists(p):
        s.paste(Image.open(p).convert("RGB").resize((w, h), 1), (i % cols * w, i // cols * h))
    ImageDraw.Draw(s).text((i % cols * w + 6, i // cols * h + 4), n, fill=(255, 255, 0))
s.save(out, quality=92)
