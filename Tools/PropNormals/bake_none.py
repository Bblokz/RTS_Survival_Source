"""Bake the four DirectX normal maps and relight their source colors offline."""
from pathlib import Path

import cv2
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage


ROOT = Path(__file__).resolve().parent
WRAP = (True, True)  # (y, x)
CLAMP = (False, False)
SIZE = 2048


def load(name):
    with Image.open(ROOT / 'src' / (name + '.png')) as image:
        rgb = np.asarray(image.convert('RGB'))
    if rgb.shape[:2] != (SIZE, SIZE):
        rgb = cv2.resize(rgb, (SIZE, SIZE), interpolation=cv2.INTER_AREA)
    return rgb


def luminance(rgb):
    return cv2.cvtColor(rgb, cv2.COLOR_RGB2GRAY).astype(np.float32) / 255


def smooth(value, low, high):
    t = np.clip((value - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def padded(array, y, x, wrap):
    if y:
        array = np.pad(array, ((y, y), (0, 0)), mode='wrap' if wrap[0] else 'reflect')
    if x:
        array = np.pad(array, ((0, 0), (x, x)), mode='wrap' if wrap[1] else 'reflect')
    return array


def blur(array, sigma, wrap=CLAMP):
    sy, sx = (sigma, sigma) if np.isscalar(sigma) else sigma
    y, x = int(np.ceil(3.5 * sy)), int(np.ceil(3.5 * sx))
    if any(wrap):
        array = padded(array, y, x, wrap)
    result = cv2.GaussianBlur(array, (2 * x + 1, 2 * y + 1), sx, sigmaY=sy,
                             borderType=cv2.BORDER_REFLECT_101)
    if any(wrap):
        result = result[y:y + array.shape[0] - 2 * y, x:x + array.shape[1] - 2 * x]
    return result


def band(array, small, large, wrap=CLAMP):
    return blur(array, small, wrap) - blur(array, large, wrap)


def noise(rng, shape, sigma, wrap=CLAMP):
    field = blur(rng.standard_normal(shape, dtype=np.float32), sigma, wrap)
    return (field - field.mean()) / field.std()


def pits(rng, shape, wrap, scale, low=0.6):
    return smooth(noise(rng, shape, scale, wrap), low, low + 1.65)


def gradients(height, wrap=CLAMP, gutter=0):
    p = padded(height, 1, 1, wrap)
    dx = cv2.Sobel(p, cv2.CV_32F, 1, 0, scale=1 / 8)[1:-1, 1:-1].copy()
    dy = cv2.Sobel(p, cv2.CV_32F, 0, 1, scale=1 / 8)[1:-1, 1:-1].copy()
    if gutter:
        for axis, layer in enumerate((dy, dx)):
            if not wrap[axis]:
                d = np.arange(height.shape[axis])
                fade = smooth(np.minimum(d, d[::-1]), 0, gutter)
                layer *= fade[:, None] if axis == 0 else fade
    return np.stack((dx, dy), axis=-1)


def normals(gradient):
    # Cap the steepest isolated lips while preserving their direction.
    gradient = gradient / np.maximum(1, np.linalg.norm(gradient, axis=-1, keepdims=True) / 1.5)
    vector = np.dstack((-gradient, np.ones(gradient.shape[:2], np.float32)))
    vector /= np.linalg.norm(vector, axis=-1, keepdims=True)
    return vector


def region(box):
    x0, y0, x1, y1 = box
    return np.s_[y0:y1, x0:x1]


def bake_post_apo_bridges(rgb):
    rng = np.random.default_rng(1526)
    gradient = np.zeros((*rgb.shape[:2], 2), np.float32)
    active = np.zeros(rgb.shape[:2], bool)
    cells = {
        'asphalt': ((0, 0, 1024, 1024), WRAP),
        'oxidized steel': ((1024, 0, 2048, 1024), WRAP),
        'brown surface': ((0, 1024, 1024, 2048), WRAP),
        'heavier rust': ((1024, 1024, 1536, 1536), WRAP),
        'masonry': ((1536, 1024, 2048, 1536), (False, True)),
    }
    for material, (box, wrap) in cells.items():
        tile = region(box)
        color = rgb[tile].astype(np.float32) / 255
        lum = luminance(rgb[tile])
        shape = lum.shape
        fine = noise(rng, shape, 0.9, wrap)
        wave = noise(rng, shape, 19, wrap)
        if material == 'asphalt':
            aggregate = band(lum, 0.62, 4.5, wrap)
            height = 8.0 * np.clip(aggregate, -0.07, 0.07) + 0.16 * fine + 1.0 * wave
            height -= 0.64 * pits(rng, shape, wrap, 1.6)
        elif material in ('oxidized steel', 'heavier rust'):
            oxide = smooth(blur(color[..., 0] - color[..., 2], 3.4, wrap), 0.012, 0.105)
            height = 0.115 * fine + 0.56 * wave
            height += 0.18 * noise(rng, shape, 2.6, wrap)
            depth = 0.86 if material == 'oxidized steel' else 0.88
            height -= depth * (0.32 + 0.68 * oxide) * pits(rng, shape, wrap, 1.65, 0.25)
            height -= 0.64 * (0.28 + 0.72 * oxide) * pits(rng, shape, wrap, 3.1, 0.76)
        elif material == 'brown surface':
            grooves = band(lum, (5, 0.9), (5, 5), wrap)
            height = 12.0 * np.clip(grooves, -0.065, 0.065) + 0.17 * fine + 0.95 * wave
            height += 0.29 * noise(rng, shape, (6, 1.4), wrap)
        else:
            # Estimate the face level locally so a darker stone remains proud of its mortar.
            soft = blur(lum, 1.0, wrap)
            expanded = padded(soft, 0, 18, wrap)
            face = cv2.morphologyEx(expanded, cv2.MORPH_CLOSE,
                                    cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (33, 25)))[:, 18:-18]
            joint = smooth(face - soft, 0.039, 0.156)
            chipping = band(lum, 0.66, 3.3, wrap)
            height = -3.68 * blur(joint, 1.85, wrap)
            height += 2.7 * np.clip(chipping, -0.09, 0.09) + 0.125 * fine + 0.85 * wave
        gradient[tile] = gradients(height, wrap, gutter=4)
        active[tile] = True
    return gradient, active


def stroke(height, a, b, width, rise):
    """Stamp a rounded seam or rib whose width is its Gaussian sigma."""
    ax, ay = a
    bx, by = b
    margin = int(np.ceil(width * 3.5))
    x0, x1 = max(0, min(ax, bx) - margin), min(height.shape[1], max(ax, bx) + margin + 1)
    y0, y1 = max(0, min(ay, by) - margin), min(height.shape[0], max(ay, by) + margin + 1)
    y, x = np.ogrid[y0:y1, x0:x1]
    t = np.clip(((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / ((bx - ax)**2 + (by - ay)**2), 0, 1)
    distance2 = (x - ax - t * (bx - ax))**2 + (y - ay - t * (by - ay))**2
    height[y0:y1, x0:x1] += rise * np.exp(-0.5 * distance2 / width**2)


def plate(height, box, rise, bevel):
    x0, y0, x1, y1 = box
    pad = int(np.ceil(bevel))
    xa, xb = max(0, x0 - pad), min(height.shape[1], x1 + pad)
    ya, yb = max(0, y0 - pad), min(height.shape[0], y1 + pad)
    y, x = np.ogrid[ya:yb, xa:xb]
    inside = np.minimum(np.minimum(x - x0, x1 - 1 - x), np.minimum(y - y0, y1 - 1 - y))
    height[ya:yb, xa:xb] += rise * smooth(inside, -0.48 * bevel, bevel)


def oval(height, x, y, rx, ry, rise, bevel, ring=False):
    pad = int(np.ceil(3.5 * bevel))
    x0, x1 = max(0, x - rx - pad), min(height.shape[1], x + rx + pad + 1)
    y0, y1 = max(0, y - ry - pad), min(height.shape[0], y + ry + pad + 1)
    yy, xx = np.ogrid[y0:y1, x0:x1]
    distance = (1 - np.hypot((xx - x) / rx, (yy - y) / ry)) * min(rx, ry)
    profile = np.exp(-0.5 * (distance / bevel)**2) if ring else smooth(distance, -0.4 * bevel, bevel)
    height[y0:y1, x0:x1] += rise * profile


def bake_big_generator(rgb):
    rng = np.random.default_rng(9447)
    lum = luminance(rgb)
    foreground = (rgb.max(axis=2) > 12).astype(np.uint8)
    count, labels, stats, _ = cv2.connectedComponentsWithStats(foreground, connectivity=8)
    fine = noise(rng, lum.shape, 0.95)
    cast = noise(rng, lum.shape, 3.1)
    form = noise(rng, lum.shape, 19)
    pinholes = pits(rng, lum.shape, CLAMP, 1.4, 0.65)
    tread_plate = np.zeros_like(lum)
    for box in ((69, 1358, 355, 1410), (929, 1658, 1245, 1976),
                (1730, 716, 1771, 1160), (1780, 881, 1817, 1192)):
        tread_plate[region(box)] = 1
    tread_plate = blur(tread_plate, 3)

    hardware = np.zeros_like(lum)
    for a, b, width, rise in (
        ((651, 1447), (725, 1445), 1.25, -2.6),
        ((921, 1382), (998, 1382), 1.1, -1.6),
        ((915, 1393), (998, 1392), 1.2, -1.45),
        ((1096, 875), (1133, 879), 1.2, -1.65),
        ((517, 1557), (589, 1560), 2.0, -1.2),
        ((644, 1775), (647, 1906), 2.0, -1.35),
    ):
        stroke(hardware, a, b, width, rise)
    # The gauge faces are printed. Only the metal bezels and their fasteners stand up.
    for x, y, rx, ry in ((1382, 395, 5, 9), (1415, 392, 7, 12), (1398, 413, 7, 11),
                         (1382, 430, 5, 9), (1415, 429, 7, 12), (1398, 449, 7, 12),
                         (1382, 466, 5, 9), (1415, 466, 8, 12), (1399, 484, 7, 12),
                         (1382, 503, 6, 10), (1415, 503, 8, 11)):
        oval(hardware, x, y, rx, ry, 1.55, 1.25, ring=True)
    for x, y in ((1377, 384), (1409, 378), (1419, 377), (1377, 420), (1405, 411),
                 (1390, 434), (1409, 443), (1376, 490), (1419, 489), (1389, 513)):
        oval(hardware, x, y, 2, 2, 0.9, 1.0)
    face = np.ones_like(lum)
    face[371:530, 1369:1427] = 0.06
    face = blur(face, 1.4)
    sheet = np.ones_like(lum)
    for box in ((925, 380, 1092, 666), (1235, 386, 1330, 523), (498, 875, 811, 1190),
                (485, 1385, 795, 1920), (1493, 1328, 1633, 1483)):
        sheet[region(box)] = 0.6
    sheet = blur(sheet, 8)

    gradient = np.zeros((*lum.shape, 2), np.float32)
    active = np.zeros(lum.shape, bool)
    for label in range(1, count):
        x, y, w, h, area = stats[label]
        if area < 18 or min(w, h) < 3:
            continue
        roi = region((max(0, x - 5), max(0, y - 5), min(SIZE, x + w + 5), min(SIZE, y + h + 5)))
        inside = labels[roi] == label
        active[roi] |= inside
        near = ndimage.distance_transform_edt(~inside, return_distances=False, return_indices=True)
        sample = lum[roi][tuple(near)]
        distance = cv2.distanceTransform(np.pad(inside.astype(np.uint8), 1), cv2.DIST_L2, 5)[1:-1, 1:-1]
        micro = band(sample, 0.75, 4.0)
        texture = np.clip(micro, -0.045, 0.045) * 1.8 * face[roi]
        texture += np.clip(band(sample, 0.63, 2.6), -0.11, 0.11) * 13.0 * tread_plate[roi]
        finish = 0.082 * fine[roi] + 0.31 * cast[roi] - 0.41 * pinholes[roi]
        height = texture + finish * sheet[roi] + 0.72 * form[roi]
        height += hardware[roi] + 0.74 * smooth(distance, 0.45, 4.1)
        softened = smooth(distance, 0.45, 3.15)
        gradient[roi][inside] = (gradients(height) * softened[..., None])[inside]
    return gradient, active


def bake_prypyat_ridge_concrete(rgb):
    rng = np.random.default_rng(701)
    lum = luminance(rgb)
    marks = band(lum, (1.45, 13.0), (6.2, 13.0), WRAP)
    fibers = band(lum, (0.68, 3.8), (2.1, 3.8), WRAP)
    grain = band(lum, 0.68, 3.1, WRAP)
    soft = blur(lum, 1.35, WRAP)
    p = padded(soft, 1, 1, WRAP)
    xx = cv2.Sobel(p, cv2.CV_32F, 2, 0, scale=0.25)[1:-1, 1:-1]
    yy = cv2.Sobel(p, cv2.CV_32F, 0, 2, scale=0.25)[1:-1, 1:-1]
    xy = cv2.Sobel(p, cv2.CV_32F, 1, 1, scale=0.25)[1:-1, 1:-1]
    # A thin dark crack is concave across its width and relatively flat along its length.
    curvature = np.hypot((xx - yy) * 0.5, xy)
    trace = (xx + yy) * 0.5
    line = smooth(trace + curvature - np.abs(trace - curvature), 0.0016, 0.0065)
    crack = line * smooth(blur(lum, 5.2, WRAP) - soft, 0.01, 0.05)
    height = 23.0 * marks + 5.5 * fibers + 2.8 * np.clip(grain, -0.065, 0.065)
    height -= 1.8 * blur(crack, 0.74, WRAP) + 0.58 * pits(rng, lum.shape, WRAP, 1.5, 0.66)
    height -= 0.7 * pits(rng, lum.shape, WRAP, 2.45, 1.35)
    height += 0.115 * noise(rng, lum.shape, 0.99, WRAP)
    height += 0.31 * noise(rng, lum.shape, (2.5, 13), WRAP)
    height += 0.95 * noise(rng, lum.shape, (11, 32), WRAP)
    return gradients(height, WRAP), np.ones(lum.shape, bool)


def bake_land_rig(rgb):
    rng = np.random.default_rng(20136)
    lum = luminance(rgb)
    fine = noise(rng, lum.shape, 0.92)
    grain = noise(rng, lum.shape, 2.6)
    waviness = noise(rng, lum.shape, 18)
    pitting = pits(rng, lum.shape, CLAMP, 1.45, 0.6)
    oxide = smooth(rgb[..., 0].astype(np.float32) - rgb[..., 2], 22, 86)
    steel = 0.09 * fine + 0.22 * grain + 0.68 * waviness - (0.2 + 0.19 * oxide) * pitting
    sheet = 0.64 * steel
    casting = 1.12 * steel - 0.18 * pitting
    height = np.zeros_like(lum)

    # These are UV cells, including the neutral packing around the central hardware.
    cells = (
        ((0, 0, 924, 197), sheet), ((924, 0, 1790, 202), sheet),
        ((1791, 0, 1899, 90), sheet), ((1816, 91, 1915, 350), sheet),
        ((1938, 0, 2048, 455), steel), ((0, 201, 630, 548), sheet),
        ((0, 549, 630, 847), steel), ((0, 847, 620, 990), steel),
        ((630, 208, 1570, 853), casting), ((1570, 378, 1775, 853), sheet),
        ((1570, 203, 1780, 357), casting), ((1775, 456, 2048, 732), casting),
        ((1780, 732, 2048, 898), steel), ((1780, 898, 2048, 1045), sheet),
        ((620, 854, 1239, 1031), steel), ((1239, 854, 1516, 1031), sheet),
        ((1516, 854, 1779, 1034), sheet), ((0, 1089, 1450, 1151), steel),
        ((0, 1151, 2048, 1330), steel), ((0, 1331, 2048, 1480), sheet),
        ((0, 1481, 2048, 1604), sheet), ((0, 1604, 2048, 1821), sheet),
        ((0, 1821, 2048, 2048), steel),
    )
    for box, texture in cells:
        tile = region(box)
        height[tile] = texture[tile]

    center = region((630, 208, 1570, 853))
    blue_bias = rgb[center][..., 2].astype(np.float32) - rgb[center][..., 0]
    packing = smooth(lum[center], 0.284, 0.302) * (1 - smooth(lum[center], 0.365, 0.393))
    packing *= smooth(blue_bias, 0, 2.5) * (1 - smooth(blue_bias, 8, 16))
    height[center] *= 1 - 0.92 * blur(packing, 2.5)

    # Corrugations follow the uninterrupted siding just below the window openings.
    profile = np.median(lum[134:167, :924], axis=0, keepdims=True)
    profile = band(profile, (0.6, 0.75), (0.6, 4.1))
    height[:197, :924] += np.clip(profile, -0.15, 0.105) * 9.0
    for x in (364, 646):
        height[12:124, x:x + 94] *= 0.08
        plate(height, (x, 13, x + 93, 124), 2.9, 2.3)
        plate(height, (x + 7, 20, x + 86, 116), -3.2, 2.5)
        stroke(height, (x + 9, 69), (x + 83, 69), 1.5, 1.55)
    for y in (78, 87, 97):
        stroke(height, (375, y), (446, y), 1.0, 1.25)
    for x in (1027, 1137, 1249, 1359, 1473, 1580, 1688):
        stroke(height, (x, 2), (x, 196), 1.55, -1.9)
    for x in (205, 416):
        stroke(height, (x, 205), (x, 544), 1.65, -2.0)
    stroke(height, (3, 378), (625, 378), 1.7, -2.0)
    for x in (158, 315, 472):
        stroke(height, (x, 551), (x, 844), 1.4, -1.9)
    stroke(height, (3, 697), (626, 697), 1.5, -2.0)
    for y in (112, 225, 338):
        stroke(height, (1940, y), (2047, y), 1.55, -1.9)
    for y in (865, 972):
        stroke(height, (2, y), (617, y), 2.2, -2.1)
    stroke(height, (310, 848), (310, 986), 1.8, -2.0)

    oval(height, 1846, 64, 21, 21, -2.2, 2.6)
    for x in (1836, 1843, 1849, 1856):
        stroke(height, (x, 47), (x, 80), 0.9, 1.1)
    for y in range(275, 318, 4):
        stroke(height, (1843, y), (1888, y), 0.85, -1.3)

    # Central parts. Restrict illumination-derived rib profiles to the actual rib banks.
    for box in ((866, 226, 1069, 303), (645, 506, 904, 571), (1247, 258, 1412, 361)):
        tile = region(box)
        a = lum[tile]
        y, x = np.ogrid[:a.shape[0], :a.shape[1]]
        taper = smooth(np.minimum(x, a.shape[1] - 1 - x), 0, 7)
        taper = taper * smooth(np.minimum(y, a.shape[0] - 1 - y), 0, 4)
        ribs = band(np.median(a[:, 9:-9], axis=1, keepdims=True), (1.25, 0.65), (7.5, 0.65))
        height[tile] += np.clip(ribs, -0.115, 0.115) * 21 * taper
    for box in ((736, 457, 746, 509), (894, 457, 904, 507), (1060, 725, 1547, 795),
                (1173, 572, 1222, 626), (1224, 572, 1272, 626)):
        plate(height, box, 2.0, 2.4)
    for x, y, rx, ry in ((1081, 403, 25, 24), (1098, 345, 18, 19), (1158, 345, 18, 19),
                         (994, 548, 25, 25), (1125, 526, 44, 44), (926, 669, 39, 39),
                         (1372, 510, 19, 19), (1371, 579, 23, 23), (1483, 490, 48, 49),
                         (1480, 616, 43, 42), (686, 762, 18, 18), (835, 762, 22, 22),
                         (1901, 595, 105, 107)):
        oval(height, x, y, rx, ry, 2.5, 2.8, ring=True)
    oval(height, 1901, 595, 84, 83, -2.0, 4.0, ring=True)
    oval(height, 1900, 594, 24, 23, -3.5, 4)
    oval(height, 926, 669, 26, 26, -2.5, 3)
    oval(height, 686, 762, 7, 7, -2.0, 1.7)
    oval(height, 835, 762, 11, 11, -2.1, 1.8)
    stroke(height, (1065, 740), (1540, 740), 1.0, -1.45)

    # Steel rails, rivets, and the yellow enclosure. The adjacent painted stripe is flat.
    for x in (629, 727, 827, 930, 1029, 1130, 1231):
        plate(height, (x - 4, 903, x + 5, 1027), 2.5, 2.2)
    plate(height, (621, 855, 1238, 902), 2.5, 2.7)
    stroke(height, (623, 878), (1236, 878), 1.2, -1.65)
    for x, y in ((647, 861), (714, 866), (784, 861), (835, 863), (899, 861), (961, 862),
                 (1001, 865), (1151, 862), (1215, 862), (656, 890), (788, 893), (854, 893),
                 (943, 891), (1025, 893), (1091, 893), (1160, 890), (1205, 891)):
        oval(height, x, y, 3, 3, 1.35, 1.45)
    for y in (867, 886, 904, 920, 939, 956, 975, 992, 1010, 1026):
        stroke(height, (1518, y), (1550, y), 1.35, -2.05)
    for x in (1554, 1688):
        stroke(height, (x, 858), (x, 1027), 1.65, -2.2)
    for x, y in ((1861, 748), (1882, 745), (1902, 748), (1922, 745), (1941, 748), (1955, 746),
                 (1968, 748), (1982, 748), (1996, 744), (2009, 748), (2030, 744),
                 (1862, 890), (1882, 885), (1903, 890), (1923, 886), (1943, 890), (1957, 886),
                 (1970, 890), (1983, 890), (1997, 886), (2010, 890), (2031, 886)):
        oval(height, x, y, 3, 3, 1.45, 1.6)
    for y in (778, 797, 816, 835, 855, 874):
        for x in (1943, 1957, 1970, 1984, 1998, 2011):
            oval(height, x, y, 3, 3, 1.35, 1.5)
    for x in (1811, 1847, 1882, 1918, 1953, 1988, 2024):
        plate(height, (x - 6, 911, x + 6, 922), 1.85, 1.4)
        oval(height, x, 1015, 7, 8, 1.85, 2.0)
    for x in (1847, 1882, 1918, 1953, 1988):
        plate(height, (x - 14, 946, x + 14, 978), 1.8, 1.6)
        plate(height, (x - 11, 949, x + 11, 975), -1.8, 1.3)

    for y in (1101, 1137):
        stroke(height, (3, y), (1444, y), 1.65, -1.65)
    for x in (91, 228, 366, 504, 642, 780, 918, 1055, 1194, 1332):
        stroke(height, (x, 1092), (x, 1146), 1.75, -2.1)
    strip = np.s_[1151:1330, :]
    height[strip] += 4.8 * np.clip(band(lum[strip], (0.85, 9), (4.1, 9)), -0.085, 0.085)
    for x in (167, 220, 276):
        stroke(height, (x, 1153), (x, 1328), 1.35, -1.32)
    for x in (234, 1796):
        for y0, y1 in ((1483, 1602), (1607, 1819), (1824, 2047)):
            stroke(height, (x, y0), (x, y1), 1.5, -1.9)

    gradient = np.zeros((*lum.shape, 2), np.float32)
    active = np.zeros(lum.shape, bool)
    for box, _ in cells:
        tile = region(box)
        gradient[tile] = gradients(height[tile], gutter=3)
        active[tile] = True
    return gradient, active


def light(rgb, vector=None):
    srgb = rgb.astype(np.float32) / 255
    color = np.where(srgb <= 0.04045, srgb / 12.92, ((srgb + 0.055) / 1.055)**2.4)
    angle = np.deg2rad(40)
    direction = np.array([-np.cos(angle) / np.sqrt(2), -np.cos(angle) / np.sqrt(2), np.sin(angle)], np.float32)
    half = direction + np.array([0, 0, 1], np.float32)
    half /= np.linalg.norm(half)
    diffuse = direction[2] if vector is None else np.maximum(vector @ direction, 0)[..., None]
    specular = half[2] if vector is None else np.maximum(vector @ half, 0)[..., None]
    # Base-color-weighted specular keeps untextured black atlas padding black.
    exposure = color * (0.37 + 0.91 * diffuse) + np.sqrt(color) * (0.092 * specular**18)
    encoded = np.where(exposure > 0.0031308, 1.055 * exposure**(1 / 2.4) - 0.055, 12.92 * exposure)
    return np.rint(np.clip(encoded, 0, 1) * 255).astype(np.uint8)


def preview(name, rgb, encoded, vector, crop):
    x, y = crop
    images = [Image.fromarray(a) for a in (light(rgb), light(rgb, vector), encoded)]
    for suffix, bounds in (('', None), ('_crop', (x, y, x + 512, y + 512))):
        panel = Image.new('RGB', (1552, 544), (29, 30, 34))
        draw = ImageDraw.Draw(panel)
        for i, (label, source) in enumerate(zip(('Old normal (flat)', 'New normal', 'DirectX normal map'), images)):
            x0 = i * 520
            draw.text((x0 + 8, 10), label, fill=(235, 236, 239))
            if bounds:
                area = source.crop(bounds)
            else:
                area = source.resize((512, 512), Image.Resampling.LANCZOS)
            panel.paste(area, (x0, 32))
        panel.save(ROOT / 'preview' / (name + suffix + '.jpg'), quality=95, subsampling=0)


def main():
    items = (
        ('PostApoBridges', 'T_PostApoBridgeAtlas__Diffuse', bake_post_apo_bridges, (1536, 1024)),
        ('BigGenerator', 'Big_generator_color', bake_big_generator, (918, 345)),
        ('Prypyat_RidgeConcrete', 'T_Prypyat_RidgeConcrete_base_color', bake_prypyat_ridge_concrete, (1090, 628)),
        ('Land_rig', 'T_land_rig_BC', bake_land_rig, (603, 533)),
    )
    for folder in ('out', 'preview'):
        (ROOT / folder).mkdir(exist_ok=True)
    for name, source, bake, crop in items:
        rgb = load(source)
        gradient, active = bake(rgb)
        vector = normals(gradient)
        encoded = np.rint((vector * 0.5 + 0.5) * 255).astype(np.uint8)
        Image.fromarray(encoded).save(ROOT / 'out' / f'T_{name}_N.png')
        preview('M_' + name, rgb, encoded, vector, crop)
        xy = encoded[..., :2].astype(np.float32) * (2 / 255) - 1
        slope = np.linalg.norm(xy, axis=-1)
        print(f'{name:24s}  whole mean {slope.mean():.4f}  p95 {np.quantile(slope, .95):.4f}'
              f'  active mean {slope[active].mean():.4f}  p95 {np.quantile(slope[active], .95):.4f}', flush=True)


if __name__ == '__main__':
    main()
