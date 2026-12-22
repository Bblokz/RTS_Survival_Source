"""Contact sheet of a capture round: python ku_sheet.py v1 [name name ...]"""
import glob
import os
import sys

from PIL import Image, ImageDraw

R = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/shots/%s/" % sys.argv[1]
names = sys.argv[2:] or sorted(os.path.basename(p)[:-4] for p in glob.glob(R + "*.png") if "sheet" not in p)
W, H, C = 620, 349, 3
rows = -(-len(names) // C)
out = Image.new("RGB", (W * C, H * rows))
for k, n in enumerate(names):
    im = Image.open(R + n + ".png").convert("RGB").resize((W, H))
    ImageDraw.Draw(im).text((8, 6), n, fill=(255, 255, 255))
    out.paste(im, (k % C * W, k // C * H))
out.save(R + "sheet.jpg", quality=88)
print(len(names), out.size)
