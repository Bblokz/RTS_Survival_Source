"""Two calibration textures that encode the atlas coordinate as hue (U in one, V in the other), hue 0.12-0.88 so red
(the team colour key) never appears. Pictured in game they show which (u, v) each part of the gun samples.
Usage: python make_uv_code_textures.py <drafts folder>"""
import colorsys
import os
import sys

import numpy as np
from PIL import Image

N = 2048
folder = sys.argv[1]
ramp = np.linspace(0, 1, N, endpoint=False) + 0.5 / N
palette = np.array([colorsys.hsv_to_rgb(0.12 + 0.76 * t, 1.0, 0.9) for t in np.linspace(0, 1, 256)])
grid = np.ones(N)
grid[(np.arange(N) % 128) < 3] = 0.35
for name, axis in (("Z_UCode", 1), ("Z_VCode", 0)):
    index = (ramp * 255).astype(int)
    colour = palette[index]
    image = np.repeat(colour[None, :, :], N, 0) if axis == 1 else np.repeat(colour[:, None, :], N, 1)
    image = image * grid[None, :, None] * grid[:, None, None]
    Image.fromarray((image * 255).astype(np.uint8)).save(os.path.join(folder, name + ".png"))
