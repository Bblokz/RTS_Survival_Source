"""Wood sheet of the burnt spruce hill (system python): four columns of 512 x 2048 px, each wraps in v (3.2 m) and in u (0.8 m, once round a trunk):
0 alligator char, 1 silver weathered wood, 2 dead spruce bark (scan), 3 from the top: end grain, charred end grain, fresh broken wood (1024).
    python -B gen_wood.py -> V:/RR_Velbert/heath/tex/T_VEL_Heath_Wood_{BC,N,ORM}.png"""
import sys

import numpy as np
from PIL import Image
from scipy import ndimage
from scipy.spatial import cKDTree

sys.dont_write_bytecode = True
OUT = 'V:/RR_Velbert/heath/'
W, H, PX = 512, 2048, 640.0


def noise(w, h, fx, fy, seed, beta=1.8):
    r = np.random.default_rng(seed)
    ky, kx = np.meshgrid(np.fft.fftfreq(h) * h, np.fft.rfftfreq(w) * w, indexing='ij')
    k = np.sqrt((kx / fx) ** 2 + (ky / fy) ** 2) + 1e-6
    n = np.fft.irfft2(np.fft.rfft2(r.standard_normal((h, w))) * (k ** 2 / (1 + k ** (2 + beta))), s=(h, w))
    return ((n - n.mean()) / n.std()).astype(np.float32)


