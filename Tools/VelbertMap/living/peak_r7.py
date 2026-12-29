"""python peak_r7.py   How bright are the round 7 things in the pictures of the running game (game_look.py)? Peak and median in a box round each, and the ground beside it. Limit of the critic: peak under 130 in unlit views."""
import json
import math
import re

import numpy as np
from PIL import Image

import plan_view as V

UE = "V:/RR_Velbert/living/ue/"
text = open(__file__.replace("peak_r7", "game_look"), encoding="utf-8").read()
views = re.findall(r'\("(r7_\w+)", (-?\d+), (-?\d+), ([\d.]+)\)', text)
items = [i for i in json.load(open("V:/RR_Velbert/living/r7/plan.json"))["items"] if i["kind"] in ("FoilSnag", "FoilFlat", "FoilWire", "TarpCorner", "PostRag", "Reeds")]
for name, x, y, arm in views:
    try:
        im = np.asarray(Image.open(UE + name + "_new.png").convert("RGB")).astype(float) @ (.2126, .7152, .0722)
        two = np.asarray(Image.open(UE + name + "_new2.png").convert("RGB")).astype(float) @ (.2126, .7152, .0722)
    except OSError:
        continue
    for i in items:
        p = V.pixel(float(x), float(y), float(arm), i["at"][0], i["at"][1])
        if p is None:
            continue
        u, v, size = p
        r = int(max(size, 12))
        box = im[max(v - r, 0):v + r, max(u - r, 0):u + r]
        ring = im[max(v - 2 * r, 0):v + 2 * r, max(u - 2 * r, 0):u + 2 * r]
        moved = int((np.abs(two - im)[max(v - r, 0):v + r, max(u - r, 0):u + r] > 14).sum())
        print("%-14s %-22s peak %3d  99.5 %% %3d  ground %3d  moved pixels %4d  %s" % (name, i["label"][8:], box.max(), np.percentile(box, 99.5), np.median(ring), moved, "TOO BRIGHT" if box.max() > 130 else ""))
