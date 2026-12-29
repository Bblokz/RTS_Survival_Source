"""Makes the tileable textures of the wet Purple Death (Coop_Paris). Output: Saved/Paris/death2/look/tex.

T_PD_Wet_Flow  6.4 m, vessels that branch along +U under a stretched skin.   RG normal, B height, A vessel
T_PD_Wet_Trunk 28 m, one great vessel and some thinner ones, nothing else.    channels as Flow
T_PD_Wet_Fold  32 m, swellings and gut-like folds with deep creases.         RG normal, B height, A openness (0 = in a crease)
T_PD_Wet_Film  2 m, thin slime: ripples, drops and strings.                  RG normal, B strings, A thickness
RG = normal.xy of the real height along +U and +V, so the shader can turn it back into a slope, add and rotate it.
"""
import sys
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates, distance_transform_edt

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/death2/look/tex/"


def tools(n, seed):
    rng = np.random.default_rng(seed)
    f = np.fft.fftfreq(n) * n
    fx, fy = np.meshgrid(f, f)

    def band(low, high, stretch=1.0):
        """Periodic noise, wavelengths n/high .. n/low, mean 0, deviation 1. stretch > 1: longer along U."""
        r = np.hypot(fx * stretch, fy) + 1e-6
        keep = np.exp(-(np.log(r / np.sqrt(low * high)) / np.log(high / low) * 2) ** 2)
        keep[0, 0] = 0
        a = np.fft.ifft2(np.fft.fft2(rng.standard_normal((n, n))) * keep).real
        return (a - a.mean()) / a.std()
    return rng, band


def warp(img, dx, dy, order=1):
    n = img.shape[0]
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    return map_coordinates(img, [y + dy, x + dx], order=order, mode="grid-wrap")


def blur(a, s):
    return gaussian_filter(a, s, mode="wrap")


def smax(a, b, k):
    h = np.clip(0.5 + 0.5 * (a - b) / k, 0, 1)
    return b + (a - b) * h + k * h * (1 - h)


def slopes(h_cm, px_cm):
    gx = (np.roll(h_cm, -1, 1) - np.roll(h_cm, 1, 1)) / (2 * px_cm)
    gy = (np.roll(h_cm, -1, 0) - np.roll(h_cm, 1, 0)) / (2 * px_cm)
    return gx, gy


def pack(name, h_cm, size_cm, blue, alpha, slope_scale):
    """RG = normal.xy of the height; the length of xy is limited so the shader can turn it back into a slope."""
    gx, gy = slopes(h_cm, size_cm / h_cm.shape[0])
    gx, gy = -gx * slope_scale, -gy * slope_scale
    l = np.sqrt(gx * gx + gy * gy + 1)
    rgba = np.stack([gx / l * .5 + .5, gy / l * .5 + .5, blue, alpha], -1)
    Image.fromarray((np.clip(rgba, 0, 1) * 255 + .5).astype(np.uint8), "RGBA").save(OUT + name + ".png")
    print(name, "height cm %.1f..%.1f" % (h_cm.min(), h_cm.max()), "slope mean %.2f p95 %.2f" % (np.hypot(gx, gy).mean(), np.percentile(np.hypot(gx, gy), 95)),
          "blue %.2f alpha %.2f" % (blue.mean(), alpha.mean()))


def worley(n, cells, seed, jitter=0.9, ax=1.0):
    """Distance to the nearest and second nearest point, in cells; periodic."""
    rng = np.random.default_rng(seed)
    cx, cy = max(1, int(round(cells / ax))), cells
    p = rng.random((cy, cx, 2)) * jitter + (1 - jitter) / 2
    y, x = np.mgrid[0:n, 0:n].astype(np.float32) / n
    return p, cx, cy


def worley_at(n, cells, seed, u, v, jitter=0.9, ax=1.0):
    p, cx, cy = worley(n, cells, seed, jitter, ax)
    gx, gy = u * cx, v * cy
    ix, iy = np.floor(gx).astype(int), np.floor(gy).astype(int)
    f1 = np.full(u.shape, 9.0, np.float32); f2 = f1.copy()
    for oy in (-1, 0, 1):
        for ox in (-1, 0, 1):
            q = p[(iy + oy) % cy, (ix + ox) % cx]
            d = np.hypot(ix + ox + q[..., 0] - gx, iy + oy + q[..., 1] - gy)
            f2 = np.where(d < f1, f1, np.minimum(f2, d)); f1 = np.minimum(f1, d)
    return f1, f2


