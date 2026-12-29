"""Paints the knot (from its bake), the bark of the briars (tiles in V) and the earth rim. python dth_paint_growth.py"""
import json
import math
import os

import numpy as np
from PIL import Image
from scipy import ndimage as nd

from dth_paint import OUT, Noise3, decal, fill, flat, lin, normal_map, over, save, step  # noqa: F401


def flesh(size, bark, lift, horn, n1, n2, n3):
    """Plum-black bark, paler ridges, rust-brown scars, grey-green lichen, horn thorns. All values are sRGB."""
    c = over(flat(lin(40, 22, 42), size), lin(24, 17, 27), step(.40, .75, n1))
    c = over(c, lin(86, 44, 74), step(.50, .85, lift) * .85)
    c = over(c, lin(92, 54, 40), step(.60, .74, n2) * step(.35, .6, bark) * .85)
    c = over(c, lin(112, 104, 96), step(.68, .80, n3) * .75)
    tone = over(flat(lin(150, 122, 104), size), lin(184, 164, 134), step(.3, .9, horn))
    c = over(c, tone, step(.25, .7, horn))
    wet = step(.42, .62, n1) * (1 - step(.68, .80, n3))
    rough = .52 - .30 * wet + .22 * step(.60, .74, n2) + .20 * step(.68, .80, n3)
    rough = rough * (1 - step(.25, .7, horn)) + (.34 + .15 * n2) * step(.25, .7, horn)
    return c, np.clip(rough, .14, 1)


def detail(base, height, px, known):
    """Adds painted relief to a baked normal map (whiteout blend)."""
    extra = normal_map(height, px, known)
    n = np.stack([base[..., 0] + extra[..., 0], base[..., 1] + extra[..., 1], base[..., 2] * extra[..., 2]], -1)
    return n / np.linalg.norm(n, axis=-1, keepdims=True)


def knot():
    m = np.load(OUT + "maps/knot.npz")
    known = m["kind"] >= 0
    p, px = fill(m["pos"], known), float(m["px_per_m"])
    baked = np.asarray(Image.open(OUT + "maps/T_VEL_DTH_Knot_N.png").convert("RGB"), np.float32) / 127.5 - 1
    mask = np.asarray(Image.open(OUT + "maps/T_VEL_DTH_Knot_M.png").convert("RGB"), np.float32) / 255
    n = Noise3(14)
    big, mid, fine, grit = n(p, 1.3), n(p + 4, 5), n(p + 8, 22), n(p + 2, 70, 2)
    ao = np.clip(mask[..., 0] * 1.15, 0, 1)
    c, rough = flesh(known.shape, fine, mask[..., 1] * .55 + mid * .5, mask[..., 2], big * .5 + mid * .5, mid * .4 + fine * .6, fine * .5 + big * .5)
    c *= (.45 + .55 * ao)[..., None] * (.9 + .2 * grit)[..., None]
    normal = detail(baked, ((mid - .5) * 8 + (fine - .5) * 7 + grit * 1.5) * (1 - .8 * mask[..., 2]), px, known)
    far = nd.distance_transform_edt(~known) > 10
    c[far], rough[far], ao[far] = 0, 0, 0
    save("Knot", c, normal, np.stack([ao, rough, np.zeros_like(ao)], -1))


