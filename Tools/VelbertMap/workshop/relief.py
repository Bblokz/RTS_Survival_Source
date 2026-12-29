"""Relief, tone, roughness and metal of single lanes of the Metal sheet, not of the whole picture (the way the outside audit measured).    python relief.py [folder ...]"""
import sys

import numpy as np
from PIL import Image

from tex_gen import LANES

for folder in sys.argv[1:] or ["V:/RR_Velbert/workshop/tex"]:
    im = {k: np.asarray(Image.open("%s/T_VEL_WS_Metal_%s.png" % (folder, k)).convert("RGB")).astype(float) for k in ("BC", "N", "ORM")}
    for name, (a, b) in LANES["Metal"].items():
        h = im["BC"].shape[0]
        bc, n, orm = (im[k][int(a * h):int(b * h)] for k in ("BC", "N", "ORM"))
        v = n / 127.5 - 1
        tilt = np.degrees(np.arctan2(np.hypot(v[..., 0], v[..., 1]), np.maximum(v[..., 2], 1e-3)))
        grey = bc @ (.2126, .7152, .0722)
        print("%-34s %-13s tone sd %4.1f  tilt mean %4.1f  under 2 deg %3.0f %%  rough %.2f-%.2f  metal %.2f-%.2f  steel brightness %s" % (folder[-30:], name, grey.std(), tilt.mean(), 100 * (tilt < 2).mean(), *np.percentile(orm[..., 1] / 255, (5, 95)),
              *np.percentile(orm[..., 2] / 255, (5, 95)), "%.0f" % grey[orm[..., 2] > 150].mean() if (orm[..., 2] > 150).any() else "-"))
