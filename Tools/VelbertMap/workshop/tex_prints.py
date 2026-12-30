"""What tank tracks leave in the mud of the yard, 4 x 4 layout of M_BerlinRubbleDecal: T_VEL_WS_Print_BCO (colour, opacity) and _NRS (normal xy, roughness, piece mask).

    python tex_prints.py      cells: 0-3 broken prints, 4-5 prints filled with mud and cinder, 6-7 one side only, 8-9 smeared turns, 10-12 churned ground, 13-14 truck tyres, 15 thrown clods and cinder
No cell shows a whole strip: a print is there where the ground was wet, links are clear for a metre at most, and nothing has a border. Look: V:/RR_Velbert/workshop/pics/prints.jpg
"""
import numpy as np
from PIL import Image

from tex_decals import N, R, X, Y, cell
from tex_gen import OUT, blur, fbm, mix, rgb, rng, step

DRY, MUD, WET, CINDER = (rgb(66, 55, 43), rgb(84, 70, 54)), (rgb(52, 42, 31), rgb(72, 58, 43)), rgb(39, 31, 23), rgb(38, 34, 31)          # the yard film q2: darker mud lay there as black holes


def ground(seed):
    """Colour and relief of turned earth."""
    g, f = fbm(N, 70, seed, 4), fbm(N, 9, seed + 1, 5)
    clods = blur(step(.47, .78, fbm(N, 26, seed + 2, 5, .6)), 1.2) * step(.35, .6, f) * 1.3      # soft flanks: steep ones were thin black cracks in the yard film q2
    cinder = step(.62, .70, fbm(N, 95, seed + 3, 2)) * step(.45, .62, fbm(N, 6, seed + 4, 4))
    return g, f, clods, cinder


def paint(a, seed, depth, wet, links=0.0, extra=0.0):
    """a: how much of the ground is turned; depth: how deep it is pressed."""
    g, f, clods, cinder = ground(seed)
    col = mix(mix(DRY[0], DRY[1], g), mix(MUD[0], MUD[1], .6 * g + .4 * f), np.clip(depth * 1.3, 0, 1))
    col = mix(col, CINDER * (.8 + .7 * g)[..., None], cinder * .8)
    col = mix(col, WET, wet)
    h = -5.5 * depth + 3.5 * links + 4.5 * clods * (1 - wet) * a + 2.6 * g * (1 - .8 * wet) + extra
    return cell(col * (1 - .22 * step(.0, 1.0, links * -1 + depth))[..., None], a, h, mix(.93 - .12 * g, .42 + .14 * f, wet), np.clip(a, 0, 1))


def lanes(seed, half, centre, wobble=.05):
    """Distance from the middle of the nearer lane in half widths, which side, place along."""
    r = rng(seed)
    sway = wobble * (fbm(N, 3, seed + 5, 3, .5, (1.0, .01)) - .5) * 2
    x = X + sway + .02 * np.sin(Y * 3 + r.uniform(0, 6))
    edge = .55 * (fbm(N, 16, seed + 6, 5, .6) - .5) + .25 * (fbm(N, 60, seed + 7, 3) - .5)      # ragged, never a line
    return np.abs(np.abs(x) - centre) / half + edge, x > 0


def prints(seed, fill=0.0, sides=(1.0, 1.0), tyre=False):
    half, centre = (.10, .52) if tyre else (.165, .70)
    d, right = lanes(seed, half, centre)
    there = np.where(right, sides[1], sides[0])
    pieces = np.zeros((N, N))                                                  # each lane keeps its own stretches, 0.8 to 2 m, with soft ends
    r = rng(seed + 8)
    for side in (0, 1):
        k = np.zeros((N, N))
        for _ in range(2):
            at, long = r.uniform(-.6, .6), r.uniform(.22, .48)
            k = np.maximum(k, step(1.25, .55, np.abs(Y - at) / long + .7 * (fbm(N, 7, seed + 9 + side, 4) - .5)))
        pieces = np.where(right == bool(side), k, pieces)
    body = step(1.12, .72, d) * pieces * there * step(1.0, .80, np.abs(Y))
    clear = step(.50, .66, fbm(N, 5, seed + 12, 4)) * (1 - fill)                 # where the links can be read
    p = (Y * (19 if tyre else 13) + .10 * (fbm(N, 12, seed + 13, 3) - .5) + (np.abs(np.abs(X) - centre) * 9 if tyre else 0)) % 1
    bars = step(.18, .34, p) * step(.98, .80, p) * clear * body
    wet = body * step(.58, .72, fbm(N, 6, seed + 14, 4)) * (1 - bars) * (.9 - .5 * fill)
    around = step(1.9, .9, d) * pieces * there * step(.50, .72, fbm(N, 24, seed + 15, 4)) * step(1.0, .75, np.abs(Y))       # mud thrown out beside it, in crumbs
    a = np.maximum(body * (.76 + .24 * fbm(N, 18, seed + 16, 4)) * (1 - .35 * fill), around * .55)
    return paint(a, seed + 20, body * (.95 - .5 * fill), wet, bars)


