"""python warsaw_nav_picture.py <tag>: Saved/Warsaw/terrain/<tag>/nav_grid.json against the layout tool's class masks -> nav_picture.png and shares.
Grey: both open. Dark: both closed. Red: the layout is open, the map closed. Blue: the layout is closed, the map open."""
import json
import os
import sys

import numpy as np
from PIL import Image

WORK = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/terrain/"
tag = sys.argv[1]
grid = json.load(open(WORK + tag + "/nav_grid.json"))
masks = np.load(WORK + "gen/nav_masks.npz")
cell, xmax, ymin = float(masks["cell"]), float(masks["xmax"]), float(masks["ymin"])
layout = json.load(open(WORK + "gen/Ger_Warschau_layout.json"))
b, step, parts = layout["bounds"], grid["step"], []
for agent, cls in (("Character", "infantry"), ("LightTank", "small"), ("MediumTank", "medium"), ("HeavyTank", "heavy")):
    got = np.array([[c == "1" for c in row] for row in grid[agent]])
    x, y = b["xmin"] + np.arange(got.shape[0]) * step, b["ymin"] + np.arange(got.shape[1]) * step
    r = np.clip(((xmax - x) / cell).astype(int), 0, masks[cls].shape[0] - 1)
    c = np.clip(((y - ymin) / cell).astype(int), 0, masks[cls].shape[1] - 1)
    want = ~masks[cls][np.ix_(r, c)]
    img = np.zeros(got.shape + (3,), np.uint8)
    img[want & got], img[~want & ~got], img[want & ~got], img[~want & got] = (150, 150, 150), (45, 45, 48), (225, 60, 40), (60, 120, 235)
    print("%-10s open both %.1f %%, closed both %.1f %%, layout open but closed here %.1f %%, layout closed but open here %.1f %%"
          % (agent, *(100.0 * m.mean() for m in (want & got, ~want & ~got, want & ~got, ~want & got))))
    parts.append(Image.fromarray(img[::-1]).resize((got.shape[1] * 3, got.shape[0] * 3), Image.NEAREST))
w, h = parts[0].size
out = Image.new("RGB", (2 * w + 10, 2 * h + 10), (255, 255, 255))
for k, p in enumerate(parts):
    out.paste(p, ((k % 2) * (w + 10), (k // 2) * (h + 10)))
out.save(WORK + tag + "/nav_picture.png")
