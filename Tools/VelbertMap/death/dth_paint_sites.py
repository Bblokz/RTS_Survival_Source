"""Round 6: paints Soil (thrown-up earth in the ground's own colours), Story (wagon and shelter, from dth_sites.py) and DeadWood (fruit trees).

    python dth_paint_sites.py [soil] [old] [story] [wood]
"""
import math
import sys

import numpy as np
from scipy import ndimage as nd

from dth_paint import OUT, Noise3, fill, flat, lin, normal_map, over, save, step
from dth_paint_growth import cast, ground
import sites_layout as SL

WOOD, PLANK, TYRE, COAL, SACK, BAR, SHEET, PIPE, BAG, CUT = range(10)
TILE, SKIN = 10.0, dict(straw=(-4.8, 4.8), green=(4.8, 4.8), stone=(-4.8, -4.8), clod=(4.8, -4.8))


def own(*rgb):
    return lin(*rgb) * cast()


def soil(name="Soil"):
    """Top view, one 10 m tile: burnt heath soil of the map at the border, dark raw soil inside, stones as brown as the ground they came from.
    SoilOld: the mound round the empty canister; dark turned earth, few stones, only the broken crest is a little lighter."""
    old = name == "SoilOld"
    s = 1024
    y, x = np.mgrid[0:s, 0:s].astype(np.float32)
    p = np.stack([(x / s - .5) * TILE, (.5 - y / s) * TILE, np.zeros_like(x)], -1)
    n = Noise3(41)
    big, mid, fine, grit = n(p, .8), n(p + 4, 3.0), n(p + 8, 11), n(p + 2, 38, 2)
    border = step(4.95, 4.2, np.abs(p[..., :2]).max(-1))
    c, h, rough = ground("Burnt", s)
    height = h * 70
    d = np.hypot(p[..., 0], p[..., 1])
    raw = step(.40, .60, mid * .5 + fine * .3 + .34 * step(4.0, 1.2, d) - .06) * border
    dug = over(flat(own(92, 66, 46), (s, s)), own(42, 31, 25), step(.35, .7, fine * .6 + mid * .4)) * (.50 + .90 * grit)[..., None]
    c, rough = over(c, dug, raw * .95), rough * (1 - raw) + .93 * raw
    height = height * (1 - raw * .6) + raw * ((mid - .5) * 50 + (fine - .5) * 46 + (grit - .5) * 12)
    _, sh, sr = ground("Slate", s)                                  # only the shape of the stones; their colour is the soil's, paler and washed
    stones = step(.56, .68, sh * .55 + big * .25 + mid * .30 - (.16 if old else .05)) * border
    face = over(flat(own(112, 92, 70), (s, s)), own(74, 62, 50), step(.35, .7, fine))
    face = over(face, own(96, 66, 46), step(.62, .75, mid) * .7) * (.70 + .55 * sh)[..., None]
    c, rough, height = over(c, face, stones * .92), rough * (1 - stones) + np.clip(sr + .12, 0, .96) * stones, height + stones * sh * 46
    char = step(.60, .70, n(p + 15, 1.9, 3)) * (1 - stones) * step(4.6, 3.6, d) * border
    c = over(c, flat(own(30, 26, 26), (s, s)) * (.7 + .6 * grit)[..., None], char * .85)
    moss = step(.66, .74, big * .55 + mid * .3 + fine * .15) * (1 - stones) * border
    c = over(c, over(flat(own(64, 60, 38), (s, s)), own(84, 76, 48), fine) * (.7 + .5 * grit)[..., None], moss * .8)
    height += moss * (10 + (grit - .5) * 14)
    if old:
        off, high, low = SL.old_crest(p[..., 0], p[..., 1])
        crest = np.exp(-((off + (mid - .5) * .6) / .34) ** 2) * step(.14, .34, high) * step(.40, .56, fine * .5 + mid * .5)
        slid = step(.35, .8, low) * 1.1                                # the dark earth runs out with what slid down
        inside = step(3.5, 2.0, d - slid + (mid - .5) * 1.5 + (big - .5) * 1.6)
        c = c * (1 - inside * (.42 + .30 * (big - .5)))[..., None]
        c = over(c, dug * 1.25, crest * .85)
        rough = np.clip(rough + .04 * inside, 0, 1)
    ao = np.clip(.60 + .45 * step(.2, .6, fine * .5 + mid * .5), 0, 1)
    for part, (cx, cy) in SKIN.items():
        q = p[..., :2] - (cx, cy)
        here = np.abs(q).max(-1) < .2
        if part in ("straw", "green"):
            a, b = (own(122, 108, 76), own(82, 72, 50)) if part == "straw" else (own(112, 108, 66), own(76, 74, 46))
            c[here], rough[here], height[here] = (over(flat(a, (s, s)), b, step(-.17, .13, -q[..., 0])) * (.8 + .4 * grit)[..., None])[here], .85, 0
        elif part == "stone":
            c[here], rough[here], height[here] = face[here] * (.6 if old else 1), .88, ((fine - .5) * 16 + (grit - .5) * 6)[here]
        else:
            c[here], rough[here], height[here] = dug[here] * (.5 if old else 1), .95, ((fine - .5) * 30 + (grit - .5) * 12)[here]
        ao[here] = 1
    normal = normal_map(np.tile(height, (3, 3)), s / TILE, np.ones((3 * s, 3 * s), bool), .75)[s:2 * s, s:2 * s]
    save(name, c, normal, np.stack([ao, np.clip(rough, 0, 1), np.zeros_like(ao)], -1))


