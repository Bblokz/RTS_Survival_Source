"""T_VEL_Decoy_Timber: 2048 px = 4.096 m along the grain (tiles in u). Lanes across; LANES is what decoy_kit.py cuts its boards from."""
import sys
import numpy as np
from texlib import *

W, MM = 2048, 2.0
# name: (first row, rows). Boards 168 mm = 84 px, poles 512 mm round = 256 px, squared timber 128 px
LANES, _y = {}, 0
for _n, _h in ([("new%d" % i, 84) for i in range(3)] + [("old%d" % i, 84) for i in range(4)] + [("tar%d" % i, 84) for i in range(2)] +
               [("lime", 84), ("red", 84), ("green", 84)] + [("pole_tar", 256), ("pole_new", 256), ("pole_old", 200), ("beam_old", 100), ("beam_new", 100), ("ends", 128)]):
    LANES[_n] = (_y, _h)
    _y += _h


def grain(h, seed, knots, rings=9.0, wild=1.0):
    """Cut through a log: ring phase, knot mask. Knots push the rings aside."""
    yy = (np.arange(h, dtype=np.float32) / h)[:, None] * np.ones((1, W), np.float32)
    f = yy * rings + noise((h, W), seed, 3.2, sx=0.45, sy=2.2) * 0.8 * wild + noise((h, W), seed + 1, 2, sx=0.2, sy=6) * 0.10
    knot = np.zeros((h, W), np.float32)
    rng = np.random.default_rng(seed + 2)
    xx = np.arange(W, dtype=np.float32)[None, :]
    for _ in range(knots):
        kx, ky, r = rng.uniform(0, W), rng.uniform(0.15, 0.85) * h, rng.uniform(5, 13)
        dx = (xx - kx + W / 2) % W - W / 2
        dy = np.arange(h, dtype=np.float32)[:, None] - ky
        d2 = (dx / 2.6) ** 2 + dy ** 2
        f += np.sign(dy) * 2.4 * np.exp(-d2 / (2 * (r * 2.1) ** 2))
        kd = np.sqrt((dx / 1.25) ** 2 + dy ** 2) / r
        knot = np.maximum(knot, 1 - ramp(kd, 0.75, 1.05))
        f = np.where(kd < 1, kd * 4, f)
    p = f - np.floor(f)
    late = ramp(p, 0.35, 0.92) * (1 - ramp(p, 0.94, 1.0))      # late wood: slow rise, sharp end
    return late, knot, f


def old_rough(late, fibre, cloud, seed, wear=1.0):
    """Weathered wood: the hard late wood stands up and is rubbed smooth, the washed-out soft wood between it is dull; more so where hands, boots and rope passed. Never below .66: wet shine would mirror the moon."""
    worn = ramp(noise(late.shape, seed, 2.2, sx=0.35) + 0.35 * cloud, 0.1, 1.6) * wear
    return np.clip(0.925 - (0.10 + 0.09 * worn) * late - 0.05 * worn + 0.028 * fibre + 0.022 * cloud, 0.66, 0.97)


def cracks(h, seed, amount, width=1.0):
    n = noise((h, W), seed, 1.6, sx=0.06 * width, sy=3.0)
    m = noise((h, W), seed + 1, 3, sx=0.6)
    return ramp(n * 0.9 + m * 0.5, 2.35 - amount, 2.75 - amount)


def nails(s, xs, ys, seed, rust=1.0, r=4.2):
    """Nail heads: small, bright where the hammer hit, with a rust run below (down = +y)."""
    h = s.shape[0]
    rng = np.random.default_rng(seed)
    yy, xx = np.mgrid[0:h, 0:W].astype(np.float32)
    for x0 in xs:
        for y0 in ys:
            x, y = x0 + rng.uniform(-5, 5), y0 * h + rng.uniform(-2, 2)
            x1, x2, y1, y2 = int(max(x - 60, 0)), int(min(x + 60, W)), int(max(y - 20, 0)), int(min(y + 60, h))
            sl = np.s_[y1:y2, x1:x2]
            dx, dy = xx[sl] - x, yy[sl] - y
            run = np.exp(-(dx / (4 + 0.12 * np.maximum(dy, 0))) ** 2) * np.exp(-np.maximum(dy, 0) / 26) * (dy > -4) * rust * rng.uniform(0.3, 0.9)
            stain = np.exp(-(dx ** 2 / 180 + dy ** 2 / 60)) * 0.6 * rust
            k = np.clip(run + stain, 0, 0.85)
            s.c[sl] = mix(s.c[sl], rgb(0.24, 0.13, 0.075), k)
            d = np.hypot(dx, dy)
            head = 1 - ramp(d, r - 0.8, r + 0.6)
            ring = ramp(d, r - 0.4, r + 1.2) * (1 - ramp(d, r + 1.5, r + 4))
            s.h[sl] += head * 1.6 - ring * 1.1
            s.c[sl] = mix(s.c[sl], rgb(0.44, 0.41, 0.38) * rng.uniform(0.8, 1.2), head)
            s.m[sl] = s.m[sl] * (1 - head) + head * 0.95
            s.r[sl] = s.r[sl] * (1 - head) + head * 0.42


