"""Cloth of the lie: T_VEL_Decoy_Cloth (brick painted on sewn canvas), T_VEL_Decoy_Tarp (patchwork of army tarpaulins and sackcloth),
T_VEL_Decoy_Felt (roofing felt with tarred laps). All 2048 px = 5.12 m, tile both ways, +v = downhill."""
import sys
from texlib import *

N, MM = 2048, 2.5
YY, XX = np.mgrid[0:N, 0:N].astype(np.float32)


def folds(s, seed, slope, vertical=True, width=1.0):
    """Tension folds: sharp crests with soft flanks, 10 to 60 cm apart, dying out and starting again."""
    a, b = (1.0 * width, 0.16) if vertical else (0.16, 1.0 * width)
    n = s.noise(seed, 2.0, sx=a, sy=b, lo=4, hi=26)
    big = s.noise(seed + 1, 3.2, sx=0.9, sy=0.6)
    where = 0.25 + 0.75 * ramp(big, -0.9, 0.9)
    crest = blur(np.exp(-np.abs(n) * 1.9), 3) * where
    s.relief(crest, slope)
    s.relief(s.noise(seed + 2, 2.4, sx=0.8, sy=0.5, lo=3, hi=14), slope * 0.55)
    return (crest - crest.mean()) * 1.6


def stitch(s, x, seed, colour, vertical=True, y0=0, y1=N):
    """A flat felled seam: a doubled edge, two rows of stitches, puckers."""
    c, l = (XX, YY) if vertical else (YY, XX)
    d = (c - x + N / 2) % N - N / 2 + 1.6 * noise((N, N), seed, 3)
    on = ((l >= y0) & (l < y1)).astype(np.float32)
    s.h += on * 2.2 * (ramp(d, -9, -7) - ramp(d, 6, 9))
    s.h -= on * 1.6 * np.exp(-((d - 9.5) / 2.5) ** 2)
    pucker = np.sin(l * 2 * np.pi / 21 + 1.8 * noise((N, N), seed + 1, 2)) * np.exp(-np.abs(d) / 17)
    s.h += on * 1.3 * pucker
    for off in (-5.5, 4.5):
        st = np.exp(-((d - off) / 1.3) ** 2) * ((l % 9) < 5.5) * on
        s.lay(st * 0.85, colour, up=0.5)
        s.h -= on * 0.5 * np.exp(-((d - off) / 2.4) ** 2)
    return d


def patch(s, cx, cy, w, h, seed, colour, thread, ang=0.0, rough=0.93):
    """A square of other cloth, sewn on by hand."""
    dx, dy = (XX - cx + N / 2) % N - N / 2, (YY - cy + N / 2) % N - N / 2
    ca, sa = np.cos(ang), np.sin(ang)
    u, v = dx * ca + dy * sa, -dx * sa + dy * ca
    e = np.minimum(w / 2 - np.abs(u), h / 2 - np.abs(v)) + 2.0 * noise((N, N), seed, 2.4)
    m = ramp(e, -0.8, 0.8)
    cl = noise((N, N), seed + 1, 2.2)
    s.lay(m, np.asarray(colour) * (1 + 0.09 * cl)[..., None], rough, 0, up=1.8)
    s.h += m * 1.4 * noise((N, N), seed + 2, 2.6)
    along = np.where(w / 2 - np.abs(u) < h / 2 - np.abs(v), v, u)
    st = (np.abs(e - 5) < 4.5) * ((along % 14) < 3.2)
    s.lay(st * 0.9, thread, up=0.7)
    s.h -= 1.2 * np.exp(-((e + 2) / 2.5) ** 2)
    return m


def eyelets(s, pts, seed):
    for x, y in pts:
        d = np.hypot((XX - x + N / 2) % N - N / 2, (YY - y + N / 2) % N - N / 2)
        ring = ramp(d, 2.6, 3.6) * (1 - ramp(d, 6.0, 7.2))
        s.lay(1 - ramp(d, 2.6, 3.4), rgb(0.03, 0.028, 0.025), 0.95, 0)
        s.lay(ring, rgb(0.50, 0.41, 0.25), 0.42, 0.9, up=1.4)
        s.c = mix(s.c, rgb(0.23, 0.16, 0.10), np.exp(-np.abs(d - 9) / 5) * 0.35 * (d > 7))


def weave(s, seed, mm=0.12, period=4.0):
    a = np.sin(XX * 2 * np.pi / period) * np.sin(YY * 2 * np.pi / period)
    slub = s.noise(seed, 0.8, sx=0.05, sy=4) + s.noise(seed + 1, 0.8, sx=4, sy=0.05)
    s.h += mm * a + 0.10 * slub
    s.c *= (1 + 0.022 * a + 0.028 * slub)[..., None]


