"""Workshop textures of Ger_Velbert: base colour, normal (DirectX), ORM. Height first, colour follows the relief.

    python tex_gen.py [set ...]      writes V:/RR_Velbert/workshop/tex/T_VEL_WS_<Set>_{BC,N,ORM}.png and sets.json for pbr_gate.py

Tiles repeat both ways. Lane sheets (Timber, Metal) repeat along U only; LANES holds their rows (vel_lib.py reads it).
"""
import json
import subprocess
import sys

import numpy as np
from PIL import Image
from scipy import ndimage as nd

OUT = "V:/RR_Velbert/workshop/tex/"
# name: (first row, last row, metres along U for one repeat, metres across the lane) in shares of the height
LANES = {
    "Timber": {"tar": (0, .125), "grey": (.125, .25), "boards_old": (.25, .5), "boards_new": (.5, .75), "green": (.75, .875), "char": (.875, 1.0)},
    "Metal": {"tin_rust": (0, .25), "tin_grey": (.25, .5), "plate_paint": (.5, .625), "plate_primer": (.625, .75), "bare": (.75, .8125), "cast": (.8125, .875), "tank": (.875, 1.0)},
}


# ------------------------------------------------------------------ tools
def rng(seed):
    return np.random.default_rng(seed)


def fbm(n, freq, seed, octaves=5, gain=0.5, stretch=(1, 1), h=None):
    """Periodic noise 0..1 (mean .5). freq = cells per tile; stretch multiplies the cells in y, x."""
    h = h or n
    out, amp, total = np.zeros((h, n)), 1.0, 0.0
    r = rng(seed)
    for _ in range(octaves):
        fy, fx = max(1, int(round(freq * stretch[0]))), max(1, int(round(freq * stretch[1])))
        if total and (fy > h // 2 or fx > n // 2):
            break
        fy, fx = min(fy, h), min(fx, n)
        grid = r.random((fy, fx))
        out += amp * np.clip(zoomp(grid, h, n), 0, 1)
        total += amp
        amp *= gain
        freq *= 2
    out = out / total
    return np.clip((out - out.mean()) / (out.std() * 5.2 + 1e-9) + 0.5, 0, 1)


def zoomp(grid, h, n):
    """Periodic cubic enlargement."""
    fy, fx = grid.shape
    y, x = (np.arange(h) + .5) * fy / h - .5, (np.arange(n) + .5) * fx / n - .5
    p = 4
    g = np.pad(grid, p, mode="wrap")
    yy, xx = np.meshgrid(y + p, x + p, indexing="ij")
    return nd.map_coordinates(g, [yy, xx], order=3, mode="nearest")


def blur(a, s):
    return nd.gaussian_filter(a, s, mode="wrap")


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, k):
    k = np.asarray(k)
    if np.ndim(a) == 3 or np.ndim(b) == 3 or np.shape(a) == (3,) or np.shape(b) == (3,):
        k = k[..., None]
    return a * (1 - k) + b * k


def rgb(*c):
    return np.array(c, float) / 255


def warp(a, dy, dx):
    h, w = a.shape[:2]
    yy, xx = np.meshgrid(np.arange(h), np.arange(w), indexing="ij")
    if a.ndim == 2:
        return nd.map_coordinates(a, [yy + dy, xx + dx], order=1, mode="grid-wrap")
    return np.stack([nd.map_coordinates(a[..., i], [yy + dy, xx + dx], order=1, mode="grid-wrap") for i in range(a.shape[2])], -1)


def pick(ids, palette, weights, seed, spread=0.10):
    """A colour per id from the palette, each a bit off."""
    r, m = rng(seed), int(ids.max()) + 1
    pal = np.array(palette, float) / 255
    k = r.choice(len(pal), m, p=np.array(weights, float) / sum(weights))
    c = pal[k] * (1 + r.normal(0, spread, (m, 1))) * (1 + r.normal(0, spread * .25, (m, 3)))
    return np.clip(c, 0, 1)[ids]


def per(ids, seed, lo=0.0, hi=1.0):
    return rng(seed).uniform(lo, hi, int(ids.max()) + 1)[ids]


def edge_distance(ids):
    """Distance in pixels to the border of the own cell (periodic)."""
    p = 40
    g = np.pad(ids, p, mode="wrap")
    b = np.zeros(g.shape, bool)
    b[:-1] |= g[:-1] != g[1:]
    b[1:] |= g[:-1] != g[1:]
    b[:, :-1] |= g[:, :-1] != g[:, 1:]
    b[:, 1:] |= g[:, :-1] != g[:, 1:]
    d = nd.distance_transform_edt(~b)
    return d[p:-p, p:-p]


def write(name, bc, height_cm, px_cm, rough, metal, ao=None, size=1024, alpha=None, strength=1.0, metal_set=False, extra_n=None):
    """height in cm, px_cm = centimetres of one pixel."""
    gx = (np.roll(height_cm, -1, 1) - np.roll(height_cm, 1, 1)) / (2 * px_cm) * strength
    gy = (np.roll(height_cm, -1, 0) - np.roll(height_cm, 1, 0)) / (2 * px_cm) * strength
    n = np.stack([-gx, -gy, np.ones_like(gx)], -1)                             # DirectX: green looks down the picture
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    if ao is None:
        ao = np.clip(1 - np.clip(blur(height_cm, 6) - height_cm, 0, None) / (0.55 * height_cm.std() + 0.3) * 0.55, 0.25, 1)
    f = bc.shape[1] // size

    def small(a):
        return a if f == 1 else a.reshape(a.shape[0] // f, f, a.shape[1] // f, f, -1).mean((1, 3))
    n = small(n)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    lin = small(np.clip(bc, 0, 1) ** 2.2) ** (1 / 2.2)
    orm = np.concatenate([small(np.clip(a, 0, 1)[..., None]).reshape(lin.shape[0], lin.shape[1], 1) for a in (ao, rough, metal)], -1)

    def save(a, kind):
        Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)).save(OUT + "T_VEL_WS_%s_%s.png" % (name, kind))
    save(lin, "BC")
    if alpha is not None:                                                       # glow mask: its own texture (alpha would mean "empty atlas" to pbr_gate.py)
        save(small(alpha[..., None]).reshape(lin.shape[0], lin.shape[1]), "E")
    save(n * .5 + .5, "N")
    save(orm, "ORM")
    print("%-10s %4d x %4d  colour %s" % (name, lin.shape[1], lin.shape[0], (lin.reshape(-1, 3).mean(0) * 255).astype(int)))


# ------------------------------------------------------------------ masonry
def coursed(n, courses, width, seed, joint=0.0, wob=6.0):
    """Ids of coursed rubble: courses of uneven height, stones of uneven width."""
    r = rng(seed)
    hs = r.uniform(0.7, 1.35, courses)
    ys = np.concatenate([[0], np.cumsum(hs) / hs.sum()]) * n
    yy, xx = np.meshgrid(np.arange(n, dtype=float), np.arange(n, dtype=float), indexing="ij")
    w1, w2 = (fbm(n, 9, seed + 1, 4) - .5) * wob * 4, (fbm(n, 9, seed + 2, 4) - .5) * wob * 4
    yy, xx = (yy + w1) % n, (xx + w2) % n
    row = np.clip(np.searchsorted(ys, yy, side="right") - 1, 0, courses - 1)
    ids, base = np.zeros((n, n), int), 0
    for c in range(courses):
        m = max(3, int(round(n / (width * r.uniform(.8, 1.25)))))
        ws = r.uniform(.55, 1.5, m)
        xs = (np.concatenate([[0], np.cumsum(ws) / ws.sum()]) * n + r.uniform(0, n)) % n
        xs = np.sort(xs[:-1])
        k = np.searchsorted(xs, xx[row == c], side="right") % m
        # some stones are two flat ones
        ids[row == c] = base + k
        base += m
    split = per(ids, seed + 5) < .16
    mid = (ys[row] + ys[row + 1]) / 2
    ids = np.where(split & (yy > mid), ids + base, ids)
    return ids


def moss_mask(n, seed, low, amount):
    """Cushions: only where the area is damp AND the relief is low; broken up at two scales."""
    wet = step(.50, .80, fbm(n, 5, seed, 4))
    spots = .55 * fbm(n, 46, seed + 1, 4, .6) + .45 * fbm(n, 130, seed + 2, 2)
    return step(.60, .74, spots * .72 + .34 * low + .30 * wet - .30 + amount)


def moss_colour(n, seed):
    f = fbm(n, 40, seed, 4)
    return mix(rgb(44, 46, 30), rgb(86, 86, 54), f)