def board(kind, h, seed):
    s = Sheet(h, W, MM)
    late, knot, f = grain(h, seed, 5 if kind != "new" else 7)
    fibre = noise((h, W), seed + 5, 1.0, sx=0.05, sy=2)
    cloud = noise((h, W), seed + 6, 2.6, sx=0.5)
    fleck = noise((h, W), seed + 7, 0.6, sx=0.12)
    yy = (np.arange(h, dtype=np.float32) / (h - 1))[:, None]
    crk = cracks(h, seed + 8, {"new": 0.1, "old": 1.0, "tar": 0.6}.get(kind, 0.75))
    if kind == "new":
        s.c[:] = rgb(0.70, 0.565, 0.395)
        s.c = mix(s.c, rgb(0.545, 0.385, 0.235), late * 0.75)
        s.c *= (1 + 0.035 * fibre + 0.05 * cloud)[..., None]
        saw = np.sin(np.arange(W, dtype=np.float32) * 2 * np.pi / 6.4 + 2 * noise((h, W), seed + 9, 3)) * ramp(noise((h, W), seed + 10, 3), -0.3, 0.8)
        s.h += late * 0.5 + 0.10 * saw + 0.10 * fibre
        s.r[:] = 0.68 - 0.08 * late
        s.lay(knot, rgb(0.33, 0.185, 0.09), 0.5)
        resin = ramp(noise((h, W), seed + 11, 2.4, sx=0.35), 1.9, 2.4)
        s.lay(resin * 0.7, rgb(0.50, 0.29, 0.10), 0.32, up=0.3)
        grey = ramp(noise((h, W), seed + 12, 2.2, sx=0.4), 0.7, 2.0) * 0.55         # a wet winter is already in it
        s.lay(grey, rgb(0.47, 0.42, 0.35))
    else:
        s.c[:] = rgb(0.485, 0.455, 0.41) * np.random.default_rng(seed).uniform(0.82, 1.18)
        s.c = mix(s.c, rgb(0.25, 0.215, 0.18), late * 0.62)
        s.c = mix(s.c, rgb(0.44, 0.31, 0.19), ramp(noise((h, W), seed + 12, 2.4, sx=0.3), 0.3, 2.0) * 0.6)    # brown where rain does not reach
        s.c *= (1 + 0.075 * fibre + 0.09 * cloud + 0.03 * fleck)[..., None]
        s.h += late * 1.35 + 0.28 * fibre                                          # the soft wood is washed out
        s.r[:] = old_rough(late, fibre, cloud, seed + 41)
        s.lay(knot, rgb(0.17, 0.125, 0.09), 0.7, up=1.3)
    s.h -= crk * 4.0
    s.c = mix(s.c, rgb(0.07, 0.055, 0.045), crk * 0.85)
    if kind != "new":
        s.r = s.r * (1 - crk) + 0.97 * crk
    if kind == "tar":
        thin = noise((h, W), seed + 20, 2.0, sx=0.25) + 0.45 * late - 0.5 * crk
        cover = 1 - ramp(thin, 0.55, 1.5)
        brush = noise((h, W), seed + 21, 1.2, sx=0.03, sy=2.5)
        s.lay(cover * 0.96, rgb(0.085, 0.075, 0.068), 0.44, up=0.5)
        s.c *= (1 + 0.16 * brush * cover)[..., None]
        s.r += cover * 0.10 * brush
        s.h += cover * 0.20 * brush
        bloom = ramp(noise((h, W), seed + 22, 2.4), 0.5, 2.0) * cover                 # old tar goes brown-grey
        s.lay(bloom * 0.55, rgb(0.27, 0.235, 0.20), 0.82)
    if kind in ("lime", "red", "green"):
        paint = {"lime": rgb(0.74, 0.715, 0.64), "red": rgb(0.40, 0.165, 0.115), "green": rgb(0.235, 0.27, 0.185)}[kind]
        lost = noise((h, W), seed + 20, 1.7, sx=0.28) + 0.55 * late + 1.2 * crk + 0.5 * fibre
        cover = 1 - ramp(lost, 0.75, 1.05)
        lip = np.clip(cover - blur(cover, 2.0), 0, 1)
        s.lay(cover, paint, {"lime": 0.88, "red": 0.62, "green": 0.58}[kind], up=0.55)
        s.c *= (1 + (0.05 * cloud + 0.06 * noise((h, W), seed + 21, 1, sx=0.04, sy=2)) * cover)[..., None]
        s.h += lip * 0.8
        s.c = mix(s.c, s.c * 0.55, ramp(noise((h, W), seed + 23, 2.2, sx=1.5, sy=0.6), 0.8, 2.2) * 0.7)
    # nails every 0.8 m (joists), dirt at the lower edge, cupping, rounded and chipped edges
    xs = [205 + 410 * i for i in range(5)]
    nails(s, xs, (0.24, 0.76), seed + 30, rust=0.35 if kind == "new" else 1.0)
    edge = np.minimum(yy, 1 - yy) * h
    chip = ramp(noise((h, W), seed + 31, 1.6, sx=0.4), 1.0, 2.2) * 5
    fall = 1 - ramp(edge, 0.5 + chip, 5.5 + chip)
    s.h += (4 * yy * (1 - yy)) * (1.0 if kind == "new" else -1.6) - fall * 5.5
    if kind == "new":
        s.c = mix(s.c, rgb(0.42, 0.31, 0.195), fall * 0.6)
    else:
        s.c = mix(s.c, rgb(0.11, 0.092, 0.075), fall * 0.65)
        moss = ramp(noise((h, W), seed + 33, 1.8), 1.2, 2.2) * ramp(1 - yy, 0.55, 1.0)
        s.lay(moss * 0.8, rgb(0.215, 0.235, 0.105), 0.97, up=0.9)
    return s


