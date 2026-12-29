"""The bed table of the Rottberg rock: Ruhr sandstone, shale, siltstone, coal. Shared by the texture sheets (gen_sheets.py) and the wall geometry
(gen_walls.py), so that a joint in the picture is a joint in the mesh. Metres; a sheet is 10 x 10 m, wraps in u, z 0 = foot, 10 = turf."""
import numpy as np

TILE = 10.0
# bottom, top, kind, stand (how far the bed stands out, m)
A = [(0.00, 0.55, 'H', -0.05), (0.55, 1.75, 'S', 0.42), (1.75, 2.25, 'I', 0.12), (2.25, 2.95, 'S', 0.34), (2.95, 3.35, 'H', -0.12), (3.35, 5.05, 'S', 0.46), (5.05, 5.35, 'H', -0.05),
     (5.35, 5.62, 'C', -0.22), (5.62, 6.35, 'H', -0.16), (6.35, 7.05, 'S', 0.32), (7.05, 7.40, 'I', 0.05), (7.40, 8.55, 'S', 0.40), (8.55, 9.30, 'W', 0.18), (9.30, 10.0, 'E', 0.0)]
B = [(0.00, 0.55, 'H', -0.05), (0.55, 1.75, 'I', 0.18), (1.75, 2.25, 'H', -0.08), (2.25, 2.95, 'S', 0.40), (2.95, 3.35, 'H', -0.12), (3.35, 3.95, 'I', 0.10), (3.95, 5.05, 'H', -0.02), (5.05, 5.35, 'C', -0.20),
     (5.35, 5.62, 'I', 0.06), (5.62, 6.35, 'H', -0.16), (6.35, 7.05, 'S', 0.38), (7.05, 7.40, 'H', -0.10), (7.40, 8.55, 'I', 0.16), (8.55, 9.30, 'W', 0.20), (9.30, 10.0, 'E', 0.0)]
SHEETS = {'A': A, 'B': B}
SEED = {'A': 11, 'B': 29}


def edge(sheet, k, u):
    """Height of the lower edge of bed k at u (m): the table value with a slow wave that is zero at the tile's border."""
    z = SHEETS[sheet][k][0]
    if k == 0:
        return np.zeros_like(u)
    r = np.random.default_rng(SEED[sheet] * 100 + k)
    w, x = np.zeros_like(u), 2 * np.pi * u / TILE
    for n in (1, 2, 3):
        a, b = r.normal(0, 1, 2)
        w = w + (a * (np.cos(n * x) - 1) * 0.5 + b * np.sin(n * x)) / n
    thick = min(SHEETS[sheet][k][1] - SHEETS[sheet][k][0], SHEETS[sheet][k - 1][1] - SHEETS[sheet][k - 1][0])
    return z + np.clip(w * 0.10, -0.32 * thick, 0.32 * thick)


def joints(sheet, k):
    """u of the vertical joints of bed k, sorted, inside one tile (0 is always one: pieces may end there)."""
    kind = SHEETS[sheet][k][2]
    lo, hi = {'S': (0.7, 4.4), 'I': (0.5, 3.0), 'W': (0.3, 1.7), 'H': (0.8, 2.6), 'C': (1.0, 2.6), 'E': (1.5, 3.0)}[kind]
    r = np.random.default_rng(SEED[sheet] * 1000 + k)
    out, u = [0.0], 0.0
    while True:
        u += lo + (hi - lo) * r.random() ** 1.7
        if u > TILE - lo * 0.75:
            return np.array(out)
        out.append(u)


def blocks(sheet, k):
    """Per joint block: push (m), tilt in u and z (slope), tone (-1..1), warmth (-1..1)."""
    n = len(joints(sheet, k))
    kind = SHEETS[sheet][k][2]
    amp = {'S': 0.20, 'I': 0.10, 'W': 0.20, 'H': 0.05, 'C': 0.03, 'E': 0.05}[kind]
    r = np.random.default_rng(SEED[sheet] * 7000 + k)
    return np.stack([r.uniform(-1, 1, n) * amp, r.normal(0, 0.07, n), r.normal(0, 0.08, n), r.uniform(-1, 1, n), r.uniform(-1, 1, n)], 1)
