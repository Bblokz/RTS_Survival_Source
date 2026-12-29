"""Rebuild the offline steel normal maps and their comparison previews."""

import argparse
from pathlib import Path

import cv2 as cv
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import zoom


ROOT = Path(__file__).resolve().parent
SIZE = 2048
F32 = np.float32
REFLECT = cv.BORDER_REFLECT_101
cv.setNumThreads(2)


def source(name, size=None):
    with Image.open(ROOT / "src" / f"{name}.png") as file:
        rgb = np.asarray(file.convert("RGB"))
    if size is not None and rgb.shape[:2] != (size, size):
        rgb = cv.resize(rgb, (size, size), interpolation=cv.INTER_AREA)
    return rgb


def unit_vectors(rgb):
    normal = rgb.astype(F32) / 127.5 - 1
    length = np.sqrt(np.sum(normal * normal, axis=2, keepdims=True))
    return normal / np.maximum(length, 1e-6)


def old_slopes(name, gain=1):
    n = unit_vectors(source(name))
    slopes = n[:, :, :2] / np.maximum(n[:, :, 2:], 0.3)
    return gain * slopes


def smoothstep(values, low, high):
    t = np.clip((values - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def blur(field, sx, sy=None):
    return cv.GaussianBlur(field, (0, 0), sigmaX=sx,
                           sigmaY=sx if sy is None else sy, borderType=REFLECT)


def noise(rng, rows, columns, shape=(SIZE, SIZE), wrap=False):
    grid = rng.standard_normal((rows, columns), dtype=F32)
    scale = shape[0] / rows, shape[1] / columns
    return zoom(grid, scale, order=3, grid_mode=True,
                mode="grid-wrap" if wrap else "reflect")


def height_slopes(height, wrap=False):
    if wrap:
        dx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * 0.5
        dy = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * 0.5
    else:
        dy, dx = np.gradient(height)
    return np.stack((-dx, -dy), axis=-1)


def sized_relief(height, rms, wrap=False):
    slopes = height_slopes(height, wrap)
    magnitude_squared = np.mean(np.sum(slopes * slopes, axis=2))
    return slopes * (rms / np.sqrt(magnitude_squared))


def encode(slopes, tileable=False):
    if tileable:
        slopes = slopes - slopes.mean(axis=(0, 1), dtype=np.float64).astype(F32)
    length = np.sqrt(np.sum(slopes * slopes, axis=2))
    # Soft shoulder preserves steep edges and bounds extreme source outliers.
    excess = np.maximum(length - 0.6, 0)
    limited = np.minimum(length, 0.6) + 0.75 * np.tanh(excess / 0.75)
    xy = slopes * (limited / np.maximum(length, 1e-6))[:, :, None]
    vectors = np.dstack((xy, np.ones_like(length)))
    vectors /= np.sqrt(1 + limited * limited)[:, :, None]
    return np.rint(vectors * 127.5 + 127.5).astype(np.uint8)


def soften_source_seam(slopes, width=12):
    """Blend opposite borders of a source layer over a narrow periodic band."""
    weight = (0.5 * (1 - smoothstep(np.arange(width, dtype=F32), 0, width - 1)))
    for axis in (0, 1):
        axis_first = np.swapaxes(slopes, 0, axis)
        head, tail = axis_first[:width], axis_first[:-width - 1:-1]
        change = (tail - head) * weight[:, None, None]
        head += change
        tail -= change
    return slopes


def stamps(height, rng, count, radii, depths, aspects, wrap, profile,
           density=None, direction=None):
    """Scatter analytic dents, scratches, polygonal chips, and pits."""
    rows, cols = height.shape
    for _ in range(count):
        x, y = int(rng.integers(cols)), int(rng.integers(rows))
        if density is not None and rng.random() >= density[y, x]:
            continue
        small = np.exp(rng.uniform(np.log(radii[0]), np.log(radii[1])))
        long = small * rng.uniform(*aspects)
        depth = rng.uniform(*depths)
        angle = rng.uniform(0, np.pi) if direction is None else rng.normal(*direction)
        extent = int(np.ceil(long * 1.4)) + 2
        xx = np.arange(x - extent, x + extent + 1)
        yy = np.arange(y - extent, y + extent + 1)
        if not wrap:
            xx = xx[(xx >= 0) & (xx < cols)]
            yy = yy[(yy >= 0) & (yy < rows)]
        u = ((xx - x)[None, :] * np.cos(angle) + (yy - y)[:, None] * np.sin(angle)) / long
        v = (-(xx - x)[None, :] * np.sin(angle) + (yy - y)[:, None] * np.cos(angle)) / small
        rr = np.hypot(u, v)
        if profile == "chip":
            theta = np.arctan2(v, u)
            rr *= (1 + 0.14 * np.sin(3 * theta + rng.uniform(0, 6.28))
                   + 0.09 * np.sin(7 * theta + rng.uniform(0, 6.28)))
            dent = (1 - smoothstep(rr, 0.60, 1.04)) * (0.76 + 0.24 * (1 - np.minimum(rr, 1)))
        elif profile == "scratch":
            dent = np.exp(-2.2 * v * v) * (1 - smoothstep(np.abs(u), 0.30, 1.0))
            dent *= 1 - smoothstep(np.abs(v), 1.0, 1.4)
        else:
            dent = np.maximum(1 - rr * rr, 0) ** 2
        height[np.ix_(yy % rows, xx % cols)] -= depth * dent


def sheet_steel(seed, oil, rolling, dent_count, scratch_count):
    rng = np.random.default_rng(seed)
    # Two long wavelengths form gently changing highlights on the broad sheet.
    panel = sized_relief(noise(rng, 9, 7, wrap=True), oil, True)
    panel += sized_relief(noise(rng, 22, 16, wrap=True), 0.031, True)
    panel += sized_relief(noise(rng, 178, 18, wrap=True), rolling, True)
    panel += sized_relief(noise(rng, 407, 133, wrap=True), 0.012, True)
    defects = np.zeros((SIZE, SIZE), F32)
    stamps(defects, rng, dent_count, (18, 60), (2.0, 6.0), (1.1, 2.0), True, "dent")
    stamps(defects, rng, scratch_count, (0.9, 2.0), (0.35, 1.35), (9, 34),
           True, "scratch", direction=(0.12, 0.37))
    return encode(panel + height_slopes(defects, True), tileable=True)


def bake_metal_1():
    return sheet_steel(23159, 0.076, 0.026, 29, 86)


def bake_metal_2():
    return sheet_steel(12013, 0.070, 0.022, 19, 63)


def bake_scrap():
    rng = np.random.default_rng(8731)
    relief = sized_relief(noise(rng, 21, 17, wrap=True), 0.075, True)
    relief += sized_relief(noise(rng, 59, 47, wrap=True), 0.063, True)
    damage = noise(rng, 30, 34, wrap=True)
    density = smoothstep(damage, -1, 1.25) * 0.83 + 0.12
    relief += sized_relief(noise(rng, 201, 168, wrap=True), 0.038, True) * density[:, :, None]
    relief += sized_relief(noise(rng, 480, 450, wrap=True), 0.022, True)
    worn = np.zeros((SIZE, SIZE), F32)
    stamps(worn, rng, 550, (6, 27), (1.2, 4.7), (1.2, 2.45), True, "chip", density)
    stamps(worn, rng, 4300, (1.8, 8), (0.55, 2.65), (1.0, 1.65), True, "dent", density)
    stamps(worn, rng, 112, (1.1, 3.1), (0.9, 3.3), (6.0, 23), True, "scratch")
    relief += height_slopes(worn, True)
    relief += soften_source_seam(old_slopes("T_Metal_Gold_N", 0.48))
    return encode(relief, tileable=True)


def bake_poles():
    rng = np.random.default_rng(6659)
    rgb = source("T_Steel_1_B").astype(F32)
    lum = 0.25 * rgb[:, :, 0] + 0.5 * rgb[:, :, 1] + 0.25 * rgb[:, :, 2]
    painted_patch = (rgb[:, :, 1] - rgb[:, :, 0] > 4) & (rgb[:, :, 1] - rgb[:, :, 2] > 3)
    distance = cv.distanceTransform((~painted_patch).astype(np.uint8), cv.DIST_L2, 5)
    worn = smoothstep(blur(lum, 23, 31) - blur(lum, 3, 5), 1.8, 12)
    interior = smoothstep(distance, 3, 14)
    clustered = blur(cv.dilate(worn, cv.getStructuringElement(cv.MORPH_ELLIPSE, (9, 17))), 3)
    flakes = (0.014 + 0.87 * worn) * interior
    corrosion = (0.036 + 0.80 * clustered) * interior
    oxide = np.zeros_like(lum)
    stamps(oxide, rng, 4200, (2.8, 12), (0.60, 1.58), (1.15, 2.15), False,
           "chip", flakes, direction=(1.34, 0.46))
    stamps(oxide, rng, 16100, (1.6, 6), (0.48, 1.85), (1, 1.65), False, "dent", corrosion)
    relief = sized_relief(noise(rng, 22, 17), 0.047)
    relief += sized_relief(noise(rng, 61, 173), 0.039)
    relief += sized_relief(noise(rng, 295, 430), 0.019)
    relief += height_slopes(oxide)
    relief *= (0.31 + 0.69 * interior)[:, :, None]
    return encode(relief + old_slopes("T_Steel_1_N", 0.74))


def zinc_spangle(rng, shape):
    """Shallow zinc facets with soft boundaries and random facet orientation."""
    rows, cols = shape
    spacing = 15
    yy, xx = np.mgrid[spacing // 2:rows:spacing, spacing // 2:cols:spacing]
    yy = np.clip(yy + rng.integers(-6, 7, size=yy.shape), 0, rows - 1)
    xx = np.clip(xx + rng.integers(-6, 7, size=xx.shape), 0, cols - 1)
    seeds = np.ones(shape, np.uint8)
    seeds[yy, xx] = 0
    _, labels = cv.distanceTransformWithLabels(seeds, cv.DIST_L2, 5, labelType=cv.DIST_LABEL_PIXEL)
    center_y, center_x = np.zeros(yy.size + 1, F32), np.zeros(yy.size + 1, F32)
    center_y[labels[yy, xx]], center_x[labels[yy, xx]] = yy, xx
    offsets_x = np.arange(cols, dtype=F32)[None, :] - center_x[labels]
    offsets_y = np.arange(rows, dtype=F32)[:, None] - center_y[labels]
    tilt_x = rng.uniform(-0.16, 0.16, yy.size + 1).astype(F32)
    tilt_y = rng.uniform(-0.16, 0.16, yy.size + 1).astype(F32)
    height = offsets_x * tilt_x[labels] + offsets_y * tilt_y[labels]
    return blur(height, 2.1)


def beam_root(lum, vertical):
    """Find narrow, sustained inboard creases with visible steel on both sides."""
    if vertical:
        lum = np.ascontiguousarray(lum.T)
    along = blur(lum, 6.5, 0.8)
    rows = np.arange(lum.shape[0])
    upper = np.minimum(along[np.maximum(rows - 6, 0)], along[np.maximum(rows - 9, 0)])
    lower = np.minimum(along[np.minimum(rows + 6, len(rows) - 1)],
                       along[np.minimum(rows + 9, len(rows) - 1)])
    faces = np.minimum(upper, lower)
    root = smoothstep(faces, 171, 188) * smoothstep(faces - along, 5, 20)
    # Reject broad gray gutters and exterior atlas padding at the edges of strips.
    long_support = blur(root, 9, 0.6)
    root *= smoothstep(long_support, 0.26, 0.70)
    root[:10] = root[-10:] = 0
    center = blur(root, 3.0, 1.35)
    return center.T if vertical else center


def bolt_heads(height, hardware):
    """Bevel only the head shapes located in the colour texture."""
    for x, y, radius, rotation, sides in hardware:
        extent = int(np.ceil(radius)) + 4
        y0, y1 = max(0, y - extent), min(height.shape[0], y + extent + 1)
        x0, x1 = max(0, x - extent), min(height.shape[1], x + extent + 1)
        yy, xx = np.ogrid[y0 - y:y1 - y, x0 - x:x1 - x]
        angle = np.arctan2(yy, xx) + rotation
        if sides:
            sector = 2 * np.pi / sides
            r = np.hypot(xx, yy) * np.cos((angle + sector / 2) % sector - sector / 2)
        else:
            r = np.hypot(xx, yy)
        height[y0:y1, x0:x1] += 2.7 * (1 - smoothstep(r, radius - 3.4, radius + 0.1))


def trellis(index, seed, hardware):
    rng = np.random.default_rng(seed)
    suffix = f"T_Electric_trellis_{index}"
    rgb = source(f"{suffix}_D", SIZE).astype(F32)
    lum = rgb.mean(axis=2)
    metal = smoothstep(blur(lum, 2.2), 145, 182)
    # Feather away from the coloured cutout islands, with flat padding beyond.
    daylight = cv.distanceTransform((lum > 106).astype(np.uint8), cv.DIST_L2, 5)
    allowed = smoothstep(daylight, 2, 10)
    relief = sized_relief(zinc_spangle(rng, lum.shape), 0.071)
    relief += sized_relief(noise(rng, 75, 58), 0.045)
    relief += sized_relief(noise(rng, 420, 400), 0.024)
    relief *= (allowed * (0.27 + 0.73 * metal))[:, :, None]
    bends = -1.65 * np.maximum(beam_root(lum, False), beam_root(lum, True))
    bolt_heads(bends, hardware)
    relief += height_slopes(bends) * allowed[:, :, None]
    return encode(relief)


def bake_trellis_1():
    return trellis(1, 1991, [(11, 195, 6.5, 0, 0)])


def bake_trellis_2():
    return trellis(2, 2713, [])


def bake_trellis_3():
    return trellis(3, 3779, [(1234, 43, 10.1, 0.12, 6), (811, 123, 10.0, 0.22, 6),
                             (1281, 109, 8.5, 0.15, 6), (430, 878, 10.2, 0.18, 6),
                             (1655, 882, 10.4, 0.22, 6), (1151, 372, 10.5, 0.24, 6)])


def weathering(rgb, rng, wrap):
    reddish = rgb[:, :, 0].astype(F32) - rgb[:, :, 2]
    corrosion = smoothstep(blur(reddish, 2), 4, 17)
    oxide = np.zeros(rgb.shape[:2], F32)
    stamps(oxide, rng, int(3700 * rgb.shape[0] / SIZE), (1.5, 6), (0.45, 1.55),
           (1, 1.7), wrap, "dent", 0.05 + 0.83 * corrosion)
    return height_slopes(oxide, wrap)


def bake_field_steel():
    rng = np.random.default_rng(18181)
    base = source("T_BF_Radar_FieldSteel_BaseColor")
    relief = soften_source_seam(old_slopes("T_BF_Radar_FieldSteel_NormalDX", 1.55))
    relief += sized_relief(noise(rng, 66, 74, wrap=True), 0.029, True)
    relief += sized_relief(noise(rng, 237, 177, wrap=True), 0.021, True)
    relief += weathering(base, rng, True)
    return encode(relief, tileable=True)


def trim_band(relief, start, stop, addition, gain, border=10):
    band = relief[start:stop]
    row = np.arange(len(band), dtype=F32)
    fade = smoothstep(np.minimum(row, row[::-1]), 1, border)[:, None, None]
    band += fade * ((gain - 1) * band + addition)


def bake_trim():
    rng = np.random.default_rng(40559)
    color = source("T_BF_Trim_BaseColor")
    relief = old_slopes("T_BF_Trim_NormalDX")
    wood_shape = (614 - 205, SIZE)
    wood = sized_relief(noise(rng, 105, 13, wood_shape), 0.077)
    wood += sized_relief(noise(rng, 34, 24, wood_shape), 0.067)
    wood += sized_relief(noise(rng, 187, 72, wood_shape), 0.048)
    trim_band(relief, 205, 614, wood, 1.12)

    for start, stop, gain in [(614, 1024, 1.52), (1024, SIZE, 1.55)]:
        band_rgb = color[start:stop]
        band_shape = band_rgb.shape[:2]
        steel = sized_relief(noise(rng, max(5, band_shape[0] // 28), 64, band_shape), 0.033)
        steel += sized_relief(noise(rng, band_shape[0] // 8, 170, band_shape), 0.021)
        steel += weathering(band_rgb, rng, False)
        if start == 614:
            # Thin recess on bright exposed flecks, with broad stains left alone.
            lum = band_rgb.astype(F32).mean(axis=2)
            flecks = smoothstep(blur(lum, 1.0) - blur(lum, 8), 3, 9)
            steel += height_slopes(-0.52 * blur(flecks, 0.8))
        trim_band(relief, start, stop, steel, gain)
    return encode(relief)


# The 512 px comparison crops use native pixels from the delivered normals.
ITEMS = {
    "T_Metal_1_N": (bake_metal_1, "T_Metal_1_BC", (272, 0)),
    "T_Metal_2_N": (bake_metal_2, "T_Metal_2_BC", (840, 0)),
    "T_Steel_1_N": (bake_poles, "T_Steel_1_B", (500, 660)),
    "T_Metal_Gold_N": (bake_scrap, "T_Metal_Aluminum_D", (850, 640)),
    "T_Electric_trellis_1_N": (bake_trellis_1, "T_Electric_trellis_1_D", (0, 0)),
    "T_Electric_trellis_2_N": (bake_trellis_2, "T_Electric_trellis_2_D", (1536, 310)),
    "T_Electric_trellis_3_N": (bake_trellis_3, "T_Electric_trellis_3_D", (865, 0)),
    "T_BF_Radar_FieldSteel_NormalDX": (bake_field_steel, "T_BF_Radar_FieldSteel_BaseColor", (770, 664)),
    "T_BF_Trim_NormalDX": (bake_trim, "T_BF_Trim_BaseColor", (570, 326)),
}


def linear_rgb(rgb):
    srgb = rgb.astype(F32) / 255
    return np.where(srgb <= 0.04045, srgb / 12.92, ((srgb + 0.055) / 1.055) ** 2.4)


def lit(linear_color, normal):
    altitude = np.deg2rad(40)
    upper_left = -np.cos(altitude) / np.sqrt(2)
    light = np.array([upper_left, upper_left, np.sin(altitude)], F32)
    half_vector = light + np.array([0, 0, 1], F32)
    half_vector /= np.linalg.norm(half_vector)
    lambert = np.maximum(normal @ light, 0)
    specular = np.maximum(normal @ half_vector, 0) ** 22
    shaded = linear_color * (0.34 + 0.92 * lambert[:, :, None]) + 0.072 * specular[:, :, None]
    srgb = np.where(shaded <= 0.0031308, 12.92 * shaded, 1.055 * shaded ** (1 / 2.4) - 0.055)
    return np.rint(np.clip(srgb, 0, 1) * 255).astype(np.uint8)


def write_preview(name, panels, crop=None):
    canvas = Image.new("RGB", (1536, 540), (24, 24, 27))
    draw = ImageDraw.Draw(canvas)
    for index, (panel, title) in enumerate(zip(panels, ("OLD NORMAL", "NEW NORMAL", "NEW NORMAL MAP"))):
        im = Image.fromarray(panel)
        if crop is None:
            im = im.resize((512, 512), Image.Resampling.LANCZOS)
        else:
            x, y = crop
            im = im.crop((x, y, x + 512, y + 512))
        canvas.paste(im, (512 * index, 28))
        draw.text((512 * index + 10, 8), title, fill=(229, 229, 232))
    canvas.save(ROOT / "preview" / f"{name}.jpg", quality=94, subsampling=0)


def slope_stats(normal):
    radius = np.hypot(normal[:, :, 0], normal[:, :, 1])
    return radius.mean(), np.percentile(radius, 95)


def bake(name):
    recipe, base, crop = ITEMS[name]
    new_rgb = recipe()
    Image.fromarray(new_rgb).save(ROOT / "out" / f"{name}.png")
    original = unit_vectors(source(name))
    old_stats = slope_stats(original)
    if original.shape[0] != new_rgb.shape[0]:
        original = cv.resize(original, new_rgb.shape[1::-1], interpolation=cv.INTER_AREA)
        original /= np.maximum(np.linalg.norm(original, axis=2, keepdims=True), 1e-6)
    new = unit_vectors(new_rgb)
    color = linear_rgb(source(base, new.shape[0]))
    panels = lit(color, original), lit(color, new), new_rgb
    write_preview(name, panels)
    write_preview(f"{name}_crop", panels, crop)
    print(f"{name}: old mean/p95 {old_stats[0]:.4f}/{old_stats[1]:.4f}, "
          f"new mean/p95 {'/'.join(f'{v:.4f}' for v in slope_stats(new))}", flush=True)


def check_convention():
    yy, xx = np.mgrid[-4:5, -4:5].astype(F32)
    dome = np.exp(-(xx * xx + yy * yy) / 7)
    normal = encode(height_slopes(dome))
    assert normal[6, 4, 1] > 128 > normal[2, 4, 1]
    assert normal[4, 6, 0] > 128 > normal[4, 2, 0]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("items", metavar="ITEM", nargs="*", help="output stems to rebuild")
    args = parser.parse_args()
    invalid = set(args.items) - ITEMS.keys()
    if invalid:
        parser.error(f"unknown output stems: {', '.join(sorted(invalid))}")
    check_convention()
    for folder in ("out", "preview"):
        (ROOT / folder).mkdir(exist_ok=True)
    for item in args.items or ITEMS:
        bake(item)
