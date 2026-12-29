"""python units_measure.py <folder with units.json>   How far each unit of the pictures of req/play_look.py stands out from its ground (goal: 10 points of brightness).
A unit = the pixels in a small ellipse round its place that belong to it (middle part); ground = the ring round it."""
import json, os, sys
import numpy as np
from PIL import Image
D = sys.argv[1].rstrip("/") + "/"
J = json.load(open(D + "units.json"))
for name, spots in J.items():
    if not any(spots.values()) or not os.path.exists(D + name + ".png"):
        continue
    L = np.asarray(Image.open(D + name + ".png").convert("RGB"), float) @ [.2126, .7152, .0722]
    yy, xx = np.mgrid[:L.shape[0], :L.shape[1]]
    k = 2.0 if name.endswith("close") else 1.0
    row = []
    for kind, pts in spots.items():
        r = (52.0 if kind in ("pz4", "t34") else 9.0) * k
        got = []
        for x, y in pts:
            if not (r < x < L.shape[1] - r and r < y < L.shape[0] - r):
                continue
            d = np.hypot((xx - x), (yy - y) * 1.25)
            inner, ring = L[d < r * .75], L[(d > r * 1.9) & (d < r * 2.8)]
            got.append((inner.mean(), np.median(ring)))
        if got:
            a = np.mean(got, 0)
            row.append("%s %3.0f on %3.0f = %+3.0f%s" % (kind, a[0], a[1], a[0] - a[1], "" if abs(a[0] - a[1]) >= 10 else " (!)"))
    print("%-18s %s" % (name, "   ".join(row)))
