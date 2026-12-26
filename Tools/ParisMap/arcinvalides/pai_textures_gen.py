"""Tileable limestone textures for the Paris landmark ruins (Arc de Triomphe, Les Invalides).

    python pai_textures_gen.py        -> Saved/Paris/arcinvalides/textures/*.png  (2048 px, 1 tile = 8 m)

Same packing as the Berlin ruin kit (BerlinRuinKitMaterial.md), so the M_BerlinRuin graph can be used unchanged:
  T_ParisStone_Face_D    RGB weathered Lutetian limestone ashlar (50 cm courses), A = chip height, uniform 0..1:
                         stone is lost where A < vertex G; whole blocks and block edges go first
  T_ParisStone_Core_D    RGB the rough masonry behind the facing (fresh, paler and warmer), A = cavity
  T_ParisStone_Rubble_D  RGB limestone rubble with slate and charred timber, A = height
Reuses the noise toolkit of BerlinMap/ruinkit/ruin_textures_gen.py (read only).
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / 'BerlinMap' / 'ruinkit'))
import ruin_textures_gen as T  # noqa: E402

N, F32 = T.N, np.float32
OUT = HERE.parents[3] / 'Saved' / 'Paris' / 'arcinvalides' / 'textures'
X, Y = T._XX, T._YY
ss, fn = T.smoothstep, T.fnoise


def ashlar(rng, courses=16, per=8, joint=1.6):
    """Running-bond blocks: id per pixel, distance to the joint in px (jittered block lengths)."""
    ch = N / courses
    row = np.floor(Y / ch).astype(np.int32) % courses
    vy = Y - np.floor(Y / ch) * ch
    bid = np.zeros((N, N), np.int32)
    ex = np.zeros((N, N), F32)
    for r in range(courses):
        cuts = np.sort((np.arange(per) + rng.uniform(-0.22, 0.22, per) + (0.5 if r % 2 else 0.0)) * N / per) % N
        cuts = np.sort(cuts)
        m = row == r
        x = X[m]
        k = np.searchsorted(cuts, x, side='right') - 1
        a = cuts[k]                                        # k = -1 wraps to the last cut
        b = cuts[(k + 1) % per]
        da = (x - a) % N
        db = (b - x) % N
        ex[m] = np.minimum(da, db)
        bid[m] = r * per + (k % per)
    e = np.minimum(ex, np.minimum(vy, ch - vy)) - joint
    return bid, e, vy / ch


def make_face(seed=1836):
    rng = np.random.default_rng(seed)
    bid, e, v = ashlar(rng)
    nb = 16 * 8
    wob = 1.6 * fn(rng, 40, 300, 0.5)
    joint = 1 - ss(0.0, 2.6, e + wob)
    tone = rng.normal(0, 1, nb).astype(F32)[bid]
    warm = rng.normal(0, 1, nb).astype(F32)[bid]
    base = T.srgb((0.655, 0.615, 0.535))
    lum = 1 + 0.045 * tone + 0.05 * fn(rng, 1, 6) + 0.05 * fn(rng, 8, 60) + 0.035 * fn(rng, 120, 700, 0.3)
    streak = fn(rng, 2, 22, 0.8, aniso=4.0, angle=np.pi / 2)
    lum *= 1 - 0.10 * np.clip(streak, 0, None)
    pits = ss(1.5, 2.6, fn(rng, 60, 380, 0.4))             # shell pits of the limestone
    lum *= 1 - 0.22 * pits
    lum *= 1 - 0.42 * joint
    crust = ss(0.7, 2.0, fn(rng, 2, 26, 1.0)) * 0.30       # grey crust patches
    A = base * lum[..., None] * np.stack([1 + 0.012 * warm, 1 + 0 * warm, 1 - 0.022 * warm], -1)
    grey = T.srgb((0.40, 0.385, 0.36))
    A = A * (1 - crust[..., None]) + grey * crust[..., None]
    chip = (0.75 * fn(rng, 1, 6, 1.0) + 0.45 * fn(rng, 6, 40, 0.9) + 0.18 * fn(rng, 40, 400, 0.6) +
            0.65 * rng.normal(0, 1, nb).astype(F32)[bid] - 0.9 * np.exp(-np.clip(e, 0, None) / 16.0))
    return np.clip(A, 0, 1), T.equalize(chip)


def make_core(seed=1840):
    rng = np.random.default_rng(seed)
    wx, wy = 5 * fn(rng, 10, 60), 5 * fn(rng, 10, 60)
    F1, F2, cid, ox, oy = T.worley(rng, 46, 0.9, X + wx, Y + wy)
    e = (F2 - F1) * 0.5 - 1.0
    face = ss(-2, 7, e)
    k = 46 * 46
    tone = rng.normal(0, 1, k).astype(F32)[cid]
    warm = rng.normal(0, 1, k).astype(F32)[cid]
    tilt = (rng.uniform(-1, 1, (2, k))).astype(F32)
    lit = 1 + 0.16 * (tilt[0][cid] * ox + tilt[1][cid] * oy) / (N / 46 * 0.5)
    stone = T.srgb((0.665, 0.605, 0.495)) * ((1 + 0.055 * tone + 0.05 * fn(rng, 60, 500, 0.4)) * lit)[..., None]
    stone = stone * np.stack([1 + 0.02 * warm, 1 + 0 * warm, 1 - 0.035 * warm], -1)
    mortar = T.srgb((0.57, 0.525, 0.44)) * (1 + 0.08 * fn(rng, 40, 400, 0.4))[..., None]
    deep = ss(0.2, 1.5, fn(rng, 4, 40))
    A = mortar * (1 - 0.22 * deep)[..., None] * (1 - face[..., None]) + stone * face[..., None]
    A = A * (1 + 0.09 * fn(rng, 1, 14, 0.8))[..., None]
    return np.clip(A, 0, 1), np.clip(0.3 + 0.7 * face, 0, 1)


def make_rubble():
    T.RUBBLE_TYPES = [
        ('limestone', (0.600, 0.560, 0.480), 0.44), ('limestone_dark', (0.450, 0.425, 0.375), 0.22),
        ('mortar', (0.520, 0.490, 0.430), 0.18), ('char', (0.095, 0.085, 0.078), 0.06),
        ('slate', (0.270, 0.285, 0.310), 0.05), ('fresh', (0.690, 0.640, 0.530), 0.05)]
    T.RUBBLE_DUST = (0.500, 0.470, 0.410)
    return T.make_rubble(seed=1812)


def save(name, rgb, a):
    Image.fromarray(np.dstack([T.to_u8(rgb), T.to_u8(a)]), 'RGBA').save(OUT / (name + '.png'))
    print(name, 'mean', rgb.mean((0, 1)).round(3))


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    maps = {'T_ParisStone_Face_D': make_face(), 'T_ParisStone_Core_D': make_core(), 'T_ParisStone_Rubble_D': make_rubble()}
    tiles = []
    for name, (rgb, a) in maps.items():
        save(name, rgb, a)
        tiles.append(np.dstack([T.to_u8(rgb)])[::3, ::3])
        tiles.append(np.repeat(T.to_u8(a)[::3, ::3, None], 3, 2))
    top = np.concatenate(tiles[0::2], 1)
    low = np.concatenate(tiles[1::2], 1)
    Image.fromarray(np.concatenate([top, low], 0)).save(OUT / 'sheet.png')
