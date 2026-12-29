"""T_VEL_Decoy_Ground (2048): ballast, craters painted on tarpaulins, painted road, cable run, scorch, cinder. Base colour alpha = shape. GROUND = pixel boxes (x, y, w, h)."""
from texlib import *

N = 2048
GROUND = {"ballast": (0, 0, 2048, 512), "crater1": (0, 512, 768, 768), "crater2": (768, 512, 640, 640), "scorch": (1408, 512, 640, 640), "road": (0, 1280, 2048, 384), "cable": (0, 1664, 2048, 192),
          "cinder": (0, 1856, 2048, 192)}


def stones(h, w, cell, seed, mm):
    """Ballast: a pile of broken stones, each with its own tone, tilt and height."""
    rng = np.random.default_rng(seed)
    hh, idx, tones = np.full((h, w), -9.0, np.float32), np.zeros((h, w), int), []
    for i in range(int(h * w / cell ** 2 * 2.6)):
        cx, cy, r = rng.uniform(0, w), rng.uniform(0, h), cell * rng.uniform(0.42, 0.85)
        a, asp, b, k = rng.uniform(0, np.pi), rng.uniform(0.6, 0.95), int(r * 1.5) + 2, rng.integers(5, 8)
        yy, xx = np.mgrid[-b:b + 1, -b:b + 1].astype(np.float32)
        u, v = xx * np.cos(a) + yy * np.sin(a), (-xx * np.sin(a) + yy * np.cos(a)) / asp
        th = np.arctan2(v, u) * k / (2 * np.pi)
        d = np.hypot(u, v) / (r * (0.93 - 0.07 * np.cos((th - np.round(th)) * 2 * np.pi)))          # broken outline with corners
        top = np.minimum(1.5 * (1 - d), 0.55 + 0.25 * (u * rng.uniform(-1, 1) + v * rng.uniform(-1, 1)) / r) * r * mm * 0.8 + rng.uniform(0, 1) * cell * mm * 0.35
        iy, ix = int(cy) + np.arange(-b, b + 1), (int(cx) + np.arange(-b, b + 1)) % w
        ok = (iy >= 0) & (iy < h)
        sub, t = np.ix_(iy[ok], ix), np.where(d < 1, top, -99)[ok]
        win = t > hh[sub]
        hh[sub], idx[sub] = np.where(win, t, hh[sub]), np.where(win, i, idx[sub])
        tones.append((rng.uniform(0.62, 1.3), rng.random()))
    t = np.array(tones, np.float32)
    return hh, t[idx, 0], t[idx, 1]


def disc(q, seed, r0, r1, rough):
    h, w = q.shape
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    d = np.hypot((x - w / 2) / (w / 2), (y - h / 2) / (h / 2))
    return d, np.arctan2(y - h / 2, x - w / 2), 1 - ramp(d + rough * q.noise(seed, 2.2, lo=2), r0, r1)


