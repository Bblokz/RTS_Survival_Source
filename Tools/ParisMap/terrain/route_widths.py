"""route_widths.py <tag>   narrowest place of every planned Tiger route, from req/gap_grid.py.  Ground between the solid things = strip for the tank's middle + 4 m (2 m each side).
For each leg the widest way there is; a leg over a bridge is left out here (decks are not in the grid; the wreck is measured by nav_widths.py)."""
import json, re, sys
import numpy as np
from scipy import ndimage as ndi

T, tag = "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/", sys.argv[1]
W = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/%s/gaps_grid" % tag
info = json.load(open(W + ".json"))
(x0, x1), (y0, y1), s = info["x"], info["y"], info["step"]
free = np.fromfile(W + ".bin", np.uint8).reshape(2, (y1 - y0) // s, (x1 - x0) // s).astype(bool)[0]
lab, n = ndi.label(~free)
free[ndi.sum(~free, lab, range(n + 1))[lab] < 8] = True                       # single closed cells are the measuring grid, not a wall
src = open(T + "paris_nav_check.py", encoding="utf-8").read()
ns = {}
exec(src[src.index("H1, H2, SOV"):src.index("def _point")], ns)
d = ndi.distance_transform_edt(np.pad(free, 1))[1:-1, 1:-1] * s / 100.0
yy, xx = np.mgrid[y0:y1:s, x0:x1:s]
near = lambda p: np.unravel_index(np.argmax(np.where((yy - p[1]) ** 2 + (xx - p[0]) ** 2 < 600 ** 2, d + 1e-6, 0)), d.shape)
steps = np.arange(0.25, 14.0, 0.25)
labels = [ndi.label(d >= k, np.ones((3, 3)))[0] for k in steps]
done, rows = {}, []
for name, pts, want in ns["ROUTES"]:
    if want[3] == -1:
        continue
    for a, b in zip(pts[:-1], pts[1:]):
        if (a, b) in done or (b, a) in done:
            continue
        done[(a, b)] = True
        i, j, best = near(a), near(b), -1
        for k, l in enumerate(labels):
            if not l[i] or l[i] != l[j]:
                break
            best = k
        if best < 0:
            print("%-34s %s -> %s: over a bridge, or closed" % (name, a, b))
            continue
        l = labels[best]
        tight = np.argwhere((l == l[i]) & (d < steps[best] + 0.25))
        cut = labels[best + 1] if best + 1 < len(labels) else None
        spots = sorted({(int(x0 + c * s) // 500 * 500, int(y0 + r * s) // 500 * 500) for r, c in tight}, key=lambda p: (p[0] - a[0]) ** 2 + (p[1] - a[1]) ** 2)
        end = min(d[i], d[j]) - 0.25 <= steps[best]                            # the start or the goal itself is the narrow spot
        rows.append((2 * steps[best] + 4.0, name, a, b, "start or goal itself" if end else spots[:4]))
for r in sorted(rows, key=lambda r: r[0]):
    print("%5.1f m  %-34s %s -> %s  %s" % r)
