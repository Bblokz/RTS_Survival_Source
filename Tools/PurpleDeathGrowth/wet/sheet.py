"""sheet.py <run folder> <out.jpg> name[,name...] ...   One row per name: old left, wet right."""
import sys
from PIL import Image
run, out, rows = sys.argv[1], sys.argv[2], sys.argv[3:]
W, H = 960, 540
s = Image.new("RGB", (W * 2 + 8, (H + 8) * len(rows)))
for r, n in enumerate(rows):
    for c, t in enumerate(("old", "wet")):
        try:
            s.paste(Image.open("%s/%s_%s.png" % (run, t, n)).convert("RGB").resize((W, H), Image.LANCZOS), (c * (W + 8), r * (H + 8)))
        except FileNotFoundError as e:
            print(e)
s.save(out, quality=88)
