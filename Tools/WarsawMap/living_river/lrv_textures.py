"""T_WAR_LRV_Atlas (2048, 4 x 4 cells of 512, alpha = cut-out of torn cloth) and T_WAR_LRV_Reed_BC / _N (1024, plant cards).
    python lrv_textures.py    ->  Saved/Warsaw/living_river/textures/
Pillow + numpy. The Harvest banner takes its frame from the project's own poster of the Director of Harvest. The mesh generator reads CELLS."""
import math

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/living_river/textures/"
POSTER = "D:/Blender/BlenderProjects/BlenderTanks/UI/PropagandaPosters/DirectoriatePosters/DirectorOfHarvest/T_Propaganda_DirectorOfHarvest.png"
N = 512
# banner covers two cells, one above the other
CELLS = ["rust", "steel", "planks", "timber",
         "tarp", "stripe", "gauge", "banner",
         "buoy", "signal", "brick", "banner2",
         "icon", "swatch", "grain", "wagon"]
SWATCHES = {"soot": (30, 28, 27), "rope": (104, 90, 68), "iron": (66, 62, 58), "tar": (17, 17, 19),
            "white": (182, 176, 162), "red": (124, 36, 30), "blue": (52, 78, 118), "yellow": (178, 142, 54),
            "copper": (96, 128, 108), "brass": (128, 98, 46), "rubber": (38, 37, 36), "chaff": (196, 168, 104),
            "flower": (168, 70, 84), "green": (52, 66, 50), "glassred": (150, 34, 26), "bone": (150, 138, 116)}


def noise(scale, seed, octaves=5, size=N):
    rng = np.random.default_rng(seed)
    total, amp, norm = np.zeros((size, size)), 1.0, 0.0
    for o in range(octaves):
        k = min(max(2, int(size / scale * 2 ** o)), size)
        img = Image.fromarray((rng.random((k, k)) * 255).astype("uint8")).resize((size, size), Image.BICUBIC)
        total += amp * np.asarray(img) / 255.0
        norm += amp
        amp *= 0.55
    return total / norm


def fill(rgb):
    return np.ones((N, N, 3)) * np.array(rgb, float)


def mix(a, b, m):
    return a * (1 - m[..., None]) + np.array(b, float) * m[..., None]


def ramp(x, lo, hi):
    return np.clip((x - lo) / (hi - lo), 0, 1)


def streaks(seed, rows=3, cols=N):
    return np.asarray(Image.fromarray((np.random.default_rng(seed).random((rows, cols)) * 255).astype("uint8")).resize((N, N), Image.BICUBIC)) / 255.0


def weather(c, seed, dust=0.35, streak=0.35, grain=0.10):
    """Soot running down, pale river dust, fine grain: all of this has stood outside since 1944."""
    c = c * (0.74 + 0.52 * noise(180, seed)[..., None])
    c = mix(c, (36, 33, 30), streak * ramp(streaks(seed + 1) * noise(120, seed + 2), 0.28, 0.6))
    c = mix(c, (142, 128, 106), dust * ramp(noise(100, seed + 3), 0.5, 0.75))
    return c * (1 - grain / 2 + grain * np.random.default_rng(seed + 4).random((N, N, 1)))


def rusted(base, seed, amount, dust=0.25):
    r = ramp(noise(92, seed), 1 - amount, 1 - amount + 0.10)
    edge = ramp(noise(92, seed), 1 - amount - 0.03, 1 - amount) * (1 - r)
    c = mix(fill(base), (150, 130, 104), edge * 0.5)
    c = mix(c, (98, 56, 32), r)
    c = mix(c, (54, 33, 25), ramp(noise(40, seed + 9), 0.5, 0.66) * r)
    return weather(c, seed + 20, dust)


