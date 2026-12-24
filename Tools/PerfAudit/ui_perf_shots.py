"""Compares the -UiPerfShots screenshots: how much each variant differs from the first variant, next to how much the
first variant differs from itself between shots (animations, minimap). A stale widget shows up as an extra region.
Usage: ui_perf_shots.py <run name> [reference variant]"""
import glob, os, re, sys
import numpy as np
from PIL import Image

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/UiPerf/' + sys.argv[1]
THRESHOLD = 12
CELL = 40


def load(path):
    return np.asarray(Image.open(path).convert('RGB')).astype(int)


def cells(mask):
    h, w = mask.shape
    found = {}
    for y, x in zip(*np.nonzero(mask)):
        found[(x // CELL * CELL, y // CELL * CELL)] = found.get((x // CELL * CELL, y // CELL * CELL), 0) + 1
    return found


shots = {}
for path in glob.glob(ROOT + '/*.png'):
    match = re.match(r'(.+_\d+p)_(.+)_(\d+)\.png', os.path.basename(path))
    if match:
        shots.setdefault(match[1], {}).setdefault(match[2], []).append((int(match[3]), path))
for state, variants in sorted(shots.items()):
    images = {v: [load(p) for _, p in sorted(s)] for v, s in variants.items()}
    reference = sys.argv[2] if len(sys.argv) > 2 else 'before'
    base = images[reference]
    low, high = np.minimum.reduce(base), np.maximum.reduce(base)
    animated = (high - low).max(axis=2) > THRESHOLD
    print(f'{state}: {reference} animates {animated.sum()} px in {len(cells(animated))} cells')
    for variant, group in images.items():
        if variant == reference:
            continue
        own_low, own_high = np.minimum.reduce(group), np.maximum.reduce(group)
        own = (own_high - own_low).max(axis=2) > THRESHOLD
        # Outside the range that the reference shots cover, in every shot of this variant.
        outside = np.logical_and.reduce([np.maximum(low - i, i - high).max(axis=2) > THRESHOLD for i in group])
        where = sorted(cells(outside).items(), key=lambda c: -c[1])[:8]
        frozen = np.logical_and(animated, ~own)
        print(f'  {variant:16} animates {own.sum():7} px, different in all shots {outside.sum():7} px {where}, '
              f'frozen cells {sorted(cells(frozen).items(), key=lambda c: -c[1])[:4]}')
