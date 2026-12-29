"""The eight ground textures of Ger_Velbert, made from stones, straw, twigs, clods and plates that are laid one over the other, tiling.

    python Source/Tools/VelbertMap/terrain/vel_ground_textures.py [Burnt Grass ...]   ->  V:/RR_Velbert/terrain/texsrc/

T_VEL_<name>_D.png = sRGB colour. T_VEL_<name>_M.png = DirectX normal x, normal y, height, roughness (linear).
_N and _ORM pictures beside them are only for pbr_gate.py (sets.json).
"""
import json
import math
import sys

import cv2
import numpy as np
from PIL import Image
from scipy import ndimage

S = 2048
OUT = "V:/RR_Velbert/terrain/texsrc/"
rng = np.random.default_rng(1944)


def fbm(n0, octaves=5, fall=0.55):
    out, amp = np.zeros((S, S), np.float32), 1.0
    for o in range(octaves):
        n = n0 * 2 ** o
        if n > S // 2:
            break
        grid = np.pad(rng.standard_normal((n, n)).astype(np.float32), 3, mode="wrap")
        big = cv2.resize(grid, None, fx=S / n, fy=S / n, interpolation=cv2.INTER_CUBIC)
        a = int(3 * S / n)
        out += amp * big[a:a + S, a:a + S]
        amp *= fall
    return (out - out.mean()) / out.std()


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    return a + (b - a) * (t[..., None] if a.ndim == 3 or np.ndim(b) == 1 or np.ndim(b) == 3 else t)


