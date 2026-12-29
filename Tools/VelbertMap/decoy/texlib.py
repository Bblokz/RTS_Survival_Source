"""Height-first texture tools: every map is built from one relief in millimetres, so colour, normal, roughness and metal agree."""
import numpy as np
from PIL import Image
from scipy import fft as sfft
from scipy import ndimage as ndi

OUT = "V:/RR_Velbert/decoy/textures/"
SRC = "V:/RR_Velbert/decoy/src/"


def rgb(*c):
    return np.array(c, np.float32)


def noise(shape, seed, beta=2.0, sx=1.0, sy=1.0, lo=0.0, hi=1e9):
    """Tileable noise, mean 0, std 1. beta: 0 = grains, 2 = clouds, 3 = soft. sx, sy = fineness along each axis: sx 0.05 = long streaks along x.
    lo / hi: cycles per image that stay in."""
    h, w = shape
    white = np.random.default_rng(seed).standard_normal((h, w)).astype(np.float32)
    f = sfft.rfft2(white, workers=8)
    fy = np.fft.fftfreq(h, 1.0 / max(h, w))[:, None] / sy
    fx = np.fft.rfftfreq(w, 1.0 / max(h, w))[None, :] / sx
    r = np.sqrt(fx * fx + fy * fy)
    amp = np.where((r >= max(lo, 0.5)) & (r <= hi), np.maximum(r, 0.5) ** (-beta / 2 - 0.5 * (beta > 0)), 0)
    n = sfft.irfft2(f * amp.astype(np.float32), s=(h, w), workers=8)
    return ((n - n.mean()) / (n.std() + 1e-9)).astype(np.float32)


def ramp(v, a, b):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, m):
    m = np.asarray(m, np.float32)
    if np.ndim(a) == 3 or np.ndim(b) == 1 or np.ndim(b) == 3:
        m = m[..., None] if m.ndim == 2 else m
    return a * (1 - m) + b * m


def warp(img, dx, dy, order=1):
    h, w = img.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    at = [yy + dy, xx + dx]
    if img.ndim == 2:
        return ndi.map_coordinates(img, at, order=order, mode="grid-wrap")
    return np.stack([ndi.map_coordinates(img[..., k], at, order=order, mode="grid-wrap") for k in range(img.shape[2])], -1)


def blur(v, s):
    s = (s, s) if np.isscalar(s) else s
    if v.ndim == 3:
        s = (*s, 0)
    return ndi.gaussian_filter(v, s, mode="wrap")


def tint(img, h=0.0, s=1.0, v=1.0):
    """Small shift: h warm (+) or cool (-), s saturation, v value."""
    g = img.mean(-1, keepdims=True)
    out = (g + (img - g) * s) * v
    return out * (1 + h * np.array((1, 0.15, -1), np.float32))


