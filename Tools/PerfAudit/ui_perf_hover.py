"""Compares the -UiPerfHoverSweep screenshots of run_ui_perf.sh: the same hovered button must look the same in every variant.
Usage: ui_perf_hover.py <run name> <reference variant>   (lists the buttons whose shots differ outside IGNORE)"""
import collections, glob, os, re, sys
import numpy as np
from PIL import Image

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/UiPerf/' + sys.argv[1] + '/hover'
REFERENCE = sys.argv[2]
THRESHOLD, CELL, MIN_PIXELS = 16, 40, 6
shots = collections.defaultdict(dict)
for path in glob.glob(ROOT + '/*.png'):
    match = re.match(r'(.+_\d+p)_(\d+)_(.+)\.png', os.path.basename(path))
    if match:
        shots[(match[1], match[2])][match[3]] = np.asarray(Image.open(path).convert('RGB')).astype(int)
totals = collections.Counter()
for (state, button), variants in sorted(shots.items()):
    for variant, image in variants.items():
        if variant == REFERENCE or REFERENCE not in variants:
            continue
        ys, xs = np.nonzero(np.abs(image - variants[REFERENCE]).max(axis=2) > THRESHOLD)
        cells = collections.Counter(zip((xs // CELL * CELL).tolist(), (ys // CELL * CELL).tolist()))
        cells = {c: n for c, n in cells.items() if n >= MIN_PIXELS}
        totals.update(cells.keys())
        print(f'{state} button {button} {variant}: {sum(cells.values())} px {sorted(cells.items(), key=lambda c: -c[1])[:6]}')
print('cells that differ most often:', totals.most_common(20))
