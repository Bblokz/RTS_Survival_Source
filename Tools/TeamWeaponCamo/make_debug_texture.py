"""Calibration texture for the Flak 88: each part a flat colour with a 25 cm 3D checker, shared texels striped white,
unused texels kept from the Brummbar atlas. Usage: python make_debug_texture.py <flak88 folder>"""
import os
import sys

import numpy as np
from PIL import Image

folder = sys.argv[1]
maps = np.load(os.path.join(folder, "flak88_maps.npz"))
part, pos, count = maps["part"], maps["pos"], maps["count"]
atlas = np.asarray(Image.open(os.path.join(folder, "Brummbar_Yelow_Camo.png")).convert("RGBA")).astype(np.float32) / 255
colours = np.array([[0.85, 0.85, 0.85], [0.1, 0.3, 1.0], [1.0, 0.45, 0.1], [1.0, 0.9, 0.1], [0.85, 0.1, 0.85]])
checker = (np.floor(pos / 0.25).astype(int).sum(2) % 2).astype(np.float32)
paint = colours[np.clip(part, 0, 4)] * (0.55 + 0.45 * checker[..., None])
ys, xs = np.mgrid[0:2048, 0:2048]
stripes = ((xs + ys) // 6 % 2 == 0) & (count > 1)
paint[stripes] = paint[stripes] * 0.5 + 0.5
out = atlas.copy()
used = part >= 0
out[used, :3] = paint[used]
# a few texels of bleed so mip maps and filtering do not pull in the atlas at island edges
from scipy import ndimage
grown = ndimage.binary_dilation(used, iterations=4) & ~used
_, (iy, ix) = ndimage.distance_transform_edt(~used, return_indices=True)
out[grown, :3] = out[iy[grown], ix[grown], :3]
Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(os.path.join(folder, "drafts", "Z_Debug.png"))