def pole(kind, h, seed):
    s = Sheet(h, W, MM)
    fibre = noise((h, W), seed, 1.2, sx=0.03, sy=1.6)
    cloud = noise((h, W), seed + 1, 2.6, sx=0.4)
    late, knot, _ = grain(h, seed + 2, 9, rings=16, wild=0.7)
    crk = cracks(h, seed + 3, {"tar": 1.05, "old": 1.25, "new": 0.35}[kind], 0.7)
    base = {"tar": rgb(0.215, 0.165, 0.125), "old": rgb(0.44, 0.40, 0.35), "new": rgb(0.62, 0.495, 0.35)}[kind]
    s.c[:] = base
    s.c = mix(s.c, base * 0.55, late * 0.5)
    s.c *= (1 + 0.09 * fibre + 0.10 * cloud)[..., None]
    s.h += late * 0.9 + fibre * 0.45
    s.r[:] = {"tar": 0.62, "old": 0.88, "new": 0.74}[kind]
    if kind == "old":
        s.r[:] = old_rough(late, fibre, cloud, seed + 41, wear=0.8)
    s.lay(knot, base * 0.45, 0.6, up=2.2)
    if kind == "tar":                                      # creosote runs, sun-bleached side
        run = ramp(noise((h, W), seed + 5, 1.5, sx=0.05, sy=1.2), 0.2, 1.4)
        s.lay(run * 0.85, rgb(0.075, 0.060, 0.050), 0.36, up=0.35)
        yy = np.arange(h, dtype=np.float32)[:, None] / h
        sun = ramp(np.cos((yy - 0.3) * 2 * np.pi), 0.1, 1.0) * ramp(cloud, -1.2, 1.2)
        s.lay(sun * 0.6, rgb(0.385, 0.335, 0.28), 0.9)
    if kind == "new":                                      # draw-knife facets with bark left between them
        bark = ramp(noise((h, W), seed + 6, 2.0, sx=0.22), 0.7, 1.05)
        s.lay(bark, rgb(0.255, 0.165, 0.105), 0.93, up=2.4)
        s.h += bark * 0.9 * noise((h, W), seed + 7, 1.2, sx=0.4)
        s.c *= (1 + 0.16 * bark * noise((h, W), seed + 7, 1.2, sx=0.4))[..., None]
        s.h += 0.8 * np.abs(noise((h, W), seed + 8, 2.4, sx=0.12))
    s.h -= crk * 6
    s.c = mix(s.c, rgb(0.05, 0.04, 0.032), crk * 0.9)
    # iron: a band with bolt every tile, staples
    for x, w2 in ((512, 13), (1536, 9)):
        band = np.zeros((h, W), np.float32)
        band[:, x - w2:x + w2] = 1
        rust = ramp(noise((h, W), seed + 9, 1.4), -0.7, 0.5)
        s.lay(band, mix(np.broadcast_to(rgb(0.42, 0.40, 0.38), s.c.shape), rgb(0.27, 0.145, 0.085), rust), None, None, up=3.0)
        s.r = np.where(band > 0, 0.42 + 0.45 * rust, s.r)
        s.m = np.where(band > 0, 0.95 * (1 - rust), s.m)
        s.c = mix(s.c, rgb(0.18, 0.095, 0.055), blur(band, (1, 14)) * (1 - band) * 0.55)
    return s