class Tile:
    """Colour (linear), height in cm, roughness."""

    def __init__(self, cm_per_px):
        self.c, self.h, self.r, self.cm = np.zeros((S, S, 3), np.float32), np.zeros((S, S), np.float32), np.full((S, S), 0.9, np.float32), cm_per_px
        self.fine, self.grain = fbm(256, 3), fbm(700, 2)

    def soil(self, colours, scales=(5, 23, 90), height=2.0, rough=0.92):
        """Three or more earths that lie in patches; crumbs in the height."""
        a, b, c = (fbm(s, 5) for s in scales)
        col = np.broadcast_to(np.float32(colours[0]), (S, S, 3)).copy()
        for k, tint in enumerate(colours[1:]):
            field = (a, b, c)[k % 3] * 0.6 + (b, c, a)[k % 3] * 0.6
            col = mix(col, np.float32(tint), step(0.25, 1.0, field if k % 2 == 0 else -field))
        crumbs = np.abs(self.fine) ** 0.8
        self.c = col * (1 + 0.16 * b + 0.18 * self.fine + 0.10 * self.grain)[..., None].clip(0.35, 2)
        self.h = height * (0.5 * a + 0.5 * b + 0.25 * c + 0.30 * crumbs)
        self.r = np.clip(rough + 0.03 * b - 0.10 * step(0.8, 1.8, -a), 0.3, 1)

    def stones(self, count, size_cm, colours, flat=0.45, facets=0, where=None, sink=0.35, rough=(0.55, 0.85), order=1.8):
        """size_cm = (smallest, largest) radius. facets > 0: angular pieces."""
        done = tries = 0
        radii = size_cm[0] * (size_cm[1] / size_cm[0]) ** (rng.random(count * 6) ** order)
        radii[:count * 3] = np.sort(radii[:count * 3])
        while done < count and tries < count * 6:
            r = radii[tries] / self.cm
            tries += 1
            cx, cy = rng.integers(0, S, 2)
            if where is not None and rng.random() > where[cy, cx]:
                continue
            n = int(r * 1.45) + 2
            yy, xx = np.mgrid[-n:n + 1, -n:n + 1].astype(np.float32)
            a, e = rng.uniform(0, 6.28), rng.uniform(1.0, 1.5)
            u, v = (xx * math.cos(a) + yy * math.sin(a)) / r / e ** 0.5, (-xx * math.sin(a) + yy * math.cos(a)) / r * e ** 0.5
            if facets:
                t = np.sort(rng.uniform(0, 6.28, facets))
                d = np.max([(u * math.cos(q) + v * math.sin(q)) / rng.uniform(0.62, 1.0) for q in t], axis=0)
                top = np.minimum(1.0, (1 - d) * rng.uniform(2, 5)) + 0.25 * (u * rng.uniform(-1, 1) + v * rng.uniform(-1, 1))
            else:
                ang = np.arctan2(v, u)
                d = np.hypot(u, v) * (1 + 0.09 * np.sin(2 * ang + rng.uniform(0, 6)) + 0.06 * np.sin(3 * ang + rng.uniform(0, 6)))
                top = np.sqrt(np.clip(1 - d * d, 0, 1))
            iy, ix = np.mod(np.arange(cy - n, cy + n + 1), S), np.mod(np.arange(cx - n, cx + n + 1), S)
            g = np.ix_(iy, ix)
            base = self.h[cy, cx]
            z = base + r * self.cm * flat * (top - sink)
            m = (d < 1) & (z > self.h[g])
            if not m.any():
                continue
            tone = np.float32(colours[rng.integers(len(colours))]) * rng.uniform(0.72, 1.30)
            skin = (1 + 0.16 * self.fine[g] + 0.10 * self.grain[g] + 0.18 * (top - 0.7)).clip(0.4, 1.8)
            c, h, q = self.c[g], self.h[g], self.r[g]
            shade = ~m & (np.hypot(u, v) < 1.32)                       # dirt line round the stone
            c[shade] *= 0.72
            c[m], h[m], q[m] = (tone * skin[..., None])[m], z[m], np.clip(rng.uniform(*rough) + 0.06 * self.fine[g], 0.25, 1)[m]
            self.c[g], self.h[g], self.r[g] = c, h, q
            done += 1

    def blades(self, count, length_cm, width_cm, colours, lift=1.0, where=None, turn=None, clump=0, rough=0.85, bend=0.6):
        """Straw, stalks, twigs: bent strokes, the last ones on top. clump > 0: so many strokes leave one point."""
        n_points = 7
        centre, a0 = None, 0.0
        for k in range(count):
            if clump == 0 or k % clump == 0:
                for _ in range(20):
                    centre = rng.uniform(0, S, 2)
                    if where is None or rng.random() < where[int(centre[1]), int(centre[0])]:
                        break
                else:
                    continue
            a = rng.uniform(0, 6.283) if turn is None or clump else rng.normal(turn, 0.5)
            length = rng.uniform(*length_cm) / self.cm
            start = centre + rng.normal(0, 0.10 * length, 2) if clump else centre
            curve = rng.normal(0, bend)
            t = np.linspace(0, 1, n_points)
            ang = a + curve * t
            pts = start + np.cumsum(np.stack([np.cos(ang), np.sin(ang)], 1) * length / n_points, axis=0)
            shine = float(np.clip(rough + rng.uniform(-0.28, 0.10), 0.3, 1))
            w = max(1, int(round(rng.uniform(*width_cm) / self.cm)))
            tone = np.float32(colours[rng.integers(len(colours))]) * rng.uniform(0.65, 1.35)
            base = float(self.h[int(centre[1]) % S, int(centre[0]) % S]) * 0.6 + lift * rng.uniform(0.3, 1.0)
            lo, hi = pts.min(0) - w, pts.max(0) + w
            for ox in (-S, 0, S):
                if hi[0] + ox < 0 or lo[0] + ox >= S:
                    continue
                for oy in (-S, 0, S):
                    if hi[1] + oy < 0 or lo[1] + oy >= S:
                        continue
                    p = np.round(pts + (ox, oy)).astype(np.int32)[None]
                    q = p + np.int32([1, 1])
                    cv2.polylines(self.c, q, False, [float(v) * 0.35 for v in tone], w)      # its own thin shadow
                    cv2.polylines(self.c, p, False, [float(v) for v in tone], w)
                    cv2.polylines(self.h, p, False, base, w)
                    cv2.polylines(self.r, p, False, shine, w)

    def save(self, name, strength=1.0, metal=0.0):
        """strength 1 = the true slope of the heights."""
        h = ndimage.gaussian_filter(self.h, 0.8, mode="wrap")
        low = ndimage.gaussian_filter(h, 60, mode="wrap")
        dx, dy = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / (2 * self.cm) * strength, (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / (2 * self.cm) * strength
        k = np.maximum(1.0, np.hypot(dx, dy) / 1.6)
        n = np.dstack([-dx / k, -dy / k, np.ones_like(h)])
        n /= np.linalg.norm(n, axis=2, keepdims=True)
        rel = h - 0.9 * low
        lo, hi = np.percentile(rel, (1, 99))
        height = np.clip((rel - lo) / (hi - lo), 0, 1)
        cavity = np.clip((ndimage.gaussian_filter(h, 6, mode="wrap") - h) / (1.5 + h.std()), 0, 1)
        lin = self.c * (1 - 0.55 * cavity)[..., None]
        if name != "Rock":                                                          # large patches would show the tile from the player's height: they come from the paint and the noise
            wide = ndimage.gaussian_filter(lin, (S / 11, S / 11, 0), mode="wrap")
            lin = lin * (lin.mean((0, 1)) / np.maximum(wide, 1e-3)) ** 0.8
        lin = np.clip(lin, 0.004, 0.9)
        srgb = np.where(lin <= 0.0031308, lin * 12.92, 1.055 * lin ** (1 / 2.4) - 0.055)
        img = lambda a: Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8))
        rough = np.clip(self.r + 0.05 * self.fine * 0.5 + 0.10 * cavity, 0.2, 1)
        img(srgb).save(OUT + "T_VEL_%s_D.png" % name)
        img(np.dstack([n[..., 0] * 0.5 + 0.5, n[..., 1] * 0.5 + 0.5, height, rough])).save(OUT + "T_VEL_%s_M.png" % name)
        img(n * 0.5 + 0.5).save(OUT + "T_VEL_%s_N.png" % name)
        img(np.dstack([1 - 0.8 * cavity, rough, np.zeros_like(h)])).save(OUT + "T_VEL_%s_ORM.png" % name)
        luma = lin @ np.float32([0.299, 0.587, 0.114])
        print("%-7s mean linear %.4f rgb %s" % (name, luma.mean(), lin.mean((0, 1)).round(3)), flush=True)