def stone(n=2048):
    px = 600 / n                                                               # 6 m
    ids = coursed(n, 20, n / 12.5, 11)
    d = edge_distance(ids) * px
    face = fbm(n, 26, 21, 6, .6)
    chisel = np.abs(fbm(n, 60, 22, 3, .5, (2.2, .8)) - .5) * 2
    joint = 1.5 + 1.6 * fbm(n, 14, 23, 3)
    body = step(joint * .6, joint + 3.0, d)
    tilt = per(ids, 24, -1.0, 1.0)
    h = body * (2.6 + 1.1 * tilt + 2.6 * (face - .5) + 1.0 * chisel) + (1 - body) * (0.5 * fbm(n, 90, 25, 3))
    bedded = fbm(n, 10, 27, 5, .55, (5, .6))                                   # bedding of the sandstone
    h += body * (bedded - .5) * 1.4
    pal = [(136, 122, 98), (126, 119, 106), (108, 90, 70), (104, 100, 93), (150, 138, 114), (84, 80, 75), (118, 102, 86)]
    bc = pick(ids, pal, [5, 5, 2.2, 4, 3, 2.2, 3], 31, .12)
    bc = bc * (0.72 + .56 * face)[..., None] * (0.86 + .28 * bedded)[..., None]
    rust = step(.62, .80, fbm(n, 12, 33, 4)) * body
    bc = mix(bc, bc * rgb(235, 196, 150) * 1.12, rust * .5)
    mortar = mix(rgb(142, 134, 116), rgb(104, 98, 86), fbm(n, 30, 35, 4))
    bc = mix(mortar, bc, body)
    # a cement repair, soot, moss in the joints
    cem = step(.72, .745, fbm(n, 3, 38, 3) + .10 * (fbm(n, 30, 39, 3) - .5))
    cr = step(.012, .002, np.abs(fbm(n, 9, 401, 5, .6) - .5))
    trow = fbm(n, 22, 402, 4, .55, (.7, 1.8))
    ch = 2.4 + 1.5 * trow + .5 * fbm(n, 120, 41, 2) - 1.2 * cr
    h = mix(h, ch, cem)
    bc = mix(bc, mix(rgb(136, 132, 122), rgb(92, 90, 86), fbm(n, 9, 42, 5)) * (.72 + .5 * trow)[..., None] * (1 - .6 * cr)[..., None], cem * .92)
    soot = step(.52, .86, fbm(n, 4, 43, 5, .55, (.5, 1.6)))
    bc = bc * (1 - .55 * soot)[..., None]
    m = moss_mask(n, 45, (1 - body) * (1 - cem), .0)
    h = h + m * .8 * fbm(n, 90, 46, 2)
    bc = mix(bc, moss_colour(n, 47), m * .85)
    rough = .80 + .14 * (1 - body) + .10 * (face - .5) - .22 * cem * fbm(n, 8, 48, 3) + .06 * m - .16 * soot * body
    write("Stone", bc, h, px, rough, np.zeros((n, n)))


def brick(n=2048):
    px = 480 / n                                                               # 4.8 m: 62 courses of 7.74 cm, bricks 26.1 cm
    rows, cols = 62, 18
    yy, xx = np.meshgrid(np.arange(n, dtype=float), np.arange(n, dtype=float), indexing="ij")
    yy = (yy + (fbm(n, 5, 1, 3) - .5) * 9 + (fbm(n, 60, 2, 2) - .5) * 2.4) % n
    xx = (xx + (fbm(n, 5, 3, 3) - .5) * 9 + (fbm(n, 60, 4, 2) - .5) * 2.4) % n
    ry = yy / n * rows
    row = np.minimum(ry.astype(int), rows - 1)
    header = row % 2 == 1                                                      # block bond: stretchers and headers by turns
    m = np.where(header, cols * 2, cols)
    rx = (xx / n * m + np.where(header, .5, np.where(row % 4 == 0, 0, .5))) % m
    col = rx.astype(int)
    ids = row * cols * 2 + col
    dy = np.minimum(ry % 1, 1 - ry % 1) * 7.74
    dx = np.minimum(rx % 1, 1 - rx % 1) * 480 / m
    d = np.minimum(dy, dx)
    chip = fbm(n, 70, 6, 4)
    body = step(.42, 1.0, d - .7 * (chip - .5))
    face = fbm(n, 120, 7, 4, .6)
    spall = (per(ids, 8) < .07) * step(.35, .55, fbm(n, 60, 9, 3))
    h = body * (1.15 + per(ids, 10, -.18, .22) + .35 * (face - .5)) - spall * .75 * body + (1 - body) * .25 * fbm(n, 160, 12, 2)
    pal = [(128, 72, 55), (114, 62, 48), (142, 86, 66), (100, 56, 47), (82, 50, 45), (152, 106, 80), (68, 53, 50)]
    bc = pick(ids, pal, [6, 6, 4, 4, 2, 2, 2], 13, .11) * (.78 + .44 * face)[..., None]
    bc = mix(bc, rgb(176, 104, 74), spall * .8)
    mortar = mix(rgb(138, 130, 116), rgb(92, 86, 78), fbm(n, 22, 14, 4))
    bc = mix(mortar, bc, body)
    rep = step(.735, .74, fbm(n, 3, 15, 2) + .05 * (per(ids, 16) - .5))          # newer bricks put in where a hole was
    bc = mix(bc, mix(rgb(168, 160, 142), bc * 1.35 + rgb(24, 20, 10), body), rep * .85)
    lime = step(.60, .82, fbm(n, 6, 17, 5, .6, (.6, 1.3))) * (1 - rep)           # lime bloom
    bc = mix(bc, rgb(178, 168, 154), lime * .42 * (.4 + .6 * face))
    soot = step(.45, .85, fbm(n, 4, 18, 5, .55, (.45, 1.7)))
    bc = bc * (1 - .62 * soot)[..., None]
    moss = moss_mask(n, 19, 1 - body, -.05)
    bc = mix(bc, moss_colour(n, 20), moss * .8)
    rough = .74 + .16 * (1 - body) + .20 * (face - .5) + .08 * lime - .20 * soot * body + .10 * moss
    write("Brick", bc, h * 1.25, px, rough, np.zeros((n, n)))


def infill(n=2048):
    """Panels between the timbers: lime wash over clay plaster, gone in places to brick on edge and old wash."""
    px = 400 / n                                                               # 4 m
    rows, cols = 32, 16                                                        # 12.5 cm: brick infill
    yy, xx = np.meshgrid(np.arange(n, dtype=float), np.arange(n, dtype=float), indexing="ij")
    yy, xx = (yy + (fbm(n, 8, 51, 3) - .5) * 14) % n, (xx + (fbm(n, 8, 52, 3) - .5) * 14) % n
    ry = yy / n * rows
    row = np.minimum(ry.astype(int), rows - 1)
    rx = (xx / n * cols + .5 * (row % 2)) % cols
    ids = row * cols + rx.astype(int)
    d = np.minimum(np.minimum(ry % 1, 1 - ry % 1) * 12.5, np.minimum(rx % 1, 1 - rx % 1) * 25)
    b = step(.6, 1.5, d)
    face = fbm(n, 110, 53, 4, .6)
    hb = b * (.9 + per(ids, 54, -.15, .15) + .3 * (face - .5))
    cb = pick(ids, [(142, 84, 62), (120, 70, 54), (158, 104, 76), (96, 66, 54)], [4, 4, 2, 2], 55) * (.8 + .4 * face)[..., None]
    cb = mix(rgb(134, 122, 102), cb, b)
    f = fbm(n, 5, 56, 6, .58)
    gone = step(.60, .612, f)
    thick = 1.0 + 1.2 * (1 - step(.50, .60, f))
    trowel = fbm(n, 14, 57, 4, .5, (1.6, .7))
    crack = step(.0085, .002, np.abs(fbm(n, 7, 58, 6, .62) - .5)) * (1 - gone) * step(.42, .56, fbm(n, 6, 581, 3))
    h = mix(1.4 + thick + .9 * (trowel - .5) + .2 * face, hb, gone) - crack * .7
    wash = mix(rgb(188, 180, 158), rgb(158, 142, 112), step(.35, .7, fbm(n, 6, 59, 5)))
    wash = wash * (.84 + .30 * trowel)[..., None]
    clay = mix(rgb(142, 112, 76), rgb(112, 88, 62), face)
    half = step(.545, .556, f) * (1 - gone)                                    # the wash is off, the clay still holds
    bc = mix(mix(wash, clay, half), cb, gone)
    run = step(.50, .86, fbm(n, 10, 60, 5, .55, (.12, 1.6)))
    bc = mix(bc, bc * rgb(120, 104, 84), run * .8)
    soot = step(.46, .9, fbm(n, 3, 61, 5))
    bc = bc * (1 - .55 * soot)[..., None]
    moss = moss_mask(n, 62, .3 + .4 * gone, -.06)
    bc = mix(bc, moss_colour(n, 63), moss * .6)
    bc = mix(bc, rgb(48, 42, 36), crack * .8)
    rough = .86 + .16 * (face - .5) - .28 * run * (1 - gone) - .10 * half + .05 * gone
    write("Infill", bc, h * 1.15, px, rough, np.zeros((n, n)))


