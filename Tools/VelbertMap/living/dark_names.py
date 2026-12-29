"""python dark_names.py [threshold]   Names what is brighter than 130 of 255 in the start and dark pictures of pics.py: every bright patch with its size, its place on the ground, whether it is
there without my things as well, and what stands next to it (burning_<state>.json). -> table, and living/ue/bright_<view>_<state>.png with the patches framed."""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

import motion_seen as seen

UE, W, H, LIMIT = seen.UE, seen.W, seen.H, float(sys.argv[1]) if len(sys.argv) > 1 else 130.0
LUM, C, S = (0.2126, 0.7152, 0.0722), math.cos(math.radians(58)), math.sin(math.radians(58))
heights = np.load("V:/RR_Velbert/terrain/gen/height.npy")


def ground(cam, u, v):
    """Where the line of sight of this pixel meets the ground."""
    side, up = (u - W / 2) / (W / 2), (H / 2 - v) / (W / 2)
    d = np.array((C + up * S, side, -S + up * C))                       # the camera looks north (+X), 58 degrees down
    p = np.array(cam, float)
    for _ in range(4000):
        i, j = int(50400 - p[0]) // 100, int(p[1] + 50400) // 100
        if 0 <= i < heights.shape[0] and 0 <= j < heights.shape[1] and p[2] <= heights[i, j]:
            break
        p += d * 25
    return p


for name, x, y, arm in seen.places():
    for state in ("start", "dark"):
        path = UE + "%s_%s.png" % (name, state)
        if not os.path.exists(path):
            continue
        image = Image.open(path).convert("RGB")
        light = np.asarray(image).astype(float) @ LUM
        bare = UE + "%s_%s_without.png" % (name, state)
        other = np.asarray(Image.open(bare).convert("RGB")).astype(float) @ LUM if os.path.exists(bare) else None
        stands = [s for s in json.load(open(UE + "burning_%s.json" % state))["stands"] if s[0] not in ("Sun",) and not s[0].startswith(("Landscape", "FILL_", "Sky", "Fog"))]
        burning = json.load(open(UE + "burning_%s.json" % state))["burning"]
        z0 = float(heights[int(50400 - x) // 100, int(y + 50400) // 100]) + 100
        cam = (x - arm * C, y, z0 + arm * S)
        patches, n = ndimage.label(ndimage.binary_dilation(light > LIMIT, iterations=6))
        print("== %s %s: %.2f %% above %d%s, %d patches" % (name, state, 100 * (light > LIMIT).mean(), LIMIT, "" if other is None else " (without mine %.2f %%)" % (100 * (other > LIMIT).mean()), n))
        rows, draw = [], ImageDraw.Draw(image)
        for k, box in enumerate(ndimage.find_objects(patches), 1):
            hot = (patches == k) & (light > LIMIT)
            v, u = [float(q.mean()) for q in np.nonzero(hot)]
            p = ground(cam, u, v)
            near = sorted((math.hypot(s[2] - p[0], s[3] - p[1]), s[0]) for s in stands)[:4]
            lamps = sorted((math.hypot(b[6] - p[0], b[7] - p[1]), b[0] + "/" + b[2]) for b in burning if b[4] is not None and not b[0].startswith("FILL_") and b[0] != "Sun")[:1]
            rows.append((int(hot.sum()), "%5d px, max %3.0f, at (%d, %d)%s | near: %s%s" % (hot.sum(), light[hot].max(), p[0], p[1], "" if other is None else ", also without mine" if (other[hot] > LIMIT - 15).mean() > 0.5 else ", MINE",
                         ", ".join("%s %.0f m" % (q[1], q[0] / 100) for q in near), " | lamp: %s %.0f m" % (lamps[0][1], lamps[0][0] / 100) if lamps and lamps[0][0] < 1500 else "")))
            draw.rectangle((box[1].start, box[0].start, box[1].stop, box[0].stop), outline=(255, 0, 255), width=2)
        for _n, text in sorted(rows, reverse=True)[:14]:
            print("  " + text)
        image.save(UE + "bright_%s_%s.png" % (name, state))
