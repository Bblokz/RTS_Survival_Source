"""Noise brushes for the SK_Kursk ground paint: stamps with a torn, bristled, spattered, fingered or scabbed alpha, and strokes
that scatter them along a line, a border or a slope. ku_terrain_gen.build_layers() paints with them.

    python ku_brushes.py        # contact sheet of every tip -> Saved/SkirmishMaps/Kursk/agents/landscape/brushes.png

A tip is a 256 px alpha, 0..1, drawn once per variant from a fixed seed: the same script always gives the same map. +U is the
stroke's direction. The canvas is the landscape's own 1 m vertex grid, so a tip under about 5 m across loses its shape: grain
finer than that is the shader's job (T_KU_BrushNoise).
"""
import functools
import hashlib
import math
import os

import numpy as np
from scipy import ndimage

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Kursk/agents/landscape"
CACHE = OUT + "/brush_cache"
VERSION = hashlib.md5(open(os.path.abspath(__file__), "rb").read().split(b"class Canvas")[0]).hexdigest()[:8]     # the tips' code only
N = 256
VARIANTS = 7


def _smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def _noise(rng, su, sv, octaves=3):
    """0..1 noise; su, sv = feature length in px along and across the stroke."""
    out, amp = np.zeros((N, N)), 1.0
    fv, fu = np.fft.fftfreq(N)[:, None], np.fft.rfftfreq(N)[None]
    for _ in range(octaves):
        blur = np.exp(-2.0 * (math.pi ** 2) * ((max(0.6, sv / 2.5) * fv) ** 2 + (max(0.6, su / 2.5) * fu) ** 2))    # a gaussian, in frequency
        a = np.fft.irfft2(np.fft.rfft2(rng.standard_normal((N, N))) * blur, s=(N, N))
        out += amp * a / a.std()
        amp, su, sv = amp * 0.55, su * 0.5, sv * 0.5
    order = np.argsort(np.argsort(out.ravel())).reshape(N, N)          # by rank: every tip has the same share of light and dark
    return order / float(N * N - 1)


V, U = [(g - N / 2.0 + 0.5) / (N / 2.0) for g in np.mgrid[0:N, 0:N].astype(float)]
R = np.hypot(U, V)


def _torn(rng):
    """A ragged patch with bays, holes and loose islands."""
    lobe = R + (_noise(rng, 70, 70, 2) - 0.5) * 0.75
    body = _smooth(0.95, 0.30, lobe)
    return _smooth(0.36, 0.62, body * 0.72 + (_noise(rng, 26, 26, 4) - 0.5) * 0.62 + 0.05) * _smooth(1.0, 0.82, R)


def _bristle(rng):
    """A dry brush drawn along +U: threads that start and stop at different places."""
    start, stop = -0.75 + _noise(rng, 900, 9, 2) * 0.75, 0.95 - _noise(rng, 900, 9, 2) * 0.95
    run = _smooth(-0.10, 0.12, U - start) * _smooth(-0.16, 0.12, stop - U)
    return run * _smooth(0.34, 0.66, _noise(rng, 130, 9, 3)) * _smooth(0.98, 0.55, np.abs(V) + (_noise(rng, 80, 30, 2) - 0.5) * 0.3)


def _spatter(rng):
    """Thrown earth: solid in the middle, clods that shrink outwards."""
    out = _smooth(0.42, 0.12, R + (_noise(rng, 34, 34, 3) - 0.5) * 0.5)
    for _ in range(95):
        r, a = 0.10 + 0.82 * rng.random() ** 0.8, rng.random() * 2.0 * math.pi
        s = (0.022 + 0.085 * rng.random() ** 2) * (1.25 - r)
        du, dv = U - r * math.cos(a), V - r * math.sin(a)
        ur, vr = du * math.cos(a) + dv * math.sin(a), -du * math.sin(a) + dv * math.cos(a)
        out = np.maximum(out, _smooth(1.25, 0.55, np.hypot(ur / 1.7, vr) / s) * (1.05 - 0.5 * r))
    return np.clip(out, 0.0, 1.0)


