"""Fills the space between the UV islands with the nearest colour, so small mips show no dark seams. After build_knot.py; Blender has no scipy."""
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt
TEX = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/knot/tex/"
empty = np.load(TEX + "raw_empty.npy"); i = distance_transform_edt(empty, return_distances=False, return_indices=True)
for k in "DNM": Image.fromarray(np.load(TEX + "raw_%s.npy" % k)[i[0], i[1]]).save(TEX + "T_PD_NerveKnot_%s.png" % k)
print("FILLED", round(float(empty.mean()), 3))
