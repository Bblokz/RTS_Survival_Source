"""Paris ruin pictures, second set: the colours of haussmann/paris_textures_gen.py with real heights.   python look_textures.py [--no-rubble]
Same bands as haussmann/paris_atlas.py (old roof pieces still fit). Difference: the 'room' band is now drawn at one scale in both
directions (ROOM_Q texture metres per wall metre), so papers and bricks are no longer squashed. 2048 x 2048, one tile = 8 m:
  T_ParisRelief_Face_D  RGB whole surface, A chip height (equalised)        T_ParisRelief_Core_D  RGB broken surface, A cavity
  T_ParisRelief_N       RG normal of the whole, BA normal of the broken surface (linear, green = down the picture)
  T_ParisRelief_S       R roughness, G cavity of the whole surface, B roughness, A cavity of the broken one (linear)
  T_ParisRelief_Rubble_D (RGB, A height), T_ParisRelief_Rubble_N (RG normal, B cavity, A roughness), T_ParisRelief_Grain_N (512, RG)
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent / 'haussmann'), str(HERE.parents[1] / 'BerlinMap' / 'ruinkit')]
import paris_atlas as AT  # noqa: E402
import paris_textures_gen as G  # noqa: E402

T, N, F32, PXM, X, V, ss, fn, col, mix = G.T, G.N, G.F32, G.PXM, G.X, G.V, G.ss, G.fn, G.col, G.mix
OUT = HERE.parents[3] / 'Saved' / 'Paris' / 'ruins2' / 'look' / 'textures'
ROOM_Q = (AT.BANDS['room'][1] - AT.BANDS['room'][0] - 2 * AT.PAD) / AT.STOREY       # 0.594 texture metres per wall metre
XW = X / ROOM_Q                                                                     # wall metres along a room wall
WR = AT.TILE / ROOM_Q                                                               # 13.47 m of wall per tile


def tilt(rng, n, ids, amount):
    """Every stone sits a little crooked: a slope per block. This is the part of the relief that is still there from 60 m."""
    a, b = rng.normal(0, amount, (2, n)).astype(F32)
    return a[ids], b[ids]


def ashlar(rng):
    f = G.content('ashlar') * AT.STOREY
    row = np.clip((f / AT.COURSE).astype(np.int32), 0, 7)
    vy = f - row * AT.COURSE
    ids, dist, n = G.rows(rng, 8, 0.62, 1.15)
    px = np.clip(T._XX.astype(np.int32), 0, N - 1)
    bid, dx = ids[row, px], dist[row, px]
    dj = np.minimum(dx, np.minimum(vy, AT.COURSE - vy)) + 0.004 * fn(rng, 60, 400, 0.4)
    joint, arris = 1 - ss(0.008, 0.024, dj), 1 - ss(0.015, 0.075, dj)
    tone = rng.uniform(0.80, 1.10, n).astype(F32)[bid]
    warm = rng.uniform(-1, 1, n).astype(F32)[bid]
    stone = col((0.765, 0.695, 0.565))[None, None] * tone[..., None]
    stone = stone * np.stack([1 + 0.015 * warm, 1 + 0 * warm, 1 - 0.045 * warm], -1)
    broad, mid, fine = fn(rng, 3, 24), fn(rng, 24, 140), fn(rng, 200, 800, 0.2)
    streak = fn(rng, 4, 90, 0.8, aniso=7.0, angle=np.pi / 2)
    grime = np.clip(0.55 * streak + 0.45 * fn(rng, 2, 14), 0, 1.7)
    pits = ss(1.5, 2.3, fn(rng, 60, 300, 0.4)) * ss(-0.4, 1.0, broad)
    A = stone * (1 + 0.05 * broad + 0.045 * mid + 0.025 * fine)[..., None]
    A = A * (1 - grime[..., None] * col((0.150, 0.155, 0.155)))
    A = A * (1 - 0.16 * arris - 0.25 * pits)[..., None]
    A = mix(A, col((0.330, 0.290, 0.230)), joint * 0.90)
    chip = 0.8 * fn(rng, 3, 16) + 0.45 * fn(rng, 16, 100, 0.8) + 0.16 * fn(rng, 100, 600, 0.5) - 0.7 * arris \
        + 0.9 * rng.uniform(-0.5, 0.5, n).astype(F32)[bid]
    H = -0.026 * (1 - ss(0.0, 0.030, dj)) - 0.010 * (1 - ss(0.02, 0.10, dj))
    H += 0.0016 * mid + 0.0009 * fine + 0.004 * ss(-1.5, 1.5, broad) - 0.010 * pits
    rough = 0.84 + 0.025 * mid + 0.10 * joint - 0.05 * np.clip(grime, 0, 1)
    return A, chip, H, rough, tilt(rng, n, bid, 0.030)


def rubble_stone(rng):
    warp = (3.5 * fn(rng, 12, 60), 3.5 * fn(rng, 12, 60))
    F1, F2, cid, _, _ = T.worley(rng, 32, 0.75, T._XX + warp[0], T._YY + warp[1])
    k = 1024
    e = (F2 - F1) * 0.5 * PXM
    base = np.array([(0.60, 0.525, 0.41), (0.53, 0.46, 0.355), (0.65, 0.585, 0.475), (0.46, 0.405, 0.33)], F32)
    c = base[rng.choice(4, k, p=(.36, .28, .22, .14))] * rng.uniform(0.80, 1.10, (k, 1)).astype(F32)
    A = c[cid] * (1 + 0.07 * fn(rng, 40, 300, 0.5))[..., None]
    face = ss(0.004, 0.028, e)
    mortar = col((0.315, 0.275, 0.215)) * (1 + 0.08 * fn(rng, 30, 300, 0.5))[..., None]
    A = mix(mortar, A, face) * (1 + 0.07 * fn(rng, 2, 10))[..., None]
    out = rng.uniform(-0.6, 1.0, k).astype(F32)[cid]     # some lumps have fallen out, some stick out
    H = 0.040 * ss(0.0, 0.055, e) + 0.018 * out * face + 0.003 * fn(rng, 40, 300, 0.6)
    A = A * (1 - 0.35 * (out < -0.35) * face)[..., None]
    return A, 0.35 + 0.6 * face, H, 0.92 + 0 * H, tilt(rng, k, cid, 0.10)


def zinc(rng):
    f = G.content('zinc')
    A, chip = G.zinc(rng)
    seam = np.abs(np.mod(X + 0.25, 0.5) - 0.25)
    lap = np.minimum(f, 1 - f) * AT.ZINC_SHEET
    H = 0.024 * (1 - ss(0.010, 0.026, seam)) + 0.007 * fn(rng, 6, 26, 0.6) * ss(0.02, 0.12, seam)
    H += 0.007 * (1 - ss(0.0, 0.03, lap)) + 0.0006 * fn(rng, 60, 300, 0.4)
    dull = ss(-0.6, 1.4, fn(rng, 3, 40, 0.8))
    sid = (np.mod(X + 0.25, AT.TILE) / 0.5).astype(np.int32) % 16
    return A, chip, H, 0.46 + 0.24 * dull, tilt(rng, 16, sid, 0.020)


def boards(rng):
    f = G.content('zinc') * AT.ZINC_SHEET
    r = np.clip((f / 0.14).astype(np.int32), 0, 9)
    vy = f - r * 0.14
    ids, dist, n = G.rows(rng, 10, 1.9, 3.4)             # boards end somewhere
    px = np.clip(T._XX.astype(np.int32), 0, N - 1)
    bid, dx = ids[r, px], dist[r, px]
    tone = rng.uniform(0.62, 1.25, n).astype(F32)[bid]
    grain = fn(rng, 10, 500, 0.6, aniso=9.0)
    A = col((0.265, 0.215, 0.17))[None, None] * (tone * (1 + 0.14 * grain))[..., None]
    d = np.minimum(np.minimum(vy, 0.14 - vy), dx)
    gap = 1 - ss(0.007, 0.018, d)
    A = mix(A, col((0.045, 0.04, 0.04)), gap)
    H = -0.030 * (1 - ss(0.0, 0.018, d)) + 0.010 * rng.uniform(-1, 1, n).astype(F32)[bid] * (1 - gap) + 0.0010 * grain
    return A, 0.8 - 0.7 * gap, H, 0.86 + 0.05 * gap, tilt(rng, n, bid, 0.05)


def room(rng):
    f = G.content('room') * AT.STOREY
    r = np.clip(np.searchsorted(np.array(AT.ROOMS[1:], F32), np.mod(X, AT.TILE), side='right'), 0, 2)
    papers = np.array([(0.415, 0.505, 0.405), (0.600, 0.365, 0.315), (0.660, 0.560, 0.360)], F32)
    second = np.array([(0.505, 0.580, 0.470), (0.520, 0.290, 0.255), (0.580, 0.470, 0.300)], F32)
    A, p1, p2 = papers[r], WR / 45, WR / 54             # patterns must close at the tile border
    stripe = (np.mod(XW, p1) < p1 / 2).astype(F32)
    dam = ss(0.2, 0.8, np.sin(XW * 2 * np.pi / p2) * np.sin(f * 2 * np.pi / 0.4 + (np.floor(XW / p2) % 2) * np.pi))
    patt = np.where(r == 0, stripe, np.where(r == 1, dam, np.maximum(1 - stripe, dam) * 0.8))
    A = mix(A, second[r], patt * 0.85)
    A = A * (1 + 0.07 * fn(rng, 3, 20) + 0.03 * fn(rng, 60, 400, 0.4))[..., None]
    pale = col((0.690, 0.665, 0.600))
    A = mix(A, pale * (1 + 0.04 * fn(rng, 10, 80))[..., None], (f > 2.62).astype(F32))
    A = mix(A, pale * 0.55, ((f > 2.58) & (f < 2.66)).astype(F32))
    A = mix(A, pale * 0.66, ((f > 2.88) & (f < 2.94)).astype(F32))
    dado = col((0.500, 0.450, 0.370)) * (1 + 0.05 * fn(rng, 10, 200))[..., None]
    A = mix(A, dado, (f < 0.90).astype(F32))
    pd = WR / 17
    post = np.abs(np.mod(XW, pd) - pd / 2)
    A = mix(A, dado * 0.55, (((f > 0.85) & (f < 0.92)) | (post < 0.022) & (f < 0.86)).astype(F32))
    A = mix(A, col((0.235, 0.175, 0.13)), (f < 0.24).astype(F32))
    torn = ss(0.70, 0.92, fn(rng, 2, 40, 1.0, aniso=1.6, angle=np.pi / 2)) * (f > 0.9)
    A = mix(A, col((0.60, 0.57, 0.51)), torn * 0.9)
    damp = np.clip(fn(rng, 3, 40, 0.8, aniso=5.0, angle=np.pi / 2), 0, 1.6)
    A = A * (1 - 0.20 * damp)[..., None]
    d = np.minimum.reduce([np.abs(np.mod(X - b + 4, 8) - 4) for b in AT.ROOMS[:3]]) / ROOM_Q
    scar = 1 - ss(0.13, 0.20, d + 0.04 * fn(rng, 20, 120))
    core = col((0.545, 0.485, 0.39)) * (1 + 0.14 * fn(rng, 30, 200, 0.6))[..., None]
    A = mix(A, core, scar)
    ledge = 1 - ss(0.05, 0.13, np.minimum(f, AT.STOREY - f) + 0.02 * fn(rng, 20, 120))
    A = mix(A, col((0.13, 0.11, 0.095)), ledge)
    chip = fn(rng, 2, 14) + 0.5 * fn(rng, 14, 90, 0.8) + 0.15 * fn(rng, 90, 500, 0.5)
    H = -0.007 * torn + 0.0035 * fn(rng, 6, 40, 0.8) + 0.0008 * fn(rng, 90, 500, 0.5)
    H += 0.035 * ss(2.60, 2.66, f) * (1 - ss(2.86, 2.92, f)) + 0.060 * ss(2.90, 2.96, f)      # cornice steps out towards the ceiling
    H += 0.022 * ((f > 0.85) & (f < 0.92)) + 0.016 * (f < 0.86) - 0.012 * (1 - ss(0.022, 0.05, post)) * (f < 0.80) * (f > 0.28)
    H = H * (1 - scar) + scar * (-0.045 + 0.016 * fn(rng, 20, 160, 0.6)) - 0.05 * ledge
    rough = 0.88 - 0.10 * np.clip(damp, 0, 1) + 0.04 * torn
    return G.faded(A) * G.soot_runs(rng, f), chip, T.blur(H.astype(F32), 1.0) * ROOM_Q, rough, None


def brick(rng):
    f = G.content('room') * AT.STOREY
    ch, L = 0.10, WR / 54
    r = np.clip((f / ch).astype(np.int32), 0, 32)
    vy = f - r * ch
    xs = XW + (r % 2) * L / 2
    i = (xs / L).astype(np.int32) % 54
    ux = np.mod(xs, L)
    cols = np.array([p for p, _ in T.BRICK_PALETTE], F32)
    n = 33 * 54
    c = cols[rng.choice(len(cols), n)] * rng.uniform(0.82, 1.18, (n, 1)).astype(F32)
    bid = r * 54 + i
    A = c[bid] * (1 + 0.06 * fn(rng, 20, 300, 0.5))[..., None]
    d = np.minimum(np.minimum(vy, ch - vy), np.minimum(ux, L - ux))
    j = 1 - ss(0.007, 0.017, d)
    A = mix(A, col((0.37, 0.34, 0.295)), j * 0.85)
    out = rng.uniform(-1, 1, n).astype(F32)
    out = np.where(rng.random(n) < 0.05, -5.0, out).astype(F32)[bid]       # here and there one is missing
    A = A * np.where(out < -4, 0.45, 1.0).astype(F32)[..., None]
    H = -0.020 * (1 - ss(0.0, 0.020, d)) + 0.006 * out * (1 - j) + 0.0012 * fn(rng, 60, 400, 0.5)
    return G.faded(A * (1 + 0.09 * fn(rng, 2, 14))[..., None], 0.68), 0.9 - 0.6 * j, H * ROOM_Q, 0.90 + 0 * H, tilt(rng, n, bid, 0.05)


def wood(rng):
    A, chip = G.wood(rng)
    f = G.content('wood')
    p = np.minimum(np.abs(np.mod(X, 0.5) - 0.25), 0.25)
    H = -0.012 * (1 - ss(0.0, 0.020, np.abs(p - 0.19))) - 0.012 * (1 - ss(0.0, 0.05, np.abs(np.abs(f - 0.5) - 0.36)))
    H += 0.0010 * fn(rng, 20, 300, 0.7, aniso=6.0)
    return A, chip, H, 0.58 + 0.12 * ss(0, 1.5, fn(rng, 4, 60, 0.8)), None


def iron(rng):
    A = mix(G.plain(rng, (0.105, 0.105, 0.110)), col((0.185, 0.135, 0.105)), 0.5 * ss(0.6, 1.8, fn(rng, 6, 80)))
    n = fn(rng, 30, 300, 0.6)
    return A, fn(rng, 4, 120), 0.0012 * n, 0.62 + 0.05 * n, None


def bare(rng, c, amount, aniso, r):
    n = fn(rng, 6, 300, 0.6, aniso=aniso)
    return col(c)[None, None] * (1 + amount * n)[..., None], np.full((N, N), 0.8, F32), 0.0012 * n, r + 0 * n, None


def cavity(H, m=1.0):
    """0 deep .. 1 open, from the height at three sizes: thin joints, bricks and blocks, wide hollows."""
    c = sum(w * np.clip((T.blur(H, s) - H) * k, -0.3, 1.0) for s, w, k in ((3, 0.35, 70), (9, 0.40, 55), (26, 0.25, 40)))
    return np.clip(1.0 - c * 1.25 * m, 0.12, 1.0)


def slopes(H, plane, px=PXM):
    sx = (np.roll(H, -1, 1) - np.roll(H, 1, 1)) / (2 * px)
    sy = (np.roll(H, -1, 0) - np.roll(H, 1, 0)) / (2 * px)
    if plane is not None:
        sx, sy = sx + plane[0], sy + plane[1]
    n = np.stack([-sx, -sy, np.ones_like(H)], -1)
    return (n / np.linalg.norm(n, axis=-1, keepdims=True)).astype(F32)


def build():
    rng = np.random.default_rng(1871)
    out = {k: np.zeros((N, N, 3) if k in ('face', 'core', 'fn', 'cn') else (N, N), F32)
           for k in ('face', 'core', 'fn', 'cn', 'chip', 'cav', 'fr', 'cr', 'fa', 'ca')}
    out['fn'][..., 2] = out['cn'][..., 2] = 1
    for name, whole, broken in (('ashlar', ashlar, rubble_stone), ('zinc', zinc, boards), ('room', room, brick),
                                ('wood', wood, lambda r: bare(r, (0.40, 0.34, 0.265), 0.16, 8.0, 0.85)),
                                ('iron', iron, lambda r: bare(r, (0.32, 0.20, 0.13), 0.12, 1.0, 0.82))):
        m = G.band_mask(name)
        A, chip, H, rough, plane = whole(rng)
        out['face'][m], out['fn'][m], out['fr'][m], out['fa'][m] = A[m], slopes(H, plane)[m], rough[m], cavity(H)[m]
        flat = chip[m]                                    # equalised per band: vertex G means the same share everywhere
        eq = np.empty(flat.size, F32)
        eq[np.argsort(flat, kind='stable')] = np.linspace(0, 1, flat.size, dtype=F32)
        out['chip'][m] = eq
        A, cav, H, rough, plane = broken(rng)
        out['core'][m], out['cn'][m], out['cr'][m], out['ca'][m], out['cav'][m] = A[m], slopes(H, plane)[m], rough[m], cavity(H)[m], cav[m]
        print('band', name, flush=True)
    return out


def rubble():
    keep, seen = T.equalize, []
    T.equalize = lambda h: (seen.append(h), keep(h))[1]
    A, height = G.build_rubble()
    H = seen[0]
    deep = 0.5 * np.clip((T.blur(H, 6) - H) * 45, 0, 1) + 0.5 * np.clip((T.blur(H, 20) - H) * 30, 0, 1)
    return A, height, slopes(H, None, 3.0 / N), np.clip(1.05 - deep, 0.15, 1)


def save(name, *planes):
    img = np.concatenate([T.to_u8(p)[..., None] if p.ndim == 2 else T.to_u8(p) for p in planes], -1)
    Image.fromarray(img, {3: 'RGB', 4: 'RGBA'}[img.shape[-1]]).save(OUT / (name + '.png'))
    print(name, img.reshape(-1, img.shape[-1]).mean(0).round(1), flush=True)


def xy(n):
    return n[..., :2] * 0.5 + 0.5


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    o = build()
    save('T_ParisRelief_Face_D', o['face'], np.maximum(o['chip'], 1 / 255))
    save('T_ParisRelief_Core_D', o['core'], o['cav'])
    save('T_ParisRelief_N', xy(o['fn']), xy(o['cn']))
    save('T_ParisRelief_S', o['fr'], o['fa'], o['cr'], o['ca'])
    if '--no-rubble' not in sys.argv:
        A, h, n, cav = rubble()
        save('T_ParisRelief_Rubble_D', A, h)
        save('T_ParisRelief_Rubble_N', xy(n), cav, 0.90 + 0 * cav)
    g = np.random.default_rng(9)
    H = 0.0022 * fn(g, 6, 40, 0.6) + 0.0010 * fn(g, 40, 200, 0.3)             # grain of 1 to 10 cm on a 0.75 m tile
    n = slopes(H.reshape(512, 4, 512, 4).mean((1, 3)), None, 0.75 / 512)
    save('T_ParisRelief_Grain_N', n * 0.5 + 0.5)
    # preview: old colour, then the new surfaces lit from the upper left
    old = np.asarray(Image.open(HERE.parents[3] / 'Saved/Paris/haussmann/textures/T_ParisRuin_Face_D.png').convert('RGB'), F32) / 255
    L = np.array([-0.45, -0.65, 0.6], F32)
    L /= np.linalg.norm(L)

    def lit(a, nn, c):
        return a * (0.25 + 1.1 * np.clip(nn @ L, 0, 1))[..., None] * (0.45 + 0.55 * c)[..., None]
    prev = np.concatenate([old, lit(o['face'], o['fn'], o['fa']), lit(o['core'], o['cn'], o['ca'])], 1)
    Image.fromarray(T.to_u8(prev)).resize((3072, 1024), Image.BOX).save(OUT / 'preview.png')