# ------------------------------------------------------------------ roofs
def scales(n, rows, cols, seed, slant=0.0, roundness=.45, overlap=1.5):
    """Overlapping tiles seen from above, upper rows lie on... the lower edge of each row is free. Returns ids, height 0..1, u, v in the tile."""
    yy, xx = np.meshgrid(np.arange(n, dtype=float), np.arange(n, dtype=float), indexing="ij")
    r = rng(seed)
    best = np.full((n, n), -1.0)
    ids, uu, vv = np.zeros((n, n), int), np.zeros((n, n)), np.zeros((n, n))
    y, x = yy / n * rows, xx / n * cols
    for k in range(int(np.ceil(overlap)) + 1, -1, -1):                          # from the hidden row to the one on top
        row = np.floor(y).astype(int) - k
        shift = (row % 2) * .5 + slant * (y - row)
        c = np.floor(x + shift).astype(int)
        i = (row % rows) * cols + (c % cols)
        jx, jy = r.uniform(-.05, .05, rows * cols)[i], r.uniform(-.07, .07, rows * cols)[i]
        u, v = x + shift - c + jx, (y - row) / overlap + jy                     # v 0 top .. 1 lower edge
        lim = 1 - roundness * (np.abs(u - .5) * 2) ** 3 * .5
        inside = (u > .02) & (u < .98) & (v < lim) & (v >= 0)
        ids, uu, vv = np.where(inside, i, ids), np.where(inside, u, uu), np.where(inside, v / lim, vv)
        best = np.where(inside, 1.0, best)
    return ids, uu, vv, best > 0


def slate(n=2048):
    px = 600 / n
    ids, u, v, ok = scales(n, 26, 22, 71, .28, .55, 1.6)
    d = edge_distance(np.where(ok, ids, ids.max() + 1)) * px
    cleft = fbm(n, 34, 72, 5, .55, (.8, 1.6))
    lost = (per(ids, 73) < .018) | ~ok
    lift = per(ids, 74, 0, 1)
    h = v * 2.1 + .5 * lift * v + .7 * (cleft - .5) + per(ids, 75, -.15, .15) - .35 * step(1.0, .2, d)
    h = np.where(lost, .1 + .4 * (np.sin(np.arange(n) / n * 52 * np.pi)[:, None] > .4), h)
    pal = [(82, 85, 88), (75, 78, 82), (90, 92, 93), (66, 68, 71), (97, 94, 89), (84, 79, 74), (78, 83, 82)]
    bc = pick(ids, pal, [6, 6, 4, 3, 2, 2, 2], 76, .055) * (.80 + .40 * cleft)[..., None]
    bc = bc * (1 - .45 * step(.9, .15, d) * .8)[..., None]
    bc = np.where(lost[..., None], mix(rgb(58, 46, 34), rgb(98, 78, 56), fbm(n, 60, 77, 3)), bc)
    fld = fbm(n, 3, 78, 3)
    mean = nd.mean(fld, ids, np.arange(ids.max() + 1))[ids]
    new = (mean + .10 * (per(ids, 79) - .5) > .70).astype(float)          # a patch of newer, darker slates
    bc = mix(bc, bc * .55 + rgb(10, 12, 18), new * .8)
    lich = step(.70, .80, fbm(n, 34, 80, 4)) * step(.45, .65, fbm(n, 5, 81, 3))
    bc = mix(bc, rgb(124, 112, 70), lich * .50)
    streak = step(.56, .84, fbm(n, 14, 82, 5, .55, (.10, 1.4)))                 # rust runs under nails and tin
    bc = mix(bc, rgb(94, 57, 34), streak * .55)
    soot = np.clip(.75 * step(.42, .70, fbm(n, 6, 87, 5, .55, (.45, 1.2))) + .5 * step(.55, .80, fbm(n, 20, 88, 4, .5, (.12, 1.3))), 0, 1) * per(ids, 89, .72, 1.0)      # a century under forge stacks; rain has washed some of it off
    bc = bc * (1 - .52 * soot)[..., None]
    moss = moss_mask(n, 83, step(2.6, .2, d), .015)
    mh = moss * (.4 + 1.6 * fbm(n, 60, 84, 3))
    bc = mix(bc, moss_colour(n, 85), moss * .92)
    rough = .70 + .22 * (cleft - .5) + per(ids, 86, -.09, .09) + .20 * moss + .10 * lich + .08 * streak + .12 * soot + np.where(lost, .2, 0)      # dull: smooth slates mirrored the moon, the brightest patch of the dark works
    rough = np.clip(rough, .5, .96)
    write("Slate", bc, h + mh, px, rough, np.zeros((n, n)))


def pantile(n=2048):
    px = 480 / n                                                               # 4.8 m: 20 pans across, 14 rows
    rows, cols = 14, 20
    yy, xx = np.meshgrid(np.arange(n, dtype=float), np.arange(n, dtype=float), indexing="ij")
    y = (yy + (fbm(n, 4, 91, 3) - .5) * 16) / n * rows
    x = xx / n * cols
    row = np.floor(y).astype(int) % rows
    r = rng(92)
    jx = r.uniform(-.05, .05, (rows, cols + 1))
    col = np.floor(x).astype(int) % cols
    x = x + jx[row, col]
    col = np.floor(x).astype(int) % cols
    ids = row * cols + col
    u, v = x % 1, y % 1
    slip = per(ids, 93) < .03
    s = np.sin((u + .08) * 2 * np.pi) * .5 + .5                                 # S profile: trough and roll
    h = 5.2 * s ** 1.2 + 2.6 * v + per(ids, 94, -.3, .3) - 1.2 * step(.05, .0, v) - 1.0 * step(.035, 0, np.minimum(u, 1 - u))
    grain = fbm(n, 90, 95, 4, .6)
    h += .4 * (grain - .5)
    pal = [(128, 78, 58), (112, 68, 52), (142, 92, 68), (98, 62, 50), (84, 58, 50), (156, 112, 84), (74, 62, 57)]
    bc = pick(ids, pal, [5, 5, 4, 4, 3, 2, 3], 96, .12) * (.80 + .40 * grain)[..., None]
    bc = bc * (1 - .40 * step(.4, .0, s))[..., None] * (1 - .55 * step(.06, 0, v))[..., None]
    bc = mix(bc, rgb(44, 36, 30), slip * .75 * step(.3, .5, v))
    h = h - slip * 1.6 * step(.3, .5, v)
    soot = step(.40, .82, fbm(n, 4, 97, 5))
    bc = bc * (1 - .58 * soot)[..., None]
    lich = step(.66, .78, fbm(n, 30, 98, 4)) * step(.4, .6, fbm(n, 5, 99, 3))
    bc = mix(bc, rgb(150, 142, 112), lich * .5)
    moss = moss_mask(n, 100, .75 * step(.5, .05, s) + .45 * step(.75, 1, v), .02)
    h += moss * (.5 + 1.4 * fbm(n, 50, 101, 3))
    bc = mix(bc, moss_colour(n, 102), moss * .92)
    rough = .72 + .22 * (grain - .5) + .18 * moss - .20 * soot + per(ids, 103, -.1, .08)
    write("Pantile", bc, h, px, rough, np.zeros((n, n)))


def felt(n=2048):
    """Tarred roofing felt: laps, wrinkles, newer patches, tar runs, grit and moss. For the brick hall and the wagon roofs."""
    px = 500 / n                                                               # 5 m, five sheets of 1 m
    yy, xx = np.meshgrid(np.arange(n, dtype=float), np.arange(n, dtype=float), indexing="ij")
    wob = (fbm(n, 7, 111, 4) - .5) * 22
    s = ((xx + wob) / n * 5) % 5
    sheet, u = s.astype(int), s % 1
    lap = step(.10, .0, u)
    wr = np.abs(fbm(n, 9, 112, 5, .55, (.5, 1.8)) - .5) * 2
    wrinkle = step(.10, 0, wr)
    grit = fbm(n, 340, 113, 2)
    h = lap * .9 + wrinkle * 1.1 + .28 * (grit - .5) + .8 * (fbm(n, 12, 114, 4) - .5)
    tones = np.array([(74, 73, 73), (82, 79, 75), (68, 68, 69), (86, 83, 79), (72, 69, 66)], float) / 255
    bc = tones[sheet] * (.76 + .48 * fbm(n, 24, 115, 5))[..., None] * (.85 + .3 * grit)[..., None]
    # patches: rectangles of new felt with tarred rims
    r, patch, rim = rng(116), np.zeros((n, n)), np.zeros((n, n))
    for _ in range(4):
        cx, cy, w, l, a = r.uniform(0, n), r.uniform(0, n), r.uniform(.04, .10) * n, r.uniform(.06, .14) * n, r.uniform(-.12, .12)
        dx, dy = (xx - cx + n / 2) % n - n / 2 + wob * .5, (yy - cy + n / 2) % n - n / 2
        p, q = np.abs(dx * np.cos(a) + dy * np.sin(a)) - w, np.abs(-dx * np.sin(a) + dy * np.cos(a)) - l
        e = np.maximum(p, q)
        ins = step(2, -2, e)
        patch, rim = np.maximum(patch, ins), np.maximum(rim * (1 - ins), step(24, 8, np.abs(e) + 14 * (fbm(n, 30, 117, 3) - .5)))
    h += patch * .55 + rim * .35
    bc = mix(bc, mix(rgb(50, 52, 56), rgb(88, 62, 52), step(.5, .52, fbm(n, 2, 118, 1))), patch * .82)
    tar = np.clip(rim + step(.03, .0, np.abs(u - .10)) + .8 * step(.76, .84, fbm(n, 9, 119, 5, .5, (.4, 1.4))), 0, 1)
    bc = mix(bc, rgb(26, 25, 26), tar * .9)
    dust = step(.52, .80, fbm(n, 5, 120, 5)) * (1 - tar * .6)
    bc = mix(bc, rgb(142, 128, 104), dust * .50)
    rust = step(.66, .84, fbm(n, 12, 122, 5, .55, (.15, 1.5)))
    bc = mix(bc, rgb(120, 76, 46), rust * .5)
    moss = moss_mask(n, 121, .8 * lap + .5 * wrinkle, -.01)
    h += moss * 1.0 * fbm(n, 60, 123, 3)
    bc = mix(bc, moss_colour(n, 124), moss * .85)
    rough = .82 + .2 * (grit - .5) - .48 * tar + .12 * moss + .06 * dust
    write("Felt", bc, h * 1.2, px, rough, np.zeros((n, n)))


