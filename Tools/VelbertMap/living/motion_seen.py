"""What really moves in the pictures of the map: compares <view>_1.png and <view>_2.png (0.9 s apart) where plan.json has a living thing.
    python motion_seen.py    -> table; counts things with at least 40 changed pixels (more than 14 of 255) at 1600 x 900."""
import json
import math
import os

import numpy as np
from PIL import Image

UE, W, H = "V:/RR_Velbert/living/ue/", 1600, 900


def places():
    import re
    text = open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/living/pics.py", encoding="utf-8").read()
    return [(n, float(x), float(y), float(a)) for n, x, y, a in re.findall(r'\("(map_\w+)", (-?\d+), (-?\d+), (\d+)\)', text)]


def main():
    placed = json.load(open("V:/RR_Velbert/living/placed.json"))["placed"]
    heights = np.load("V:/RR_Velbert/terrain/gen/height.npy")
    c, s = math.cos(math.radians(58)), math.sin(math.radians(58))
    for name, x, y, arm in places() + [(n + "_paler", *rest) for n, *rest in places() if n in ("map_warm", "map_stumps")]:
        try:
            a, b = [np.asarray(Image.open(UE + "%s_%d.png" % (name, k)).convert("RGB")).astype(int) for k in (1, 2)]
        except FileNotFoundError:
            continue
        change = np.abs(a - b).max(axis=2) > 14
        if os.path.exists(UE + name.replace("_paler", "") + "_1_without.png"):                                  # heather and Radixite move as well: only pixels where my things make a difference are mine
            p, q = [np.asarray(Image.open(UE + "%s_%d_without.png" % (name.replace("_paler", ""), k)).convert("RGB")).astype(int) for k in (1, 2)]
            mine = (np.abs(a - p).max(axis=2) > 14) | (np.abs(b - q).max(axis=2) > 14)
            change &= mine & ~(np.abs(p - q).max(axis=2) > 14)
        z0 = float(heights[int(50400 - x) // 100, int(y + 50400) // 100]) + 100
        cam, seen, still = (x - arm * c, y, z0 + arm * s), [], []
        for p in placed:
            dx, dy, dz = p["at"][0] - cam[0], p["at"][1] - cam[1], p["at"][2] + 100 - cam[2]
            d = dx * c - dz * s
            if d < 100:
                continue
            u, v = W / 2 + dy / d * W / 2, H / 2 - (dx * s + dz * c) / d * W / 2
            if not (20 < u < W - 20 and 20 < v < H - 20):
                continue
            r = int(max(20, 220 / d * W / 2))
            n = int(change[max(int(v) - r, 0):int(v) + r, max(int(u) - r, 0):int(u) + r].sum())
            (seen if n >= 40 else still).append("%s %d" % (p["label"][8:], n))
        print("%-15s changed %.2f%%  moving %d  still %d | %s || %s" % (name, 100 * change.mean(), len(seen), len(still), ", ".join(seen[:14]), ", ".join(still[:10])))


if __name__ == "__main__":
    main()
