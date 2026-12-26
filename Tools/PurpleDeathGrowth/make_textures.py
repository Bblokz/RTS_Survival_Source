"""Makes the tileable textures of the growth's cover: a wet skin over branching vessels. Output: Saved/Paris/death/tex."""
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/death/tex/"
N = 1024
rng = np.random.default_rng(1976)
fx = np.fft.fftfreq(N) * N
R = np.hypot(*np.meshgrid(fx, fx))


def band(low, high, seed_shift=0):
    """Periodic random field with wavelengths N/high .. N/low, mean 0, deviation 1."""
    spectrum = np.fft.fft2(rng.standard_normal((N, N)))
    keep = np.exp(-(np.log((R + 1e-6) / np.sqrt(low * high)) / np.log(high / low) * 2) ** 2)
    keep[0, 0] = 0
    f = np.fft.ifft2(spectrum * keep).real
    return (f - f.mean()) / f.std()


def warp(img, dx, dy):
    y, x = np.mgrid[0:N, 0:N].astype(float)
    return map_coordinates(img, [y + dy, x + dx], order=1, mode="grid-wrap")


def ridges(field, width):
    """Thin lines where the field crosses zero, the same width everywhere."""
    gy, gx = np.gradient(np.pad(field, 1, mode="wrap"))
    slope = np.hypot(gx, gy)[1:-1, 1:-1] + 1e-4
    return np.exp(-(field / slope / width) ** 2)


wx, wy = band(3, 9) * 16, band(3, 9) * 16
thick = ridges(warp(band(3, 6), wx, wy), 13)          # main vessels
thick *= np.clip(0.55 + 0.5 * band(2, 5), 0.0, 1.0)   # they swell, thin out and end
middle = ridges(warp(band(8, 15), wx, wy), 6.0) * np.clip(0.35 + 0.55 * band(3, 8), 0, 1)
fine = ridges(warp(band(22, 40), wx * .6, wy * .6), 2.4) * np.clip(0.2 + 0.5 * band(5, 12), 0, 1)
lumps = np.clip(gaussian_filter(np.maximum(band(10, 22), 0), 2, mode="wrap") / 2.2, 0, 1)
sag = band(2, 6)
blister = np.clip((band(30, 60) - 1.5) / 1.6, 0, 1) ** 0.7

height = 0.30 + 0.05 * sag + 0.17 * lumps + 0.40 * gaussian_filter(thick, 2, mode="wrap") \
    + 0.17 * gaussian_filter(middle, 1, mode="wrap") + 0.05 * fine + 0.07 * blister
height = np.clip((height - height.min()) / (np.percentile(height, 99.8) - height.min()), 0, 1)
vessel = np.clip(thick + 0.35 * middle, 0, 1)
wet = np.clip(0.55 + 0.22 * band(6, 18) - 0.25 * vessel + 0.3 * blister, 0, 1)
crevice = np.clip(0.5 + 5.0 * (height - gaussian_filter(height, 14, mode="wrap")), 0, 1)
pack = np.stack([height, vessel, wet, crevice], -1)
Image.fromarray((pack * 255 + .5).astype(np.uint8), "RGBA").save(OUT + "T_PD_Cover_Pack.png")

p = np.pad(height, 1, mode="wrap")
gy, gx = np.gradient(p)
strength = 26.0
n = np.stack([-gx[1:-1, 1:-1] * strength, -gy[1:-1, 1:-1] * strength, np.ones((N, N))], -1)
n /= np.linalg.norm(n, axis=-1, keepdims=True)
Image.fromarray(((n * .5 + .5) * 255 + .5).astype(np.uint8), "RGB").save(OUT + "T_PD_Cover_N.png")

light = np.array([-.5, -.5, .7]); light /= np.linalg.norm(light)
shade = np.clip((n * light).sum(-1), 0, 1)
spec = np.clip((n * ((light + [0, 0, 1]) / np.linalg.norm(light + [0, 0, 1]))).sum(-1), 0, 1) ** 60
view = np.stack([shade * .11 + spec * .3, shade * .055 + spec * .27, shade * .12 + spec * .34], -1) * (.4 + .9 * crevice[..., None])
view += vessel[..., None] ** 3 * np.array([.10, .015, .15]) * .6
view = np.clip(view, 0, 1) ** (1 / 2.2)
im = Image.fromarray((view * 255).astype(np.uint8)).resize((512, 512), Image.LANCZOS)
sheet = Image.new("RGB", (1024, 512)); sheet.paste(im, (0, 0))
sheet.paste(Image.fromarray((vessel * 255).astype(np.uint8)).resize((512, 512)).convert("RGB"), (512, 0))
sheet.save(OUT + "preview.png")
print("ok", height.mean(), vessel.mean())
