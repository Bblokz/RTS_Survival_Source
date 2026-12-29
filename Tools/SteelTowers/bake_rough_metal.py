# Bakes T_SteelTowersAtlas_RoughMetal (R = the original roughness, G = metallic mask) at 2048 from the atlas
# diffuse (system python: numpy + cv2). The diffuse and roughness TGAs come from ue_steel_towers.py export().
#   python bake_rough_metal.py <dir with T_Steel_Diffuse.tga, T_Steel_Roughness.tga> [out.png]
# Atlas quadrants: top left concrete (footings), top right grey steel, bottom left rusty steel, bottom right the
# flat dark colour of the cables.
import os
import sys

import cv2
import numpy as np
from PIL import Image

src = sys.argv[1]
out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(src, "T_SteelTowersAtlas_RoughMetal.png")
d = np.array(Image.open(os.path.join(src, "T_Steel_Diffuse.tga")).convert("RGB"), np.float32) / 255
rough = np.array(Image.open(os.path.join(src, "T_Steel_Roughness.tga")).convert("RGB"))[..., 0]
size = 2048
d = cv2.resize(d, (size, size), interpolation=cv2.INTER_AREA)
rough = cv2.resize(rough, (size, size), interpolation=cv2.INTER_AREA)


def sstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


soft = cv2.GaussianBlur(d, (0, 0), 1.2)
lum = soft @ np.array((0.3, 0.59, 0.11), np.float32)
redness = (soft[..., 0] - soft[..., 2]) / np.maximum(soft.max(axis=-1), 1e-3)
metal = np.zeros((size, size), np.float32)
h = size // 2
# (quadrant, brightness ramp of exposed steel, redness ramp where it turns into rust)
for (y, x), ramp, red in (((0, h), (0.28, 0.42), (0.13, 0.30)), ((h, 0), (0.33, 0.46), (0.20, 0.34))):
    q = (slice(y, y + h), slice(x, x + h))
    steel = sstep(*ramp, lum[q])
    rusty = sstep(*red, redness[q])
    metal[q] = 0.12 + steel * (1 - rusty) * 0.68 - rusty * 0.04
rgb = np.zeros((size, size, 3), np.uint8)
rgb[..., 0] = rough
rgb[..., 1] = np.clip(metal * 255 + 0.5, 0, 255).astype(np.uint8)
cv2.imwrite(out, rgb[..., ::-1])
for name, q in (("concrete", (0, 0)), ("grey steel", (0, h)), ("rusty steel", (h, 0)), ("cables", (h, h))):
    s = (slice(q[0], q[0] + h), slice(q[1], q[1] + h))
    m = metal[s]
    lin = (d[s] ** 2.2).mean(axis=-1)
    bare = m > 0.5
    print("MASK %-11s metal mean %.2f, share >0.5 %.2f, rough mean %.2f std %.2f, linear base where >0.5 %.3f"
          % (name, m.mean(), bare.mean(), rough[s].mean() / 255, rough[s].std() / 255,
             lin[bare].mean() if bare.any() else 0))
