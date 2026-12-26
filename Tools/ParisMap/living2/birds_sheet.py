"""python birds_sheet.py   the pictures of birds_shots.py side by side, a ring round every bird -> shots/birds/<flock>.jpg and shots/sheet_birds.jpg"""
import json, os
from PIL import Image, ImageDraw
D = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/shots/"; B = "birds_low/" if os.environ.get("LOW") else "birds/"; rows = json.load(open(D + B + "birds.json")); flocks = {}
for r in rows:                      # the pixels belong to the game's window, which can be smaller than the picture. 900 = measured for the pictures of 25 Dec 06:29 (no "window" in the file yet)
    f = 1600.0 / (r.get("window") or 900); r["pixels"] = [[x * f, y * f] for x, y in r["pixels"]]
for r in rows: flocks.setdefault(r["file"][:-6], []).append(r)
strips = []
for name, three in flocks.items():
    s = Image.new("RGB", (1920, 380), (20, 20, 20)); dr = ImageDraw.Draw(s); seen = []
    for k, r in enumerate(three[:3]):
        if not os.path.exists(D + B + r["file"]): print("missing", r["file"]); continue
        im = Image.open(D + B + r["file"]).convert("RGB"); f = im.width / 1600.0; box = [p for p in r["pixels"] if 0 <= p[0] < 1600 and 0 <= p[1] < 900]; seen.append(len(box)); s.paste(im.resize((640, 360)), (640 * k, 20))
        for x, y in box: dr.ellipse([640 * k + x * 0.4 - 9, 20 + y * 0.4 - 9, 640 * k + x * 0.4 + 9, 20 + y * 0.4 + 9], outline=(255, 230, 0))
        if k == 1 and box:                                                 # the same picture without rings, full size, for an honest look
            im.save(D + B + "%s_plain.jpg" % name, quality=90)
    dr.text((6, 4), "%s   %d birds, in the picture: %s   flock %d cm up, camera %d cm up   0 s / 1 s / 2 s%s" % (name, three[0]["birds"], seen, three[0]["flock"][2], three[0]["camera"][2], "" if three[0].get("share") is None else "   USUAL VIEW, in the picture %d %% of the time" % (100 * three[0]["share"])), fill=(255, 255, 255)); s.save(D + B + "%s.jpg" % name, quality=88); strips.append(s); print(name, seen)
if strips:
    w = Image.new("RGB", (1920, 380 * len(strips)))
    for k, s in enumerate(strips): w.paste(s, (0, 380 * k))
    w.save(D + "sheet_%s.jpg" % B[:-1], quality=84)