def painted_crater(size, seed):
    """A bomb crater painted on a pegged tarpaulin: sewn strips, hem, ropes, a dark middle and a thin broken rim of dirty chalk (never more than 1.5 times the grass in light)."""
    q = Sheet(size, size, 8.0)
    rng = np.random.default_rng(seed)
    y, x = (np.mgrid[0:size, 0:size].astype(np.float32) / size - 0.5) * 2
    n, br, g = q.noise(seed + 1, 2.0), q.noise(seed + 2, 1.2), q.noise(seed + 3, 0.6)
    soft = q.noise(seed + 4, 2.8, lo=2)
    px = 2.0 / size
    half = 0.80
    pegs = np.linspace(-half, half, 6)
    sag = lambda t: 0.030 * np.abs(np.sin((t + half) / (2 * half) * 5 * np.pi))                          # noqa: E731  the edge hangs in between two pegs
    edge = np.minimum(half - sag(y) - np.abs(x), half - sag(x) - np.abs(y)) + 0.006 * soft
    # cloth: five strips, each of another age
    strip = np.clip(((x + 0.012 * soft + half) / (2 * half) * 5).astype(int), 0, 4)
    tones = np.stack([rgb(0.315, 0.300, 0.235), rgb(0.355, 0.330, 0.265), rgb(0.285, 0.285, 0.235), rgb(0.340, 0.305, 0.240), rgb(0.300, 0.290, 0.245)])[rng.permutation(5)]
    q.c = tones[strip] * (1 + 0.10 * n + 0.06 * g)[..., None]
    q.r[:] = 0.93
    # paint
    ang = np.arctan2(y, x)
    d = np.hypot(x * 1.04, y) + 0.030 * soft + 0.012 * br
    rays = ramp(np.sin(ang * 11 + 2.2 * soft) + 0.6 * br, 0.7, 1.4) * ramp(d, 0.42, 0.50) * (1 - ramp(d, 0.55, 0.74))
    q.lay(rays * 0.55, rgb(0.215, 0.185, 0.150), 0.95)                                                   # thrown earth: dark, not white
    rim = np.exp(-((d - 0.455) / 0.038) ** 2)
    broken = ramp(q.noise(seed + 6, 2.0, lo=5) + 0.45 * br, -0.75, 0.45)
    q.lay(rim * broken * (0.70 + 0.25 * np.cos(ang + 2.4)), rgb(0.475, 0.450, 0.385) * (1 + 0.06 * br)[..., None], 0.96, up=0.6)
    pit = 1 - ramp(d, 0.375, 0.435)
    q.lay(pit * 0.93, rgb(0.120, 0.108, 0.095) * (1 + 0.18 * br)[..., None], 0.80, up=0.6)
    q.lay(pit * ramp(np.cos(ang + 2.4 + np.pi) * d * 2.4, 0.15, 0.75) * 0.6, rgb(0.245, 0.210, 0.165), 0.9)     # the painted slope in the light
    # brush strokes, seams, creases, hem
    q.lay(ramp(q.noise(seed + 8, 1.2, sx=0.10, sy=2.2), 0.8, 1.8) * 0.18, rgb(0.20, 0.18, 0.15))
    for i in range(1, 5):
        s = x + 0.012 * soft + half - i * 2 * half / 5
        q.lay(np.exp(-(s / (2.2 * px)) ** 2) * 0.7, rgb(0.12, 0.11, 0.095), 0.95)
        q.h += 9 * np.exp(-((s - 5 * px) / (4 * px)) ** 2)
    q.relief(q.noise(seed + 9, 2.4, lo=3, hi=40), 0.17)
    q.relief(q.noise(seed + 10, 2.2, lo=3, sx=0.25, sy=1.6), 0.13)
    q.relief(g, 0.06)
    hem = np.exp(-((edge - 0.022) / 0.012) ** 2)
    q.h += 14 * hem
    q.lay(hem * 0.55, rgb(0.41, 0.385, 0.32), 0.93)
    q.lay(np.exp(-((edge - 0.045) / (2.0 * px)) ** 2) * 0.6, rgb(0.13, 0.12, 0.10))
    # earth trodden over it, and holes
    mud = ramp(q.noise(seed + 11, 2.0) + 0.3 * g, 0.7, 1.7)
    q.lay(mud * 0.7, rgb(0.205, 0.165, 0.125) * (1 + 0.15 * g)[..., None], 0.96)
    torn = ramp(q.noise(seed + 7, 2.2, lo=4) + 0.25 * g, 2.0, 2.25)
    q.a = ramp(edge, 0, 2.5 * px) * (1 - torn)
    # ropes and pegs, outside the cloth
    for side in range(4):
        for t in pegs[:-1]:
            u, v = (x, y) if side % 2 == 0 else (y, -x)
            v = v if side < 2 else -v
            t1 = t + rng.uniform(-0.03, 0.03)
            along = np.clip((v - (half - 0.03)) / 0.115, 0, 1)
            rope = np.exp(-((u - t - (t1 - t) * along) / (2.4 * px)) ** 2) * (v > half - 0.03) * (v < half + 0.095)
            peg = ((np.abs(u - t1) < 4.5 * px) & (np.abs(v - half - 0.105) < 13 * px)).astype(np.float32)
            q.lay(rope, rgb(0.42, 0.37, 0.28), 0.95, up=8)
            q.lay(peg, rgb(0.40, 0.30, 0.20) * (1 + 0.2 * br)[..., None], 0.85, up=40)
            q.a = np.maximum(q.a, np.maximum(ramp(rope, 0.3, 0.6), peg))
    return q


def rows(h):
    return np.arange(h, dtype=np.float32)[:, None]


