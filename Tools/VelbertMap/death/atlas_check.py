"""Measures the hard and the story atlas per part, before and after. python atlas_check.py <folder> [<folder>]
L = spread of luminance, dark % = share over 130, tilt = mean normal tilt, flat = share under 2 degrees, R and M = 5th to 95th percentile, mid = metallic between .15 and .8."""
import sys

import numpy as np
from PIL import Image

PARTS = {"Hard": dict(shell=0, ring=1, fin=2, iron=3, inside=7, tear=8, board=6, box=10), "Story": dict(tyre=2, coal=3, sack=4, bar=5, sheet=6, pipe=7, bag=8, plank=1)}
read = lambda folder, name, kind: np.asarray(Image.open("%s/T_VEL_DTH_%s_%s.png" % (folder, name, kind)).convert("RGB"), np.float32)
for name, parts in PARTS.items():
    kind = np.load("V:/RR_Velbert/death/maps/%s.npz" % name.lower())["kind"]
    for part, number in parts.items():
        for folder in sys.argv[1:]:
            at = kind == number
            bc, n, orm = (read(folder, name, s)[at] for s in ("BC", "N", "ORM"))
            lum = bc @ (.2126, .7152, .0722)
            tilt = np.degrees(np.arccos(np.clip(n[:, 2] / 127.5 - 1, -1, 1)))
            r, m = orm[:, 1] / 255, orm[:, 2] / 255
            q = lambda a: "%.2f-%.2f" % tuple(np.percentile(a, (5, 95)))
            print("%-6s %-7s %-26s L %5.1f mean %5.1f over130 %5.2f%% tilt %5.1f flat %3.0f%% R %s M %s metal %4.1f%% mid %4.1f%%" % (
                name, part, folder[-26:], lum.std(), lum.mean(), 100 * (lum > 130).mean(), tilt.mean(), 100 * (tilt < 2).mean(), q(r), q(m), 100 * (m > .8).mean(), 100 * ((m > .15) & (m < .8)).mean()))
