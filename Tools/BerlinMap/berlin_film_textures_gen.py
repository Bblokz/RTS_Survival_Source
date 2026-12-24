"""Bakes the three tiling textures of the Berlin "Film mix" ground (Docs/Landscape/LandscapeBerlin.md, "Film mix").

    python berlin_film_textures_gen.py [out_dir]        (numpy + pillow, about 30 s; default Saved/Berlin/textures)

T_Berlin_FilmMask_M    72 m tile, linear: R soot field, G brick field, B large light/dark field, A puddle field
T_Berlin_FilmRelief_M  26.4 m tile, linear: RG slope (0.5 = flat, relief + stones), B relief height, A stone shadow
T_Berlin_FilmDebris_D  26.4 m tile, sRGB: loose stones and brick bits, A = coverage
Everything wraps: the noise lattices are periodic and the stones are drawn across the tile edge.
"""
import os
import sys

import numpy as np
from PIL import Image

OUT = sys.argv[1] if len(sys.argv) > 1 else "D:/UE5Projects/RTS_Survival/Saved/Berlin/textures"
SIZE = 2048
MASK_TILE_M, DETAIL_TILE_M = 72.0, 26.4


def value_noise(u, v, cells, seed):
    """Periodic value noise; u, v in 0..1 over the tile."""
    grid = np.random.default_rng(seed).random((cells, cells), dtype=np.float32)
    x, y = u * cells, v * cells
    ix, iy = np.floor(x).astype(np.int32), np.floor(y).astype(np.int32)
    fx, fy = x - ix, y - iy
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    a, b = grid[iy % cells, ix % cells], grid[iy % cells, (ix + 1) % cells]
    c, d = grid[(iy + 1) % cells, ix % cells], grid[(iy + 1) % cells, (ix + 1) % cells]
    return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy


def fbm(u, v, cells, seed, octaves=5, gain=0.5):
    total, amplitude, norm = 0.0, 1.0, 0.0
    for k in range(octaves):
        total = total + amplitude * value_noise(u, v, cells * 2 ** k, seed + 101 * k)
        norm += amplitude
        amplitude *= gain
    return total / norm