ASH, CHAR, BROWN, UMBER, OCHRE = (0.115, 0.110, 0.105), (0.018, 0.016, 0.015), (0.075, 0.048, 0.030), (0.045, 0.030, 0.021), (0.140, 0.092, 0.045)
STRAW = [(0.24, 0.17, 0.075), (0.19, 0.13, 0.060), (0.29, 0.22, 0.110), (0.13, 0.095, 0.050), (0.16, 0.15, 0.062)]


def burnt():
    t = Tile(600 / S)
    t.soil([BROWN, CHAR, (0.095, 0.052, 0.028), (0.085, 0.080, 0.074), UMBER], (4, 14, 60), 2.6)
    patch = step(-0.2, 0.9, fbm(5, 4))
    t.stones(3600, (1.2, 8.5), [(0.09, 0.085, 0.080), (0.11, 0.080, 0.055), (0.05, 0.045, 0.045), (0.13, 0.12, 0.105)], 0.55, 0)
    t.blades(5200, (6, 22), (0.3, 0.6), STRAW, 1.2, patch, clump=22)
    t.blades(420, (12, 55), (0.6, 1.8), [CHAR, (0.03, 0.022, 0.018), (0.10, 0.085, 0.07)], 2.0, bend=0.3, rough=0.7)
    t.stones(900, (0.8, 3.0), [CHAR, (0.028, 0.026, 0.028)], 0.5, 6, step(0, 1, -fbm(6, 3)), rough=(0.35, 0.6))
    t.save("Burnt", 0.9)


