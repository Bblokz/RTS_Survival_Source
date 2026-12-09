"""Crop of the offline reach raster round a point: python dom_reach_debug.py <x north m> <y east m> [half m] [out.png]
grey = free, black = wall / mass / disc, red = too steep, green tint = medium hull centre fits, blue = heavy fits."""
import sys
import numpy as np
from PIL import Image
import dom_terrain_gen as G


def run(x, y, half=30.0, out="reach_debug.png", g=None):
    if g is None:
        g = G.Gen(); g.build_heights(); g.build_dress(); g.build_layers(); g.check()
    d = g.dbg
    C, N = d["C"], d["N"]
    r, c = int((G.HALF - x * 100.0) / C), int((y * 100.0 + G.HALF) / C)
    k = int(half * 100.0 / C)
    sl = (slice(max(0, r - k), min(N, r + k)), slice(max(0, c - k), min(N, c + k)))
    img = np.full(d["blocked"][sl].shape + (3,), 150, np.uint8)
    dist = d["dist"][sl]
    img[dist > 170.0] = (90, 190, 90)
    img[dist > 210.0] = (90, 120, 220)
    img[d["blocked"][sl]] = (0, 0, 0)
    img[d["steep"][sl]] = (220, 40, 40)
    Image.fromarray(img).resize((img.shape[1] * 3, img.shape[0] * 3), Image.NEAREST).save(out)
    return g


if __name__ == "__main__":
    a = sys.argv[1:]
    run(float(a[0]), float(a[1]), float(a[2]) if len(a) > 2 else 30.0, a[3] if len(a) > 3 else "reach_debug.png")
