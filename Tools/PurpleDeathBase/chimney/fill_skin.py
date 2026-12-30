"""Fills the space between the UV islands with the nearest colour, so small mips show no dark seams. After build_chimney.py; Blender has no scipy."""
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt
TEX = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/chimney/tex/"
empty = np.asarray(Image.open(TEX + "raw_empty.png")) > 0; i = distance_transform_edt(empty, return_distances=False, return_indices=True)
for k in "DNM": Image.fromarray(np.asarray(Image.open(TEX + "raw_%s.png" % k))[i[0], i[1]]).save(TEX + "T_PD_CloudChimney_%s.png" % k)
print("FILLED", round(float(empty.mean()), 3))