def grass():
    t = Tile(500 / S)
    t.soil([(0.078, 0.058, 0.032), (0.090, 0.068, 0.034), (0.060, 0.047, 0.029), (0.076, 0.076, 0.036)], (6, 20, 70), 2.0)
    t.stones(260, (1.0, 5.0), [(0.10, 0.098, 0.092), (0.12, 0.10, 0.075)], 0.5)
    dense = 0.55 + 0.45 * step(-1.1, 0.3, fbm(7, 4))                               # thinner, never bare: dark holes read as leopard spots
    t.blades(17000, (10, 30), (0.3, 0.7), [(0.085, 0.060, 0.030), (0.060, 0.055, 0.026), (0.10, 0.075, 0.035)], 1.2, dense, clump=26)
    t.blades(24000, (9, 32), (0.25, 0.6), STRAW + [(0.10, 0.115, 0.045), (0.075, 0.095, 0.038)], 2.6, dense, clump=34, bend=0.9)
    t.blades(1200, (10, 26), (0.3, 0.7), [(0.33, 0.26, 0.14), (0.28, 0.20, 0.10)], 3.4, bend=0.4)
    t.save("Grass", 0.75)


def heath():
    t = Tile(600 / S)
    t.soil([(0.034, 0.028, 0.020), (0.050, 0.052, 0.022), (0.060, 0.036, 0.026), (0.026, 0.030, 0.018)], (5, 18, 80), 2.6)
    moss = step(0.1, 0.9, fbm(9, 4))
    t.c = mix(t.c, np.float32((0.066, 0.068, 0.030)) * (1 + 0.30 * t.fine)[..., None].clip(0.3, 2), moss * 0.8)
    t.h += 2.2 * moss + 0.6 * moss * t.fine
    t.stones(520, (1.5, 9.0), [(0.13, 0.13, 0.13), (0.15, 0.13, 0.10), (0.075, 0.085, 0.06)], 0.5)
    tuft = step(-0.4, 0.7, -fbm(6, 4))
    t.blades(12000, (5, 20), (0.35, 0.9), [(0.085, 0.040, 0.032), (0.060, 0.032, 0.026), (0.11, 0.060, 0.045)], 2.6, tuft, clump=30)
    t.blades(13000, (2, 8), (0.4, 1.0), [(0.110, 0.045, 0.080), (0.075, 0.035, 0.060), (0.055, 0.065, 0.030), (0.14, 0.075, 0.085), (0.050, 0.045, 0.028)], 5.0, tuft, clump=40)
    t.blades(6500, (9, 26), (0.25, 0.5), STRAW, 3.0, 0.25 + 0.75 * (1 - tuft), clump=16)
    t.save("Heath", 0.7)


def field():
    t = Tile(880 / S)
    t.soil([(0.066, 0.043, 0.028), (0.118, 0.078, 0.048), (0.036, 0.025, 0.018), (0.108, 0.092, 0.068)], (5, 22, 90), 1.6)
    y, x = np.mgrid[0:S, 0:S].astype(np.float32)
    wob = 34.0 * fbm(3, 3) + 9.0 * fbm(14, 4)
    row = 0.5 + 0.5 * np.cos(2 * np.pi * (y + wob) / S * 15)                        # 59 cm furrows, east-west in the picture
    whole = 0.18 + 0.82 * step(-0.6, 0.9, fbm(4, 4)) * step(-1.5, -0.2, fbm(17, 3))      # a field left lying: furrows washed out in places, never even rows
    row = 0.5 + (row - 0.5) * whole * (0.75 + 0.25 * step(-1, 1, fbm(40, 2)))
    t.h += 6.0 * row ** 0.8
    t.c *= (0.60 + 0.62 * row)[..., None]
    t.r = np.clip(t.r - 0.22 * step(0.35, 0.0, row), 0.3, 1)
    ridge = step(0.15, 0.8, row)
    t.stones(6800, (2.0, 9.0), [(0.080, 0.050, 0.031), (0.060, 0.039, 0.026), (0.105, 0.070, 0.044)], 0.62, 7, 0.25 + 0.75 * ridge, rough=(0.85, 0.97))
    t.stones(700, (1.0, 4.0), [(0.18, 0.17, 0.155), (0.12, 0.11, 0.10)], 0.5)
    t.blades(7000, (6, 24), (0.3, 0.7), STRAW, 1.6, 0.15 + 0.6 * (1 - ridge), clump=5, bend=0.3)
    t.save("Field", 0.8)


