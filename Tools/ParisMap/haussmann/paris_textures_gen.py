"""Paris ruin textures (2048, tile on both axes) for M_ParisRuin. Layout: paris_atlas.py.  python paris_textures_gen.py
Writes Saved/Paris/haussmann/textures/:
  T_ParisRuin_Face_D   RGB what a wall shows when whole (ashlar, papered rooms, zinc, painted wood, iron), A chip height
  T_ParisRuin_Core_D   RGB what shows where it is broken (rubble stone, brick, roof boards, bare wood, rust), A cavity
  T_ParisRuin_Rubble_D RGB limestone rubble with zinc and a little brick, A height (4 m UV tile x RuinRubbleTile)
The numpy toolkit is the Berlin kit's (ruin_textures_gen.py, imported, never changed).
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parents[1] / 'BerlinMap' / 'ruinkit'))
import paris_atlas as AT  # noqa: E402
import ruin_textures_gen as T  # noqa: E402

N, F32 = T.N, T.F32
PXM = AT.TILE / N                                    # metres per pixel (3.9 mm)
OUT = HERE.parents[3] / 'Saved' / 'Paris' / 'haussmann' / 'textures'
X = T._XX * PXM                                      # metres along U
V = (N - T._YY) * PXM                                # metres up from the bottom of the image
ss = T.smoothstep


def fn(rng, a, b, *k, **kw):
    return T.fnoise(rng, a, b, *k, **kw)


def col(c):
    return np.array(c, F32)


def mix(a, b, m):
    m = m[..., None]
    return a * (1 - m) + b * m


def band_mask(name):
    v0, v1 = AT.BANDS[name]
    return (V >= v0) & (V < v1)


def content(name):
    """Fraction up the band content, repeated into the padding (ashlar, zinc) or clamped (others)."""
    v0, v1 = AT.BANDS[name]
    pad = AT.ASHLAR_PAD if name == 'ashlar' else AT.PAD
    f = (V - v0 - pad) / (v1 - v0 - 2 * pad)
    return np.mod(f, 1.0) if name in ('ashlar', 'zinc') else np.clip(f, 0.0, 0.99999)


def rows(rng, count, lo, hi):
    """Random joints along the 8 m tile for `count` rows: (row, sample px) -> block id, distance to the nearest joint (m)."""
    ids, dist, n = np.zeros((count, N), np.int32), np.zeros((count, N), F32), 0
    xs = (np.arange(N) + 0.5) * PXM
    for r in range(count):
        while True:
            w = rng.uniform(lo, hi, int(AT.TILE / lo) + 2)
            k = int(np.argmin(np.abs(np.cumsum(w) - AT.TILE)))
            w = w[:k + 1] * AT.TILE / w[:k + 1].sum()
            if w.min() > lo * 0.8:
                break
        e = np.concatenate([[0.0], np.cumsum(w)]) + rng.uniform(0, 1.0)
        x = np.mod(xs - e[0], AT.TILE) + e[0]
        i = np.clip(np.searchsorted(e, x, side='right') - 1, 0, len(w) - 1)
        ids[r], dist[r] = n + i, np.minimum(x - e[i], e[i + 1] - x)
        n += len(w)
    return ids, dist, n


def ashlar(rng):
    f = content('ashlar') * AT.STOREY
    row = np.clip((f / AT.COURSE).astype(np.int32), 0, 7)
    vy = f - row * AT.COURSE
    ids, dist, n = rows(rng, 8, 0.62, 1.15)
    px = np.clip(T._XX.astype(np.int32), 0, N - 1)
    bid, dx = ids[row, px], dist[row, px]
    dj = np.minimum(dx, np.minimum(vy, AT.COURSE - vy)) + 0.0025 * fn(rng, 80, 400, 0.4)
    joint = 1 - ss(0.007, 0.017, dj)
    arris = 1 - ss(0.017, 0.05, dj)
    tone = rng.uniform(0.89, 1.07, n).astype(F32)[bid]
    warm = rng.uniform(-1, 1, n).astype(F32)[bid]
    stone = col((0.775, 0.705, 0.575))[None, None] * tone[..., None]
    stone = stone * np.stack([1 + 0.012 * warm, 1 + 0 * warm, 1 - 0.035 * warm], -1)
    lum = 1 + 0.045 * fn(rng, 3, 24) + 0.035 * fn(rng, 24, 140) + 0.02 * fn(rng, 200, 800, 0.2)
    streak = fn(rng, 4, 90, 0.8, aniso=7.0, angle=np.pi / 2)
    grime = np.clip(0.5 * streak + 0.4 * fn(rng, 2, 14), 0, 1.6)
    A = stone * lum[..., None]
    A = A * (1 - grime[..., None] * col((0.13, 0.13, 0.125)))
    A = A * (1 - 0.12 * arris[..., None])
    A = mix(A, col((0.43, 0.385, 0.31)), joint * 0.85)
    # loss runs from the joints inwards and takes whole corners of blocks
    H = 0.8 * fn(rng, 3, 16) + 0.45 * fn(rng, 16, 100, 0.8) + 0.16 * fn(rng, 100, 600, 0.5) - 0.7 * arris \
        + 0.9 * rng.uniform(-0.5, 0.5, n).astype(F32)[bid]
    return A, H


def rubble_stone(rng):
    """Moellon: irregular limestone lumps in lime mortar, the core of every Paris wall."""
    warp = (3.5 * fn(rng, 12, 60), 3.5 * fn(rng, 12, 60))
    F1, F2, cid, _, _ = T.worley(rng, 32, 0.75, T._XX + warp[0], T._YY + warp[1])
    k = 1024
    e = (F2 - F1) * 0.5 * PXM
    base = np.array([(0.60, 0.525, 0.41), (0.53, 0.46, 0.355), (0.65, 0.585, 0.475), (0.46, 0.405, 0.33)], F32)
    c = base[rng.choice(4, k, p=(.36, .28, .22, .14))] * rng.uniform(0.88, 1.08, (k, 1)).astype(F32)
    A = c[cid] * (1 + 0.06 * fn(rng, 40, 300, 0.5))[..., None]
    face = ss(0.004, 0.022, e)
    mortar = col((0.40, 0.355, 0.285)) * (1 + 0.08 * fn(rng, 30, 300, 0.5))[..., None]
    A = mix(mortar, A, face) * (1 + 0.07 * fn(rng, 2, 10))[..., None]
    return A, 0.35 + 0.6 * face


def zinc(rng):
    f = content('zinc')
    seam = np.abs(np.mod(X + 0.25, 0.5) - 0.25)      # standing seam every 0.5 m
    side = np.mod(X + 0.25, 0.5) - 0.25
    sid = (np.mod(X, AT.TILE) / 0.5).astype(np.int32) % 16
    tone = rng.uniform(0.86, 1.10, 16).astype(F32)[sid]
    A = col((0.405, 0.430, 0.455))[None, None] * tone[..., None]
    A = A * (1 + 0.06 * fn(rng, 3, 30) + 0.03 * fn(rng, 100, 600, 0.3))[..., None]
    oxide = ss(0.5, 1.7, fn(rng, 3, 40, 0.8, aniso=3.0, angle=np.pi / 2))
    A = mix(A, col((0.555, 0.570, 0.575)), 0.45 * oxide)
    rust = ss(1.1, 2.1, fn(rng, 3, 60, 0.8, aniso=6.0, angle=np.pi / 2))
    A = mix(A, col((0.36, 0.25, 0.18)), 0.55 * rust)
    A = mix(A, col((0.19, 0.205, 0.225)), 0.9 * (ss(0.012, 0.022, side) * (1 - ss(0.034, 0.055, side))))
    A = mix(A, col((0.60, 0.62, 0.64)), 0.7 * (1 - ss(0.010, 0.018, seam)))
    lap = np.minimum(f, 1 - f) * AT.ZINC_SHEET
    A = mix(A, col((0.20, 0.215, 0.235)), 0.8 * (1 - ss(0.012, 0.03, lap)))
    H = 1.1 * rng.uniform(-0.5, 0.5, 16).astype(F32)[sid] + 0.9 * fn(rng, 3, 18) + 0.3 * fn(rng, 20, 120)
    return A, H


def boards(rng):
    f = content('zinc') * AT.ZINC_SHEET
    r = (f / 0.14).astype(np.int32)
    vy = f - r * 0.14
    tone = rng.uniform(0.7, 1.2, 12).astype(F32)[np.clip(r, 0, 11)]
    grain = fn(rng, 10, 500, 0.6, aniso=9.0)
    A = col((0.265, 0.215, 0.17))[None, None] * (tone * (1 + 0.12 * grain))[..., None]
    gap = 1 - ss(0.008, 0.02, np.minimum(vy, 0.14 - vy))
    return mix(A, col((0.045, 0.04, 0.04)), gap), 0.8 - 0.7 * gap


def room(rng):
    f = content('room') * AT.STOREY                  # wall metres above the floor
    r = np.searchsorted(np.array(AT.ROOMS[1:], F32), np.mod(X, AT.TILE), side='right')
    r = np.clip(r, 0, 2)
    papers = np.array([(0.415, 0.505, 0.405), (0.600, 0.365, 0.315), (0.660, 0.560, 0.360)], F32)
    second = np.array([(0.505, 0.580, 0.470), (0.520, 0.290, 0.255), (0.580, 0.470, 0.300)], F32)
    A = papers[r]
    stripe = (np.mod(X, 0.30) < 0.15).astype(F32)
    dam = ss(0.2, 0.8, np.sin(X * 2 * np.pi / 0.25) * np.sin(f * 2 * np.pi / 0.4 + (np.floor(X / 0.25) % 2) * np.pi))
    patt = np.where(r == 0, stripe, np.where(r == 1, dam, np.maximum(1 - stripe, dam) * 0.8))
    A = mix(A, second[r], patt * 0.85)
    A = A * (1 + 0.06 * fn(rng, 3, 20) + 0.03 * fn(rng, 60, 400, 0.4))[..., None]
    pale = col((0.690, 0.665, 0.600))
    A = mix(A, pale * (1 + 0.04 * fn(rng, 10, 80))[..., None], (f > 2.62).astype(F32))     # frieze and plaster cornice
    A = mix(A, pale * 0.62, ((f > 2.60) & (f < 2.66)).astype(F32))
    A = mix(A, pale * 0.72, ((f > 2.90) & (f < 2.94)).astype(F32))
    dado = col((0.500, 0.450, 0.370)) * (1 + 0.05 * fn(rng, 10, 200))[..., None]
    A = mix(A, dado, (f < 0.90).astype(F32))
    A = mix(A, dado * 0.6, (((f > 0.86) & (f < 0.92)) | (np.abs(np.mod(X, 0.8) - 0.4) < 0.018) & (f < 0.86)).astype(F32))
    A = mix(A, col((0.235, 0.175, 0.13)), (f < 0.24).astype(F32))                         # skirting
    # torn paper shows the grey plaster behind it
    torn = ss(0.75, 1.0, fn(rng, 2, 40, 1.0, aniso=1.6, angle=np.pi / 2)) * (f > 0.9)
    A = mix(A, col((0.62, 0.59, 0.53)), torn * 0.9)
    damp = np.clip(fn(rng, 3, 40, 0.8, aniso=5.0, angle=np.pi / 2), 0, 1.6)
    A = A * (1 - 0.17 * damp)[..., None]
    # scars of the torn-out partitions and of the floor above
    d = np.minimum.reduce([np.abs(np.mod(X - b + 4, 8) - 4) for b in AT.ROOMS[:3]])
    scar = 1 - ss(0.09, 0.14, d + 0.03 * fn(rng, 20, 120))
    core = col((0.545, 0.485, 0.39)) * (1 + 0.14 * fn(rng, 30, 200, 0.6))[..., None]
    A = mix(A, core, scar)
    A = mix(A, col((0.16, 0.135, 0.115)), 1 - ss(0.05, 0.12, np.minimum(f, AT.STOREY - f) + 0.02 * fn(rng, 20, 120)))
    H = fn(rng, 2, 14) + 0.5 * fn(rng, 14, 90, 0.8) + 0.15 * fn(rng, 90, 500, 0.5)
    return faded(A) * soot_runs(rng, f), H


def faded(A, keep=0.62):
    """Rooms open to the weather for thirty years: papers and brick lose over a third of their colour and some light."""
    grey = (A @ col((0.30, 0.59, 0.11)))[..., None]
    return (grey + (A - grey) * keep) * 0.90


def soot_runs(rng, f):
    """Black water run down from the floor above: long narrow streaks, thickest under the ceiling."""
    run = ss(0.1, 1.5, fn(rng, 4, 60, 0.7, aniso=9.0, angle=np.pi / 2) + 0.55 * (f / AT.STOREY) - 0.1)
    cloud = ss(0.0, 1.6, fn(rng, 2, 12, 1.0))
    return (1 - 0.52 * run)[..., None] * (1 - 0.25 * cloud)[..., None]


def brick(rng):
    f = content('room') * AT.STOREY
    ch, L = 0.10, 0.25
    r = (f / ch).astype(np.int32)
    vy = f - r * ch
    xs = X + (r % 2) * L / 2
    i = (xs / L).astype(np.int32) % 32
    ux = np.mod(xs, L)
    cols = np.array([p for p, _ in T.BRICK_PALETTE], F32)
    c = cols[rng.choice(len(cols), 33 * 32)] * rng.uniform(0.9, 1.15, (33 * 32, 1)).astype(F32)
    A = c[np.clip(r, 0, 32) * 32 + i] * (1 + 0.06 * fn(rng, 20, 300, 0.5))[..., None]
    j = 1 - ss(0.006, 0.014, np.minimum(np.minimum(vy, ch - vy), np.minimum(ux, L - ux)))
    A = mix(A, col((0.46, 0.43, 0.38)), j * 0.8)
    return faded(A * (1 + 0.08 * fn(rng, 2, 14))[..., None], 0.68), 0.9 - 0.6 * j


def wood(rng):
    f = content('wood')
    s = (np.mod(X, 8) / 2.0).astype(np.int32)
    paint = np.array([(0.140, 0.205, 0.165), (0.255, 0.125, 0.110), (0.135, 0.165, 0.215), (0.235, 0.190, 0.135)], F32)
    A = paint[s] * (1 + 0.08 * fn(rng, 3, 40))[..., None]
    p = np.minimum(np.abs(np.mod(X, 0.5) - 0.25), 0.25)
    line = (np.abs(p - 0.19) < 0.012) | (np.abs(np.abs(f - 0.5) - 0.36) < 0.03)
    A = mix(A, A * 1.3 + 0.02, line.astype(F32))
    sun = ss(0.6, 1.5, fn(rng, 4, 60, 0.8))
    A = mix(A, col((0.43, 0.41, 0.36)), 0.35 * sun)
    return A, 0.7 * fn(rng, 4, 30) + 0.6 * fn(rng, 20, 300, 0.7, aniso=6.0)


def plain(rng, c, amount=0.12, aniso=1.0):
    return col(c)[None, None] * (1 + amount * fn(rng, 6, 300, 0.6, aniso=aniso))[..., None]


def build():
    rng = np.random.default_rng(1871)
    face, chip = np.zeros((N, N, 3), F32), np.zeros((N, N), F32)
    core, cav = np.zeros((N, N, 3), F32), np.zeros((N, N), F32)
    iron = plain(rng, (0.105, 0.105, 0.110)), fn(rng, 4, 120)
    iron = mix(iron[0], col((0.185, 0.135, 0.105)), 0.5 * ss(0.6, 1.8, fn(rng, 6, 80))), iron[1]
    for name, whole, broken in (
            ('ashlar', ashlar(rng), rubble_stone(rng)), ('zinc', zinc(rng), boards(rng)), ('room', room(rng), brick(rng)),
            ('wood', wood(rng), (plain(rng, (0.40, 0.34, 0.265), 0.16, 8.0), np.full((N, N), 0.8, F32))),
            ('iron', iron, (plain(rng, (0.32, 0.20, 0.13)), np.full((N, N), 0.8, F32)))):
        m = band_mask(name)
        face[m], core[m], cav[m] = whole[0][m], broken[0][m], broken[1][m]
        flat = whole[1][m]                           # equalised per band: vertex G means the same share everywhere
        out = np.empty(flat.size, F32)
        out[np.argsort(flat, kind='stable')] = np.linspace(0, 1, flat.size, dtype=F32)
        chip[m] = out
    return np.clip(face, 0, 1), chip, np.clip(core, 0, 1), np.clip(cav, 0, 1)


def build_rubble():
    T.RUBBLE_TYPES = [('stone', (0.660, 0.595, 0.480), 0.34), ('stone_dark', (0.485, 0.430, 0.345), 0.17),
                      ('plaster', (0.670, 0.645, 0.580), 0.18), ('mortar', (0.555, 0.505, 0.420), 0.15),
                      ('char', (0.090, 0.080, 0.072), 0.05), ('zinc', (0.420, 0.455, 0.490), 0.06),
                      ('brick', (0.440, 0.310, 0.255), 0.05)]
    T.RUBBLE_DUST, T.RUBBLE_DUST_TIE = (0.505, 0.462, 0.385), 0.12
    return T.make_rubble(7551)


def save(name, rgb, a):
    img = np.concatenate([T.to_u8(rgb), T.to_u8(a, 1)[..., None]], -1)
    Image.fromarray(img, 'RGBA').save(OUT / (name + '.png'))
    print(name, 'mean sRGB', rgb.reshape(-1, 3).mean(0).round(3), flush=True)


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    F, H, C, K = build()
    save('T_ParisRuin_Face_D', F, H)
    save('T_ParisRuin_Core_D', C, K)
    if '--no-rubble' not in sys.argv:
        R, RH = build_rubble()
        save('T_ParisRuin_Rubble_D', R, RH)
    prev = np.concatenate([F, C] + ([R] if '--no-rubble' not in sys.argv else []), 1)
    Image.fromarray(T.to_u8(prev)).resize((768 * prev.shape[1] // N, 768), Image.BOX).save(OUT / 'preview.png')
