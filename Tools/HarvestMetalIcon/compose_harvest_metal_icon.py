"""Composes T_AB_HarvestMetal.png (180x180, like the other T_AB_ icons): the cursor icon shown when a harvester hovers
a metal resource. It is T_AB_Harvest with the radixite cluster swapped for the metal rails resource:
  - plate: the blank green plate built by ResourceConversionIcons/compose_conversion_icons.py (out/plate_green.png)
  - arrow: the red arrow of T_AB_Harvest, lifted in place (same size and position as in the radixite icon)
  - metal: SM_MetalResource_rails cut-out (render_metal_pile.py -> Saved/GlobalAbilityIcons/renders/HMI_<job>_*),
           relit from its normals as neutral steel, like the vehicle parts of the converter icon

Usage: python compose_harvest_metal_icon.py <refs_dir with T_AB_Harvest.png> <plate_green.png> <out_dir> [render job]
"""
import json
import os
import sys

import cv2
import numpy as np
from PIL import Image, ImageFilter

REFS, PLATE, OUT = sys.argv[1], sys.argv[2], sys.argv[3]
JOB = sys.argv[4] if len(sys.argv) > 4 else "HMI_Rails_Y20"
RENDERS = "D:/UE5Projects/RTS_Survival/Saved/GlobalAbilityIcons/renders/"
ICON_NAME = "T_AB_HarvestMetal"

harvest = np.asarray(Image.open(os.path.join(REFS, "T_AB_Harvest.png")).convert("RGBA")).astype(np.float32)
plate = np.asarray(Image.open(PLATE).convert("RGBA")).astype(np.float32)
ARROW_TIP_ROW = 88


def lift_arrow():
    """The plate has almost no red while the arrow is red with white edges, so alpha is keyed on the red channel and
    the colour is un-blended from the plate. The gold radixite is red-heavy too: it is cut off below the arrow tip and
    by keeping only the region connected to the shaft (a colour filter also took the arrow's warm highlights)."""
    alpha = np.clip((harvest[..., 0] - plate[..., 0] - 30.0) / 80.0, 0, 1)
    # Thin crystal edges touch the tip and would join it; the tip ends at y 88.
    alpha[ARROW_TIP_ROW + 1:] = 0
    _, labels = cv2.connectedComponents((alpha > 0.2).astype(np.uint8), connectivity=8)
    seed = (40, 90)  # (y, x): the arrow shaft
    keep = cv2.dilate((labels == labels[seed]).astype(np.uint8), np.ones((3, 3), np.uint8))
    alpha *= keep
    a = alpha[..., None]
    rgb = np.where(a > 0.02, (harvest[..., :3] - plate[..., :3] * (1 - a)) / np.maximum(a, 0.02), 0)
    return Image.fromarray(np.dstack([np.clip(rgb, 0, 255), alpha * 255]).astype(np.uint8), "RGBA")


def metal_cutout():
    color = np.asarray(Image.open(RENDERS + JOB + "_color.png").convert("RGB")).astype(np.float32) / 255
    # The mask is the HDR pass: its alpha is 1 - coverage (as compose_ability_icons.py reads it).
    alpha = 1 - np.asarray(Image.open(RENDERS + JOB + "_mask.png").convert("RGBA"))[..., 3].astype(np.float32) / 255
    points = json.load(open(RENDERS + JOB + "_points.json"))
    world = np.asarray(Image.open(RENDERS + JOB + "_normal.png").convert("RGB")).astype(np.float32) / 255 * 2 - 1
    right, up, forward = (np.array(points["camera"][k], np.float32) for k in ("right", "up", "forward"))
    normals = np.dstack([world @ right, world @ up, -(world @ forward)])
    normals /= np.linalg.norm(normals, axis=2, keepdims=True) + 1e-6
    # Card-icon light from the top left, a warm specular and a rim that keeps the beams readable on the green plate.
    key = np.array([-0.5, 0.6, 0.62], np.float32)
    key /= np.linalg.norm(key)
    diffuse = np.clip(normals @ key, 0, 1)[..., None]
    half = key + np.array([0, 0, 1], np.float32)
    spec = np.clip(normals @ (half / np.linalg.norm(half)), 0, 1)[..., None] ** 14
    rim = (1 - np.clip(normals[..., 2:3], 0, 1)) ** 2.5
    # Bright neutral steel like the HUD's metal icon: the render's rust cast is dropped (luminance only).
    luminance = (color @ np.array([0.3, 0.55, 0.15], np.float32))[..., None]
    albedo = np.clip(luminance * 2.3, 0, 1) ** 0.8 * np.array([0.9, 0.93, 0.97], np.float32)
    lit = albedo * (0.42 + 1.0 * diffuse) + spec * np.array([1.0, 0.92, 0.8]) * 0.7 \
        + rim * np.array([0.85, 0.9, 1.0]) * 0.25
    lit = lit / (1 + np.clip(lit - 0.85, 0, None))
    img = Image.fromarray(np.dstack([np.clip(lit, 0, 1) * 255, alpha * 255]).astype(np.uint8), "RGBA")
    return img.crop(img.getbbox())


def fit(img, longest):
    scale = longest / max(img.size)
    return img.resize((max(1, round(img.width * scale)), max(1, round(img.height * scale))), Image.LANCZOS)


def drop_shadow(img, offset=(2, 3), blur=2.5, strength=0.55):
    a = np.asarray(img)[..., 3].astype(np.float32) * strength
    shadow = Image.fromarray(np.dstack([np.zeros(a.shape + (3,)), a]).astype(np.uint8), "RGBA")
    pad = 8
    canvas = Image.new("RGBA", (img.width + 2 * pad, img.height + 2 * pad), (0, 0, 0, 0))
    canvas.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(blur)), (pad + offset[0], pad + offset[1]))
    canvas.alpha_composite(img, (pad, pad))
    return canvas, pad


# The radixite in T_AB_Harvest spans about x 35..145, y 88..160; the metal takes the same place under the arrow tip.
METAL_LONGEST = 112
METAL_CENTRE = (90, 126)

icon = Image.fromarray(plate.astype(np.uint8), "RGBA")
metal = fit(metal_cutout(), METAL_LONGEST)
shaded, pad = drop_shadow(metal)
icon.alpha_composite(shaded, (round(METAL_CENTRE[0] - metal.width / 2 - pad),
                              round(METAL_CENTRE[1] - metal.height / 2 - pad)))
icon.alpha_composite(lift_arrow())

arr = np.asarray(icon).astype(np.float32)
# Objects are opaque over the translucent plate fill (as in T_AB_Harvest); only what spills past the fill (shadow
# over the border glow and outside the hex) is cut back to the plate's alpha.
PLATE_FILL_ALPHA = 179.0
outside_fill = plate[..., 3] < PLATE_FILL_ALPHA - 1.0
arr[outside_fill, 3] = np.minimum(arr[outside_fill, 3], plate[outside_fill, 3])
icon = Image.fromarray(arr.astype(np.uint8), "RGBA")
os.makedirs(OUT, exist_ok=True)
icon.save(os.path.join(OUT, ICON_NAME + ".png"))
icon.resize((32, 32), Image.LANCZOS).save(os.path.join(OUT, ICON_NAME + "_32.png"))
print("WROTE", os.path.join(OUT, ICON_NAME + ".png"))
