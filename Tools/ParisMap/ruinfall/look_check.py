"""look_check.py <film folder>: does the house turn grey between two pictures? (default material while the driver is not ready)
Measure: mean red minus blue in the middle of the picture. Known films: grey on or off jumps by 2.3 to 5.1, everything else
(falls, dust, shells) by 1.1 at most. Pictures f_#### follow each other; <cut>_look_#### start against <cut>_0before.
exit 1 = grey found, 2 = nothing to check."""
import glob
import os
import re
import sys

import numpy as np
from PIL import Image

JUMP, SHARE, GAP = 1.6, 0.3, 8      # warmth, part of the warmth before or after, frames between two pictures that may be compared


def warmth(path):
    a = np.asarray(Image.open(path).convert('RGB').resize((640, 360)), float)[40:320, 100:540]
    return float((a[..., 0] - a[..., 2]).mean())


def main():
    folder, groups, bad = sys.argv[1], {}, 0
    for path in sorted(glob.glob(os.path.join(folder, '*.png'))):
        m = re.match(r'(.*_look|f)_(\d+)\.png$', os.path.basename(path))
        if m:
            groups.setdefault(m.group(1), []).append((int(m.group(2)), path))
    for name, files in groups.items():
        before = os.path.join(folder, name[:-5] + '_0before.png')
        if name != 'f' and os.path.exists(before):
            files.insert(0, (files[0][0] - 1, before))
        elif name != 'f':
            print('%-30s has no picture from before' % name)
            bad += 1
        values = [(n, warmth(p)) for n, p in files]
        pairs = [(b[1] - a[1], b[0], max(abs(a[1]), abs(b[1]), 1e-6)) for a, b in zip(values, values[1:]) if name == 'f' or b[0] - a[0] <= GAP]
        jump, at, size = max(pairs, key=lambda x: abs(x[0]), default=(0., -1, 1.))
        grey = abs(jump) > JUMP and abs(jump) / size > SHARE
        bad += grey
        print('%-30s %3d pictures, largest jump %+.2f at %d %s' % (name, len(files), jump, at, 'GREY' if grey else 'ok'))
    print('LOOK CHECK %s: %d groups, %d bad' % ('NOTHING TO CHECK' if not groups else 'FAIL' if bad else 'PASS', len(groups), bad))
    sys.exit(2 if not groups else 1 if bad else 0)


main()
