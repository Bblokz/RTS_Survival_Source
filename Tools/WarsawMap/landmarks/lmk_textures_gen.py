"""Landmark textures for instances of M_ParisRuin (2048 x 4096, layout lmk_atlas.py).   python lmk_textures_gen.py [preview]

Writes Saved/Warsaw/landmarks/textures/: T_WAR_Lmk_Face_D (RGB the surface as it was left, A order in which it falls off) and
T_WAR_Lmk_Core_D (RGB what shows underneath, A cavity). Colours are final, the instances do not tint. Stains are large and soft, and run
down the wall; nothing here is a two-tone patch. The numpy toolkit is the Berlin kit's (imported, never changed).
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parents[1] / 'BerlinMap' / 'ruinkit'))
import ruin_textures_gen as T  # noqa: E402
import lmk_atlas as AT  # noqa: E402

N, F32, ss = T.N, T.F32, T.smoothstep
PXM = AT.U_TILE / N
OUT = HERE.parents[3] / 'Saved' / 'Warsaw' / 'landmarks' / 'textures'
col = lambda c: np.array(c, F32)
DOWN = np.pi / 2


def mix(a, b, m):
    m = m[..., None]
    return a * (1 - m) + b * m


class Band:
    """Rows of one band: f = metres of building above its lower border, x = metres along it; fn = noise cut to these rows."""

    def __init__(self, name, seed):
        self.v0, self.v1, self.s = AT.BANDS[name]
        self.r0, self.r1 = int(round((AT.V_TILE - self.v1) / PXM)), int(round((AT.V_TILE - self.v0) / PXM))
        self.h = self.r1 - self.r0
        self.rng = np.random.default_rng(seed)
        self.per = AT.period(name)
        up = (np.arange(self.h, 0, -1, dtype=F32) - 0.5) * PXM - AT.PAD
        self.f = np.repeat(np.clip(up * self.s, 0, self.per)[:, None], N, 1)
        self.x = np.repeat(((np.arange(N, dtype=F32) + 0.5) * PXM * self.s)[None, :], self.h, 0)
        self.w = AT.U_TILE * self.s

    def fn(self, a, b, *k, **kw):
        """Noise from a to b cycles per 16 m of building."""
        return T.fnoise(self.rng, max(a * self.s, 1), b * self.s, *k, **kw)[:self.h]

    def plain(self, c):
        return np.broadcast_to(col(c), (self.h, N, 3)).copy()

    def runs(self, a=6, b=80, k=5.0):
        """Water marks that run down the wall, 0..1.6, mostly nothing."""
        q = 0.75 * self.fn(a * 0.6, b, 1.5, aniso=k, angle=DOWN) + 0.45 * self.fn(2, 14, 1.3)          # they come in groups
        return np.clip(q - 0.35, 0, 1.4)

    def stain(self, a=1.2, b=70, k=1.55):
        """Large soft stain with ragged detail of every size, about -2..2: never spots of one size."""
        return self.fn(a, b, k)


def masonry(b, ch, ln, palette, probs, joint, jw, jitter=0.12, jag=0.003):
    """Regular courses of blocks: colour per block, joints, height."""
    r = (b.f / ch).astype(np.int32)
    vy = b.f - r * ch
    k = max(1, int(round(b.w / ln)))
    ln = b.w / k
    off = np.where(r % 2 == 1, ln / 2, 0.0)
    xs = np.mod(b.x + off, b.w)
    i = np.minimum((xs / ln).astype(np.int32), k - 1)
    ux = xs - i * ln
    rows = int(r.max()) + 1
    pal = np.array(palette, F32)
    c = pal[b.rng.choice(len(pal), rows * k, p=probs)] * b.rng.uniform(1 - jitter, 1 + jitter, (rows * k, 1)).astype(F32)
    d = np.minimum(np.minimum(vy, ch - vy), np.minimum(ux, ln - ux)) + jag * b.fn(60, 700, 0.4)
    j = 1 - ss(jw * 0.45, jw, d)
    return mix(c[r * k + i], col(joint), j), j, d, r * k + i, rows * k


RED = ([(0.560, 0.300, 0.205), (0.500, 0.255, 0.180), (0.610, 0.350, 0.235), (0.400, 0.215, 0.165), (0.545, 0.365, 0.275)], (.34, .26, .20, .11, .09))
DULL = ([(0.430, 0.310, 0.255), (0.385, 0.270, 0.230), (0.470, 0.350, 0.285), (0.320, 0.245, 0.220), (0.440, 0.375, 0.325)], (.34, .26, .18, .12, .10))


def weathered(A, sat=0.82, light=0.87):
    """Thirty-two winters of coal smoke and dust: greyer and darker than fresh brick."""
    grey = (A @ col((0.30, 0.59, 0.11)))[..., None]
    return (grey + (A - grey) * sat) * light * col((1.01, 1.0, 0.97))


def aged(b, A, light, sat=0.80, drip=0.0, foot=0.0, crust=0.30):
    """Pale stone after thirty years beside coal stoves: darker and greyer all over, black crust in large soft fields.
    drip = metres of soot and water stain that hang down from the upper border of the band (a ledge there), foot = metres of dirt above the lower one."""
    A = weathered(A, sat, light)
    A = A * (1 - crust * ss(0.1, 1.9, b.stain(1.6, 110, 1.45)))[..., None]
    if drip:
        tongue = np.clip(0.55 + 0.34 * b.fn(2, 16, 1.0) + 0.42 * b.fn(6, 90, 1.2, aniso=7.0, angle=DOWN), 0.08, 2.2) * drip
        t = np.clip((b.per - b.f) / tongue, 0, 1)
        A = A * (1 - 0.50 * (1 - t) ** 1.3)[..., None]
        A = mix(A, col((0.30, 0.285, 0.225)), 0.35 * (1 - t) * ss(0.3, 1.8, b.fn(4, 60, 1.0, aniso=4.0, angle=DOWN)))      # moss-grey where water runs
    if foot:
        t = np.clip(b.f / (foot * np.clip(0.75 + 0.45 * b.fn(3, 50, 1.2), 0.15, 2.0)), 0, 1)
        A = mix(A, col((0.285, 0.245, 0.195)), 0.62 * (1 - t) ** 1.2)
    return A


def brick(b, pal=RED, lime=0.35, light=1.0):
    A, j, _, _, _ = masonry(b, b.per / round(b.per / 0.0825), 0.27, *pal, (0.455, 0.405, 0.345), 0.017)
    A = A * (1 + 0.05 * b.fn(40, 500, 0.5))[..., None]
    A = mix(A, col((0.625, 0.575, 0.500)), lime * ss(0.5, 2.0, b.fn(3, 60, 0.9)))            # lime that stuck to the brick
    A = mix(A, col((0.470, 0.420, 0.355)), 0.24 * ss(-0.4, 2.0, b.stain(1.2, 90, 1.4)))        # dust that settled in the wall
    A = A * (1 - 0.20 * np.clip(b.stain(), -0.6, 1.8))[..., None] * (1 - 0.32 * b.runs())[..., None]
    return weathered(A) * light if pal is RED else A * light, 0.9 - 0.6 * j


def castle_plaster(b):
    A = b.plain((0.725, 0.665, 0.565)) * (1 + 0.05 * b.fn(2, 14) + 0.035 * b.fn(20, 200) + 0.02 * b.fn(200, 900, 0.3))[..., None]
    A = mix(A, col((0.775, 0.745, 0.680)), 0.45 * ss(0.0, 1.8, b.fn(3, 26)))
    A = A * (1 - 0.30 * b.runs()[..., None] * col((0.92, 1.0, 1.08)))
    A = A * (1 - 0.14 * np.clip(b.stain(), 0, 2))[..., None]
    crack = 1 - ss(0.0, 0.05, np.abs(b.fn(4, 30, 1.1)))
    A = A * (1 - 0.18 * crack * ss(0.2, 1.2, b.fn(3, 14)))[..., None]
    return aged(b, A, 0.80, 0.85, crust=0.22), 1.0 * b.fn(2, 14, 1.2) + 0.35 * b.fn(14, 120, 0.9) + 0.12 * b.fn(120, 800, 0.5) - 0.3 * crack


def ashlar(b, warm=1.0):
    """Sandstone blocks 0.46 m high: block to block shades, black rain runs, pale washed areas."""
    A, j, d, _, _ = masonry(b, AT.period('ashlar') / 13, 1.0, [(0.700, 0.652, 0.565), (0.672, 0.618, 0.528), (0.730, 0.690, 0.610), (0.650, 0.602, 0.522)], (.35, .28, .22, .15),
                            (0.335, 0.300, 0.250), 0.022, 0.05)
    A = A * (1 + 0.03 * b.fn(2, 12) + 0.03 * b.fn(40, 400, 0.6) + 0.02 * b.fn(300, 900, 0.3))[..., None]
    A = mix(A, col((0.60, 0.47, 0.33)), 0.22 * ss(0.4, 2.0, b.fn(3, 30, 1.0, aniso=1.6)))       # iron in the stone
    A = A * (1 - 0.34 * b.runs(5, 60, 4.5)[..., None] * col((0.94, 1.0, 1.05)))
    A = A * (1 - 0.16 * np.clip(b.stain(), 0, 2))[..., None]
    A = mix(A, A * 1.12, (1 - ss(0.02, 0.05, d)) * (1 - j) * 0.5)
    return aged(b, A, 0.79, drip=1.5, foot=0.9), 1.0 * b.fn(2, 16, 1.1) + 0.4 * b.fn(16, 150, 0.8) + 0.12 * b.fn(150, 800, 0.4) - 0.5 * j


def ashlar_core(b):
    """Face of the stone gone: rough, warmer, the courses still there."""
    A, j, _, _, _ = masonry(b, b.per / max(1, round(b.per / 0.46)), 0.62, [(0.540, 0.450, 0.350), (0.490, 0.405, 0.315), (0.575, 0.490, 0.390)], (.4, .3, .3), (0.300, 0.250, 0.200), 0.045, 0.06, 0.012)
    A = A * (1 + 0.09 * b.stain() + 0.09 * b.fn(60, 600, 0.6))[..., None]
    return aged(b, A * (1 - 0.18 * b.runs())[..., None], 0.86, 0.85, drip=1.2, foot=0.8, crust=0.18), np.full((b.h, N), 0.8, F32)


def concrete(b, tone=(0.505, 0.490, 0.455)):
    """Shuttered concrete: board marks, day joints, long rust runs from the bars, pale lime bloom, dark damp feet."""
    board, panel = b.per / 36, b.per / 3
    r = (b.f / board).astype(np.int32)
    vy = np.minimum(b.f - r * board, board - (b.f - r * board))
    tr = b.rng.uniform(0.95, 1.05, 80).astype(F32)[r]
    A = b.plain(tone) * (tr * (1 + 0.045 * b.fn(2, 12) + 0.035 * b.fn(20, 160) + 0.03 * b.fn(200, 900, 0.3)))[..., None]
    A = A * (1 - 0.14 * (1 - ss(0.004, 0.014, vy + 0.004 * b.fn(20, 200))))[..., None]
    q = np.mod(b.f, panel)
    A = A * (1 - 0.30 * (1 - ss(0.010, 0.026, np.minimum(q, panel - q))))[..., None]
    A = mix(A, col((0.640, 0.625, 0.585)), 0.38 * ss(0.5, 2.0, b.fn(3, 30, 1.0, aniso=2.2, angle=DOWN)))
    A = A * (1 - 0.30 * b.runs(5, 60, 5.0))[..., None] * (1 - 0.15 * np.clip(b.stain(), 0, 2))[..., None]
    A = mix(A, col((0.430, 0.270, 0.165)), 0.55 * ss(0.95, 2.2, b.fn(7, 90, 1.0, aniso=6.0, angle=DOWN)))
    return aged(b, A, 0.90, 0.95, crust=0.15), 1.0 * b.fn(2, 16, 1.1) + 0.45 * b.fn(16, 160, 0.8) + 0.15 * b.fn(160, 800, 0.4)


def gravel(b, bars=True, dark=1.0):
    """Broken concrete: grit and pebbles, rusty bars in both directions."""
    A = b.plain((0.455, 0.430, 0.390)) * (1 + 0.12 * b.fn(120, 700, 0.3) + 0.09 * b.fn(8, 90))[..., None]
    A = mix(A, col((0.600, 0.575, 0.530)), 0.6 * ss(1.0, 1.7, b.fn(90, 300, 0.2)))
    A = A * (1 - 0.35 * ss(0.8, 1.8, b.fn(60, 300, 0.4)))[..., None]
    if bars:
        wob, patch = 0.050 * b.fn(3, 30), b.fn(2, 12)
        for q, step in ((b.x, 0.64), (b.f, 0.41)):
            m = np.mod(q + wob, step)
            d = np.minimum(m, step - m)
            A = mix(A, A * 0.55, (1 - ss(0.018, 0.05, d)) * 0.6 * ss(0.1, 0.8, patch))
            A = mix(A, col((0.330, 0.180, 0.105)), (1 - ss(0.009, 0.017, d)) * ss(0.1, 0.8, patch))
    A = mix(A, col((0.420, 0.285, 0.190)), 0.35 * ss(0.4, 1.8, b.fn(5, 50)))
    return A * dark, np.full((b.h, N), 0.8, F32)


def grey_render(b):
    A = b.plain((0.560, 0.535, 0.490)) * (1 + 0.05 * b.fn(2, 14) + 0.04 * b.fn(20, 200) + 0.02 * b.fn(200, 900, 0.3))[..., None]
    f1 = np.minimum(np.mod(b.x, 1.6), 1.6 - np.mod(b.x, 1.6))                                  # joints of the facing slabs
    A = A * (1 - 0.25 * (1 - ss(0.008, 0.022, f1)))[..., None]
    A = A * (1 - 0.34 * b.runs(5, 70, 4.5))[..., None] * (1 - 0.15 * np.clip(b.stain(), 0, 2))[..., None]
    A = mix(A, col((0.420, 0.265, 0.170)), 0.45 * ss(1.0, 2.2, b.fn(7, 80, 1.0, aniso=6.0, angle=DOWN)))
    return aged(b, A, 0.86, 0.95, crust=0.18), 1.0 * b.fn(2, 14, 1.2) + 0.4 * b.fn(14, 130, 0.9) + 0.12 * b.fn(130, 800, 0.5)


def trim(b):
    """Sandstone mouldings: joints across every 1.15 m, edges knocked off, soot in long smears."""
    k = 14
    ln = b.w / k
    i = np.minimum((b.x / ln).astype(np.int32), k - 1)
    ux = b.x - i * ln
    A = b.plain((0.700, 0.646, 0.550)) * (b.rng.uniform(0.90, 1.08, k).astype(F32)[i] * (1 + 0.04 * b.fn(3, 30) + 0.05 * b.fn(40, 500, 0.5)))[..., None]
    A = mix(A, col((0.600, 0.480, 0.345)), 0.25 * ss(0.4, 1.9, b.fn(3, 30)))
    A = A * (1 - 0.22 * np.clip(b.stain(2, 90), 0, 1.7))[..., None]
    j = 1 - ss(0.010, 0.024, np.minimum(ux, ln - ux) + 0.004 * b.fn(60, 400))
    A = mix(A, A * 0.62, j)
    return aged(b, A, 0.72, crust=0.40), b.fn(4, 40) + 0.4 * b.fn(40, 400, 0.6)


def broken_top(b):
    """A brick wall torn off, from above: whole and half bricks lying in rough rows, lime mortar between, some gone."""
    warp = 0.022 * b.fn(5, 40)
    b2 = Band.__new__(Band)
    b2.__dict__.update(b.__dict__)
    b2.f = np.clip(b.f + warp, 0, b.per)
    A, j, _, idx, n = masonry(b2, b.per / 9, 0.27, *RED, (0.520, 0.475, 0.405), 0.034, 0.16, 0.006)
    gone = b.rng.random(n)[idx] < 0.13
    A = np.where((gone & (j < 0.6))[..., None], b.plain((0.330, 0.255, 0.200)) * (1 + 0.15 * b.fn(60, 500))[..., None], A)
    A = mix(A, col((0.520, 0.470, 0.400)), 0.50 * ss(0.2, 1.7, b.fn(6, 60)))
    lit = b.rng.uniform(0.86, 1.12, n).astype(F32)[idx]
    A = A * (1 + (lit - 1) * (1 - j))[..., None] * (1 - 0.12 * np.clip(b.stain(), -1, 1.7))[..., None]
    return weathered(A, 0.80, 0.86), np.full((b.h, N), 0.8, F32)


def iron(b, rusty):
    A = b.plain((0.300, 0.175, 0.110) if rusty else (0.225, 0.165, 0.130)) * (1 + 0.13 * b.fn(8, 90) + 0.10 * b.fn(90, 700, 0.5))[..., None]
    A = mix(A, col((0.430, 0.240, 0.130)), (0.55 if rusty else 0.40) * ss(0.2, 1.7, b.fn(6, 120)))
    A = mix(A, col((0.125, 0.100, 0.088)), 0.45 * ss(0.5, 1.8, b.fn(5, 60)))
    return A, b.fn(8, 200)


def bronze(b, bare):
    A = b.plain((0.215, 0.185, 0.130) if bare else (0.225, 0.225, 0.180)) * (1 + 0.10 * b.fn(20, 400))[..., None]
    A = mix(A, col((0.330, 0.420, 0.355)), (0.2 if bare else 0.5) * ss(0.4, 1.8, b.fn(6, 80)))
    return A, b.fn(8, 200)


def wood(b, bare):
    A = b.plain((0.265, 0.215, 0.170) if bare else (0.170, 0.142, 0.118)) * (1 + 0.16 * b.fn(20, 900, 0.6, aniso=8.0))[..., None]
    return mix(A, col((0.070, 0.062, 0.057)), 0.5 * ss(-0.2, 2.0, b.stain(2, 90))), b.fn(8, 200)


def sheet(b, bare):
    """Roof sheets 0.9 m wide with standing seams; rust runs from the seams down."""
    k = int(round(b.w / 0.9))
    ln = b.w / k
    i = np.minimum((b.x / ln).astype(np.int32), k - 1)
    ux = np.minimum(b.x - i * ln, ln - (b.x - i * ln))
    tone = b.rng.uniform(0.82, 1.14, k).astype(F32)[i]
    A = b.plain((0.375, 0.225, 0.140) if bare else (0.325, 0.305, 0.280)) * (tone * (1 + 0.06 * b.fn(3, 30) + 0.05 * b.fn(100, 900, 0.4)))[..., None]
    rust = ss(0.0, 1.8, b.fn(4, 70, 0.9, aniso=5.0, angle=DOWN) + 0.5 * (1 - ss(0.0, 0.25, ux)))
    A = mix(A, col((0.395, 0.250, 0.165)), (0.35 if bare else 0.50) * rust)
    A = A * (1 - 0.25 * np.clip(b.stain(), 0, 2))[..., None]
    A = mix(A, A * 1.25, (1 - ss(0.014, 0.034, ux)) * 0.7)
    A = mix(A, A * 0.50, ss(0.034, 0.05, ux) * (1 - ss(0.06, 0.10, ux)))
    return A, 1.0 * b.rng.uniform(-0.5, 0.5, k).astype(F32)[i] + 0.8 * b.fn(4, 30) + 0.3 * b.fn(30, 300)


def glass(b, bare):
    A = b.plain((0.130, 0.140, 0.135)) * (1 + 0.12 * b.fn(4, 40))[..., None]
    A = mix(A, col((0.420, 0.395, 0.340)), 0.7 * ss(-0.4, 2.0, b.stain(2, 90)))
    m = np.minimum(np.mod(b.x, 0.6), 0.6 - np.mod(b.x, 0.6))
    return mix(A, col((0.240, 0.150, 0.100)), 1 - ss(0.02, 0.035, m)), b.fn(6, 100)


def tar(b, bare):
    """Flat roof: strips of tar felt, grey with dust, rings where puddles dried, rust and moss-brown silt; bare = the concrete under it."""
    if bare:
        A = b.plain((0.480, 0.455, 0.415)) * (1 + 0.06 * b.fn(3, 30) + 0.08 * b.fn(60, 500, 0.5))[..., None]
        return A * (1 - 0.25 * np.clip(b.stain(), 0, 2))[..., None], np.full((b.h, N), 0.8, F32)
    A = b.plain((0.262, 0.250, 0.234)) * (1 + 0.07 * b.fn(3, 20) + 0.05 * b.fn(100, 900, 0.4))[..., None]
    lap = np.mod(b.f + 0.03 * b.fn(2, 14), 1.0)
    A = A * (1 - 0.35 * (1 - ss(0.02, 0.05, lap)))[..., None] * (1 + 0.12 * (1 - ss(0.05, 0.16, np.abs(lap - 0.12))))[..., None]
    A = mix(A, col((0.440, 0.405, 0.350)), 0.62 * ss(-0.6, 2.0, b.stain(1.2, 90, 1.4)))                # dust and grit
    p = b.fn(0.8, 40, 1.9)                                                                      # puddles: dark silt inside, a pale rim
    A = mix(A, col((0.205, 0.180, 0.150)), 0.42 * ss(0.6, 1.5, p))
    A = mix(A, col((0.540, 0.505, 0.445)), 0.26 * np.exp(-((p - 0.75) / 0.22) ** 2))
    A = mix(A, col((0.420, 0.265, 0.160)), 0.40 * ss(0.9, 2.2, b.fn(4, 50, 1.0, aniso=3.0, angle=DOWN)))
    return A, 1.0 * b.fn(2, 14, 1.2) + 0.35 * b.fn(20, 200, 0.8)


def slab(b, bare):
    if bare:
        return gravel(b, dark=0.95)
    A = b.plain((0.415, 0.390, 0.350)) * (1 + 0.06 * b.fn(3, 24) + 0.07 * b.fn(60, 700, 0.5))[..., None]
    A = mix(A, col((0.240, 0.215, 0.190)), 0.50 * ss(-0.2, 2.2, b.stain(1.2, 90, 1.4)))                   # ash
    A = mix(A, col((0.520, 0.470, 0.395)), 0.42 * ss(-0.1, 2.1, b.stain(1.2, 90, 1.4)))                   # dust
    crack = 1 - ss(0.0, 0.05, np.abs(b.fn(3, 20, 1.1)))
    return A * (1 - 0.35 * crack * ss(0.0, 1.0, b.fn(2, 10)))[..., None], 1.0 * b.fn(2, 14, 1.2) + 0.35 * b.fn(20, 200, 0.8)


def paving(b, bare):
    """Court of the castle: worn granite setts in rows, dry earth and dead grass in the joints, drifts of brick dust."""
    earth = b.plain((0.350, 0.290, 0.220)) * (1 + 0.10 * b.fn(20, 400, 0.6))[..., None]
    earth = mix(earth, col((0.470, 0.385, 0.290)), 0.5 * ss(0.0, 1.6, b.fn(3, 40)))
    if bare:
        return earth, np.full((b.h, N), 0.8, F32)
    A, j, _, _, _ = masonry(b, b.per / 12, 0.42, [(0.440, 0.420, 0.390), (0.390, 0.372, 0.350), (0.490, 0.462, 0.420), (0.430, 0.370, 0.320)], (.38, .28, .22, .12), (0.235, 0.200, 0.155), 0.050, 0.08, 0.010)
    A = A * (1 + 0.05 * b.fn(100, 700, 0.5))[..., None] * (1 - 0.16 * np.clip(b.stain(), -1, 1.7))[..., None]
    A = mix(A, earth, 0.72 * ss(-0.1, 1.8, b.stain(1.2, 90, 1.4)))
    return A, 1.0 * b.fn(2, 14, 1.2) + 0.35 * b.fn(20, 200, 0.8) - 0.4 * j


MAKE = {'brickwall': (castle_plaster, brick), 'ashlar': (ashlar, ashlar_core), 'concrete': (concrete, gravel), 'fill': (grey_render, lambda b: brick(b, DULL, 0.25, 0.95)),
        'trim': (trim, ashlar_core), 'top': (broken_top, broken_top), 'ctop': (lambda b: gravel(b, True, 0.95), gravel),
        'iron': (lambda b: iron(b, False), lambda b: iron(b, True)), 'bronze': (lambda b: bronze(b, False), lambda b: bronze(b, True)),
        'wood': (lambda b: wood(b, False), lambda b: wood(b, True)), 'sheet': (lambda b: sheet(b, False), lambda b: sheet(b, True)),
        'glass': (lambda b: glass(b, False), lambda b: glass(b, True)), 'tar': (lambda b: tar(b, False), lambda b: tar(b, True)),
        'slab': (lambda b: slab(b, False), lambda b: slab(b, True)), 'paving': (lambda b: paving(b, False), lambda b: paving(b, True))}


def build():
    H = int(AT.V_TILE / PXM)
    face, core = np.full((H, N, 4), 0.4, F32), np.full((H, N, 4), 0.4, F32)
    for q, (name, (whole, broken)) in enumerate(MAKE.items()):
        b = Band(name, 1944 + 17 * q)
        A, h = whole(b)
        C, cav = broken(Band(name, 1976 + 17 * q))
        order = np.empty(h.size, F32)                    # equalised per band: vertex G is the share that has fallen off
        order[np.argsort(h, axis=None, kind='stable')] = np.linspace(0, 1, h.size, dtype=F32)
        face[b.r0:b.r1], core[b.r0:b.r1] = np.dstack([A, order.reshape(h.shape)]), np.dstack([C, cav])
        print('%-10s rows %4d-%4d  face %s core %s' % (name, b.r0, b.r1, A.reshape(-1, 3).mean(0).round(3), C.reshape(-1, 3).mean(0).round(3)), flush=True)
    return np.clip(face, 0, 1), np.clip(core, 0, 1)


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    F, C = build()
    for n, A in (('T_WAR_Lmk_Face_D', F), ('T_WAR_Lmk_Core_D', C)):
        Image.fromarray(np.concatenate([T.to_u8(A[..., :3]), T.to_u8(A[..., 3], 1)[..., None]], -1), 'RGBA').save(OUT / (n + '.png'))
    half = np.concatenate([F[..., :3], C[..., :3]], 1)
    Image.fromarray(T.to_u8(half)).resize((1400, 1400), Image.BOX).save(OUT / 'preview.png')
