"""python contact.py <shot name> <first> <last> <out.jpg> [other shot name]: gallery pictures on one sheet, with a second run beside the first."""
import sys
from PIL import Image, ImageDraw
S = "D:/UE5Projects/RTS_Survival/Saved/RunningGear/shots/%s_%03d.png"
name, first, last, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
names = [name] + sys.argv[5:6]
W, H = 800, 450
cells = [(n, 2 * i + k) for i in range(first, last + 1) for n in names for k in (0, 1)]
cols = 4 if len(names) > 1 else 4
sheet = Image.new("RGB", (W * cols, H * ((len(cells) + cols - 1) // cols)))
for c, (n, shot) in enumerate(cells):
    try:
        im = Image.open(S % (n, shot)).convert("RGB").resize((W, H))
    except FileNotFoundError:
        continue
    ImageDraw.Draw(im).text((8, 8), "%s vehicle %d" % (n, shot // 2), fill=(255, 255, 0))
    sheet.paste(im, ((c % cols) * W, (c // cols) * H))
sheet.save(out, quality=82)