def runs(s, seed, amount, colour, soft=1.0):
    """Water runs, straight down, from tide marks."""
    r = ramp(s.noise(seed, 1.7, sx=2.2, sy=0.05), 1.0 - 0.6 * amount, 2.6) * ramp(s.noise(seed + 1, 2.6), -0.8, 1.2)
    s.c = mix(s.c, colour, r * 0.6 * soft)
    tide = s.noise(seed + 2, 2.8)
    edge = np.exp(-np.abs(tide - 0.9) * 26) * 0.55 + ramp(tide, 0.9, 1.0) * 0.16
    s.c = mix(s.c, np.asarray(colour) * 0.9, edge * amount)


def cloth():
    s = Sheet(N, N, MM)
    s.r[:] = 0.93
    strip = np.floor(XX / 512).astype(int)
    tones = np.array(((0.56, 0.50, 0.395), (0.61, 0.56, 0.455), (0.50, 0.455, 0.37), (0.575, 0.52, 0.425)), np.float32)
    s.c = tones[strip] * (1 + 0.07 * s.noise(1, 2.4) + 0.03 * s.noise(2, 1.0))[..., None]
    weave(s, 3)
    ridge = folds(s, 5, 0.17, True)
    folds(s, 7, 0.07, False, 0.7)
    # bricks a third too large, as scene painters do for eyes far away: 320 x 107 mm, cross bond, painted by hand
    wx, wy = 3.2 * s.noise(9, 2.4, hi=90) + 5 * s.noise(10, 3.2, hi=9), 1.9 * s.noise(11, 2.4, hi=120) + 4 * s.noise(12, 3.2, hi=9)
    u, v = (XX + wx) / 128.0, (YY + wy) / (N / 48)
    row = np.floor(v).astype(int) % 48
    head = row % 2 == 1
    shift = np.where(row % 4 == 2, 0.5, 0.0)
    uu = np.where(head, u * 2 + 0.5, u + shift)
    n_in_row = np.where(head, 32, 16)
    col = np.floor(uu).astype(int) % n_in_row
    fu, fv = uu - np.floor(uu), v - np.floor(v)
    bw = np.where(head, 64, 128)
    e = np.minimum(np.minimum(fu, 1 - fu) * bw, np.minimum(fv, 1 - fv) * (N / 48))
    rng = np.random.default_rng(77)
    pal = np.array(((0.44, 0.205, 0.14), (0.50, 0.255, 0.165), (0.375, 0.165, 0.12), (0.46, 0.285, 0.195), (0.29, 0.15, 0.13), (0.53, 0.335, 0.23)), np.float32)
    pick = rng.choice(6, (48, 32), p=(0.28, 0.24, 0.18, 0.13, 0.10, 0.07))
    tone = rng.uniform(0.86, 1.13, (48, 32)).astype(np.float32)
    brick = pal[pick[row, col]] * tone[row, col][..., None]
    dry = rng.random((48, 32)).astype(np.float32)[row, col]
    brush = s.noise(13, 1.2, sx=0.10, sy=2.6)
    brick = brick * (1 + 0.10 * brush + 0.05 * s.noise(14, 1.6))[..., None]
    brick = brick * (1 - 0.30 * ramp(fv, 0.62, 0.95) * (e > 2) + 0.16 * ramp(1 - fv, 0.72, 0.95))[..., None]       # painted light and shade
    gap = 3.4 + 0.9 * s.noise(15, 2.0, hi=200)
    paint = ramp(e, gap - 0.9, gap + 0.9)
    wash = rgb(0.545, 0.50, 0.425) * (1 + 0.06 * s.noise(16, 2.2))[..., None]                                        # mortar tone, thin
    s.lay(0.8 * (1 - ramp(s.noise(17, 2.2), 0.6, 1.9)), wash, 0.95)
    worn = s.noise(18, 2.2) * 0.75 + ridge * 1.5 + 0.45 * brush + 0.35 * s.noise(19, 0.8) + (dry > 0.93) * 0.9
    keep = 1 - ramp(worn, 1.25, 2.1)
    s.lay(paint * keep * 0.95, brick, 0.66 + 0.09 * brush, up=0.35)
    s.lay(paint * keep * ramp(brush, 0.6, 1.8) * 0.25, brick * 1.22)
    drip = ramp(s.noise(20, 1.0, sx=3.0, sy=0.05), 2.0, 2.6) * ramp(s.noise(21, 2.4), 0.3, 1.2)
    s.lay(drip * 0.6, rgb(0.33, 0.155, 0.11), 0.7, up=0.35)
    # two sewn patches never painted, one painted by somebody else
    patch(s, 370, 610, 210, 260, 31, tones[1] * 1.12, rgb(0.23, 0.20, 0.16), 0.05)
    patch(s, 1580, 1450, 300, 190, 34, rgb(0.33, 0.345, 0.27), rgb(0.60, 0.56, 0.46), -0.04)
    p = patch(s, 1010, 1790, 170, 210, 37, rgb(0.52, 0.47, 0.38), rgb(0.20, 0.17, 0.13), 0.10)
    s.lay(p * paint * 0.8, rgb(0.55, 0.33, 0.25), 0.85)
    for i in range(4):
        stitch(s, 512 * i + 3, 41 + 3 * i, rgb(0.27, 0.23, 0.18))
    stitch(s, 1130, 60, rgb(0.27, 0.23, 0.18), vertical=False)
    eyelets(s, [(512 * i + 22, 60 + 256 * k) for i in range(4) for k in range(8)], 70)
    runs(s, 80, 1.0, rgb(0.215, 0.18, 0.145))
    soot = ramp(s.noise(85, 2.6), 0.5, 2.2)
    s.c = mix(s.c, rgb(0.155, 0.135, 0.12), soot * 0.5)
    mildew = ramp(s.noise(86, 1.5) + 0.5 * s.noise(87, 2.8), 1.6, 2.4)
    s.lay(mildew * 0.5, rgb(0.19, 0.21, 0.13), 0.96)
    s.finish("T_VEL_Decoy_Cloth", relief=1.35, ao_mm=5, ao_scale=(3, 12, 36), size_orm=1024)


