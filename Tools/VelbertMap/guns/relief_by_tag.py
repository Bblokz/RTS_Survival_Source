"""Which material of an atlas is flat: relief (as pbr_gate.py measures it) and share of the texels per tag.   python relief_by_tag.py Tower"""
import sys
import numpy as np
from PIL import Image
import vg_raster as R
a = sys.argv[1]
d = np.load("V:/RR_Velbert/blender/guns/atlas_%s.npz" % a)
n = np.asarray(Image.open("V:/RR_Velbert/guns/tex/T_VEL_GUN_%s_N.png" % a).resize((512, 512), Image.BOX), np.float32) / 255 * 2 - 1
idx, _ = R.rasterize(d["uv"], 512)
m = idx >= 0
tag, s = d["tag"][idx[m]], np.hypot(n[..., 0], n[..., 1])[m]
for t in np.unique(tag):
    k = tag == t
    print("%-9s %5.1f %%  relief %.3f" % (d["tags"][t], 100 * k.mean(), np.sqrt((s[k] ** 2).mean())))