def ballast():
    """12.3 x 3.1 m; the stones thin out to both sides."""
    q = Sheet(512, N, 6.0)
    hh, tone, pick = stones(512, N, 11, 3000, 6.0)
    n = q.noise(3001, 2.2)
    pal = np.stack([rgb(0.36, 0.345, 0.33), rgb(0.30, 0.255, 0.22), rgb(0.45, 0.425, 0.385), rgb(0.21, 0.205, 0.21), rgb(0.35, 0.235, 0.17)])
    q.c = pal[np.clip((pick * 5).astype(int), 0, 4)] * (tone * (1 + 0.10 * n))[..., None]
    q.h = np.maximum(hh, 0) * 0.9
    q.r = 0.60 + 0.30 * pick
    q.lay(ramp(q.cavity(4), 2, 14) * 0.85, rgb(0.085, 0.076, 0.068), 0.97)
    q.lay(ramp(n + 0.4 * q.noise(3002, 1.2), 0.9, 1.9) * 0.7, rgb(0.13, 0.108, 0.09), 0.42)
    y = rows(512)
    q.lay(np.exp(-((np.abs(y - 256) - 90) / 26) ** 2) * ramp(n, -1, 0.8) * 0.45, rgb(0.33, 0.185, 0.11), 0.9)      # rust dust under the rails
    side = np.minimum(y, 511 - y) / 120 + 0.42 * (tone - 0.95) + 0.11 * n
    q.a = np.where(hh > 0, ramp(side, 0.18, 0.24), ramp(side, 0.55, 0.75)).astype(np.float32)
    return q


def scorch():
    q = Sheet(640, 640, 12.0)
    _d, _a, inside = disc(q, 3200, 0.35, 0.98, 0.16)
    n, g = q.noise(3201, 1.8), q.noise(3202, 0.8)
    q.c[:] = rgb(0.085, 0.077, 0.071) * (1 + 0.2 * g)[..., None]
    q.lay(ramp(n + 0.4 * g, 0.5, 1.6) * 0.75, rgb(0.42, 0.405, 0.38), 0.97, up=6)
    q.lay(ramp(-n + 0.4 * g, 1.0, 1.9) * 0.7, rgb(0.27, 0.175, 0.115), 0.95)
    q.relief(q.noise(3203, 1.4, lo=6), 0.22)
    q.a = inside * (0.92 + 0.08 * g)
    return q


def road():
    """A road that is only paint and cinder: tar in several coats, two worn wheel lanes, cracks with grass in them, a chalk edge of which half is gone, turf that grows in from both sides."""
    q = Sheet(384, N, 12.0)
    n, g, b = q.noise(3300, 2.4, lo=2), q.noise(3301, 0.7), q.noise(3302, 1.2, sx=0.08, sy=2.4)
    wide = q.noise(3310, 2.6, lo=2, hi=14)
    y = rows(384) + 9 * q.noise(3303, 2.4, sx=0.4)
    q.c[:] = rgb(0.285, 0.258, 0.220) * (1 + 0.10 * b + 0.10 * n + 0.09 * g)[..., None]
    q.lay(ramp(wide, 0.25, 0.95) * 0.85, rgb(0.375, 0.335, 0.275) * (1 + 0.10 * g + 0.06 * b)[..., None], 0.95)      # trodden dry clay
    q.lay(ramp(-wide + 0.35 * n, 0.55, 1.15) * 0.88, rgb(0.140, 0.128, 0.115) * (1 + 0.10 * g)[..., None], 0.62)      # fresh coat of tar
    # squares of felt laid over holes
    yy, xx = np.mgrid[0:384, 0:N].astype(np.float32)
    rng = np.random.default_rng(3320)
    for cx in np.linspace(90, N - 90, 9):
        cx, cy, w, h = cx + rng.uniform(-60, 60), rng.uniform(110, 270), rng.uniform(34, 80), rng.uniform(26, 52)
        d = np.minimum(w - np.abs(xx - cx + 0.12 * (yy - cy)), h - np.abs(yy - cy)) + 3 * n
        patch = ramp(d, 0, 2.5)
        q.lay(patch * 0.85, rgb(0.175, 0.170, 0.150) * (rng.uniform(0.8, 1.35) * (1 + 0.10 * g))[..., None], 0.85, up=5)
        q.lay(np.exp(-((d - 2) / 2.2) ** 2) * 0.6, rgb(0.085, 0.080, 0.072))
    for lane in (128, 262):                                                                       # wheels
        m = np.exp(-((y - lane) / 24) ** 2) * ramp(n + 0.4 * b, -1.3, 0.6)
        q.lay(m * 0.60, rgb(0.170, 0.142, 0.112) * (1 + 0.12 * b)[..., None], 0.80)
        q.h -= 16 * m
    # cracks: borders of irregular plates, only in some places
    from scipy.spatial import cKDTree
    crack = np.zeros(q.shape, np.float32)
    wx, wy = 9 * q.noise(3331, 1.8, lo=10), 9 * q.noise(3332, 1.8, lo=10)
    for i, (count, wide_px, lo) in enumerate(((95, 1.5, 0.05), (520, 1.0, 0.75))):
        p = rng.uniform((-20, 0), (404, N), (count, 2))
        p = np.concatenate([p, p + (0, N), p - (0, N)])                                          # tiles along the road
        d, _ = cKDTree(p).query(np.stack([(yy + wy).ravel(), (xx + wx).ravel()], 1), k=2, workers=8)
        gap = (d[:, 1] - d[:, 0]).reshape(384, N).astype(np.float32)
        crack = np.maximum(crack, np.exp(-(gap / (2 * wide_px)) ** 2) * ramp(q.noise(3340 + i, 2.0, lo=2) + 0.5 * b, lo, lo + 0.6))
    q.lay(crack * 0.92, rgb(0.060, 0.054, 0.046), 0.97)
    q.h -= 14 * crack
    q.relief(q.noise(3304, 1.8, lo=5), 0.17)
    q.relief(g, 0.08)
    # chalk: thin, dirty, half of it gone
    stay = ramp(q.noise(3350, 2.2, lo=4, sx=0.8) + 0.35 * g, -0.45, 0.35)
    for at in (56, 328):
        q.lay(np.exp(-((y - at) / 6.5) ** 2) * stay * 0.85, rgb(0.490, 0.455, 0.380) * (1 + 0.10 * g)[..., None], 0.95, up=0.6)
    # turf: eats 10 to 60 cm into both edges, stands in the cracks and in worn places
    tuft = 13 * q.noise(3351, 1.7, lo=8) + 9 * q.noise(3352, 0.9, lo=50)
    edge = np.minimum(yy - 30, 354 - yy) - 4 + tuft * 0.8
    near = 1 - ramp(edge, 4, 34)
    q.lay(near * 0.75, rgb(0.215, 0.180, 0.135) * (1 + 0.16 * g)[..., None], 0.96)                 # earth washed over the rim
    worn = ramp(q.noise(3305, 1.8, lo=3) + 0.35 * g, 1.65, 2.1)
    grass = np.maximum(worn, ramp(crack * 1.2 + 0.5 * q.noise(3353, 1.4, lo=6) + 0.2 * g, 1.5, 1.8))
    q.a = ramp(edge, 0, 5) * (1 - grass)
    return q


