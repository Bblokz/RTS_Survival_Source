"""Paris ruin pictures, second set: the colours of haussmann/paris_textures_gen.py with real heights.   python look_textures.py [--no-rubble]
Same bands as haussmann/paris_atlas.py (old roof pieces still fit). Difference: the 'room' band is now drawn at one scale in both
directions (ROOM_Q texture metres per wall metre), so papers and bricks are no longer squashed. 2048 x 2048, one tile = 8 m:
  T_ParisRelief_Face_D  RGB whole surface, A chip height (equalised)        T_ParisRelief_Core_D  RGB broken surface, A cavity
  T_ParisRelief_N       RG normal of the whole, BA normal of the broken surface (linear, green = down the picture)
  T_ParisRelief_S       R roughness, G cavity of the whole surface, B roughness, A cavity of the broken one (linear)
  T_ParisRelief_Rubble_D (RGB, A height), T_ParisRelief_Rubble_N (RG normal, B cavity, A roughness), T_ParisRelief_Grain_N (512, RG)
Broken half of the iron band: the top of a cut wall (parislook 'top'). T_ParisRelief_Big: look_big.py.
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
    dj = np.minimum(dx, np.minimum(vy, AT.COURSE - vy)) + 0.002 * fn(rng, 40, 250, 0.6)
    joint, arris = 1 - ss(0.005, 0.017, dj), 1 - ss(0.010, 0.050, dj)
    tone = rng.uniform(0.89, 1.07, n).astype(F32)[bid]
    warm = rng.uniform(-1, 1, n).astype(F32)[bid]
    stone = col((0.785, 0.715, 0.585))[None, None] * tone[..., None]
    stone = stone * np.stack([1 + 0.008 * warm, 1 + 0 * warm, 1 - 0.022 * warm], -1)
    broad, mid, fine = fn(rng, 3, 24), fn(rng, 24, 140), fn(rng, 200, 800, 0.2)
    streak = fn(rng, 4, 90, 0.8, aniso=5.0, angle=np.pi / 2)
    grime = np.clip(0.25 * streak + 0.65 * fn(rng, 2, 14), 0, 1.7)
    pits = ss(1.5, 2.3, fn(rng, 60, 300, 0.4)) * ss(-0.4, 1.0, broad)
    A = stone * (1 + 0.05 * broad + 0.045 * mid + 0.025 * fine)[..., None]
    A = A * (1 - grime[..., None] * col((0.150, 0.155, 0.155)))
    A = A * (1 - 0.12 * arris - 0.12 * pits)[..., None]
    A = mix(A, col((0.330, 0.290, 0.230)), joint * 0.75)
    chip = 0.8 * fn(rng, 3, 16) + 0.50 * fn(rng, 16, 100, 0.8) + 0.16 * fn(rng, 100, 600, 0.5) - 0.9 * arris \
        + 0.9 * rng.uniform(-0.5, 0.5, n).astype(F32)[bid]
    H = -0.017 * (1 - ss(0.0, 0.024, dj)) - 0.005 * (1 - ss(0.01, 0.08, dj))
    H += 0.0011 * mid + 0.0004 * fine + 0.004 * ss(-1.5, 1.5, broad) - 0.004 * pits
    rough = 0.84 + 0.025 * mid + 0.10 * joint - 0.05 * np.clip(grime, 0, 1)
    return A, chip, H, rough, tilt(rng, n, bid, 0.030)


def rubble_stone(rng, f=None, high=AT.STOREY, courses=12):
    """What is behind the facing: angular rubble of 20 to 45 cm laid in rough courses, lime mortar nearly flush, remains of plaster.
    f: height in the picture in metres (default: the ashlar band); a whole tile of `high` metres closes at its border."""
    whole = f is not None
    f = f if whole else G.content('ashlar') * AT.STOREY
    lift = 0.028 * fn(rng, 3, 14) + 0.010 * fn(rng, 14, 50)                       # courses are not level
    edge = np.concatenate([[0.0], np.cumsum(rng.uniform(0.20, 0.36, courses))])
    edge *= high / edge[-1]
    y = np.mod(f + lift, high) if whole else np.clip(f + lift, 0, high - 1e-4)
    r = np.clip(np.searchsorted(edge, y, side='right') - 1, 0, courses - 1)
    vy, hy = y - edge[r].astype(F32), (edge[r + 1] - edge[r]).astype(F32)
    ids, dist, n = G.rows(rng, courses, 0.22, 0.52)
    slant = 0.045 * fn(rng, 10, 40) * ss(0.0, 0.1, np.minimum(vy, hy - vy))
    px = np.mod((T._XX + slant / PXM).astype(np.int32), N)
    bid, dx = ids[r, px], dist[r, px]
    half = rng.random(n) < 0.28                                                    # two thin ones instead of one high one
    cut = (rng.uniform(0.40, 0.60, n).astype(F32)[bid]) * hy
    up = half[bid] & (vy > cut)
    dy = np.where(half[bid], np.where(vy > cut, np.minimum(vy - cut, hy - vy), np.minimum(vy, cut - vy)), np.minimum(vy, hy - vy))
    bid = bid + n * up
    n *= 2
    e = np.minimum(dx, dy) + 0.0018 * fn(rng, 30, 200, 0.6)
    base = np.array([(0.66, 0.585, 0.465), (0.60, 0.53, 0.415), (0.71, 0.645, 0.53), (0.52, 0.465, 0.375)], F32)
    c = base[rng.choice(4, n, p=(.36, .28, .24, .12))] * rng.uniform(0.86, 1.08, (n, 1)).astype(F32)
    face = ss(0.004, 0.018, e)
    mortar = col((0.50, 0.445, 0.355)) * (1 + 0.07 * fn(rng, 30, 300, 0.5))[..., None]
    A = mix(mortar, c[bid] * (1 + 0.06 * fn(rng, 40, 300, 0.5))[..., None], face)
    line = (1 - ss(0.0, 0.022, np.abs(e - 0.006))) * 0.16 * ss(-0.6, 0.8, fn(rng, 8, 60))                          # the dark line where the mortar has shrunk from the stone
    A = A * (1 - line)[..., None]
    out = rng.uniform(-1.0, 1.0, n).astype(F32)[bid]
    H = 0.013 * ss(0.0, 0.026, e) + 0.010 * out * face + 0.0014 * fn(rng, 40, 300, 0.6)
    gone = (out < -0.93) * face                                                   # one in thirty has fallen out
    A, H = A * (1 - 0.45 * gone)[..., None], H - 0.035 * gone
    coat = fn(rng, 2, 14) + 0.22 * fn(rng, 14, 90, 0.8)
    keep = ss(0.95, 1.02, coat)
    A = mix(A, col((0.745, 0.675, 0.55)) * (1 + 0.05 * fn(rng, 6, 60))[..., None], keep)
    A = A * (1 - 0.35 * ss(0.80, 0.94, coat) * (1 - keep))[..., None]
    H = H * (1 - keep) + keep * (0.030 + 0.002 * fn(rng, 6, 60))
    return A, 0.35 + 0.6 * np.maximum(face, keep), H, 0.92 + 0 * H, tuple(t * (1 - keep) for t in tilt(rng, n, bid, 0.05))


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


def few_runs(rng, f, per_m=0.30):
    """Dirt on the walls of a room: soft clouds under the ceiling and a few water runs, each with its own start, length and width."""
    cloud = ss(-0.2, 1.9, 0.9 * fn(rng, 2, 14, 0.9) + 1.5 * (f / AT.STOREY) - 0.75)
    run = np.zeros_like(X)
    for _ in range(int(WR * per_m)):
        x0, wide, long_ = rng.uniform(0, WR), float(np.clip(rng.lognormal(-2.2, 0.6), 0.05, 0.40)), float(np.clip(rng.lognormal(-0.1, 0.6), 0.35, 2.8))
        top = AT.STOREY - (0.0 if rng.random() < 0.6 else rng.uniform(0.3, 1.6))
        s = (top - f) / long_
        d = np.abs(np.mod(XW - x0 - 0.05 * fn(rng, 3, 20) + WR / 2, WR) - WR / 2) / (0.5 * wide * (1 - 0.6 * np.clip(s, 0, 1)))
        run = np.maximum(run, rng.uniform(0.35, 1.0) * np.exp(-0.5 * d * d) * (1 - np.clip(s, 0, 1)) ** 0.8 * (s > 0))
    return (1 - 0.50 * run)[..., None] * (1 - 0.42 * cloud)[..., None]


def room(rng):
    f = G.content('room') * AT.STOREY
    r = np.clip(np.searchsorted(np.array(AT.ROOMS[1:], F32), np.mod(X, AT.TILE), side='right'), 0, 2)
    papers = np.array([(0.415, 0.505, 0.405), (0.600, 0.365, 0.315), (0.660, 0.560, 0.360)], F32)
    second = np.array([(0.505, 0.580, 0.470), (0.520, 0.290, 0.255), (0.580, 0.470, 0.300)], F32)
    A, p1, p2 = papers[r], WR / 45, WR / 54             # patterns must close at the tile border
    stripe = (np.mod(XW, p1) < p1 / 2).astype(F32)
    dam = ss(0.2, 0.8, np.sin(XW * 2 * np.pi / p2) * np.sin(f * 2 * np.pi / 0.4 + (np.floor(XW / p2) % 2) * np.pi))
    patt = np.where(r == 0, stripe, np.where(r == 1, dam, np.maximum(1 - stripe, dam) * 0.8))
    A = mix(A, second[r], patt * np.where(r == 1, 0.70, 0.28))                    # stripes of a paper have nearly faded away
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
    torn = ss(0.62, 0.84, fn(rng, 2, 40, 1.0)) * (f > 0.9)
    A = mix(A, col((0.60, 0.57, 0.51)), torn * 0.9)
    damp = np.clip(fn(rng, 2, 24, 0.8), 0, 1.6)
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
    return G.faded(A) * few_runs(rng, f), chip, T.blur(H.astype(F32), 1.0) * ROOM_Q, rough, None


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
    H = -0.007 * (1 - ss(0.0, 0.05, np.abs(np.abs(f - 0.5) - 0.36)))       # only the long mouldings: cross lines read as tiles on a post
    H += 0.0010 * fn(rng, 20, 300, 0.7, aniso=6.0)
    return A, chip, H, 0.58 + 0.12 * ss(0, 1.5, fn(rng, 4, 60, 0.8)), None


def iron(rng):
    A = mix(G.plain(rng, (0.105, 0.105, 0.110)), col((0.36, 0.185, 0.10)), 0.75 * ss(0.5, 1.5, fn(rng, 6, 80)))
    n = fn(rng, 30, 300, 0.6)
    return A, fn(rng, 4, 120), 0.0003 * n, 0.62 + 0.05 * n, None


def wall_top(rng):
    """A wall broken off, seen from above, 0.5 m across and 10 m long: rows of squared blocks along both edges, stones and mortar
    between them, pieces a course or two deeper, blocks missing, grit and loose rubble on top."""
    q = 0.5 / 0.4                                                    # metres of wall per metre of picture
    y, x = G.content('iron') * 0.5, X * q
    ids, dist, n = G.rows(rng, 3, 0.26, 0.62)                         # blocks of both edges; row 2: pieces of the wall that broke off lower
    px = np.clip(T._XX.astype(np.int32), 0, N - 1)
    side = (y > 0.25).astype(np.int32)
    bid, dx = ids[side, px], dist[side, px] * q
    deep = rng.uniform(0.10, 0.19, n).astype(F32)[bid] + 0.012 * fn(rng, 40, 200, 0.6)
    ey = np.where(side == 1, 0.5 - y, y)
    e = np.minimum(dx, deep - ey) + 0.004 * fn(rng, 40, 250, 0.6)     # distance to the edge of its block
    there = (rng.random(n) < 0.74).astype(F32)[bid] * ss(0.0, 0.006, e)
    jag = ((T._XX + 0.10 / PXM * fn(rng, 12, 60, 0.6)) % N).astype(np.int32)
    piece = ids[2, jag]
    level = np.array([0.0, -0.07, -0.15, -0.24], F32)[rng.choice(4, n, p=(.44, .28, .18, .10))][piece]
    level = T.blur(level.astype(F32), 0.8)
    # stones of the core, two sizes; every one lies at its own height and slope, there are no drawn outlines
    def stones(g, up, slope, seed):
        r = np.random.default_rng(seed)
        w = T.worley(r, g, 0.95)
        f1, f2, cid = w[0], w[1], w[2]
        m = int(cid.max()) + 1
        gap = (f2 - f1) * PXM * q
        a, b = r.normal(0, slope, (2, m)).astype(F32)
        ox, oy = [d * PXM * q for d in w[3:5]]
        return cid, m, gap, r.uniform(-up, up, m).astype(F32)[cid] + a[cid] * ox + b[cid] * oy, r
    c1, m1, g1, h1, r1 = stones(26, 0.030, 0.16, 5)
    c2, m2, g2, h2, r2 = stones(52, 0.018, 0.22, 6)
    big = ss(-0.1, 0.1, fn(rng, 14, 60))
    core = big * (h1 - 0.045 * (1 - ss(0.0, 0.035, g1))) + (1 - big) * (h2 - 0.03 * (1 - ss(0.0, 0.02, g2))) - 0.045
    block = rng.uniform(-0.030, 0.035, n).astype(F32)[bid] - 0.02 * (1 - ss(0.0, 0.03, e)) + 0.008 * fn(rng, 30, 200, 0.6)
    H = level + core * (1 - there) + block * there + 0.004 * fn(rng, 60, 400, 0.6)
    H = H - 0.05 * (1 - ss(0.0, 0.05, ey + 0.012 * fn(rng, 20, 200, 0.7)))                                  # the arris has crumbled
    dust = 0.045 * fn(rng, 6, 40, 0.6) - 0.022                         # mortar and dust fill the hollows up to here
    fill = ss(-0.010, 0.012, level * 0.55 + dust - H)
    H = np.maximum(H, level * 0.55 + dust - 0.004)
    c3, m3, g3, h3, r3 = stones(78, 0.018, 0.35, 7)                      # loose rubble on top of all
    on = (r3.random(m3) < 0.09).astype(F32)[c3] * ss(0.004, 0.012, g3)
    H = H + on * (0.035 + h3)
    pale = np.array([(0.77, 0.72, 0.625), (0.72, 0.67, 0.58), (0.80, 0.755, 0.665)], F32)
    dull = np.array([(0.66, 0.605, 0.515), (0.70, 0.645, 0.55), (0.60, 0.55, 0.465), (0.62, 0.49, 0.41)], F32)
    pick = lambda r, m, cid, table, p: (table[r.choice(len(table), m, p=p)] * r.uniform(0.92, 1.06, (m, 1)).astype(F32))[cid]
    A = mix(pick(r2, m2, c2, dull, (.4, .3, .22, .08)), pick(r1, m1, c1, dull, (.4, .32, .23, .05)), big)
    A = mix(A, pick(rng, n, bid, pale, (.45, .3, .25)), there)
    A = mix(A, col((0.735, 0.68, 0.585)) * (1 + 0.035 * fn(rng, 40, 300, 0.6))[..., None], fill * 0.85)
    A = mix(A, pick(r3, m3, c3, np.concatenate([pale, dull]), (.2, .2, .15, .15, .12, .08, .10)), on)
    A = A * (1 + 0.05 * fn(rng, 40, 400, 0.6))[..., None]
    high = np.maximum.reduce([np.roll(H, (k, int(0.6 * k)), (0, 1)) - 0.9 * k * PXM * q for k in (4, 8, 14, 22, 34)])
    A = A * (1 - 0.30 * ss(0.0, 0.06, high - H))[..., None]            # what stands higher throws a shadow, deep places are dark
    A = A * (0.74 + 0.26 * ss(-0.22, 0.02, H))[..., None]
    return A, 0.8 + 0 * H, H * 0.42 / q, 0.93 + 0 * H, None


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


OLD = HERE.parents[3] / 'Saved' / 'Paris' / 'haussmann' / 'textures'


PALE = 0.57                                                       # what is left of the old saturation of the limestone: pale grey cream, not ochre


def as_before(A, name, m, path=None, like=None, gain=1.0, stone=None):
    """The owner likes the map: every band keeps the mean brightness of the first pictures; stone gives up a third of its yellow."""
    lin = lambda a: np.where(a <= 0.04045, a / 12.92, ((np.maximum(a, 0.04) + 0.055) / 1.055) ** 2.4)
    old = np.asarray(Image.open(path or OLD / ('T_ParisRuin_%s_D.png' % name)).convert('RGB'), F32)[m if like is None else like] / 255
    want = lin(old).mean(0) * gain
    if stone if stone is not None else (like is not None or m[N // 8, 0]):                      # the ashlar band
        grey = float(want @ np.array([0.2126, 0.7152, 0.0722]))
        want = grey + PALE * (want - grey)
    k = want / lin(np.clip(A[m], 0, 1)).mean(0)
    A = np.clip(A, 0, 1)
    out = lin(A) * k
    return np.clip(np.where(out <= 0.0031308, out * 12.92, 1.055 * np.maximum(out, 0.003) ** (1 / 2.4) - 0.055), 0, 1).astype(F32)


def build():
    rng = np.random.default_rng(1871)
    out = {k: np.zeros((N, N, 3) if k in ('face', 'core', 'fn', 'cn') else (N, N), F32)
           for k in ('face', 'core', 'fn', 'cn', 'chip', 'cav', 'fr', 'cr', 'fa', 'ca')}
    out['fn'][..., 2] = out['cn'][..., 2] = 1
    for name, whole, broken in (('ashlar', ashlar, rubble_stone), ('zinc', zinc, boards), ('room', room, brick),
                                ('wood', wood, lambda r: bare(r, (0.40, 0.34, 0.265), 0.16, 8.0, 0.85)),
                                ('iron', iron, wall_top)):
        m = G.band_mask(name)
        A, chip, H, rough, plane = whole(rng)
        A = as_before(A, 'Face', m, gain=0.77 if name == 'ashlar' else 1.0)       # the relief needs headroom: pale stone burnt out in the map's sun
        out['face'][m], out['fn'][m], out['fr'][m], out['fa'][m] = A[m], slopes(H, plane)[m], rough[m], cavity(H)[m]
        flat = chip[m]                                    # equalised per band: vertex G means the same share everywhere
        eq = np.empty(flat.size, F32)
        eq[np.argsort(flat, kind='stable')] = np.linspace(0, 1, flat.size, dtype=F32)
        out['chip'][m] = eq
        A, cav, H, rough, plane = broken(rng)
        A = as_before(A, 'Core', m, gain=0.80 if name == 'ashlar' else 1.0) if name != 'iron' else as_before(A, 'Core', m, like=G.band_mask('ashlar'), gain=0.90)       # wall tops: fresh breaks are a little lighter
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
    n = n * 0.5 + 0.5
    save('T_ParisRelief_Grain_N', n)
    # preview: old colour, then the new surfaces lit from the upper left
    old = np.asarray(Image.open(HERE.parents[3] / 'Saved/Paris/haussmann/textures/T_ParisRuin_Face_D.png').convert('RGB'), F32) / 255
    L = np.array([-0.45, -0.65, 0.6], F32)
    L /= np.linalg.norm(L)

    def lit(a, nn, c):
        return a * (0.25 + 1.1 * np.clip(nn @ L, 0, 1))[..., None] * (0.45 + 0.55 * c)[..., None]
    prev = np.concatenate([old, lit(o['face'], o['fn'], o['fa']), lit(o['core'], o['cn'], o['ca'])], 1)
    Image.fromarray(T.to_u8(prev)).resize((3072, 1024), Image.BOX).save(OUT / 'preview.png')
