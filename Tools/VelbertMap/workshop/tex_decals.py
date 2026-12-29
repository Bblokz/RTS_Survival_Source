"""Ground decals of the yard in the 4 x 4 layout of M_BerlinRubbleDecal: T_VEL_WS_Yard_BCO (colour, opacity) and _NRS (normal xy, roughness, piece mask).

    python tex_decals.py      cells: 0-3 oil pools, 4-5 drips, 6-7 coal, 8-9 tank tracks, 10 truck tyres, 11 churned by turning tracks, 12 ash, 13 swarf and rust, 14 red lead spilt, 15 trodden mud
"""
import numpy as np
from PIL import Image

from tex_gen import OUT, blur, fbm, mix, rgb, rng, step

N = 512
Y, X = np.meshgrid(np.linspace(-1, 1, N), np.linspace(-1, 1, N), indexing="ij")
R = np.hypot(X, Y)


def cell(col, a, h, rough, piece):
    """h in pixels of height; the rim of every cell is empty."""
    a = np.clip(a, 0, 1) * step(1.0, .90, np.maximum(np.abs(X), np.abs(Y)))
    gx, gy = np.gradient(blur(h, .7), axis=1), np.gradient(blur(h, .7), axis=0)
    n = np.stack([-gx, -gy, np.ones_like(gx)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return np.dstack([np.clip(col, 0, 1), a]), np.dstack([n[..., :2] * .5 + .5, np.clip(rough, 0, 1), np.clip(piece, 0, 1)])


def oil(seed):
    r = rng(seed)
    d = np.full((N, N), 9.0)
    for k in range(r.integers(4, 8)):                                          # one pool grown together from several drips
        a, q = r.uniform(0, 6.28), r.uniform(0, .38) * (k > 0)
        e = r.uniform(.6, 1.6)
        d = np.minimum(d, np.hypot((X - q * np.cos(a)) * e, (Y - q * np.sin(a)) / e) / r.uniform(.22, .42))
    d += .55 * (fbm(N, 7, seed + 1, 5) - .5)
    wet, stain = step(1.02, .86, d), step(1.9, 1.0, d)
    g = fbm(N, 60, seed + 2, 4)
    film = fbm(N, 5, seed + 3, 4)
    col = mix(rgb(52, 42, 33) * (.75 + .5 * g)[..., None], mix(rgb(14, 12, 11), rgb(34, 30, 36), step(.55, .75, film)), wet)
    return cell(col, .9 * wet + .62 * stain * (1 - wet) * (.6 + .6 * g), (1 - wet) * 3.5 * g + .5 * film, mix(.78 - .2 * g, .10 + .16 * film, wet), wet)


def drips(seed):
    r = rng(seed)
    a, dark = np.zeros((N, N)), np.zeros((N, N))
    for _ in range(70):
        x, y = r.normal(0, .38, 2)
        s = r.uniform(.012, .07) * (1.2 if r.random() < .2 else .7)
        m = step(1.15, .7, np.hypot((X - x) * r.uniform(.7, 1.3), Y - y) / s + .4 * (fbm(N, 20, seed, 2) - .5))
        a = np.maximum(a, m)
        dark = np.maximum(dark, m * r.uniform(.3, 1))
    g = fbm(N, 70, seed + 4, 4)
    halo = blur(a, 9) * 1.4
    return cell(mix(rgb(60, 50, 40) * (.7 + .5 * g)[..., None], rgb(15, 13, 12), dark), np.maximum(a * .9, halo * .5), 3 * g * (1 - a), mix(.8, .16 + .15 * g, dark), a)


def coal(seed, ash=False):
    g, f = fbm(N, 80, seed, 4), fbm(N, 6, seed + 1, 5)
    lumps = step(.60, .68, fbm(N, 46, seed + 2, 3))
    d = R + .6 * (f - .5)
    a = step(.92, .25, d) * (.35 + .9 * step(.3, .7, g + .8 * (.6 - d)))
    base = mix(rgb(92, 88, 84), rgb(142, 136, 128), g) if ash else mix(rgb(26, 24, 24), rgb(56, 50, 46), g)
    col = mix(base, rgb(74, 48, 36) if ash else rgb(20, 20, 22), lumps)
    return cell(col, a, 5 * lumps + 2.5 * g, (.92 - .1 * g) if ash else mix(.8, .42, lumps), lumps)


JOIN = 22 / 13.                                                                # pieces of a track laid JOIN half lengths apart run on: bars and sway repeat after it, the fading ends lie over each other


def tracks(seed, tyre=False, churn=False):
    """Two tracks along the picture's height, 3.5 m wide cell."""
    f, g = fbm(N, 5, seed, 5), fbm(N, 70, seed + 1, 4)
    x = X + .012 * np.sin(Y * 2 * np.pi / JOIN + seed)
    if churn:                                                                  # arcs round a point outside the cell
        ang, rad = np.arctan2(X + 1.5, Y + 1.5), np.hypot(X + 1.5, Y + 1.5)
        x, yy = (rad - 2.1) * 1.0, ang * 7
    else:
        yy = Y * 1.0
    w, c = (.10, .52) if tyre else (.17, .72)
    if churn:
        w, c = .22, .45
    lane = step(w + .05, w - .03, np.abs(np.abs(x) - c) + .05 * (f - .5))
    p = (yy * (18 if tyre else 13)) % 1
    if tyre:
        bars = step(.35, .5, np.abs(((yy * 19.5 + np.abs(np.abs(x) - c) * 14) % 1) - .5) * 2)
    else:
        bars = step(.16, .30, p) * step(1.0, .86, p) * (1 - .8 * step(.045, .02, np.abs(np.abs(x) - c)))
    ridge = step(w, w + .04, np.abs(np.abs(x) - c)) * step(w + .13, w + .05, np.abs(np.abs(x) - c))
    h = lane * (-6 + 4.5 * bars) + 5 * ridge + 2.5 * g
    wet = lane * step(.52, .70, fbm(N, 4, seed + 2, 4)) * (1 - bars)
    col = mix(mix(rgb(74, 62, 50), rgb(100, 86, 70), g), rgb(42, 34, 28), lane * (.45 + .4 * (1 - bars)))
    ends = step(1.0, .72, np.abs(Y)) if not churn else step(1.0, .7, R)
    a = np.clip(lane * .92 + ridge * .7 * (.4 + g), 0, 1) * ends * step(.12, .34, f + .12)
    return cell(col, a, h, mix(.92 - .1 * g, .22, wet), lane)


def swarf(seed):
    r = rng(seed)
    a, metal = np.zeros((N, N)), np.zeros((N, N))
    im = np.zeros((N, N))
    for _ in range(260):
        x, y = (r.normal(0, .36, 2) * N / 2 + N / 2).astype(int)
        t, s = r.uniform(0, 6.28), r.integers(3, 15)
        for k in range(s):
            q, z = int(y + k * np.sin(t + k * .12)), int(x + k * np.cos(t + k * .12))
            if 1 < q < N - 2 and 1 < z < N - 2:
                im[q:q + 2, z:z + 2] = r.uniform(.4, 1)
    a = np.clip(im * 1.2, 0, 1)
    g = fbm(N, 60, seed, 4)
    rust = step(.9, .2, R + .7 * (fbm(N, 6, seed + 1, 5) - .5))
    col = mix(mix(rgb(84, 52, 34), rgb(116, 72, 44), g), mix(rgb(120, 118, 114), rgb(176, 172, 166), g), metal + a)
    return cell(col, np.maximum(rust * .55 * (.4 + g), a), 3 * a + 2 * g, mix(.9, .34, a), a)


def paint(seed):
    b, bn = oil(seed)
    g = fbm(N, 50, seed + 9, 4)
    body = bn[..., 3]
    b[..., :3] = mix(rgb(96, 58, 44) * (.8 + .4 * g)[..., None], rgb(134, 62, 42) * (.8 + .35 * g)[..., None], body)
    b[..., 3] *= .55 + .45 * step(.35, .55, g)
    bn[..., 2] = np.clip(.55 + .25 * g, 0, 1)
    return b, bn


def mud(seed):
    f, g = fbm(N, 5, seed, 6, .6), fbm(N, 60, seed + 1, 4)
    a = step(.98, .3, R + .9 * (f - .5)) * step(.96, .5, R)                          # never as far as the rim of the cell: that drew a square
    wet = step(.56, .68, fbm(N, 4, seed + 2, 4)) * step(.8, .4, R)
    prints = step(.55, .62, fbm(N, 14, seed + 3, 3))
    return cell(mix(mix(rgb(66, 54, 42), rgb(98, 82, 64), g), rgb(36, 30, 25), wet), a * .85, 6 * f + 3 * g - 2 * prints * (1 - wet), mix(.9, .12, wet), wet)


CELLS = [oil(11), oil(12), oil(13), oil(14), drips(21), drips(22), coal(31), coal(32), tracks(41), tracks(42), tracks(43, tyre=True), tracks(44, churn=True), coal(51, True), swarf(52), paint(53), mud(54)]


def sheet(i):
    return (np.vstack([np.hstack([CELLS[r * 4 + c][i] for c in range(4)]) for r in range(4)]) * 255 + .5).clip(0, 255).astype(np.uint8)


if __name__ == "__main__":
    b, n = sheet(0), sheet(1)
    Image.fromarray(b, "RGBA").save(OUT + "T_VEL_WS_Yard_BCO.png"), Image.fromarray(n, "RGBA").save(OUT + "T_VEL_WS_Yard_NRS.png")
    ground = np.full((*b.shape[:2], 3), (92, 84, 74), float)                      # look: over yard-coloured ground, lit from the upper left
    k = b[..., 3:] / 255.
    nxy = n[..., :2] / 127.5 - 1
    lit = np.clip(.75 + .9 * (-nxy[..., :1] - nxy[..., 1:2]) * k, .3, 1.6)
    Image.fromarray(np.clip((ground * (1 - k) + b[..., :3] * k) * lit, 0, 255).astype(np.uint8)).resize((1024, 1024)).save("V:/RR_Velbert/workshop/pics/decals.jpg", quality=90)
