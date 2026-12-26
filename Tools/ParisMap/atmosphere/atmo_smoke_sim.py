"""Draws the ruin smoke without an editor, from the game camera (50 m, 58 degrees), to choose numbers before a graphics turn.  Same motion as rising() in atmo_build.py; no depth fade, no real sun.
    python atmo_smoke_sim.py   -> Saved/Paris/atmo/puff/sim.jpg: one line per recipe, 3 moments.   First line of each kind = as on the map since round 6."""
import math
import numpy as np
from PIL import Image, ImageDraw
W = "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/"
T = np.asarray(Image.open(W + "puff/puffs.tga").convert("RGB")).astype(np.float32) / 255
CELLS = [T[j * 256:(j + 1) * 256, i * 256:(i + 1) * 256] for j in (0, 1) for i in (0, 1)]
P, WIND = math.radians(58), (math.cos(math.radians(35)), math.sin(math.radians(35)))
RIGHT, UP = np.array([1., 0, 0]), np.array([0, -math.sin(P), math.cos(P)])      # looks along -y
FWD = np.array([0, -math.cos(P), -math.sin(P)])
SUN = np.array([0.4145, 0.7180, 0.5592])
N, SPAN = 480, 2600.0


def curve(c, t):
    return np.interp(t, [q[0] for q in c], [q[1] for q in c])


def draw(back, r, scale, seed, moment):
    rng, pic = np.random.default_rng(seed), back.copy()
    lost = np.zeros(pic.shape[:2], np.float32)
    n = int(60 * r["rate"])
    birth = np.arange(n) / r["rate"]
    now = 40.0 + moment
    for b in birth:
        life, size, u = rng.uniform(*r["life"]), rng.uniform(*r["size"]), rng.uniform(size=3)
        v0 = np.array([rng.uniform(-20, 20), rng.uniform(-20, 20), rng.uniform(*r["rise"])])
        lean, rot, spin, cell = rng.uniform(*r["lean"]), rng.uniform(0, 360), rng.uniform(-8, 8), rng.integers(4)
        age = now - b
        if not 0 <= age < life:
            continue
        k = 0.2
        e = (1 - math.exp(-k * age)) / k
        acc = np.array([WIND[0] * lean, WIND[1] * lean, 0])
        pos = (np.array([(u[0] - .5) * r["box"][0], (u[1] - .5) * r["box"][1], 30 + (u[2] - .5) * 40]) + v0 * e + acc / k * (age - e)) * scale
        t = age / life
        a = curve(r["alpha"], t)
        d = size * curve(r["grow"], t) * scale / SPAN * N * 5000.0 / (5000.0 + float(pos @ FWD))
        px = max(4, int(d))
        im = CELLS[cell]
        im = np.stack([np.asarray(Image.fromarray(im[..., q]).rotate(rot + spin * age, Image.BILINEAR).resize((px, px), Image.BILINEAR)) for q in (0, 1)], -1)
        cx, cy = N / 2 + pos @ RIGHT / SPAN * N, N * .55 - pos @ UP / SPAN * N
        x0, y0 = int(cx - px / 2), int(cy - px / 2)
        xa, ya, xb, yb = max(0, x0), max(0, y0), min(N, x0 + px), min(N, y0 + px)
        if xa >= xb or ya >= yb:
            continue
        s = im[ya - y0:yb - y0, xa - x0:xb - x0]
        gx, gy = np.meshgrid((np.arange(xa, xb) - cx) / (px / 2), -(np.arange(ya, yb) - cy) / (px / 2))
        lit = np.clip(.5 + .62 * (gx * (RIGHT @ SUN) + gy * (UP @ SUN)), 0, 1)
        o = np.clip(s[..., 0] * a, 0, 1)
        col = (np.array([.210, .198, .180]) * curve(r["tone"], t))[None, None] * (.62 + .68 * lit)[..., None] * (1 - .26 * s[..., 1])[..., None]
        part = pic[ya:yb, xa:xb]
        part[:] = part * (1 - o[..., None]) + col * o[..., None]
        z = lost[ya:yb, xa:xb]
        z[:] = 1 - (1 - z) * (1 - o)
    return pic, lost


def old(alpha):
    return [(0, 0), (.12, alpha * .36), (.3, alpha * .7), (.7, alpha * .3), (1, 0)]


def grow(g):
    return [(0, 1), (.3, 1 + (g - 1) * .5), (1, g)]


TONE = [(0, .90), (.3, .94), (1, 1.05)]
R = {
    "Heavy round 6": dict(rate=2.8, life=(10, 14), size=(340, 490), rise=(180, 260), lean=(32, 46), alpha=old(3.0), grow=grow(3.6), box=(320, 320), tone=TONE),
    "Heavy live": dict(rate=1.7, life=(9, 13), size=(220, 600), rise=(120, 250), lean=(40, 60), alpha=[(0, 0), (.1, .91), (.3, 1.3), (.65, .65), (1, 0)], grow=grow(2.7), box=(1050, 600), tone=TONE),
    "Heavy D": dict(rate=2.5, life=(9, 13), size=(150, 480), rise=(120, 250), lean=(40, 60), alpha=[(0, 0), (.1, 1.4), (.3, 2.0), (.65, 1.0), (1, 0)], grow=grow(2.7), box=(780, 420), tone=TONE),
    "Wisp round 6": dict(rate=1.8, life=(8, 11), size=(210, 320), rise=(100, 150), lean=(24, 34), alpha=old(4.4), grow=grow(3.3), box=(150, 150), tone=TONE),
    "Wisp live": dict(rate=1.4, life=(7, 10), size=(160, 380), rise=(85, 145), lean=(28, 42), alpha=[(0, 0), (.1, .77), (.3, 1.1), (.65, .55), (1, 0)], grow=grow(3.1), box=(340, 200), tone=TONE),
    "Wisp B": dict(rate=1.8, life=(7, 10), size=(150, 310), rise=(85, 145), lean=(28, 42), alpha=[(0, 0), (.1, 1.5), (.3, 2.5), (.65, 1.0), (1, 0)], grow=grow(3.1), box=(210, 120), tone=TONE),
}
if __name__ == "__main__":
    g = Image.open(W + "new/FogEdge_open.png").convert("RGB").crop((560, 640, 860, 940)).resize((N, N), Image.LANCZOS)
    back = (np.asarray(g).astype(np.float32) / 255) ** 2.2
    lines = []
    for name, r in R.items():
        row, hide = [], []
        for m in (0, 5, 10):
            pic, lost = draw(back, r, 1.1, 7, m)
            hide.append((lost.max(), np.percentile(lost[lost > .05], 90), (lost > .75).sum() * (SPAN / N / 100) ** 2, (lost > .25).sum() * (SPAN / N / 100) ** 2))
            row.append(pic)
        print("%-10s hides at most %.2f, thickest tenth %.2f, hides >75%%: %4.0f m2, >25%%: %4.0f m2" % (name, *np.mean(hide, 0)))
        im = Image.fromarray((np.clip(np.hstack(row) * 1.55, 0, 1) ** (1 / 2.2) * 255).astype(np.uint8))
        ImageDraw.Draw(im).text((8, 6), name, fill=(255, 255, 0))
        lines.append(np.asarray(im))
    k = len(lines) // 2
    Image.fromarray(np.hstack([np.vstack(lines[:k]), np.vstack(lines[k:])])).save(W + "puff/sim.jpg", quality=88)
