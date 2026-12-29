"""Rebuild the stone, plate, props and fracture normals from the exported PNGs."""

import json
from pathlib import Path

import cv2
import numpy as np
from PIL import Image, ImageDraw
from scipy import fft
from scipy.ndimage import gaussian_filter


ROOT = Path(__file__).resolve().parent
SRC = ROOT / "src"
OUT = ROOT / "out"
PREVIEW = ROOT / "preview"


def read_rgb(name):
    with Image.open(SRC / f"{name}.png") as image:
        return np.asarray(image.convert("RGB"), dtype=np.float32) / 255.0


def blur(field, sigma, wrap=True):
    return gaussian_filter(field, sigma, mode="wrap" if wrap else "reflect")


def smoothstep(low, high, field):
    t = np.clip((field - low) / (high - low), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def resize_periodic(field, factor):
    margin = 4
    padded = np.pad(field, ((margin, margin),) * 2, mode="wrap")
    resized = cv2.resize(padded, None, fx=factor, fy=factor, interpolation=cv2.INTER_CUBIC)
    trim = int(margin * factor)
    return resized[trim:-trim, trim:-trim]


def height_gradients(height, wrap=True):
    if wrap:
        dx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * 0.5
        dy = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * 0.5
    else:
        dy, dx = np.gradient(height)
    return np.stack((dx, dy), axis=-1)


def old_gradients(normal):
    return -normal[:, :, :2] / normal[:, :, 2:3]


def height_from_gradients(gradient):
    """Periodic least-squares integration of centered image-space derivatives."""
    rows, cols = gradient.shape[:2]
    sy = np.sin(2 * np.pi * fft.fftfreq(rows)).astype(np.float32)[:, None]
    sx = np.sin(2 * np.pi * fft.rfftfreq(cols)).astype(np.float32)[None, :]
    gx = fft.rfft2(gradient[:, :, 0])
    gy = fft.rfft2(gradient[:, :, 1])
    height = -1j * (sx * gx + sy * gy) / (sx * sx + sy * sy + 0.00002)
    return fft.irfft2(height, s=(rows, cols))


def band(source, inner, outer, wrap=True):
    filtered = blur(source, inner, wrap) - blur(source, outer, wrap)
    return filtered / filtered.std()


def rolled_surface(shape, rng, wrap=True):
    """Shallow waviness, elongated slightly by the rolling direction."""
    source = rng.standard_normal(shape, dtype=np.float32)
    return band(source, (9, 14), (26, 34), wrap)


def encode_gradients(gradient, wrap=True):
    if wrap:
        gradient = gradient - gradient.mean(axis=(0, 1))
    length = np.linalg.norm(gradient, axis=-1, keepdims=True)
    # Round off the steepest slopes without clipping their direction or sign.
    compressed = 0.65 + 0.97 * np.tanh(np.maximum(length - 0.65, 0.0) / 0.97)
    gradient = gradient * (np.minimum(length, compressed) / np.maximum(length, 1e-8))
    normal = np.concatenate((-gradient, np.ones_like(gradient[:, :, :1])), axis=-1)
    return normal / np.linalg.norm(normal, axis=-1, keepdims=True)


def bake_ashlar(old, _color):
    rng = np.random.default_rng(349)
    gradient = old_gradients(old)
    height = height_from_gradients(gradient)
    joint = smoothstep(0.32, 1.2, blur(height, 11) - blur(height, 1.6))
    source = rng.standard_normal(height.shape, dtype=np.float32)
    waviness = band(source, 14, 34)
    chip_noise = band(source, 1.9, 6.2)
    sparse_chips = smoothstep(0.55, 1.9, chip_noise)
    shoulder = np.clip(blur(joint, 4.3) - 0.64 * joint, 0, 1)
    added = -0.75 * joint - 2.75 * blur(joint, 3.2)
    added -= 3.1 * shoulder * sparse_chips
    added += (1.0 - 0.70 * joint) * (
        0.92 * waviness + 0.21 * band(source, 3.2, 8.5) + 0.062 * band(source, 0.9, 2.2)
    )
    return encode_gradients(1.95 * gradient + height_gradients(added))


def plate_geometry(gradient):
    """Boost the existing seams and domes in place, using the original geometry."""
    rows, cols = gradient.shape[:2]
    y, x = np.ogrid[:rows, :cols]
    lower_plate = smoothstep(498, 517, y)
    straight_runs = np.minimum.reduce([
        np.abs(y - 64), np.abs(y - 516.5), np.abs(y - 767.5), np.abs(y - 1018)
    ])
    vertical_runs = np.minimum(np.abs(x - 511.5), np.minimum(x, cols - 1 - x))
    near_seams = np.maximum(1 - smoothstep(5, 9, straight_runs),
                            lower_plate * (1 - smoothstep(5, 9, vertical_runs)))
    # Rivet rows sit on both sides of each main seam.
    rivet_rows = np.minimum.reduce([np.abs(y - yi) for yi in (27, 100, 535, 750, 786, 999)])
    rivet_cols = np.minimum.reduce([np.abs(x - xi) for xi in (20, 494, 530, 1003)])
    near_rivets = np.maximum(1 - smoothstep(5, 11, rivet_rows),
                             lower_plate * (1 - smoothstep(5, 10, rivet_cols)))
    steep = smoothstep(0.095, 0.23, np.linalg.norm(gradient, axis=-1))
    detail = blur(steep, 1.5)
    feature = np.maximum(near_seams, near_rivets * smoothstep(0.03, 0.24, detail))
    softened = blur(gradient, (1.12, 1.12, 0.0))
    amplified = 0.94 * gradient + (feature * 0.38)[:, :, None] * gradient
    amplified += (feature * 0.46)[:, :, None] * softened
    amplified += (near_seams * 0.63)[:, :, None] * blur(gradient, (2.05, 2.05, 0.0))
    # Hard color swatch cuts in the upper bands have no physical step.
    band_edges = smoothstep(1.5, 9.5, np.minimum(np.abs(y - 127.5), np.abs(y - 255.5)))
    return amplified, (1.0 - 0.92 * feature), band_edges


def rust_coverage(color):
    warm = blur(color[:, :, 0] - color[:, :, 1], 2.2)
    amber = blur(color[:, :, 1] - color[:, :, 2], 2.2)
    return smoothstep(0.021, 0.087, warm) * smoothstep(0.010, 0.035, amber)


def pitted_plates(old, color, seed, depth, roll_strength):
    gradient, bare_sheet, swatch_edges = plate_geometry(old_gradients(old))
    shape = old.shape[:2]
    rng = np.random.default_rng(seed)
    source = rng.standard_normal(shape, dtype=np.float32)
    cluster = smoothstep(-1.0, 1.4, band(source, 6.0, 16.0))
    cavity = smoothstep(0.05, 2.2, band(source, 1.15, 3.4))
    cavity += 0.34 * smoothstep(0.25, 2.3, band(source, 2.3, 5.5))
    pitting = -depth * rust_coverage(color) * (0.46 + 0.54 * cluster) * cavity
    sheet = roll_strength * rolled_surface(shape, rng)
    sheet += 0.039 * band(source, 0.85, 2.2)
    extra = height_gradients(pitting + sheet)
    return encode_gradients((gradient + bare_sheet[:, :, None] * extra) * swatch_edges[:, :, None])


def bake_warsaw_hull(old, color):
    return pitted_plates(old, color, seed=2212, depth=0.93, roll_strength=0.19)


def bake_seine_steel(old, color):
    return pitted_plates(old, color, seed=506, depth=0.96, roll_strength=0.21)


def bake_seine_hull(old, color):
    return pitted_plates(old, color, seed=1302, depth=0.98, roll_strength=0.18)


def bake_warsaw_paint(old, color):
    gradient, bare_sheet, swatch_edges = plate_geometry(old_gradients(old))
    rng = np.random.default_rng(781)
    shape = old.shape[:2]
    source = rng.standard_normal(shape, dtype=np.float32)
    warm = color[:, :, 0] - color[:, :, 1]
    local_warm = blur(warm, 0.9)
    exposed = smoothstep(0.038, 0.080, local_warm)
    # Keep the film step at crisp flake edges adjoining cooler, lighter paint.
    pale = smoothstep(0.17, 0.29, blur(color[:, :, 1], 1.0))
    pale_paint = blur(pale * (1.0 - exposed), 3.5)
    flake_edge = smoothstep(0.003, 0.018, np.abs(local_warm - blur(warm, 4.3)))
    chip_slopes = height_gradients(-0.77 * exposed)
    chipped = flake_edge * smoothstep(0.055, 0.30, pale_paint)
    chip_slopes *= chipped[:, :, None]
    substrate = exposed * (0.1 * band(source, 1.8, 4.0))
    finish = 0.25 * rolled_surface(shape, rng) + 0.042 * band(source, 1.15, 2.9) + substrate
    extra = height_gradients(finish) + chip_slopes
    return encode_gradients((gradient + bare_sheet[:, :, None] * extra) * swatch_edges[:, :, None])


def rounded_box(x, y, left, top, right, bottom, radius):
    qx = np.abs(x - (left + right) * 0.5) - ((right - left) * 0.5 - radius)
    qy = np.abs(y - (top + bottom) * 0.5) - ((bottom - top) * 0.5 - radius)
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - radius


def bake_seine_props(old, _color):
    rows, cols = old.shape[:2]
    rng = np.random.default_rng(909)
    y, x = np.ogrid[:rows, :cols]
    y = y.astype(np.float32)
    x = x.astype(np.float32)
    source = rng.standard_normal((rows, cols), dtype=np.float32)
    sheet = 0.063 * band(source, 1.4, 3.6, wrap=False)
    sheet += 0.30 * rolled_surface((rows, cols), rng, wrap=False)

    # The four 512-px tram repeats share the same drawn hardware layout.
    # At native resolution each window has a five to six pixel frame ring.
    tram_y = slice(597, 1007)
    tram = np.zeros((410, 512), dtype=np.float32)
    panes = np.zeros_like(tram)
    tx = x[:, :512]
    ty = y[tram_y]
    for left, right in ((25, 103), (117, 195), (239, 292), (321, 374), (409, 487)):
        outer = rounded_box(tx, ty, left, 630, right, 804, 13)
        glass = rounded_box(tx, ty, left + 6, 636, right - 6, 798, 7)
        frame = 1.0 - smoothstep(-2.2, 3.0, outer)
        inset = 1.0 - smoothstep(-3.2, 2.5, glass)
        tram += 1.27 * frame - 4.05 * inset
        panes = np.maximum(panes, 1.0 - smoothstep(-4.5, -0.5, glass))

    door = rounded_box(tx, ty, 227, 608, 388, 987, 1.6)
    tram -= 2.25 * (1.0 - smoothstep(0.45, 5.3, np.abs(door)))
    tram -= 0.85 * (1.0 - smoothstep(-7.0, -0.5, door))
    center_door = 1.0 - smoothstep(0.8, 5.5, np.abs(tx - 307))
    door_run = smoothstep(608, 614, ty) * (1.0 - smoothstep(981, 987, ty))
    tram -= 2.0 * center_door * door_run
    pane_mask = np.tile(panes, (1, 4))
    sheet[tram_y] *= 1.0 - 0.92 * pane_mask
    sheet[tram_y] += np.tile(tram, (1, 4))

    # The face graphics, color swatches, and boat livery contribute no height.
    outside = np.minimum(np.minimum(x, cols - 1 - x), np.minimum(y, rows - 1 - y))
    y_border = np.minimum.reduce([np.abs(y - yi) for yi in (255.5, 511.5, 1023.5, 1535.5)])
    top_border = np.minimum(np.abs(x - 511.5), np.abs(x - 1023.5))
    swatch_border = np.minimum.reduce([
        np.abs(x - xi) for xi in (767.5, 1023.5, 1279.5, 1535.5, 1663.5, 1791.5, 1919.5)
    ])
    x_border = np.where(y < 256, top_border, np.where(y < 512, swatch_border, cols))
    edges = smoothstep(1.0, 11.0, np.minimum(np.minimum(outside, y_border), x_border))
    gradient = height_gradients(sheet, wrap=False)
    # Retain low-amplitude surface character in the tram band between features.
    existing = blur(old_gradients(old)[tram_y], (0.65, 0.65, 0), wrap=False)
    between_features = 1.0 - smoothstep(0.08, 0.21, np.linalg.norm(gradient[tram_y], axis=-1))
    legacy_edges = smoothstep(597, 607, ty) * (1.0 - smoothstep(995, 1006, ty))
    legacy_mask = between_features * (1.0 - pane_mask) * legacy_edges
    gradient[tram_y] += 0.24 * existing * legacy_mask[:, :, None]
    return encode_gradients(gradient * edges[:, :, None], wrap=False)


def bake_fracture(_old, _color):
    mask = read_rgb("T_FL_Fracture_Masks_v02")[:, :, 2]
    cracks = np.clip(resize_periodic(mask, 2), 0, 1)
    rng = np.random.default_rng(641)
    source = rng.standard_normal(cracks.shape, dtype=np.float32)
    shoulder = blur(cracks, 3.5)
    depth = 0.88 + 0.25 * smoothstep(-1.3, 1.2, band(source, 5.0, 13.0))
    # The packed fracture mask locates the valleys. Recompute both axes from height.
    relief = -depth * (3.1 * blur(cracks, 0.86) + 1.55 * shoulder)
    erosion = smoothstep(0.05, 2.0, band(source, 1.6, 4.4))
    relief -= 1.40 * smoothstep(0.025, 0.30, shoulder) * erosion
    relief += 0.44 * band(source, 7.0, 17.0) + 0.105 * band(source, 1.6, 3.9)
    relief += 0.036 * band(source, 0.8, 1.9)
    return encode_gradients(height_gradients(relief))


BAKES = {
    "T_WAR_Esc_Ashlar_N": (bake_ashlar, (745, 172), True),
    "T_WAR_RIV_Hull_N": (bake_warsaw_hull, (258, 462), True),
    "T_WAR_RIV_Paint_N": (bake_warsaw_paint, (258, 462), True),
    "T_FL_Fracture_NormalDX": (bake_fracture, (270, 75), True),
    "T_PSeine_Steel_N": (bake_seine_steel, (300, 438), True),
    "T_PSeine_Hull_N": (bake_seine_hull, (258, 462), True),
    "T_PSeine_Props_N": (bake_seine_props, (141, 548), False),
}


def normalize(normal):
    return normal / np.linalg.norm(normal, axis=-1, keepdims=True)


def to_bytes(rgb):
    return np.rint(np.clip(rgb, 0, 1) * 255).astype(np.uint8)


def shade(rgb, normal):
    # Upper left and 40 degrees above the surface. Lambert and a soft Blinn lobe.
    elevation = np.deg2rad(40.0)
    horizontal = np.cos(elevation) / np.sqrt(2.0)
    light = np.array([-horizontal, -horizontal, np.sin(elevation)], dtype=np.float32)
    half = normalize(light + np.array([0, 0, 1], dtype=np.float32))
    diffuse = np.maximum(normal @ light, 0)
    specular = np.maximum(normal @ half, 0) ** 20
    linear = np.where(rgb <= 0.04045, rgb / 12.92, ((rgb + 0.055) / 1.055) ** 2.4)
    lit = linear * (0.29 + 0.92 * diffuse[:, :, None]) + 0.032 * specular[:, :, None]
    return np.where(lit <= 0.0031308, 12.92 * lit, 1.055 * lit ** (1.0 / 2.4) - 0.055)


def full_view(image):
    return cv2.resize(image, (512, 512), interpolation=cv2.INTER_AREA)


def save_preview(name, color, old, new, crop):
    size = 512
    rows, cols = new.shape[:2]
    if color.shape[:2] != (rows, cols):
        color = cv2.resize(color, (cols, rows), interpolation=cv2.INTER_CUBIC)
        color = np.clip(color, 0, 1)
    if old.shape[:2] != (rows, cols):
        old = normalize(np.stack([resize_periodic(old[:, :, i], 2) for i in range(3)], axis=-1))

    x, y = crop
    for suffix in ("", "_crop"):
        if suffix:
            bounds = np.s_[y:y + size, x:x + size]
            rgb, previous, current = color[bounds], old[bounds], new[bounds]
            view = f"512 PX CROP  ({x}, {y})"
        else:
            rgb = full_view(color)
            previous, current = normalize(full_view(old)), normalize(full_view(new))
            view = f"FULL VIEW  ({cols} x {rows})"
        panels = (shade(rgb, previous), shade(rgb, current), current * 0.5 + 0.5)
        sheet = Image.new("RGB", (size * 3 + 4, size + 27), (24, 26, 30))
        draw = ImageDraw.Draw(sheet)
        for i, (panel, label) in enumerate(zip(panels, ("OLD NORMAL", "NEW NORMAL", "NEW NORMAL MAP"))):
            left = i * (size + 2)
            sheet.paste(Image.fromarray(to_bytes(panel)), (left, 27))
            draw.text((left + 10, 7), label, fill=(227, 231, 236))
        draw.text((size * 2 + 304, 7), view, fill=(177, 186, 197))
        sheet.save(PREVIEW / f"{name}{suffix}.jpg", quality=94, subsampling=0)


def slope_stats(normal):
    slope = np.linalg.norm(normal[:, :, :2], axis=-1)
    return float(slope.mean()), float(np.percentile(slope, 95))


def main():
    cv2.setNumThreads(1)
    OUT.mkdir(exist_ok=True)
    PREVIEW.mkdir(exist_ok=True)
    items = json.loads((ROOT / "items.json").read_text(encoding="utf-8-sig"))
    for item in items:
        name = item["key"]
        bake, crop, tileable = BAKES[name]
        old = read_rgb(name) * 2.0 - 1.0
        base_name = item["base"][0].rsplit("/", 1)[-1]
        color = read_rgb(base_name)
        new = bake(old, color)
        packed = to_bytes(new * 0.5 + 0.5)
        decoded = packed.astype(np.float32) / 127.5 - 1.0
        expected = (1024, 1024) if bake is bake_fracture else old.shape[:2]
        assert new.shape[:2] == expected
        assert np.isfinite(new).all() and (decoded[:, :, 2] > 0.5).all()
        assert np.max(np.abs(np.linalg.norm(decoded, axis=-1) - 1.0)) < 0.007
        assert not tileable or (np.abs(decoded[:, :, :2].mean(axis=(0, 1))) < 0.01).all()
        assert slope_stats(decoded)[1] <= 0.60
        Image.fromarray(packed).save(OUT / f"{name}.png")
        save_preview(name, color, normalize(old), normalize(decoded), crop)
        old_mean, old_p95 = slope_stats(old)
        new_mean, new_p95 = slope_stats(decoded)
        print(f"{name:<25} mean {old_mean:.4f} -> {new_mean:.4f}   p95 {old_p95:.4f} -> {new_p95:.4f}", flush=True)


if __name__ == "__main__":
    main()
