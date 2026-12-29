"""Paint periodic Berlin paving at 512 texels/metre with NumPy and OpenCV."""

import argparse
import json
from pathlib import Path

import cv2 as cv
import numpy as np

from cobble_settings import HEIGHT_BOTTOM_M, HEIGHT_TOP_M, LUMA, SIZE, TILE_M
from preview import shade, srgb_to_linear, unit

HERE = Path(__file__).resolve().parent
STEP = TILE_M / SIZE
SET_NAMES = ("Setts", "Field")
cv.setNumThreads(2)


def smooth(lo, hi, value):
    t = np.clip((value - lo) / (hi - lo), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def noise(rng, frequency):
    """Periodic, radially filtered noise evaluated on the native texel grid."""
    modes = min(SIZE // 2 - 1, int(2.4 * frequency + 1))
    side = 2 * modes + 1
    spectrum = np.fft.rfft2(rng.standard_normal((side, side), dtype=np.float32))
    fx = np.fft.rfftfreq(side) * side
    fy = np.fft.fftfreq(side) * side
    spectrum *= np.exp(-2 * (fy[:, None] ** 2 + fx[None, :] ** 2) / frequency ** 2)
    spectrum[0, 0] = 0
    padded = np.zeros((SIZE, SIZE // 2 + 1), dtype=np.complex64)
    padded[:modes + 1, :modes + 1] = spectrum[:modes + 1]
    padded[-modes:, :modes + 1] = spectrum[modes + 1:]
    values = np.fft.irfft2(padded, s=(SIZE, SIZE), axes=(0, 1)).astype(np.float32)
    return np.tanh(values * (0.34 / values.std()))


def wrapped_delta(a, b):
    return (a - b + TILE_M / 2) % TILE_M - TILE_M / 2


def setts(u, v, rng, corners):
    """Staggered courses run across U. V pitch 16 cm, U pitch 22 cm."""
    rows, cols = 25, 18
    pitch_u, pitch_v = TILE_M / cols, TILE_M / rows
    row_edges = np.arange(rows + 1, dtype=np.float32) * pitch_v
    row_edges[1:-1] += rng.uniform(-0.030, 0.030, rows - 1)
    v = v % TILE_M
    v[v >= TILE_M] = 0
    row = np.searchsorted(row_edges, v, side="right") - 1
    shift = (np.arange(rows) % 2) * pitch_u / 2 + rng.uniform(-0.035, 0.035, rows)
    # The odd final row offsets the tile seam by a third of a stone.
    shift[-1] += pitch_u * 0.32
    jitter = rng.uniform(-0.064, 0.064, (rows, cols + 1)).astype(np.float32)
    jitter[:, [0, -1]] = 0
    edges = np.arange(cols + 1, dtype=np.float32) * pitch_u + jitter
    u = (u - shift[row].astype(np.float32)) % TILE_M
    u[u >= TILE_M] = 0
    col = np.minimum((u / pitch_u).astype(np.int32), cols - 1)
    col -= u < edges[row, col]
    col += u >= edges[row, col + 1]
    left, right = edges[row, col], edges[row, col + 1]
    near, far = row_edges[row], row_edges[row + 1]
    x, y = u - (left + right) * 0.5, v - (near + far) * 0.5
    rx, ry = (right - left) * 0.5, (far - near) * 0.5
    stone = row * cols + col
    radius = rng.uniform(*corners, rows * cols).astype(np.float32)[stone]
    ax, ay = np.abs(x) - rx + radius, np.abs(y) - ry + radius
    edge = radius - np.hypot(np.maximum(ax, 0), np.maximum(ay, 0)) - np.minimum(np.maximum(ax, ay), 0)
    radial = np.clip((x / rx) ** 2 * 0.55 + (y / ry) ** 2 * 0.55, 0, 1)
    dimensions = np.stack((np.diff(edges).ravel(), np.tile(np.diff(row_edges)[:, None], (1, cols)).ravel()))
    return stone.astype(np.int32), x, y, edge, radial, rows * cols, dimensions


def field(u, v, rng, rounding):
    """Periodic jittered Voronoi at the atlas's 17 cm pitch, with physical edge distances."""
    cells = 24
    pitch = TILE_M / cells
    centers = (np.indices((cells, cells), dtype=np.float32)[::-1] + 0.5) * pitch
    centers += rng.uniform(-0.43, 0.43, centers.shape).astype(np.float32) * pitch
    stone = np.empty(u.shape, np.int32)
    x, y, edge = (np.empty_like(u) for _ in range(3))
    offsets = [(j, i) for j in range(-2, 3) for i in range(-2, 3)]
    for start in range(0, SIZE, 128):
        sl = slice(start, start + 128)
        us, vs = u[sl] % TILE_M, v[sl] % TILE_M
        cu, cv_ = (us / pitch).astype(np.int32), (vs / pitch).astype(np.int32)
        best = np.full(us.shape, np.inf, np.float32)
        owner = np.zeros(us.shape, np.int32)
        for j, i in offsets:
            row, col = (cv_ + j) % cells, (cu + i) % cells
            dx, dy = wrapped_delta(us, centers[0, row, col]), wrapped_delta(vs, centers[1, row, col])
            sq = dx * dx + dy * dy
            take = sq < best
            best = np.minimum(best, sq)
            owner[take] = (row * cells + col)[take]
        row, col = np.divmod(owner, cells)
        dx0 = wrapped_delta(us, centers[0, row, col])
        dy0 = wrapped_delta(vs, centers[1, row, col])
        nearest = np.full(us.shape, np.inf, np.float32)
        second = nearest.copy()
        for j, i in offsets:
            row, col = (cv_ + j) % cells, (cu + i) % cells
            dx, dy = wrapped_delta(us, centers[0, row, col]), wrapped_delta(vs, centers[1, row, col])
            divider = 2 * np.hypot(dx - dx0, dy - dy0)
            bisector = (dx * dx + dy * dy - best) / np.maximum(divider, 1e-8)
            bisector[divider == 0] = np.inf
            second = np.minimum(second, np.maximum(nearest, bisector))
            nearest = np.minimum(nearest, bisector)
        # Chamfer the Voronoi vertices without turning the blocks into spheres.
        edge[sl] = nearest - (rounding * 0.25) * np.maximum(1 - (second - nearest) / rounding, 0) ** 2
        stone[sl], x[sl], y[sl] = owner, dx0, dy0
    radial = np.clip((x * x + y * y) / 0.105 ** 2, 0, 1)
    return stone, x, y, edge, radial, cells * cells, None


def normal_map(height, limit):
    """Tangent U/V follow PNG columns/rows, as in the DirectX landmark painter."""
    dx, dy = height_gradient(height)
    slope = np.hypot(dx, dy)
    cap = limit * np.tanh(slope / limit) / np.maximum(slope, 1e-8)
    normal = np.stack((-dx * cap, -dy * cap, np.ones_like(dx)), axis=2)
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    return normal


def write_rgb(path, image):
    pixels = np.rint(np.clip(image, 0, 1) * 255).astype(np.uint8)
    if not cv.imwrite(str(path), pixels[..., ::-1], [cv.IMWRITE_PNG_COMPRESSION, 3]):
        raise OSError(path)


def shoulder(value):
    """Trapezoid derivative with round transitions at the foot and crown."""
    r = 0.21
    t = np.clip(value, 0, 1)
    foot = np.minimum(t, r)
    crest = np.minimum(1 - t, r)
    integral = lambda x: x ** 3 / r ** 2 * (1 - 0.5 * x / r)
    return (integral(foot) + np.clip(t - r, 0, 1 - 2 * r)
            + integral(r) - integral(crest)) / (1 - r)


def height_gradient(height):
    return ((np.roll(height, -1, 1) - np.roll(height, 1, 1)) / (2 * STEP),
            (np.roll(height, -1, 0) - np.roll(height, 1, 0)) / (2 * STEP))


def limit_height_slope(height):
    # Average the upper and lower slope envelopes. This only changes parts of
    # the relief that exceed the slope limit, including chips where cuts meet.
    step_limit = STEP * np.tan(np.deg2rad(55)) * np.cos(np.pi / 8)
    upper, lower = height.copy(), height.copy()
    neighbours = [(y, x, step_limit * np.hypot(y, x))
                  for y in (-1, 0, 1) for x in (-1, 0, 1) if x or y]
    for _ in range(10):
        hi, lo = upper.copy(), lower.copy()
        for y, x, limit in neighbours:
            np.minimum(hi, np.roll(upper, (y, x), axis=(0, 1)) + limit, out=hi)
            np.maximum(lo, np.roll(lower, (y, x), axis=(0, 1)) - limit, out=lo)
        if np.array_equal(hi, upper) and np.array_equal(lo, lower):
            break
        upper, lower = hi, lo
    return (hi + lo) * 0.5


def top_detail_rms(normal, top):
    xy = normal[..., :2]
    padded = np.pad(xy, ((8, 8), (8, 8), (0, 0)), mode="wrap")
    blurred = cv.GaussianBlur(padded, (17, 17), 2)[8:-8, 8:-8]
    return float(np.degrees(np.sqrt(np.mean(np.sum((xy[top] - blurred[top]) ** 2, axis=-1)))))


def paint(name, out):
    rng = np.random.default_rng({"Setts": 10582, "Field": 9840}[name])
    axis = (np.arange(SIZE, dtype=np.float32) + 0.5) * STEP
    u, v = np.meshgrid(axis, axis)
    if name == "Setts":
        cross = 0.014 * noise(rng, 9) + 0.007 * noise(rng, 31)
        course = 0.023 * noise(rng, 7) + 0.005 * noise(rng, 33)
        ids, x, y, edge, radial, count, dimensions = setts(u + cross, v + course, rng, (0.020, 0.044))
        course_range = np.percentile(course * 100, [5, 95]).tolist()
        del cross, course
    else:
        ids, x, y, edge, radial, count, dimensions = field(
            u + 0.007 * noise(rng, 27), v + 0.007 * noise(rng, 32), rng, 0.047)
    del u, v

    def stone_range(lo, hi):
        return rng.uniform(lo, hi, count).astype(np.float32)[ids]

    grain = noise(rng, 630)
    flecks = noise(rng, 290)
    mottling = noise(rng, 65)
    drainage = 0.67 * noise(rng, 3) + 0.33 * noise(rng, 5)
    settled = 0.040 * drainage - 0.010 * smooth(0.10, 0.40, -drainage)
    dust = noise(rng, 15)
    chip = (stone_range(0, 1) < 0.52) * smooth(0.19, 0.57, mottling) * 0.007
    width = np.clip(stone_range(0.005, 0.0095) + 0.0025 * mottling, 0.0045, 0.011)
    cut = edge - width - chip

    condition = stone_range(0, 1)
    missing = condition < 0.008
    sunken = (~missing) & (condition < 0.049)
    fractured = (condition > 0.93) & ~missing
    split = condition > 0.989
    fracture_angle = stone_range(0, np.pi)
    crack_pos = x * np.cos(fracture_angle) + y * np.sin(fracture_angle)
    crack_pos += stone_range(-0.034, 0.034) + 0.006 * mottling + 0.0012 * flecks
    crack = (1 - smooth(0.0010, np.where(split, 0.013, 0.008), np.abs(crack_pos))) * fractured

    angle = stone_range(0, 2 * np.pi)
    tilt = stone_range(0, np.tan(np.deg2rad(5)))
    z_tilt = tilt * (x * np.cos(angle) + y * np.sin(angle))
    stone_offset = stone_range(-0.010, 0.010)
    z_top = stone_offset + z_tilt - sunken * 0.010
    z_top += 0.0049 * (1 - radial) + 0.0007 * mottling + 0.00012 * flecks
    grit = smooth(0.14, 0.49, 0.72 * flecks + 0.28 * grain)
    z_fill = -0.025 + 0.0023 * mottling + 0.0007 * flecks + 0.0013 * grit
    # Widen the shoulders of high blocks so local height variation does not make vertical faces.
    flank_width = np.maximum(0.023, 0.001 + 0.91 * (z_top - z_fill))
    bevel = shoulder(cut / flank_width)
    bevel[missing] = 0
    crack *= bevel
    height = z_fill + bevel * (z_top - z_fill) + settled
    height += missing * shoulder(np.maximum(cut, 0) / 0.030) * (0.009 + 0.0012 * flecks)
    height -= crack * np.where(split, 0.0040, 0.0025)
    height = limit_height_slope(height.astype(np.float32))
    normal = normal_map(height, 0.99)
    slope = np.hypot(*height_gradient(height))

    palette = np.array([
        (0.49, 0.47, 0.45),  # warm grey
        (0.53, 0.44, 0.39),  # weathered brown
        (0.40, 0.43, 0.50),  # blue grey
        (0.57, 0.55, 0.51),  # light granite
        (0.41, 0.40, 0.39),  # dark grey
    ], np.float32)
    if name == "Field":
        palette *= (1.01, 0.97, 0.92)
    choice = rng.choice(len(palette), count, p=(0.31, 0.17, 0.22, 0.16, 0.14))
    tone = stone_range(0.88, 1.12) + 0.060 * mottling + 0.035 * dust
    speck = 0.030 * smooth(0.17, 0.60, grain) - 0.021 * smooth(0.18, 0.64, -grain)
    color = palette[choice[ids]] * tone[..., None] + speck[..., None]

    # Flanks remain soil-stained up to the shoulder. The crown gradually emerges
    # as the height gradient flattens, including on the higher or tilted setts.
    crown = smooth(0.60, 0.985, bevel) * (1 - smooth(0.30, 0.72, slope))
    dirt = np.clip(0.64 + 0.14 * mottling + 0.16 * dust, 0.51, 0.76)
    flank_tone = dirt + (1 - dirt) * crown
    damp = smooth(0.15, 0.44, -drainage + 0.13 * mottling)
    color *= (flank_tone * (1 - 0.085 * damp - 0.27 * crack))[..., None]
    soil = np.array((0.225, 0.202, 0.170), np.float32)
    joint_tone = 1 + 0.21 * mottling + 0.18 * flecks + 0.12 * grain + 0.32 * grit
    fill_rgb = soil * joint_tone[..., None]
    moss = smooth(0.23, 0.54, dust + 0.35 * mottling) * smooth(0.05, 0.42, -drainage)
    fill_rgb += moss[..., None] * np.array((-0.029, 0.016, -0.028), np.float32)
    fill_rgb += (missing * (0.027 + 0.016 * flecks))[..., None]
    stone_color = smooth(0, 0.40, bevel)
    color = fill_rgb + stone_color[..., None] * (color - fill_rgb)

    top_rough = stone_range(0.51, 0.60) + 0.033 * mottling
    top_rough += damp * (0.39 - top_rough) * 0.65
    flank_rough = 0.92 + 0.030 * mottling
    polished = smooth(0.86, 0.99, bevel) * (1 - smooth(0.27, 0.55, slope))
    rough = np.clip(flank_rough + polished * (top_rough - flank_rough) + crack * 0.10, 0, 1)
    ao = np.clip(0.66 + 0.32 * bevel + 0.073 * grit * (1 - bevel) - 0.18 * crack, 0, 1)
    ao += missing * 0.10
    encoded = (height - HEIGHT_BOTTOM_M) / (HEIGHT_TOP_M - HEIGHT_BOTTOM_M)
    if encoded.min() < 0 or encoded.max() > 1:
        raise ValueError(f"{name} height outside encoded range: {height.min()}, {height.max()}")
    packed = np.stack((rough, ao, encoded, 1 - normal[..., 2] ** 2), axis=2)
    stem = out / f"T_Cobble_{name}"
    write_rgb(stem.with_name(stem.name + "_BC.png"), color)
    write_rgb(stem.with_name(stem.name + "_N.png"), normal * 0.5 + 0.5)
    write_rgba(stem.with_name(stem.name + "_RAOH.png"), packed)
    h16 = np.rint(encoded * 65535).astype(np.uint16)
    if not cv.imwrite(str(stem.with_name(stem.name + "_H.png")), h16, [cv.IMWRITE_PNG_COMPRESSION, 3]):
        raise OSError(stem)

    core = (bevel > 0.99) & ~sunken & ~fractured
    joint = (cut < 0) & ~missing
    flank = (bevel > 0.05) & (bevel < 0.86)
    joint_depth = (-z_fill[joint] + np.median(z_top[core])) * 100
    angle = np.degrees(np.arccos(normal[..., 2]))
    sparse = np.s_[::4, ::4]
    light = unit(np.array((-0.57, -0.76, np.sin(np.deg2rad(18))), np.float32))
    eye = unit(np.array((-0.31, -0.91, np.sin(np.deg2rad(15))), np.float32))
    lit = shade(srgb_to_linear(color[sparse]), normal[sparse], rough[sparse], ao[sparse],
                0, eye, light) @ np.asarray(LUMA, np.float32)
    sunward = flank[sparse] & ((normal[sparse] @ light) > 0.5)
    values = {
        "joint_depth_cm_p05_p50_p95": np.percentile(joint_depth, [5, 50, 95]).tolist(),
        "joint_width_cm_p05_p50_p95": (np.percentile(width, [5, 50, 95]) * 200).tolist(),
        "flank_width_cm_p05_p50_p95": (np.percentile(flank_width[flank], [5, 50, 95]) * 100).tolist(),
        "height_slope_degrees_p90_p99_p999_max": np.percentile(np.degrees(np.arctan(slope)), [90, 99, 99.9, 100]).tolist(),
        "normal_degrees_p50_p90_p95": np.percentile(angle, [50, 90, 95]).tolist(),
        "top_normal_degrees_p50_p90": np.percentile(angle[core], [50, 90]).tolist(),
        "top_fine_normal_rms_degrees": top_detail_rms(normal, core),
        "flank_min_roughness": float(rough[flank].min()),
        "joint_min_roughness": float(rough[joint].min()),
        "sunlit_flank_mean_luma_relative_to_top": float(lit[sunward].mean() / lit[core[sparse]].mean()),
        "height_cm_min_max": [float(height.min() * 100), float(height.max() * 100)],
        "settling_cm_p05_p95": (np.percentile(settled, [5, 95]) * 100).tolist(),
        "stone_offset_cm_p05_p95": (np.percentile(stone_offset, [5, 95]) * 100).tolist(),
        "stone_count": count,
        "missing_stone_count": int(np.unique(ids[missing]).size),
        "height_bits": 16,
        "height_quantization_mm": (HEIGHT_TOP_M - HEIGHT_BOTTOM_M) * 1000 / 65535,
    }
    if dimensions is not None:
        values["setts_width_length_cm_p05_p50_p95"] = (np.percentile(dimensions, [5, 50, 95], axis=1).T * 100).tolist()
        values["course_displacement_cm_p05_p95"] = course_range
    print(f"{name}: {values}", flush=True)
    return values


def write_rgba(path, image):
    pixels = np.rint(np.clip(image, 0, 1) * 255).astype(np.uint8)
    if not cv.imwrite(str(path), pixels[..., [2, 1, 0, 3]], [cv.IMWRITE_PNG_COMPRESSION, 3]):
        raise OSError(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=HERE / "out")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    all_values = {name: paint(name, args.out) for name in SET_NAMES}
    (args.out / "tile_metrics.json").write_text(json.dumps(all_values, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
