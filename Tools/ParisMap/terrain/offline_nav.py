"""offline_nav.py <tag with gaps_grid> <gen of that grid> <new gen>   without an editor: do the new houses cut off ground for a Tiger or a squad?
Takes the measured navigation grid, closes what the new data adds (footprint plus the agent's radius) and looks for ground that is cut off.  Ground that new data opens is not counted, so the answer is on the safe side."""
import json, math, sys
import numpy as np
from scipy import ndimage as ndi
import paris_dress_gen as dg

W = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/"
info = json.load(open(W + sys.argv[1] + "/gaps_grid.json"))
(x0, x1), (y0, y1), s = info["x"], info["y"], info["step"] if "step" in info else 50
grids = np.fromfile(W + sys.argv[1] + "/gaps_grid.bin", np.uint8).reshape(2, (y1 - y0) // s, (x1 - x0) // s).astype(bool)
Y, X = np.mgrid[y0:y1:s, x0:x1:s]
load = lambda g: [(e["piece"], e["x"], e["y"], e["yaw"]) for e in json.load(open(W + g + "/Coop_Paris_dress.json"))["ruins"]]
old = {(p, round(x), round(y)) for p, x, y, _ in load(sys.argv[2])}
new = [e for e in load(sys.argv[3]) if (e[0], round(e[1]), round(e[2])) not in old]
cells = lambda r: s * s * r / 1e4
for k, (name, radius) in enumerate((("Tiger", 200.0), ("squad", 35.0))):
    free = grids[k].copy()
    for p, x, y, yaw in new:
        a, (hx, hy) = math.radians(yaw), dg.KIT[p]
        u, v = (X - x) * math.cos(a) + (Y - y) * math.sin(a), -(X - x) * math.sin(a) + (Y - y) * math.cos(a)
        free &= ~((abs(u) < hx + radius) & (abs(v) < hy + radius))
    for what, g in (("before", grids[k]), ("after ", free)):
        lab, n = ndi.label(g)
        size = ndi.sum_labels(np.ones_like(lab), lab, np.arange(n + 1)); size[0] = 0
        main = np.isin(lab, np.argsort(-size)[:2])                      # both banks: the bridge decks are not in the grid
        near = ndi.distance_transform_edt(~main) * s / 100.0
        pockets = [(round(cells(size[i])), [int(v) for v in (x0 + ndi.center_of_mass(lab == i)[1] * s, y0 + ndi.center_of_mass(lab == i)[0] * s)]) for i in np.argsort(-size)[2:40] if cells(size[i]) > 60.0]
        fresh = [q for q in pockets if what == "before" or not any(math.hypot(q[1][0] - o[1][0], q[1][1] - o[1][1]) < 500.0 for o in known)]
        print("%s %s: both banks %.0f m2, pockets over 60 m2: %d%s" % (name, what, cells(main.sum()), len(pockets), "" if what == "before" else ", new: %s" % fresh))
        known = pockets
        if what == "after ":
            far = []
            for e in json.load(open(W + sys.argv[3] + "/Coop_Paris_dress.json"))["actors"]:
                if e["kind"] == "Resources" and near[int((e["y"] - y0) / s), int((e["x"] - x0) / s)] > 7.0:
                    far.append((e["label"], round(float(near[int((e["y"] - y0) / s), int((e["x"] - x0) / s)]), 1)))
            print("   resources more than 7 m from the main ground:", far)
    grids[k] = free
print(len(new), "new or moved houses")
if len(sys.argv) > 4:                                                             # an estimate for route_widths.py and gap_scan.py until the real grid is measured
    import os
    os.makedirs(W + sys.argv[4], exist_ok=True)
    grids.astype(np.uint8).tofile(W + sys.argv[4] + "/gaps_grid.bin")
    json.dump(info, open(W + sys.argv[4] + "/gaps_grid.json", "w"))
