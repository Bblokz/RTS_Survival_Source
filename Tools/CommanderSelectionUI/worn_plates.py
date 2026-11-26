"""Worn painted-steel plates for the commander select screen (owner pick A2, 2026-11-26).

Layers, bottom to top: base paint with large/medium mottling, vertical wipe streaks, grain, grime that gathers at the
edges and corners, rust/red smears and speckles near the edges, faint scratch clusters, small paint chips down to dark
bare metal. Plates are made at 1 texel per UI unit; make_commander_ui_art.py doubles them for the 2x textures.
"""
import math

import numpy as np
from PIL import Image, ImageDraw, ImageFilter


def _smooth(rng, w, h, scale):
    small = rng.random((max(h // scale, 1) + 2, max(w // scale, 1) + 2)).astype(np.float32)
    image = Image.fromarray((small * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)
    return np.asarray(image, dtype=np.float32) / 255.0


def _stretched(rng, w, h, cols, rows):
    small = rng.random((rows, cols)).astype(np.float32)
    image = Image.fromarray((small * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)
    return np.asarray(image, dtype=np.float32) / 255.0


def make_plate(w, h, seed, base=(40, 45, 49), wear=1.0, rust=1.0, scratches=1.0, chips=1.0, grime=1.0):
    rng = np.random.default_rng(seed)
    base = np.array(base, dtype=np.float32)
    # paint mottling (large, medium, small)
    mottle = 0.5 * _smooth(rng, w, h, 110) + 0.32 * _smooth(rng, w, h, 34) + 0.18 * _smooth(rng, w, h, 9)
    light = 1.0 + 0.62 * (mottle - 0.5)
    # vertical wipe streaks and a few horizontal brush drags
    light += 0.10 * (_stretched(rng, w, h, max(w // 5, 2), max(h // 90, 2)) - 0.5)
    light += 0.05 * (_stretched(rng, w, h, max(w // 120, 2), max(h // 4, 2)) - 0.5)
    light += rng.normal(0.0, 0.035, (h, w)).astype(np.float32)
    rgb = base[None, None, :] * light[:, :, None]
    # a faint cool/warm shift in the paint so it is not one flat grey
    tint = _smooth(rng, w, h, 70) - 0.5
    rgb[:, :, 2] += 7 * tint
    rgb[:, :, 0] -= 4 * tint

    ys, xs = np.mgrid[0:h, 0:w].astype(np.float32)
    edge_distance = np.minimum(np.minimum(xs, w - 1 - xs), np.minimum(ys, h - 1 - ys))
    reach = max(min(w, h) * 0.12, 10)
    edge = np.exp(-edge_distance / reach)
    corner = np.exp(-(np.minimum(xs, w - 1 - xs) + np.minimum(ys, h - 1 - ys)) / (reach * 2.2))
    # grime: soot and dirt collect at the rim and in the corners
    dirt = edge * (0.55 + 0.9 * _smooth(rng, w, h, 22)) * 0.42 + corner * 0.35
    dirt += np.clip(_smooth(rng, w, h, 60) - 0.62, 0, 1) * 0.9  # a few dark blotches inside
    rgb *= (1.0 - np.clip(dirt * grime, 0, 0.85))[:, :, None]

    # rust / dried red smears near the edges (the reference has red-brown staining along the frame)
    band = np.exp(-edge_distance / max(reach * 0.7, 8))
    smear = np.clip((_smooth(rng, w, h, 16) * 0.7 + _smooth(rng, w, h, 5) * 0.3 - 0.55) * 3.2, 0, 1) * band
    smear = np.clip(smear * rust, 0, 0.75)
    rust_colour = np.array((92, 30, 22), dtype=np.float32)
    rgb = rgb * (1 - smear[:, :, None]) + rust_colour[None, None, :] * smear[:, :, None]

    image = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')
    pyrng = np.random.default_rng(seed + 1000)
    layer = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)

    def near_edge_point(bias):
        """A random point, pulled towards the edges by `bias` (0 = uniform)."""
        while True:
            x, y = pyrng.uniform(0, w), pyrng.uniform(0, h)
            distance = min(x, w - x, y, h - y)
            if pyrng.random() < math.exp(-distance / max(reach * 1.5, 1)) * bias + (1 - bias):
                return x, y

    # rust speckles
    for _ in range(int(w * h / 2600 * rust)):
        x, y = near_edge_point(0.9)
        radius = pyrng.uniform(0.5, 1.5)
        draw.ellipse((x - radius, y - radius, x + radius, y + radius), fill=(105, 34, 24, int(pyrng.uniform(90, 190))))

    # scratch clusters: parallel light scratches with a dark lower lip
    for _ in range(int(w * h / 9000 * scratches) + 2):
        cx, cy = near_edge_point(0.35)
        angle = pyrng.normal(0, 0.5) + (0 if pyrng.random() < 0.6 else math.pi / 2.6)
        for _ in range(int(pyrng.integers(2, 9))):
            length = pyrng.uniform(4, min(40, w * 0.25))
            ox, oy = pyrng.normal(0, 7), pyrng.normal(0, 7)
            x0, y0 = cx + ox, cy + oy
            x1, y1 = x0 + math.cos(angle) * length, y0 + math.sin(angle) * length
            alpha = int(pyrng.uniform(14, 46))
            draw.line((x0, y0 + 1, x1, y1 + 1), fill=(0, 0, 0, alpha), width=1)
            draw.line((x0, y0, x1, y1), fill=(205, 210, 208, alpha), width=1)
    # single long hairlines
    for _ in range(int(w * h / 22000 * scratches) + 1):
        x0, y0 = pyrng.uniform(0, w), pyrng.uniform(0, h)
        angle = pyrng.uniform(0, math.pi)
        length = pyrng.uniform(w * 0.15, w * 0.6)
        draw.line((x0, y0, x0 + math.cos(angle) * length, y0 + math.sin(angle) * length), fill=(190, 196, 196, int(pyrng.uniform(5, 13))), width=1)

    # paint chips down to bare metal, mostly on the rim
    for _ in range(int(w * h / 7000 * chips * wear)):
        x, y = near_edge_point(0.92)
        size = pyrng.uniform(1.0, 4.2)
        points = []
        for step in range(7):
            theta = step / 7 * 2 * math.pi + pyrng.uniform(-0.3, 0.3)
            r = size * pyrng.uniform(0.45, 1.0)
            points.append((x + math.cos(theta) * r, y + math.sin(theta) * r * pyrng.uniform(0.5, 1.0)))
        draw.polygon([(px + 0.7, py + 0.7) for px, py in points], fill=(4, 4, 4, 130))
        metal = int(pyrng.uniform(66, 104))
        draw.polygon(points, fill=(metal, metal + 2, metal + 3, 200))
    layer = layer.filter(ImageFilter.GaussianBlur(0.35))
    image.alpha_composite(layer)
    return image.convert('RGB')


