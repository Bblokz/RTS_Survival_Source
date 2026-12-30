"""Paints an atlas written by vg_atlas.py: base colour, normal (DirectX), ORM. Every texel knows its place, its part and its edges.

    python vg_shade.py <atlas> [--size 1024]      -> V:/RR_Velbert/guns/tex/T_VEL_GUN_<atlas>_{BC,N,ORM}.png
"""
import os
import sys
import time

import cv2
import numpy as np
from concurrent.futures import ThreadPoolExecutor

from scipy.ndimage import map_coordinates

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vg_raster as R  # noqa: E402

POOL = ThreadPoolExecutor(12)
WORK, OUT = "V:/RR_Velbert/blender/guns/", "V:/RR_Velbert/guns/tex/"
PICS = WORK + "pics/"
_g = np.random.default_rng(77)
VOL = _g.random((64, 64, 64)).astype(np.float32)
CELL = _g.random((32, 32, 32, 4)).astype(np.float32)


def _sample(q):
    return map_coordinates(VOL, q.T, order=1, mode="grid-wrap", output=np.float32)


def noise(p, f=1.0, seed=0.0):
    """Smooth value noise, 0..1, mean 0.5. f: cells per metre (one number or three)."""
    q = p * np.asarray(f, np.float32) + np.float32([seed * 13.17, seed * 7.73, seed * 3.31])
    i = np.floor(q)
    fr = q - i
    q = i + fr * fr * (3 - 2 * fr)
    n = max(1, len(q) // 60000)
    return np.concatenate(list(POOL.map(_sample, np.array_split(q, n))))


def fbm(p, f=1.0, seed=0.0, octaves=4, gain=0.5):
    out, amp, tot = 0.0, 1.0, 0.0
    f = np.asarray(f, np.float32)
    for k in range(octaves):
        out = out + amp * noise(p, f * 2.03 ** k, seed + k * 1.7)
        tot += amp
        amp *= gain
    v = out / tot
    return np.clip(0.5 + (v - 0.5) * 1.7, 0, 1)


def cells(p, f, seed=0.0):
    """Worley: distance to the nearest point and to the border, id 0..1."""
    q = p * np.asarray(f, np.float32) + seed * 5.3
    base = np.floor(q).astype(np.int32)
    d1, d2, ident = np.full(len(q), 9.0, np.float32), np.full(len(q), 9.0, np.float32), np.zeros(len(q), np.float32)
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                c = base + np.int32([dx, dy, dz])
                r = CELL[c[:, 0] % 32, c[:, 1] % 32, c[:, 2] % 32]
                d = np.sqrt((((c + r[:, :3]) - q) ** 2).sum(1)).astype(np.float32)
                near = d < d1
                d2 = np.where(near, d1, np.minimum(d2, d))
                ident = np.where(near, r[:, 3], ident)
                d1 = np.where(near, d, d1)
    return d1, d2 - d1, ident


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    a, b = np.asarray(a, np.float32), np.asarray(b, np.float32)
    t = np.asarray(t, np.float32)
    if a.ndim == 2 or b.ndim == 2 or a.shape == (3,) or b.shape == (3,):
        t = t[:, None] if t.ndim == 1 else t
    return a + (b - a) * t


class S:
    """The selected texels of one tag and the running surface."""

    def __init__(self, d, k):
        for key, v in d.items():
            setattr(self, key, v[k] if isinstance(v, np.ndarray) and len(v) == len(d["P"]) else v)
        n = len(self.P)
        self.n = n
        self.h, self.rgb = np.zeros(n, np.float32), np.zeros((n, 3), np.float32)
        self.rough, self.metal = np.full(n, 0.8, np.float32), np.zeros(n, np.float32)
        self.up = np.clip(self.N[:, 2], 0, 1)
        self.off = self.P + self.seed[:, None] * np.float32([37.0, 19.0, 53.0])          # neighbours that are built alike do not look alike
        self.LO = self.L + self.seed[:, None] * np.float32([17.0, 29.0, 11.0])

    def put(self, m, rgb, rough=None, metal=None):
        m = np.asarray(m, np.float32)
        self.rgb = mix(self.rgb, rgb, m)
        if rough is not None:
            self.rough = self.rough + (rough - self.rough) * m
        if metal is not None:
            self.metal = self.metal + (metal - self.metal) * m


# ------------------------------------------------------------------ what lies on everything
def weather(s, dirt=0.6, moss=0.4, soot=0.0, foot=0.7):
    """Dust and mud from below, black runs, moss on the north side and on ledges."""
    P = s.off
    damp = fbm(P, 0.9, 41)
    z = s.P[:, 2]
    f = foot * np.clip(1 - z / 0.55, 0, 1) ** 1.6 * ss(0.25, 0.6, damp + 0.25 * np.clip(1 - z / 0.3, 0, 1))
    cav = np.clip((0.86 - s.ao_near) * 1.6, 0, 1)
    d = np.clip(dirt * (0.75 * cav + 0.35 * ss(0.5, 0.8, fbm(P, 2.3, 42)) + 0.35 * s.up * damp), 0, 0.85)
    s.put(d, np.float32([0.22, 0.19, 0.145]), 0.93, 0.0)
    s.put(f, mix(np.float32([0.30, 0.245, 0.17]), np.float32([0.19, 0.15, 0.105]), fbm(P, 5, 43)), 0.95, 0.0)
    s.h += 0.0016 * f * fbm(P, 30, 44)
    run = ss(0.60, 0.86, noise(P, (6.5, 6.5, 0.35), 45)) * (1 - s.up) * ss(0.35, 0.7, noise(P, 0.7, 46))
    s.put(0.45 * dirt * run, np.float32([0.10, 0.09, 0.08]), 0.88)
    if moss > 0:
        north = np.clip(0.35 + 0.65 * (s.N @ s.north), 0, 1) * (1 - s.up) + 0.9 * s.up
        m = ss(0.60, 0.74, 0.55 * fbm(P, 1.7, 47) + 0.35 * fbm(P, 9, 48) + 0.30 * north + 0.18 * cav - 0.22 + 0.16 * moss)
        m = m * np.clip(moss * 1.6, 0, 1)
        tone = fbm(P, 14, 49)
        s.put(m, mix(np.float32([0.165, 0.180, 0.095]), np.float32([0.335, 0.335, 0.195]), tone), 0.97, 0.0)
        s.h += 0.006 * m * (0.5 + fbm(P, 40, 50))
    if soot > 0:
        k = np.clip(soot * (0.4 + fbm(P, 1.3, 51)), 0, 0.95)
        s.put(k, np.float32([0.055, 0.05, 0.047]), 0.95, 0.0)


# ------------------------------------------------------------------ materials
def conc(s):
    P, z = s.P, s.P[:, 2]
    wall = np.abs(s.N[:, 2]) < 0.6
    along = np.where(np.abs(s.N[:, 0]) > np.abs(s.N[:, 1]), P[:, 1], P[:, 0])
    # boards of the shuttering: 17 cm high, 2.6 m long, staggered
    row = np.floor(z / 0.17)
    r1 = np.modf(np.sin(row * 12.9898) * 43758.5)[0]
    col = np.floor(along / 2.6 + r1 * 3)
    r2 = np.modf(np.sin(row * 78.233 + col * 37.719) * 43758.5)[0]
    fz, fx = np.abs(z / 0.17 - np.round(z / 0.17)) * 0.17, np.abs(along / 2.6 + r1 * 3 - np.round(along / 2.6 + r1 * 3)) * 2.6
    fin = np.maximum(1 - ss(0.004, 0.013, fz), 1 - ss(0.004, 0.012, fx)) * ss(0.25, 0.55, noise(P, 3.0, 1))
    grain = fbm(np.stack([along * 0.8, z * 26, P[:, 0] * 0.1 + P[:, 1] * 0.1], 1), 1.6, 2, 4)
    big, mid, fine = fbm(P, 0.45, 3), fbm(P, 2.6, 4), fbm(P, 26, 5, 3)
    s.h = np.where(wall, 0.0085 * fin + 0.007 * (r2 - 0.0) + 0.0055 * grain, 0.010 * mid + 0.004 * fine)
    tone = 0.50 + 0.12 * (big - 0.5) + 0.11 * (mid - 0.5) + 0.07 * (fine - 0.5) + np.where(wall, 0.085 * r2 + 0.05 * (grain - 0.5) - 0.02, 0.02)
    s.rgb = tone[:, None] * np.float32([1.03, 0.985, 0.885])
    s.put(ss(0.55, 0.8, fbm(P, 0.8, 6)) * 0.5, tone[:, None] * np.float32([0.80, 0.80, 0.78]))
    s.rough = 0.84 - 0.10 * mid
    # pour lines, lime runs under them
    line = np.where(wall, 1 - ss(0.0, 0.03, np.abs(np.mod(z + 0.06 * noise(P, 0.6, 7), 1.18) - 0.59) - 0.004), 0)
    s.h -= 0.009 * line
    s.put(0.55 * line, np.float32([0.26, 0.24, 0.21]))
    lime = ss(0.66, 0.9, noise(P, (5.5, 5.5, 0.3), 8)) * ss(0.45, 0.75, noise(P, 0.55, 9)) * wall
    s.put(0.6 * lime, np.float32([0.74, 0.72, 0.66]), 0.7)
    # bug holes
    d, _b, i = cells(P, 11.0, 2)
    hole = (1 - ss(0.10, 0.17, d)) * (i > 0.62)
    s.h -= 0.007 * hole
    s.put(0.7 * hole, np.float32([0.15, 0.135, 0.115]))
    # cracks
    w = P + 0.16 * np.stack([noise(P, 2.2, 10), noise(P, 2.2, 11), noise(P, 2.2, 12)], 1) + 0.07 * np.stack([noise(P, 9, 23), noise(P, 9, 24), noise(P, 9, 25)], 1)
    crack = 1 - ss(0.0, 0.0085, np.abs(noise(w, 0.55, 13) - 0.5))
    crack = np.maximum(crack * ss(0.46, 0.60, fbm(P, 0.5, 14)), 0.8 * (1 - ss(0.0, 0.010, np.abs(noise(w, 1.5, 15) - 0.5))) * ss(0.60, 0.75, fbm(P, 0.7, 16)))
    s.h -= 0.016 * crack
    s.put(0.85 * crack, np.float32([0.10, 0.088, 0.075]), 0.95)
    # frost and shell splinters: broken skin with stones and the steel mesh in it
    edge = np.clip(1 - s.de / 0.22, 0, 1)
    spf = 0.62 * fbm(P, 1.25, 17) + 0.38 * fbm(P, 6.0, 18) + 0.20 * edge
    spall = ss(0.655, 0.685, spf)
    deep = ss(0.655, 0.80, spf)
    d, b, i = cells(P, 26.0, 3)
    s.h -= spall * (0.024 + 0.030 * deep) - spall * 0.014 * (1 - ss(0.1, 0.45, d))
    s.put(spall, mix(np.float32([0.37, 0.335, 0.285]), np.float32([0.56, 0.52, 0.46]), i) * (0.7 + 0.45 * (1 - d))[:, None], 0.93)
    bars = np.minimum(np.abs(np.mod(along, 0.24) - 0.12), np.where(wall, np.abs(np.mod(z, 0.24) - 0.12), np.abs(np.mod(P[:, 1], 0.24) - 0.12)))
    bar = (1 - ss(0.008, 0.015, bars)) * ss(0.35, 0.7, deep)
    s.h += 0.024 * bar
    rr = fbm(P, 30, 19)
    s.put(bar, mix(np.float32([0.24, 0.105, 0.05]), np.float32([0.47, 0.215, 0.085]), rr), 0.85)
    s.put(bar * ss(0.60, 0.72, rr), np.float32([0.46, 0.43, 0.40]), 0.42, 1.0)
    halo = np.clip(ss(0.60, 0.70, spf) - spall, 0, 1) * ss(0.45, 0.7, noise(P, 1.4, 20))
    below = ss(0.58, 0.86, noise(P, (7.0, 7.0, 0.5), 21)) * ss(0.52, 0.64, fbm(P + np.float32([0, 0, 0.35]), 1.25, 17)) * wall
    s.put(np.clip(0.7 * halo + 0.75 * below * (1 - spall), 0, 0.85), np.float32([0.39, 0.255, 0.170]), 0.88)
    # the roof: puddles, silt
    pud = (~wall) * ss(0.56, 0.66, fbm(P, 0.8, 22)) * s.up
    s.put(0.65 * pud, np.float32([0.21, 0.195, 0.165]), 0.45)
    weather(s, 0.55, 0.62, 0.0, 0.8)


def broken(s):
    P = s.off
    d, b, i = cells(P, 15.0, 4)
    d2, _b, i2 = cells(P, 42.0, 5)
    s.h = 0.022 * fbm(P, 5, 1) + 0.013 * (1 - ss(0.1, 0.5, d)) + 0.004 * (1 - d2)
    s.rgb = mix(np.float32([0.40, 0.365, 0.315]), np.float32([0.60, 0.555, 0.49]), i) * (0.72 + 0.4 * (1 - d))[:, None] * (0.85 + 0.3 * i2)[:, None]
    s.rough = np.full(s.n, 0.93, np.float32)
    weather(s, 0.7, 0.35)


def rust_colour(P, seed=0):
    a, b = fbm(P, 3.2, 60 + seed), fbm(P, 21, 61 + seed)
    c = mix(np.float32([0.185, 0.085, 0.048]), np.float32([0.42, 0.20, 0.085]), np.clip(0.25 + 0.55 * a + 0.5 * (b - 0.5), 0, 1))
    return mix(c, np.float32([0.54, 0.325, 0.165]), ss(0.66, 0.85, b) * 0.75), b


def paint(s, colour, fade, wear=0.5, dirt=0.6, moss=0.15):
    """Old paint over red lead over rust over steel. The number of the part (arg) adds wear."""
    P = s.off
    big, mid, fine = fbm(P, 0.8, 1), fbm(P, 5.0, 2), fbm(P, 38, 3, 3)
    edge = np.clip(1 - s.de / 0.030, 0, 1)
    w = 0.46 * mid + 0.26 * big + 0.22 * fbm(P, 15, 4) + 0.42 * edge + 0.16 * np.clip(1 - s.ao_near, 0, 1) + 0.16 * (wear + s.arg - 0.5)
    colour, fade = np.float32(colour), np.float32(fade)
    base = mix(colour, fade, np.clip(0.75 * ss(0.3, 0.8, big) * (0.5 + 0.5 * s.up) + 0.3 * (fine - 0.5), 0, 1)) * (0.92 + 0.16 * s.seed)[:, None]
    drip = noise(P, (16, 16, 0.6), 5)
    s.rgb = base * (0.88 + 0.22 * drip)[:, None]
    s.rough = 0.56 + 0.16 * mid + 0.10 * (fine - 0.5)
    # sheets are never even: dents, the brush of many coats, rivets along the long edges, weld beads in the corners
    dent = ss(0.58, 0.80, noise(P, 2.7, 26)) * noise(P, 6.5, 27)
    brush = noise(s.LO, (3, 42, 42), 28)
    s.h = 0.020 * fbm(P, 2.1, 6) - 0.022 * dent + 0.0034 * brush + 0.0030 * fine + 0.0060 * mid
    face = (np.abs(s.gN) < 0.5) & (s.HX > 0.30)
    along = np.abs(np.mod(s.L[:, 0], 0.13) - 0.065)
    riv = np.sqrt(along ** 2 + (s.de - 0.042) ** 2)
    rivet = (1 - ss(0.013, 0.021, riv)) * face
    s.h += 0.010 * rivet
    w = w + 0.10 * rivet + 0.06 * (1 - ss(0.018, 0.034, riv)) * face
    weld = 1 - ss(0.007, 0.018, s.dc)
    s.h += weld * (0.005 + 0.003 * np.sin(s.L[:, 0] * 330))
    p1, p2, p3 = ss(0.655, 0.672, w), ss(0.695, 0.712, w), ss(0.765, 0.80, w + 0.10 * (noise(P, 11, 7) - 0.5))
    s.put(p1, np.float32([0.37, 0.175, 0.120]) * (0.85 + 0.3 * mid)[:, None], 0.72)
    s.h -= 0.0036 * p1                                                                       # ten coats thick, so a chip has a step
    rc, rb = rust_colour(P)
    s.put(p2, rc, 0.88)
    s.h += p2 * (0.0095 * rb - 0.0030)
    scratch = ss(0.70, 0.80, noise(s.LO, (2.2, 60, 60), 8)) * ss(0.55, 0.75, noise(P, 1.9, 9))
    steel = np.clip(p3 * ss(0.35, 0.6, edge + 0.55 * noise(P, 8, 10)) + 0.8 * scratch * (1 - p2), 0, 1)
    s.put(steel, mix(np.float32([0.50, 0.485, 0.46]), np.float32([0.66, 0.645, 0.62]), fine), 0.34, 1.0)
    s.h -= 0.0010 * steel
    runs = ss(0.62, 0.86, noise(P, (13, 13, 0.55), 11)) * ss(0.50, 0.68, fbm(P + np.float32([0, 0, 0.18]), 5.0, 2)) * (1 - s.up)
    s.put(0.62 * runs * (1 - steel), np.float32([0.36, 0.175, 0.08]), 0.85)
    weather(s, dirt, moss)


def rust(s):
    P = s.off
    c, b = rust_colour(P, 5)
    s.rgb, s.rough = c, 0.80 + 0.14 * b
    flake = ss(0.52, 0.56, fbm(P, 9, 12))
    s.h = 0.011 * b + 0.0075 * flake + 0.0024 * fbm(P, 60, 13, 2) + 0.010 * fbm(P, 3.0, 27)
    scale = ss(0.56, 0.64, fbm(P, 2.4, 14) + 0.10 * np.clip(1 - s.de / 0.03, 0, 1))
    s.put(scale * flake, np.float32([0.31, 0.30, 0.30]), 0.46, 0.92)
    rub = ss(0.62, 0.72, 0.6 * np.clip(1 - s.de / 0.022, 0, 1) + 0.5 * noise(P, 7, 15))
    s.put(rub, np.float32([0.55, 0.52, 0.49]), 0.36, 1.0)
    weather(s, 0.6, 0.2)


def bare(s):
    P, L = s.off, s.LO
    br = noise(L, (3, 140, 140), 16)
    f = fbm(P, 6, 17)
    s.rgb = np.float32([0.50, 0.49, 0.475]) * (0.80 + 0.30 * br + 0.20 * (f - 0.5))[:, None]
    s.rough, s.metal = 0.30 + 0.20 * f + 0.10 * br, np.ones(s.n, np.float32)
    s.h = 0.0006 * br + 0.0012 * f
    c, b = rust_colour(P, 7)
    r = ss(0.56, 0.68, 0.7 * fbm(P, 4, 18) + 0.35 * np.clip(1 - s.ao_near, 0, 1) + 0.12 * b)
    s.put(r, c, 0.86, 0.0)
    s.h += 0.0016 * r * b
    oil = ss(0.58, 0.75, fbm(P, 3, 19))
    s.put(0.7 * oil * (1 - r), np.float32([0.10, 0.085, 0.07]), 0.24, 0.6)
    weather(s, 0.5, 0.0)


def galv(s):
    P = s.off
    _d, _b, i = cells(P, 34.0, 6)
    f = fbm(P, 3.0, 20)
    s.rgb = np.float32([0.56, 0.575, 0.585]) * (0.78 + 0.26 * i + 0.22 * (f - 0.5))[:, None]
    s.rough, s.metal = 0.40 + 0.16 * i + 0.10 * f, np.full(s.n, 0.95, np.float32)
    s.h = 0.026 * fbm(P, 2.6, 25) + 0.004 * f + 0.0010 * i + 0.0022 * noise(P, 26, 26)
    s.put(ss(0.50, 0.72, fbm(P, 7, 21)) * 0.75, np.float32([0.62, 0.62, 0.59]), 0.80, 0.1)
    c, b = rust_colour(P, 9)
    r = ss(0.60, 0.67, 0.62 * fbm(P, 1.7, 22) + 0.25 * fbm(P, 12, 23) + 0.26 * np.clip(1 - s.de / 0.08, 0, 1))
    s.put(r, c, 0.88, 0.0)
    s.h += 0.0032 * r * b
    runs = ss(0.6, 0.85, noise(P, (12, 12, 0.5), 24)) * ss(0.45, 0.6, fbm(P + np.float32([0, 0, 0.3]), 1.7, 22))
    s.put(0.6 * runs * (1 - r), np.float32([0.40, 0.22, 0.12]), 0.85, 0.1)
    weather(s, 0.65, 0.25)


def wood(s, dark, light, cut, wet=0.3, moss=0.3, nails=True):
    L, P = s.LO, s.off
    end = np.clip((np.abs(s.gN) - 0.75) * 8, 0, 1)                                           # sawn ends show rings
    wob = 0.10 * noise(L, (1.3, 5, 5), 1)
    g1 = fbm(np.stack([L[:, 0] * 0.55, (L[:, 1] + wob) * 21, (L[:, 2] + wob) * 21], 1), 1.0, 2, 4)
    g2 = noise(np.stack([L[:, 0] * 2.0, L[:, 1] * 150, L[:, 2] * 150], 1), 1.0, 3)
    kd, _b, ki = cells(np.stack([L[:, 0] * 0.32, L[:, 1], L[:, 2]], 1), 5.0, 7)
    knot = (1 - ss(0.10, 0.20, kd)) * (ki > 0.55)
    tone = np.clip(0.15 + 0.72 * g1 + 0.20 * (g2 - 0.5) + 0.5 * (s.seed - 0.5), 0, 1)
    s.rgb = mix(np.float32(dark), np.float32(light), tone)
    s.h = 0.0105 * g1 + 0.0024 * g2 + 0.010 * fbm(P, 3.4, 10)
    split = (1 - ss(0.0, 0.055, np.abs(noise(np.stack([L[:, 0] * 0.45, L[:, 1] * 7, L[:, 2] * 7], 1), 1.0, 4) - 0.5))) * ss(0.45, 0.62, noise(L, (0.9, 4, 4), 5))
    s.h -= 0.014 * split
    s.put(0.80 * split, np.float32([0.075, 0.055, 0.04]))
    s.put(0.80 * knot, np.float32(dark) * 0.55)
    s.h += 0.0025 * knot
    r = np.sqrt(s.L[:, 1] ** 2 + s.L[:, 2] ** 2)
    ring = 0.5 + 0.5 * np.sin((r + 0.02 * noise(L, 9, 6)) * 430)
    s.rgb = mix(s.rgb, np.float32(cut) * (0.70 + 0.32 * ring)[:, None], end)
    s.h = s.h * (1 - end) + end * 0.0026 * ring
    s.rough = 0.80 + 0.12 * g1 - 0.05
    s.put(0.45 * np.clip(1 - s.de / 0.02, 0, 1) * ss(0.4, 0.7, noise(P, 9, 8)), np.float32(light) * 1.12)
    if nails:                                                                                # nail heads near both ends, with their rust runs
        ln = np.abs(s.LN[:, 0]) * s.HX
        a = np.abs(ln - (s.HX - 0.09))
        bn = np.abs(np.abs(s.L[:, 1]) - 0.045)
        nd = np.sqrt(a ** 2 + bn ** 2)
        ok = (s.HX > 0.35) & (np.abs(s.gN) < 0.5)
        head = (1 - ss(0.009, 0.013, nd)) * ok
        stain = (1 - ss(0.0, 0.05, nd)) * ok
        s.put(0.65 * stain, np.float32([0.20, 0.105, 0.06]))
        s.put(head, np.float32([0.42, 0.36, 0.31]), 0.5, 1.0)
        s.h += 0.0045 * head
    dampz = ss(0.5, 0.8, fbm(P, 1.1, 9)) * wet
    s.put(dampz, s.rgb * 0.62, 0.62)
    weather(s, 0.6, moss)


def deck(s):
    """Logs that carried heavy tracks: splintered and pale where the links ran, mud between, oil in the middle."""
    bark(s)
    P, y = s.off, np.abs(s.P[:, 1])
    top = ss(0.25, 0.7, s.N[:, 2])
    band = (1 - ss(0.30, 0.42, np.abs(y - 1.28))) * top
    bars = 0.5 + 0.5 * np.sin(s.P[:, 0] * 2 * np.pi / 0.17)
    f = fbm(s.LO, (2, 40, 40), 71)
    w = band * ss(0.30, 0.55, 0.6 * fbm(P, 3, 72) + 0.4 * f)
    s.put(w, mix(np.float32([0.34, 0.275, 0.205]), np.float32([0.60, 0.52, 0.41]), f), 0.74)
    s.h = s.h * (1 - 0.7 * w) - 0.010 * w * bars
    mud = np.clip(ss(0.45, 0.62, 0.7 * fbm(P, 1.9, 73) + 0.4 * np.clip(1 - s.ao_near, 0, 1)) * (0.5 + 0.5 * top), 0, 0.92)
    s.put(mud, mix(np.float32([0.16, 0.125, 0.090]), np.float32([0.33, 0.265, 0.190]), fbm(P, 9, 74)), 0.93)
    s.h += 0.010 * mud * fbm(P, 22, 75)
    oil = ss(0.54, 0.66, 0.75 * fbm(P, 1.3, 76) + 0.32 * np.clip(1 - y / 0.9, 0, 1)) * top
    s.put(0.88 * oil, np.float32([0.075, 0.062, 0.052]), 0.22)
    s.h -= 0.004 * oil
    s.put(ss(0.70, 0.78, fbm(P, 12, 77)) * band * 0.9, np.float32([0.50, 0.47, 0.44]), 0.38, 1.0)          # steel rubbed off


def bark(s):
    L, P = s.LO, s.off
    end = np.clip((np.abs(s.gN) - 0.75) * 8, 0, 1)
    a = np.arctan2(s.L[:, 2], s.L[:, 1])
    q = np.stack([L[:, 0], np.cos(a) * 0.12 + s.seed * 9, np.sin(a) * 0.12], 1)
    ridge = 1 - np.abs(fbm(q, (3.4, 30, 30), 1) - 0.5) * 2
    f = fbm(P, 24, 2)
    s.h = 0.017 * ridge ** 2 + 0.004 * f
    s.rgb = mix(np.float32([0.155, 0.115, 0.085]), np.float32([0.40, 0.325, 0.25]), np.clip(ridge ** 2 * 0.8 + 0.35 * (f - 0.4), 0, 1))
    peeled = ss(0.60, 0.64, fbm(q, (0.9, 7, 7), 3) + 0.10 * (s.seed - 0.5))
    s.put(peeled, mix(np.float32([0.42, 0.335, 0.240]), np.float32([0.57, 0.480, 0.355]), fbm(q, (2, 60, 60), 4)), 0.72)
    s.h = s.h * (1 - peeled) + peeled * 0.002 * f
    r = np.sqrt(s.L[:, 1] ** 2 + s.L[:, 2] ** 2)
    ring = 0.5 + 0.5 * np.sin((r + 0.02 * noise(L, 9, 6)) * 520)
    check = (1 - ss(0, 0.10, np.abs(np.sin(a * 2.5 + s.seed * 6)))) * ss(0.01, 0.05, r)
    s.rgb = mix(s.rgb, np.float32([0.54, 0.440, 0.310]) * (0.66 + 0.36 * ring)[:, None] * (1 - 0.6 * check)[:, None], end)
    s.h = s.h * (1 - end) + end * (0.0026 * ring - 0.006 * check)
    s.rough = np.full(s.n, 0.90, np.float32) - 0.12 * peeled
    weather(s, 0.55, 0.45)


def tar(s):
    P = s.off
    f, g = fbm(P, 2.0, 1), fbm(P, 60, 2, 2)
    s.rgb = np.float32([0.155, 0.148, 0.145]) * (0.70 + 0.55 * f + 0.45 * (g - 0.5))[:, None]
    s.h = 0.004 * f + 0.0016 * g
    s.rough = 0.80 + 0.12 * g - 0.06
    lap = np.abs(np.mod(s.L[:, 1], 0.92) - 0.46)
    seam = 1 - ss(0.018, 0.040, lap + 0.018 * noise(P, 5, 3))
    s.h += 0.006 * seam
    s.put(seam, np.float32([0.055, 0.052, 0.05]), 0.30)
    d, b, i = cells(P, 2.1, 8)
    patch = (i > 0.72) * ss(0.02, 0.06, b)
    s.put(0.8 * patch, np.float32([0.265, 0.25, 0.225]), 0.86)
    s.h += 0.005 * patch
    blister = 1 - ss(0.10, 0.26, cells(P, 3.4, 9)[0])
    s.h += 0.020 * blister + 0.024 * fbm(P, 2.4, 28) + 0.0035 * noise(P, 34, 29)
    s.put(0.8 * ss(0.62, 0.74, fbm(P, 1.4, 4)), np.float32([0.33, 0.31, 0.27]), 0.9)
    weather(s, 0.6, 0.8)


def cloth(s, a, b, weave, patch=True, moss=0.15, scale=0.006):
    P, L = s.off, s.LO
    big, mid = fbm(P, 0.9, 1), fbm(P, 6, 2)
    wv = 0.5 + 0.25 * np.sin(L[:, 0] * weave) + 0.25 * np.sin((L[:, 1] + L[:, 2]) * weave)
    fold = fbm(np.stack([P[:, 0] * 1.4, P[:, 1] * 1.4, P[:, 2] * 0.5], 1), 2.4, 3)
    s.h = scale * 7.0 * fold + 0.0016 * wv + 0.007 * mid
    s.rgb = mix(np.float32(a), np.float32(b), np.clip(0.55 * big + 0.35 * mid + 0.30 * (wv - 0.5) + 0.4 * (fold - 0.5) + 0.35 * (s.seed - 0.5), 0, 1))
    s.rough = 0.86 + 0.08 * mid - 0.10 * ss(0.6, 0.8, big)
    if patch:
        d, bd, i = cells(P, 0.9, 11)
        p = (i > 0.70) * ss(0.03, 0.05, bd)
        s.put(0.75 * p, mix(np.float32(b), np.float32([0.44, 0.39, 0.29]), 0.5) * (0.85 + 0.2 * wv)[:, None])
        st = (i > 0.70) * (1 - ss(0.0, 0.03, np.abs(bd - 0.055))) * (np.sin((P[:, 0] + P[:, 1] + P[:, 2]) * 160) > 0)
        s.put(0.8 * st, np.float32([0.62, 0.57, 0.45]))
        s.h += 0.003 * p + 0.002 * st
    s.put(0.6 * ss(0.62, 0.75, fbm(P, 2.2, 4)), np.float32(a) * 0.55, 0.7)
    s.put(0.5 * ss(0.68, 0.78, fbm(P, 3.7, 5)), np.float32([0.47, 0.42, 0.33]))
    weather(s, 0.55, moss)


def sack(s):
    """Sewn bags. Every kind of bag has its own state: bleached dry, damp from below, dry in faded green, soaked. Other sacking (curtains, rags) keeps the old weather."""
    P, L = s.off, s.LO
    bag = np.abs(s.HX - 0.30) < 0.04
    w1, w2 = np.sin(L[:, 0] * 420), np.sin((L[:, 1] - L[:, 2]) * 420)
    wv, mid = 0.25 * (w1 + w2) + 0.5, fbm(P, 7, 2)
    lump = fbm(P, 9, 3)
    s.h = 0.010 * lump + 0.0020 * wv
    crease = np.abs(noise(P + 0.05 * fbm(P, 6, 6)[:, None], (9, 16, 16), 7) - 0.5)                    # the cloth hangs in folds over the filling
    fold = (1 - ss(0.0, 0.10, crease)) * bag
    s.h -= 0.007 * fold
    t = np.clip(0.55 * mid + 0.55 * s.seed + 0.25 * (wv - 0.5), 0, 1)
    s.rgb = mix(np.float32([0.33, 0.275, 0.185]), np.float32([0.60, 0.525, 0.385]), t)
    s.put((s.seed > 0.78) * 0.75, np.float32([0.31, 0.32, 0.22]) * (0.7 + 0.5 * mid)[:, None])
    s.put(bag & (s.seed < 0.5), mix(np.float32([0.36, 0.31, 0.215]), np.float32([0.53, 0.465, 0.345]), np.clip(0.25 + 0.9 * (mid - 0.2) + 0.25 * (wv - 0.5), 0, 1)))
    s.put(bag & (s.seed > 0.5), mix(np.float32([0.27, 0.285, 0.19]), np.float32([0.45, 0.45, 0.32]), mid))
    s.rough = 0.92 - 0.06 * mid
    end = np.clip((np.abs(s.LN[:, 0]) - 0.80) * 8, 0, 1)                                    # tied neck and seam
    s.put(0.5 * end, np.float32([0.21, 0.175, 0.12]))
    seam = 1 - ss(0.004, 0.010, np.abs(s.L[:, 1]))
    s.h += 0.004 * seam * (0.5 + 0.5 * np.sin(L[:, 0] * 130))
    s.put(0.55 * seam, np.float32([0.23, 0.19, 0.13]))
    tear = ss(0.70, 0.73, fbm(P, 4.4, 5)) * (s.seed < 0.5)
    s.put(tear, np.float32([0.225, 0.175, 0.12]), 0.97)
    s.h -= 0.007 * tear
    keep = (s.rgb.copy(), s.rough.copy(), s.h.copy())
    weather(s, 0.7, 0.35)
    if bag.any():                                                                            # one bag lies in every course: no mud from the ground on it, but water
        old = (s.rgb, s.rough, s.h)
        s.rgb, s.rough, s.h = keep
        s.put(0.45 * fold, np.float32([0.17, 0.14, 0.10]))
        edge = s.LN[:, 1] + 0.9 * (fbm(P, 6, 8) - 0.5)
        half = (s.seed > 0.2) & (s.seed < 0.5)
        wet = np.where(s.seed > 0.95, 0.62 + 0.38 * ss(0.35, 0.6, fbm(P, 5, 9)), np.where(half, 1 - ss(-0.15, 0.20, edge), 0.75 * ss(0.62, 0.74, fbm(P, 4, 10))))
        s.rgb = s.rgb * (1 - 0.48 * wet)[:, None] * mix(np.float32([1, 1, 1]), np.float32([1.02, 0.97, 0.88]), wet)
        s.rough = s.rough - (0.30 + 0.12 * mid) * wet
        rim = np.clip(1 - np.abs(edge - 0.10) / 0.12, 0, 1) * half                            # salt where the water dries
        s.put(0.35 * rim, np.float32([0.50, 0.465, 0.38]), 0.95)
        s.put(0.5 * ss(0.60, 0.72, fbm(P, 8, 11)) * (0.4 + 0.6 * s.up), np.float32([0.24, 0.20, 0.145]), 0.95)
        s.put(0.6 * ss(0.66, 0.76, fbm(P, 7, 12) + 0.08 * s.up) * (s.seed > 0.5), np.float32([0.20, 0.215, 0.115]), 0.97)
        s.rgb, s.rough, s.h = np.where(bag[:, None], s.rgb, old[0]), np.where(bag, s.rough, old[1]), np.where(bag, s.h, old[2])


def brass(s):
    """Spent cases: bare brass on rim, mouth and scratches, brown skin between them, burnt round the mouth, mud where they lie. Skin of the metal stays metal; soot, mud and verdigris do not."""
    P = s.off
    f, g = fbm(P, 5, 1), noise(s.LO, (3.0, 34, 34), 2)
    x, q = s.LN[:, 0], np.hypot(s.L[:, 1], s.L[:, 2])                                        # x: -1 base, 1 mouth
    long_ = s.HX > 0.12                                                                      # a case, not a cap or a lamp
    s.rgb = mix(np.float32([0.56, 0.405, 0.175]), np.float32([0.80, 0.62, 0.31]), np.clip(0.25 + 0.6 * f + 0.35 * s.seed, 0, 1))
    s.metal, s.rough = np.ones(s.n, np.float32), 0.26 + 0.16 * f
    dent, _b, i = cells(P, 10.0, 3)
    dent = (1 - ss(0.10, 0.45, dent)) * (i > 0.45)
    s.h = 0.0035 * g + 0.0030 * f - 0.0085 * dent * long_
    skin = ss(0.40, 0.60, fbm(P, 4, 3) + 0.10 * np.clip(1 - s.ao_near, 0, 1))
    s.put(0.85 * skin, mix(np.float32([0.30, 0.195, 0.095]), np.float32([0.44, 0.27, 0.15]), fbm(P, 9, 5)), 0.55, 0.88)
    scratch = np.maximum(ss(0.70, 0.80, g), ss(0.74, 0.82, noise(s.LO, (40, 5, 5), 6))) * ss(0.35, 0.55, fbm(P, 3, 7))
    s.h -= 0.0022 * scratch
    s.put(0.9 * scratch, np.float32([0.83, 0.655, 0.35]), 0.24, 1.0)
    # what is not brass
    burnt = np.where(long_, np.maximum(ss(0.55, 0.95, x + 0.5 * (f - 0.5)) * 0.75, (q < 0.0755) * (x > 0) * 0.9), 0)
    s.put(burnt, np.float32([0.075, 0.062, 0.055]), 0.80, 0.0)
    s.put(0.8 * ss(0.68, 0.75, fbm(P, 11, 4)), np.float32([0.22, 0.33, 0.26]), 0.85, 0.0)
    low = np.clip(-s.N[:, 2], 0, 1) if s.n else 0
    mud = ss(0.50, 0.62, 0.62 * fbm(P, 6, 8) + 0.38 * low + 0.10 * np.clip(1 - s.ao_near, 0, 1))
    s.put(0.92 * mud, mix(np.float32([0.19, 0.15, 0.105]), np.float32([0.30, 0.245, 0.17]), fbm(P, 12, 9)), 0.92, 0.0)
    s.h += 0.0025 * mud
    # rims last: hands and hoists keep them bright
    rim = np.where(long_, np.maximum(1 - ss(-0.93, -0.84, x), ss(0.90, 0.96, x) * (q > 0.0755)), np.clip(1 - s.de / 0.008, 0, 1))
    rim = rim * (0.45 + 0.55 * ss(0.30, 0.45, fbm(P, 8, 10)))
    s.put(rim, np.float32([0.84, 0.665, 0.36]), 0.26, 1.0)
    s.h += np.where(long_, 0.003 * (1 - ss(-0.95, -0.88, x)) - 0.003 * np.clip(1 - np.abs(x + 0.80) / 0.07, 0, 1), 0)      # groove above the rim


def shell(s, body, band):
    """Round stood or laid in the stack: arg = length, x runs from the base to the nose."""
    P = s.off
    x = (s.LN[:, 0] + 1) / 2
    f, g = fbm(P, 6, 1), fbm(P, 40, 2, 2)
    s.rgb = np.float32(body) * (0.78 + 0.30 * f + 0.25 * s.seed + 0.15 * (g - 0.5))[:, None]
    s.rough, s.h = 0.50 + 0.18 * f, 0.0010 * f + 0.0005 * g
    m = ((x > 0.62) & (x < 0.68)).astype(np.float32)
    s.put(m, np.float32(band) * (0.85 + 0.25 * f)[:, None], 0.55)
    stencil = ((x > 0.44) & (x < 0.56) & (np.sin(np.arctan2(s.L[:, 2], s.L[:, 1]) * 9 + s.seed * 5) > 0.35) & (noise(P, 35, 3) > 0.42)).astype(np.float32)
    s.put(0.8 * stencil, np.float32([0.12, 0.11, 0.10]))
    cu = ((x > 0.13) & (x < 0.185)).astype(np.float32)
    s.put(cu, np.float32([0.72, 0.43, 0.29]) * (0.72 + 0.4 * f)[:, None], 0.32, 1.0)
    s.h += 0.003 * cu
    nose = (x > 0.90).astype(np.float32)
    s.put(nose, np.float32([0.62, 0.52, 0.34]) * (0.75 + 0.35 * f)[:, None], 0.30, 1.0)
    chip = ss(0.62, 0.66, 0.6 * fbm(P, 13, 4) + 0.35 * np.clip(1 - s.de / 0.02, 0, 1) + 0.15 * f)
    s.put(chip, np.float32([0.53, 0.50, 0.47]), 0.36, 1.0)
    s.put(ss(0.60, 0.68, fbm(P, 8, 5)) * (1 - chip) * 0.8, rust_colour(P, 3)[0], 0.86, 0.0)
    weather(s, 0.5, 0.0)


def bomb(s):
    """Thirty-three winters in the ground: dark green paint in islands, scabs of rust, a pale ring where the stencil was."""
    P = s.off
    c, b = rust_colour(P, 11)
    s.rgb, s.rough = c, 0.82 + 0.12 * b
    pit = fbm(P, 16, 1)
    s.h = 0.0065 * b + 0.0050 * ss(0.45, 0.60, fbm(P, 6, 2)) - 0.0050 * ss(0.66, 0.74, pit)
    keep = ss(0.555, 0.585, fbm(P, 2.1, 3) + 0.18 * (fbm(P, 11, 4) - 0.5) - 0.10 * np.clip(1 - s.de / 0.03, 0, 1))
    x = (s.LN[:, 0] + 1) / 2
    col = np.where(((x > 0.70) & (x < 0.745))[:, None], np.float32([0.55, 0.40, 0.13]), np.float32([0.215, 0.235, 0.155]))
    col = np.where(((x > 0.80) & (x < 0.82))[:, None], np.float32([0.47, 0.14, 0.09]), col)
    s.put(keep, col * (0.75 + 0.45 * fbm(P, 9, 5))[:, None], 0.66)
    s.h += 0.0022 * keep
    s.put(ss(0.66, 0.72, 0.5 * np.clip(1 - s.de / 0.02, 0, 1) + 0.6 * noise(P, 6, 6)) * (1 - keep), np.float32([0.47, 0.44, 0.41]), 0.40, 1.0)
    s.put(ss(0.60, 0.72, fbm(P, 4, 7)) * 0.7 * (1 - keep), np.float32([0.27, 0.265, 0.26]), 0.42, 0.9)
    weather(s, 0.65, 0.45, 0.0, 1.0)


def amatol(s):
    """Cast explosive, thirty-three winters old: pale yellow grey, cracked, brown where the water ran."""
    P = s.off
    f, g = fbm(P, 3.0, 1), fbm(P, 22, 2, 3)
    d, b, i = cells(P, 9.0, 14)
    crack = 1 - ss(0.02, 0.07, b)
    s.rgb = mix(np.float32([0.49, 0.42, 0.265]), np.float32([0.74, 0.685, 0.505]), np.clip(0.5 * f + 0.35 * i + 0.35 * (g - 0.3), 0, 1))
    s.h = 0.016 * i + 0.012 * g + 0.014 * f - 0.016 * crack
    s.put(0.8 * crack, np.float32([0.20, 0.155, 0.095]), 0.95)
    s.put(0.75 * ss(0.56, 0.72, fbm(P, 2.2, 3)), np.float32([0.39, 0.245, 0.125]), 0.9)
    s.rough = 0.90 - 0.18 * ss(0.5, 0.8, g)
    weather(s, 0.45, 0.10, 0.0, 0.5)


def earth(s):
    P = s.off
    f, m = fbm(P, 2.2, 1), fbm(P, 13, 2)
    d, b, i = cells(P, 8.5, 12)
    d2, _b, i2 = cells(P, 26, 13)
    s.h = 0.030 * m + 0.018 * f + 0.004 * (1 - d2)
    s.rgb = mix(np.float32([0.185, 0.14, 0.095]), np.float32([0.42, 0.335, 0.235]), np.clip(0.55 * f + 0.55 * m - 0.05, 0, 1)) * (0.85 + 0.28 * i2)[:, None]
    slate = (1 - ss(0.24, 0.31, d)) * (i > 0.60)                                            # chips of the slate that the hill is made of
    s.put(slate, mix(np.float32([0.245, 0.265, 0.29]), np.float32([0.46, 0.475, 0.485]), i2), 0.55)
    s.h += 0.016 * slate
    s.rough = 0.95 - 0.08 * f - 0.35 * slate
    root = 1 - ss(0.0, 0.030, np.abs(noise(P, (5, 5, 1.2), 3) - 0.5))
    s.put(0.7 * root * ss(0.5, 0.7, f), np.float32([0.34, 0.245, 0.15]))
    s.put(0.35 * ss(0.5, 0.7, fbm(P, 0.9, 5)), np.float32([0.12, 0.095, 0.07]), 0.65)
    weather(s, 0.25, 0.30, 0.0, 0.0)


def glass(s):
    P = s.off
    f = fbm(P, 3, 1)
    s.rgb = mix(np.float32([0.055, 0.075, 0.085]), np.float32([0.16, 0.20, 0.205]), f)
    s.rough, s.h = 0.07 + 0.10 * f, 0.004 * noise(P, 6.5, 2) + 0.0012 * noise(P, 24, 6)
    s.metal = np.full(s.n, 0.0, np.float32)
    rim = np.clip(1 - s.de / 0.10, 0, 1) + 0.7 * np.clip(1 - s.ao_near, 0, 1)
    dust = np.clip(ss(0.42, 0.85, 0.55 * fbm(P, 8, 3) + 0.55 * rim) + 0.35 * ss(0.55, 0.85, noise(P, (18, 18, 0.6), 4)), 0, 0.9)
    s.put(dust, np.float32([0.40, 0.37, 0.31]), 0.75)
    crack = (1 - ss(0, 0.012, np.abs(noise(P, 2.2, 5) - 0.5))) * ss(0.62, 0.66, s.seed + 0.0 * f)
    s.put(crack, np.float32([0.62, 0.66, 0.66]), 0.4)
    s.h -= 0.003 * crack


def lamp(s):
    """A lens, not a white spot: ribbed glass, hot middle, dead flies at the rim."""
    P = s.off
    r = np.sqrt((s.LN[:, 0] ** 2 + s.LN[:, 1] ** 2))
    rib = 0.5 + 0.5 * np.sin(s.L[:, 0] * 260)
    hot = np.clip(1.05 - 0.75 * r, 0.15, 1)
    s.rgb = mix(np.float32([0.40, 0.25, 0.10]), np.float32([1.0, 0.93, 0.76]), hot * (0.75 + 0.25 * rib))
    s.put(0.8 * ss(0.55, 0.75, fbm(P, 22, 1)) * ss(0.4, 1.0, r), np.float32([0.16, 0.10, 0.05]))
    s.rough, s.h = 0.22 + 0.2 * fbm(P, 9, 2), 0.003 * rib


def pane(s):
    """A lit window from outside: lamp light on the far wall, the shadow of a man's head and shoulders, dirt and runs on the glass."""
    P, u, v = s.off, s.LN[:, 0], s.LN[:, 1]
    f = fbm(P, 3, 1)
    hot = np.exp(-((u - 0.6 * (s.seed - 0.5)) ** 2 * 1.4 + (v - 0.7) ** 2 * 1.1))
    s.rgb = mix(np.float32([0.16, 0.085, 0.035]), np.float32([1.0, 0.78, 0.46]), np.clip(0.15 + 0.85 * hot * (0.7 + 0.5 * f), 0, 1))
    x = u - 1.2 * (s.seed - 0.5)
    man = np.maximum(1 - ss(0.20, 0.27, np.hypot(x, (v + 0.05) * 0.95)), (1 - ss(0.42, 0.52, np.abs(x))) * (1 - ss(-0.42, -0.30, v))) * (s.seed > 0.55)
    s.put(0.88 * man, np.float32([0.06, 0.04, 0.03]))
    dust = np.clip(ss(0.45, 0.8, 0.6 * fbm(P, 8, 3) + 0.5 * np.clip(1 - s.de / 0.10, 0, 1)) + 0.4 * ss(0.55, 0.85, noise(P, (18, 18, 0.6), 4)), 0, 0.85)
    s.put(dust, np.float32([0.22, 0.16, 0.10]), 0.75)
    s.rough, s.h = 0.12 + 0.6 * dust, 0.004 * noise(P, 6.5, 2) + 0.0012 * noise(P, 24, 6)


def rubber(s):
    P = s.off
    f = fbm(P, 7, 1)
    s.rgb = np.float32([0.135, 0.130, 0.125]) * (0.7 + 0.6 * f)[:, None]
    s.rough, s.h = 0.78 + 0.12 * f, 0.002 * f
    d, b, i = cells(P, 18, 14)
    s.h -= 0.004 * (1 - ss(0.02, 0.08, b))
    weather(s, 0.9, 0.2, 0.0, 1.0)
    s.put(0.5 * ss(0.45, 0.7, fbm(P, 5, 3)), np.float32([0.33, 0.27, 0.19]), 0.95)


def dark(s):
    P = s.off
    f = fbm(P, 4, 1)
    s.rgb = np.float32([0.118, 0.098, 0.080]) * (0.55 + 0.9 * f)[:, None]
    s.rough, s.h = 0.85 + 0.1 * f, 0.01 * f
    s.put(0.5 * ss(0.55, 0.7, fbm(P, 9, 2)), np.float32([0.21, 0.15, 0.10]))


def rope(s):
    L, P = s.LO, s.off
    a = np.arctan2(s.L[:, 2], s.L[:, 1])
    tw = 0.5 + 0.5 * np.sin(L[:, 0] * 190 + a * 3)
    s.rgb = mix(np.float32([0.20, 0.165, 0.115]), np.float32([0.52, 0.45, 0.325]), np.clip(tw * 0.8 + 0.4 * (fbm(P, 8, 1) - 0.4), 0, 1))
    s.h, s.rough = 0.005 * tw, np.full(s.n, 0.92, np.float32)
    weather(s, 0.6, 0.2)


def ceramic(s):
    P = s.off
    f = fbm(P, 6, 1)
    s.rgb = mix(np.float32([0.60, 0.585, 0.54]), np.float32([0.80, 0.785, 0.74]), f)
    s.rough, s.h = 0.22 + 0.2 * f, 0.001 * f
    chip = ss(0.66, 0.69, fbm(P, 14, 2) + 0.12 * np.clip(1 - s.de / 0.01, 0, 1))
    s.put(chip, np.float32([0.52, 0.45, 0.36]), 0.9)
    s.h -= 0.002 * chip
    weather(s, 0.9, 0.2)


def brick(s):
    P = s.P
    along = np.where(np.abs(s.N[:, 0]) > np.abs(s.N[:, 1]), P[:, 1], P[:, 0])
    v = np.where(np.abs(s.N[:, 2]) > 0.7, P[:, 1], P[:, 2])
    along = np.where(np.abs(s.N[:, 2]) > 0.7, P[:, 0], along)
    row = np.floor(v / 0.075)
    x = along / 0.25 + 0.5 * np.mod(row, 2)
    col = np.floor(x)
    r = np.modf(np.abs(np.sin(row * 41.3 + col * 17.7) * 9581.3))[0]
    fx, fv = np.abs(x - col - 0.5) * 0.25, np.abs(v / 0.075 - row - 0.5) * 0.075
    j = np.maximum(ss(0.115, 0.121, fx), ss(0.030, 0.0345, fv))
    f, g = fbm(P, 9, 1), fbm(P, 45, 2, 2)
    s.rgb = mix(np.float32([0.30, 0.135, 0.095]), np.float32([0.56, 0.30, 0.205]), np.clip(r * 0.75 + 0.35 * f, 0, 1))
    s.put(j, np.float32([0.47, 0.445, 0.40]) * (0.8 + 0.3 * g)[:, None])
    s.h = 0.007 * (1 - j) + 0.003 * r + 0.003 * g
    s.rough = 0.86 + 0.08 * g
    weather(s, 0.6, 0.4)


def char(s):
    """Burnt timber: black scales, ash in the cracks, brown where it only smouldered."""
    L, P = s.LO, s.off
    d, b, i = cells(L, (9, 26, 26), 15)
    f = fbm(P, 3, 1)
    s.h = 0.012 * ss(0.0, 0.18, b) + 0.004 * i
    s.rgb = np.float32([0.085, 0.080, 0.078]) * (0.6 + 0.9 * i)[:, None]
    s.put(1 - ss(0.0, 0.10, b), np.float32([0.40, 0.385, 0.365]) * (0.6 + 0.6 * f)[:, None], 0.95)
    s.put(0.8 * ss(0.62, 0.72, f), np.float32([0.26, 0.17, 0.105]))
    s.put(0.7 * ss(0.62, 0.8, fbm(P, 7, 2)), np.float32([0.45, 0.43, 0.41]))
    s.rough = 0.62 + 0.25 * i
    weather(s, 0.3, 0.0)


def _pick(im, u, v):
    """Bilinear lookup of any number of points."""
    n, w = len(u), 8192
    size = (n + w - 1) // w * w
    a, b = np.zeros(size, np.float32), np.zeros(size, np.float32)
    a[:n], b[:n] = u, v
    return cv2.remap(im, a.reshape(-1, w), b.reshape(-1, w), cv2.INTER_LINEAR).reshape(-1, 3)[:n]


def picture(s, stem, count, rough=0.7, relief=0.002, dirt=0.35, metal=None):
    """Pictures <stem>_<n>.png, chosen by arg; x of the part = right, y = up. Only the front shows it."""
    s.rgb[:] = np.float32([0.25, 0.22, 0.18])
    front = np.abs(s.N @ np.float32([0, 0, 1])) < 2
    for k in range(count):
        m = np.nonzero((np.abs(s.arg - k) < 0.25) & front)[0]
        if not len(m):
            continue
        im = cv2.cvtColor(cv2.imread(PICS + "%s_%d.png" % (stem, k)), cv2.COLOR_BGR2RGB).astype(np.float32) / 255
        H, W = im.shape[:2]
        u, v = np.clip((s.LN[m, 0] + 1) / 2 * W - 0.5, 0, W - 1), np.clip((1 - s.LN[m, 1]) / 2 * H - 0.5, 0, H - 1)
        c = _pick(im, u, v)
        s.rgb[m] = c
        orm = PICS + "%s_%d_hrm.png" % (stem, k)
        if os.path.exists(orm):
            q = cv2.cvtColor(cv2.imread(orm), cv2.COLOR_BGR2RGB).astype(np.float32) / 255
            q = _pick(q, u, v)
            s.h[m], s.rough[m], s.metal[m] = q[:, 0] * 0.02, q[:, 1], q[:, 2]
        else:
            s.rough[m], s.h[m] = rough, relief * c.mean(1)
    P = s.off
    s.h += 0.0008 * fbm(P, 12, 1)
    s.put(dirt * ss(0.5, 0.75, fbm(P, 4, 2)), np.float32([0.24, 0.20, 0.15]), 0.85)
    s.put(0.8 * dirt * np.clip(1 - s.de / 0.05, 0, 1), np.float32([0.17, 0.14, 0.11]), 0.88)


def sign(s):
    """Painted tin on boards: picture, then the chips of old enamel."""
    picture(s, "sign", 9, 0.45, 0.0006, 0.45)
    P = s.off
    w = 0.6 * fbm(P, 4, 11) + 0.25 * fbm(P, 16, 12) + 0.35 * np.clip(1 - s.de / 0.04, 0, 1)
    s.put(ss(0.62, 0.64, w), np.float32([0.40, 0.145, 0.09]), 0.75)
    s.put(ss(0.655, 0.68, w), rust_colour(P)[0], 0.88)
    s.h -= 0.002 * ss(0.62, 0.64, w)
    s.put(ss(0.72, 0.75, w), np.float32([0.52, 0.50, 0.47]), 0.38, 1.0)
    weather(s, 0.6, 0.15)


def paper(s):
    P = s.off
    f = fbm(P, 9, 1)
    s.rgb = mix(np.float32([0.45, 0.41, 0.32]), np.float32([0.64, 0.60, 0.49]), f)
    line = (np.mod(s.L[:, 1], 0.022) < 0.006) & (noise(P, 40, 2) > 0.45) & (np.abs(s.LN[:, 0]) < 0.8)
    s.put(0.75 * line, np.float32([0.17, 0.16, 0.18]))
    s.rough, s.h = 0.85 + 0.1 * f, 0.002 * f
    s.put(0.5 * ss(0.6, 0.7, fbm(P, 6, 3)), np.float32([0.42, 0.32, 0.19]))


SHADERS = {
    "CONC": conc, "BROKEN": broken, "RUST": rust, "BARE": bare, "GALV": galv, "TAR": tar, "SACK": sack, "BRASS": brass, "BOMB": bomb, "EARTH": earth,
    "GLASS": glass, "LAMP": lamp, "PANE": pane, "RUBBER": rubber, "DARK": dark, "ROPE": rope, "CERAMIC": ceramic, "BRICK": brick, "CHAR": char, "BARK": bark, "DECK": deck, "SIGN": sign,
    "PAPER": paper,
    "PAINT": lambda s: paint(s, (0.27, 0.315, 0.225), (0.45, 0.475, 0.36), 0.5),             # Shield's green
    "AMATOL": amatol,
    "DUDPAINT": lambda s: paint(s, (0.335, 0.345, 0.220), (0.680, 0.665, 0.510), 0.60, 0.40, 0.08),   # olive of 1943, bleached
    "DUDRED": lambda s: paint(s, (0.42, 0.115, 0.075), (0.60, 0.30, 0.22), 0.55, 0.45, 0.05),
    "PAINT2": lambda s: paint(s, (0.50, 0.40, 0.24), (0.67, 0.575, 0.395), 0.5),             # sand of his depots
    "PAINT3": lambda s: paint(s, (0.245, 0.275, 0.305), (0.42, 0.445, 0.455), 0.66),         # grey of 1941
    "TIMBER": lambda s: wood(s, (0.205, 0.165, 0.125), (0.50, 0.44, 0.36), (0.46, 0.365, 0.245)),
    "PLANKNEW": lambda s: wood(s, (0.39, 0.305, 0.205), (0.63, 0.535, 0.395), (0.62, 0.51, 0.36), 0.1, 0.05),
    "CANVAS": lambda s: cloth(s, (0.225, 0.235, 0.150), (0.445, 0.435, 0.300), 520),
    "SHELL": lambda s: shell(s, (0.30, 0.325, 0.24), (0.64, 0.51, 0.18)),
    "SHELLHE": lambda s: shell(s, (0.275, 0.285, 0.275), (0.57, 0.20, 0.12)),
    "PANEL": lambda s: picture(s, "panel", 2, 0.5, 0.004, 0.30), "PHOTO": lambda s: picture(s, "photo", 14, 0.42, 0.0012, 0.22),
    "DIAL": lambda s: picture(s, "dial", 4, 0.3, 0.002, 0.25),
}


# ------------------------------------------------------------------ the atlas
def run(name, size=None):
    t0 = time.time()
    d = dict(np.load(WORK + "atlas_%s.npz" % name))
    size = size or int(d["size"])
    idx, bary = R.rasterize(d["uv"], size)
    used = idx >= 0
    yy, xx = np.nonzero(used)
    tri = idx[yy, xx]
    get = lambda key: R.interp(d[key], idx, bary)  # noqa: E731
    unit = lambda v: v / np.maximum(np.linalg.norm(v, axis=1, keepdims=True), 1e-6)  # noqa: E731
    data = dict(P=get("P"), N=unit(get("N")), L=get("L"), LN=get("LN"), seed=d["seed"][tri], arg=d["arg"][tri])
    density = d["density"][d["mod"][tri]] * size / float(d["size"])                          # texels per metre
    # half length of the part along its grain, and how much the face looks along the grain
    hx = np.abs(d["L"][..., 0]).reshape(len(d["tag"]), -1).max(1) / np.maximum(np.abs(d["LN"][..., 0]).reshape(len(d["tag"]), -1).max(1), 1e-4)
    data["north"] = d["north"]
    data["HX"] = hx[tri].astype(np.float32)
    e1, e2 = d["P"][:, 1] - d["P"][:, 0], d["P"][:, 2] - d["P"][:, 0]
    fn = unit(np.cross(e1, e2))
    A = np.stack([e1, e2, fn], 1)                                                            # gradient of L.x over the face = grain within the face
    b = np.stack([d["L"][:, 1, 0] - d["L"][:, 0, 0], d["L"][:, 2, 0] - d["L"][:, 0, 0], np.zeros(len(e1), np.float32)], 1)
    det = np.linalg.det(A)
    ok = np.abs(det) > 1e-12
    grad = np.zeros_like(fn)
    grad[ok] = np.linalg.solve(A[ok].astype(np.float64), b[ok].astype(np.float64)[..., None])[..., 0]
    data["gN"] = np.sqrt(np.clip(1 - (grad ** 2).sum(1), 0, 1))[tri].astype(np.float32)
    # distance to convex and concave edges, in metres
    for key, sign_ in (("de", 1), ("dc", -1)):
        im = np.full((size, size), 255, np.uint8)
        for x0, y0, x1, y1, s_ in d["edges"][d["edges"][:, 4] == sign_]:
            cv2.line(im, (int(round(x0 * size - 0.5)), int(round((1 - y0) * size - 0.5))), (int(round(x1 * size - 0.5)), int(round((1 - y1) * size - 0.5))), 0, 1)
        dist = cv2.distanceTransform(im, cv2.DIST_L2, 5) if (im == 0).any() else np.full((size, size), 1e3, np.float32)
        data[key] = np.minimum(dist[yy, xx] / density, 9).astype(np.float32)
    # occlusion: spread over the seams, then smooth
    mask = d["ao_mask"].astype(np.float32)
    for key in ("ao", "ao_near"):
        a, w = d[key] * mask, mask
        a, w = cv2.GaussianBlur(a, (0, 0), 0.8), cv2.GaussianBlur(w, (0, 0), 0.8)
        a = a / np.maximum(w, 1e-4)
        a[w < 0.02] = 1
        data[key] = np.clip(cv2.resize(a, (size, size), interpolation=cv2.INTER_LINEAR)[yy, xx], 0, 1)
    tags = [str(t) for t in d["tags"]]
    tag = d["tag"][tri]
    h, rgb, rough, metal = np.zeros(len(yy), np.float32), np.zeros((len(yy), 3), np.float32), np.ones(len(yy), np.float32), np.zeros(len(yy), np.float32)
    for t in np.unique(tag):
        k = np.nonzero(tag == t)[0]
        s = S(data, k)
        SHADERS[tags[t]](s)
        h[k], rgb[k], rough[k], metal[k] = s.h, s.rgb, s.rough, s.metal
        print("  %-8s %8d texels  %.0f s" % (tags[t], len(k), time.time() - t0), flush=True)
    # relief to normals: differences only inside a chart
    H, M, D = np.zeros((size, size), np.float32), used, np.ones((size, size), np.float32)
    H[yy, xx], D[yy, xx] = h, density
    part = np.full((size, size), -1, np.int32)
    part[yy, xx] = d["part"][tri] + 100000 * d["mod"][tri]

    def slope(axis):
        a, b_ = np.roll(H, -1, axis), np.roll(H, 1, axis)
        ma, mb = np.roll(part, -1, axis) == part, np.roll(part, 1, axis) == part
        a, b_ = np.where(ma, a, H), np.where(mb, b_, H)
        return (a - b_) / np.maximum(ma.astype(np.float32) + mb, 1) * D
    gx, gy = np.clip(slope(1), -1.6, 1.6), np.clip(slope(0), -1.6, 1.6)
    n = np.stack([-gx, -gy, np.ones_like(gx)], -1)                                           # rows run down: this is the DirectX green
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    ao = data["ao"] * (0.55 + 0.45 * data["ao_near"])
    small = np.clip((cv2.GaussianBlur(H, (0, 0), 3) - H)[yy, xx] / 0.012, 0, 1)
    ao = np.clip(ao * (1 - 0.5 * small), 0.08, 1)
    rgb = np.clip(rgb * (0.72 + 0.28 * ao)[:, None], 0, 1)
    BC, OR, NR = np.zeros((size, size, 3), np.float32), np.zeros((size, size, 3), np.float32), n * 0.5 + 0.5
    BC[yy, xx], OR[yy, xx] = rgb, np.stack([ao, np.clip(rough, 0.05, 1), np.clip(metal, 0, 1)], 1)
    NR[~M] = (0.5, 0.5, 1)
    # bleed over the seams
    _d, lab = cv2.distanceTransformWithLabels((~M).astype(np.uint8), cv2.DIST_L2, 5, labelType=cv2.DIST_LABEL_PIXEL)
    first = np.zeros(lab.max() + 1, np.int64)
    flat = np.nonzero(M.ravel())[0]
    first[lab.ravel()[flat]] = flat
    src = first[lab]
    near = (_d < 12) & ~M
    for im in (BC, OR, NR):
        im[near] = im.reshape(-1, 3)[src[near]]
    os.makedirs(OUT, exist_ok=True)
    for suffix, im in (("BC", BC), ("N", NR), ("ORM", OR)):
        cv2.imwrite(OUT + "T_VEL_GUN_%s_%s.png" % (name, suffix), cv2.cvtColor((np.clip(im, 0, 1) * 255 + 0.5).astype(np.uint8), cv2.COLOR_RGB2BGR))
    print("PAINTED %s %d px in %.0f s, texels used %.0f %%" % (name, size, time.time() - t0, 100 * M.mean()))


if __name__ == "__main__":
    run(sys.argv[1], int(sys.argv[sys.argv.index("--size") + 1]) if "--size" in sys.argv else None)
