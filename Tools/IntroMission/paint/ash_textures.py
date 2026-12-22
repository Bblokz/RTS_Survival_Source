"""Cinder ash layer textures for Unreal, from sketch 02 (2026-12-22): python ash_textures.py
Transposed so the drift crests run along world X like the ripples of the Sand layer (UV = world XY / tiling), and the
normal is taken from the height map directly (U = +X, V = +Y), so no green-channel guesswork.
Out: Saved/IntroPaint/ash/T_CinderAsh_D.png, T_CinderAsh_N.png (2K, tile 12 x 12 m)."""
import os

import numpy as np
from PIL import Image

SRC = 'D:/UE5Projects/RTS_Survival/Saved/IntroPaint/layer_sketches_v01/source/tiles_2k/02_cinder_ashfall_'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/IntroPaint/ash/'


def slopes(h):
    return ((np.roll(h, -1, 1) - np.roll(h, 1, 1)) / 2, (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / 2)


os.makedirs(OUT, exist_ok=True)
color = np.asarray(Image.open(SRC + 'albedo.png').convert('RGB')).transpose(1, 0, 2)
height = np.asarray(Image.open(SRC + 'height.png')).astype(np.float32).T
old = np.asarray(Image.open(SRC + 'normal.png').convert('RGB')).astype(np.float32) / 127.5 - 1
old_slope = np.sqrt(((old[..., :2] / np.maximum(old[..., 2:], 0.1)) ** 2).sum(-1)).mean()
dx, dy = slopes(height)
k = old_slope / np.hypot(dx, dy).mean()                 # same relief as the sketch
n = np.stack([-dx * k, -dy * k, np.ones_like(dx)], -1)
n /= np.linalg.norm(n, axis=-1, keepdims=True)
Image.fromarray(np.ascontiguousarray(color)).save(OUT + 'T_CinderAsh_D.png')
Image.fromarray(np.clip((n * 0.5 + 0.5) * 255 + 0.5, 0, 255).astype(np.uint8)).save(OUT + 'T_CinderAsh_N.png')
print('mean slope', round(float(old_slope), 3), 'slope across X / across Y', round(float(abs(dx).mean() * k), 3), round(float(abs(dy).mean() * k), 3))