def boards(light, dark, count, seed, gap=0.05, nails=True):
    """Boards run along V (down the cell), side by side along U."""
    x = np.arange(N) / N * count
    index = np.floor(x).astype(int)
    rng = np.random.default_rng(seed)
    tone = rng.uniform(0.78, 1.18, count + 1)[index][None, :, None]
    g = np.asarray(Image.fromarray((rng.random((6, N)) * 255).astype("uint8")).resize((N, N), Image.BICUBIC)) / 255.0
    c = mix(fill(light), dark, np.clip(g * 1.1 - 0.1, 0, 1)) * tone
    c = weather(c, seed + 30, 0.3, 0.25)
    f = x % 1.0
    c = c * (1 - 0.72 * ((f < gap) | (f > 1 - gap)))[None, :, None]
    if nails:
        img = Image.fromarray(np.clip(c, 0, 255).astype("uint8"))
        d = ImageDraw.Draw(img)
        for k in range(count):
            for y in (30, 250, 470):
                for s in (0.28, 0.72):
                    px = (k + s) * N / count
                    d.ellipse((px - 3, y - 3, px + 3, y + 3), fill=(44, 34, 28))
        c = np.asarray(img).astype(float)
    return c


def torn(seed, hem=0.10, holes=0.0, sides=0.0):
    """1 = cloth. V runs down the image: the hem is at the bottom."""
    y = (np.arange(N) / N)[:, None].repeat(N, 1)
    x = (np.arange(N) / N)[None, :].repeat(N, 0)
    e = streaks(seed, 1, 40)
    a = (y < 1 - hem * (0.15 + 1.6 * e ** 2)).astype(float)
    if sides:
        e2 = np.asarray(Image.fromarray((np.random.default_rng(seed + 5).random((30, 1)) * 255).astype("uint8")).resize((N, N), Image.BILINEAR)) / 255.0
        a *= (x < 1 - sides * (0.1 + 1.7 * e2 ** 2))
    if holes:
        a *= noise(100, seed + 7) < 1 - holes
    return a


def font(size, name="arialbd.ttf"):
    return ImageFont.truetype("C:/Windows/Fonts/" + name, size)


def drawn(c, fn):
    img = Image.fromarray(np.clip(c, 0, 255).astype("uint8"))
    fn(ImageDraw.Draw(img))
    return np.asarray(img).astype(float)


def art_gauge(d):
    """Vistula water gauge: enamel board, black decimetre marks in E shape, numbers in metres. The cell is one metre stack of 5 m."""
    for k in range(50):
        y = 512 - (k + 1) * 10.24
        if k % 2 == 0:
            d.rectangle((40, y, 190 if k % 10 else 300, y + 10.24), fill=(28, 27, 27))
    for k in range(5):
        d.rectangle((40, 512 - (k * 102.4 + 51.2), 74, 512 - k * 102.4), fill=(28, 27, 27))
        d.text((390, 512 - (k + 1) * 102.4 + 46), str(k + 1), font=font(98, "ariblk.ttf"), fill=(134, 34, 28) if k == 4 else (28, 27, 27), anchor="mm")


def art_icon(d):
    """Niche of a courtyard shrine: a figure in blue with a pale veil and a gold ring, in a dark niche with a painted arch."""
    d.rectangle((0, 0, 511, 511), fill=(116, 104, 84))
    d.pieslice((60, 20, 452, 412), 180, 360, fill=(38, 46, 62)); d.rectangle((60, 214, 452, 500), fill=(38, 46, 62))
    for k in range(12):
        a = math.radians(180 + 15 * k)
        d.line((256 + 86 * math.cos(a), 160 + 86 * math.sin(a), 256 + 118 * math.cos(a), 160 + 118 * math.sin(a)), fill=(168, 134, 62), width=7)
    d.ellipse((182, 86, 330, 234), outline=(176, 140, 62), width=10)
    d.polygon([(256, 96), (330, 200), (370, 500), (142, 500), (182, 200)], fill=(58, 88, 134))
    d.polygon([(256, 176), (300, 250), (318, 500), (194, 500), (212, 250)], fill=(176, 166, 146))
    d.ellipse((224, 124, 288, 200), fill=(176, 146, 120))
    d.pieslice((204, 96, 308, 210), 180, 360, fill=(70, 102, 146))
    for x, y, c in ((92, 470, (168, 60, 70)), (124, 482, (186, 170, 150)), (156, 474, (176, 140, 60)), (360, 476, (168, 60, 70)), (392, 484, (176, 140, 60)), (424, 470, (186, 170, 150))):
        d.ellipse((x - 18, y - 18, x + 18, y + 18), fill=c)


