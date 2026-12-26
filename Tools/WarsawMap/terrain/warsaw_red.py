"""python warsaw_red.py <tag>: patches that the layout keeps open and the map closes, larger than a tree, with their middle; writes <tag>/red.json for req/who_blocks.py."""
import json, sys
import numpy as np
from scipy import ndimage
W = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/terrain/"
tag = sys.argv[1]
grid, masks, lay = json.load(open(W + tag + "/nav_grid.json")), np.load(W + "gen/nav_masks.npz"), json.load(open(W + "gen/Ger_Warschau_layout.json"))
cell, xmax, ymin, b, step = float(masks["cell"]), float(masks["xmax"]), float(masks["ymin"]), lay["bounds"], grid["step"]
def near(X, Y, pts):
    d = np.full(X.shape, 1e9)
    for p, q in zip(pts[:-1], pts[1:]):
        p, q = np.array(p, float), np.array(q, float); v = q - p
        t = np.clip(((X - p[0]) * v[0] + (Y - p[1]) * v[1]) / max(v @ v, 1.0), 0, 1)
        d = np.minimum(d, np.hypot(X - p[0] - t * v[0], Y - p[1] - t * v[1]))
    return d
out = []
for agent, cls in (("Character", "infantry"), ("HeavyTank", "heavy")):
    got = np.array([[c == "1" for c in r] for r in grid[agent]])
    x, y = b["xmin"] + np.arange(got.shape[0]) * step, b["ymin"] + np.arange(got.shape[1]) * step
    r, c = np.clip(((xmax - x) / cell).astype(int), 0, masks[cls].shape[0] - 1), np.clip(((y - ymin) / cell).astype(int), 0, masks[cls].shape[1] - 1)
    red = ~masks[cls][np.ix_(r, c)] & ~got
    X, Y = np.meshgrid(x, y, indexing="ij")
    if cls == "heavy":
        for rid, road in lay["roads"].items():
            m = red & (near(X, Y, road["points"]) < road["width"] / 2.0 - 250.0) & (np.abs(X) < 30500) & (np.abs(Y) < 37000)
            if m.sum() > 0:
                print("on road %-14s cells %3d of 9 m2: %s" % (rid, m.sum(), [(int(p), int(q)) for p, q in zip(X[m][:7], Y[m][:7])]))
                out += [[agent, int(p), int(q), int(m.sum())] for p, q in zip(X[m][:25], Y[m][:25])]
    lab, n = ndimage.label(red, structure=np.ones((3, 3)))
    for k, s in enumerate(ndimage.find_objects(lab)):
        size = int((lab[s] == k + 1).sum())
        if size >= (12 if cls == "infantry" else 40):
            cx, cy = X[lab == k + 1].mean(), Y[lab == k + 1].mean()
            if abs(cx) < 30600 and abs(cy) < 37100:
                out.append([agent, int(cx), int(cy), size]); print(agent, "patch", int(cx), int(cy), "cells", size)
json.dump(out, open(W + tag + "/red.json", "w"))
