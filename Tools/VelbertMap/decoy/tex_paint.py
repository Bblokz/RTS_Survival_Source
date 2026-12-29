"""T_VEL_Decoy_Paint (2048): scene painting on canvas, with light behind it (ORM alpha = glow). PAINT = pixel boxes (x, y, w, h) that decoy_kit.py maps to."""
import sys
from PIL import ImageDraw, ImageFont
from texlib import *

N, MM = 2048, 2.5
PAINT = {"glaze": (0, 0, 2048, 288), "lantern": (0, 288, 2048, 176), "cornice": (0, 464, 2048, 144), "plates": (0, 608, 2048, 288), "pipes": (0, 896, 2048, 128),
         "arch": (0, 1024, 420, 640), "grid": (420, 1024, 420, 640), "gate": (840, 1024, 640, 640), "furnace": (1480, 1024, 568, 640),
         "sign1": (0, 1664, 1024, 144), "sign2": (1024, 1664, 1024, 144), "sign3": (0, 1808, 1024, 144), "stencil": (1024, 1808, 512, 144), "num": (1536, 1808, 512, 144),
         "plain": (0, 1952, 2048, 96)}
FONT = "C:/Windows/Fonts/bahnschrift.ttf"
BRICK, IRON, AMBER = rgb(0.42, 0.205, 0.145), rgb(0.085, 0.085, 0.09), rgb(0.66, 0.455, 0.215)


def draw(w, h, fn, k=2, soft=0.8):
    im = Image.new("L", (w * k, h * k), 0)
    fn(ImageDraw.Draw(im), k)
    return blur(np.asarray(im.resize((w, h), Image.LANCZOS), np.float32) / 255, soft)


class Panel(Sheet):
    def __init__(self, name, seed, ground=(0.50, 0.45, 0.365)):
        _x, _y, self.w, self.hh = PAINT[name]
        super().__init__(self.hh, self.w, MM)
        self.seed = seed
        self.r[:] = 0.92
        self.brush, self.brush_v = self.noise(seed, 1.2, sx=0.12, sy=2.2), self.noise(seed + 1, 1.2, sx=2.2, sy=0.12)
        self.cloud = self.noise(seed + 2, 2.4)
        self.wob = [self.noise(seed + 3, 2.6, hi=60) * 1.8, self.noise(seed + 4, 2.6, hi=60) * 1.8]
        self.c[:] = rgb(*ground) * (1 + 0.07 * self.cloud)[..., None]

    def grid(self):
        return np.mgrid[0:self.hh, 0:self.w].astype(np.float32)

    def cut(self, fn, soft=0.8):
        """A hand-drawn shape: the drawing, with an unsteady edge."""
        return warp(draw(self.w, self.hh, fn, soft=soft), *self.wob)

    def boxes(self, items, soft=0.8):
        return self.cut(lambda d, k: [d.rectangle([v * k for v in b], fill=255) for b in items], soft)

    def coat(self, m, colour, rough=0.8, worn=1.7, up=0.3, vertical=False):
        b = self.brush_v if vertical else self.brush
        keep = 1 - ramp(self.noise(self.seed + 20, 2.0) + 0.45 * b, worn, worn + 0.6)
        self.lay(m * keep, np.asarray(colour) * (1 + 0.10 * b + 0.07 * self.cloud)[..., None], rough, None, up=up)

    def age(self, amount=1.0):
        a = self.noise(self.seed + 30, 2.0, sx=1.0, sy=0.16, lo=3, hi=30)
        crest = blur(np.exp(-np.abs(a) * 1.9), 2)
        self.relief(crest, 0.15 * amount)
        self.relief(self.noise(self.seed + 31, 2.4, lo=2, hi=14), 0.08 * amount)
        y, x = self.grid()
        self.h += 0.12 * np.sin(x * np.pi / 2) * np.sin(y * np.pi / 2)
        wear = ramp((crest - crest.mean()) * 1.6 + 0.3 * self.noise(self.seed + 32, 0.9), 0.75, 1.2)
        self.c = mix(self.c, rgb(0.55, 0.50, 0.41), wear * 0.6)
        run = ramp(self.noise(self.seed + 33, 1.7, sx=2.2, sy=0.05), 0.5, 2.4)
        self.c = mix(self.c, rgb(0.17, 0.14, 0.115), run * 0.5)
        tide = self.noise(self.seed + 34, 2.8)
        self.c = mix(self.c, rgb(0.20, 0.165, 0.13), np.exp(-np.abs(tide - 0.8) * 24) * 0.5)
        self.g *= 1 - 0.55 * run
        return self