def flow(name="T_PD_Wet_Flow", seed=7):
    trunk = name.endswith("Trunk")
    n, size = (1024, 640.0) if trunk else (2048, 640.0)
    px = size / n
    rng, band = tools(n, seed)
    bend = band(1.5, 5) * 0.55 + band(5, 14) * 0.25              # heading of a vessel, radians off +U
    h = np.zeros((n, n), np.float32)                              # cm above the skin
    core = np.zeros((n, n), np.float32)
    yy, xx = np.mgrid[-160:161, -160:161].astype(np.float32)

    def stamp(x, y, r_cm, lift):
        r = r_cm / px
        w = int(np.ceil(r * 1.9)) + 1
        ix, iy = int(np.floor(x)), int(np.floor(y))
        s = slice(160 - w, 161 + w)
        d = np.hypot(xx[s, s] - (x - ix), yy[s, s] - (y - iy)) / r
        # A round vessel under skin: a dome that runs out in a soft foot.
        dome = np.where(d < 0.8, np.sqrt(np.clip(1 - d * d, 0, 1)), 0.6 * np.exp(-(d - 0.8) * 3.2))
        a = np.ix_(np.arange(iy - w, iy + w + 1) % n, np.arange(ix - w, ix + w + 1) % n)
        h[a] = np.maximum(h[a], dome * r_cm * lift)
        core[a] = np.maximum(core[a], np.clip(1.25 - d, 0, 1) * min(1.0, 0.35 + r_cm / 9.0))

    count = [0]

    def grow(x, y, angle, r_cm, length_cm, depth):
        count[0] += 1
        gone, step = 0.0, max(1.0, r_cm / px * 0.22)
        own = rng.normal(0, 0.12)
        phase, beads = rng.random() * 6.3, rng.uniform(26, 60)
        next_child = rng.uniform(0.06, 0.2) * length_cm
        while gone < length_cm:
            t = gone / length_cm
            r = r_cm * (1 - t) ** 0.75 * (1 + 0.16 * np.sin(gone / beads * 6.3 + phase))
            r *= min(1.0, 0.25 + gone / (9 * r_cm))                 # rises out of the skin, no blunt end
            if r < 0.35 and gone > 5 * r_cm:
                break
            ix, iy = int(x) % n, int(y) % n
            want = bend[iy, ix] * (1.0 + 0.35 * depth) + own + (angle if depth else 0) * (1 - 0.7 * min(1, gone / 60.0))
            stamp(x, y, r, 1.0 if depth < 2 else 0.8)
            x += np.cos(want) * step; y += np.sin(want) * step
            gone += step * px
            if depth < (2 if trunk else 3) and gone > next_child:
                side = rng.choice([-1, 1])
                grow(x, y, side * rng.uniform(0.45, 1.05), r * rng.uniform(0.38, 0.62), length_cm * (1 - t) * rng.uniform(0.35, 0.7), depth + 1)
                next_child = gone + rng.uniform(0.05, 0.16) * length_cm * (0.7 + 0.5 * depth)
        return

    if trunk:       # few and very different: one great vessel, one half as thick, some thin ones, calm skin between
        for r_cm, y0, length in ((14.0, 0.22, 950), (6.5, 0.62, 620), (4.0, 0.80, 420), (2.6, 0.45, 300), (2.4, 0.95, 260)):
            grow(rng.random() * n, y0 * n, 0, r_cm, length, 0 if r_cm > 5 else 1)
    else:
        for i in range(5):
            grow(rng.random() * n, (i + rng.uniform(0.1, 0.9)) / 5 * n, 0, rng.uniform(5.0, 9.5), rng.uniform(460, 800), 0)
        for i in range(8):
            grow(rng.random() * n, (i + rng.random()) / 8 * n, 0, rng.uniform(2.4, 4.5), rng.uniform(200, 380), 1)
    vessel = blur(core, 1.5)
    h = blur(h, 1.6)
    if trunk:
        pack(name, h, size, np.clip(h / np.percentile(h, 99.8), 0, 1), np.clip(vessel, 0, 1), 1.0)
        return
    # Skin stretched between the vessels: high at them, sagging in the middle.
    pad = 400
    away = distance_transform_edt(np.pad(h < 2.5, pad, mode="wrap"))[pad:-pad, pad:-pad] * px
    web = 5.5 * np.exp(-away / 11.0) + 2.0 * np.exp(-away / 34.0)
    wx, wy = band(3, 10) * 22, band(3, 10) * 22
    # Wrinkles across the pull of the vessels, only where the skin is loose.
    loose = np.clip(away / 26.0, 0, 1)
    wrinkle = 1 - np.abs(np.tanh(warp(band(9, 24, 1.8), wx, wy) * 1.1))
    fine = 1 - np.abs(np.tanh(warp(band(44, 90, 1.4), wx * .5, wy * .5) * 1.2))
    skin = web + loose * blur(3.0 * wrinkle ** 2 + 0.35 * fine ** 2, 3) + 1.4 * band(4, 11)
    # Blisters and pits in groups.
    y, x = np.mgrid[0:n, 0:n].astype(np.float32) / n
    u, v = (x + wx / n * .4) % 1, (y + wy / n * .4) % 1
    group = np.clip(band(4, 9) - 0.45, 0, 1)
    f1, _ = worley_at(n, 26, 3, u, v)
    blister = np.sqrt(np.clip(1 - (f1 / 0.44) ** 2, 0, 1)) * np.clip(group * 2.2, 0, 1) * loose
    f1, _ = worley_at(n, 40, 5, u, v)
    pit = np.clip(1 - (f1 / 0.30) ** 2, 0, 1) * np.clip((band(4, 9) - 0.7) * 2, 0, 1) * loose
    total = smax(h + 0.45 * web, skin + 4.6 * blister - 3.2 * pit, 1.6)
    total = total - total.min()
    norm = np.clip(total / np.percentile(total, 99.7), 0, 1)
    pack(name, total, size, norm, np.clip(vessel, 0, 1), 1.0)
    print("vessels", count[0])
    np.save(OUT + "flow_h.npy", total.astype(np.float32))


