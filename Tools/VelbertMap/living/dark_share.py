"""The rule of the mission in the pictures of pics.py: an unlit lie and a blacked-out mill have less than 0.5 % of their pixels above 130 of 255.
    python dark_share.py    -> share above 130 for each view and state, with the living things and without them."""
import glob
import os

import numpy as np
from PIL import Image

UE = "V:/RR_Velbert/living/ue/"


def share(path):
    p = np.asarray(Image.open(path).convert("RGB")).astype(float)
    return 100.0 * float(((p @ (0.2126, 0.7152, 0.0722)) > 130).mean()), 100.0 * float((p.max(axis=2) > 130).mean())


for state in ("start", "dark", "fallen", "1"):
    for path in sorted(glob.glob(UE + "map_*_%s.png" % state)):
        bare = path.replace(".png", "_without.png")
        with_mine, without = share(path), share(bare) if os.path.exists(bare) else None
        if without is None and state != "1":
            continue
        print("%-24s brightness > 130: %.2f %%   brightest channel > 130: %.2f %%%s%s" % (os.path.basename(path)[:-4], *with_mine, "" if without is None else "   without mine %.2f / %.2f %%" % without,
              "   ABOVE 0.5" if (state == "dark" or (state == "start" and "works" not in path)) and with_mine[0] >= 0.5 else ""))
