"""Bake ORM (R=AO, G=roughness, B=metallic) and DirectX normal maps for M_Prypyat_PropMetal, M_Prypyat_PropPaint
and M_PolesieSigns from their colour textures. Offline: python prypyat_pbr_bake.py
Reads <assets>/pbr/T_*_base_color.tga (export with prypyat_pbr_export in the doc), writes PNGs beside them."""
import numpy as np, cv2
from PIL import Image
from scipy import ndimage as nd

DIR = 'D:/UE5Projects/RTS_Survival/Saved/Pripyat/assets/pbr/'
N = 2048
rng = np.random.default_rng(11)


def noise(cells, octaves=4, persistence=0.55):
    """Tileable value noise, mean 0, std 1."""
    total = np.zeros((N, N), np.float32)
    amplitude = 1.0
    for octave in range(octaves):
        c = min(cells * 2 ** octave, N)
        grid = rng.standard_normal((c, c)).astype(np.float32)
        big = cv2.resize(np.pad(grid, 3, mode='wrap'), None, fx=N / c, fy=N / c, interpolation=cv2.INTER_CUBIC)
        o = int(round(3 * N / c))
        total += amplitude * big[o:o + N, o:o + N]
        amplitude *= persistence
    total -= total.mean()
    return total / total.std()


def load(name):
    bgr = np.ascontiguousarray(np.asarray(Image.open(DIR + name + '.tga').convert('RGB'))[..., ::-1])
    bgr = cv2.resize(bgr, (N, N), interpolation=cv2.INTER_AREA)
    hsv = cv2.cvtColor(bgr, cv2.COLOR_BGR2HSV).astype(np.float32)
    lum = cv2.cvtColor(bgr, cv2.COLOR_BGR2GRAY).astype(np.float32) / 255
    return hsv[..., 0] * 2, hsv[..., 1] / 255, hsv[..., 2] / 255, lum