# ------------------------------------------------------------------ lanes
def grain_lane(h, n, seed, knots=5, along=1.0):
    """Wood fibre along U: height 0..1."""
    g = fbm(n, 3 * along, seed, 7, .72, (20 * h / n, 1), h=h)
    fine = fbm(n, 6, seed + 1, 5, .7, (60 * h / n, 1), h=h)
    r = rng(seed + 2)
    yy, xx = np.meshgrid(np.arange(h, dtype=float), np.arange(n, dtype=float), indexing="ij")
    k = np.zeros((h, n))
    for _ in range(knots):
        cy, cx, s = r.uniform(.15, .85) * h, r.uniform(0, n), r.uniform(6, 15)
        dx = (xx - cx + n / 2) % n - n / 2
        k = np.maximum(k, np.exp(-((dx / (s * 1.7)) ** 2 + ((yy - cy) / s) ** 2)))
    return np.clip(.55 * g + .45 * fine, 0, 1), k


def boards(h, n, count, seed, cols, gap=5, ends=2):
    """count boards across the lane, each with its own tone, nail rows and butt joints."""
    r = rng(seed)
    hh, bc, rough, metal = np.zeros((h, n)), np.zeros((h, n, 3)), np.zeros((h, n)), np.zeros((h, n))
    cut = np.linspace(0, h, count + 1).round().astype(int)
    for i in range(count):
        a, b = cut[i], cut[i + 1]
        m = b - a
        g, k = grain_lane(m, n, seed + 20 * i, 4)
        yy = np.arange(m)[:, None]
        edge = np.minimum(yy, m - 1 - yy) + 4 * (fbm(n, 12, seed + 7 * i, 3, h=m) - .5)
        body = step(gap * .35, gap, edge) * np.ones((1, n))
        crown = 1 - ((yy - m / 2) / (m / 2)) ** 2
        z = 2.2 * body + .7 * (g - .5) * 2 + .35 * crown * r.choice([-1, 1]) + r.uniform(-.35, .35)
        crack = step(.022, .0, np.abs(fbm(n, 2, seed + 11 * i, 3, .4, (2.5, 1), h=m) - .5)) * step(.45, .6, fbm(n, 3, seed + 13 * i, 2, h=m))
        c = mix(np.array(cols[r.integers(len(cols))], float) / 255, np.array(cols[r.integers(len(cols))], float) / 255, .3 * r.random())
        col = c * (.62 + .76 * g)[..., None]
        col = mix(col, col * rgb(120, 92, 70), np.clip(k, 0, 1))
        col = col * (1 - .7 * crack)[..., None]
        z = z - crack * .9
        for e in range(ends):
            x0 = int(r.uniform(0, n))
            dx = np.abs((np.arange(n) - x0 + n // 2) % n - n // 2)[None, :]
            jt = step(3.5, 1.5, dx) * np.ones((m, 1))
            z, col = z - 2.0 * jt * body, col * (1 - .8 * jt)[..., None]
            for sx in (-14, 14):
                for fy in (.28, .72):
                    d = np.hypot((np.arange(n) - x0 - sx + n // 2) % n - n // 2, (yy - m * fy))
                    nail = step(4.2, 2.6, d)
                    z, metal[a:b] = z + .35 * nail, np.maximum(metal[a:b], nail * .9)
                    halo = step(22, 2, np.hypot((np.arange(n) - x0 - sx + n // 2) % n - n // 2, np.maximum(0, yy - m * fy) * .35 + np.maximum(0, m * fy - yy) * 3))
                    col = mix(mix(col, col * rgb(130, 84, 58), halo * .6), rgb(112, 92, 78), nail)
        hh[a:b], bc[a:b] = z, mix(rgb(22, 18, 15), col, body)
        rough[a:b] = .86 - .22 * g * body + .06 * (1 - body)
    return hh, bc, rough, metal


def timber(n=2048):
    px = 320 / n                                                               # 3.2 m along U
    parts = []
    h1, h2 = n // 8, n // 4
    g, k = grain_lane(h1, n, 200, 6)                                             # tarred beam, worn grey on the high grain
    worn = step(.52, .72, g + .25 * (fbm(n, 6, 203, 4, h=h1) - .5))
    chk = step(.03, .004, np.abs(fbm(n, 2, 204, 3, .4, (7, 1), h=h1) - .5))
    bc = mix(rgb(36, 30, 27) * (.8 + .5 * g)[..., None], rgb(108, 96, 80) * (.75 + .5 * g)[..., None], worn * .72)
    parts.append((1.9 * g + .8 * k - 1.6 * chk, bc * (1 - .7 * chk)[..., None], .55 + .38 * worn, 0 * g))
    g, k = grain_lane(h1, n, 210, 6)                                             # silver grey oak
    chk = step(.035, .004, np.abs(fbm(n, 2, 214, 3, .4, (7, 1), h=h1) - .5))
    bc = mix(rgb(128, 118, 102), rgb(94, 78, 58), step(.4, .7, fbm(n, 4, 212, 4, h=h1))) * (.62 + .72 * g)[..., None]
    gr = step(.6, .75, fbm(n, 7, 213, 4, stretch=(h1 / n * 2, 1), h=h1))
    parts.append((2.0 * g + .8 * k - 1.8 * chk, mix(bc, moss_colour(n, 215)[:h1], gr * .5) * (1 - .7 * chk)[..., None], .84 + .1 * (g - .5), 0 * g))
    parts.append(boards(h2, n, 5, 230, [(118, 106, 88), (98, 86, 70), (134, 124, 108), (84, 70, 54), (108, 90, 66)]))
    parts.append(boards(h2, n, 5, 330, [(150, 128, 94), (136, 112, 80), (160, 138, 104), (122, 98, 70), (112, 102, 86)]))
    z, bc, ro, me = boards(h1, n, 3, 430, [(104, 92, 74), (120, 108, 88)])          # green door paint, flaked
    pa = step(.42, .50, fbm(n, 9, 431, 6, .62, h=h1)) * step(.5, 1.4, z)
    bc = mix(bc, mix(rgb(62, 78, 56), rgb(88, 100, 70), fbm(n, 5, 433, 4, h=h1)), pa * .95)
    parts.append((z + pa * .25, bc, mix(ro, .48 + 0 * ro, pa), me))
    g, k = grain_lane(h1, n, 500, 3)                                             # charred: alligator cracks
    a = np.abs(fbm(n, 34, 501, 3, .5, (.8, .7), h=h1) - .5)
    ck = step(.075, .01, a)
    ash = step(.62, .8, fbm(n, 12, 503, 4, h=h1))
    bc = mix(rgb(24, 22, 22) * (.8 + .5 * g)[..., None], rgb(116, 112, 106), ash * .7)
    parts.append((2.6 * (1 - ck) + .7 * g, mix(bc, rgb(74, 44, 28), step(.7, .85, fbm(n, 7, 504, 3, h=h1)) * .6), .95 - .32 * (1 - ck) * (1 - ash), 0 * g))
    z, bc, ro, me = (np.concatenate([p[i] for p in parts], 0) for i in range(4))
    grime = step(.5, .9, fbm(n, 5, 520, 5))
    write("Timber", bc * (1 - .35 * grime)[..., None], z * .62, px, ro, me)


def rusty(h, n, seed, amount, cols=((86, 60, 44), (60, 43, 35), (108, 76, 54))):
    f = fbm(n, 6, seed, 6, .62, (h / n, 1), h=h)
    m = step(1 - amount - .03, 1 - amount + .05, f)
    deep = fbm(n, 30, seed + 1, 5, .6, (h / n, 1), h=h)
    c = mix(mix(rgb(*cols[1]), rgb(*cols[0]), step(.3, .55, deep)), rgb(*cols[2]), step(.6, .8, deep))
    return f, m, c * (.75 + .5 * deep)[..., None], deep


def tin(h, n, seed, amount, paint, waves=32):
    """Corrugated sheet: waves along U, sheets of a quarter repeat, two rows of nails, rust from edges and nails."""
    xx, yy = np.arange(n)[None, :] * np.ones((h, 1)), np.arange(h)[:, None] * np.ones((1, n))
    dent = fbm(n, 5, seed + 2, 3, stretch=(h / n, 1), h=h) - .5
    z = 1.9 * (np.sin(xx / n * waves * 2 * np.pi) * .5 + .5) + 2.4 * dent
    s = (xx / n * 4) % 1
    lap = step(.03, .02, s)
    z += lap * .5
    f, m, rc, deep = rusty(h, n, seed, amount)
    near = np.clip(step(.09, .0, np.minimum(s, 1 - s)) * .30 + step(.12, 0, yy / h) * .22 + step(.85, 1.0, yy / h) * .32, 0, 1)
    m = np.clip(step(1 - amount - .09, 1 - amount + .12, f + near + .10 * (deep - .5)), 0, 1)
    spangle = fbm(n, 70, seed + 3, 2, stretch=(h / n, 1), h=h)
    zinc = mix(rgb(104, 107, 108), rgb(128, 129, 126), spangle)
    dull = step(.38, .62, fbm(n, 6, seed + 6, 5, stretch=(h / n, 1), h=h))                       # old zinc is grey oxide, bare only in places
    pf = fbm(n, 8, seed + 4, 6, .62, stretch=(h / n, 1), h=h)
    pm = step(.44, .48, pf) if paint is not None else 0 * f
    bc = zinc * (.78 + .4 * fbm(n, 9, seed + 5, 4, stretch=(h / n, 1), h=h))[..., None]
    if paint is not None:
        bc = mix(bc, np.array(paint, float) / 255 * (.8 + .4 * pf)[..., None], pm * .96)
    bc = mix(bc, rc, m)
    met = np.clip((1 - m) * (1 - pm * .95) * (1 - .8 * dull), 0, 1)
    ro = mix(mix(.42 + .16 * spangle + .22 * dull, .58 + .15 * pf, pm), .86 + .1 * deep, m)
    for yn in (.12, .55, .92):
        for xn in range(waves // 2):
            cx, cy = (xn * 2 + .25) / waves * n, yn * h
            d = np.hypot((xx - cx + n / 2) % n - n / 2, yy - cy)
            z, nail = z + 1.0 * step(9, 4, d), step(8, 5, d)
            bc = mix(bc, rgb(88, 74, 62), nail)
            run = step(12, 2, np.abs((xx - cx + n / 2) % n - n / 2)) * step(0, 6, yy - cy) * step(110, 10, yy - cy)
            bc = mix(bc, rgb(98, 66, 46), run * .7)
            ro = np.maximum(ro, run * .8)
            met = met * (1 - run * .7)
    bc = bc * (1 - .75 * step(.04, .03, s) * (1 - lap))[..., None]
    return z, bc, ro, met


def plate(h, n, seed, paint, under, rust, weld=False, camo=None, deep_=0.0):
    """Steel plate: paint over primer over steel over rust; rivets or welds at the seams. deep_ 1: thick paint, pitted rolled steel, open seams (the plain plate is nearly level)."""
    xx, yy = np.arange(n)[None, :] * np.ones((h, 1)), np.arange(h)[:, None] * np.ones((1, n))
    f, m, rc, deep = rusty(h, n, seed, rust)
    fine = fbm(n, 60, seed + 6, 5, .6, stretch=(h / n, 1), h=h)
    chip = fbm(n, 14, seed + 7, 6, .66, stretch=(h / n, 1), h=h)
    dent = fbm(n, 5, seed + 8, 3, stretch=(h / n, 1), h=h) - .5
    s = (xx / n * 3) % 1
    seam = np.minimum(s, 1 - s) * n / 3
    edge = np.minimum(np.minimum(yy, h - 1 - yy), seam)
    wear = chip + .24 * step(30, 2, edge)
    p1, p2 = step(.62, .60, wear), step(.70, .68, wear)                             # paint left, primer left
    base = np.array(paint, float) / 255
    if camo is not None:
        cm = step(.52, .535, fbm(n, 4, seed + 9, 3, stretch=(h / n, 1), h=h))
        cm2 = step(.62, .635, fbm(n, 5, seed + 10, 3, stretch=(h / n, 1), h=h))
        base = mix(mix(base * np.ones((h, n, 1)), np.array(camo[0], float) / 255, cm), np.array(camo[1], float) / 255, cm2)
    pc = base * (.80 + .36 * fbm(n, 7, seed + 11, 5, stretch=(h / n, 1), h=h))[..., None]
    steel = mix(rgb(132, 130, 126), rgb(172, 168, 160), fine)
    bc = mix(mix(steel, np.array(under, float) / 255 * (.8 + .4 * fine)[..., None], p2), pc, p1)
    bc = mix(bc, rc, m)
    met = (1 - p2) * (1 - m)
    ro = mix(mix(mix(.34 + .2 * fine, .72, p2), .50 + .18 * fine, p1), .88, m)
    z = .35 * p1 + .18 * p2 + 1.6 * dent - .4 * m * deep + .12 * fine
    if deep_:
        skin = fbm(n, 130, seed + 20, 4, .6, stretch=(h / n, 1), h=h) - .5
        pits = step(.60, .72, fbm(n, 110, seed + 21, 3, .55, stretch=(h / n, 1), h=h)) * np.maximum(m, 1 - p1)      # only where the paint is gone: on paint they read as a second camouflage
        z += deep_ * (.55 * p1 + .25 * p2 + .75 * skin * (1 - .45 * p1) - .8 * pits - .5 * m * deep)
        z -= deep_ * 1.6 * step(7, 1.5, seam) * (1 - weld)
        bc = bc * (1 - .22 * pits * deep_)[..., None]
    if weld:
        w = step(9, 5, np.abs(seam + 3 * np.sin(yy / 3.2)))
        z += w * (.9 + .5 * np.sin(yy / 2.2))
        burn = step(46, 8, seam)
        bc = mix(mix(bc, bc * rgb(120, 92, 86), burn * .8), mix(rgb(120, 112, 108), rgb(84, 64, 56), fine), w)
        met, ro = np.maximum(met * (1 - burn * .3), w * .85), mix(ro, .42, w)
    else:
        z -= 1.2 * step(3, 1, seam)
        bc = bc * (1 - .6 * step(4, 1, seam))[..., None]
        for side in (16, -16):
            d = np.hypot(((xx + side) % (n / 3) + n / 6) % (n / 3) - n / 6, (yy % 32) - 16)
            z += 1.1 * step(8, 4.5, d)
            hi = step(6, 3, d) * (chip > .52)
            bc, met = mix(bc, steel, hi * .8), np.maximum(met, hi * .8)
    run = step(.62, .84, fbm(n, 16, seed + 12, 5, .55, (.10 * n / h, 1.4), h=h))
    bc, ro, met = mix(bc, rgb(96, 58, 36), run * .55), np.maximum(ro, run * .7), met * (1 - .8 * run)
    oil = step(.70, .86, fbm(n, 9, seed + 13, 4, stretch=(h / n, 1), h=h))
    return z, bc * (1 - .5 * oil)[..., None], ro - .25 * oil, met


def metal(n=2048):
    px = 320 / n                                                               # 3.2 m along U
    q, e, s = n // 4, n // 8, n // 16
    parts = [tin(q, n, 600, .52, None), tin(q, n, 620, .20, (96, 106, 98)),
             plate(e, n, 640, (92, 98, 84), (128, 62, 44), .24), plate(e, n, 660, (134, 66, 46), (96, 90, 84), .20, weld=True, deep_=1.0)]
    z, bc, ro, me = plate(s, n, 680, (118, 114, 108), (110, 104, 98), .16)             # worn bare steel: rails, tools, shafts
    f = fbm(n, 5, 681, 6, .7, (14, 1), h=s)
    b = step(.30, .46, f)
    parts.append((z * .4 + .5 * f, mix(bc * .7, mix(rgb(150, 148, 144), rgb(188, 184, 178), f), b), mix(ro, .30 + .18 * f, b), np.maximum(me, b * .95)))
    g = fbm(n, 90, 690, 4, stretch=(s / n, 1), h=s)                                                      # cast iron: black, sand skin, rust, worn edges
    rf, rm, rc, _d = rusty(s, n, 691, .30)
    hi = step(.66, .74, fbm(n, 16, 692, 5, .6, (s / n, 1), h=s))
    parts.append((1.0 * g + .8 * rf, mix(mix(rgb(58, 57, 58) * (.7 + .6 * g)[..., None], rc, rm), rgb(140, 138, 134), hi * .8), mix(.62 + .2 * g, .88, rm) * (1 - .45 * hi), np.maximum(.55 * (1 - rm), hi * .95)))
    parts.append(plate(e, n, 700, (150, 128, 82), (134, 64, 46), .10, camo=((84, 92, 58), (104, 62, 42)), deep_=1.0))
    for i in (0, 1, 2, 3, 6):                                                  # what lies outside: bare steel there is brown-grey and dull, polished it mirrored the moon. It stays metal; only the roughness makes it dull
        z_, c_, r_, m_ = parts[i]
        k = np.clip(m_, 0, 1) * {0: .35, 1: .35, 6: .5}.get(i, .75)
        parts[i] = (z_, mix(c_, c_ * rgb(150, 128, 108), k), np.maximum(r_, (.50 if i == 6 else .58) * step(0, .5, m_)), m_)
    z, bc, ro, me = (np.concatenate([p[i] for p in parts], 0) for i in range(4))
    dirt = step(.52, .85, fbm(n, 5, 720, 5))
    write("Metal", mix(bc, bc * rgb(120, 104, 88), dirt * .6), z * .55, px, ro + .15 * dirt, me * (1 - .5 * dirt), strength=1.0)


# ------------------------------------------------------------------ ground
def pebbles(n, cells, seed, size=1.0, round_=1.1):
    """Round stones: ids, distance to the border, own height."""
    r = rng(seed)
    pts = np.stack(np.meshgrid(np.arange(cells), np.arange(cells), indexing="ij"), -1).reshape(-1, 2) + r.uniform(.05, .95, (cells * cells, 2))
    tiled = np.concatenate([pts + np.array([a, b]) * cells for a in (-1, 0, 1) for b in (-1, 0, 1)])
    from scipy.spatial import cKDTree
    yy, xx = np.meshgrid((np.arange(n) + .5) / n * cells, (np.arange(n) + .5) / n * cells, indexing="ij")
    wy, wx = (fbm(n, cells * .7, seed + 3, 3) - .5) * round_, (fbm(n, cells * .7, seed + 4, 3) - .5) * round_
    d, i = cKDTree(tiled).query(np.stack([yy + wy, xx + wx], -1).reshape(-1, 2), k=7, workers=8)
    own = r.uniform(.45, 1.5, cells * cells) ** .9
    e = d / own[i % (cells * cells)]                                          # big stones push small ones aside
    o = np.argsort(e, 1)
    k = np.arange(len(o))
    ids = (i[k, o[:, 0]] % (cells * cells)).reshape(n, n)
    return ids, ((e[k, o[:, 1]] - e[k, o[:, 0]]) / size).reshape(n, n), e[k, o[:, 0]].reshape(n, n)


def ballast(n=2048):
    px = 300 / n                                                               # 3 m, stones of about 5 cm
    ids, e, d0 = pebbles(n, 62, 801)
    dome = step(0, .55, e)
    facet = fbm(n, 60, 802, 4)
    h = dome * (2.2 + per(ids, 803, -1.1, 1.3)) + .9 * (facet - .5)
    pal = [(118, 112, 104), (92, 88, 84), (138, 128, 112), (104, 84, 68), (76, 72, 70), (126, 106, 84), (98, 100, 104)]
    bc = pick(ids, pal, [4, 4, 3, 3, 3, 2, 3], 804, .14) * (.70 + .6 * facet)[..., None] * (.55 + .45 * dome)[..., None]
    rust = step(.45, .75, fbm(n, 5, 805, 5))
    bc = mix(bc, bc * rgb(230, 180, 140), rust * .7)
    oil = step(.62, .80, fbm(n, 4, 806, 5))
    bc = bc * (1 - .60 * oil)[..., None]
    cinder = step(.64, .76, fbm(n, 6, 807, 5)) * step(.7, .2, dome + .3 * (facet - .5))
    bc = mix(bc, rgb(56, 52, 48), cinder * .8)
    weed = moss_mask(n, 808, 1 - dome, -.09)
    bc = mix(bc, moss_colour(n, 809), weed * .7)
    write("Ballast", bc, h, px, .84 + .16 * (facet - .5) - .42 * oil * dome + .06 * weed, np.zeros((n, n)))


def scrap(n=2048):
    """Coal, slag, swarf and broken iron: heaps in the yard. The iron is metal."""
    px = 240 / n
    ids, e, _ = pebbles(n, 34, 821)
    ids2, e2, _ = pebbles(n, 90, 822)
    dome, dome2 = step(0, .35, e), step(0, .5, e2)
    facet = fbm(n, 34, 823, 4, .6)
    h = dome * (3.0 + per(ids, 824, -1.4, 1.6)) + .7 * dome2 + 1.6 * (facet - .5)
    kind = per(ids, 825)
    coal = mix(rgb(30, 30, 33), rgb(66, 66, 70), facet)
    slag = mix(rgb(104, 92, 80), rgb(142, 122, 98), facet)
    rust = mix(rgb(82, 54, 38), rgb(126, 84, 56), facet)
    steel = mix(rgb(128, 126, 122), rgb(176, 172, 164), facet)
    bc = np.where((kind < .52)[..., None], coal, np.where((kind < .70)[..., None], slag, np.where((kind < .88)[..., None], rust, steel)))
    st = (kind >= .88).astype(float) * step(.25, .6, dome)
    ru = ((kind >= .70) & (kind < .88)).astype(float)
    bc = bc * (.45 + .55 * dome)[..., None] * (.75 + .5 * per(ids, 826))[..., None]
    dust = step(.55, .8, fbm(n, 5, 827, 5))
    bc = mix(bc, rgb(120, 104, 84), dust * .35)
    ro = np.where(kind < .52, .46 + .25 * facet, .86) * (1 - st * .55) + .1 * dust + .04 * ru
    write("Scrap", bc, h * 1.1, px, ro, st * .95)


def rubble(n=2048):
    """Fallen wall and roof: sandstone, brick, slate, tile and lime dust. Heaps of all three mills."""
    px = 300 / n
    ids, e, _ = pebbles(n, 22, 841, 1.0, .25)
    ids2, e2, _ = pebbles(n, 78, 842, 1.0, .4)
    big = per(ids, 843) < .62
    dome, dome2 = step(0, .16, e), step(0, .4, e2)
    facet = fbm(n, 26, 844, 5, .6)
    h = np.where(big, dome * (6.0 + per(ids, 845, -3, 3)) + 1.8 * (facet - .5), 1.4 * dome2 + 1.0 * (facet - .5))
    pal = [(134, 122, 100), (112, 104, 92), (122, 70, 54), (104, 60, 48), (78, 82, 88), (150, 140, 120), (64, 56, 48)]
    bc = np.where(big[..., None], pick(ids, pal, [5, 4, 4, 3, 3, 2, 2], 846, .13), pick(ids2, pal, [3, 3, 4, 3, 2, 4, 3], 847, .16))
    bc = bc * (.66 + .62 * facet)[..., None] * (.5 + .5 * np.where(big, dome, dome2))[..., None]
    dust = step(.42, .74, fbm(n, 6, 848, 5)) * (.45 + .55 * facet)
    bc = mix(bc, rgb(158, 146, 124), dust * .55)
    soot = step(.55, .82, fbm(n, 4, 849, 5))
    bc = bc * (1 - .6 * soot)[..., None]
    write("Rubble", bc, h, px, .86 + .18 * (facet - .5) - .22 * soot * np.where(big, dome, dome2) - .16 * big * (per(ids, 850) > .7), np.zeros((n, n)))


def floor(n=2048):
    """Workshop floor: concrete slabs, cracked and patched, oil, weld spatter, trodden cinder in the corners."""
    px = 600 / n
    yy, xx = np.meshgrid(np.arange(n, dtype=float), np.arange(n, dtype=float), indexing="ij")
    sx, sy = xx / n * 3, yy / n * 3
    ids = sy.astype(int) * 3 + sx.astype(int)
    d = np.minimum(np.minimum(sx % 1, 1 - sx % 1), np.minimum(sy % 1, 1 - sy % 1)) * 200
    f, g = fbm(n, 6, 861, 6, .6), fbm(n, 90, 862, 4, .6)
    crack = step(.010, .002, np.abs(fbm(n, 5, 863, 6, .62) - .5)) * step(.45, .6, fbm(n, 4, 864, 3))
    joint = step(2.6, .8, d + 1.6 * (g - .5))
    broken = step(.70, .72, fbm(n, 7, 865, 5, .6))
    h = 1.6 + per(ids, 866, -.4, .4) + .5 * (g - .5) + .7 * (f - .5) - 1.5 * joint - .9 * crack - broken * (1.1 - 1.3 * (g - .5))
    bc = pick(ids, [(124, 118, 108), (108, 104, 98), (134, 126, 112), (96, 92, 86)], [3, 3, 2, 2], 867, .06) * (.76 + .48 * f)[..., None] * (.88 + .24 * g)[..., None]
    bc = mix(bc, mix(rgb(74, 68, 60), rgb(112, 100, 84), g), broken)
    rust = step(.62, .80, fbm(n, 10, 868, 5))
    bc = mix(bc, rgb(112, 76, 50), rust * .55)
    oil = step(.46, .74, fbm(n, 4, 869, 6, .55))
    fresh = step(.66, .78, fbm(n, 5, 870, 4))
    bc = bc * .84 * (1 - .42 * oil)[..., None] * (1 - .30 * fresh)[..., None]
    bc = bc * (1 - .7 * np.maximum(joint, crack))[..., None]
    chalk = step(.007, .002, np.abs(fbm(n, 2, 871, 2) - .5)) * step(.5, .6, fbm(n, 40, 872, 2))
    bc = mix(bc, rgb(196, 176, 120), chalk * .7)
    write("Floor", bc, h, px, .84 + .16 * (g - .5) - .26 * oil - .34 * fresh + .05 * broken, np.zeros((n, n)))


def setts(n=2048):
    """Yard paving: worn setts of greywacke and basalt in rows, cinder and moss in the joints, patches of tar, oil."""
    px = 330 / n
    ids = coursed(n, 20, n / 17, 901, 0, 5)
    d = edge_distance(ids) * px
    f, g = fbm(n, 5, 902, 6, .6), fbm(n, 110, 903, 4, .6)
    dome = step(.5, 4.2, d)
    sunk_ = per(ids, 904) < .035
    joint = step(1.3, .55, d + .5 * (g - .5))
    h = 2.6 * dome + per(ids, 905, -.7, .7) + .45 * (g - .5) + 1.6 * (f - .5) - 1.6 * sunk_
    bc = pick(ids, [(96, 94, 92), (78, 80, 86), (112, 102, 88), (88, 80, 72), (126, 114, 98)], [4, 4, 3, 3, 1], 906, .08) * (.78 + .44 * g)[..., None] * (.80 + .40 * f)[..., None]
    fill_ = mix(rgb(46, 42, 38), rgb(78, 70, 58), g)
    bc = mix(bc, fill_, np.maximum(joint, sunk_ * .8))
    green = step(.54, .70, fbm(n, 6, 907, 5)) * joint
    bc = mix(bc, moss_colour(n, 908), green * .7)
    cinder = step(.60, .70, f + .16 * (g - .5))
    bc, h = mix(bc, mix(rgb(52, 48, 44), rgb(86, 78, 66), g), cinder * .85), h * (1 - .7 * cinder) + 2.6 * cinder + .5 * (g - .5) * cinder
    oil = step(.60, .72, fbm(n, 4, 909, 6, .55))
    bc = bc * (1 - .2 * oil)[..., None]
    worn = dome * (1 - cinder)
    write("Setts", bc, h, px, .86 + .16 * (g - .5) - .20 * worn - .28 * oil + .06 * joint, np.zeros((n, n)))


def mud(n=2048):
    """Bed of the dry tail race: cracked mud, stones, dead leaves, green slime in the lowest part."""
    px = 300 / n
    ids, e, _ = pebbles(n, 15, 881)
    st, es, d0 = pebbles(n, 26, 882)
    g, f = fbm(n, 60, 883, 5, .6), fbm(n, 5, 884, 5)
    dry = step(.36, .58, f)
    crack = step(.10, .015, e) * dry
    stone_ = (per(st, 885) < .17) * step(.02, .25, es)
    curl = step(.0, .35, e) * step(.7, .2, e)
    h = 1.6 * f + .5 * (g - .5) - 2.0 * crack + .7 * curl * dry + stone_ * (2.4 + per(st, 886))
    bc = mix(mix(rgb(68, 56, 42), rgb(92, 78, 58), g), mix(rgb(128, 112, 86), rgb(158, 142, 112), g), dry) * (.9 + .2 * per(ids, 887))[..., None]
    bc = bc * (1 - .75 * crack)[..., None]
    bc = mix(bc, pick(st, [(118, 112, 102), (92, 86, 80), (136, 118, 92), (84, 62, 50)], [3, 3, 2, 2], 888) * (.7 + .6 * g)[..., None], stone_)
    leaf = (per(pebbles(n, 60, 889)[0], 890) < .08) * step(.35, .6, fbm(n, 6, 891, 4))
    bc = mix(bc, mix(rgb(112, 74, 38), rgb(84, 50, 30), g), leaf * .8)
    slime = step(.62, .74, 1 - f + .1 * (g - .5))
    bc = mix(bc, moss_colour(n, 892), slime * .75)
    write("Mud", bc, h, px, .90 + .12 * (g - .5) - .42 * step(.5, .3, f) - .1 * stone_, np.zeros((n, n)))


# ------------------------------------------------------------------ the shared atlas
CELLS = ["glass_dark", "glass_lit", "cover_board", "cover_crack", "canvas_olive", "canvas_grey", "sign_gate", "sign_smoke",
         "track", "chequer", "paint_white", "crate", "lamp", "tarpaper", "soot", "chart"]


def panes(n, cols, rows, seed):
    """Glazing bars and the panes of one window: bar mask, pane id, height."""
    yy, xx = np.meshgrid(np.arange(n, dtype=float), np.arange(n, dtype=float), indexing="ij")
    px, py = xx / n * cols, yy / n * rows
    d = np.minimum(np.minimum(px % 1, 1 - px % 1) / cols, np.minimum(py % 1, 1 - py % 1) / rows) * n
    return step(n * .020, n * .015, d), py.astype(int) * cols + px.astype(int), d


def text(n, lines, seed, fill=230):
    from PIL import ImageDraw, ImageFont
    im = Image.new("L", (n, n), 0)
    dr = ImageDraw.Draw(im)
    for s, y, size in lines:
        ft = ImageFont.truetype("C:/Windows/Fonts/arialbd.ttf", int(n * size))
        w = dr.textlength(s, font=ft)
        dr.text(((n - w) / 2, y * n), s, font=ft, fill=255)
    a = np.asarray(im, float) / 255
    return a * step(.30, .36, fbm(n, 14, seed, 5, .65))


def atlas_cell(name, n):
    """One picture of the atlas: colour, height, roughness, metal, glow mask."""
    seed = 900 + 20 * CELLS.index(name)
    f, g, z = fbm(n, 5, seed, 5), fbm(n, 60, seed + 1, 4, .6), np.zeros((n, n))
    yy, xx = np.meshgrid(np.arange(n, dtype=float), np.arange(n, dtype=float), indexing="ij")
    if name in ("glass_dark", "glass_lit"):
        bar, ids, _d = panes(n, 4, 5, seed)
        k = per(ids, seed + 2)
        lit = name == "glass_lit"
        grime = np.clip(step(.35, .75, f) + step(.55, .95, yy / n) * .5, 0, 1)
        if lit:                                                                # what stands behind the pane: bright low, lamps, dark machines
            glow = .35 + .65 * step(.0, .8, yy / n) * (.7 + .6 * fbm(n, 3, seed + 3, 3))
            shade = np.maximum(step(.54, .60, fbm(n, 4, seed + 4, 3, .5, (1, 1.8))) * step(.35, .6, yy / n), step(.03, .015, np.abs(xx / n - .62)))
            glow = glow * (1 - .72 * shade) * (1 - .55 * grime) * (.72 + .5 * k)
            glow = np.where(k < .14, .06, glow)
            bc = mix(rgb(176, 96, 34), rgb(255, 214, 140), np.clip(glow, 0, 1))
            glow = glow * (1 - bar)
        else:
            glow, bc = z, mix(rgb(34, 40, 44), rgb(92, 92, 82), grime * .9) * (.6 + .8 * k)[..., None]
        blind = k < .16                                                        # tin or board where the glass is gone
        bc = np.where((blind & (not lit))[..., None], mix(rgb(118, 92, 62), rgb(96, 100, 100), (k < .08).astype(float)) * (.7 + .5 * g)[..., None], bc)
        bc = mix(bc, mix(rgb(74, 62, 50), rgb(112, 70, 44), step(.45, .6, g)), bar)
        rough = mix(np.where(blind, .82, .16 + .55 * grime), .78, bar)
        return bc, 2.4 * bar + .25 * f * k * 2, rough, z, np.clip(glow, 0, 1)
    if name in ("cover_board", "cover_crack"):
        m = 5
        bx = xx / n * m
        i = bx.astype(int)
        b = step(.0, .035, np.minimum(bx % 1, 1 - bx % 1))
        gr = fbm(n, 60, seed + 2, 5, .6, (.06, 1))
        bc = pick(i, [(112, 98, 78), (92, 80, 62), (126, 106, 78), (74, 72, 68)], [3, 3, 2, 2], seed + 3) * (.62 + .76 * gr)[..., None]
        batten = np.maximum(step(.055, .05, np.abs(yy / n - .2)), step(.055, .05, np.abs(yy / n - .8)))
        bc = mix(bc * (.25 + .75 * b)[..., None], mix(rgb(104, 84, 58), rgb(140, 116, 82), fbm(n, 60, seed + 4, 5, .6, (1, .06))), batten)
        bc = bc * (.52 + .26 * step(.35, .65, fbm(n, 4, seed + 7, 4)))[..., None]     # tarred and sooty: pale boards were seen from the air
        paper = step(.60, .62, fbm(n, 3, seed + 5, 3)) * (1 - batten)
        bc = mix(bc, rgb(48, 50, 52) * (.8 + .4 * g)[..., None], paper * .9)
        glow = z
        if name == "cover_crack":
            glow = (1 - b) * (i == 1) * step(.3, .4, yy / n) * step(.75, .66, yy / n) * (1 - batten) + step(.012, .006, 1 - yy / n) * step(.5, .6, f)
            bc = mix(bc, rgb(255, 190, 110), np.clip(glow, 0, 1))
        return bc, 2 * b + .8 * (gr - .5) + 1.6 * batten + .4 * paper, .84 - .16 * paper + .1 * (g - .5), z, np.clip(glow, 0, 1)
    if name.startswith("canvas") or name == "tarpaper":
        folds = fbm(n, 4, seed + 2, 4, .5, (.6, 1.6))
        crease = step(.05, 0, np.abs(fbm(n, 5, seed + 3, 4) - .5))
        weave = (np.sin(xx * np.pi / 2) * np.sin(yy * np.pi / 2)) * .5 + .5
        a, b = dict(canvas_olive=((58, 58, 43), (84, 80, 60)), canvas_grey=((84, 78, 68), (116, 107, 92)), tarpaper=((44, 44, 46), (78, 76, 74)))[name]
        bc = mix(rgb(*a), rgb(*b), f) * (.70 + .55 * folds)[..., None] * (.94 + .12 * weave)[..., None]
        patch = ((np.abs(xx / n - .3) < .11) & (np.abs(yy / n - .62) < .09)) | ((np.abs(xx / n - .72) < .08) & (np.abs(yy / n - .25) < .12))
        bc = np.where(patch[..., None], bc * np.array([1.25, 1.12, .95]), bc)
        stain = step(.60, .78, fbm(n, 6, seed + 4, 5))
        bc = bc * (1 - .5 * stain)[..., None]
        seam = step(n * .006, n * .002, np.abs((xx + n * .17) % (n / 2) - n / 4))
        return bc * (1 - .4 * seam)[..., None], 5 * folds + 1.0 * crease + .15 * weave + .5 * patch + .6 * seam, .88 - .30 * stain + .1 * (g - .5), z, z
    if name.startswith("sign"):
        _f, m, rc, deep = rusty(n, n, seed + 2, .22)
        edge = np.minimum(np.minimum(xx, n - 1 - xx), np.minimum(yy, n - 1 - yy)) / n
        m = np.clip(m + step(.05, .02, edge + .03 * (g - .5)), 0, 1)
        if name == "sign_gate":
            t = text(n, [("WERKSTATT", .17, .105), ("TOR 2", .36, .22), ("SCHRITT FAHREN", .70, .085)], seed + 3)
            bc = mix(rgb(214, 206, 180) * (.75 + .35 * f)[..., None], rgb(34, 34, 36), t)
        else:
            t = text(n, [("FEUERGEFAHR", .17, .092), ("Rauchen", .38, .15), ("verboten", .56, .15)], seed + 3)
            bc = mix(rgb(150, 44, 34) * (.75 + .35 * f)[..., None], rgb(226, 218, 200), t)
        frame_ = step(.035, .03, np.abs(edge - .06))
        bc = mix(mix(bc, rgb(40, 38, 38), frame_ * .8), rc, m)
        return bc, .6 * t + .5 * (1 - m) + .5 * frame_, mix(.30 + .2 * f, .88, m), z, z
    if name == "track":                                                         # links of 13 cm, guide horns, polished webs
        v = (yy / n * 12) % 1
        web = step(.12, .2, v) * step(.92, .84, v)
        horn = step(.07, .05, np.abs(xx / n - .5)) * step(.2, .3, v) * step(.8, .7, v)
        side = step(.03, .05, np.minimum(xx, n - xx) / n)
        rib = step(.10, .06, np.abs(v - .52))
        h = 3 * web * side + 2 * rib * side + 4 * horn
        _f, m, rc, deep = rusty(n, n, seed + 2, .5)
        pol = np.clip(rib * .95 + horn, 0, 1) * step(.3, .5, fbm(n, 12, seed + 3, 4)) * side
        bc = mix(mix(rgb(70, 62, 54), rc, m * .8), rgb(158, 152, 142), pol) * (.35 + .65 * np.clip(web + horn, 0, 1) * side)[..., None]
        return bc, h, mix(.84, .34, pol), pol, z
    if name == "chequer":
        a, b = (xx + yy) / n * 10, (xx - yy) / n * 10
        c = ((np.floor(a) + np.floor(b)) % 2) == 0
        bar = np.where(c, step(.30, .18, np.abs(a % 1 - .5)) * step(.45, .38, np.abs(b % 1 - .5)), step(.30, .18, np.abs(b % 1 - .5)) * step(.45, .38, np.abs(a % 1 - .5)))
        _f, m, rc, deep = rusty(n, n, seed + 2, .42)
        steel = mix(rgb(118, 116, 112), rgb(178, 174, 166), g)
        bc = mix(mix(steel * .72, steel, bar), rc, m * (1 - .5 * bar))
        return bc, 1.6 * bar + .8 * f, mix(.42 - .1 * bar, .86, m * (1 - .5 * bar)), 1 - m * (1 - .5 * bar), z
    if name == "crate":
        zz, bc, ro, me = boards(n, n, 6, seed + 2, [(128, 108, 78), (108, 90, 64), (92, 96, 70)])
        t = text(n, [("ERSATZTEILE", .30, .10), ("Kettenglieder", .46, .09), ("NICHT WERFEN", .62, .08)], seed + 3)
        return mix(bc, rgb(32, 30, 28), t * .85), zz * 1.2, ro, me, z
    if name == "lamp":                                                          # face of a caged workshop lamp / flood
        r = np.hypot(xx / n - .5, yy / n - .5)
        glass, cage = step(.40, .385, r), np.maximum(step(.018, .010, np.abs(r - .22)), step(.014, .008, np.minimum(np.abs(xx / n - .5), np.abs(yy / n - .5)))) * step(.42, .40, r)
        bc = mix(mix(rgb(84, 96, 84), rgb(120, 76, 50), step(.55, .7, f)) * (.8 + .4 * g)[..., None], mix(rgb(255, 178, 92), rgb(255, 238, 196), step(.4, .05, r)), glass)
        bc = mix(bc, rgb(52, 50, 48), cage)
        return bc, 2 * step(.46, .43, r) - 1.4 * glass + 2 * cage, mix(.6, .12, glass), .5 * step(.6, .7, g) * (1 - glass), glass * (1 - cage) * (.45 + .55 * step(.4, .0, r))
    if name == "soot":
        bc = mix(mix(rgb(38, 34, 32), rgb(72, 64, 56), f), rgb(116, 100, 84), step(.6, .85, g) * .6)
        return bc, 1.5 * f + g, .84 + .2 * (g - .5) - .2 * step(.6, .8, f), z, z
    if name == "paint_white":                                                    # lime-washed boards / blackout stripe paint on posts
        zz, bc, ro, me = boards(n, n, 4, seed + 2, [(112, 98, 78), (92, 80, 62)])
        p = step(.40, .47, fbm(n, 8, seed + 5, 6, .62)) * step(.5, 1.4, zz)
        return mix(bc, mix(rgb(196, 190, 172), rgb(150, 140, 118), f), p * .95), zz + .3 * p, mix(ro, .62, p), me, z
    # chart: drawing sheets and lists pinned to a board
    bc, h = mix(rgb(96, 76, 52), rgb(122, 98, 66), g), .3 * g
    r = rng(seed + 6)
    for _ in range(9):
        cx, cy, w, l = r.uniform(.12, .88), r.uniform(.12, .88), r.uniform(.07, .15), r.uniform(.08, .16)
        ins = (np.abs(xx / n - cx) < w) & (np.abs(yy / n - cy) < l)
        c = [rgb(206, 196, 166), rgb(178, 190, 196), rgb(196, 176, 134)][r.integers(3)] * (.8 + .3 * f)[..., None]
        line = ins & (((yy / n * 60) % 1) < .28) & (fbm(n, 24, seed + 7, 2) > .42)
        bc, h = np.where(ins[..., None], np.where(line[..., None], c * .45, c), bc), np.where(ins, h.max() + .3, h)
    return bc, h, .82 + .14 * (g - .5) - .2 * step(.55, .8, f), z, z


def atlas(n=2048):
    c = n // 4
    out = [np.zeros((n, n, 3))] + [np.zeros((n, n)) for _ in range(4)]
    for i, name in enumerate(CELLS):
        r, k = i // 4 * c, i % 4 * c
        for a, b in zip(out, atlas_cell(name, c)):
            a[r:r + c, k:k + c] = b
    fine = fbm(n, 150, 899, 4, .6)
    lit = (np.arange(n)[None, :] // c == 1) & (np.arange(n)[:, None] // c == 0)
    write("Atlas", out[0], out[1] * 1.5 + .75 * fine * ~lit, .30, out[2], out[3], size=n, alpha=out[4])


SETS = dict(Stone=stone, Brick=brick, Infill=infill, Slate=slate, Pantile=pantile, Felt=felt, Timber=timber, Metal=metal, Ballast=ballast, Scrap=scrap, Rubble=rubble, Floor=floor, Mud=mud, Setts=setts, Atlas=atlas)

if __name__ == "__main__":
    todo = sys.argv[1:] or list(SETS)
    if len(todo) > 1:
        from multiprocessing import Pool
        with Pool(2) as pool:
            pool.map(subprocess.call, [[sys.executable, __file__, k] for k in todo])
    else:
        SETS[todo[0]]()
    json.dump([dict(name="VEL_WS_" + k, base=OUT + "T_VEL_WS_%s_BC.png" % k, normal=OUT + "T_VEL_WS_%s_N.png" % k, orm=OUT + "T_VEL_WS_%s_ORM.png" % k, has_metal=k in ("Metal", "Scrap", "Atlas")) for k in SETS],
              open(OUT + "sets.json", "w"), indent=1)