def bark():
    """1024 x 1024: U 0..0.74 round the cane (tiles), 0.77..0.99 one thorn from root (V 0, below) to tip; V repeats every metre."""
    s = 1024
    v, u = np.mgrid[0:s, 0:s].astype(np.float32) / s
    v = 1 - v
    a, w = u / .74 * 2 * math.pi, v * 2 * math.pi
    ring = np.stack([np.cos(a) * .10, np.sin(a) * .10, np.cos(w) * .16, np.sin(w) * .16], -1)      # a torus: closed both ways
    p = np.stack([ring[..., 0] + ring[..., 2], ring[..., 1] + ring[..., 3] * .7, ring[..., 2] * .8 - ring[..., 1] + ring[..., 3]], -1)
    n = Noise3(23)
    big, mid, fine, grit = n(p, 9), n(p + 4, 24), n(p + 8, 70), n(p + 2, 200, 2)
    twist = .5 + .5 * np.sin(3 * a + 4 * w + (big - .5) * 5)      # fibres wind round the cane
    fibre = .5 + .5 * np.sin(11 * a + 8 * w + (mid - .5) * 7)
    thorn = u > .755
    along = np.where(thorn, v, 0)
    horn = np.where(thorn, .35 + .65 * step(.05, .8, along), 0)
    c, rough = flesh((s, s), mid, twist * .55 + fibre * .45, horn, big * .5 + mid * .5, mid * .5 + fine * .5, fine * .4 + big * .6)
    c = over(c, lin(70, 30, 52), thorn * step(.30, .0, along))
    c *= (.62 + .38 * step(.05, .6, twist * .5 + fibre * .5))[..., None] * (.9 + .2 * grit)[..., None]
    height = np.where(thorn, 1.6 * np.sin((u - .77) / .22 * 40) * (1 - along) + (fine - .5) * 2, twist * 9 + fibre * 4 + (mid - .5) * 6 + (fine - .5) * 3)
    known = np.ones((s, s), bool)
    tiled = np.concatenate([height] * 3, 0)
    normal = normal_map(tiled, 900, np.ones_like(tiled, bool), .55)[s:2 * s]
    seam = np.abs(u - .755) < .004
    normal[seam] = (0, 0, 1)
    ao = np.clip(.45 + .55 * step(.0, .55, twist * .6 + fibre * .4) + .2 * thorn, 0, 1)
    save("Bark", c, normal, np.stack([ao, rough, np.zeros_like(ao)], -1))
    return known


GROUND = "V:/RR_Velbert/terrain/texsrc/T_VEL_%s_%s.png"             # the terrain's own ground pictures (read only)
TILE_M, CENTRE = 9.0, (-.55, 0.0)                                  # metres of one tile, as VelBurnt has it; where the canister lies
TUNING = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../terrain/ground_tuning.json")))


def ground(name, size):
    """Colour (sRGB, as everything here is mixed), height 0..1 and roughness of a ground layer of the map, as its landscape material shows them."""
    d = Image.open(GROUND % (name, "D")).convert("RGB").resize((size, size), Image.LANCZOS)
    m = np.asarray(Image.open(GROUND % (name, "M")).convert("RGBA").resize((size, size), Image.LANCZOS), np.float32) / 255
    v = np.asarray(d, np.float32) / 255
    c = np.where(v < .04045, v / 12.92, ((v + .055) / 1.055) ** 2.4)      # the material works in linear light
    mean = np.array(TUNING["means"]["Vel" + name], np.float32)
    c = (mean + (c - mean) * .72) * cast(name)
    c = np.clip(c * (.80 + .27 * step(.05, .65, m[..., 2]))[..., None], 0, 1)
    return np.where(c < .0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - .055).astype(np.float32), m[..., 2], m[..., 3]


def cast(name="Burnt"):
    """The tint that the terrain gives this layer; the soil, moss, straw and stones of the mound take it from the burnt soil too."""
    return np.array(TUNING["vectors"]["Vel%s_Tint" % name][:3], np.float32) ** (1 / 2.2)