def beam(kind, h, seed):
    s = board("new" if kind == "new" else "old", h, seed)
    adze = np.abs(noise((h, W), seed + 40, 2.2, sx=1.4, sy=0.7))
    s.h += adze * (0.9 if kind == "old" else 0.25)
    return s


def ends(h, seed):
    """Sawn ends: discs of h px (rings, heart cracks), four ages, four times."""
    s = Sheet(h, W, MM)
    yy, xx = np.mgrid[0:h, 0:h].astype(np.float32) - h / 2 + 0.5
    for i in range(W // h // 2):
        n1, n2 = noise((h, h), seed + i, 3) * 3.0, noise((h, h), seed + 50 + i, 1.0)
        rad = np.hypot(yy, xx) + n1
        ang = np.arctan2(yy, xx)
        late = ramp((rad / (5.2 + 0.7 * (i % 3))) % 1, 0.3, 0.95)
        base = (rgb(0.69, 0.53, 0.34), rgb(0.40, 0.36, 0.31), rgb(0.16, 0.125, 0.10), rgb(0.52, 0.40, 0.27))[i % 4]
        c = mix(np.broadcast_to(base, (h, h, 3)), base * 0.6, late * 0.7) * (1 + 0.06 * n2)[..., None]
        hh = late * 0.9
        rng = np.random.default_rng(seed + i)
        for k in range(5):
            a0, ln = rng.uniform(-np.pi, np.pi), rng.uniform(0.4, 0.95) * h / 2
            off = np.abs(np.angle(np.exp(1j * (ang - a0 - n1 * 0.02)))) * np.maximum(rad, 1)
            ck = (1 - ramp(off, 0.6, 2.4)) * (1 - ramp(rad, ln * 0.8, ln))
            hh = hh - ck * 5
            c = mix(c, rgb(0.05, 0.04, 0.03), ck * 0.9)
        x = i * h
        s.c[:, x:x + h], s.h[:, x:x + h] = c, hh
        s.r[:, x:x + h] = np.clip(0.94 - 0.11 * late + 0.03 * n2, 0.70, 0.97)             # end grain: rings, the open wood drinks the light
    # second half: flat iron with bolts, for brackets, shoes and straps
    x0 = W // 2
    yy, xx = np.mgrid[0:h, 0:W - x0].astype(np.float32)
    n, b = noise((h, W), seed + 90, 1.7)[:, x0:], noise((h, W), seed + 91, 1.0)[:, x0:]
    rust = ramp(n + 0.3 * b, 0.35, 0.95)
    s.c[:, x0:] = mix(rgb(0.45, 0.435, 0.42) * (1 + 0.07 * b)[..., None], rgb(0.30, 0.165, 0.095) * (1 + 0.15 * b)[..., None], rust)
    s.m[:, x0:], s.r[:, x0:] = 0.96 * (1 - rust), 0.38 + 0.5 * rust
    hh = 0.5 * b * rust + 0.8 * rust
    for k in range(8):
        for y0 in (h * 0.28, h * 0.72):
            d = np.hypot(xx - 64 - 128 * k, yy - y0)
            hh = hh + (1 - ramp(d, 9, 11)) * 6 + (1 - ramp(d, 14, 15.5)) * 1.5
            s.c[:, x0:] = mix(s.c[:, x0:], rgb(0.13, 0.085, 0.06), np.exp(-((d - 16.5) / 2.5) ** 2) * 0.8)
    edge = np.minimum(yy, h - 1 - yy)
    s.h[:, x0:] = hh - 4 * (1 - ramp(edge, 0, 4))
    return s


def build():
    t = Sheet(W, W, MM)
    seeds = {n: 100 * i + 11 for i, n in enumerate(LANES)}
    for name, (y, h) in LANES.items():
        kind = name.rstrip("0123456789")
        if kind.startswith("pole"):
            p = pole(kind[5:], h, seeds[name])
        elif kind.startswith("beam"):
            p = beam(kind[5:], h, seeds[name])
        elif kind == "ends":
            p = ends(h, seeds[name])
        else:
            p = board(kind, h, seeds[name])
        t.put(p, y)
    print("rows used", max(y + h for y, h in LANES.values()))
    rest = max(y + h for y, h in LANES.values())
    if rest < W:
        t.put(board("old", W - rest, 9001), rest)
    t.finish("T_VEL_Decoy_Timber", relief=1.0, ao_mm=2.5, size_orm=1024)


if __name__ == "__main__":
    build()
    lit("T_VEL_Decoy_Timber", "V:/RR_Velbert/decoy/pics/tex_timber.jpg", scale=0.5)
    lit("T_VEL_Decoy_Timber", "V:/RR_Velbert/decoy/pics/tex_timber_crop.jpg", crop=(0, 0, 1024, 1024))
