"""Lit contact sheet of the texture sets (raking light, 2 x 2 tiles).   python tex_look.py out.jpg Set ..."""
import sys

import numpy as np
from PIL import Image

T = "V:/RR_Velbert/workshop/tex/T_VEL_WS_%s_%s.png"
out = []
for k in sys.argv[2:]:
    bc, n, orm = (np.asarray(Image.open(T % (k, s)).convert("RGB"), float) / 255 for s in ("BC", "N", "ORM"))
    nn = n * 2 - 1
    l = np.array([-.55, -.45, .7])
    l /= np.linalg.norm(l)
    v = np.array([0, 0, 1.0])
    hv = (l + v) / np.linalg.norm(l + v)
    dif = np.clip(nn @ l, 0, 1)[..., None]
    gl = np.clip(1 - orm[..., 1:2], .05, 1)
    sp = np.clip(nn @ hv, 0, 1)[..., None] ** (4 + 120 * gl ** 2) * (.15 + 1.6 * gl ** 2)
    a, m = bc ** 2.2, orm[..., 2:]
    c = a * (1 - m) * (dif * 1.6 + .35) * orm[..., :1] + sp * (a * m * 1.6 + .04 * (1 - m)) + a * m * .5
    img = np.clip(c, 0, 1) ** (1 / 2.2)
    out.append(img)
s = 760
im = Image.new("RGB", (s * min(3, len(out)), s * ((len(out) + 2) // 3)))
for i, a in enumerate(out):
    im.paste(Image.fromarray((a * 255).astype(np.uint8)).resize((s, s), Image.LANCZOS), (i % 3 * s, i // 3 * s))
im.save(sys.argv[1], quality=90)
