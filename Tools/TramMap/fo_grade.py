"""Round 11: grade this map's paving and dirt-lane colour textures to the darker Film ground (desktop Python).
Same maths and values as M_BerlinRoad's SettsGrade (BerlinMap/roads/rd_ue_build.py, MI_BerlinRoad_S_A), done in the
texture because M_GroundPath_Road has no brightness or saturation parameter and is shared. fo_apply step `mat` imports
the results from Saved/TramMap/r11/tex; the shared textures stay as they are."""
import numpy as np
from PIL import Image

import fo_world as W

SRC = 'D:/Blender/BlenderProjects/BlenderTanks/GroundPath/'
JOBS = [('out_berlinlane/T_GroundPath_BerlinSett_BC.png', 'T_FO_LaneSett_BC', 0.35, 0.70, 1.018, 0.09),
        ('out_settjunction/T_FO_SettJunction_BC.png', 'T_FO_SettJunctionGraded_BC', 0.35, 0.70, 1.018, 0.09),
        ('out_berlinlane/T_GroundPath_BerlinTrack_BC.png', 'T_FO_LaneTrack_BC', 0.55, 0.85, 0.62, None)]
OUT = W.SAVED / 'r11/tex'
OUT.mkdir(parents=True, exist_ok=True)
for src, name, sat, con, bri, mid in JOBS:
    im = Image.open(SRC + src)
    a = np.asarray(im).astype(np.float32) / 255.0
    rgb, rest = a[..., :3], a[..., 3:]
    lin = np.where(rgb <= 0.04045, rgb / 12.92, ((rgb + 0.055) / 1.055) ** 2.4)
    luma = (lin @ np.array([0.2126, 0.7152, 0.0722], np.float32))[..., None]
    m = float(luma.mean()) if mid is None else mid
    out = np.clip(((luma + (lin - luma) * sat) - m) * con + m, 0.002, 1.0) * bri
    out = np.where(out <= 0.0031308, out * 12.92, 1.055 * np.clip(out, 1e-6, 1) ** (1 / 2.4) - 0.055)
    res = np.concatenate([np.clip(out, 0, 1), rest], axis=-1)
    Image.fromarray((res * 255 + 0.5).astype(np.uint8), im.mode).save(OUT / (name + '.png'))
    print(name, im.mode, im.size, 'mean before', lin.reshape(-1, 3).mean(0).round(3), 'after sRGB', out.reshape(-1, 3).mean(0).round(3))
