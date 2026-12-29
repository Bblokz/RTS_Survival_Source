"""Mean brightness of the lit fronts, old against new: python lit_fronts.py <tag> [set=after]   Boxes are sunny walls picked by eye on the pictures."""
import os
import sys

import numpy as np
from PIL import Image

W = 'D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/look/pics/'
BOXES = {'a2_street_30m': [(150, 460, 330, 700), (30, 610, 380, 780), (330, 180, 560, 560)], 'a3_street_18m': [(60, 760, 560, 1060), (560, 420, 740, 900)],
         'c1_roofs_52m': [(860, 540, 1130, 610), (740, 330, 850, 470)], 'c2_yards_30m': [(850, 480, 1220, 560), (760, 600, 1080, 650), (690, 440, 760, 520)],
         'w1_widest': []}
# unchanged sunny ground in the same picture: dust and cloud shadows drift between two pictures, this takes them out
CALM = 'calm_' if os.path.exists(W + sys.argv[1] + '/after_calm_c2_yards_30m.png') and 'drift' not in sys.argv else ''
GROUND = {'a2_street_30m': (860, 600, 1020, 780), 'a3_street_18m': (1300, 640, 1440, 790), 'c1_roofs_52m': (1280, 480, 1420, 640), 'c2_yards_30m': (900, 740, 1100, 860)}
old, new = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else 'after'


def lin(path, box):
    a = np.asarray(Image.open(path).convert('RGB').crop(box), 'f') / 255
    return np.where(a <= .04045, a / 12.92, ((a + .055) / 1.055) ** 2.4) @ np.array([.2126, .7152, .0722])


all_ = []
for v, boxes in BOXES.items():
    for b in boxes:
        p = [W + '%s/%s_%s%s.png' % (old, s, CALM, v) for s in ('before', new)]
        if all(map(os.path.exists, p)):
            a, c = lin(p[0], b), lin(p[1], b)
            g = lin(p[1], GROUND[v]).mean() / lin(p[0], GROUND[v]).mean()
            all_.append((a.mean(), c.mean(), c.mean() / g))
            print('%-14s %-22s x%.2f  (ground x%.2f)   burnt out %4.1f %% -> %4.1f %%   contrast %.2f -> %.2f' % (v, b, c.mean() / a.mean(), g, 100 * (a > 0.85).mean(), 100 * (c > 0.85).mean(), a.std() / a.mean(), c.std() / c.mean()))
m = np.array(all_).mean(0)
print('mean over all lit fronts x%.2f, against the ground beside them x%.2f' % (m[1] / m[0], m[2] / m[0]))