def sm(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def lin(*c):
    c = np.array(c, np.float32) / 255
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def mix(a, b, t):
    return a + (b - a) * np.asarray(t, np.float32)[..., None]


def cells(n, seed, tall, w=W, h=H):
    r = np.random.default_rng(seed)
    s = np.array([w, h / tall])
    p = r.random((n, 2)) * s
    y, x = np.mgrid[0:h, 0:w]
    q = np.stack([x.ravel() + 0.5, (y.ravel() + 0.5) / tall], 1)
    q = q % s
    d, i = cKDTree(p, boxsize=s).query(q, k=2, workers=8)
    return i[:, 0].reshape(h, w), (d[:, 1] - d[:, 0]).reshape(h, w).astype(np.float32)


def finish(col, h, rough, px=PX):
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * px
    gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * px
    n = np.stack([-gx, -gy, np.ones_like(h)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    ao = np.ones_like(h)
    for s, k in ((3, 26.0), (9, 13.0), (26, 6.0)):
        ao -= np.clip((ndimage.gaussian_filter(h, s, mode='wrap') - h) * k, 0, 0.42)
    ao = np.clip(ao, 0.15, 1)
    return col * (0.5 + 0.5 * ao)[..., None], n, np.stack([ao, np.clip(rough, 0.2, 1), np.zeros_like(ao)], -1)


def char():
    warp = noise(W, H, 4, 10, 1)
    i, b = cells(230, 2, 1.7)
    i2, b2 = cells(1100, 3, 1.4)
    big, small = sm(b + warp * 1.5, 0.5, 7), sm(b2, 0.3, 3.0)
    n1, n2, n3 = noise(W, H, 3, 6, 4), noise(W, H, 20, 60, 5), noise(W, H, 90, 90, 6)
    v = np.random.default_rng(7).random(230)[i]
    gone = sm(n1 + 0.5 * (v - 0.5) * 2, 1.05, 1.35)                          # char fallen off: brown wood below
    h = (big * 0.016 + small * 0.004 + 0.002 * n2 + 0.0008 * n3 + 0.006 * v) * (1 - gone) + gone * (0.002 * noise(W, H, 40, 5, 8))
    c = mix(np.ones((H, W, 3)) * lin(15, 14, 15), lin(36, 34, 36), sm(v + 0.3 * n2, 0.35, 1.0))
    c = mix(c, lin(74, 74, 78), sm(n2 + 0.7 * n3, 1.1, 2.2) * big * 0.55)            # sheen of old charcoal
    c = mix(c, lin(150, 144, 134), (1 - big) * sm(n1 * -1 + 0.4 * n2, 0.2, 1.4) * 0.6)      # ash left in the cracks
    c = mix(c, mix(np.ones((H, W, 3)) * lin(82, 58, 40), lin(118, 92, 66), sm(noise(W, H, 60, 6, 9), -0.5, 1.2)), gone * 0.9)
    r = 0.62 + 0.10 * n2 * 0.5 - 0.16 * v + 0.25 * (1 - big) + gone * 0.2
    return finish(c, h, r)


def silver():
    fib, fine = noise(W, H, 46, 2.2, 11), noise(W, H, 150, 7, 12, 1.0)
    n1, n2 = noise(W, H, 3, 5, 13), noise(W, H, 16, 40, 14)
    warp = noise(W, H, 5, 3, 15)
    crack = 1 - sm(np.abs(noise(W, H, 9, 0.9, 16) + 0.12 * warp), 0.015, 0.11)
    crack *= sm(noise(W, H, 4, 5, 17), -0.3, 0.6)
    r = np.random.default_rng(18)
    kn = np.zeros((H, W), np.float32)
    y, x = np.mgrid[0:H, 0:W].astype(np.float32)
    for _ in range(11):
        cx, cy, s = r.uniform(0, W), r.uniform(0, H), r.uniform(9, 20)
        dx, dy = (x - cx + W / 2) % W - W / 2, (y - cy + H / 2) % H - H / 2
        d = np.hypot(dx, dy * 0.62) / s
        kn = np.maximum(kn, np.exp(-d ** 2) + 0.35 * np.exp(-((d - 1.9) / 0.35) ** 2))
    h = 0.0022 * fib + 0.0009 * fine - 0.016 * crack + 0.009 * kn + 0.002 * n1
    c = mix(np.ones((H, W, 3)) * lin(126, 119, 109), lin(168, 162, 151), sm(fib + 0.5 * n2, -0.8, 1.3))
    c = mix(c, lin(108, 86, 64), sm(n1 + 0.4 * n2, 0.5, 1.6) * 0.7)
    c = mix(c, lin(44, 39, 36), np.clip(crack * 0.9 + kn * 0.55, 0, 0.92))
    c = mix(c, lin(30, 28, 28), sm(noise(W, H, 3, 4, 19) + 0.35 * fib, 1.0, 1.6) * 0.8)                          # scorched streaks
    c = mix(c, lin(136, 142, 112), sm(n2 + noise(W, H, 40, 60, 20) * 0.6, 1.5, 2.1) * 0.6)                      # lichen
    c *= (1 + 0.07 * fine)[..., None]
    return finish(c, h, 0.76 + 0.05 * fib - 0.07 * n1 * 0.6 + 0.15 * crack)


def bark():
    s = Image.open(OUT + 'src/Spruce_Bark_tex.png').convert('RGB')
    k = max(W / s.width, 0.25)
    t = np.asarray(s.resize((W, int(s.height * W / s.width))), np.float32) / 255
    a = np.tile(t, (int(np.ceil(H / t.shape[0])), 1, 1))[:H]
    if H % t.shape[0]:                                                       # close the seam in v
        f = np.linspace(0, 1, 128)[:, None, None]
        a[-128:] = a[-128:] * (1 - f) + t[:128][::-1] * f
    l = a.mean(-1)
    n1, n2 = noise(W, H, 3, 6, 31), noise(W, H, 14, 24, 32)
    i, b = cells(420, 33, 1.5)
    v = np.random.default_rng(34).random(420)[i]
    flake = sm(b, 0.3, 3.5)
    off = sm(n1 + 0.8 * (v - 0.5), 0.95, 1.2)                                   # bark gone: pale wood with beetle galleries
    gal = 1 - sm(np.abs(noise(W, H, 22, 7, 35)), 0.03, 0.14)
    a = np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
    c = a * np.array([1.25, 1.10, 1.00], np.float32) * (0.75 + 0.6 * v)[..., None] * (0.6 + 0.4 * flake)[..., None]
    c = mix(c, lin(132, 124, 110), sm(n2 + 0.6 * n1, 1.0, 1.8) * 0.45)
    c = mix(c, mix(np.ones((H, W, 3)) * lin(152, 128, 98), lin(98, 74, 52), gal * 0.8), off)
    h = (l - ndimage.gaussian_filter(l, 30, mode='wrap')) * 0.030 + flake * 0.005 + 0.004 * v
    h = h * (1 - off) - 0.010 * off - 0.003 * gal * off
    return finish(c, h, 0.86 + 0.06 * n2 * 0.6 - 0.14 * off)


def ends():
    cols, ns, orms = [], [], []
    for k, burnt in enumerate((0.25, 0.95)):
        y, x = np.mgrid[0:W, 0:W].astype(np.float32)
        dx, dy = (x - 262) / 256, (y - 246) / 256
        w = noise(W, W, 3, 3, 50 + k) * 0.03
        d, a = np.hypot(dx, dy) + w, np.arctan2(dy, dx)
        ring = np.sin(d * 88 + 3 * noise(W, W, 2, 2, 52 + k)) * 0.5
        cr = np.zeros_like(d)
        r = np.random.default_rng(55 + k)
        for _ in range(9):
            t, s = r.uniform(-np.pi, np.pi), r.uniform(0.3, 0.9)
            g = np.abs((a - t + np.pi) % (2 * np.pi) - np.pi) * np.maximum(d, 0.05)
            cr = np.maximum(cr, (1 - sm(g, 0.004, 0.022)) * sm(d, 1 - s, 1.05 - s))
        n2, n3 = noise(W, W, 24, 24, 58 + k), noise(W, W, 80, 80, 60 + k)
        c = mix(np.ones((W, W, 3)) * lin(140, 118, 90), lin(96, 76, 56), sm(ring + 0.4 * n2, -0.2, 0.7))
        c = mix(c, lin(128, 124, 114), sm(n2, 0.0, 1.5) * 0.6)
        b = sm(d + 0.12 * n2 * burnt, 1.0 - burnt, 1.08 - burnt * 0.8)
        c = mix(c, mix(np.ones((W, W, 3)) * lin(17, 16, 17), lin(56, 54, 54), sm(n3, 0.6, 2)), b * 0.97)
        c = mix(c, lin(20, 18, 17), cr * 0.85)
        h = 0.0018 * ring - 0.012 * cr + 0.0018 * n2 + 0.0006 * n3
        q = finish(c, h, 0.84 - 0.2 * b + 0.05 * n2)
        for l, v in zip((cols, ns, orms), q):
            l.append(v)
    h2 = 1024
    f, g, n1 = noise(W, h2, 60, 3, 70), noise(W, h2, 14, 1.5, 71), noise(W, h2, 3, 4, 72)
    c = mix(np.ones((h2, W, 3)) * lin(128, 98, 68), lin(172, 142, 104), sm(f + 0.5 * g, -0.8, 1.2))
    c = mix(c, lin(60, 48, 38), sm(-g + 0.3 * f, 0.9, 1.5))
    c = mix(c, lin(116, 110, 102), sm(n1, 0.1, 1.2) * 0.6)
    q = finish(c, 0.003 * f + 0.006 * g, 0.82 + 0.05 * f)
    for l, v in zip((cols, ns, orms), q):
        l.append(v)
    return [np.concatenate(v, 0) for v in (cols, ns, orms)]


parts = [char(), silver(), bark(), ends()]
bc, n, orm = [np.concatenate([p[i] for p in parts], 1) for i in range(3)]
bc = np.where(bc <= 0.0031308, bc * 12.92, 1.055 * np.clip(bc, 1e-6, 1) ** (1 / 2.4) - 0.055)
for s, a in (('BC', bc), ('N', n * 0.5 + 0.5), ('ORM', orm)):
    Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).save(OUT + 'tex/T_VEL_Heath_Wood_%s.png' % s)
o = Image.new('RGB', (1800, 600))
for i, s in enumerate(('BC', 'N', 'ORM')):
    o.paste(Image.open(OUT + 'tex/T_VEL_Heath_Wood_%s.png' % s).resize((600, 600)), (600 * i, 0))
o.save(OUT + 'pics/wood_sheet.jpg', quality=90)