def banner():
    """512 x 1024: the Harvest shield as an ochre and white stencil on grey-green sacking, like the flags of Pockets (harvest_flag() there).
    Never a red field with a dark emblem on this map: from the player's camera that could be taken for another banner."""
    h = 2 * N
    e = np.asarray(Image.open(POSTER).convert("RGB").crop((470, 105, 1070, 915)), float) / 255
    eh, ew = e.shape[:2]
    shards = Image.new("L", (ew, eh), 0)                    # the crystals as pointed, two-faced shards with gaps
    pen = ImageDraw.Draw(shards)
    for lean, length, half in ((-62, 215, 26), (62, 215, 26), (-41, 300, 33), (41, 300, 33), (-20, 395, 40), (20, 395, 40), (0, 520, 50)):
        t = math.radians(lean)

        def at(u, v, t=t):
            return 300 + math.sin(t) * u + math.cos(t) * v, 650 - math.cos(t) * u + math.sin(t) * v
        pen.polygon([at(20, -half - 13), at(length - half * 1.5, -half - 13), at(length + 24, 0), at(length - half * 1.5, half + 13), at(20, half + 13)], fill=0)
        for d in (-1, 1):
            pen.polygon([at(60, 5 * d), at(60, half * 0.75 * d), at(length - half * 1.7, half * d), at(length, 5 * d)], fill=255 if d < 0 else 175)
    r, g, b = e[..., 0], e[..., 1], e[..., 2]
    hole = Image.new("L", (ew, eh), 0)                      # inside the frame nothing of the painting is left
    ImageDraw.Draw(hole).polygon([(195, 75), (405, 75), (510, 225), (510, 500), (300, 700), (90, 500), (90, 225)], fill=255)
    frame = (g > 0.24) & (r > 1.15 * b) & (g > 0.42 * r) & (np.asarray(hole) == 0)
    worn = 1 - 0.55 * ramp(noise(22, 306, 4, h)[:, :N], 0.60, 0.78)                      # paint that did not take everywhere

    def stencil(mask):
        big = Image.new("L", (N, h), 0)
        big.paste(Image.fromarray(mask.astype(np.uint8)).filter(ImageFilter.MedianFilter(5)).resize((500, 675), Image.LANCZOS), (6, 145))
        return (np.asarray(big, float) / 255 * worn)[..., None]
    yy, xx = np.mgrid[0:h, 0:N]
    c = np.ones((h, N, 3)) * np.array((60, 65, 51), float)
    c *= (0.92 + 0.08 * np.sin(xx * 0.9) + 0.08 * np.sin(yy * 0.9))[..., None]           # sacking
    c[(yy < 60) | (yy > h - 130)] *= 0.72
    line = ((abs(yy - 72) < 5) | (abs(yy - (h - 142)) < 5)).astype(float) * worn
    c = mix(c, (190, 134, 40), line)
    f, k = stencil(frame * 255.0), stencil(np.asarray(shards, float))
    c = c * (1 - f) + np.array((204, 143, 41.0)) * f
    c = c * (1 - k) + np.array((237, 230, 204.0)) * k
    c = c * (0.74 + 0.45 * noise(200, 301, 5, h)[:, :N][..., None])
    folds = np.asarray(Image.fromarray((np.random.default_rng(302).random((3, 14)) * 255).astype("uint8")).resize((N, h), Image.BICUBIC)) / 255.0
    c = c * (0.80 + 0.34 * folds[..., None])
    y = (np.arange(h) / h)[:, None].repeat(N, 1)
    e = np.asarray(Image.fromarray((np.random.default_rng(304).random((1, 26)) * 255).astype("uint8")).resize((N, h), Image.BILINEAR)) / 255.0
    a = (y < 1 - 0.09 * (0.1 + 1.6 * e ** 2)) * (noise(120, 305, 5, h)[:, :N] < 0.70)
    return np.dstack([np.clip(c, 0, 255), a * 255.0])


