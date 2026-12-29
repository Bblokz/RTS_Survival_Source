"""Russians with the enemy owner: colour difference of the man (0.45 m) and of the red circle under him against clean ground (2.0..3.0 m, outside the circle).   python light_read_enemy.py"""
import os
os.environ["LIGHT_PLAN"] = "light_tune_plan"
import contextlib, io
with contextlib.redirect_stdout(io.StringIO()):
    from light_read import *      # noqa: F401,F403
    from light_read import men, local, NAMES, RAW
import numpy as np
from PIL import Image
BINS = np.arange(.5, 2.0, .15)
print("size view      ground version     man       circle    (each man)")
for size, prefix in ((1920, ""), (1280, "720_")):
    for (d, v, side, kind), spots in sorted(men.items(), key=lambda k: (k[0][1], k[0][3], k[0][0])):
        for name in [n for n in NAMES if NAMES[n] == d and side == "Russian"]:
            p = RAW + "%s%s_%s.png" % (prefix, v, name)
            if not os.path.exists(p): continue
            im, a, b = np.asarray(Image.open(p).convert("RGB"), float), [], []
            for at in spots:
                f, g = local(v, im.shape[1], im.shape[0], (at[0], at[1], at[2]), 0); body = np.hypot(f, g) < .45
                f, g = local(v, im.shape[1], im.shape[0], (at[0], at[1], at[2] - 100), 0); far = np.hypot(f, g); ground = np.median(im[(far > 2) & (far < 3)], axis=0)      # the circle lies on the ground
                a.append(np.linalg.norm(im[body].mean(0) - ground))
                b.append(max(np.linalg.norm(im[(far >= r) & (far < r + .15)].mean(0) - ground) for r in BINS))
            print("%-4d %-8s %-6s %-9s man %3.0f   circle %3.0f   %s" % (size, v, kind, name, np.mean(a), np.mean(b), ["%.0f/%.0f" % q for q in zip(a, b)]))
