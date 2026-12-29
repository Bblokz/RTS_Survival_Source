"""Heath plants, step 2 (system python): 16 cells -> tex/T_VEL_Heath_Plants_{BC,N,ORM}.png (BC with alpha, N DirectX) and plant_cells.json. After compose_veg_atlas.py of the Kursk set."""
import json

import numpy as np
from PIL import Image
from scipy import ndimage

OUT = 'V:/RR_Velbert/heath/'
C, S, EDGE = 512, 2048, 5
bc, nm, om = np.zeros((S, S, 4), np.float32), np.zeros((S, S, 3), np.float32), np.zeros((S, S, 3), np.float32)
# colour corrections seen in the previews: (value, saturation)
TONE = {'Fringe': (0.80, 0.9), 'Bracken': (0.86, 0.60), 'BrackenDead': (0.90, 0.64), 'Tussock': (0.86, 0.95), 'TussockTop': (0.70, 0.95, (1.04, 0.99, 0.92)), 'Moss': (0.95, 0.8), 'Heather': (0.95, 0.85), 'HeatherTop': (0.95, 0.85),
        # 29 December, seen in Unreal: broom stood out apple green under the moon. Late autumn on sour ground: dark, greyed olive. Third entry: tint
        'Broom': (0.70, 0.50, (1.00, 0.985, 0.94)), 'Moss': (1.42, 0.60, (1.02, 1.0, 0.94)), 'Bilberry': (0.86, 0.66, (1.0, 0.99, 0.95)), 'BilberryTop': (0.86, 0.70, (0.98, 1.0, 0.95))}
info = []
for c in json.load(open(OUT + 'cells.json')):
    i = c['index']
    rd = lambda s, m: np.asarray(Image.open(OUT + 'cells/cell_%02d_%s.png' % (i, s)).convert(m), np.float32) / 255      # noqa: E731
    d, n, o = rd('D', 'RGBA'), rd('N', 'RGB'), rd('O', 'RGB')
    val, sat, tint = (TONE.get(c['name'], (1.0, 1.0)) + ((1.0, 1.0, 1.0),))[:3]
    lum = d[..., :3].mean(-1, keepdims=True)
    d = np.concatenate([np.clip((lum + (d[..., :3] - lum) * sat) * val * np.float32(tint), 0, 1), d[..., 3:]], -1)
    if c['name'] == 'Moss':                                         # dark round discs read as holes: paler, and torn into cushions with gaps
        g = np.random.default_rng(77)
        q = ndimage.gaussian_filter(g.standard_normal((C, C)), 13)
        w = ndimage.gaussian_filter(g.standard_normal((C, C)), 5)
        d[..., 3] *= (q / q.std() + 0.35 * w / w.std()) > -0.45
        d[..., :3] = np.clip(d[..., :3] * np.exp(0.16 * q / q.std() + 0.10 * w / w.std())[..., None], 0, 1)
    if c['name'] in ('Bracken', 'BrackenDead', 'Broom'):            # one brown in Unreal: old growth is grey, tips are straw, some fronds nearly black
        g, k = np.random.default_rng(i + 5), 0.5 if c['name'] == 'Broom' else 1.0
        big, small = [ndimage.gaussian_filter(g.standard_normal((C, C)), q) for q in (26, 7)]
        big, small = big / big.std(), small / small.std()
        d[..., :3] = np.clip(d[..., :3] * np.exp(k * (0.13 * big + 0.10 * small) - 0.05)[..., None] * (1 + 0.05 * k * np.clip(small - 0.3 * big, -1.5, 1.5)[..., None] * np.float32([1.0, 0.45, -1.1])), 0, 1)
    a = d[..., 3].copy()
    a[:, :EDGE] = a[:, -EDGE:] = 0
    a[:EDGE] = 0
    if c['view'] == 'top':
        a[-EDGE:] = 0
    solid = a > 0.6
    idx = tuple(ndimage.distance_transform_edt(~solid, return_distances=False, return_indices=True))
    rgb = d[..., :3][idx]
    rgb = np.where(solid[..., None], d[..., :3], 0.5 * rgb + 0.5 * ndimage.gaussian_filter(rgb, (6, 6, 0)))
    y, x = (i // 4) * C, (i % 4) * C
    n = np.where(solid[..., None], n, n[idx])
    n[..., 1] = 1 - n[..., 1]                                       # to DirectX
    bc[y:y + C, x:x + C, :3], bc[y:y + C, x:x + C, 3], nm[y:y + C, x:x + C], om[y:y + C, x:x + C] = rgb, a, n, np.where(solid[..., None], o, o[idx])
    ys, xs = np.nonzero(a > 0.3)
    b = [int(xs.min()) - 2, int(ys.min()) - 2, int(xs.max()) + 3, C if c['view'] == 'side' else int(ys.max()) + 3]
    info.append(dict(c, uv=[(x + b[0]) / S, (y + b[1]) / S, (x + b[2]) / S, (y + b[3]) / S], w=(b[2] - b[0]) / C * c['size'], h=(b[3] - b[1]) / C * c['size'], coverage=float(solid.mean())))
    print('%2d %-13s %.2f x %.2f m  coverage %.2f  mean %s' % (i, c['name'], info[-1]['w'], info[-1]['h'], info[-1]['coverage'], (d[..., :3][solid].mean(0) * 255).round()))
for s, a, m in (('BC', bc, 'RGBA'), ('N', nm, 'RGB'), ('ORM', om, 'RGB')):
    Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8), m).save(OUT + 'tex/T_VEL_Heath_Plants_%s.png' % s)
json.dump(dict(size=S, cell=C, cells=info), open(OUT + 'plant_cells.json', 'w'), indent=1)
g = np.array([88, 78, 54], np.float32) / 255
Image.fromarray(((bc[..., :3] * bc[..., 3:] + g * (1 - bc[..., 3:])) * 255).astype(np.uint8)).resize((1280, 1280)).save(OUT + 'pics/plants_atlas.jpg', quality=90)