def cell(name):
    a = np.ones((N, N))
    if name == "rust":
        c = rusted((82, 66, 54), 11, 0.55)
    elif name == "steel":       # river-fleet grey
        c = rusted((104, 112, 110), 21, 0.40)
    elif name == "planks":
        c = boards((132, 118, 98), (74, 62, 50), 5, 31)
    elif name == "timber":
        c = boards((104, 88, 70), (50, 42, 35), 2, 41, 0.02, False)
    elif name == "tarp":
        c = weather(fill((92, 90, 68)), 51, 0.45, 0.5)
        c = drawn(c, lambda d: [d.line((0, y, N, y), fill=(66, 64, 50), width=5) for y in (128, 256, 384)])
        a = torn(52, 0.10, 0.27, 0.0)
    elif name == "stripe":      # bathing cabin boards, every second one was blue
        c = boards((172, 164, 144), (134, 126, 110), 8, 61, 0.03, False)
        x = (np.arange(N) / N * 8).astype(int) % 2
        blue = boards((58, 92, 126), (44, 66, 92), 8, 63, 0.03, False)
        c = np.where(x[None, :, None] == 1, blue, c)
        c = mix(c, (112, 100, 84), ramp(noise(70, 66), 0.60, 0.66))
    elif name == "gauge":
        c = drawn(fill((188, 184, 170)), art_gauge)
        c = mix(c, (104, 60, 36), ramp(noise(70, 73), 0.64, 0.70))
        c = weather(c, 74, 0.2, 0.35)
    elif name == "buoy":        # bands across: V runs down the hull
        y = (np.arange(N) / N * 4).astype(int) % 2
        c = np.where(y[:, None, None] == 0, rusted((140, 40, 32), 81, 0.34), rusted((176, 170, 154), 83, 0.34))
    elif name == "signal":      # enamel blade: red with a white stripe
        c = rusted((156, 40, 30), 91, 0.20)
        white = rusted((186, 180, 164), 93, 0.20)
        c[int(N * .40):int(N * .60)] = white[int(N * .40):int(N * .60)]
    elif name == "brick":
        y, x = np.mgrid[0:N, 0:N]
        row = y // 32
        xx = (x + (row % 2) * 32)
        joint = ((y % 32) < 4) | ((xx % 64) < 4)
        tone = np.random.default_rng(101).uniform(0.75, 1.2, (17, 10))[row, xx // 64]
        c = mix(fill((122, 66, 50)) * tone[..., None], (142, 130, 112), joint.astype(float))
        c = mix(c, (176, 164, 142), ramp(noise(150, 102), 0.52, 0.56))
        c = weather(c, 103, 0.25)
    elif name == "icon":
        c = weather(drawn(fill((0, 0, 0)), art_icon), 111, 0.12, 0.18)
    elif name == "swatch":
        c = np.zeros((N, N, 3))
        for k, rgb in enumerate(SWATCHES.values()):
            y, x = divmod(k, 4)
            c[y * 128:(y + 1) * 128, x * 128:(x + 1) * 128] = rgb
        c = c * (0.84 + 0.32 * noise(60, 121)[..., None])
    elif name == "grain":
        rng = np.random.default_rng(131)
        img = Image.new("RGB", (N, N), (112, 82, 40))
        d = ImageDraw.Draw(img)
        for _ in range(9000):
            x, y, w = rng.uniform(0, N), rng.uniform(0, N), rng.uniform(0, math.pi)
            k = rng.uniform(0.7, 1.25)
            dx, dy = 5 * math.cos(w), 5 * math.sin(w)
            d.line((x - dx, y - dy, x + dx, y + dy), fill=tuple(int(min(255, v * k)) for v in (170, 128, 62)), width=4)
        c = weather(np.asarray(img).astype(float), 133, 0.1, 0.1)
    elif name == "wagon":       # boards run across; Polish State Railways lettering under the grime
        c = np.transpose(boards((112, 60, 44), (70, 40, 32), 6, 141, 0.03), (1, 0, 2))

        def letters(d):
            d.text((128, 170), "PKP", font=font(118, "ariblk.ttf"), fill=(176, 168, 148), anchor="mm")
            d.text((140, 290), "Kdn 401 627", font=font(38), fill=(176, 168, 148), anchor="mm")
            d.text((390, 380), "20,0 t", font=font(46), fill=(176, 168, 148), anchor="mm")
        c = drawn(c, letters)
        c = mix(c, (86, 52, 36), ramp(noise(90, 143), 0.52, 0.62))
        c = weather(c, 144, 0.25, 0.4)
    else:
        raise KeyError(name)
    return np.dstack([np.clip(c, 0, 255), a * 255])


# ---- reeds ------------------------------------------------------------------------------------------------------------
def reeds():
    """1024 x 1024, two cards side by side on the left 3/4 (tall clump, broken clump) and a flat mat on the right quarter."""
    s = 2
    size = 1024 * s
    img = Image.new("RGBA", (size, size), (124, 104, 66, 0))
    d = ImageDraw.Draw(img)
    rng = np.random.default_rng(451)
    tones = [(150, 126, 82), (168, 144, 98), (132, 108, 70), (112, 92, 60), (142, 130, 92)]

    def stalk(x0, y0, x1, y1, w, tone, plume):
        pts = [(x0 + (x1 - x0) * t ** 1.6, y0 + (y1 - y0) * t) for t in np.linspace(0, 1, 12)]
        d.line(pts, fill=tone + (255,), width=max(2, int(w)), joint="curve")
        for _ in range(5):                                   # long dry blades arch off the stalk and hang
            t = rng.uniform(0.12, 0.72)
            px, py = x0 + (x1 - x0) * t ** 1.6, y0 + (y1 - y0) * t
            side, L, k = rng.choice((-1, 1)), rng.uniform(70, 150) * s, rng.uniform(0.72, 1.08)
            droop = rng.uniform(0.2, 1.0)
            q = np.linspace(0, 1, 9)
            mx, my = px + side * L * 0.42 * q ** 1.15, py - L * (0.95 * q - droop * q ** 2.6)
            half = 2.6 * s * np.sin(np.pi * np.clip(q * 0.9 + 0.1, 0, 1)) + 0.4
            c = tuple(int(v * k) for v in tone)
            d.polygon(list(zip(mx - half, my)) + list(zip((mx + half)[::-1], my[::-1])), fill=c + (255,))
        if plume:
            nod = rng.uniform(-0.35, 0.35)
            for k in range(90):                              # feathery seed head, thick in the middle
                t = rng.random()
                a = nod + rng.normal(0, 0.45)
                L = (20 * math.sin(math.pi * min(1, t * 0.8 + 0.15)) + 4) * s
                bx, by = x1 + nod * 40 * s * t, y1 + 26 * s - 80 * s * t
                m = rng.uniform(0.72, 1.12)
                d.line((bx, by, bx + L * math.sin(a), by - L * math.cos(a) * 0.8), fill=tuple(int(v * m) for v in (128, 104, 82)) + (255,), width=s)

    for x0, x1, lean, top, count in ((20, 370, 0.10, 60, 34), (400, 750, 0.40, 260, 30)):
        for _ in range(count):
            x = rng.uniform(x0 + 70, x1 - 70)
            y1 = rng.uniform(top, top + 260)
            xe = np.clip(x + rng.normal(0, 1) * lean * 330, x0 + 24, x1 - 24)
            stalk(x * s, 1022 * s, xe * s, y1 * s, rng.uniform(3.5, 6) * s, tones[rng.integers(5)], rng.random() < 0.72)
    for _ in range(300):                                     # mat of trodden stalks
        x, y = rng.uniform(790, 1000), rng.uniform(20, 1000)
        a, L = rng.normal(math.pi / 2, 0.5), rng.uniform(40, 120)
        k = rng.uniform(0.7, 1.05)
        c = tuple(int(v * k) for v in tones[rng.integers(5)])
        x1, y1 = np.clip(x + L * math.cos(a), 782, 1014), np.clip(y + L * math.sin(a), 6, 1016)
        d.line((x * s, y * s, x1 * s, y1 * s), fill=c + (255,), width=int(rng.uniform(5, 9) * s / 1.4))
    img = img.resize((1024, 1024), Image.LANCZOS)
    a = np.asarray(img).astype(float)
    grime = 0.78 + 0.42 * noise(260, 455, 5, 1024)
    lower = 0.72 + 0.28 * (1 - np.clip((np.arange(1024) - 700) / 324, 0, 1))[:, None]      # darker at the foot
    rgb = a[..., :3] * grime[..., None] * lower[..., None]
    solid = a[..., 3:] / 255.0
    rgb = rgb * solid + np.array((112, 94, 62.0)) * (1 - solid)                              # no dark rim in the mips
    out = np.dstack([np.clip(rgb, 0, 255), a[..., 3]]).astype("uint8")
    Image.fromarray(out, "RGBA").save(OUT + "T_WAR_LRV_Reed_BC.png")
    lum = np.asarray(Image.fromarray(out[..., :3]).convert("L").filter(ImageFilter.GaussianBlur(1.2))).astype(float) / 255.0
    gy, gx = np.gradient(lum)
    n = np.dstack([-gx * 5, -gy * 5, np.ones_like(lum)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    Image.fromarray(((n * 0.5 + 0.5) * 255).astype("uint8"), "RGB").save(OUT + "T_WAR_LRV_Reed_N.png")
    view = Image.new("RGB", (1024, 1024), (90, 84, 74))
    view.paste(Image.fromarray(out, "RGBA"), mask=Image.fromarray(out[..., 3]))
    view.save(OUT + "reed_view.jpg", quality=88)


def dust():
    """1024 x 256, tiles along U: thin combed streaks of blowing silt. R = density."""
    rng = np.random.default_rng(461)
    h, w = 256, 1024
    total = np.zeros((h, w))
    for rows, cols, amp in ((20, 6, 1.0), (46, 14, 0.8), (90, 34, 0.55), (128, 80, 0.3)):
        g = rng.random((rows, cols))
        g = np.concatenate([g, g, g], axis=1)
        big = np.asarray(Image.fromarray((g * 255).astype("uint8")).resize((w * 3, h), Image.BICUBIC)) / 255.0
        total += amp * big[:, w:2 * w]
    total = (total - total.min()) / (total.max() - total.min())
    total = ramp(total, 0.42, 0.86) ** 1.2
    Image.fromarray((total * 255).astype("uint8")).convert("RGB").save(OUT + "T_WAR_LRV_Dust.png")


def main():
    sheet = np.zeros((N * 4, N * 4, 4))
    for k, name in enumerate(CELLS):
        y, x = divmod(k, 4)
        if name == "banner":
            sheet[y * N:(y + 2) * N, x * N:(x + 1) * N] = banner()
        elif name != "banner2":
            sheet[y * N:(y + 1) * N, x * N:(x + 1) * N] = cell(name)
    # thirty years of soot and sun: (colour kept, brightness kept)
    for name, (sat, val) in dict(buoy=(0.62, 0.74), signal=(0.62, 0.78), swatch=(0.68, 0.80), grain=(0.70, 0.80), stripe=(0.66, 0.84), banner=(0.95, 1.0), steel=(0.72, 0.82)).items():
        y, x = divmod(CELLS.index(name), 4)
        part = sheet[y * N:(y + (2 if name == "banner" else 1)) * N, x * N:(x + 1) * N, :3]
        grey = part @ (0.30, 0.59, 0.11)
        part[:] = (grey[..., None] + (part - grey[..., None]) * sat) * val
    Image.fromarray(sheet.astype("uint8"), "RGBA").save(OUT + "T_WAR_LRV_Atlas.png")
    view = Image.new("RGB", (N * 4, N * 4), (255, 0, 255))
    img = Image.open(OUT + "T_WAR_LRV_Atlas.png")
    view.paste(img, mask=img.split()[3])
    view.resize((1400, 1400)).save(OUT + "atlas_view.jpg", quality=88)
    reeds()
    dust()
    print("textures written to", OUT)


if __name__ == "__main__":
    main()