def smooth(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def blur(a, sigma):
    return nd.gaussian_filter(a, sigma, mode='wrap')


def scratches(count, length):
    """Sparse short scrapes, tileable, 0..1."""
    canvas = np.zeros((N, N), np.uint8)
    for _ in range(count):
        x, y = rng.random(2) * N
        a = rng.normal(0.4, 0.6) * np.pi
        L = rng.gamma(2.0, length / 2)
        dx, dy = np.cos(a) * L, np.sin(a) * L
        for ox in (-N, 0, N):
            for oy in (-N, 0, N):
                cv2.line(canvas, (int(x + ox), int(y + oy)), (int(x + ox + dx), int(y + oy + dy)),
                         int(rng.integers(120, 255)), int(rng.integers(1, 4)), cv2.LINE_AA)
    return canvas.astype(np.float32) / 255 * smooth(noise(6, 3), -0.2, 1.0)


def mix(a, b, t):
    return a + (b - a) * t


def normal_from_height(h):
    gx = nd.sobel(h, axis=1, mode='wrap') / 8
    gy = nd.sobel(h, axis=0, mode='wrap') / 8
    v = np.dstack([-gx, -gy, np.ones_like(gx)])  # DirectX green: +Y is image down
    v /= np.linalg.norm(v, axis=2, keepdims=True)
    return v * 0.5 + 0.5


def save(name, ao, rough, metal, height, regions):
    orm = np.dstack([np.clip(ao, 0, 1), np.clip(rough, 0, 1), np.clip(metal, 0, 1)])
    for suffix, image in (('_orm', orm), ('_normal', normal_from_height(height))):
        cv2.imwrite(DIR + name + suffix + '.png', (image[..., ::-1] * 255 + 0.5).astype(np.uint8))
    for label, mask in regions.items():
        m = mask > 0.5
        if m.any():
            print('%s %-14s cover %5.1f%% rough %.2f +-%.2f metal %.2f' % (
                name, label, m.mean() * 100, orm[..., 1][m].mean(), orm[..., 1][m].std(), orm[..., 2][m].mean()))


def bake_metal():
    hue, sat, val, lum = load('T_Prypyat_PropMetal_base_color')
    soft = blur(lum, 2)
    rust = smooth(sat, 0.17, 0.33) * (1 - smooth(hue, 30, 42))
    rust = blur(rust, 1.5)
    patch, mid, fine = noise(5, 3), noise(24, 4), noise(200, 2)
    steel = smooth(soft + 0.035 * mid, np.quantile(soft, 0.72), np.quantile(soft, 0.93)) * (1 - rust)
    scr = scratches(1400, 45) * (1 - rust)
    steel = np.clip(steel + scr, 0, 1)
    oxide = np.clip(1 - steel - rust, 0, 1)
    rough = 0.66 + 0.075 * patch + 0.03 * mid + 0.015 * fine
    metal = np.full_like(lum, 0.35) + 0.06 * patch
    rough = mix(rough, 0.39 + 0.05 * patch + 0.045 * mid, steel)
    metal = mix(metal, 0.90, steel)
    rough = mix(rough, 0.89 + 0.025 * mid, rust)
    metal = mix(metal, 0.06, rust)
    height = 3.5 * blur(noise(9, 2), 3) + 0.25 * fine * (0.35 + rust) + 1.2 * blur(rust, 2) \
        + 12.0 * (soft - blur(soft, 6)) - 1.5 * blur(scr, 0.8)
    save('T_Prypyat_PropMetal', 1 - 0.10 * rust, rough, metal, height,
         {'oxide': oxide, 'scraped steel': steel, 'rust': rust})


def bake_paint():
    hue, sat, val, lum = load('T_Prypyat_PropPaint_base_color')
    black = blur((val < 0.02).astype(np.float32), 2)          # unused block the label quad reaches into
    rust = smooth(sat, 0.32, 0.50) * smooth(hue, 8, 14) * (1 - smooth(hue, 36, 44)) * (1 - smooth(val, 0.50, 0.66))
    rust = blur(rust, 1.0) * (1 - black)
    patch, mid, fine = noise(6, 3), noise(28, 4), noise(220, 2)
    soft = blur(lum, 1)
    lines = smooth(cv2.morphologyEx(soft, cv2.MORPH_BLACKHAT, np.ones((9, 9))), 0.04, 0.14) * (1 - rust) * (1 - black)
    grime = smooth(blur(lum, 25) - blur(lum, 3), 0.02, 0.10) * (1 - black)
    ring = np.clip(cv2.dilate(rust, np.ones((5, 5))) - rust, 0, 1)
    chips = ring * smooth(noise(90, 3), 0.55, 1.2)            # bare steel along the edge of rust flakes
    edge = np.clip(cv2.dilate(lines, np.ones((5, 5))) - lines, 0, 1) * smooth(noise(40, 3), 0.6, 1.3)
    scr = scratches(900, 40)
    bare = np.clip(np.maximum.reduce([chips, edge, scr * 0.9, smooth(noise(60, 4), 2.1, 2.5)]), 0, 1)
    bare *= (1 - rust) * (1 - black) * (1 - lines)
    paint = np.clip(1 - rust - bare, 0, 1) * (1 - black)
    rough = 0.50 + 0.07 * patch + 0.035 * mid + 0.012 * fine + 0.16 * grime + 0.12 * lines
    metal = np.zeros_like(lum)
    rough = mix(rough, 0.38 + 0.05 * mid, bare)
    metal = mix(metal, 0.90, bare)
    rough = mix(rough, 0.88 + 0.03 * mid, rust)
    metal = mix(metal, 0.08, rust)
    rough = mix(rough, 0.65, black)
    height = 1.3 * blur(noise(8, 2), 4) + 0.10 * fine + 1.3 * blur(rust, 1.5) + 0.35 * fine * rust \
        - 2.2 * blur(lines, 1.2) - 0.8 * blur(bare, 0.8)
    height *= 1.6 * (1 - black)
    save('T_Prypyat_PropPaint', 1 - 0.30 * lines - 0.08 * rust, rough, metal, height,
         {'paint': paint, 'bare steel': bare, 'rust': rust})


def bake_signs():
    hue, sat, val, lum = load('T_PolesieSigns_base_color')
    yy, xx = np.mgrid[0:N, 0:N]
    faces = (yy < N * 0.75).astype(np.float32)
    column = xx * 4 // N
    swatch = 1 - faces
    wood = swatch * (column <= 1)
    sheet = swatch * (column == 2)
    iron = swatch * (column == 3)
    patch, mid, fine = noise(7, 3), noise(26, 4), noise(220, 2)
    # Distance to the sign sheet's own rectangle (2 columns x 4 rows of 1024 x 384).
    dx = np.minimum(xx % (N // 2), N // 2 - xx % (N // 2))
    dy = np.minimum(yy % (N * 3 // 16), N * 3 // 16 - yy % (N * 3 // 16))
    border = (np.minimum(dx, dy) < 34) * faces
    brown = ((hue > 10) & (hue < 45) & (sat > 0.34) & (val < 0.62)).astype(np.float32) * faces
    count, labels, stats, _ = cv2.connectedComponentsWithStats((brown > 0.5).astype(np.uint8))
    bolt = np.zeros_like(lum)
    height = np.zeros_like(lum)
    for i in range(1, count):
        x, y, w, h, area = stats[i]
        if area > 250 and 0.75 < w / h < 1.33:
            cx, cy, r = x + w / 2, y + h / 2, max(w, h) / 2 + 1
            d = np.hypot(xx[y - 3:y + h + 3, x - 3:x + w + 3] - cx, yy[y - 3:y + h + 3, x - 3:x + w + 3] - cy) / r
            bolt[y - 3:y + h + 3, x - 3:x + w + 3] = np.maximum(bolt[y - 3:y + h + 3, x - 3:x + w + 3], d <= 1)
            height[y - 3:y + h + 3, x - 3:x + w + 3] += 5.0 * np.clip(1 - d * d, 0, 1)
    rust = blur(brown * border * (1 - bolt), 0.8)
    chips = np.clip(cv2.dilate(rust, np.ones((7, 7))) - rust, 0, 1) * smooth(noise(70, 3), 0.3, 1.0)
    chips = np.maximum(chips, smooth(noise(55, 4), 1.3, 1.8) * (np.minimum(dx, dy) < 16)) * faces * (1 - bolt)
    # Enamel: roughness from large patches only, so nothing steps at the lettering.
    rough = 0.44 + 0.065 * patch + 0.025 * mid + 0.008 * fine
    metal = np.zeros_like(lum)
    rough = mix(rough, 0.38, chips)
    metal = mix(metal, 0.85, chips)
    rough = mix(rough, 0.90, rust)
    metal = mix(metal, 0.08, rust)
    rough = mix(rough, 0.52 + 0.04 * mid, bolt)
    metal = mix(metal, 0.60, bolt)
    grain = lum - blur(lum, 4)
    rough = mix(rough, 0.82 + 0.05 * patch + 0.03 * mid - 0.5 * grain, wood)
    rough = mix(rough, 0.55 + 0.07 * patch + 0.035 * mid, sheet)
    rough = mix(rough, 0.86 + 0.04 * mid, iron)
    metal = mix(metal, 0.20 + 0.10 * patch, iron)
    # Sheet dents are far wider than a letter; only rust, chips and bolts add fine relief on the faces.
    height += faces * (2.2 * blur(noise(5, 2), 8) + 1.1 * blur(rust, 1.2) - 1.0 * blur(chips, 0.8))
    height += wood * (14.0 * blur(grain, 0.7)) + sheet * (1.6 * blur(noise(9, 2), 6)) + iron * (0.6 * fine + 6.0 * grain)
    ao = 1 - 0.12 * rust - 0.10 * np.clip(cv2.dilate(bolt, np.ones((7, 7))) - bolt, 0, 1)
    enamel = faces * np.clip(1 - rust - chips - bolt, 0, 1)
    save('T_PolesieSigns', ao, rough, metal, height,
         {'enamel face': enamel, 'edge rust': rust, 'edge chips': chips, 'bolts': bolt,
          'wood posts': wood, 'sheet back': sheet, 'rusty feet': iron})


bake_metal()
bake_paint()
bake_signs()