def panes(p, m, seed, cols, rows, box, hot):
    """Glass: yellow distemper on thin cloth, a lamp hangs behind it. Every pane its own tone; some painted dead."""
    y, x = p.grid()
    x0, y0, x1, y1 = box
    i, j = np.clip(((x - x0) / (x1 - x0) * cols).astype(int), 0, cols - 1), np.clip(((y - y0) / (y1 - y0) * rows).astype(int), 0, rows - 1)
    rng = np.random.default_rng(seed)
    tone = rng.uniform(0.62, 1.12, (rows, cols)).astype(np.float32)[j, i]
    dead = (rng.random((rows, cols)) < 0.13)[j, i].astype(np.float32)
    p.coat(m, AMBER, 0.55, worn=2.4)
    p.c = mix(p.c, p.c * (0.6 + 0.5 * tone)[..., None], m)
    p.lay(m * dead, rgb(0.115, 0.135, 0.15) * (1 + 0.2 * p.brush)[..., None], 0.45)
    spot = np.minimum(sum(np.exp(-(((x - hx) / r) ** 2 + ((y - hy) / (r * 1.1)) ** 2)) for hx, hy, r in hot), 1.1)
    p.g = np.maximum(p.g, m * (1 - 0.93 * dead) * np.clip(0.17 * tone + 0.80 * spot ** 1.5 * (0.75 + 0.25 * tone), 0, 1) * (1 + 0.10 * p.brush))
    p.c = mix(p.c, rgb(0.80, 0.62, 0.36), m * (1 - dead) * np.minimum(spot, 1) * 0.5)


def shadow_of_frame(p, lines):
    """The real poles behind the cloth show as dim bars in the glow."""
    y, x = p.grid()
    for ax, ay, bx, by, r in lines:
        d = np.abs((x - ax) * (by - ay) - (y - ay) * (bx - ax)) / np.hypot(bx - ax, by - ay)
        p.g *= 1 - 0.72 * np.exp(-(d / r) ** 4)


