"""Paints base colour, normal and ORM of the hard atlas from the texel maps of dth_hard.py. System Python (numpy, scipy, PIL).

    python dth_paint.py            writes V:/RR_Velbert/death/textures/T_VEL_DTH_Hard_{BC,N,ORM,E}.png
DTH_TEX=textures/r8/ writes a trial set there instead. Metallic is a mask: near 1 on exposed metal, 0 on paint, rust, scale and dirt.
Height in millimetres is built from the rest position, so rust, dents, stencils and seams run over UV borders without a break.
"""
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as nd

OUT = "V:/RR_Velbert/death/"
TEXTURES = OUT + os.environ.get("DTH_TEX", "textures/")
SHELL, RING, FIN, IRON, SLAG, WOOD, BOARD, INSIDE, EDGE, HOT, BOX = range(11)


KNEE, TOP = 105 / 255, 129 / 255


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Noise3:
    """Value noise in space, 0..1 with mean .5."""

    def __init__(self, seed):
        self.grid = np.random.default_rng(seed).random((64, 64, 64)).astype(np.float32)

    def one(self, p):
        return nd.map_coordinates(self.grid, [(p[..., i] % 64).ravel() for i in range(3)], order=1, mode="grid-wrap").reshape(p.shape[:-1])

    def __call__(self, p, per_metre, octaves=4, gain=.5, stretch=(1, 1, 1)):
        q, out, total, amp = p * per_metre / np.array(stretch, np.float32), 0, 0, 1.0
        for i in range(octaves):
            out = out + amp * self.one(q * 2 ** i + 7.3 * i)
            total += amp
            amp *= gain
        out = out / total
        return np.clip((out - .5) * 1.7 + .5, 0, 1)


def fill(image, known):
    where = nd.distance_transform_edt(~known, return_distances=False, return_indices=True)
    return image[tuple(where)]


def over(colour, new, mask):
    return colour * (1 - mask[..., None]) + np.asarray(new, np.float32) * mask[..., None]


def flat(rgb, size):
    return np.broadcast_to(rgb, (*size, 3)).copy()


def normal_map(height_mm, px_per_m, known, strength=1.0):
    h = fill(height_mm, known) / 1000 * px_per_m * strength
    gx, gy = nd.sobel(h, axis=1) / 8, nd.sobel(h, axis=0) / 8
    edge = nd.binary_erosion(known, iterations=1)                 # across an island border the slope means nothing
    gx, gy = np.where(edge, gx, 0), np.where(edge, gy, 0)
    n = np.stack([-gx, -gy, np.ones_like(gx)], -1)                # green down as Unreal wants it: rows run down, v runs up
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n


def stencil(lines, width, height, size, font="C:/Windows/Fonts/bahnschrift.ttf"):
    image = Image.new("L", (width, height), 0)
    d = ImageDraw.Draw(image)
    y = 6
    for text, share in lines:
        f = ImageFont.truetype(font, int(size * share))
        w = d.textlength(text, font=f)
        if w > width - 8:
            f = ImageFont.truetype(font, int(size * share * (width - 8) / w))
            w = d.textlength(text, font=f)
        d.text(((width - w) / 2, y), text, fill=255, font=f)
        y += int(size * share * 1.08)
    return np.asarray(image, np.float32) / 255


def decal(picture, u, v):
    """Reads a picture at u, v in 0..1 (0,0 = left top); 0 outside."""
    inside = (u > 0) & (u < 1) & (v > 0) & (v < 1)
    h, w = picture.shape
    out = nd.map_coordinates(picture, [np.clip(v, 0, 1) * (h - 1), np.clip(u, 0, 1) * (w - 1)], order=1)
    return np.where(inside, out, 0)


def lin(r, g, b):
    return np.array([r, g, b], np.float32) / 255