def trunk():
    flow("T_PD_Wet_Trunk", 19)


def fold():
    n, size = 1024, 3200.0
    rng, band = tools(n, 21)
    y, x = np.mgrid[0:n, 0:n].astype(np.float32) / n
    dx, dy = band(2, 6) * 0.030 + band(6, 14) * 0.010, band(2, 6) * 0.030 + band(6, 14) * 0.010
    u, v = (x + dx) % 1, (y + dy) % 1
    f1, f2 = worley_at(n, 9, 11, u, v, 0.95)                      # swellings, 3.5 m
    big = np.clip(1 - (f1 / 0.95) ** 2, 0, 1) * np.clip((f2 - f1) * 3.2, 0, 1) ** 0.5
    # Gut-like coils: the crease is where a warped field crosses zero, the coil is round between two creases.
    g = warp(band(11, 17), dx * n * .8, dy * n * .8)
    coil = np.sqrt(np.clip(1 - (1 - np.clip(np.abs(g) / 0.95, 0, 1)) ** 2, 0, 1))
    where = np.clip(band(2, 5) * 0.6 + 0.45, 0, 1)                # here coils, there calm skin
    small = 1 - np.abs(np.tanh(band(26, 48) * 1.1))
    h = 30 * big + 17 * band(2, 4) * .5 + where * 21 * coil + (1 - where) * 9 * coil ** .5 + 3.0 * small * where
    h = blur(h, 1.3)
    h -= np.percentile(h, 0.3); h = np.maximum(h, 0)
    low = blur(h, 9)
    open_ = np.clip(0.55 + (h - low) / 14.0, 0, 1) * np.clip(0.55 + 0.45 * np.clip(blur(h, 3) / 30.0, 0, 1), 0, 1)
    norm = np.clip(h / np.percentile(h, 99.7), 0, 1)
    print("fold 1.0 =", np.percentile(h, 99.7), "cm; mean", h.mean())
    pack("T_PD_Wet_Fold", h, size, norm, open_, 1.0)
    np.save(OUT + "fold_h.npy", h.astype(np.float32))


def film():
    n, size = 1024, 200.0
    rng, band = tools(n, 5)
    dx, dy = band(2, 7) * 26, band(2, 7) * 26
    ripple = 0.55 * warp(band(4, 9, 0.6), dx, dy) + 0.16 * warp(band(12, 26, 0.7), dx, dy)
    y, x = np.mgrid[0:n, 0:n].astype(np.float32) / n
    f1, _ = worley_at(n, 13, 2, (x + dx / n * .4) % 1, (y + dy / n * .4) % 1)
    rng2 = np.clip(band(3, 7) * .8 + .1, 0, 1)
    drops = np.sqrt(np.clip(1 - (f1 / 0.30) ** 2, 0, 1)) * rng2
    g = warp(band(5, 9, 2.6), dx, dy)
    gy, gx = np.gradient(np.pad(g, 1, mode="wrap"))
    s = np.hypot(gx, gy)[1:-1, 1:-1] + 2e-3
    strings = np.exp(-(g / s / 5.0) ** 2) * np.clip(0.4 + 0.7 * band(3, 8), 0, 1)
    h = blur(ripple * 0.9 + drops * 1.5 + 1.6 * blur(strings, 2), 2)
    pack("T_PD_Wet_Film", h, size, np.clip(blur(strings, 1), 0, 1), np.clip(0.5 + 0.25 * band(3, 9), 0, 1), 1.0)


import os
os.makedirs(OUT, exist_ok=True)
for name in (sys.argv[1:] or ["flow", "trunk", "fold", "film"]):
    globals()[name]()
