"""Measures how much the needles of the quill sparkle in the rows of pictures of sp_look.py (scene flicker).   python sp_flicker.py u1_flicker u1_flicker_far

For every pixel: how far the middle picture of three lies OUTSIDE the range of its neighbours in time (brightness 0 to 255). A calm edge that creeps along gives almost
nothing, a needle that appears and disappears gives a lot. Left = quills, right = the scythe, the measure for a calm body.
"""
import sys

import numpy as np
from PIL import Image, ImageFilter

LOOK = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/models/look/"
for name in sys.argv[1:]:
    colour = np.stack([np.asarray(Image.open(LOOK + "%s_%d.png" % (name, k)).convert("RGB"), np.float32) for k in range(8)])
    rows = colour @ np.array([.30, .59, .11], np.float32)
    a, b, c = rows[:-2], rows[1:-1], rows[2:]
    pop = np.maximum(b - np.maximum(a, c), np.minimum(a, c) - b).clip(0)
    grey = (colour[..., 0] < 1.55 * colour[..., 2] + 12) & (rows > 24)                 # bone and needles are grey, the sand of the test map is orange, shadows are black
    body = np.asarray(Image.fromarray(grey.any(0)).convert("L").filter(ImageFilter.MaxFilter(5))) > 0          # and 2 pixels round them
    cut = int(rows.shape[2] * (.60 if "far" not in name else .575))
    for part, where in (("quills", np.s_[:, :, :cut]), ("scythe", np.s_[:, :, cut:])):
        q, m = pop[where], body[where[1:]]
        print("%s %s: %d px of body, mean pop %.2f, share of pixels popping over 20: %.2f %%" % (name, part, m.sum(), q[:, m].mean(), 100 * (q[:, m] > 20).mean()))
    worst = Image.fromarray((pop.max(0) * 4).clip(0, 255).astype(np.uint8))
    Image.fromarray((body * 255).astype(np.uint8)).save(LOOK + name + "_body.png")
    worst.save(LOOK + name + "_pop.png")
