"""gap_fill.py <tag>: takes the openings of gap_scan.py that lie between two ruins and writes them to gaps_r7.json, which paris_dress_gen.py (PARIS_FILLS=1) turns into rubble.
Not filled: openings at cover, wire, lamps and resources (a squad goes round those anyway), and everything near bases, crowns, nests and the pieces of other packages."""
import json, math, sys

W = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/"
KEEP = [((-12500, 29200), 5500), ((13000, 24400), 5500), ((8500, -29000), 5500), ((-13500, 8000), 3000), ((14000, 4000), 3000), ((-4300, -4900), 4500)]
out, left = [], {}
for width, x, y, near, across in json.load(open(W + sys.argv[1] + "/gaps.json")):
    if (x, y) in ((7125, 17450), (7900, 18475)):                                 # the stub between these two is taken away instead (paris_dress_gen.py)
        continue
    ruins = [q for q in near if q.startswith(("H_", "E4", "E5", "E6", "B5", "B6")) and float(q.split()[1]) <= 11.0]      # lamps and awnings at the foot of a front do not matter
    if len(ruins) < 2 or near[0].startswith(("BP_BerlinCover", "BP_ParisCata", "BP_Military", "Resource", "BP_Paris_Metro")) or any(math.hypot(x - c[0], y - c[1]) < r for c, r in KEEP):
        key = " + ".join(sorted(q.split()[0] for q in near[:2]))
        left[key] = left.get(key, 0) + 1
        continue
    out.append([x, y, across, width])
json.dump(out, open(W + "gaps_r7.json", "w"))
print(len(out), "to fill,", sum(left.values()), "left open:", left)

# ---- ground that nobody can reach any more once the slits are full: closed for every class, so that no squad gets an order into it
import numpy as np
from scipy import ndimage

info = json.load(open(W + sys.argv[1] + "/gaps_grid.json"))
(x0, x1), (y0, y1), s = info["x"], info["y"], info["step"]
heavy, men = np.fromfile(W + sys.argv[1] + "/gaps_grid.bin", np.uint8).reshape(2, (y1 - y0) // s, (x1 - x0) // s).astype(bool)
Y, X = np.mgrid[y0:y1:s, x0:x1:s]
before = men.copy()
for x, y, yaw, width in out:
    a = math.radians(yaw)
    men &= ~((abs((X - x) * math.cos(a) + (Y - y) * math.sin(a)) < width * 50.0 + 75.0) & (abs(-(X - x) * math.sin(a) + (Y - y) * math.cos(a)) < 165.0))
lab, n = ndimage.label(men)
size = ndimage.sum(men, lab, range(n + 1)) * s * s / 1e4
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/seine")
import seine_line
STAIRS = [p for st in seine_line.stairs().values() for p in (st["top"], st["foot"], *st["link"])]
NESTS = [(16200, -2700), (-9000, -10300), (-16200, 1600)]                       # catacomb shafts of the mission: enemies come out there
boxes, told = [], []
for k in range(1, n + 1):
    if not 3.0 <= size[k] < 1500.0:                                              # below: grid noise.  above: the banks and the river strip
        continue
    cells = lab == k
    cy, cx = Y[cells].mean(), X[cells].mean()
    if any(np.hypot(X[cells] - q[0], Y[cells] - q[1]).min() < 900.0 for q in NESTS) \
            or any(np.hypot(X[cells] - q[0], Y[cells] - q[1]).min() < 700.0 for q in STAIRS):      # the grid shows each river stair as an island; the first list closed all of them
        continue
    told.append((round(float(size[k])), int(cx), int(cy)))
    rr, cc = np.nonzero(cells)
    left_cells = set(zip(rr.tolist(), cc.tolist()))
    while left_cells:                                                             # greedy rectangles
        r, c = min(left_cells)
        w = 1
        while (r, c + w) in left_cells: w += 1
        h = 1
        while all((r + h, c + i) in left_cells for i in range(w)): h += 1
        for i in range(h):
            for j in range(w): left_cells.discard((r + i, c + j))
        if w * h >= 4:
            boxes.append([round(x0 + (c + (w - 1) / 2) * s), round(y0 + (r + (h - 1) / 2) * s), w * s / 2, h * s / 2])
json.dump(boxes, open(W + "pockets_r7.json", "w"))
print(len(told), "pockets closed,", sum(t[0] for t in told), "m2, with", len(boxes), "boxes (m2, x, y):", sorted(told, reverse=True)[:25])
print("pockets near the river:", [t for t in told if abs(t[1]) < 6500], "stairs", [(round(q[0]), round(q[1])) for q in STAIRS])