def turn(seed):
    """A tank turning on the spot: broad arcs dragged over each other, mud pushed to the outside."""
    a, depth = np.zeros((N, N)), np.zeros((N, N))
    r = rng(seed)
    for k in range(5):
        cx, cy = r.uniform(-1.5, -1.1), r.uniform(-.5, .5)
        rad, ang = np.hypot(X - cx, Y - cy), np.arctan2(Y - cy, X - cx)
        at, half = r.uniform(.75, 2.0), r.uniform(.14, .26)
        drag = fbm(N, 5, seed + 3 * k, 4)
        m = step(1.15, .4, np.abs(rad - at) / half + .8 * (drag - .5)) * step(1.2, .5, np.abs(ang - r.uniform(-.25, .25)) / r.uniform(.35, .6))
        lines = blur(r.random((N, N)), .8)[np.clip((rad * 95 + 2.2 * drag).astype(int), 0, N - 1), np.clip((ang * 14 + 60 + 6 * drag).astype(int), 0, N - 1)]
        lines = step(.40, .62, blur(lines, 2.2)) * fbm(N, 9, seed + 60 + k, 4) * 1.5                       # scratches of uneven width that begin and end anywhere: even waves looked like a comb
        a, depth = np.maximum(a, m * (.50 + .28 * lines)), np.maximum(depth, m * (.38 + .34 * lines))
    rim = step(1.0, .62, R + .35 * (fbm(N, 6, seed + 30, 5) - .5))
    wet = depth * step(.60, .75, fbm(N, 6, seed + 31, 4)) * rim
    return paint(a * rim, seed + 32, depth * rim, wet)


def churned(seed):
    """Ground in front of a gate: everything driven over in all directions, puddles in the ruts."""
    r = rng(seed)
    rim = step(.98, .30, R + .75 * (fbm(N, 5, seed, 6, .6) - .5)) * step(.96, .60, R)
    depth, bars = .25 * fbm(N, 8, seed + 1, 5), np.zeros((N, N))
    for k in range(11):
        t, off = r.uniform(0, np.pi), r.uniform(-.6, .6)
        u, v = X * np.cos(t) + Y * np.sin(t), -X * np.sin(t) + Y * np.cos(t)
        v = v - off + .08 * np.sin(u * 3 + k)
        m = step(1.25, .35, np.abs(v) / .08 + 1.5 * (fbm(N, 14, seed + 40 + k, 5, .6) - .5)) * step(1.35, .2, np.abs(u - r.uniform(-.4, .4)) / r.uniform(.25, .5) + .9 * (fbm(N, 9, seed + 80 + k, 4) - .5))
        p = (u * 26) % 1
        bars = bars * (1 - m) + m * m * step(.2, .4, p) * step(1.0, .8, p) * step(.52, .68, fbm(N, 6, seed + 60 + k, 3))      # the last one over it wipes out the older ones
        depth = np.maximum(depth * (1 - .5 * m), m * r.uniform(.45, .85))
    depth = np.clip(blur(depth, 5) * .8 + .28 * fbm(N, 22, seed + 5, 4), 0, 1)     # trodden and rained on: soft banks, no comb
    wet = step(.62, .80, fbm(N, 7, seed + 2, 5)) * step(.7, .35, R) * depth
    a = rim * (.72 + .28 * np.clip(depth + .4 * fbm(N, 16, seed + 3, 4), 0, 1))
    return paint(a, seed + 4, (.30 + .55 * depth) * rim, wet * rim * .55)                       # no bars of links: ribs in the mud


def thrown(seed):
    g, f, clods, cinder = ground(seed)
    m = np.maximum(clods, cinder) * step(1.0, .3, R + .7 * (f - .5))
    return paint(np.clip(m * .95 + .25 * step(.8, .2, R + .5 * (f - .5)), 0, 1), seed, .3 * m, np.zeros((N, N)), extra=5 * m)


CELLS = [prints(101), prints(127), prints(153), prints(179), prints(205, .75), prints(231, .85), prints(257, .1, (1.0, .15)), prints(283, .25, (.25, 1.0)),
         turn(311), turn(353), churned(401), churned(433), churned(467), prints(501, .1, tyre=True), prints(533, .5, tyre=True), thrown(571)]


def sheet(i):
    return (np.vstack([np.hstack([CELLS[r * 4 + c][i] for c in range(4)]) for r in range(4)]) * 255 + .5).clip(0, 255).astype(np.uint8)


if __name__ == "__main__":
    b, n = sheet(0), sheet(1)
    Image.fromarray(b, "RGBA").save(OUT + "T_VEL_WS_Print_BCO.png"), Image.fromarray(n, "RGBA").save(OUT + "T_VEL_WS_Print_NRS.png")
    base = mix(rgb(64, 55, 44), rgb(86, 74, 58), np.tile(fbm(N, 60, 1, 4), (4, 4))) * 255
    k = b[..., 3:] / 255.
    nxy = n[..., :2] / 127.5 - 1
    lit = np.clip(.8 + .9 * (-nxy[..., :1] - nxy[..., 1:2]) * k, .3, 1.7)
    Image.fromarray(np.clip((base * (1 - k) + b[..., :3] * k) * lit, 0, 255).astype(np.uint8)).resize((1400, 1400)).save("V:/RR_Velbert/workshop/pics/prints.jpg", quality=90)
    print("alpha", [round(float(c[0][..., 3].mean()), 2) for c in CELLS])
