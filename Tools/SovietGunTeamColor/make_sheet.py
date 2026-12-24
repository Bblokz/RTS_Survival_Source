"""Contact sheet of the captures: make_sheet.py <out.jpg> <columns> <cell px> <zoom> <name:view> ... (view FrontRight, Front, Right, RtsCamera).
Crops to the middle by zoom."""
import sys
from PIL import Image, ImageDraw, ImageFont
C = "D:/UE5Projects/RTS_Survival/Saved/SovietGunTeamColor/cap/%s/%s/%s_%s_idle.png"
out, cols, s, zoom, items = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), float(sys.argv[4]), sys.argv[5:]
F = ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf", 20)
W = Image.new("RGB", (cols * s, -(-len(items) // cols) * (s + 28)), (24, 25, 26)); D = ImageDraw.Draw(W)
for i, it in enumerate(items):
    n, v = it.split(":"); g, n = n.split("/") if "/" in n else ("all", n); x, y = i % cols * s, i // cols * (s + 28)
    try:
        im = Image.open(C % (g, n, n, v)).convert("RGB")
    except FileNotFoundError:
        D.text((x + 8, y + 40), "missing " + n, font=F, fill="red"); continue
    h = im.width / zoom / 2; im = im.crop([int(k) for k in (im.width / 2 - h, im.height / 2 - h, im.width / 2 + h, im.height / 2 + h)]).resize((s, s), Image.LANCZOS)
    W.paste(im, (x, y + 28)); D.text((x + 6, y), n.replace("_", " "), font=F, fill="white")
W.save(out, quality=90)