def along(known, px):
    """For every island of the atlas its long side: grain that follows it (0..1), long cracks, distance to the island's edge (m), joints between boards."""
    label, count = nd.label(known)
    r = np.random.default_rng(77)
    white = [r.standard_normal(known.shape).astype(np.float32) for _ in range(3)]

    def streak(noise, thin, long, flat_):
        out = nd.gaussian_filter(noise, (thin, long) if flat_ else (long, thin))
        return out / out.std()
    fine, crack, bow = ({f: streak(w, a, b, f) for f in (True, False)} for w, a, b in zip(white, (.9, 1.1, 5), (26, 48, 90)))
    grain, split, joint, board = (np.zeros(known.shape, np.float32) for _ in range(4))
    for i, (rows, cols) in enumerate(nd.find_objects(label)):
        at = label[rows, cols] == i + 1
        high, wide = at.shape
        lies = wide >= high
        pick = lambda pair: pair[lies][rows, cols][at]
        grain[rows, cols][at] = np.clip(.5 + .24 * pick(fine) + .16 * pick(bow), 0, 1)
        split[rows, cols][at] = np.clip((pick(crack) - 1.75) / .55, 0, 1)
        if min(high, wide) > .30 * px:                                          # a wide face: boards of 15 to 19 cm with open joints
            n = max(2, round(min(high, wide) / (.17 * px)))
            across = np.mgrid[0:high, 0:wide][0 if lies else 1].astype(np.float32) / min(high, wide) * n + .05 * pair_at(bow, lies, rows, cols)
            near = np.abs(across - np.round(across)) / n * min(high, wide) / px   # metres to the next joint
            inner = (np.round(across) > 0) & (np.round(across) < n)
            joint[rows, cols][at] = (np.clip(1 - near / .011, 0, 1) * inner)[at]
            board[rows, cols][at] = (np.sin(np.floor(across) * 12.9 + i * 7.7) * .5)[at]
    return grain, split, joint, board, nd.distance_transform_edt(known).astype(np.float32) / px


def pair_at(pair, lies, rows, cols):
    return pair[lies][rows, cols]


