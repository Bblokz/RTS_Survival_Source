"""Turns the renders into Icons/T_WB_<Name>.png: 128 px, transparent, a little sharpened, without colour in empty pixels.

  python wb_icon_finish.py <render dir> [Name,Name]
"""
import glob
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
SIZE = 128
GAMMA = 0.94


def finish(source):
    picture = np.asarray(Image.open(source).convert("RGBA")).astype(np.float32) / 255.0
    alpha = picture[..., 3:4]
    # Scale with the colour weighted by alpha, or the edges turn dark.
    flat = np.concatenate([picture[..., :3] * alpha, alpha], axis=2)
    planes = [Image.fromarray(flat[..., i]).resize((SIZE, SIZE), Image.LANCZOS) for i in range(4)]
    small = np.clip(np.stack([np.asarray(p) for p in planes], axis=2), 0, 1)
    alpha = small[..., 3:4]
    color = np.where(alpha > 1 / 255, small[..., :3] / np.maximum(alpha, 1 / 255), 0)
    # Lifts the middle tones a little: the icons sit on dark steel.
    color = np.clip(color, 0, 1) ** GAMMA
    out = Image.fromarray((np.concatenate([np.clip(color, 0, 1), alpha], axis=2) * 255 + 0.5).astype(np.uint8), "RGBA")
    rgb = out.convert("RGB").filter(ImageFilter.UnsharpMask(1.2, 60, 2))
    out = Image.merge("RGBA", (*rgb.split(), out.getchannel("A")))
    return out


if __name__ == "__main__":
    wanted = sys.argv[2].split(",") if len(sys.argv) > 2 else None
    os.makedirs(os.path.join(HERE, "Icons"), exist_ok=True)
    for source in sorted(glob.glob(os.path.join(sys.argv[1], "*.png"))):
        name = os.path.splitext(os.path.basename(source))[0]
        if wanted and name not in wanted:
            continue
        finish(source).save(os.path.join(HERE, "Icons", "T_WB_%s.png" % name))
        print(name)
