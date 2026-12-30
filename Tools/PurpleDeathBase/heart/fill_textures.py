"""Fills the empty space between UV islands with the nearest colour, so small mips show no dark seams. Run after build_heart.py."""
import os
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt
TEX = r"D:\UE5Projects\RTS_Survival\Saved\PurpleFaction\base\heart\tex"
for name in ("LivingHeart", "HeartEgg"):
    path = lambda k: os.path.join(TEX, "T_PD_%s_%s.png" % (name, k))
    empty = np.asarray(Image.open(path("D"))).max(-1) == 0
    if not empty.any(): print(name, "is full already"); continue
    i = distance_transform_edt(empty, return_distances=False, return_indices=True)
    for k in "DNM": Image.fromarray(np.asarray(Image.open(path(k)))[i[0], i[1]]).save(path(k))
    print(name, "filled", round(float(empty.mean()), 3))
