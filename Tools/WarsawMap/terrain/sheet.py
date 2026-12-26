"""python sheet.py r1 [columns]   small contact sheets of a picture set, for looking at them quickly"""
import glob, os, sys
from PIL import Image, ImageDraw
folder = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/terrain/%s/" % sys.argv[1]
files = sorted(f for f in glob.glob(folder + "*.png") if "sheet" not in f)
for part in range(0, len(files), 6):
    sheet = Image.new("RGB", (1600, 1350))
    for k, f in enumerate(files[part:part + 6]):
        im = Image.open(f).convert("RGB").resize((800, 450))
        ImageDraw.Draw(im).text((8, 6), os.path.basename(f), fill=(255, 255, 0))
        sheet.paste(im, (k % 2 * 800, k // 2 * 450))
    sheet.save(folder + "sheet_%d.jpg" % (part // 6), quality=88)
print(len(files), "pictures")
