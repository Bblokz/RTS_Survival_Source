"""Compares two exports in a folder: python emptypaint_check.py <folder> <tag before> <tag after> [first last]
Heights must be identical; every changed cell must lie in the planned masks plus 2 cells of brush falloff."""
import json
import os
import sys

import numpy as np

import emptypaint_gen as g

folder, a, b = sys.argv[1].rstrip('/') + '/', sys.argv[2], sys.argv[3]
part = slice(int(sys.argv[4]), int(sys.argv[5])) if len(sys.argv) > 5 else slice(None)
shape = (g.SY, g.SX)
za, zb = (np.fromfile(folder + t + '_height.r16', '<u2') for t in (a, b))
print('height cells changed:', int((za != zb).sum()))
planned = np.zeros(shape, bool)
for _, y, x0, x1 in json.load(open(folder + 'strokes.json'))['strokes'][part]:
    r = int(round((y - g.OY) / 100)) - g.J0
    planned[r, int(round((x0 + 40 - g.OX) / 100)) - g.I0:int(round((x1 - 40 - g.OX) / 100)) - g.I0 + 1] = True
changed = np.zeros(shape, bool)
total = np.zeros(shape, int)
for n in g.LAYERS + ['CinderAsh']:
    # An export from before a layer existed has no file for it: weight 0.
    wa, wb = (np.fromfile(f, np.uint8).reshape(shape).astype(int) if os.path.exists(f) else np.zeros(shape, int)
              for f in (folder + '%s_%s.r8' % (t, n) for t in (a, b)))
    if n == 'CinderAsh':
        print('ash cells before %d, after %d' % ((wa > 100).sum(), (wb > 100).sum()))
    changed |= abs(wa - wb) > 3
    total += wb
    if n == 'Sand':
        sand = wb
ground = total > 100
print('changed', int(changed.sum()), 'planned', int(planned.sum()),
      'outside plan+2:', int((changed & ~g.dilate(planned, 2)).sum()),
      'planned but still sand:', int((planned & (sand > 128)).sum()))
print('weight sum on ground %d..%d' % (total[ground].min(), total[ground].max()))
inner = g.erode(ground, g.RIM)
print('windows under 20%% non-sand: %d of %d' % g.windows_below(sand < 128, inner, 0.20))
