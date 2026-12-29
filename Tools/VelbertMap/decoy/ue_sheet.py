"""ue_sheet.py <out name> <picture names...>: two columns of V:/RR_Velbert/decoy/ue/<name>.png -> V:/RR_Velbert/decoy/pics/<out>.jpg, with the mean brightness of each."""
import sys

import numpy as np
from PIL import Image

U, w = "V:/RR_Velbert/decoy/", 1000
ims = [Image.open(U + "ue/%s.png" % n).convert("RGB") for n in sys.argv[2:]]
for n, i in zip(sys.argv[2:], ims):
    print(n, i.size, "mean", round(float(np.asarray(i.convert("L")).mean()), 1))
h = w * ims[0].size[1] // ims[0].size[0]
s = Image.new("RGB", (2 * w, (len(ims) + 1) // 2 * h))
for q, i in enumerate(ims):
    s.paste(i.resize((w, h), Image.LANCZOS), (q % 2 * w, q // 2 * h))
s.save(U + "pics/%s.jpg" % sys.argv[1], quality=88)
