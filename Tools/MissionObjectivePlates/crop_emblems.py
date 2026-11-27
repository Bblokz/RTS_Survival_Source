"""Crops the Blender emblem renders (Saved/ObjectiveEmblemDesigns/build_emblems.py) for the objective plates.

The body (alpha ~1) is centred on a canvas with the same margin on every side, wide enough for the baked drop shadow,
so UW_Mission can size the image from the body and the body stays centred in its slot.
Prints the canvas aspect and the margin fraction that W_MissionObjectivePlate.cpp's emblem constants use.
"""
import sys

import numpy as np
from PIL import Image

SRC = r"D:\UE5Projects\RTS_Survival\Saved\ObjectiveEmblemDesigns\Final"
DST = r"D:\UE5Projects\RTS_Survival\Source\Tools\MissionObjectivePlates\Emblems"
OUT_HEIGHT = 512
BODY_ALPHA = 0.98
MARGIN_OF_BODY_HEIGHT = 0.115
EDGE_FADE_OF_MARGIN = 0.6


def bbox(mask):
    ys, xs = np.nonzero(mask)
    return xs.min(), ys.min(), xs.max() + 1, ys.max() + 1


def crop(name, out_name):
    im = Image.open(f"{SRC}\\Emblem_{name}.png").convert("RGBA")
    alpha = np.asarray(im)[:, :, 3] / 255.0
    bx0, by0, bx1, by1 = bbox(alpha >= BODY_ALPHA)
    # The soft key-light shadow fades out far away; keep its dense part and fade the rest out at the canvas edge.
    margin = round((by1 - by0) * MARGIN_OF_BODY_HEIGHT)
    box = (bx0 - margin, by0 - margin, bx1 + margin, by1 + margin)
    canvas = im.crop(box)
    pixels = np.asarray(canvas).astype(np.float32)
    h, w = pixels.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    edge = np.minimum(np.minimum(xx, w - 1 - xx), np.minimum(yy, h - 1 - yy)) / (margin * EDGE_FADE_OF_MARGIN)
    fade = np.clip(edge, 0.0, 1.0)
    fade = fade * fade * (3.0 - 2.0 * fade)
    pixels[:, :, 3] *= fade
    canvas = Image.fromarray(pixels.round().astype(np.uint8), "RGBA")
    scale = OUT_HEIGHT / canvas.height
    out = canvas.resize((round(canvas.width * scale), OUT_HEIGHT), Image.LANCZOS)
    out.save(f"{DST}\\{out_name}.png")
    body_w, body_h = bx1 - bx0, by1 - by0
    print(f"{out_name}: {out.width}x{out.height} body {body_w}x{body_h} margin {margin} "
          f"-> canvas/body height {canvas.height / body_h:.4f}, canvas aspect {canvas.width / canvas.height:.4f}, "
          f"body aspect {body_w / body_h:.4f}")


if __name__ == "__main__":
    import os
    os.makedirs(DST, exist_ok=True)
    crop("MajorA", "T_ObjectiveEmblem_Major")
    crop("BonusB", "T_ObjectiveEmblem_Bonus")