def slag():
    t = Tile(600 / S)
    t.soil([(0.040, 0.038, 0.040), (0.070, 0.066, 0.066), (0.080, 0.042, 0.024), (0.024, 0.024, 0.028), (0.105, 0.098, 0.090)], (4, 16, 70), 2.0, 0.86)
    rust = step(-0.1, 1.0, fbm(4, 4))
    t.stones(12000, (1.0, 5.5), [(0.050, 0.048, 0.050), (0.130, 0.122, 0.112), (0.022, 0.022, 0.025)], 0.6, 7, rough=(0.45, 0.85))
    t.stones(3000, (1.2, 7.0), [(0.110, 0.050, 0.024), (0.085, 0.045, 0.028), (0.14, 0.075, 0.036)], 0.6, 7, 0.1 + 0.9 * rust, rough=(0.7, 0.95))
    t.stones(1300, (2.0, 13.0), [(0.024, 0.029, 0.042), (0.044, 0.040, 0.052), (0.115, 0.108, 0.100)], 0.6, 6, rough=(0.22, 0.5))
    t.save("Slag", 0.8)


def gravel():
    t = Tile(500 / S)
    t.soil([(0.085, 0.072, 0.055), (0.060, 0.054, 0.046), (0.110, 0.092, 0.066), (0.048, 0.050, 0.036)], (4, 14, 60), 1.8, 0.8)
    pal = [(0.105, 0.108, 0.112), (0.075, 0.083, 0.096), (0.135, 0.115, 0.088), (0.215, 0.205, 0.190), (0.090, 0.066, 0.048), (0.040, 0.044, 0.050), (0.13, 0.085, 0.060)]
    t.stones(9000, (1.0, 4.5), pal, 0.65, 0, rough=(0.45, 0.8))
    t.stones(2600, (3.0, 11.0), pal, 0.6, 0, step(-0.9, 0.6, fbm(5, 3)), rough=(0.4, 0.75))
    t.stones(170, (9.0, 24.0), pal, 0.55, 0, rough=(0.45, 0.75))
    t.stones(2600, (0.5, 1.8), pal, 0.6, 0)
    t.save("Gravel", 0.8)


def road():
    t = Tile(800 / S)
    t.soil([(0.098, 0.080, 0.060), (0.060, 0.046, 0.033), (0.140, 0.118, 0.090), (0.044, 0.037, 0.031), (0.085, 0.080, 0.074)], (4, 15, 60), 1.5, 0.9)
    bare = step(-0.5, 0.8, fbm(5, 4))
    pal = [(0.21, 0.20, 0.185), (0.115, 0.115, 0.12), (0.165, 0.128, 0.090), (0.055, 0.052, 0.052)]
    t.stones(15000, (1.0, 4.0), pal, 0.45, 6, 0.25 + 0.75 * bare)
    t.stones(2400, (2.5, 9.0), pal, 0.40, 7, bare, sink=0.5)
    puddle = step(1.0, 1.7, -fbm(7, 4))
    t.c = mix(t.c, np.float32((0.050, 0.040, 0.031)), puddle * 0.75)
    t.h = t.h - 1.2 * puddle
    t.r = np.clip(t.r - 0.40 * puddle, 0.28, 1)
    t.blades(500, (4, 16), (0.3, 0.6), STRAW, 0.7, bend=0.3)
    t.save("Road", 0.95)