class Sheet:
    """Working maps: height in mm, colour in sRGB 0..1, roughness, metal, glow."""

    def __init__(self, h, w, mm):
        self.shape, self.mm = (h, w), mm
        self.h = np.zeros((h, w), np.float32)
        self.c = np.full((h, w, 3), 0.5, np.float32)
        self.r = np.full((h, w), 0.85, np.float32)
        self.m = np.zeros((h, w), np.float32)
        self.g = np.zeros((h, w), np.float32)
        self.a = np.ones((h, w), np.float32)

    def noise(self, seed, *a, **k):
        return noise(self.shape, seed, *a, **k)

    def relief(self, field, slope, mask=1.0):
        """Adds a height field scaled to an rms slope: folds are judged by how they catch light, not by their millimetres."""
        gx = (np.roll(field, -1, 1) - np.roll(field, 1, 1)) / (2 * self.mm)
        gy = (np.roll(field, -1, 0) - np.roll(field, 1, 0)) / (2 * self.mm)
        self.h += field * mask * (slope / (np.sqrt((gx * gx + gy * gy).mean()) + 1e-9))
        return self

    def lay(self, mask, colour=None, rough=None, metal=None, up=None):
        mask = np.asarray(mask, np.float32)
        if colour is not None:
            self.c = mix(self.c, np.asarray(colour, np.float32), mask)
        if rough is not None:
            self.r = self.r * (1 - mask) + rough * mask
        if metal is not None:
            self.m = self.m * (1 - mask) + metal * mask
        if up is not None:
            self.h = self.h + up * mask
        return self

    def put(self, other, y, x=0):
        h, w = other.shape
        for k in "hcrmga":
            getattr(self, k)[y:y + h, x:x + w] = getattr(other, k)

    def cavity(self, s):
        """> 0 in hollows, < 0 on edges, in mm."""
        return blur(self.h, s) - self.h

    def finish(self, name, relief=1.0, ao_mm=3.0, ao_scale=(3, 9, 24), size_orm=None, alpha=False, ao_in_colour=0.45, limit=1.6):
        ao = np.ones(self.shape, np.float32)
        for s in ao_scale:
            ao *= 1 - 0.55 * np.clip(self.cavity(s) / (ao_mm * (s / 9) ** 0.5), 0, 1)
        ao = np.clip(ao, 0.12, 1)
        dx = (np.roll(self.h, -1, 1) - np.roll(self.h, 1, 1)) / (2 * self.mm) * relief
        dy = (np.roll(self.h, -1, 0) - np.roll(self.h, 1, 0)) / (2 * self.mm) * relief
        steep = np.sqrt(dx * dx + dy * dy)                      # soft limit, so a cut edge does not turn the normal over
        k = 1 / (1 + steep / limit)
        n = np.stack([-dx * k, -dy * k, np.ones(self.shape, np.float32)], -1)      # green points down: DirectX, as Unreal reads it
        n /= np.linalg.norm(n, axis=-1, keepdims=True)
        c = np.clip(self.c * (1 - ao_in_colour * (1 - ao))[..., None], 0.012, 1)
        # bare metal needs a light base colour or it renders black
        lum = c @ np.array((0.3, 0.59, 0.11), np.float32)
        lift = np.where(self.m > 0.5, np.clip(0.46 / np.maximum(lum, 0.05), 1, 3), 1)
        c = np.clip(c * (1 + (lift - 1) * np.clip(self.m * 2 - 1, 0, 1))[..., None], 0, 1)
        bc = np.concatenate([c, self.a[..., None]], -1) if alpha else c
        save(bc, name + "_BC")
        save(n * 0.5 + 0.5, name + "_N")
        orm = np.stack([ao, np.clip(self.r, 0.12, 1), np.clip(self.m, 0, 1), np.clip(self.g, 2.5 / 255, 1)], -1)      # glow never 0: Unreal repaints the colour under a zero alpha
        if not self.g.any():
            orm = orm[..., :3]
        save(orm, name + "_ORM", size_orm)
        return self


def save(a, name, size=None):
    img = Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8))
    if size:
        # channel by channel: Pillow multiplies RGB with alpha first, and alpha is glow here, not opacity
        img = Image.merge(img.mode, [b.resize((size, size), Image.BOX) for b in img.split()])
    img.save(OUT + name + ".png", compress_level=4)


def lit(name, out, crop=None, scale=1):
    """A quick look with a low sun, to see whether the relief carries: writes a jpg."""
    c = np.asarray(Image.open(OUT + name + "_BC.png").convert("RGB"), np.float32) / 255
    n = np.asarray(Image.open(OUT + name + "_N.png").convert("RGB"), np.float32) / 127.5 - 1
    o = np.asarray(Image.open(OUT + name + "_ORM.png").convert("RGB").resize((c.shape[1], c.shape[0])), np.float32) / 255
    if crop:
        y, x, h, w = crop
        c, n, o = c[y:y + h, x:x + w], n[y:y + h, x:x + w], o[y:y + h, x:x + w]
    sun = np.array((-0.62, -0.5, 0.6))
    sun /= np.linalg.norm(sun)
    half = sun + (0, 0, 1)
    half /= np.linalg.norm(half)
    d = np.clip(n @ sun, 0, 1)
    gloss = 2 ** (10 * (1 - o[..., 1]))
    s = np.clip(n @ half, 0, 1) ** gloss * (0.04 + 0.7 * o[..., 2]) * (1 - o[..., 1]) * 2.2
    lin = (c ** 2.2) * (1 - 0.8 * o[..., 2])[..., None] * (d * 1.9 + 0.35 * o[..., 0])[..., None] + s[..., None] * np.where(o[..., 2:] > 0.5, c, 1)
    img = Image.fromarray((np.clip(lin, 0, 1) ** (1 / 2.2) * 255).astype(np.uint8))
    if scale != 1:
        img = img.resize((int(img.width * scale), int(img.height * scale)), Image.BOX)
    img.save(out, quality=90)