def window(name, seed, arched):
    p = Panel(name, seed)
    w, h, m, top = p.w, p.hh, 46, 40

    def opening(d, k, g=0):
        a, b, c, e = (m + g) * k, (top + g) * k, (w - m - g) * k, (h - 70 - g) * k
        if arched:
            d.pieslice([a, b, c, b + (c - a)], 180, 360, fill=255)
            d.rectangle([a, b + (c - a) / 2, c, e], fill=255)
        else:
            d.rectangle([a, b, c, e], fill=255)
    y, x = p.grid()
    course = np.floor(y / 40).astype(int)
    xs = (x + 60 * (course % 2)) / 120
    ey, ex = 0.5 - np.abs((y / 40) % 1 - 0.5), 0.5 - np.abs(xs % 1 - 0.5)
    p.coat(np.ones(p.shape, np.float32), rgb(0.53, 0.49, 0.41), 0.93)
    tone = np.random.default_rng(seed).uniform(0.8, 1.15, (60, 30)).astype(np.float32)[course, xs.astype(int)]
    p.coat(ramp(np.minimum(ey * 40, ex * 120), 2.2, 4.2), BRICK * tone[..., None], 0.85, worn=1.4)
    p.coat(p.cut(lambda d, k: opening(d, k, -20)), rgb(0.50, 0.44, 0.35), 0.88, worn=2.2)              # sandstone surround
    inner = p.cut(lambda d, k: opening(d, k))
    reveal = np.clip(inner - np.roll(inner, (16, 12), (0, 1)), 0, 1)
    p.lay(inner, IRON, 0.7)
    cols, rows = (5, 9) if arched else (4, 8)
    x0, y0, x1, y1 = m + 8, top + 8, w - m - 8, h - 78

    def bars(d, k):
        opening(d, k, 8)
        for i in range(1, cols):
            c, t = (x0 + (x1 - x0) * i / cols) * k, (7 if i == cols // 2 else 4) * k
            d.rectangle([c - t, 0, c + t, h * k], fill=0)
        for j in range(1, rows):
            c, t = (y0 + (y1 - y0) * j / rows) * k, (9 if j == rows // 2 else 4) * k
            d.rectangle([0, c - t, w * k, c + t], fill=0)
    panes(p, p.cut(bars), seed + 7, cols, rows, (x0, y0, x1, y1), [(w * 0.42, h * 0.40, 105)] if arched else [(w * 0.58, h * 0.55, 95)])
    shadow_of_frame(p, [(w * 0.1, h * 0.75, w * 0.95, h * 0.68, 13), (w * 0.78, 0, w * 0.72, h, 10)])
    p.lay(reveal * 0.6, IRON)                                                  # painted reveal shadow
    p.g *= 1 - reveal * 0.7
    sill = p.boxes([(m - 26, h - 70, w - m + 26, h - 42)])
    p.coat(sill, rgb(0.60, 0.54, 0.44), 0.85)
    p.lay(np.roll(sill, 14, 0) * (1 - sill) * 0.65, rgb(0.13, 0.09, 0.075))
    p.c = mix(p.c, rgb(0.10, 0.085, 0.08), np.exp(-(((x - w * 0.5) / (w * 0.36)) ** 2)) * ramp(top + 60 - y, -30, 70) * 0.55)
    return p.age()


def strip_glass(name, seed, step, bar, rows):
    """Long band of roof glass; tiles in u."""
    p = Panel(name, seed)
    w, h = p.w, p.hh
    n = w // step
    p.coat(np.ones(p.shape, np.float32), rgb(0.27, 0.29, 0.28), 0.7, worn=1.5)
    cell = (h - 36) / rows
    glass = p.boxes([(i * step + bar, 18 + j * cell + bar * 0.7, (i + 1) * step - bar, 18 + (j + 1) * cell - bar * 0.7) for i in range(n) for j in range(rows)])
    rng = np.random.default_rng(seed)
    hot = [(rng.uniform(0.2, 0.8) * 256 + 256 * i, h * rng.uniform(0.35, 0.65), rng.uniform(70, 125)) for i in range(8)]
    panes(p, glass, seed + 5, n, rows, (0, 18, w, h - 18), [(x + o, y, r) for x, y, r in hot for o in (-w, 0, w)])
    shadow_of_frame(p, [(x, 0, x + 30, h, 11) for x in range(90, w, 512)] + [(0, h * 0.62, w, h * 0.62, 8)])
    p.lay(p.boxes([(0, 0, w, 11), (0, h - 11, w, h)]), rgb(0.40, 0.30, 0.215), 0.8)
    return p.age(1.1)


def cornice(name, seed):
    p = Panel(name, seed)
    w, r = p.w, range(32)
    p.coat(np.ones(p.shape, np.float32), BRICK * 0.95, 0.85, worn=1.5)
    p.coat(p.boxes([(0, 0, w, 26)]), rgb(0.60, 0.54, 0.43))
    p.lay(p.boxes([(0, 26, w, 42)], 2) * 0.8, rgb(0.10, 0.065, 0.055))
    dent = p.boxes([(i * 64 + 8, 44, i * 64 + 40, 92) for i in r])
    p.lay(np.roll(dent, (14, 16), (0, 1)) * 0.75, rgb(0.12, 0.07, 0.06))
    p.coat(dent, rgb(0.565, 0.345, 0.24))
    p.coat(p.boxes([(0, 118, w, 130)]), rgb(0.55, 0.49, 0.39))
    return p.age()


def plates(name, seed):
    """Riveted plates for a gasometer that has none: painted rivets, painted highlights, painted rust."""
    p = Panel(name, seed)
    w, h = p.w, p.hh
    _y, x = p.grid()
    p.coat(np.ones(p.shape, np.float32), rgb(0.275, 0.29, 0.285), 0.62, worn=1.35, vertical=True)
    p.c *= np.random.default_rng(seed).uniform(0.74, 1.25, 8).astype(np.float32)[(x // 256).astype(int)][..., None]
    p.lay(p.boxes([(i * 256, 0, i * 256 + 7, h) for i in range(8)] + [(0, 140, w, 147)]), rgb(0.065, 0.062, 0.06))
    p.lay(p.boxes([(i * 256 + 9, 0, i * 256 + 13, h) for i in range(8)] + [(0, 149, w, 153)]) * 0.8, rgb(0.58, 0.58, 0.55))
    spots = [((i * 256 + off) % w, 12 + j * 24) for i in range(8) for off in (-14, 26) for j in range(12)] + [(i * 24.1, off) for i in range(85) for off in (124, 164)]

    def rivets(dx, dy, r):
        return p.cut(lambda d, k: [d.ellipse([(x + dx - r) * k, (y + dy - r) * k, (x + dx + r) * k, (y + dy + r) * k], fill=255) for x, y in spots])
    p.lay(rivets(3, 4, 6) * 0.85, rgb(0.055, 0.052, 0.05))
    p.lay(rivets(0, 0, 5), rgb(0.40, 0.41, 0.395))
    p.lay(rivets(-1.5, -1.5, 2.2), rgb(0.72, 0.71, 0.66))
    p.coat(ramp(p.noise(seed + 9, 2.0, sx=1.4, sy=0.3), 0.8, 1.7) * 0.85, rgb(0.37, 0.205, 0.115), 0.9, vertical=True)
    return p.age(0.9)


def pipes(name, seed):
    p = Panel(name, seed)
    w, h = p.w, p.hh
    y = p.grid()[0] + p.wob[1]
    p.coat(np.ones(p.shape, np.float32), BRICK * 0.6, 0.85)
    for y0, y1, col in ((8, 74, rgb(0.30, 0.31, 0.30)), (84, 120, rgb(0.40, 0.235, 0.15))):
        t = (y - y0) / (y1 - y0)
        on = ramp(t, 0, 0.03) * (1 - ramp(t, 0.97, 1))
        light = 0.35 + 1.05 * np.exp(-((t - 0.27) / 0.2) ** 2) + 0.18 * ramp(t, 0.85, 1)
        p.lay(on, col * (light * (1 + 0.1 * p.brush))[..., None], 0.7)
        p.lay(on * p.boxes([(i * 256 + 90, 0, i * 256 + 104, h) for i in range(8)]), col * (light * 1.35)[..., None], 0.7)
        p.lay(on * p.boxes([(i * 256 + 104, 0, i * 256 + 110, h) for i in range(8)]) * 0.8, rgb(0.05, 0.045, 0.04))
    return p.age(0.8)


def gate(name, seed):
    p = Panel(name, seed)
    w, h = p.w, p.hh
    y, x = p.grid()
    p.coat(np.ones(p.shape, np.float32), BRICK * 0.9, 0.85, worn=1.5)
    p.coat(p.boxes([(24, 30, w - 24, h)]), rgb(0.51, 0.45, 0.36))
    door = p.boxes([(52, 62, w - 52, h - 8)])
    p.coat(door, rgb(0.205, 0.25, 0.215), 0.7, worn=1.5, vertical=True)
    p.lay(door * p.boxes([(52 + i * 38, 0, 55 + i * 38, h) for i in range(15)]) * 0.8, rgb(0.06, 0.065, 0.06))
    p.coat(door * p.boxes([(52, v, w - 52, v + 24) for v in (84, 330, 590)]), rgb(0.285, 0.335, 0.285), 0.7)
    p.coat(door * p.cut(lambda d, k: [d.line([v * k for v in l], fill=255, width=22 * k) for l in ((60, 590, w / 2 - 8, 350), (w / 2 + 8, 590, w - 60, 350))]), rgb(0.285, 0.335, 0.285), 0.7)
    slit = p.cut(lambda d, k: d.polygon([v * k for v in (w / 2 - 5, 62, w / 2 + 5, 62, w / 2 + 34, h - 8, w / 2 - 22, h - 8)], fill=255), 1.2)
    p.lay(slit, rgb(0.95, 0.55, 0.18), 0.6)                                     # the gate "stands ajar": light painted in, a lamp behind it
    p.g = np.maximum(p.g, slit * 0.95)
    p.lay(door * (1 - slit) * np.exp(-((x - w / 2) / 60) ** 2) * ramp(y, 60, h) * 0.45, rgb(0.62, 0.36, 0.14))
    p.lay(p.boxes([(a, v, a + 68, v + 12) for a in (60, w - 128) for v in (120, 520)]), rgb(0.33, 0.20, 0.13))
    p.lay(p.boxes([(52, 62, w - 52, 84)], 3) * 0.7, rgb(0.04, 0.035, 0.035))
    return p.age()


def furnace(name, seed):
    """Open bay with a painted furnace mouth: what the pilot should think he sees."""
    p = Panel(name, seed)
    w, h = p.w, p.hh
    y, x = p.grid()
    p.coat(np.ones(p.shape, np.float32), BRICK * 0.75, 0.85, worn=1.6)
    bay = p.boxes([(36, 40, w - 36, h - 10)])
    p.lay(bay, rgb(0.085, 0.066, 0.056) * (1 + 0.2 * p.brush)[..., None], 0.8)
    d2 = np.hypot((x - w * 0.5) / 1.1, y - h * 0.66)
    p.lay(bay * np.exp(-(d2 / 190) ** 2) * 0.8, rgb(0.50, 0.20, 0.075))
    a, b, c = w / 2 - 110, h * 0.45, w / 2 + 110
    mouth = p.cut(lambda d, k: [d.pieslice([a * k, b * k, c * k, (b + 220) * k], 180, 360, fill=255), d.rectangle([a * k, (b + 110) * k, c * k, (h - 90) * k], fill=255)], 2)
    p.lay(mouth, rgb(1.0, 0.62, 0.22), 0.6)
    p.lay(mouth * np.exp(-(((x - w / 2) / 60) ** 2 + ((y - h * 0.74) / 80) ** 2)), rgb(1.0, 0.86, 0.52))
    p.g = np.maximum(p.g, np.clip(bay * np.exp(-(d2 / 150) ** 2) * 0.35 + mouth * (0.75 + 0.25 * p.cloud), 0, 1))
    p.coat(p.boxes([(w / 2 - 150, h * 0.40, w / 2 - 118, h - 40), (w / 2 + 118, h * 0.40, w / 2 + 150, h - 40), (w / 2 - 170, h * 0.37, w / 2 + 170, h * 0.42)]), rgb(0.24, 0.225, 0.21), 0.7)
    beam = p.boxes([(40, 200, w - 40, 216)])
    p.lay(np.maximum(beam, p.cut(lambda d, k: [d.line([v * k for v in l], fill=255, width=14 * k) for l in ((70, 60, 180, 210), (w - 70, 60, w - 180, 210))])), rgb(0.20, 0.13, 0.095))
    p.g *= 1 - 0.8 * beam
    return p.age()


def text(name, seed, words, size, ink, board=None, stencil=False):
    p = Panel(name, seed, board or (0.50, 0.45, 0.365))
    w, h = p.w, p.hh
    if board:
        p.coat(np.ones(p.shape, np.float32), rgb(*board), 0.75, worn=1.5)
        p.lay(p.cut(lambda d, k: d.rectangle([6 * k, 6 * k, (w - 6) * k, (h - 6) * k], outline=255, width=5 * k)), rgb(*ink))

    def write(d, k):
        lines = words.split("\n")
        for i, t in enumerate(lines):
            f = ImageFont.truetype(FONT, size * k)
            b = d.textbbox((0, 0), t, font=f)
            d.text(((w * k - b[2] - b[0]) / 2, h * k * (i + 0.5) / len(lines) - (b[3] + b[1]) / 2), t, font=f, fill=255)
        for v in range(0, w if stencil else 0, 43):
            d.rectangle([v * k, 0, (v + 4) * k, h * k], fill=0)
    m = p.cut(write)
    if board:
        p.lay(np.roll(m, (4, 4), (0, 1)) * 0.5, rgb(0.08, 0.06, 0.05))
    p.coat(m, rgb(*ink), 0.75, worn=1.15)
    return p.age(0.8)


def paint():
    s = Sheet(N, N, MM)
    parts = {"glaze": strip_glass("glaze", 2000, 64, 5, 3), "lantern": strip_glass("lantern", 2050, 128, 7, 1), "cornice": cornice("cornice", 2100), "plates": plates("plates", 2150),
             "pipes": pipes("pipes", 2200), "arch": window("arch", 2250, True), "grid": window("grid", 2300, False), "gate": gate("gate", 2350), "furnace": furnace("furnace", 2400),
             "sign1": text("sign1", 2450, "WALZWERK  II", 104, (0.70, 0.65, 0.53), (0.155, 0.175, 0.185)),
             "sign2": text("sign2", 2500, "GIESSEREI", 104, (0.12, 0.11, 0.105), (0.60, 0.55, 0.44)),
             "sign3": text("sign3", 2550, "HAMMERWERK", 104, (0.66, 0.60, 0.48), (0.33, 0.145, 0.105)),
             "stencil": text("stencil", 2600, "NICHT ANLEHNEN\nLEINWAND!", 48, (0.09, 0.08, 0.075), None, True), "num": text("num", 2650, "1  2  3  4", 112, (0.63, 0.58, 0.47), None, True),
             "plain": Panel("plain", 2700, (0.53, 0.475, 0.37)).age(1.0)}
    for name, p in parts.items():
        s.put(p, PAINT[name][1], PAINT[name][0])
    s.finish("T_VEL_Decoy_Paint", relief=1.3, ao_mm=5, ao_scale=(3, 10, 24), size_orm=2048)


if __name__ == "__main__":
    paint()
    lit("T_VEL_Decoy_Paint", "V:/RR_Velbert/decoy/pics/tex_paint.jpg", scale=0.5)
