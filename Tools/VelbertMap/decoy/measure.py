"""Lit against unlit inside the ring track, as the critic of round 2 did it: mean, share of pixels above 130, red minus blue.
python measure.py [folder]   pictures of decoy_pics.py REAL=1: real_lie<n>_* from 115 m, real_zoom<n>_* at the widest zoom."""
import glob
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

import decoy_layout as DL

U = sys.argv[1] if len(sys.argv) > 1 else "V:/RR_Velbert/decoy/ue"


def mask(lie, arm, pitch, w, h):
    s, t = DL.S[lie] * .97, math.radians(pitch)
    pts = []
    for i in range(120):
        a = 2 * math.pi * i / 120
        n, e = DL.RING_N * s * math.sin(a), DL.RING_E * s * math.cos(a)           # camera looks north, 90 degrees wide
        x, z = n + arm * math.cos(t), -arm * math.sin(t)
        depth, up = x * math.cos(t) - z * math.sin(t), x * math.sin(t) + z * math.cos(t)
        depth = max(depth, 50.0)
        pts.append((w / 2 + e / depth * w / 2, h / 2 - up / depth * w / 2))
    im = Image.new("L", (w, h))
    ImageDraw.Draw(im).polygon(pts, fill=255)
    return np.asarray(im) > 0


if __name__ == "__main__":
    for lie in (1, 2, 3):
        for kind, arm, pitch in (("lie", 11500, 55), ("zoom", 5200, 57)):
            for f in sorted(glob.glob("%s/real_%s%d_*.png" % (U, kind, lie))):
                if "start" in f or "burnt" in f:
                    continue
                im = Image.open(f).convert("RGB")
                a, m = np.asarray(im).astype(float), mask(lie, arm, pitch, *im.size)
                y = a @ (.299, .587, .114)
                print("%-24s inside: mean %5.1f  above 130 %5.2f %%  red-blue %5.1f | outside %5.1f" % (
                    os.path.basename(f)[:-4], y[m].mean(), 100 * (y[m] > 130).mean(), (a[..., 0] - a[..., 2])[m].mean(), y[~m].mean()))
