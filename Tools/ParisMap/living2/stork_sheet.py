"""stork_sheet.py: sheets from the pictures of stork_shots.sh -> Saved/Paris/living2/shots/sheet_stork_*.jpg"""
import json, os
from PIL import Image, ImageDraw
R = "D:/UE5Projects/RTS_Survival/Saved/"; OUT = R + "Paris/living2/shots/"; V = json.load(open(R + "Paris/living2/stork/views.json"))
def shot(v, k): return Image.open(R + "PerfAudit/Shots/stork_view%d%s.png" % (v, "_var%d" % k if k else "")).convert("RGB")
def sheet(name, cells, cols, w, box=None):
    ims = []
    for v, k, t in cells:
        i = shot(v, k); i = i.crop(box) if box else i; i = i.resize((w, w * i.height // i.width), 3); ImageDraw.Draw(i).text((6, 4), t, fill=(255, 255, 0)); ims.append(i)
    h = ims[0].height; W = Image.new("RGB", (cols * w, ((len(ims) - 1) // cols + 1) * h))
    for n, i in enumerate(ims): W.paste(i, (n % cols * w, n // cols * h))
    W.save(OUT + name, quality=90); print(name, W.size)
sheet("sheet_stork_lanes.jpg", [(0, k, "today left, NEW right | %s | frame %d" % ("normal" if k < 4 else "lowest", k)) for k in (0, 1, 2, 3, 5, 6)], 2, 960)
sheet("sheet_stork_real.jpg", [(v, k, "%s | %s" % (V[v][0], "normal" if k < 4 else "lowest" if k < 8 else "fog of war on")) for v in (12, 13) for k in (0, 2, 5, 10)], 2, 960)
sheet("sheet_stork_fogpanel.jpg", [(0, 4, "size panel normal"), (0, 8, "size panel lowest"), (0, 9, "fog of war lowest"), (0, 10, "fog of war normal")], 2, 960)
sheet("sheet_stork_street.jpg", [(v, 0, V[v][0]) for v in range(2, 12)], 2, 960)
