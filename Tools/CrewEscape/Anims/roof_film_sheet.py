"""System python: film frames -> contact sheet. python roof_film_sheet.py <label> <first> <last> <step> [crop x0,y0,x1,y1] [cols]
Writes Saved/CrewEscape/Demo/<label>_f<first>-<last>.png with frame numbers."""
import sys
from PIL import Image, ImageDraw
label, first, last, step = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
crop = [int(v) for v in sys.argv[5].split(',')] if len(sys.argv) > 5 and sys.argv[5] != '-' else None
cols = int(sys.argv[6]) if len(sys.argv) > 6 else 6
d = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Demo/'
frames = list(range(first, last + 1, step))
imgs = []
for f in frames:
    im = Image.open(d + f'{label}/frame_{f:04d}.png').convert('RGB')
    if crop:
        im = im.crop(crop)
    imgs.append(im)
w, h = imgs[0].size
scale = min(1.0, 2400 / (cols * w))
w2, h2 = int(w * scale), int(h * scale)
rows = (len(imgs) + cols - 1) // cols
sheet = Image.new('RGB', (cols * w2, rows * h2), (0, 0, 0))
draw = ImageDraw.Draw(sheet)
for i, (f, im) in enumerate(zip(frames, imgs)):
    x, y = (i % cols) * w2, (i // cols) * h2
    sheet.paste(im.resize((w2, h2)), (x, y))
    draw.text((x + 4, y + 2), str(f), fill=(255, 255, 0))
out = d + f'{label}_f{first}-{last}.png'
sheet.save(out)
print(out)
