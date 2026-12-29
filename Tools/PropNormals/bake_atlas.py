"""Rebuild the six DirectX atlas normals and their offline comparison previews."""

from pathlib import Path

import cv2
import numpy as np
from PIL import Image, ImageDraw


ROOT = Path(__file__).resolve().parent
SOURCE = ROOT / "src"
OUTPUT = ROOT / "out"
PREVIEW = ROOT / "preview"


def load(name):
    with Image.open(SOURCE / f"{name}.png") as image:
        return np.array(image.convert("RGB"))


def blur(field, x, y=None):
    return cv2.GaussianBlur(field, (0, 0), x, sigmaY=x if y is None else y,
                            borderType=cv2.BORDER_REPLICATE)


def smooth(field, low, high):
    t = np.clip((field - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def luma(rgb):
    return cv2.cvtColor(rgb, cv2.COLOR_RGB2GRAY).astype(np.float32) / 255


def height_slopes(height):
    dy, dx = np.gradient(height)
    return np.stack((-dx, -dy), axis=-1)


def slope_size(xy):
    return np.hypot(xy[..., 0], xy[..., 1])


def decode_xy(normal):
    return normal[..., :2].astype(np.float32) / 127.5 - 1


def encode(normal_xy):
    radius = slope_size(normal_xy)
    xy = normal_xy * (0.985 / np.maximum(radius, 0.985))[..., None]
    z = np.sqrt(1 - np.sum(xy * xy, axis=2))
    return np.rint((np.dstack((xy, z)) + 1) * 127.5).astype(np.uint8)


def compose(old, detail, weight=1):
    xy = decode_xy(old)
    z = np.sqrt(np.maximum(1 - np.sum(xy * xy, axis=2), 0.03))
    tangent = xy / z[..., None] + weight * detail
    result = encode(tangent / np.sqrt(1 + np.sum(tangent * tangent, axis=2))[..., None])
    # Keep untouched pixels byte-exact if their original encoding is already valid.
    unchanged = np.all(weight * detail == 0, axis=2)
    old_z = old[..., 2].astype(np.float32) / 127.5 - 1
    unchanged &= (old[..., 2] > 127) & (np.abs(old_z * old_z + np.sum(xy * xy, axis=2) - 1) < 0.018)
    result[unchanged] = old[unchanged]
    return result


def noise(shape, rng, x, y=None):
    field = blur(rng.standard_normal(shape, dtype=np.float32), x, y)
    return (field - np.mean(field)) / max(np.std(field), 1e-5)


def surface(shape, rng, material):
    """Independent height fields keep paint colours and baked shadows out of the relief."""
    if material == "concrete":
        fine = noise(shape, rng, 1.15)
        pores = blur(np.minimum(fine + 0.70, 0), 0.65)
        return 2.5 * noise(shape, rng, 19) + 0.40 * noise(shape, rng, 3.2) + 0.63 * pores
    if material == "cast":
        pits = blur(np.minimum(noise(shape, rng, 1.65) + 0.82, 0), 0.7)
        return 1.35 * noise(shape, rng, 21) + 0.25 * noise(shape, rng, 4.5) + 0.43 * pits
    return 1.12 * noise(shape, rng, 23) + 0.25 * noise(shape, rng, 7) + 0.075 * noise(shape, rng, 1.45)


def wood(rgb, rng, x_grain=True, guide=0.8):
    lum = luma(rgb)
    if not x_grain:
        lum = lum.T
    shape = lum.shape
    fine = noise(shape, rng, 13, 1.15)
    grain = noise(shape, rng, 26, 2.7)
    split = blur(np.minimum(grain + 0.85, 0), 4, 0.85)
    rolling = noise(shape, rng, 29, 10)
    # Only narrow along-grain structure is read from the photograph.
    fibers = blur(lum, 6, 0.85) - blur(lum, 6, 3.4)
    height = 0.105 * fine + 0.30 * grain + 0.48 * split + 0.56 * rolling
    height += guide * np.clip(fibers, -0.035, 0.035) * 12
    return height if x_grain else height.T


def weave(shape, rng):
    y, x = np.indices(shape, dtype=np.float32)
    warp = 0.52 * noise(shape, rng, 18)
    warp_thread = np.cos((x + warp) * (2 * np.pi / 6.7))
    weft_thread = np.cos((y - warp) * (2 * np.pi / 7.7))
    slubs = 1 + 0.16 * np.tanh(noise(shape, rng, 12, 3.4))
    weave_relief = 0.087 * warp_thread + 0.076 * weft_thread + 0.037 * warp_thread * weft_thread
    return slubs * weave_relief + 0.60 * noise(shape, rng, 13) + 0.16 * noise(shape, rng, 3.7)


def box_slices(rect, scale):
    x0, y0, x1, y1 = [round(value * scale) for value in rect]
    return np.s_[y0:y1, x0:x1]


def inset(shape, first=2, last=9):
    y, x = np.ogrid[:shape[0], :shape[1]]
    dx = np.minimum(x, shape[1] - 1 - x)
    dy = np.minimum(y, shape[0] - 1 - y)
    return smooth(np.minimum(dx, dy).astype(np.float32), first, last)


def texture_support(rgb, low=0.0012, high=0.0040, window=13):
    """UV padding often repeats texels along one axis or is a solid fill."""
    lum = luma(rgb)
    gx = np.abs(np.diff(lum, axis=1, prepend=lum[:, :1]))
    gy = np.abs(np.diff(lum, axis=0, prepend=lum[:1, :]))
    return smooth(np.minimum(cv2.blur(gx, (window, window)), cv2.blur(gy, (window, window))), low, high)


def strip_safety(rgb, threshold=0.026, reach=43):
    """Suppress additions on long UV strip edges and leave constant gutters clean."""
    lum = luma(rgb)
    gx = np.abs(np.diff(lum, axis=1, prepend=lum[:, :1]))
    gy = np.abs(np.diff(lum, axis=0, prepend=lum[:1, :]))
    long_edges = ((cv2.blur(gx, (3, reach)) > threshold) | (cv2.blur(gy, (reach, 3)) > threshold))
    dist = cv2.distanceTransform((~long_edges).astype(np.uint8), cv2.DIST_L2, 5)
    texture = texture_support(rgb, 0.00055, 0.0025)
    return smooth(dist, 2, 6) * texture * inset(lum.shape, 3, 8)


def strokes(shape, paths, width, sigma, scale):
    """Return a rounded raised profile centered on paths in 512-guide coordinates."""
    line = np.zeros(shape, np.float32)
    for path in paths:
        points = np.rint(np.asarray(path) * scale).astype(np.int32)
        cv2.polylines(line, [points], False, 1.0, thickness=max(1, round(width * scale)))
    return blur(line, sigma * scale)


# Per-cell material zoning, in a 128×128 guide for each cell. Narrow strips are
# gated independently by the original texture edges and padding mask.
BERLIN_MATERIALS = (
    ("wood_v", [("paint", (78, 35, 108, 57)), ("paint", (0, 71, 124, 128))]),
    ("paint", [("fabric", (4, 2, 33, 61))]),
    ("paint", [("wood_x", (53, 0, 116, 17)), ("wood_x", (0, 34, 128, 69)), ("wood_x", (0, 103, 113, 109))]),
    ("wood_x", [("wood_v", (0, 0, 38, 124))]),
    ("fabric", [("paint", (0, 102, 128, 128))]),
    ("fabric", [("paint", (0, 98, 128, 128))]),
    ("paint", []),
    ("paint", []),
    ("fabric", [("paint", (0, 65, 128, 128))]),
    ("wood_x", [("wood_v", (39, 2, 64, 21)), ("paint", (27, 21, 64, 54)), ("paint", (96, 22, 126, 40))]),
    ("wood_x", [("wood_v", (0, 0, 104, 57)), ("skip", (0, 86, 128, 128))]),
    ("paint", [("wood_v", (59, 0, 112, 22)), ("wood_x", (33, 35, 63, 54)), ("wood_x", (60, 63, 119, 85))]),
    ("wood_v", [("paint", (41, 0, 79, 24)), ("paint", (0, 61, 127, 79)), ("paint", (0, 96, 83, 107))]),
    ("wood_x", [("paint", (0, 22, 38, 43)), ("wood_v", (2, 44, 49, 64)), ("paint", (0, 82, 73, 110))]),
    ("wood_v", [("wood_x", (0, 58, 128, 128)), ("skip", (0, 41, 24, 61)), ("skip", (102, 0, 110, 31))]),
    ("paint", []),
)


def furniture_material(crop, material, rng):
    if material == "skip":
        return np.zeros(crop.shape[:2], np.float32)
    if material == "fabric":
        return weave(crop.shape[:2], rng)
    if material.startswith("wood"):
        return 1.16 * wood(crop, rng, material == "wood_x", guide=0.68)

    rgb = crop.astype(np.float32) / 255
    r, g, b = np.moveaxis(rgb, -1, 0)
    rust = smooth(r - b, 0.045, 0.16) * smooth(r - g, 0.008, 0.047)
    rust *= 1 - smooth(luma(crop), 0.30, 0.55)
    # Restrict the thin step to small rust/chip edges. Large patches get no height.
    chips = blur(rust, 0.95) - blur(rust, 5.2)
    return surface(crop.shape[:2], rng, "cast") - 0.41 * chips


def furniture_joints(index, shape, scale):
    paths = {
        3: [[(43, 26), (117, 26)], [(91, 4), (91, 30)]],
        9: [[(43, 100), (115, 100)], [(30, 108), (92, 108)]],
        10: [[(14, 63), (103, 63)], [(10, 78), (100, 78)]],
        12: [[(4, 41), (110, 41)]],
        13: [[(6, 61), (105, 61)], [(58, 70), (105, 70)]],
        14: [[(24, 80), (112, 80)], [(13, 91), (111, 91)], [(27, 106), (101, 106)]],
    }.get(index, [])
    return -1.65 * strokes(shape, paths, 0.8, 0.65, scale) if paths else 0


def bake_berlin_furniture(base, old):
    result = old.copy()
    scale = old.shape[0] / 512
    for index, (material, overrides) in enumerate(BERLIN_MATERIALS):
        y, x = divmod(index, 4)
        cell = box_slices((x * 128, y * 128, (x + 1) * 128, (y + 1) * 128), scale)
        crop = base[cell]
        rng = np.random.default_rng(9070 + index)
        slopes = height_slopes(furniture_material(crop, material, rng))
        for alternate, rect in overrides:
            section = box_slices(rect, scale)
            patch = height_slopes(furniture_material(crop[section], alternate, rng))
            amount = inset(patch.shape[:2], 0, 6)[..., None]
            slopes[section] += amount * (patch - slopes[section])
        joints = furniture_joints(index, crop.shape[:2], scale)
        if isinstance(joints, np.ndarray):
            slopes += height_slopes(joints) * inset(crop.shape[:2], 3, 8)[..., None]
        baked = blur(slope_size(decode_xy(old[cell])), 2)
        safety = strip_safety(crop) * (1 - smooth(baked, 0.09, 0.32))
        result[cell] = compose(old[cell], slopes, safety[..., None])
    return result


def surface_patch(result, old, rect, scale, material, rng, guide=None):
    area = box_slices(rect, scale)
    height = surface(old[area].shape[:2], rng, material)
    factor = inset(height.shape, 3, 13)
    if guide is not None:
        valid = texture_support(guide[area], 0.00075, 0.0030, 17)
        solid = cv2.erode(valid, np.ones((13, 13), np.uint8))
        factor *= blur(solid, 2)
    result[area] = compose(old[area], height_slopes(height), factor[..., None])


def bake_house_atlas(base, old):
    scale = old.shape[0] / 512
    rng = np.random.default_rng(2321)
    result = compose(old, np.zeros(old.shape[:2] + (2,), dtype=np.float32))
    panels = [(0, 0, 100, 256), (105, 0, 132, 81), (135, 0, 190, 81),
              (192, 0, 254, 81), (105, 84, 177, 144), (104, 149, 177, 255),
              (178, 194, 255, 255), (181, 84, 205, 103), (207, 84, 233, 124),
              (234, 84, 255, 135)]
    for rect in panels:
        surface_patch(result, old, rect, scale, "cast", rng)

    painted_area = box_slices((0, 0, 256, 256), scale)
    # Keep both rounded edges on the actual faces and leave the padding between them flat.
    edges = [[(97.5, 3), (97.5, 253)], [(108, 4), (108, 78)], [(108, 87), (108, 142)],
             [(108, 153), (108, 253)], [(111, 141.5), (172, 141.5)],
             [(111, 152), (173, 152)], [(109, 78), (128, 78)],
             [(138, 78), (186, 78)], [(195, 78), (251, 78)]]
    profile = -1.32 * strokes(result[painted_area].shape[:2], edges, 0.8, 0.85, scale)
    result[painted_area] = compose(result[painted_area], height_slopes(profile),
                                   inset(profile.shape, 2, 8)[..., None])

    # Most of the upper-right field and the centers of the lower-left rectangles
    # are UV dilation. Limit additions to the trim strips and textured stone.
    for rect, material, guide in [
        ((258, 69, 507, 74), "cast", None), ((258, 89, 506, 98), "cast", base),
        ((258, 109, 508, 147), "concrete", base), ((423, 167, 468, 233), "concrete", base),
        ((0, 256, 256, 512), "concrete", base),
    ]:
        surface_patch(result, old, rect, scale, material, rng, guide)
    return result


ROAD_RAILS = [
    ((79, 323), (150, 124)), ((224, 323), (164, 124)),
    ((173, 79), (235, 280)), ((300, 79), (247, 280)),
    ((248, 323), (318, 124)), ((395, 323), (331, 124)),
    ((361, 125), (417, 320)), ((495, 128), (430, 320)),
]
ROAD_TIES = [
    [(148, 123), (165, 123)], [(111, 231), (196, 231)], [(93, 291), (212, 291)],
    [(183, 113), (294, 113)], [(201, 168), (279, 168)], [(229, 283), (251, 283)],
    [(317, 123), (332, 123)], [(279, 231), (363, 231)], [(262, 291), (381, 291)],
    [(373, 159), (483, 159)], [(387, 217), (465, 217)], [(414, 324), (435, 324)],
]


def road_frame(base, old, weathered, seed):
    shape = old.shape[:2]
    scale = shape[0] / 512
    rng = np.random.default_rng(seed)
    shape_guide = strokes(shape, ROAD_RAILS, 20, 1.0, scale)
    shape_guide = np.maximum(shape_guide, strokes(shape, ROAD_TIES, 10, 0.9, scale))
    web = strokes(shape, ROAD_RAILS, 18, 1.18, scale)
    inner_web = strokes(shape, ROAD_RAILS, 13, 0.9, scale)
    frame = 2.23 * web - 1.10 * inner_web
    frame += 2.65 * strokes(shape, ROAD_TIES, 6, 1.05, scale)

    # Align worn steel texture to the traced frame using cropped, neutral luminance
    # only. The striped front plates and their padding never enter this filter.
    lum = luma(base)
    frame_band = box_slices((0, 75, 512, 327), scale)
    steel = lum[frame_band]
    texture = blur(steel, 1.35) - blur(steel, 5.4)
    # The existing zigzags are diagonal braces. Recover their recessed web from
    # the guide inside the rails, where the diagonals are visible on both variants.
    brace_interior = strokes(shape, ROAD_RAILS, 13, 1.5, scale)[frame_band]
    contrast = 1.65 if weathered else 1.0
    frame[frame_band] += 15 * np.clip(contrast * texture, -0.085, 0.085) * brace_interior

    joins = [[(114, 226), (123, 226)], [(186, 233), (194, 233)],
             [(277, 229), (285, 227)], [(352, 234), (362, 234)],
             [(225, 286), (234, 288)], [(248, 287), (256, 285)],
             [(386, 216), (395, 217)], [(449, 220), (458, 220)]]
    welds = strokes(shape, joins, 1.4, 0.52, scale)
    frame += 1.9 * welds * (1 + 0.31 * noise(shape, rng, 1.5))
    top_edge = [[(13, 52), (145, 52), (220, 53), (305, 53), (495, 52)],
                [(75, 38), (219, 38)], [(292, 38), (491, 38)]]
    frame += 2.20 * strokes(shape, top_edge, 3.1, 1.0, scale)

    sheet = (0.76 if weathered else 0.84) * surface(shape, rng, "cast" if weathered else "steel")
    delta = height_slopes(frame)
    # The guides show shallow horizontal folds crossing both paint colours.
    y = np.arange(shape[0], dtype=np.float32)[:, None] / scale
    for x0, y0, x1, y1, crease in [(21, 331, 490, 413, 371), (4, 417, 475, 512, 461)]:
        if weathered:
            x0, x1 = max(x0, 23), min(x1, 477)
        part = box_slices((x0, y0, x1, y1), scale)
        y_local = y[part[0]]
        profile = -1.48 * np.exp(-0.5 * ((y_local - crease) / 1.28) ** 2)
        profile += 1.40 * np.exp(-0.5 * ((y_local - (y0 + 2.8)) / 1.1) ** 2)
        profile += 1.30 * np.exp(-0.5 * ((y_local - (y1 - 2.8)) / 1.1) ** 2)
        panel = sheet[part] + profile
        delta[part] = height_slopes(panel) * inset(panel.shape, 1, 8)[..., None]

    # Clear stripe-related source artefacts, including the narrow upper strip.
    foundation = old.copy()
    foundation[round(329 * scale):] = (128, 128, 255)
    upper_strip = box_slices((0, 61, 512, 108), scale)
    old_mix = smooth(shape_guide[upper_strip], 0.25, 0.95)[..., None]
    foundation[upper_strip] = np.rint((128, 128, 255) * (1 - old_mix) + old[upper_strip] * old_mix)
    delta += height_slopes(sheet) * (0.55 * shape_guide)[..., None]
    return compose(foundation, delta, inset(shape, 1, 7)[..., None])


def bake_roadblock_one(base, old):
    return road_frame(base, old, weathered=False, seed=1110)


def bake_roadblock_two(base, old):
    return road_frame(base, old, weathered=True, seed=2220)


def bake_wood_pallet(base, old):
    shape = old.shape[:2]
    scale = shape[0] / 512
    rng = np.random.default_rng(3939)
    height = 1.18 * wood(base, rng, guide=0.75)
    wood_slopes = height_slopes(height)
    # The grain itself produces strong horizontal edges. Use a longer, higher
    # threshold here so the mask responds to board transitions instead of fibers.
    safety = strip_safety(base, threshold=0.065, reach=75)

    # The long dark partings sit between the back-to-back rows of broad boards.
    deck = [(115.75, 6, 263), (140.25, 6, 261), (158.5, 6, 265),
            (190.5, 7, 265), (218.25, 5, 266), (249.5, 5, 265),
            (277.0, 7, 264), (307.5, 5, 263), (336.0, 5, 264),
            (366.0, 6, 263), (395.75, 5, 266), (424.5, 6, 265),
            (455.5, 6, 265), (484.25, 6, 265)]
    joints = [[(x0, y), (x1, y)] for y, x0, x1 in deck]
    joints += [[(274, 151), (407, 151)], [(274, 211.5), (405, 211.5)],
               [(301, 246), (301, 506)], [(331, 247), (331, 507)],
               [(369, 244), (369, 506)], [(407, 242), (407, 507)],
               [(436.5, 275), (436.5, 504)], [(465, 277), (465, 504)]]
    groove = -3.70 * strokes(shape, joints, 1.0, 0.88, scale)
    joint_margin = strokes(shape, joints, 3.5, 1.2, scale)
    safety *= 1 - 0.86 * joint_margin

    # Small, slightly sunk fastener rims with a domed head, near board ends.
    fasteners = [(14, 202), (18, 208), (253, 204), (16, 233), (251, 235),
                 (15, 265), (252, 268), (17, 291), (251, 294), (16, 319),
                 (252, 322), (15, 350), (251, 352), (16, 382), (250, 384),
                 (17, 408), (252, 411), (16, 440), (251, 441), (16, 473),
                 (252, 472), (16, 495), (252, 499), (289, 163), (393, 164),
                 (289, 226), (393, 226)]
    for x, y in fasteners:
        cy, cx = round(y * scale), round(x * scale)
        yy, xx = np.ogrid[-9:10, -9:10]
        radius = np.hypot(xx, yy)
        head = 1.33 * np.exp(-0.5 * (radius / 2.65) ** 2)
        rim = 0.32 * np.exp(-0.5 * ((radius - 4.9) / 0.95) ** 2)
        groove[cy-9:cy+10, cx-9:cx+10] += head - rim
    additions = wood_slopes * safety[..., None] + height_slopes(groove)
    # Isolated invalid source texels show up as cyan or white pinholes.
    foundation = old.copy()
    bad = slope_size(decode_xy(old)) > 0.66
    foundation[bad] = cv2.medianBlur(old, 5)[bad]
    return compose(foundation, additions, inset(shape, 2, 10)[..., None])


def bake_pump_station(base, old):
    scale = old.shape[0] / 512
    rng = np.random.default_rng(8864)
    result = old.copy()
    # Broad sheet and casting interiors. Keep circular flanges, bolts, UV padding
    # and long extruded island borders outside the treatment.
    targets = [((3, 149, 104, 214), "steel"), ((121, 164, 224, 182), "cast"),
               ((156, 187, 281, 212), "steel"), ((3, 218, 112, 509), "cast"),
               ((230, 288, 280, 398), "cast"), ((363, 290, 396, 403), "cast"),
               ((360, 134, 394, 238), "steel"), ((411, 118, 428, 267), "steel"),
               ((435, 208, 449, 317), "steel"), ((367, 436, 410, 509), "cast"),
               ((450, 337, 484, 492), "cast")]
    for rect, material in targets:
        area = box_slices(rect, scale)
        source = old[area]
        inclination = slope_size(decode_xy(source))
        rms = np.sqrt(blur(inclination ** 2, 6.0))
        peak = cv2.dilate(inclination, np.ones((9, 9), np.uint8))
        flat = (1 - smooth(rms, 0.020, 0.046)) * (1 - smooth(peak, 0.045, 0.078))
        support = strip_safety(base[area]) * inset(inclination.shape, 8, 24)
        patch = surface(inclination.shape, rng, material)
        weight = (flat * support)[..., None]
        new = compose(source, height_slopes(patch), weight)
        np.copyto(result[area], new, where=weight > 0)
    return result


def lit(color, normal):
    rgb = color.astype(np.float32) / 255
    linear = np.where(rgb <= 0.04045, rgb / 12.92, ((rgb + 0.055) / 1.055) ** 2.4)
    xy = decode_xy(normal)
    z = np.sqrt(np.maximum(1 - np.sum(xy * xy, axis=2), 0))
    elevation = np.deg2rad(40)
    lateral = -np.cos(elevation) / np.sqrt(2)
    light = np.array([lateral, lateral, np.sin(elevation)], np.float32)
    half_angle = light + [0, 0, 1]
    half_angle /= np.linalg.norm(half_angle)
    diffuse = np.maximum(xy @ light[:2] + z * light[2], 0)
    specular = np.maximum(xy @ half_angle[:2] + z * half_angle[2], 0) ** 15
    shaded = np.clip(linear * (0.32 + 0.90 * diffuse[..., None]) + 0.043 * specular[..., None], 0, 1)
    srgb = np.where(shaded <= 0.0031308, 12.92 * shaded, 1.055 * shaded ** (1 / 2.4) - 0.055)
    return np.rint(255 * srgb).astype(np.uint8)


def preview(key, color, old, normal, origin):
    width = 512
    gap = 4
    header = 23
    sheet = Image.new("RGB", (3 * width + 2 * gap, 2 * (width + header) + gap), "#20252a")
    draw = ImageDraw.Draw(sheet)
    x, y = origin
    crop = np.s_[y:y+width, x:x+width]
    labels = ("Old normal / lit colour", "New normal / lit colour", "New normal / RGB")
    for row, view in enumerate(("Full atlas", "512 px crop at 1:1")):
        top = row * (width + header + gap)
        if row == 0:
            images = (lit(color, old), lit(color, normal), normal)
        else:
            images = (lit(color[crop], old[crop]), lit(color[crop], normal[crop]), normal[crop])
        for column, pixels in enumerate(images):
            left = column * (width + gap)
            display = Image.fromarray(pixels)
            if row == 0:
                display = display.resize((width, width), Image.Resampling.BOX)
            draw.text((left + 8, top + 5), f"{view}   |   {labels[column]}", fill="#f2f4f6")
            sheet.paste(display, (left, top + header))
    sheet.save(PREVIEW / f"{key}.jpg", quality=94, subsampling=0)


ITEMS = (
    ("T_BerlinFurniture_N", "T_BerlinFurniture_D", bake_berlin_furniture, (0, 450), 2048),
    ("T_PostApo_HouseAtlas_Normal", "T_PostApo_HouseAtlas_Diffuse", bake_house_atlas, (260, 145), 2048),
    ("T_RoadBlock1_1_Normal", "T_RoadBlock1_1_BaseColor", bake_roadblock_one, (260, 292), 1024),
    ("T_RoadBlock2_2_Normal", "T_RoadBlock2_2_BaseColor", bake_roadblock_two, (510, 252), 1024),
    ("T_woodpallet_Normal", "T_woodpallet_BaseColor", bake_wood_pallet, (0, 751), 2048),
    ("T_Pump_Station_N", "T_Pump_Station_A", bake_pump_station, (45, 1220), 4096),
)


def main():
    cv2.setNumThreads(2)
    OUTPUT.mkdir(exist_ok=True)
    PREVIEW.mkdir(exist_ok=True)
    for key, base_name, bake, crop, size in ITEMS:
        source_old = load(key)
        old = source_old
        base = load(base_name)
        if size != old.shape[0]:
            old = cv2.resize(old, (size, size), interpolation=cv2.INTER_LINEAR)
            base = cv2.resize(base, (size, size), interpolation=cv2.INTER_CUBIC)
        normal = bake(base, old)
        Image.fromarray(normal).save(OUTPUT / f"{key}.png", compress_level=5)
        preview(key, base, old, normal, crop)
        slopes = [slope_size(decode_xy(array)) for array in (source_old, normal)]
        print(f"{key:30} " + " -> ".join(f"{s.mean():.4f} / {np.percentile(s, 95):.4f}" for s in slopes), flush=True)


if __name__ == "__main__":
    main()