def cable():
    """Turned earth, and a lead cable that surfaces here and there."""
    q = Sheet(192, N, 6.0)
    n, g = q.noise(3400, 2.0), q.noise(3401, 1.0)
    y = rows(192) - 96 + 12 * q.noise(3402, 3.0, sx=0.35, sy=0.01)[:1]
    q.c[:] = rgb(0.225, 0.175, 0.125) * (1 + 0.18 * g + 0.15 * n)[..., None]
    q.lay(ramp(q.noise(3403, 1.2, lo=20), 1.1, 1.6) * 0.8, rgb(0.42, 0.37, 0.295), 0.95, up=12)
    q.relief(g, 0.30)
    q.h += 26 * np.exp(-(y / 34) ** 2) * (1 + 0.3 * n)
    up = ramp(q.noise(3404, 2.8, sx=0.3, sy=0.01)[:1], -0.1, 0.25)
    q.lay(np.exp(-(y / 6.5) ** 6) * up, rgb(0.105, 0.10, 0.10) * (1 + 0.15 * g)[..., None], 0.5, 0, up=18)
    q.lay(np.exp(-((y + 2) / 2.4) ** 2) * up * 0.6, rgb(0.33, 0.32, 0.31), 0.4)
    q.a = ramp(70 - np.abs(y) + 14 * g + 9 * n, 0, 22) * 0.96
    return q


def cinder():
    q = Sheet(192, N, 6.0)
    hh, tone, pick = stones(192, N, 7, 3500, 6.0)
    n = q.noise(3501, 2.0)
    q.c = np.stack([rgb(0.155, 0.145, 0.14), rgb(0.23, 0.205, 0.185), rgb(0.31, 0.225, 0.165)])[np.clip((pick * 3).astype(int), 0, 2)] * (tone * (1 + 0.12 * n))[..., None]
    q.h = np.maximum(hh, 0) * 0.7
    y = rows(192)
    q.a = ramp(np.minimum(y, 191 - y) / 40 + 0.21 * n + 0.3 * (tone - 1), 0.45, 0.7).astype(np.float32)
    return q


if __name__ == "__main__":
    s = Sheet(N, N, 8.0)
    s.a[:] = 0
    for name, q in (("ballast", ballast()), ("crater1", painted_crater(768, 3100)), ("crater2", painted_crater(640, 3150)), ("scorch", scorch()), ("road", road()), ("cable", cable()), ("cinder", cinder())):
        s.put(q, GROUND[name][1], GROUND[name][0])
    s.finish("T_VEL_Decoy_Ground", relief=1.0, ao_mm=9, ao_scale=(3, 8, 20), size_orm=1024, alpha=True)
    lit("T_VEL_Decoy_Ground", "V:/RR_Velbert/decoy/pics/tex_ground.jpg", scale=0.5)
