"""Free half-widths left/right along each lane (system python). Prints a per-lane table and writes fit.json + a
preview PNG of the corridor."""
import json
import sys

import numpy as np
from PIL import Image, ImageDraw

import rd_common as C

TAG = sys.argv[1] if len(sys.argv) > 1 else "Ger"
H = C.load_height(TAG)
G, lab = C.obstacle_grid(TAG, H)
lanes = C.lane_points()
res = {}
for lid, pts in lanes.items():
    line = C.fillet(pts, 3000.0)
    t, n = C.frames(line)
    free = np.full((len(line), 2), 1600.0)
    for side, sg in ((0, 1.0), (1, -1.0)):
        for d in range(0, 1601, 50):
            p = line + n * sg * d
            i = np.clip(np.round((p[:, 0] - C.ORIGIN) / 100).astype(int), 0, C.N - 1)
            j = np.clip(np.round((p[:, 1] - C.ORIGIN) / 100).astype(int), 0, C.N - 1)
            hit = G[j, i] & (free[:, side] > d)
            free[hit, side] = d
    res[lid] = dict(line=line.tolist(), free=free.tolist())
    tot = free.sum(1)
    L = len(line)
    print("%-13s %5.0f m  min-half %4.1f m  pct both>=7.4m %3.0f%%  >=3.5m %3.0f%%  >=13m %3.0f%%  total-width p10 %4.1f p50 %4.1f"
          % (lid, L, free.min() / 100, 100 * np.mean(free.min(1) >= 740), 100 * np.mean(free.min(1) >= 350),
             100 * np.mean(free.min(1) >= 1300), np.percentile(tot, 10) / 100, np.percentile(tot, 50) / 100))
json.dump(res, open(C.SAVED / ("fit_%s.json" % TAG), "w"))

# preview: play area 520 x 1000 m at 1 px/m
x0, y1 = -26000, 50000
img = Image.new("RGB", (520, 1000), (40, 40, 40))
px = img.load()
for (i, j) in lab:
    x, y = C.ORIGIN + i * 100, C.ORIGIN + j * 100
    u, v = int((x - x0) / 100), int((y1 - y) / 100)
    if 0 <= u < 520 and 0 <= v < 1000:
        px[u, v] = (150, 110, 90)
dr = ImageDraw.Draw(img)
cols = {"north_lane": (90, 200, 255), "central_lane": (255, 220, 80), "south_lane": (120, 255, 120),
        "road_east": (255, 90, 90), "flank_lane": (220, 120, 255), "flank_spur": (255, 160, 60)}
for lid, r in res.items():
    pts = [((x - x0) / 100, (y1 - y) / 100) for x, y in r["line"][::5]]
    dr.line(pts, fill=cols[lid], width=1)
img.save(C.SAVED / ("fit_%s.png" % TAG))
