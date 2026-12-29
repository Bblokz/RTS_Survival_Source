"""Bake the M_OW_Kit detail + normal textures from the kit base textures (offline, numpy/PIL).

    python ow_kit_bake.py <folder with T_OW_{RustSteel,Concrete,Wood,Granite}_D.tga|png> [out folder, default = same]

Out: T_OW_<base>_Detail.png (linear: R = roughness offset around 0.5, in roughness units; G = scraped bare
steel mask; B = cavity AO) and T_OW_<base>_N.png (DirectX green). Aligned to the base texture UVs and tileable.
Import and wiring: ow_kit_pbr.py. Deterministic (fixed seeds).
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

SIZE = 1024


def noise(seed, lo, hi):
    """Tileable band-limited noise, std 1, features between SIZE/hi and SIZE/lo pixels."""
    r = np.random.default_rng(seed)
    f = np.fft.rfft2(r.standard_normal((SIZE, SIZE)))
    fy = np.fft.fftfreq(SIZE) * SIZE
    fx = np.fft.rfftfreq(SIZE) * SIZE
    k = np.sqrt(fx[None, :] ** 2 + fy[:, None] ** 2)
    f *= (k >= lo) & (k <= hi)
    f /= np.maximum(k, 1.0) ** 0.6
    n = np.fft.irfft2(f, s=(SIZE, SIZE))
    return (n - n.mean()) / n.std()


def blur(a, sigma):
    fy = np.fft.fftfreq(a.shape[0])
    fx = np.fft.rfftfreq(a.shape[1])
    g = np.exp(-2 * (np.pi * sigma) ** 2 * (fx[None, :] ** 2 + fy[:, None] ** 2))
    return np.fft.irfft2(np.fft.rfft2(a) * g, s=a.shape)


def ss(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def scuffs(seed, clusters):
    """Tileable groups of thin, straight, near-parallel scuffs that fade out at both ends, 0..1.
    clusters: (x, y, radius, count) in pixels, placed by hand so the tile has no regular spacing."""
    r = np.random.default_rng(seed)
    out = np.zeros((SIZE, SIZE))
    for cx, cy, rad, count in clusters:
        for _ in range(count):
            x, y = cx + r.normal(0, rad), cy + r.normal(0, rad * 0.6)
            a = 1.22 + r.normal(0, 0.05)
            ln = r.uniform(28, 75) if r.random() < 0.65 else r.uniform(100, 190)
            peak = r.uniform(0.35, 0.7)
            width = 3 if r.random() < 0.7 else 5
            im = Image.new('L', (SIZE, SIZE), 0)
            d = ImageDraw.Draw(im)
            steps = 16
            for k in range(steps):
                t0, t1 = k / steps, (k + 1) / steps
                v = int(255 * peak * np.sin(np.pi * (t0 + t1) / 2) ** 0.6)
                seg = [(x + np.cos(a) * ln * t, y + np.sin(a) * ln * t) for t in (t0, t1)]
                for ox in (-SIZE, 0, SIZE):
                    for oy in (-SIZE, 0, SIZE):
                        d.line([(px + ox, py + oy) for px, py in seg], fill=v, width=width)
            out = np.maximum(out, np.asarray(im, dtype=np.float64) / 255)
    return blur(out, 1.1)


def border_wear(seed, paint):
    """Soft elongated worn spots lying along a part of the paint patch outlines, 0..0.6."""
    r = np.random.default_rng(seed)
    m = blur(paint, 6)
    gy, gx = np.gradient(m)
    ys, xs = np.nonzero((np.abs(m - 0.5) < 0.04) & (np.hypot(gx, gy) > 0.012))
    out = np.zeros((SIZE, SIZE))
    if not len(xs):
        return out
    yy, xx = np.mgrid[0:SIZE, 0:SIZE]
    stretches = r.choice(len(xs), 3, replace=False)
    for c in stretches:
        near = np.nonzero(np.hypot(xs - xs[c], ys - ys[c]) < 70)[0]
        for i in r.choice(near, min(2, len(near)), replace=False):
            x, y = xs[i], ys[i]
            t = np.array([-gy[y, x], gx[y, x]]) / np.hypot(gx[y, x], gy[y, x])     # tangent of the outline
            dx = (xx - x + SIZE // 2) % SIZE - SIZE // 2
            dy = (yy - y + SIZE // 2) % SIZE - SIZE // 2
            u, v = dx * t[0] + dy * t[1], dy * t[0] - dx * t[1]
            blob = np.exp(-((u / r.uniform(26, 50)) ** 2 + (v / r.uniform(8, 13)) ** 2))
            out = np.maximum(out, blob * r.uniform(0.3, 0.42))
    return out * np.clip(0.96 + 0.12 * noise(seed + 2, 30, 90), 0, 1.15)     # broken up, not a smooth blob


def normal_from(h, strength):
    du = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * strength
    dv = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * strength
    n = np.dstack([-du, -dv, np.ones_like(h)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return n


def load(folder, name):
    for ext in ('.tga', '.png'):
        p = os.path.join(folder, name + ext)
        if os.path.exists(p):
            return np.asarray(Image.open(p).convert('RGB').resize((SIZE, SIZE), Image.LANCZOS), dtype=np.float64) / 255
    raise FileNotFoundError(name)


def rust(rgb):
    lum = rgb @ [0.3, 0.59, 0.11]
    sat = rgb.max(2) - rgb.min(2)
    orange = blur(ss(0.14, 0.34, sat), 3)                                  # bright flaking rust
    paint = blur(ss(0.10, 0.04, rgb[..., 0] - rgb[..., 2]) * ss(0.17, 0.24, lum), 2)   # grey paint / mill scale left
    pits = blur(ss(0.14, 0.09, lum), 2)
    patch = noise(1, 2, 9)
    flake = noise(2, 24, 120)
    # scraped steel, used sparingly: a few groups of parallel scuffs and soft wear on parts of the paint patch borders.
    # Values stay below 0.9 so it fades into the rust.
    scr = scuffs(4, ((170, 690, 55, 6), (640, 250, 40, 4), (830, 820, 25, 3), (470, 930, 30, 3)))
    outline = ss(0.13, 0.07, rgb[..., 0] - rgb[..., 2]) * ss(0.16, 0.21, lum)   # the whole visible grey patch
    rub = border_wear(11, outline)
    metal = np.clip(np.maximum(scr, rub) * (1 - pits), 0, 0.9)
    off = 0.035 + 0.09 * orange + 0.04 * pits - 0.22 * paint + 0.055 * patch + 0.03 * flake * (1 - paint)
    off = off * (1 - metal) + (-0.38 + 0.04 * flake) * metal
    h = orange * (2.6 + 1.3 * flake) - pits * 3.0 + paint * 1.8 + 0.45 * flake * (1 - paint) + 0.5 * noise(6, 6, 24)
    ao = 1 - 0.35 * pits - 0.08 * orange * ss(0.0, -1.5, flake)
    return off, metal, ao, normal_from(blur(h, 0.7), 0.75)


def concrete(rgb):
    lum = rgb @ [0.3, 0.59, 0.11]
    base = blur(lum, 24)
    line = np.clip((blur(lum, 6) - blur(lum, 0.8)) * 22, 0, 1) * ss(0.0, 0.01, blur(lum, 12) - lum)   # form joints
    rows = blur(lum, 1).mean(1)
    rows = np.clip((blur(rows[:, None], 6)[:, 0] - rows) * 45, 0, 1)
    line = np.maximum(line, rows[:, None] * np.ones((1, SIZE)))
    stain = ss(0.50, 0.33, base)
    moss = blur(ss(0.012, 0.04, rgb[..., 1] - rgb[..., 0]), 6)
    pits = ss(1.9, 2.5, noise(11, 60, 200)) * ss(-0.5, 1.0, noise(12, 4, 16))
    patch = noise(13, 2, 10)
    grain = noise(14, 60, 300)
    off = 0.0 - 0.11 * stain + 0.07 * moss + 0.065 * patch + 0.02 * grain + 0.04 * pits + 0.03 * line
    h = 0.35 * grain + 0.5 * noise(15, 8, 32) - 2.6 * blur(pits, 1) - 2.2 * blur(line, 1.2) + 0.5 * moss * grain
    ao = 1 - 0.3 * line - 0.35 * pits
    return off, np.zeros_like(off), ao, normal_from(blur(h, 0.6), 0.8)


def wood(rgb):
    lum = rgb @ [0.3, 0.59, 0.11]
    cols = lum.mean(0)
    gapc = np.clip((blur(cols[None, :], 8)[0] - cols) * 14, 0, 1)
    gap = np.ones((SIZE, 1)) * gapc[None, :]
    edges = [0] + [i for i in range(1, SIZE - 1) if gapc[i] > 0.5 and gapc[i] >= gapc[i - 1] and gapc[i] > gapc[i + 1]] + [SIZE]
    r = np.random.default_rng(21)
    board = np.zeros(SIZE)
    tilt = np.zeros(SIZE)
    for a, b in zip(edges[:-1], edges[1:]):
        board[a:b] = r.uniform(-0.07, 0.06)
        x = np.linspace(-1, 1, b - a)
        tilt[a:b] = -1.6 * np.abs(x) ** 4 + r.uniform(-0.8, 0.8) * x      # rounded arrises, slight cupping
    # grain: noise stretched along V (the boards run vertically)
    g = np.random.default_rng(22).standard_normal((SIZE // 16, SIZE))
    g = np.asarray(Image.fromarray(np.vstack([g, g, g]).astype(np.float32), 'F').resize((SIZE, SIZE * 3), Image.BICUBIC))
    g = blur(g[SIZE:2 * SIZE].astype(np.float64), 0.8)
    g /= g.std()
    weather = noise(23, 2, 8)
    off = board[None, :] * np.ones((SIZE, 1)) + 0.045 * g + 0.05 * weather - 0.06 * ss(0.33, 0.24, lum) + 0.05 * gap
    h = 0.8 * g + 3.0 * tilt[None, :] * np.ones((SIZE, 1)) - 5.0 * blur(gap, 1.0) + 0.4 * noise(24, 8, 40)
    ao = 1 - 0.55 * gap
    return off, np.zeros_like(off), ao, normal_from(blur(h, 0.6), 0.7)


def granite(rgb):
    lum = rgb @ [0.3, 0.59, 0.11]
    lichen = blur(ss(0.008, 0.035, rgb[..., 1] - rgb[..., 2]), 4)
    dark = ss(0.42, 0.34, blur(lum, 4))
    patch = noise(31, 3, 12)
    crystal = noise(32, 90, 320)
    off = -0.05 + 0.13 * lichen + 0.05 * dark + 0.06 * patch - 0.035 * np.clip(crystal - 0.8, 0, 3) * (1 - lichen)
    ridge = 1 - np.abs(noise(33, 3, 14))
    h = 5.0 * ridge + 2.0 * noise(34, 12, 48) + 0.45 * crystal + 1.6 * lichen + 0.8 * blur(lum - blur(lum, 12), 2) * 20
    ao = 1 - 0.18 * ss(-0.6, -2.0, blur(ridge, 2) - 0.2)
    return off, np.zeros_like(off), ao, normal_from(blur(h, 0.8), 0.55)


def main():
    src = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else src
    os.makedirs(out, exist_ok=True)
    for base, fn in (('RustSteel', rust), ('Concrete', concrete), ('Wood', wood), ('Granite', granite)):
        off, metal, ao, n = fn(load(src, 'T_OW_%s_D' % base))
        d = np.dstack([0.5 + off, metal, ao])
        Image.fromarray((np.clip(d, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, 'T_OW_%s_Detail.png' % base))
        Image.fromarray(((n * 0.5 + 0.5) * 255 + 0.5).astype(np.uint8)).save(os.path.join(out, 'T_OW_%s_N.png' % base))
        print(base, 'rough off mean %.3f std %.3f min %.2f max %.2f | metal>0.25 %.4f | ao mean %.3f | normal slope %.3f'
              % (off.mean(), off.std(), off.min(), off.max(), (metal > 0.25).mean(), ao.mean(),
                 np.abs(n[..., :2]).mean()))


if __name__ == '__main__':
    main()
