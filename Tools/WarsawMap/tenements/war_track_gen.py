"""Atlas of the tram-track decals for instances of M_BerlinRubbleDecal (4 x 4 cells, layout of T_BerlinRubbleDecal_*). python war_track_gen.py
Row 0: four middle pieces, row 1: four end pieces that disappear under dirt towards the right; the other rows are empty.
One cell = 10 m along (left to right) x 3 m across. Setts at the brightness of the terrain's asphalt, rails worn thin.
Writes Saved/Warsaw/tenements/textures/T_WAR_Track_BCO.png, _NRS.png and track_preview.png (on the real asphalt texture)."""
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = Path(__file__).resolve().parents[4]
OUT = ROOT / 'Saved/Warsaw/tenements/textures'
N, L, W = 512, 10.0, 3.0
S = 4                                                                        # supersampling
GAUGE = 0.7175


def noise(rng, sx, sy, shape):
    """Smooth noise with grain sx, sy in metres, about -1..1."""
    h, w = shape
    n = ndimage.gaussian_filter(rng.normal(0, 1, shape), (sy / W * h, sx / L * w), mode='nearest')
    return n / (n.std() + 1e-9)


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def cell(seed, end):
    rng = np.random.default_rng(seed)
    h, w = N * 2, N * S
    y, x = np.mgrid[0:h, 0:w].astype(float)
    x, y = (x + .5) / w * L, ((y + .5) / h - .5) * W
    wob = noise(rng, .5, .3, (h, w))
    # setts: rows across the track, about 16 x 24 cm
    rows = 62
    r = np.clip((x + .008 * wob) / L * rows, 0, rows - 1e-6).astype(int)
    across = np.abs((x + .008 * wob) / L * rows % 1 - .5) * L / rows
    off = rng.uniform(0, .24, rows)
    q = (y + 2 + off[r]) / .24
    c = q.astype(int)
    edge = np.minimum(L / rows / 2 - across, np.minimum(q % 1, 1 - q % 1) * .24)
    ident = r * 40 + c
    shade, hue, gone = rng.normal(0, 1, rows * 40), rng.uniform(-1, 1, rows * 40), rng.uniform(0, 1, rows * 40)
    joint = step(.016, .004, edge)
    tone = .068 * np.clip(1 + .20 * shade[ident], .55, 1.6) * (1 + .05 * noise(rng, .05, .05, (h, w))) * (1 - .38 * joint)
    rgb = tone[..., None] * np.stack([1.02 + .05 * hue[ident], 1.0 + .01 * hue[ident], .95 - .05 * hue[ident]], -1)
    # the paving ends whole stone by whole stone at both sides, asphalt lies over the rest
    yc = np.abs((c + .5) * .24 - 2 - off[r])
    lost = np.where(yc > 1.0, step(.95, 1.35, yc) * .95 + .10, .03)
    if end:
        lost = lost + 1.15 * step(5.0, 9.0, (r + .5) / rows * L)
    stone = (gone[ident] > lost).astype(float)
    alpha = .93 * stone * (1 - .55 * step(1.15, 1.45, np.abs(y)))
    height = .5 * step(0, .03, edge) * stone + .06 * shade[ident]
    # dirt washed over it in tongues along the street
    dirt = noise(rng, .9, .22, (h, w)) + .5 * noise(rng, .15, .08, (h, w))
    cover = step(.75, 1.7, dirt) * step(0, .7, x) * (1 if end else step(L, L - .7, x))       # no dirt patch is cut at a joint
    if end:
        cover = np.maximum(cover, step(0, 1.0, (x - 4.6) / 3.4 + .22 * dirt))
    soil = np.array([.066, .057, .045]) * (1 + .10 * noise(rng, .08, .08, (h, w)))[..., None]
    rgb = rgb * (1 - .85 * cover[..., None]) + soil * .85 * cover[..., None]
    height = height * (1 - .8 * cover)
    # rails: a worn head of 5 cm and the dark groove beside it
    d = np.abs(np.abs(y) - GAUGE)
    inner = GAUGE - np.abs(y)                                                # positive on the side of the groove
    head = step(.034, .022, d)
    groove = step(.026, .034, inner) * step(.075, .062, inner)
    bury = step(.35, .9, cover + .15 * noise(rng, .3, .1, (h, w)))
    rust = step(-.3, 1.2, noise(rng, .7, .03, (h, w)))[..., None]
    steel = np.array([.105, .100, .094]) * (1 - rust) + np.array([.080, .052, .036]) * rust
    for m, colour, z in ((groove, np.array([.018, .017, .016]), 0.0), (head, steel, .75)):
        m = m * (1 - bury)
        rgb = rgb * (1 - m[..., None]) + colour * m[..., None]
        height = height * (1 - m) + z * m
        alpha = np.maximum(alpha, m * .97)
    if end:
        alpha = np.maximum(alpha, .55 * cover * step(1.5, 1.0, np.abs(y) + .12 * wob)) * step(9.7, 7.2, x + .55 * noise(rng, .35, .25, (h, w)))
    alpha = alpha * step(1.5, 1.42, np.abs(y))
    rough = np.clip(.86 - .30 * head * (1 - bury) * (1 - rust[..., 0]) + .05 * cover, .4, 1)

    def small(a):
        a = a.reshape(N, 2, N, S, -1).mean((1, 3))
        return a if a.shape[-1] > 1 else a[..., 0]
    A = small(alpha)
    C = small(rgb * alpha[..., None]) / np.maximum(A, 1e-3)[..., None]
    mean = np.array([.060, .057, .052])
    C = np.where(A[..., None] > .02, C, mean)
    H = small(height)
    gx = (np.roll(H, -1, 1) - np.roll(H, 1, 1)) * .55
    gy = (np.roll(H, -1, 0) - np.roll(H, 1, 0)) * .35
    gx[:, [0, -1]] = 0
    n = np.dstack([-gx, -gy, np.ones_like(H)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return C, A, np.dstack([n[..., 0] * .5 + .5, n[..., 1] * .5 + .5, small(rough), np.ones_like(H)])


def srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= .0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - .055)


if __name__ == '__main__':
    bco, nrs = np.zeros((4 * N, 4 * N, 4)), np.zeros((4 * N, 4 * N, 4))
    bco[..., :3], nrs[...] = srgb(np.array([.060, .057, .052])), (.5, .5, .86, 1)
    for k in range(8):
        C, A, M = cell(900 + k, k >= 4)
        s = np.s_[k // 4 * N:(k // 4 + 1) * N, k % 4 * N:(k % 4 + 1) * N]
        bco[s] = np.dstack([srgb(C), A])
        nrs[s] = M
    OUT.mkdir(parents=True, exist_ok=True)
    Image.fromarray((bco * 255 + .5).astype(np.uint8), 'RGBA').save(OUT / 'T_WAR_Track_BCO.png')
    Image.fromarray((nrs * 255 + .5).astype(np.uint8), 'RGBA').save(OUT / 'T_WAR_Track_NRS.png')
    # preview: 40 x 12 m of road, 25 px per metre
    road = np.asarray(Image.open(ROOT / 'Saved/Warsaw/terrain/texsrc/T_WAR_Asphalt_D.png').convert('RGB').resize((400, 400), Image.LANCZOS)).astype(float) / 255
    road = np.tile(road, (1, 5, 1))[:400, :1600]

    def put(k, x, y, flip):
        c = Image.fromarray((bco[k // 4 * N:(k // 4 + 1) * N, k % 4 * N:(k % 4 + 1) * N] * 255).astype(np.uint8), 'RGBA')
        c = c.transpose(Image.ROTATE_180) if flip else c
        c = np.asarray(c.resize((400, 120), Image.LANCZOS)).astype(float) / 255
        s = np.s_[y:y + 120, x:x + 400]
        road[s] = road[s] * (1 - c[..., 3:]) + c[..., :3] * c[..., 3:]
    for i, (k, f) in enumerate(((4, True), (0, False), (1, False), (6, False))):
        put(k, i * 400, 60, f)
    for i, (k, f) in enumerate(((2, False), (3, True), (5, False))):
        put(k, i * 400, 210, f)
    Image.fromarray((road * 255).astype(np.uint8)).save(OUT / 'track_preview.png')