def paint():
    m = np.load(OUT + "maps/hard.npz")
    kind, known, px = m["kind"], m["kind"] >= 0, float(m["px_per_m"])
    p, pos = fill(m["rest"], known), fill(m["pos"], known)
    k = fill(kind, known)
    ao = nd.gaussian_filter(fill(m["ao"][..., 0], known & (m["ao"][..., 0] > 0)), 5)
    ao = np.clip(ao * 1.25, 0, 1)
    n = Noise3(4)
    big, mid, fine, grit = n(p, 1.6, 4), n(p + 3, 6, 4), n(p + 9, 26, 4), n(p + 5, 90, 2)
    runs = n(p + 1, 14, 3, stretch=(1, 1, 7))                      # stretched with height: runs of water and rust
    size = kind.shape
    colour, rough, metal, height = np.zeros((*size, 3), np.float32), np.full(size, .8, np.float32), np.zeros(size, np.float32), np.zeros(size, np.float32)
    x, r = p[..., 0], np.hypot(p[..., 1], p[..., 2])
    angle = np.degrees(np.arctan2(p[..., 2], p[..., 1]))            # 90 = top of the shell

    # ---- painted shell: olive drab, chalked, yellow band, stencils, seams, scratches to bare steel, rust
    shell = np.isin(k, (SHELL, FIN, RING))
    c = over(flat(lin(74, 77, 52), size), lin(112, 111, 82), step(.35, .8, big) * .75)
    c = over(c, lin(52, 56, 40), step(.55, .85, mid) * .6)
    h = (fine - .5) * 1.8 + (mid - .5) * 3.5
    band = (x > .30) & (x < .74) & np.isin(k, (SHELL, RING))
    c = over(c, over(flat(lin(196, 150, 38), size), lin(158, 112, 34), step(.4, .8, mid)), band * step(.16, .30, fine))
    thin = ((np.abs(x - .30) < .012) | (np.abs(x - .74) < .012)) & (k == SHELL)
    c = over(c, lin(34, 32, 28), thin * .9)
    text = stencil([("PROJECT DEMETER", 1), ("WHEAT DEFOLIANT", .8), ("FOR AGRICULTURAL", .56), ("TARGETS ONLY", .56)], 1024, 560, 150)
    code = stencil([("LOT 45-117", 1), ("KEEP DRY", .8)], 512, 260, 110)
    # The canister lies east-west; its side at -Y (Blender) faces south to the camera. Rest angle = angle in the world - 24 (its roll).
    for middle, way in ((111, 1), (21, -1)):
        a = (angle - middle + 180) % 360 - 180
        lying = np.where(way > 0, x, -x)
        v = .5 + way * a * math.pi / 180 * .55 / .56
        first, second = (lying + .92) / .86 if way > 0 else (lying + .06) / .86, (lying - .98) / .40 if way > 0 else (lying + 1.38) / .40
        c = over(c, lin(214, 206, 180), (k == SHELL) * decal(text, first, v) * step(.2, .42, fine) * .95)
        c = over(c, lin(214, 206, 180), (k == SHELL) * decal(code, second, .5 + way * a * math.pi / 180 * .5 / .24) * step(.2, .42, fine) * .9)
    seam = np.exp(-((((angle - 140 + 180) % 360) - 180) * math.pi / 180 * .55 / .008) ** 2) * (k == SHELL)
    h += seam * 2.2 * (.6 + .8 * grit)
    for at in (-1.08, 1.02):                                        # round welds
        h += 2.0 * np.exp(-((x - at) / .009) ** 2) * (.5 + grit) * (k == SHELL)
    pitch = angle / 360 * 40
    rivet = np.hypot((pitch - np.round(pitch)) * 2 * math.pi * .55 / 40, np.minimum(np.abs(x + .88), np.abs(x - .18)))
    h += np.where((k == SHELL) & (r > .5), 3.0 * np.sqrt(np.clip(1 - (rivet / .011) ** 2, 0, 1)), 0)
    dent = step(.62, .95, n(p + 21, 3.1, 2))
    h -= 16 * dent * np.isin(k, (SHELL, FIN))
    ridge = step(.74, .80, fine + .10 * (k == RING) + .07 * dent + .05 * (k == FIN))
    scratch = step(.90, .97, 1 - np.abs(n(p + 31, 9, 2, stretch=(6, 1, 1)) - .5) * 2) * step(.5, .7, mid)
    knock = step(.71, .75, fine * .55 + mid * .45 + .04 * (k == RING) + .05 * dent)     # paint knocked off in flakes
    bare = np.clip(ridge * .9 + scratch * .9 + knock, 0, 1) * step(.66, .44, runs * .6 + big * .4 - .12)
    bare = step(.40, .60, bare)                                     # a chip has an edge: metal or paint, nothing between
    rust = np.clip(step(.56, .74, runs * .55 + mid * .45 + .10 * (1 - ao)) + step(.52, .64, fine + .2 * (k == RING)) * .65, 0, 1)
    low = step(.50, -.05, pos[..., 2])                             # it has lain in wet earth
    rust = np.clip(rust + low * step(.35, .6, mid) * .7, 0, 1) * shell * (1 - .95 * bare)       # rust round a chip, not on it
    c = over(c, over(flat(lin(108, 58, 30), size), lin(66, 38, 26), step(.35, .75, fine)), rust * .92)
    c = over(c, lin(150, 86, 44), rust * step(.62, .8, grit) * .6)
    h += rust * ((grit - .35) * 1.6 - .5)
    bare = step(.35, .65, bare * (1 - rust)) * shell
    primer = np.clip(nd.maximum_filter(bare, 5) - bare, 0, 1) * (1 - rust) * shell      # dark primer shows round every chip
    c = over(c, lin(58, 40, 32), primer * .75)
    c = over(c, over(flat(lin(136, 134, 128), size), lin(104, 102, 98), grit), bare)
    h -= bare * 1.1 + bare * step(.62, .8, grit) * .9
    mud = low * step(.42, .62, big * .5 + fine * .5 + .25 * low) * shell
    c = over(c, over(flat(lin(70, 57, 42), size), lin(98, 84, 64), grit), mud * .95)
    h += mud * (1.5 + 3 * grit)
    bare = step(.35, .65, bare * (1 - mud))
    colour[shell], height[shell] = c[shell], h[shell]
    rough[shell] = (.58 + .16 * (big - .5) - .10 * band + .30 * rust - .24 * bare + .22 * mud + .10 * (fine - .5))[shell]
    metal[shell] = (bare * .95)[shell]

    # ---- inside of the shell and torn edges: soot, a wet plum-black film, bright tears
    part = np.isin(k, (INSIDE, EDGE))
    c = over(flat(lin(44, 38, 36), size), lin(38, 20, 36), step(.35, .7, big))
    film = step(.50, .66, runs * .5 + mid * .5) * (k == INSIDE)
    c = over(c, lin(64, 26, 58), film * .8)
    burnt = step(.45, .7, fine)
    c = over(c, lin(112, 62, 36), burnt * .55)
    tear = step(.54, .58, grit * .5 + fine * .5) * (k == EDGE)
    c = over(c, lin(170, 166, 158), tear * .95)
    colour[part], metal[part] = c[part], (tear * .95)[part]
    rough[part] = (.66 - .42 * film - .30 * tear + .2 * burnt)[part]
    height[part] = ((mid - .5) * 9 + (fine - .5) * 4 + film * 2.5 + grit * .8)[part]

    # ---- iron of the basket: scale, heat colours and white ash near the fire, rust below, worn bare edges
    part = k == IRON
    hot = step(1.9, 2.7, p[..., 2])
    c = over(flat(lin(82, 50, 34), size), lin(126, 72, 38), step(.4, .75, mid))
    c = over(c, lin(50, 38, 34), step(.5, .75, runs) * .8)
    c = over(c, over(flat(lin(58, 57, 62), size), lin(74, 62, 78), step(.45, .7, mid)), hot * .85)
    flake = step(.56, .66, fine)
    c = over(c, lin(34, 32, 34), flake * hot * .8)
    ash = step(.52, .72, mid * .4 + grit * .3 + fine * .3 + .16 * step(2.4, 3.1, p[..., 2])) * hot
    c = over(c, lin(104, 101, 97), ash * .55)
    worn = step(.52, .64, grit * .45 + fine * .55 + .05) * (1 - ash) * (1 - 0 * hot) * step(.6, .35, runs)
    c = over(c, lin(148, 142, 134), worn * .9)
    colour[part], metal[part] = c[part], (step(.3, .7, worn) * .95)[part]
    rough[part] = np.clip(.80 - .36 * worn - .16 * hot * (1 - flake) + .12 * ash, 0, 1)[part]
    height[part] = ((mid - .5) * 4 + (fine - .5) * 3 - flake * .9 + ash * .7 + (grit - .5) * .8)[part]

    # ---- filling: unlit it is dark, dull coal; burning (HOT) it has a dead grey crust and white oxide over a white core
    crack = 1 - np.abs(n(p + 11, 7, 3) - .5) * 2
    part = np.isin(k, (SLAG, HOT))
    c = over(flat(lin(92, 90, 90), size), lin(196, 198, 194), step(.45, .72, mid))
    c = over(c, lin(44, 40, 42), step(.52, .75, fine) * .85)
    c = over(c, lin(120, 84, 58), step(.62, .8, runs) * .6)
    coal = over(flat(lin(43, 41, 42), size), lin(24, 23, 25), step(.40, .66, mid))
    coal = over(coal, lin(66, 62, 60), step(.60, .78, fine) * .55)        # dust on the edges
    coal = over(coal, lin(74, 54, 42), step(.68, .82, runs) * .4)
    c = np.where((k == SLAG)[..., None], coal, c)
    colour[part], rough[part] = c[part], np.where(k == SLAG, .97 - .06 * grit, .92 - .25 * step(.55, .7, grit))[part]
    height[part] = ((mid - .5) * 26 + (fine - .5) * 9 - 6 * step(.8, .95, crack))[part]
    glow = np.where(k == HOT, np.clip(step(.52, .86, crack) + step(.55, .8, big) * .7, 0, 1) * (.55 + .45 * grit), 0)

    # ---- wood and boards
    part = np.isin(k, (WOOD, BOARD))
    grain = n(p + 2, 60, 3, stretch=(1, 14, 1)) * (k == BOARD) + n(p + 2, 60, 3, stretch=(1, 1, 14)) * (k == WOOD)
    c = over(flat(lin(118, 104, 86), size), lin(72, 58, 46), step(.4, .75, grain))
    c = over(c, lin(82, 92, 66), step(.6, .8, big) * .4)
    chipped = step(.30, .46, fine * .5 + grain * .5) * (k == BOARD)
    c = over(c, over(flat(lin(122, 115, 99), size), lin(84, 74, 58), step(.35, .75, mid)), chipped)      # old limewash; at night a paler one is the brightest thing in the field
    sign = np.concatenate([stencil([("BLINDGÄNGER", 1)], 1024, 200, 150), stencil([("LEBENSGEFAHR", 1)], 1024, 200, 150)], 0)
    y = np.where(p[..., 0] > .05, p[..., 1], -p[..., 1])
    c = over(c, lin(92, 18, 14), (k == BOARD) * chipped * decal(sign, .5 + y / 1.12, (1.575 - p[..., 2]) / .49))
    nails = np.exp(-(np.hypot(np.abs(p[..., 1]) - .02, (p[..., 2] - 1.33) % .24 - .12) / .012) ** 2) * (k == BOARD)
    c = over(c, lin(96, 52, 30), np.clip(nails * 1.2, 0, 1))
    colour[part], rough[part] = c[part], (.84 - .14 * chipped + .1 * (fine - .5))[part]
    height[part] = ((grain - .5) * 3.2 + chipped * .5 + nails * 1.2)[part]

    # ---- switch box
    part = k == BOX
    c = over(flat(lin(96, 98, 92), size), lin(70, 66, 58), step(.45, .7, mid))
    drip = step(.58, .72, runs)
    rim = nd.distance_transform_edt(part & known).astype(np.float32) / px      # metres to the edge of the face
    side, tall = (p[..., 0] - p[..., 1]) / math.sqrt(2), p[..., 2] - 1.22       # the box stands turned by 45 degrees, 24 cm wide, 40 high
    broad = np.abs(p[..., 0] + p[..., 1] - 1.30) / math.sqrt(2) > .06
    frame = np.maximum(np.abs(side) / .092, np.abs(tall) / .172)
    groove = np.exp(-((frame - 1) * .092 / .005) ** 2) * broad                 # gap round the door
    slots = np.exp(-((((tall + .115) % .028) - .014) / .005) ** 2) * (np.abs(side) < .055) * (tall < -.06) * (tall > -.145) * broad
    latch = step(.017, .010, np.hypot(side - .066, tall - .01)) * broad
    for z in (-.11, .11):
        latch = np.maximum(latch, step(.030, .022, np.abs(tall - z)) * step(.014, .008, np.abs(side + .094)) * broad)      # hinges
    rolled = np.exp(-(rim / .009) ** 2)
    c = over(c, lin(116, 62, 32), drip * .9)
    c = over(c, lin(38, 32, 28), np.clip(groove + slots, 0, 1) * .8)
    chip = step(.35, .6, step(.62, .72, fine + .20 * rolled + .22 * latch) * (1 - .8 * drip) * (1 - groove))
    c = over(c, lin(124, 121, 116), chip)
    colour[part], rough[part], metal[part] = c[part], (.60 + .32 * drip - .24 * chip + .10 * (mid - .5) + .1 * groove)[part], (chip * .95)[part]
    height[part] = ((fine - .5) * 2.4 + (mid - .5) * 6 - 6 * rolled - 5 * groove + 5 * slots + 6 * latch - 1.2 * chip + drip * (grit - .3) * 2)[part]

    colour *= (.55 + .45 * ao)[..., None]
    colour *= (.93 + .14 * grit)[..., None]
    normal = normal_map(height, px, known, 2.7)
    far = nd.distance_transform_edt(~known) > 12                    # unused atlas is black
    colour[far], rough[far], metal[far], ao[far] = 0, 0, 0, 0
    save("Hard", colour, normal, np.stack([ao, np.where(far, 0, np.clip(rough, .12, 1)), np.clip(metal, 0, 1)], -1))
    Image.fromarray((glow * 255).astype(np.uint8), "L").save(TEXTURES + "T_VEL_DTH_Hard_E.png")
    print("hard atlas %.0f px per metre, used %.2f" % (px, known.mean()))


def save(name, colour, normal, orm):
    if name in ("Hard", "Story"):                                    # it is night: nothing of these paints or metals is brighter than 129
        lum = np.maximum((colour * np.array([.2126, .7152, .0722])).sum(-1, keepdims=True), 1e-4)
        colour = colour * np.where(lum > KNEE, KNEE + (TOP - KNEE) * (1 - np.exp(-(lum - KNEE) / (TOP - KNEE))), lum) / lum
    for suffix, data in (("BC", colour), ("N", normal * .5 + .5), ("ORM", orm)):
        Image.fromarray((np.clip(data, 0, 1) * 255 + .5).astype(np.uint8), "RGB").save(TEXTURES + "T_VEL_DTH_%s_%s.png" % (name, suffix))


if __name__ == "__main__":
    paint()