def _fingers(rng):
    """Wash: a solid head at -U that runs out in narrowing tongues towards +U."""
    reach = -0.35 + 1.25 * _noise(rng, 900, 26, 2)
    wave = ndimage.map_coordinates(reach, [np.clip((V + (_noise(rng, 90, 90, 2) - 0.5) * 0.35 + 1.0) * N / 2.0, 0, N - 1), np.full((N, N), N // 2)], order=1, mode="nearest")
    body = _smooth(0.14, -0.14, U - wave) * _smooth(-1.0, -0.72, U)
    return body * _smooth(0.98, 0.66, np.abs(V)) * _smooth(0.10, 0.42, _noise(rng, 60, 22, 3) + 0.25 - 0.25 * U)


def _scab(rng):
    """Broken crust: plates with gaps, fewer and smaller towards the rim."""
    pts = rng.random((120, 2)) * 2.0 - 1.0
    from scipy.spatial import cKDTree
    warp = [(_noise(rng, 40, 40, 2) - 0.5) * 0.14 for _ in range(2)]
    d, i = cKDTree(pts).query(np.stack([(U + warp[0]).ravel(), (V + warp[1]).ravel()], 1), k=2)
    gap = (d[:, 1] - d[:, 0]).reshape(N, N)
    keep = rng.random(120)[i[:, 0]].reshape(N, N) > _smooth(0.15, 1.0, R + (_noise(rng, 80, 80, 1) - 0.5) * 0.4) * 1.05
    return ndimage.gaussian_filter(_smooth(0.015, 0.07, gap) * keep, 1.6) * _smooth(1.0, 0.88, R)


TIPS = {"torn": _torn, "bristle": _bristle, "spatter": _spatter, "fingers": _fingers, "scab": _scab}


@functools.lru_cache(maxsize=None)
def tip(name, variant):
    """From the cache of this very script version, or drawn and cached."""
    path = os.path.join(CACHE, "%s_%s_%d.npy" % (VERSION, name, variant))
    if os.path.exists(path):
        return np.load(path)
    t = TIPS[name](np.random.default_rng(1000 * sorted(TIPS).index(name) + variant)).astype(np.float32)
    os.makedirs(CACHE, exist_ok=True)
    np.save(path, t)
    return t


class Canvas:
    """One coat of paint, 0..1, on the landscape's vertices. X, Y = world cm of every vertex, x north (falls with the row), y east."""

    def __init__(self, shape, size_cm, quad_cm, seed):
        self.a = np.zeros(shape, np.float32)
        self.size, self.quad, self.rng = size_cm, quad_cm, np.random.default_rng(seed)

    def stamp(self, name, x, y, radius, yaw=0.0, aspect=1.0, strength=1.0, erase=False):
        """radius along the stroke (cm), radius / aspect across it; yaw in degrees, 0 = north, 90 = east."""
        t, flip = tip(name, int(self.rng.integers(VARIANTS))), 1.0 if self.rng.random() < 0.5 else -1.0
        q = self.quad
        ci, cj, k = (self.size / 2.0 - x) / q, (y + self.size / 2.0) / q, int(radius / q) + 2
        i0, i1, j0, j1 = max(0, int(ci) - k), min(self.a.shape[0], int(ci) + k + 1), max(0, int(cj) - k), min(self.a.shape[1], int(cj) + k + 1)
        if i0 >= i1 or j0 >= j1:
            return
        ii, jj = np.mgrid[i0:i1, j0:j1]
        dx, dy = (ci - ii) * q, (jj - cj) * q
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        u, v = (dx * c + dy * s) / radius, flip * (-dx * s + dy * c) / (radius / aspect)
        # blurred to the vertex spacing first, or thin threads alias into dots
        blur = N * q / (2.0 * radius) * 0.45
        t = _blurred(name, t, _step(blur), _step(blur * aspect))
        val = ndimage.map_coordinates(t, [(v + 1.0) * N / 2.0 - 0.5, (u + 1.0) * N / 2.0 - 0.5], order=1, mode="constant") * strength
        w = self.a[i0:i1, j0:j1]
        w[...] = w * (1.0 - val) if erase else np.maximum(w, val) + np.minimum(w, val) * 0.35 * (1.0 - np.maximum(w, val))

    def stroke(self, name, pts, radius, spacing, scatter=0.0, turn=0.0, aspect=1.0, strength=(0.6, 1.0), jitter=0.35, skip=0.0, erase=False, side=0.0):
        """Stamps along a line of points (cm). scatter: sideways, cm. turn: random yaw, degrees, on top of the line's own.
        skip: share of stamps left out, in runs. side: constant offset to the right of the line."""
        p = np.asarray(pts, float)
        seg = np.hypot(*np.diff(p, axis=0).T)
        s = np.concatenate([[0.0], np.cumsum(seg)])
        run = 0.0
        at = self.rng.random() * spacing
        while at < s[-1]:
            k = min(int(np.searchsorted(s, at, "right")) - 1, len(seg) - 1)
            f = (at - s[k]) / max(seg[k], 1e-6)
            d = (p[k + 1] - p[k]) / max(seg[k], 1e-6)
            run = 0.75 * run + 0.25 * self.rng.random()                      # a slow random walk: gaps come in stretches
            if run >= 0.5 * skip + 0.25 * (skip > 0.0) * skip:
                off = side + self.rng.normal() * scatter
                x, y = p[k] + (p[k + 1] - p[k]) * f + np.array([-d[1], d[0]]) * off
                self.stamp(name, x, y, radius * (1.0 + jitter * (self.rng.random() * 2.0 - 1.0)),
                           math.degrees(math.atan2(d[1], d[0])) + self.rng.uniform(-turn, turn), aspect, self.rng.uniform(*strength), erase)
            at += spacing * self.rng.uniform(0.6, 1.4)

    def border(self, name, inside, radius, spacing, yaw=None, out=0.0, aspect=1.0, strength=(0.6, 1.0), share=1.0, turn=20.0, erase=False, where=None):
        """Stamps along the rim of a mask. yaw: None = across the rim, outwards; a number; or an array of degrees.
        out: how far outside the rim the centre lies, cm."""
        rim = inside & ~ndimage.binary_erosion(inside)
        if where is not None:
            rim &= where
        idx = np.argwhere(rim)
        if not len(idx):
            return
        d = ndimage.distance_transform_edt(inside) - ndimage.distance_transform_edt(~inside)
        gi, gj = np.gradient(ndimage.gaussian_filter(d, 3.0))
        self.rng.shuffle(idx)
        for i, j in _spread(idx, spacing / self.quad):
            if self.rng.random() > share:
                continue
            ox, oy = gi[i, j], -gj[i, j]                                    # outwards in world axes (row = -x)
            n = max(1e-6, math.hypot(ox, oy))
            y0 = math.degrees(math.atan2(oy, ox)) if yaw is None else float(yaw[i, j]) if isinstance(yaw, np.ndarray) else yaw
            x, y = self.size / 2.0 - i * self.quad + ox / n * out, -self.size / 2.0 + j * self.quad + oy / n * out
            self.stamp(name, x, y, radius * self.rng.uniform(0.65, 1.35), y0 + self.rng.uniform(-turn, turn), aspect, self.rng.uniform(*strength), erase)

    def scatter(self, name, inside, count, radius, yaw=None, aspect=1.0, strength=(0.6, 1.0), apart=0.0, turn=20.0, erase=False):
        """Stamps at random places of a mask (or of a 0..1 chance map)."""
        chance = np.asarray(inside, float).ravel()
        if chance.sum() <= 0.0:
            return
        idx = self.rng.choice(chance.size, min(count * 8, int((chance > 0).sum())), replace=False, p=chance / chance.sum())
        pts = np.stack(np.unravel_index(idx, self.a.shape), 1)
        for i, j in _spread(pts, apart / self.quad)[:count]:
            y0 = self.rng.uniform(0.0, 360.0) if yaw is None else float(yaw[i, j]) if isinstance(yaw, np.ndarray) else yaw
            self.stamp(name, self.size / 2.0 - i * self.quad, -self.size / 2.0 + j * self.quad, radius * self.rng.uniform(0.6, 1.4),
                       y0 + self.rng.uniform(-turn, turn), aspect, self.rng.uniform(*strength), erase)


@functools.lru_cache(maxsize=4096)
def _blur_key(name, ident, bu, bv):
    return ndimage.gaussian_filter(_IDENT[ident], (bv, bu))


_IDENT = {}


def _step(blur):
    """Rounded to steps of 12 %, so stamps of a like size share one blurred tip."""
    return round(1.12 ** round(math.log(max(blur, 0.1)) / math.log(1.12)), 3)


def _blurred(name, t, bu, bv):
    if bu < 0.5 and bv < 0.5:
        return t
    _IDENT[id(t)] = t
    return _blur_key(name, id(t), bu, bv)


def _spread(points, apart):
    """The points, in order, that keep `apart` cells from every one taken before."""
    if apart <= 0.0:
        return list(points)
    taken, cells = [], {}
    for i, j in points:
        a, b = int(i / apart), int(j / apart)
        if any((i - p) ** 2 + (j - q) ** 2 < apart * apart for da in (-1, 0, 1) for db in (-1, 0, 1) for p, q in cells.get((a + da, b + db), ())):
            continue
        cells.setdefault((a, b), []).append((i, j))
        taken.append((i, j))
    return taken


def main():
    from PIL import Image
    rows = [np.concatenate([tip(n, k) for k in range(5)], 1) for n in TIPS]
    Image.fromarray((np.concatenate(rows) * 255).astype(np.uint8)).save(OUT + "/brushes.png")


if __name__ == "__main__":
    main()
