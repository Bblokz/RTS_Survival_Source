"""gap_scan.py <tag> <gen folder>: openings that a squad can pass and a heavy tank cannot, from req/gap_grid.py.
An opening is the narrowest place between two different solid things, with tank ground at both ends.  Width = room between them (infantry nav keeps 35 cm off each)."""
import json, math, sys
import numpy as np
from scipy import ndimage

W = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/"
info = json.load(open(W + sys.argv[1] + "/gaps_grid.json"))
(x0, x1), (y0, y1), s = info["x"], info["y"], info["step"]
heavy, men = np.fromfile(W + sys.argv[1] + "/gaps_grid.bin", np.uint8).reshape(2, (y1 - y0) // s, (x1 - x0) // s).astype(bool)
dress = json.load(open(W + sys.argv[2] + "/Coop_Paris_dress.json"))
things = [(e["x"], e["y"], e["piece"]) for e in dress["ruins"]] + [(e["x"], e["y"], e["bp"].rsplit("/", 1)[1]) for e in dress["actors"] if e["kind"] != "Trees"]
eight = np.ones((3, 3))
solid, n = ndimage.label(~men, eight)
size = ndimage.sum(~men, solid, range(n + 1))
men_wide = men | (size[solid] < 3)                                                  # one closed cell is the measuring grid
room, (ri, ci) = ndimage.distance_transform_edt(men_wide, return_indices=True)
owner = solid[ri, ci]
found = {}
strip = men_wide & ~heavy
for dr, dc in ((0, 1), (1, 0)):                                                        # where the ground of one solid thing meets the ground of the next
    a, b = (slice(0, -dr or None), slice(0, -dc or None)), (slice(dr, None), slice(dc, None))
    rows, cols = np.nonzero((owner[a] != owner[b]) & strip[a] & strip[b])
    for r, c in zip(rows, cols):
        p, q, r2, c2 = owner[r, c], owner[r + dr, c + dc], r + dr, c + dc
        width = math.hypot(ri[r, c] - ri[r2, c2], ci[r, c] - ci[r2, c2]) * s / 100.0 - 0.5 + 0.7
        key = (min(p, q), max(p, q))
        if width < found.get(key, (9.0,))[0]:
            found[key] = (width, r, c, ri[r, c], ci[r, c], ri[r2, c2], ci[r2, c2])
seen = []
for width, r, c, r1, c1, r2, c2 in sorted(found.values()):
    if not 1.0 <= width < 6.0 or min(size[solid[r1, c1]], size[solid[r2, c2]]) < 40:      # 10 m2: a lamp or a bench is no wall, a squad walks round it
        continue
    t, open_ends = np.array([-(c2 - c1), r2 - r1], float), []
    t /= max(np.hypot(*t), 1e-6)
    for sign in (1.0, -1.0):
        for k in range(1, 23):                                                       # 11 m: does a tank stand at both ends?
            rr, cc = int(round(r + sign * t[0] * k)), int(round(c + sign * t[1] * k))
            if not (0 <= rr < men.shape[0] and 0 <= cc < men.shape[1]) or not men_wide[rr, cc]:
                break
            if heavy[rr, cc]:
                open_ends.append((rr, cc))
                break
    if len(open_ends) < 2:
        continue
    x, y = x0 + int((c1 + c2) / 2 * s), y0 + int((r1 + r2) / 2 * s)
    near = sorted((math.hypot(x - q[0], y - q[1]), q[2]) for q in things)[:6]
    if all(math.hypot(x - q[1], y - q[2]) > 300 for q in seen):
        across = math.degrees(math.atan2((r2 - r1), (c2 - c1)))                         # direction from one solid thing to the other: x is the column
        seen.append((round(float(width), 1), x, y, ["%s %.0f m" % (q, d / 100) for d, q in near], round(across)))
kinds = {}
for e in seen:
    kinds.setdefault(" + ".join(sorted(q.split()[0] for q in e[3][:2])), []).append(e[0])
print(len(seen), "openings for squads only")
for k, v in sorted(kinds.items(), key=lambda q: -len(q[1])):
    print("%3d  %s  %s" % (len(v), k, v[:8]))
json.dump(seen, open(W + sys.argv[1] + "/gaps.json", "w"))