def tarp():
    s = Sheet(N, N, MM)
    s.r[:] = 0.9
    # patchwork: sheets of 1.0 to 1.6 m in two courses, laid like shingles
    cells = [(0, 0, 620, 1100, rgb(0.285, 0.30, 0.215), 0.72), (620, 0, 560, 940, rgb(0.545, 0.485, 0.37), 0.95), (1180, 0, 868, 1180, rgb(0.345, 0.325, 0.25), 0.78),
             (0, 1100, 760, 948, rgb(0.475, 0.40, 0.285), 0.96), (620, 940, 560, 1108, rgb(0.215, 0.235, 0.195), 0.62), (1180, 1180, 868, 868, rgb(0.60, 0.555, 0.45), 0.94)]
    s.c[:] = rgb(0.40, 0.36, 0.28)
    for i, (x, y, w, h, c, r) in enumerate(cells):
        u = (XX - x - w / 2 + N / 2) % N - N / 2 + 3 * noise((N, N), 200 + i, 2.8)
        v = (YY - y - h / 2 + N / 2) % N - N / 2 + 3 * noise((N, N), 220 + i, 2.8)
        e = np.minimum(w / 2 + 14 - np.abs(u), h / 2 + 14 - np.abs(v))
        m = ramp(e, -0.8, 0.8)
        cloud = noise((N, N), 240 + i, 2.3)
        s.lay(m, c * (1 + 0.10 * cloud)[..., None], r + 0.05 * cloud, up=3.0)
        hem = np.exp(-((e - 12) / 1.4) ** 2) * (((u + v) % 9) < 5)
        s.lay(hem * m, c * 0.45, up=0.4)
        s.h += 1.3 * m * np.exp(-((e - 7) / 6) ** 2)
    ridge = folds(s, 250, 0.17, True, 0.8)
    folds(s, 252, 0.13, False, 0.8)
    weave(s, 254, 0.14, 5)
    # army tarpaulin loses its coat on the folds, sackcloth frays
    s.c = mix(s.c, s.c * 1.5 + 0.04, ramp(ridge + 0.25 * s.noise(255, 0.9), 0.32, 0.62) * 0.55)
    camo = ramp(s.noise(256, 3.0), 0.5, 0.62) * (XX > 1180) * (YY < 1180)
    s.lay(camo * 0.75, rgb(0.235, 0.165, 0.105), 0.8)
    patch(s, 300, 420, 240, 170, 260, rgb(0.50, 0.47, 0.40), rgb(0.14, 0.13, 0.11), 0.12)
    patch(s, 900, 1500, 200, 280, 263, rgb(0.40, 0.21, 0.15), rgb(0.62, 0.58, 0.48), -0.08)
    patch(s, 1700, 1650, 260, 220, 266, rgb(0.24, 0.27, 0.22), rgb(0.62, 0.58, 0.48), 0.06)
    eyelets(s, [(26, 80 + 200 * k) for k in range(10)] + [(640 + 180 * k, 22) for k in range(8)] + [(1206, 120 + 210 * k) for k in range(9)], 270)
    tar = ramp(s.noise(280, 2.4, sx=0.6, sy=1.0), 1.6, 1.85)
    s.lay(tar, rgb(0.075, 0.068, 0.062), 0.36, up=1.2)
    runs(s, 282, 1.0, rgb(0.17, 0.145, 0.115))
    dust = ramp(s.cavity(22), 0.6, 4.0)
    s.lay(dust * 0.55, rgb(0.40, 0.36, 0.295), 0.96)
    moss = ramp(s.noise(288, 1.8), 1.6, 2.4) * ramp(s.cavity(10), -0.2, 1.0)
    s.lay(moss * 0.8, rgb(0.20, 0.225, 0.10), 0.97, up=1.0)
    s.finish("T_VEL_Decoy_Tarp", relief=1.3, ao_mm=6, ao_scale=(3, 12, 36), size_orm=1024)


