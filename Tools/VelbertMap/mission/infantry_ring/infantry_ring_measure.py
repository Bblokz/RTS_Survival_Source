"""python infantry_ring_measure.py <folder with the pictures and infantry_units.json>
For every soldier: CIE lightness of the ring against the same pixels in the picture without rings. Asked for: 25 or more for own soldiers."""
import json
import sys

import numpy as np
from PIL import Image

ASKED = 25.0
RING_CM = (40.0, 55.0)
FEET_BELOW_CM = 90.0            # the middle of a soldier stands about this high above his ring
PITCH = np.radians(58.0)


def lightness(path):
    c = np.asarray(Image.open(path).convert("RGB"), float) / 255
    c = np.where(c > .04045, ((c + .055) / 1.055) ** 2.4, c / 12.92)
    y = c @ np.array([.2126, .7152, .0722])
    return np.where(y > .008856, 116 * np.cbrt(y) - 16, 903.3 * y)


folder = sys.argv[1].rstrip("/") + "/"
units = json.load(open(folder + "infantry_units.json"))
for name in sorted(n for n in units if n.endswith("_on")):
    on, off = lightness(folder + name + ".png"), lightness(folder + name[:-3] + "_off.png")
    height, width = on.shape
    if (width, height) != (1600, 900):
        print("%s is %dx%d, not 1600x900: places are wrong, not measured" % (name, width, height))
        continue
    yy, xx = np.mgrid[:height, :width]
    rows = []
    for x, y, scale in units[name]["ger"]:
        feet = y + FEET_BELOW_CM * scale * np.cos(PITCH)
        far = np.hypot(xx - x, (yy - feet) / np.sin(PITCH)) / scale
        band = (far > RING_CM[0]) & (far < RING_CM[1])
        if band.sum() < 20:
            continue
        # The line fills under half of the band: its brightest quarter is the line.
        line = band & (on >= np.percentile(on[band], 75))
        rows.append((on[line].mean(), off[line].mean()))         # the same pixels: rough ground must not count as a ring
    if not rows:
        print("%-22s no own soldier in the picture" % name)
        continue
    gaps = [ring - ground for ring, ground in rows]
    print("%-22s own %d: ring L %.0f, ground L %.0f, gap least %.0f median %.0f  %s" % (
        name, len(rows), np.median([r for r, _ in rows]), np.median([g for _, g in rows]), min(gaps), np.median(gaps), "ok" if min(gaps) >= ASKED else "TOO LITTLE"))