def story():
    m = np.load(OUT + "maps/story.npz")
    known = m["kind"] >= 0
    k, piece, px = fill(m["kind"], known), fill(m["piece"], known), float(m["px_per_m"])
    p, pos, nor = fill(m["rest"], known), fill(m["pos"], known), fill(m["nor"], known)
    ao = nd.gaussian_filter(fill(m["ao"][..., 0], known), 5)
    size, n = known.shape, Noise3(52)
    big, mid, fine, grit = n(p, 1.6), n(p + 4, 6), n(p + 8, 24), n(p + 2, 75, 2)
    world = n(pos, 1.3) * .6 + n(pos + 3, 5) * .4                    # dirt follows the place, not the part
    colour, rough = np.zeros((*size, 3), np.float32), np.full(size, .9, np.float32)
    metal, height = np.zeros(size, np.float32), np.zeros(size, np.float32)
    up = np.clip(nor[..., 2], 0, 1)

    # ---- wood: grey weathered face, brown below, char, green on what looks north (+X)
    part = np.isin(k, (WOOD, PLANK))
    grain, split, joint, board, inside = along(known, px)
    chip = step(.024, .004, inside + .022 * (fine - .5) + .016 * (mid - .5)) * step(.42, .62, n(p + 12, 16))     # edges knocked off here and there
    c = over(flat(lin(116, 105, 90), size), lin(72, 57, 44), step(.40, .80, grain))         # pale: at night dark wood is a black patch
    c = over(c, lin(122, 114, 101), step(.48, .72, world) * (k == PLANK) * .8)
    paint = step(.52, .60, fine * .35 + big * .65) * (piece == 0) * (k == PLANK)      # rest of the farmer's ox-blood paint
    c = over(c, lin(164, 74, 50), paint * .8)
    burnt = step(.70, .82, big * .6 + mid * .4)
    c = over(c, lin(30, 26, 25), burnt * .9)
    c = over(c, lin(76, 80, 50), step(.60, .75, world) * step(.0, .6, nor[..., 0]) * .6)
    c = over(c, lin(144, 118, 84), chip * .7 * (1 - burnt))                  # fresh wood where it is chipped
    c = c * (1 + .22 * board)[..., None] * (1 - .72 * np.maximum(split, joint))[..., None]
    colour[part], rough[part] = c[part], (.88 - .10 * paint + .08 * (fine - .5))[part]
    height[part] = ((grain - .5) * 5.5 - split * 5 - joint * 9 + board * 1.5 - chip * 6 + (mid - .5) * 2 + paint * .8 + burnt * (np.abs(fine - .5) * -9))[part]

    # ---- iron: tyres and hubs worn bright, stove pipe sooty
    part = np.isin(k, (TYRE, PIPE))
    c = over(flat(lin(84, 58, 44), size), lin(112, 70, 47), step(.45, .75, mid))
    c = over(c, lin(44, 38, 38), step(.5, .75, big) * .7)
    worn = np.where(k == TYRE, step(.49, .57, grit * .4 + fine * .6), step(.60, .66, grit * .4 + fine * .6) * .85)
    c = over(c, lin(118, 112, 105), worn * .9)
    colour[part], metal[part], rough[part] = c[part], (worn * .95)[part], (.80 - .38 * worn)[part]
    height[part] = ((mid - .5) * 5 + (fine - .5) * 6 + (grit - .5) * 2.5 - worn * 1.2 - chip * 3)[part]          # hammered, pitted

    # ---- coal, sacks, magnesium
    part = k == COAL
    c = over(flat(lin(40, 37, 35), size), lin(20, 19, 19), step(.40, .66, mid))
    c = over(c, lin(74, 62, 52), step(.60, .78, fine) * .5)
    colour[part], rough[part] = c[part], (.90 + .08 * step(.4, .6, fine))[part]
    height[part] = ((mid - .5) * 30 + (fine - .5) * 10)[part]
    part = np.isin(k, (SACK, BAG))
    weave = .5 + .25 * np.sin(p[..., 0] * 330) + .25 * np.sin((p[..., 1] + p[..., 2]) * 330)
    base = np.where((k == SACK)[..., None], lin(146, 128, 96), lin(142, 129, 101))
    c = over(base.astype(np.float32), lin(104, 88, 65), step(.45, .80, world))
    c = over(c, lin(36, 32, 30), step(.60, .80, fine * .4 + mid * .6) * np.where(k == SACK, .7, .15))      # coal dust
    c = over(c, lin(78, 82, 50), step(.58, .75, big) * up * (k == BAG) * .7)
    fold = step(.80, .97, 1 - np.abs(n(p + 17, 7, 2) - .5) * 2)                                                  # creases between the lumps
    seam = np.exp(-((inside - .016) / .006) ** 2)                                                                # the sewn edge
    rub = step(.50, .66, mid * .75 + fine * .25) * (1 - fold)                                                    # cloth rubbed smooth on the lumps
    damp = step(.50, .72, n(pos + 6, 3, 3) * .7 + .3 * step(.45, .05, pos[..., 2])) * (1 - .6 * up)              # wet where it lies on the ground
    dust = step(.60, .80, fine * .4 + mid * .6) * (k == SACK)
    c = c * (1 - .13 * fold - .22 * damp - .25 * seam * (.5 + .5 * np.sin((p[..., 0] + p[..., 1] + p[..., 2]) * 420)))[..., None]
    c = over(c, lin(150, 136, 108), rub * (1 - damp) * .35)
    colour[part] = (c * (.84 + .28 * weave)[..., None])[part]
    rough[part] = np.clip(.95 - .17 * rub - .27 * damp + .04 * fold - .12 * dust * (1 - fold) + .06 * (weave - .5) - .05 * seam, .5, .98)[part]
    height[part] = ((weave - .5) * 3.2 + (mid - .5) * 26 + (fine - .5) * 7 - fold * 9 + seam * 4)[part]          # folds and lumps of the filling
    part = k == BAR
    # magnesium: grey-white crust of oxide that is no metal, metal only where it is rubbed off, on the edges first
    crust = step(.46, .52, fine * .6 + mid * .4 - .16 * np.exp(-(inside / .010) ** 2))
    pit = step(.58, .74, grit * .6 + fine * .4)
    c = over(flat(lin(158, 158, 153), size), lin(128, 126, 120), step(.40, .70, grit))
    c = over(c, over(flat(lin(122, 119, 112), size), lin(84, 79, 73), step(.40, .70, mid)), crust)
    c = over(c, lin(46, 42, 40), pit * (.35 + .5 * crust))
    colour[part], metal[part] = c[part], (.95 * (1 - crust) * (1 - .9 * pit))[part]
    rough[part] = np.clip(.34 + .48 * crust + .14 * pit + .08 * (grit - .5), 0, 1)[part]
    height[part] = ((mid - .5) * 7 + (fine - .5) * 4 + crust * 1.8 - pit * 5 - 3 * np.exp(-(inside / .008) ** 2))[part]

    # ---- corrugated iron: waves of 9 cm, zinc that is dull where it is left, rust that runs down from the laps, old camouflage paint
    part = np.isin(k, (SHEET, CUT))
    wave = np.sin(p[..., 0] * 2 * math.pi / .09)
    lap = np.exp(-(((p[..., 0] + 2.2) % .88) / .05) ** 2)
    run = n(p + 5, 9, 3, stretch=(1, 7, 1))
    c = over(flat(lin(98, 96, 78), size), lin(80, 69, 53), step(.45, .6, big))                       # field-grey-green and brown paint
    rust = np.clip(step(.44, .66, run * .6 + mid * .4 + .10 * lap) + step(.6, .72, fine) * .5, 0, 1)
    c = over(c, over(flat(lin(108, 67, 45), size), lin(72, 47, 35), step(.4, .7, fine)), rust * .92)
    zinc = step(.56, .66, fine * .5 + n(p + 9, 3.5) * .5) * (1 - rust) + (k == CUT) * step(.35, .6, fine)
    zinc = np.clip(zinc, 0, 1)
    c = over(c, lin(120, 121, 116), zinc * .85)
    c = over(c, lin(34, 30, 30), step(.35, .0, pos[..., 0] + 2.6) * step(.5, .7, mid) * .5)            # soot at the door
    c = c * (.86 + .14 * wave)[..., None]
    colour[part], metal[part], rough[part] = c[part], (step(.3, .7, zinc) * .95)[part], np.clip(.64 + .28 * rust - .22 * zinc, 0, 1)[part]
    dent = step(.60, .80, n(p + 15, 4.5))
    height[part] = (wave * 11 * (1 - .5 * dent) - dent * 14 + (fine - .5) * 4 + rust * (grit - .3) * 3.5 + lap * 6)[part]   # dents, rust pits, laps

    mud = step(.62, .25, pos[..., 2] + .35 * (world - .5)) * step(.35, .6, mid) * (~np.isin(k, (COAL, BAR)))
    colour = over(colour, own(78, 58, 42) * 1.0, mud * .65)
    metal, rough = metal * (1 - mud * .8), rough * (1 - mud) + .94 * mud
    colour *= (.52 + .48 * ao)[..., None] * (.90 + .2 * grit)[..., None]
    normal = normal_map(height, px, known, 1.9)
    far = nd.distance_transform_edt(~known) > 12
    colour[far], rough[far], metal[far], ao[far] = 0, 0, 0, 0
    save("Story", colour, normal, np.stack([ao, np.where(far, 0, np.clip(rough, .12, 1)), np.clip(metal, 0, 1)], -1))
    print("story atlas %.0f px per metre" % px)


