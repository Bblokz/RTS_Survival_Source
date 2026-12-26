"""Warsaw house textures (2048, tile on both axes) for instances of M_ParisRuin. Layout: war_atlas.py.  python war_textures_gen.py
Writes Saved/Warsaw/tenements/textures/:
  T_WAR_Face_D   RGB the whole surface (neutral plaster, coloured by RuinPlasterColor; rooms, tiles, sheet, wood, iron), A chip height
  T_WAR_Core_D   RGB what shows where it is broken (brick, boards, battens, bare wood, rust), A cavity
  T_WAR_Rubble_D RGB brick rubble, A height
The numpy toolkit is the Berlin kit's (ruin_textures_gen.py, imported, never changed).
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parents[1] / 'BerlinMap' / 'ruinkit'))
import ruin_textures_gen as T  # noqa: E402
import war_atlas as AT  # noqa: E402

N, F32 = T.N, T.F32
PXM = AT.TILE / N
OUT = HERE.parents[3] / 'Saved' / 'Warsaw' / 'tenements' / 'textures'
X = T._XX * PXM
V = (N - T._YY) * PXM
ss = T.smoothstep


def fn(rng, a, b, *k, **kw):
    return T.fnoise(rng, a, b, *k, **kw)


def col(c):
    return np.array(c, F32)


def mix(a, b, m):
    m = m[..., None]
    return a * (1 - m) + b * m


def frac(name):
    v0, v1 = AT.BANDS[name]
    return np.clip((V - v0 - AT.PAD) / (v1 - v0 - 2 * AT.PAD), 0.0, 0.99999)


def plaster(rng, cut_joints):
    """Neutral lime plaster, thirty years without paint: rain streaks, patches, hairline cracks. Colour comes from the instance."""
    f = frac('rust' if cut_joints else 'plaster') * AT.STOREY
    A = np.broadcast_to(col((0.735, 0.715, 0.675)), (N, N, 3)).copy()
    lum = 1 + 0.055 * fn(rng, 3, 30) + 0.045 * fn(rng, 30, 200) + 0.025 * fn(rng, 200, 900, 0.3)
    A = A * lum[..., None]
    pale = ss(0.5, 1.5, fn(rng, 4, 50, 0.9))                              # paint washed off to the bare lime
    A = mix(A, col((0.80, 0.795, 0.77)), 0.40 * pale)
    streak = np.clip(fn(rng, 6, 90, 1.0, aniso=4.5, angle=np.pi / 2), 0, 1.8)
    A = A * (1 - (0.17 * streak + 0.10 * np.clip(fn(rng, 3, 24), 0, 2))[..., None] * col((1.0, 0.97, 0.93)))
    moss = ss(0.9, 1.9, fn(rng, 4, 60, 0.8, aniso=2.5, angle=np.pi / 2)) * ss(1.6, 0.0, f)
    A = mix(A, col((0.40, 0.42, 0.31)), 0.45 * moss)
    crack = 1 - ss(0.0, 0.045, np.abs(fn(rng, 5, 40, 1.1)))
    A = A * (1 - 0.20 * crack * ss(0.0, 1.0, fn(rng, 3, 14)))[..., None]
    H = 1.0 * fn(rng, 3, 22) + 0.45 * fn(rng, 22, 160, 0.8) + 0.15 * fn(rng, 160, 800, 0.5) - 0.5 * crack
    if cut_joints:                                                       # bossed ground floor: deep level joints every 0.47 m
        c = AT.STOREY / 7
        r = (f / c).astype(np.int32)
        d = np.minimum(f - r * c, c - (f - r * c))
        xs = np.mod(X + (r % 2) * 0.5, 1.0)
        d = np.minimum(d, np.minimum(xs, 1.0 - xs) + 0.012)
        j = 1 - ss(0.016, 0.034, d)
        A = mix(A * 0.96, A * 0.45, j)
        A = mix(A, A * 1.10, (1 - ss(0.034, 0.075, d)) * (1 - j) * 0.6)
        H = H - 0.6 * j
    return A, H


def brick(rng, f, light=1.0):
    """Red Warsaw brick: stretcher and header courses, eroded joints, soot and lime left on it."""
    ch, L = 0.0825, 0.27
    r = (f / ch).astype(np.int32)
    vy = f - r * ch
    k = int(round(AT.TILE / L))
    L = AT.TILE / k
    xs = X + (r % 2) * L / 2
    i = (xs / L).astype(np.int32) % k
    ux = np.mod(xs, L)
    pal = np.array([(0.560, 0.345, 0.255), (0.500, 0.290, 0.220), (0.610, 0.400, 0.290), (0.375, 0.240, 0.205), (0.550, 0.405, 0.325)], F32)
    c = pal[rng.choice(5, 64 * k, p=(.34, .26, .18, .13, .09))] * rng.uniform(0.86, 1.12, (64 * k, 1)).astype(F32)
    A = c[np.clip(r, 0, 63) * k + i] * (1 + 0.06 * fn(rng, 40, 500, 0.5))[..., None]
    j = 1 - ss(0.007, 0.017, np.minimum(np.minimum(vy, ch - vy), np.minimum(ux, L - ux)) + 0.003 * fn(rng, 100, 700, 0.4))
    A = mix(A, col((0.47, 0.43, 0.375)), j * 0.75)
    lime = ss(0.8, 1.8, fn(rng, 6, 90, 0.8))
    A = mix(A, col((0.64, 0.60, 0.53)), 0.42 * lime)
    soot = np.clip(fn(rng, 3, 30, 0.9, aniso=2.0, angle=np.pi / 2), 0, 1.8)
    A = A * (1 - 0.20 * soot)[..., None] * (1 + 0.08 * fn(rng, 2, 14))[..., None] * light
    grey = (A @ col((0.30, 0.59, 0.11)))[..., None]
    A = (grey + (A - grey) * 0.60) * 0.93 * col((1.02, 1.0, 0.93))                                 # thirty-two winters of coal smoke
    return A, 0.9 - 0.6 * j


def room(rng):
    """Room walls: limewash with a painted dado and a stencilled band, the usual Warsaw flat; torn-out partitions as scars."""
    f = frac('room') * AT.STOREY
    r = np.clip(np.searchsorted(np.array(AT.ROOMS[1:], F32), np.mod(X, AT.TILE), side='right'), 0, 3)
    wash = np.array([(0.500, 0.560, 0.535), (0.640, 0.555, 0.405), (0.600, 0.465, 0.425), (0.655, 0.640, 0.590)], F32)
    dado = np.array([(0.330, 0.400, 0.385), (0.470, 0.380, 0.265), (0.430, 0.310, 0.290), (0.420, 0.445, 0.395)], F32)
    A = wash[r] * (1 + 0.06 * fn(rng, 5, 40) + 0.03 * fn(rng, 100, 700, 0.4))[..., None]
    A = mix(A, dado[r], (f < 1.25).astype(F32) * 0.9)
    dots = ((np.abs(f - 1.34) < 0.05) & (np.mod(X, 0.24) < 0.13)) | (np.abs(f - 1.25) < 0.02) | (np.abs(f - 2.62) < 0.02)
    A = mix(A, dado[r] * 0.75, dots.astype(F32) * 0.9)
    A = mix(A, col((0.70, 0.69, 0.655)), (f > 2.64).astype(F32) * 0.85)
    torn = ss(0.7, 1.0, fn(rng, 4, 80, 1.0, aniso=1.6, angle=np.pi / 2))
    A = mix(A, col((0.62, 0.595, 0.545)), torn * 0.8)
    b, _ = brick(rng, f)
    d = np.minimum.reduce([np.abs(np.mod(X - q + 8, 16) - 8) for q in AT.ROOMS[:4]])
    A = mix(A, b, 1 - ss(0.08, 0.15, d + 0.03 * fn(rng, 40, 240)))
    A = mix(A, col((0.15, 0.125, 0.105)), 1 - ss(0.07, 0.15, np.minimum(f, AT.STOREY - f) + 0.02 * fn(rng, 40, 240)))
    run = ss(0.2, 1.6, fn(rng, 6, 80, 1.0, aniso=5.0, angle=np.pi / 2) + 0.55 * (f / AT.STOREY) - 0.1)
    A = A * (1 - 0.48 * run)[..., None] * (1 - 0.22 * ss(0.0, 1.6, fn(rng, 3, 20, 1.0)))[..., None]
    grey = (A @ col((0.30, 0.59, 0.11)))[..., None]
    A = (grey + (A - grey) * 0.72) * 0.94
    H = fn(rng, 3, 24) + 0.5 * fn(rng, 24, 160, 0.8) + 0.15 * fn(rng, 160, 800, 0.5)
    return A, H


def sheet(rng):
    f = frac('sheet') * AT.PERIOD['sheet']
    k = (np.mod(X, AT.TILE) / 0.8).astype(np.int32) % 20
    side = np.minimum(np.mod(X, 0.8), 0.8 - np.mod(X, 0.8))
    tone = rng.uniform(0.80, 1.15, 20).astype(F32)[k]
    A = col((0.285, 0.275, 0.265))[None, None] * (tone * (1 + 0.08 * fn(rng, 6, 60) + 0.04 * fn(rng, 200, 900, 0.3)))[..., None]
    rust = ss(0.3, 1.5, fn(rng, 5, 90, 0.8, aniso=4.0, angle=np.pi / 2))
    A = mix(A, col((0.375, 0.235, 0.160)), 0.70 * rust)
    A = mix(A, col((0.40, 0.40, 0.385)), 0.5 * ss(0.9, 1.9, fn(rng, 5, 60)))
    A = mix(A, A * 1.35, 0.7 * (1 - ss(0.016, 0.034, side)))
    A = mix(A, A * 0.45, ss(0.034, 0.05, side) * (1 - ss(0.06, 0.09, side)))
    A = mix(A, A * 0.70, 1 - ss(0.015, 0.05, np.minimum(f, 1.5 - f)))
    H = 1.0 * rng.uniform(-0.5, 0.5, 20).astype(F32)[k] + 0.9 * fn(rng, 5, 30) + 0.3 * fn(rng, 40, 240)
    return A, H


def boards(rng, f, step, dark=1.0):
    r = (f / step).astype(np.int32)
    vy = f - r * step
    tone = rng.uniform(0.7, 1.25, 32).astype(F32)[np.clip(r, 0, 31)]
    A = col((0.300, 0.250, 0.205))[None, None] * (tone * (1 + 0.12 * fn(rng, 20, 900, 0.6, aniso=9.0)))[..., None] * dark
    gap = 1 - ss(0.010, 0.026, np.minimum(vy, step - vy))
    return mix(A, col((0.045, 0.04, 0.04)), gap), 0.8 - 0.7 * gap


def tiles(rng):
    """Clay beaver-tail tiles, 0.19 m wide, rows of 0.158 m."""
    f = frac('tile') * AT.PERIOD['tile']
    rh = AT.PERIOD['tile'] / 12
    r = (f / rh).astype(np.int32)
    k = 84
    w = AT.TILE / k
    xs = X + (r % 2) * w / 2
    i = (xs / w).astype(np.int32) % k
    ux, vy = np.mod(xs, w), f - r * rh
    pal = np.array([(0.500, 0.285, 0.205), (0.430, 0.245, 0.185), (0.555, 0.345, 0.250), (0.345, 0.235, 0.200)], F32)
    c = pal[rng.choice(4, 14 * k, p=(.38, .30, .17, .15))] * rng.uniform(0.85, 1.12, (14 * k, 1)).astype(F32)
    A = c[r * k + i] * (1 + 0.05 * fn(rng, 60, 600, 0.5))[..., None]
    low = 0.045 * (1 - np.sqrt(np.clip(1 - ((ux / w - 0.5) * 2) ** 2, 0, 1)))       # rounded lower edge
    sh = 1 - ss(0.0, 0.03, vy - low)
    A = mix(A, A * 0.42, np.clip(sh + (1 - ss(0.004, 0.012, np.minimum(ux, w - ux))) * 0.6, 0, 1))
    moss = ss(0.7, 1.8, fn(rng, 5, 60, 0.8))
    A = mix(A, col((0.330, 0.345, 0.235)), 0.55 * moss) * (1 - 0.18 * np.clip(fn(rng, 3, 24), 0, 2))[..., None]
    grey = (A @ col((0.30, 0.59, 0.11)))[..., None]
    A = (grey + (A - grey) * 0.62) * 0.92
    H = 0.7 * fn(rng, 4, 26) + 0.4 * fn(rng, 26, 160) + 0.9 * rng.uniform(-0.5, 0.5, 14 * k).astype(F32)[r * k + i]
    return A, H


def battens(rng):
    f = frac('tile') * AT.PERIOD['tile']
    rh = AT.PERIOD['tile'] / 6
    vy = f - (f / rh).astype(np.int32) * rh
    A = col((0.075, 0.066, 0.060))[None, None] * (1 + 0.15 * fn(rng, 20, 200))[..., None]
    lath = (1 - ss(0.045, 0.06, np.abs(vy - rh / 2)))
    A = mix(A, col((0.330, 0.265, 0.205)) * (1 + 0.14 * fn(rng, 20, 900, 0.6, aniso=9.0))[..., None], lath)
    raft = 1 - ss(0.05, 0.065, np.abs(np.mod(X, 1.0) - 0.5))
    return mix(A, col((0.250, 0.200, 0.160)), raft * (1 - lath)), 0.3 + 0.6 * lath


def wood(rng):
    f = frac('wood')
    s = (np.mod(X, 16) / 4.0).astype(np.int32)
    paint = np.array([(0.250, 0.310, 0.245), (0.370, 0.225, 0.165), (0.420, 0.370, 0.285), (0.300, 0.265, 0.225)], F32)
    A = paint[s] * (1 + 0.09 * fn(rng, 6, 80))[..., None]
    b = np.mod(X, 0.22)
    A = mix(A, A * 0.45, 1 - ss(0.008, 0.02, np.minimum(b, 0.22 - b)))
    A = mix(A, A * 0.55, 1 - ss(0.02, 0.05, np.minimum(f, 1 - f)))
    A = mix(A, col((0.46, 0.44, 0.40)), 0.45 * ss(0.3, 1.5, fn(rng, 8, 120, 0.8, aniso=4.0, angle=np.pi / 2)))
    return A, 0.7 * fn(rng, 8, 60) + 0.6 * fn(rng, 40, 600, 0.7, aniso=6.0, angle=np.pi / 2)


def plain(rng, c, amount=0.12, aniso=1.0):
    return col(c)[None, None] * (1 + amount * fn(rng, 10, 500, 0.6, aniso=aniso))[..., None]


def build():
    rng = np.random.default_rng(1944)
    face, chip = np.zeros((N, N, 3), F32), np.zeros((N, N), F32)
    core, cav = np.zeros((N, N, 3), F32), np.zeros((N, N), F32)
    iron = mix(plain(rng, (0.13, 0.13, 0.13)), col((0.27, 0.17, 0.12)), 0.6 * ss(0.3, 1.6, fn(rng, 10, 160))), fn(rng, 8, 200)
    solid = np.full((N, N), 0.8, F32)
    for name, whole, broken in (
            ('plaster', plaster(rng, False), brick(rng, frac('plaster') * AT.STOREY)),
            ('rust', plaster(rng, True), brick(rng, frac('rust') * AT.STOREY)),
            ('room', room(rng), brick(rng, frac('room') * AT.STOREY, 0.88)),
            ('tile', tiles(rng), battens(rng)),
            ('sheet', sheet(rng), (mix(plain(rng, (0.30, 0.215, 0.165), 0.10), col((0.23, 0.205, 0.185)), 0.6 * ss(-0.4, 1.2, fn(rng, 6, 70))), solid)),      # bare rust, no boards: those read as parquet
            ('wood', wood(rng), (plain(rng, (0.41, 0.37, 0.31), 0.16, 8.0), solid)),
            ('iron', iron, (plain(rng, (0.33, 0.20, 0.13)), solid))):
        v0, v1 = AT.BANDS[name]
        m = (V >= v0) & (V < v1)
        face[m], core[m], cav[m] = whole[0][m], broken[0][m], broken[1][m]
        flat = whole[1][m]                           # equalised per band: vertex G means the same share everywhere
        out = np.empty(flat.size, F32)
        out[np.argsort(flat, kind='stable')] = np.linspace(0, 1, flat.size, dtype=F32)
        chip[m] = out
    return np.clip(face, 0, 1), chip, np.clip(core, 0, 1), np.clip(cav, 0, 1)


def build_rubble():
    T.RUBBLE_TYPES = [('brick', (0.430, 0.330, 0.280), 0.36), ('brick_dark', (0.340, 0.258, 0.228), 0.14), ('plaster', (0.550, 0.525, 0.475), 0.16),
                      ('mortar', (0.520, 0.480, 0.420), 0.19), ('char', (0.090, 0.080, 0.072), 0.08), ('stone', (0.500, 0.485, 0.455), 0.07)]
    T.RUBBLE_DUST, T.RUBBLE_DUST_TIE = (0.480, 0.430, 0.375), 0.16
    return T.make_rubble(4401)


def save(name, rgb, a):
    Image.fromarray(np.concatenate([T.to_u8(rgb), T.to_u8(a, 1)[..., None]], -1), 'RGBA').save(OUT / (name + '.png'))
    print(name, 'mean sRGB', rgb.reshape(-1, 3).mean(0).round(3), flush=True)


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    F, H, C, K = build()
    save('T_WAR_Face_D', F, H)
    save('T_WAR_Core_D', C, K)
    R, RH = build_rubble()
    save('T_WAR_Rubble_D', R, RH)
    Image.fromarray(T.to_u8(np.concatenate([F, C, R], 1))).resize((2304, 768), Image.BOX).save(OUT / 'preview.png')