def felt():
    s = Sheet(N, N, MM)
    lanes = [0, 410, 819, 1229, 1638, 2048]
    tones = (rgb(0.205, 0.195, 0.185), rgb(0.37, 0.355, 0.33), rgb(0.29, 0.245, 0.20), rgb(0.265, 0.285, 0.24), rgb(0.135, 0.128, 0.122))
    rough = (0.86, 0.93, 0.92, 0.94, 0.70)
    lapw = 4.5 * s.noise(301, 2.6, sx=0.5, sy=0.02)[0]                         # the lap edge wanders along the roof
    strip = np.zeros((N, N), int)
    low = np.zeros((N, N), np.float32)                                          # distance above the lower edge of the strip that covers this point
    for i in range(5):
        y0, y1 = lanes[i], lanes[i + 1]
        e0, e1 = y0 + lapw, y1 + lapw
        on = ((YY >= e0) & (YY < e1)) | ((YY + N >= e0) & (YY + N < e1)) | ((YY - N >= e0) & (YY - N < e1))
        strip[on] = i
        low = np.where(on, (e1 - YY + N / 2) % N - N / 2, low)
    s.c = np.stack(tones)[strip]
    s.r = np.array(rough, np.float32)[strip]
    cloud, grit = s.noise(303, 2.4), s.noise(304, 0.2)
    s.c *= (1 + 0.13 * cloud + 0.085 * grit)[..., None]
    s.h += 0.22 * grit + 3.6 * (1 - ramp(low, 0, 409)) * 1.0                    # each strip lies on the one below: thick at its lower edge
    s.relief(s.noise(305, 2.2, sx=0.5, sy=1.0, lo=3, hi=30), 0.10)              # it never lay flat
    ripple = np.exp(-np.abs(s.noise(306, 2.4, sx=1.3, sy=0.35, hi=70)) * 3)     # ripples across the strip where the boards below work
    s.relief(blur(ripple, 4) * ramp(s.noise(307, 2.8), -0.6, 1.0), 0.13)
    rng = np.random.default_rng(308)
    for _ in range(26):                                                         # blisters, some burst
        x, y, r = rng.uniform(0, N), rng.uniform(0, N), rng.uniform(22, 62)
        d = np.hypot((XX - x + N / 2) % N - N / 2, ((YY - y + N / 2) % N - N / 2) * 1.25) / r
        dome = np.clip(1 - d * d, 0, 1)
        s.h += dome ** 0.8 * r * 0.16
        s.c = mix(s.c, s.c * 1.32, dome * 0.5)
        if rng.random() < 0.3:
            hole = 1 - ramp(d + 0.12 * s.noise(int(r * 100), 2), 0.38, 0.46)
            s.lay(hole, rgb(0.055, 0.05, 0.045), 0.9, up=-r * 0.16)
    bald = ramp(s.noise(310, 1.9) + 0.25 * grit, 1.0, 1.6)                      # sand washed off: the rag felt shows, brown and matt
    s.lay(bald * 0.75, rgb(0.325, 0.255, 0.18), 0.95, up=-0.5)
    # patches nailed on
    for i, (x, y, w, h) in enumerate(((300, 640, 330, 250), (1450, 260, 260, 300), (1130, 1420, 420, 200), (1800, 1800, 240, 230), (620, 1880, 200, 260))):
        dx, dy = (XX - x + N / 2) % N - N / 2, (YY - y + N / 2) % N - N / 2
        e = np.minimum(w / 2 - np.abs(dx + 0.04 * dy), h / 2 - np.abs(dy - 0.05 * dx)) + 2.2 * s.noise(320 + i, 2.4)
        m = ramp(e, -0.8, 0.8)
        smear = np.exp(-((e + 4) / 13) ** 2)
        s.lay(smear * 0.92, rgb(0.075, 0.068, 0.063), 0.34, up=0.9)
        s.lay(m, (rgb(0.115, 0.11, 0.105), rgb(0.40, 0.385, 0.35), rgb(0.25, 0.27, 0.225), rgb(0.33, 0.21, 0.16), rgb(0.30, 0.285, 0.265))[i] * (1 + 0.08 * grit + 0.1 * cloud)[..., None],
              0.82, up=3.6)
        s.lay(np.exp(-((e - 3) / 7) ** 2) * ramp(s.noise(330 + i, 1.8), -0.6, 0.6) * 0.8, rgb(0.08, 0.072, 0.066), 0.36)
    # tar brushed along the laps, runs downhill
    n1 = s.noise(340, 2.0, sx=0.7) * 9
    band = np.exp(-(np.maximum(np.abs(np.minimum(low, 409 - low) - 6 + n1 * 0.3) - 13 - n1, 0) / 3.5) ** 2) * (1 - ramp(s.noise(341, 2.6, sx=0.5), 1.0, 1.7))
    s.lay(band * 0.95, rgb(0.068, 0.062, 0.058), 0.33, up=0.9)
    s.h += band * 0.5 * s.noise(342, 1.2, sx=0.05, sy=2)
    top = 409 - low
    run = ramp(s.noise(343, 1.0, sx=2.6, sy=0.04), 1.4, 2.0) * np.exp(-np.maximum(top - 14, 0) / 60)
    s.lay(run * 0.9, rgb(0.07, 0.063, 0.058), 0.33, up=0.9)
    # nails with tin washers every 125 mm above each lap edge
    for i in range(5):
        for k in range(41):
            x, y = (k + 0.5) * N / 41 + rng.uniform(-5, 5), lanes[i + 1] - 17 + rng.uniform(-3, 3)
            x0, y0 = int(x), int(y + lapw[int(x) % N])
            for yy in range(-9, 10):
                pass
            gy, gx = np.mgrid[-9:10, -9:10]
            iy, ix = (y0 + gy) % N, (x0 + gx) % N
            d = np.hypot(gy, gx)
            w = 1 - ramp(d, 5.0, 6.4)
            rust = rng.uniform(0.0, 1.0)
            s.c[iy, ix] = mix(s.c[iy, ix], mix(rgb(0.47, 0.46, 0.44), rgb(0.30, 0.165, 0.09), rust), w)
            s.m[iy, ix] = np.maximum(s.m[iy, ix], w * (0.95 if rust < 0.6 else 0.2))
            s.r[iy, ix] = s.r[iy, ix] * (1 - w) + w * (0.38 + 0.4 * rust)
            s.h[iy, ix] += w * 1.0 + (1 - ramp(d, 1.6, 2.6)) * 1.2
    # what weather leaves: tide rings, silt above the laps, moss, lichen
    runs(s, 350, 0.8, rgb(0.43, 0.40, 0.35), 0.7)
    silt = np.exp(-np.maximum(low - 12, 0) / 34) * ramp(s.noise(353, 2.2), -0.2, 1.4) * (low > 8)
    s.lay(silt * 0.6, rgb(0.36, 0.32, 0.255), 0.97)
    moss = ramp(s.noise(354, 1.7) + 0.9 * np.exp(-np.maximum(low - 14, 0) / 46), 1.55, 2.2)
    s.lay(moss * 0.9, rgb(0.19, 0.20, 0.105) * (1 + 0.25 * s.noise(355, 0.8))[..., None], 0.98, up=1.0)
    s.h += moss * 1.4 * np.abs(s.noise(356, 1.0))
    lichen = ramp(s.noise(357, 1.2, lo=12), 2.1, 2.5)
    s.lay(lichen * 0.8, rgb(0.52, 0.54, 0.45), 0.95, up=0.3)
    s.finish("T_VEL_Decoy_Felt", relief=1.25, ao_mm=5, ao_scale=(3, 12, 36), size_orm=1024)


if __name__ == "__main__":
    for f in (sys.argv[1:] or ("cloth", "tarp", "felt")):
        globals()[f]()
        lit("T_VEL_Decoy_" + f.capitalize(), "V:/RR_Velbert/decoy/pics/tex_%s.jpg" % f, scale=0.5)
