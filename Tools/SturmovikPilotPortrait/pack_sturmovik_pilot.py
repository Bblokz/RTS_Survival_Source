"""Packs the Il-2 Sturmovik pilot portrait layers for M_UI_SturmovikPilotPolet from the Blender passes
(CommanderPortraits/Tools/sturmovik_pilot_portrait.py -- --concept=B --passes):
  SturmovikPilot_FG.png       aircraft + pilot, sky see-through: premultiplied in linear light, sRGB-encoded RGBA
  SturmovikPilot_SunOff.png   the same without the sun (premultiplied with the FG alpha): FG - SunOff = sunlight
  SturmovikPilot_Sky.png      sky + city at twice the field of view (copied)
  SturmovikPilot_Mask.png     R = hold weight: 1 on the pilot (grown ~6 px, feathered) so the engine tremor never moves
                              him; G = pilot silhouette (for checks); B = 0
Writes into CommanderPortraits/Renders/Sturmovik/Passes. Any Python with Pillow + numpy."""
import json
import shutil

import numpy as np
from PIL import Image, ImageFilter

R = "D:/UE5Projects/RTS_Survival/CommanderPortraits/Renders/Sturmovik/Passes/"


def load(name, mode="RGBA"):
    return np.asarray(Image.open(R + name).convert(mode)).astype(np.float32) / 255.0


def lin(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def enc(c):
    c = np.maximum(c, 0.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)


def blur(a, px):
    im = Image.fromarray((a * 255.0).clip(0, 255).astype(np.uint8))
    return np.asarray(im.filter(ImageFilter.GaussianBlur(px))).astype(np.float32) / 255.0


def save(a, name, mode):
    Image.fromarray((np.clip(a, 0, 1) * 255.0 + 0.5).astype(np.uint8), mode).save(R + name)


fg = load("Sturmovik_FG.png")
off = load("Sturmovik_FG_SunOff.png")
a = fg[..., 3:4]
save(np.concatenate([enc(lin(fg[..., :3]) * a), a], -1), "SturmovikPilot_FG.png", "RGBA")
save(np.concatenate([enc(lin(off[..., :3]) * a), a], -1), "SturmovikPilot_SunOff.png", "RGBA")
shutil.copyfile(R + "Sturmovik_Sky.png", R + "SturmovikPilot_Sky.png")

pilot = load("Sturmovik_PilotMask.png", "RGB")[..., 0]
grown = np.asarray(Image.fromarray((pilot * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(13))) / 255.0
hold = np.maximum(np.minimum(pilot * 2.0, 1.0), blur(grown.astype(np.float32), 4.0) * 1.3).clip(0, 1)
mask = np.zeros(pilot.shape + (3,), np.float32)
mask[..., 0] = hold
mask[..., 1] = pilot
save(mask, "SturmovikPilot_Mask.png", "RGB")
an = json.load(open(R + "Sturmovik_anchors.json"))
print("PACKED", fg.shape, "alpha mean %.3f" % a.mean(), "pilot %.3f" % pilot.mean(), "hold %.3f" % hold.mean(),
      "min hold on pilot %.3f" % hold[pilot > 0.5].min(), an)