def slate():
    t = Tile(600 / S)
    t.soil([(0.066, 0.070, 0.076), (0.050, 0.054, 0.062), (0.090, 0.084, 0.074), (0.070, 0.056, 0.042)], (5, 18, 70), 2.0, 0.8)
    pal = [(0.078, 0.085, 0.096), (0.060, 0.066, 0.076), (0.100, 0.100, 0.100), (0.092, 0.074, 0.056), (0.115, 0.110, 0.095), (0.070, 0.076, 0.070)]
    t.stones(900, (9.0, 42.0), pal, 0.16, 6, rough=(0.45, 0.8), sink=0.3, order=1.3)
    t.stones(2600, (2.0, 10.0), pal, 0.35, 5, step(-0.2, 1.0, fbm(6, 4)), rough=(0.5, 0.85))
    lichen = step(1.0, 1.6, fbm(28, 4) * 0.7 + fbm(5, 3) * 0.7)
    t.c = mix(t.c, np.float32((0.125, 0.130, 0.070)), lichen * 0.7)
    t.blades(1500, (5, 18), (0.3, 0.6), STRAW, 1.0, clump=14)
    t.save("Slate", 1.0)


def rock():
    """The face of single stones (2 m): fine beds, breaks, rust and lichen. For the kerbs, guard stones, heaps and blocks."""
    t = Tile(200 / S)
    t.soil([(0.105, 0.108, 0.112), (0.075, 0.080, 0.088), (0.140, 0.122, 0.095), (0.062, 0.060, 0.062), (0.130, 0.130, 0.128)], (4, 13, 50), 0.35, 0.78)
    y = np.mgrid[0:S, 0:S][0].astype(np.float32)
    warp = 60 * fbm(3, 3) + 14 * fbm(20, 3)
    bed = sum(a * np.sin(2 * np.pi * (y + warp) / S * n + q) for n, a, q in ((9, 1.0, 0.3), (23, 0.7, 1.9), (47, 0.5, 4.0), (90, 0.3, 2.2)))
    ledge = step(-0.3, 0.3, bed)
    t.h += 0.55 * ledge + 0.12 * bed
    t.c *= (0.72 + 0.40 * ledge + 0.06 * bed)[..., None]
    crack = step(0.10, 0.02, np.abs(fbm(5, 5))) * step(-0.3, 0.6, fbm(4, 3))
    t.h -= 0.8 * crack
    t.c *= (1 - 0.7 * crack)[..., None]
    rust = step(0.7, 1.6, fbm(7, 5) + 0.4 * bed * 0.5)
    t.c = mix(t.c, np.float32((0.115, 0.062, 0.030)), rust * 0.7)
    lichen = step(1.0, 1.5, fbm(14, 5) * 0.8 + fbm(4, 3) * 0.6)
    t.c = mix(t.c, np.float32((0.165, 0.165, 0.095)), lichen * 0.8)
    pale = step(1.1, 1.6, fbm(18, 5))
    t.c = mix(t.c, np.float32((0.215, 0.215, 0.200)), pale * 0.7)
    t.h += 0.10 * (lichen + pale)
    t.r = np.clip(t.r + 0.16 * lichen - 0.20 * step(0.3, 1.2, fbm(6, 4)), 0.3, 1)
    t.save("Rock", 1.2)


if __name__ == "__main__":
    ALL = dict(Rock=rock, Burnt=burnt, Grass=grass, Heath=heath, Field=field, Slag=slag, Gravel=gravel, Road=road, Slate=slate)
    for key in sys.argv[1:] or ALL:
        ALL[key]()
    sets = [{"name": "T_VEL_" + k, "base": OUT + "T_VEL_%s_D.png" % k, "normal": OUT + "T_VEL_%s_N.png" % k, "orm": OUT + "T_VEL_%s_ORM.png" % k, "has_metal": False} for k in ALL]
    json.dump(sets, open(OUT + "sets.json", "w"), indent=1)