def earth():
    """Top view of the mound, one 9 m tile: the burnt heath soil of the map at the border, raw dark soil, grey slate and a little moss inside."""
    s = 1024
    y, x = np.mgrid[0:s, 0:s].astype(np.float32)
    p = np.stack([(x / s - .5) * TILE_M, (.5 - y / s) * TILE_M, np.zeros_like(x)], -1)
    n = Noise3(33)
    big, mid, fine, grit = n(p, .9), n(p + 4, 3.4), n(p + 8, 12), n(p + 2, 40, 2)
    d = np.hypot(p[..., 0] - CENTRE[0], (p[..., 1] - CENTRE[1]) / .9)
    border = step(4.5, 3.9, np.abs(p[..., :2]).max(-1))            # nothing of its own at the border: the tile closes
    c, h, rough = ground("Burnt", s)
    height = h * 70
    raw = step(.40, .60, mid * .5 + fine * .3 + .42 * step(2.9, 1.0, d) - .08) * border
    own = lambda *rgb: lin(*rgb) * cast()
    soil = over(flat(own(88, 62, 44), (s, s)), own(38, 29, 24), step(.35, .7, fine * .6 + mid * .4)) * (.50 + .90 * grit)[..., None]
    c, rough = over(c, soil, raw * .95), rough * (1 - raw) + .93 * raw
    height = height * (1 - raw * .6) + raw * ((mid - .5) * 50 + (fine - .5) * 44 + (grit - .5) * 12)
    slate, sh, sr = ground("Slate", s)
    stones = step(.52, .66, sh * .55 + big * .3 + mid * .25 - .10 * step(2.0, 3.0, d)) * border
    c, rough, height = over(c, (slate - .27) * 1.30 + .25, stones), rough * (1 - stones) + sr * stones, height + stones * (sh * 46)
    char = step(.60, .70, n(p + 15, 2.1, 3)) * (1 - stones) * step(3.9, 3.0, d) * border      # burnt heath
    c = over(c, flat(own(30, 26, 26), (s, s)) * (.7 + .6 * grit)[..., None], char * .85)
    moss = step(.66, .74, big * .55 + mid * .3 + fine * .15) * (1 - stones) * border
    c = over(c, over(flat(own(56, 60, 40), (s, s)), own(74, 74, 50), fine) * (.7 + .5 * grit)[..., None], moss * .8)
    height += moss * (10 + (grit - .5) * 14)
    ao = np.clip(.60 + .45 * step(.2, .6, fine * .5 + mid * .5), 0, 1)
    # Under the canister the mesh has a hole: there lie the skins of the loose parts, 30 cm each (see SKIN in dth_growth.py).
    for name, (cx, cy) in dict(straw=(-.15, .15), green=(.15, .15), stone=(-.15, -.15), clod=(.15, -.15)).items():
        q = p[..., :2] - np.array(CENTRE) - (cx, cy)
        here = np.abs(q).max(-1) < .15
        if name in ("straw", "green"):
            tone = over(flat(own(122, 108, 76) if name == "straw" else own(82, 84, 54), (s, s)), own(82, 72, 50) if name == "straw" else own(56, 58, 38), step(-.13, .1, -q[..., 0]))
            c[here], rough[here], height[here] = (tone * (.8 + .4 * grit)[..., None])[here], .85, 0
        elif name == "stone":
            c[here], rough[here] = (over(flat(own(98, 94, 86), (s, s)), own(68, 66, 62), fine) * (.8 + .4 * grit)[..., None])[here], .80
            height[here] = ((fine - .5) * 16 + (grit - .5) * 6)[here]
        else:
            c[here], rough[here], height[here] = soil[here], .95, ((fine - .5) * 30 + (grit - .5) * 12)[here]
        ao[here] = 1
    tiled = np.tile(height, (3, 3))
    normal = normal_map(tiled, s / TILE_M, np.ones_like(tiled, bool), .75)[s:2 * s, s:2 * s]
    shown = ground("Burnt", s)[0]                    # for dth_preview.py: the ground as the map shows it
    Image.fromarray((shown * 255).astype(np.uint8)).save(OUT + "previews/ground_burnt.png")
    save("Earth", c, normal, np.stack([ao, np.clip(rough, 0, 1), np.zeros_like(ao)], -1))


if __name__ == "__main__":
    import sys
    for work in (knot, bark, earth):
        if work.__name__ in sys.argv[1:] or len(sys.argv) == 1:
            work()