def wood():
    """1024: U 0..0.42 burnt fruit wood, 0.44..0.74 the lime-washed foot, 0.77..0.99 a broken end; V repeats every metre."""
    s = 1024
    v, u = np.mgrid[0:s, 0:s].astype(np.float32) / s
    v = 1 - v
    lime, end = (u > .43) & (u < .755), u >= .755
    turn = np.where(lime, (u - .44) / .30, u / .42) * 2 * math.pi
    w = v * 2 * math.pi
    p = np.stack([np.cos(turn) * .10 + np.cos(w) * .16, np.sin(turn) * .10 + np.sin(w) * .11, np.cos(w) * .13 - np.sin(turn) * .10 + np.sin(w) * .16], -1) + lime[..., None] * 3.0
    n = Noise3(64)
    big, mid, fine, grit = n(p, 8), n(p + 4, 24), n(p + 8, 70), n(p + 2, 200, 2)
    crack = np.abs(np.sin(7 * turn + (mid - .5) * 9 + np.sin(2 * w + big * 6) * 1.2))     # bark that opened along the trunk
    open_ = step(.34, .08, crack)
    c = over(flat(lin(112, 96, 80), (s, s)), lin(78, 62, 50), step(.35, .7, fine))
    burnt = step(.48, .62, big * .6 + mid * .4)
    c = over(c, lin(34, 29, 28), burnt * .9)                                                          # char, with ash on its scales
    c = over(c, lin(140, 130, 116), burnt * step(.60, .72, fine) * .7)
    c = over(c, lin(96, 60, 38), step(.66, .78, mid) * (1 - burnt) * .8)
    wash = lime * step(.36, .52, fine * .4 + big * .6 + .10) * (1 - open_ * .8)
    c = over(c, over(flat(lin(176, 166, 146), (s, s)), lin(140, 126, 104), step(.4, .7, mid)), wash * .92)
    c = over(c, lin(24, 19, 18), open_ * .8)
    split = n(np.stack([u * 26, v * 1.5, u * 0], -1), 6)
    c = np.where(end[..., None], over(flat(lin(150, 118, 82), (s, s)), lin(70, 48, 34), step(.35, .7, split)), c)
    c *= (.88 + .24 * grit)[..., None]
    height = np.where(end, (split - .5) * 8, -open_ * 11 + (mid - .5) * 9 + (fine - .5) * 4 + wash * 1.2)
    normal = normal_map(np.concatenate([height] * 3, 0), 900, np.ones((3 * s, s), bool), .6)[s:2 * s]
    for edge in (.43, .755):
        normal[np.abs(u - edge) < .004] = (0, 0, 1)
    ao = np.clip(1 - .55 * open_ - .2 * (1 - fine), 0, 1)
    rough = np.clip(.88 + .12 * (fine - .5) - .20 * burnt * step(.7, .5, fine) + .06 * wash, 0, 1)
    save("DeadWood", c, normal, np.stack([ao, rough, np.zeros_like(ao)], -1))


if __name__ == "__main__":
    def old():
        soil("SoilOld")

    for work in (soil, old, story, wood):
        if work.__name__ in sys.argv[1:] or len(sys.argv) == 1:
            work()