def warped(u, v, cells, seed):
    """fbm bent by a second fbm, so the patches get ragged tongues instead of round blobs."""
    du = fbm(u, v, max(cells * 2 // 3, 2), seed + 7) - 0.5
    dv = fbm(u, v, max(cells * 2 // 3, 2), seed + 13) - 0.5
    return fbm(u + du * 1.6 / cells, v + dv * 1.6 / cells, cells, seed)


def spread(field):
    """Mean 0.5 and deviation 0.11 (what the shader's cover thresholds expect), stored as 0.5 + (x - 0.5) * 1.25."""
    field = 0.5 + (field - field.mean()) / field.std() * 0.11
    return np.clip(0.5 + (field - 0.5) * 1.25, 0, 1)


def to8(a):
    return (np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)


def srgb(a):
    a = np.clip(a, 0, 1)
    return np.where(a <= 0.0031308, a * 12.92, 1.055 * np.power(np.maximum(a, 1e-6), 1 / 2.4) - 0.055)


def stones(size, seed):
    """Angular loose stones: height, slope, albedo, shadow, coverage. Small bits first, big pieces on top."""
    rng = np.random.default_rng(seed)
    px = size / DETAIL_TILE_M
    height = np.zeros((size, size), np.float32)
    slope = np.zeros((size, size, 2), np.float32)
    albedo = np.full((size, size, 3), 0.09, np.float32)
    shadow = np.zeros((size, size), np.float32)
    for cell, density, scale in ((0.406, 0.42, 0.9), (1.1, 0.42, 1.2)):
        n = int(round(DETAIL_TILE_M / cell))
        cy, cx = np.nonzero(rng.random((n, n)) < density)
        for gx, gy in zip(cx, cy):
            x, y = (np.array([gx, gy]) + rng.random(2) * 0.7 + 0.15) * cell * px
            radius = (0.10 + 0.30 * rng.random() ** 2.2) * cell * px
            reach = int(radius * 2.4) + 3
            xs, ys = np.arange(int(x) - reach, int(x) + reach + 1), np.arange(int(y) - reach, int(y) + reach + 1)
            dx, dy = np.meshgrid(xs - x, ys - y)
            turn, stretch = rng.random() * 6.283, 1.0 + 0.8 * rng.random()
            rx, ry = dx * np.cos(turn) + dy * np.sin(turn), (-dx * np.sin(turn) + dy * np.cos(turn)) * stretch
            sides = rng.integers(5, 8)
            angles = (np.arange(sides) + rng.random(sides) * 0.6) / sides * 6.283
            faces = np.stack([(rx * np.cos(a) + ry * np.sin(a)) / (0.78 + 0.3 * rng.random()) for a in angles])
            face = faces.argmax(0)
            top = np.clip((radius - faces.max(0)) / (radius * 0.42), 0, 1)
            inside = np.clip(radius - faces.max(0) + 0.5, 0, 1)
            wrap = np.ix_(ys % size, xs % size)
            sx, sy = dx + radius * 0.24, dy + radius * 0.42
            shadow[wrap] = np.maximum(shadow[wrap], np.clip(1.25 - np.hypot(sx, sy) / (radius * 1.15), 0, 1))
            shade = rng.random() ** 2
            colour = np.array([0.047, 0.045, 0.043]) * (1 - shade) + np.array([0.165, 0.155, 0.145]) * shade
            if rng.random() < 0.14:
                colour = np.array([0.105, 0.050, 0.036]) * (0.7 + 0.6 * rng.random())
            tone = (0.86 + 0.28 * np.random.default_rng(int(x * 31 + y)).random(sides))[face]
            side_angle = angles[face]
            out_x = np.cos(side_angle) * np.cos(turn) - np.sin(side_angle) * np.sin(turn)
            out_y = np.cos(side_angle) * np.sin(turn) + np.sin(side_angle) * np.cos(turn)
            rim = ((top < 0.98) * (1 - top * 0.6))[..., None]
            k = inside[..., None]
            slope[wrap] = slope[wrap] * (1 - k) + np.stack([out_x, out_y], -1) * rim * k * 0.75
            albedo[wrap] = albedo[wrap] * (1 - k) + (colour * scale / 1.05)[None, None] * (tone * (0.72 + 0.28 * top))[..., None] * k
            height[wrap] = np.maximum(height[wrap], inside)
    return height, slope, albedo, shadow * (1 - height)


def half(a):
    return (a[0::2, 0::2] + a[1::2, 0::2] + a[0::2, 1::2] + a[1::2, 1::2]) / 4


def main():
    os.makedirs(OUT, exist_ok=True)
    axis = (np.arange(SIZE, dtype=np.float32) + 0.5) / SIZE
    u, v = np.meshgrid(axis, axis)
    fields = [warped(u, v, cells, seed) for cells, seed in ((7, 11), (9, 23), (3, 37), (18, 53))]
    mask = np.stack([to8(spread(f)) for f in fields], -1)
    Image.fromarray(mask, "RGBA").save(OUT + "/T_Berlin_FilmMask_M.png")

    relief = spread(fbm(u, v, 10, 71, octaves=4, gain=0.45))
    raw = (relief - 0.5) / 1.25
    step = int(round(0.22 / DETAIL_TILE_M * SIZE))
    gx, gy = np.roll(raw, -step, 1) - raw, np.roll(raw, -step, 0) - raw
    height, slope, albedo, shadow = stones(SIZE * 2, 5)
    height, slope, albedo, shadow = half(height), half(slope), half(albedo), half(shadow)
    keep = (1 - height)[..., None]
    ground_slope = -np.stack([gx, gy], -1) * 2.04          # relief 1.2 x 1.7 in the picked sketch
    total = ground_slope * keep + slope
    packed = np.dstack([0.5 + total * 0.5, relief, shadow])
    Image.fromarray(to8(packed), "RGBA").save(OUT + "/T_Berlin_FilmRelief_M.png")
    Image.fromarray(np.dstack([to8(srgb(albedo)), to8(height)]), "RGBA").save(OUT + "/T_Berlin_FilmDebris_D.png")
    print("coverage %.3f, slope max %.2f" % (height.mean(), np.abs(total).max()),
          "mask mean/std", [(round(float(mask[..., i].mean() / 255), 3), round(float(mask[..., i].std() / 255), 3)) for i in range(4)])


if __name__ == "__main__":
    main()
