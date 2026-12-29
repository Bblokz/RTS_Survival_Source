"""Everything of a lie that is not a hall: ring track, siding with still wagons, chimneys, light posts, switch post, yard, painted ground, and the lamp of the opening film.
parts(lie) -> {mesh name: (Kit, (east, north) of its pivot from the middle of the lie)}. Positions in the plan are metres before the scale of the lie."""
import random

from kitlib import *

import decoy_layout as DL
import winding
from decoy_kit import STYLE

# posts of the light strings: chains of (east, north). Free lanes between the halls; nothing hangs over the ring.
CHAINS = [[(-7, -46), (-7, -34), (-7, -22), (-9, -10), (-10, 1), (-24, -3), (-38, -3), (-52, -3), (-63, 6)], [(8, -8), (20, -11), (34, -11), (48, -11), (60, -2), (61, 14), (56, 28)],
          [(-10, 1), (-5, 14), (-5, 31), (8, 37), (22, 38), (36, 36)]]
SWITCH = (0.0, 9.0)                                                              # north edge of the open square, front to the player
SIDING = DL.SIDING                                                    # north, from east, to east
TROUGHS = [(-57, 2, 0.3), (-10, 30, 1.2), (28, -9, 0), (52, -20, .8), (-55, -30, 2.2), (14, 40, .2), (-20, 32, 0)]
from lie_craters import CRATERS  # noqa: E402
ROADS = [[(0, -72), (0, -50), (-1, -30), (0, -12), (0, 2)], [(-70, -4), (-46, -4), (-20, -3), (0, -4), (26, -12), (52, -13), (70, -6)], [(0, 2), (-3, 16), (-3, 32), (12, 42), (34, 41)]]


def ribbon(k, name, pts, width, tile, z=.035, heights=(0, 0), step=3.0, closed=False, tongue=0.0):
    """Strip of the ground sheet along a line; heights = profile across; tongue = metres over which both ends run out round instead of a straight cut."""
    P = [V(*p) for p in pts] + ([V(*pts[0])] if closed else [])
    line, acc = [], [0.0]
    for a, b in zip(P, P[1:]):
        n = max(1, round(np.linalg.norm(b - a) / step))
        line += [lerp(a, b, i / n) for i in range(n)]
    line.append(P[-1])
    if not closed and len(line) > 4:                                             # soften the corners
        for _ in range(6):
            line = [line[0]] + [(p + 2 * q + r) / 4 for p, q, r in zip(line, line[1:], line[2:])] + [line[-1]]
    for a, b in zip(line, line[1:]):
        acc.append(acc[-1] + np.linalg.norm(b - a))
    x, y, w, h = GROUND[name]
    m, n = len(line) - 1, len(heights) - 1
    scale = max(1, round(acc[-1] / tile)) / acc[-1] if closed else 1 / tile

    def side(i):
        a, b = (line[i - 1 if i else m - 1], line[(i + 1) if i < m else 1]) if closed else (line[max(0, i - 1)], line[min(m, i + 1)])
        d = unit(b - a)
        return V(-d[1], d[0])
    S = [side(i) for i in range(m + 1)]

    def fn(u, v):
        i = min(m, int(round(u * m)))
        end = 1.0 if closed or not tongue else math.sqrt(max(.01, min(1.0, min(acc[i], acc[-1] - acc[i]) / tongue)))
        p = line[i] + S[i] * (v - .5) * width * end
        return p[0], p[1], z + float(np.interp(v * n, range(n + 1), heights))
    k.sheet(fn, m, n, lambda u, v: (acc[min(m, int(round(u * m)))] * scale, 1 - (y + h - 2 - (h - 4) * v) / 2048), "Ground", None, .5)
    return acc[-1]


# ------------------------------------------------------------------ track
def rails(k, pts, closed, gauge=DL.GAUGE / 100, top=DL.RAIL_TOP / 100):
    P = [V(*p) for p in pts]
    n = len(P)
    y, h = METAL["rail"]
    prof = [(-.055, -.10, 88), (-.012, -.088, 80), (-.012, -.03, 44), (-.03, -.022, 40), (-.03, 0, 34), (.03, 0, 6), (.03, -.022, 0), (.012, -.03, 44), (.012, -.088, 80), (.055, -.10, 88)]
    for s in (-1, 1):
        off = s * (gauge / 2 + .03)
        pts_, fs, uvs, acc = [], [], [], 0.0
        for i in range(n + (1 if closed else 0)):
            a, b = (P[(i - 1) % n], P[(i + 1) % n]) if closed else (P[max(0, i - 1)], P[min(n - 1, i + 1)])
            d = unit(b - a)
            nrm = V(-d[1], d[0])
            c = P[i % n] + nrm * off
            pts_ += [(*(c + nrm * q), top + z) for q, z, _ in prof]
            if i:
                L = np.linalg.norm(P[i % n] - P[i - 1])
                for j in range(len(prof) - 1):
                    m = len(prof)
                    fs.append(((i - 1) * m + j, (i - 1) * m + j + 1, i * m + j + 1, i * m + j))
                    va, vb = 1 - (y + prof[j][2] + .5) / 2048, 1 - (y + prof[j + 1][2] + .5) / 2048
                    uvs.append([(acc / 4.096, va), (acc / 4.096, vb), ((acc + L) / 4.096, vb), ((acc + L) / 4.096, va)])
                acc += L
        k.add(pts_, fs, uvs, "Metal", (0, 0, k.tone()), False)


def sleepers(k, pts, closed, st, spacing=.65, top=DL.RAIL_TOP / 100):
    P = [V(*p) for p in pts] + ([V(*pts[0])] if closed else [])
    seg = [np.linalg.norm(b - a) for a, b in zip(P, P[1:])]
    total, r = sum(seg), k.rng
    n = round(total / spacing)
    for q in range(n):
        s, i = q * total / n, 0
        while s > seg[i] and i < len(seg) - 1:
            s -= seg[i]
            i += 1
        d = unit(P[i + 1] - P[i])
        c, nrm = P[i] + d * s, V(-d[1], d[0])
        o, e = r.uniform(-.06, .06), .9 + r.uniform(-.06, .06)
        t = d * r.uniform(-.03, .03)
        z = top - .10 - .065
        k.board((*(c - nrm * e + nrm * o - t), z), (*(c + nrm * e + nrm * o + t), z), .2, .13, (0, 0, 1), r.choice(st["beam"] + ("beam_old",)))
        if q % 2 == 0:                                                           # chairs with bolts
            for s_ in (-1, 1):
                p = c + nrm * s_ * .53
                k.board((*(p - nrm * .13), z + .07), (*(p + nrm * .13), z + .07), .16, .02, (0, 0, 1), "rail", slot="Metal")


def ring_arcs(lie, arcs=6):
    pts = [(e / 100, n / 100) for n, e in DL.ring(lie, 144)]
    out, m = {}, 144 // arcs
    for a in range(arcs):
        k = Kit(lie * 1000 + a)
        k.age = STYLE[lie]["age"]
        part = [pts[i % 144] for i in range(a * m, (a + 1) * m + 1)]
        c = sum(V(*p) for p in part) / len(part)
        part = [tuple(V(*p) - c) for p in part]
        ribbon(k, "ballast", part, 3.1, 12.3, .02, (0, .10, .12, .115, .12, .10, 0), 2.4)
        rails(k, part, False)
        sleepers(k, part, False, STYLE[lie])
        out["Track_%d%s" % (lie, "ABCDEF"[a])] = (k, tuple(c))
    return out


def crossing(k, x, y, st, w=5.0):
    """Boards between the rails where the road crosses; the rails run east-west there."""
    r = k.rng
    for q in (-1.05, -.82, -.32, -.10, .12, .34, .86, 1.09):
        k.board((x - w / 2 + r.uniform(-.1, .1), y + q, .185), (x + w / 2 + r.uniform(-.1, .1), y + q, .185), .205, .07, (0, 0, 1), r.choice(st["board"]))


def siding(lie):
    n0, a, b = (q * DL.S[lie] for q in SIDING)
    k = Kit(lie * 1000 + 40)
    st = STYLE[lie]
    k.age = st["age"] - .1
    c = V((a + b) / 2, n0)
    pts = [(a + (b - a) * i / 8 - c[0], .06 * math.sin(i)) for i in range(9)]
    ribbon(k, "cinder", pts, 2.6, 12.3, .02, (0, .10, .115, .10, 0))
    rails(k, pts, False)
    sleepers(k, pts, False, st, .72)
    for s in (-1, 1):                                                            # buffer stops of old sleepers
        x = s * (b - a) / 2
        for y in (-.6, .6):
            k.board((x, y, -.2), (x, y, 1.25), .2, .16, (s, 0, 0), "beam_old")
            k.board((x + s * 1.1, y, .05), (x + s * .1, y, .95), .16, .12, (0, 1, 0), "beam_old")
        k.board((x - s * .12, -.95, .95), (x - s * .12, .95, .95), .26, .14, (s, 0, 0), "red")
    return {"Siding_%d" % lie: (k, tuple(c))}


def wagon(kind, seed):
    """Still wagons. 0 flat with canvas ingots, 1 board wagon with a cloth load, 2 ladle of a barrel with a painted glow. Origin on the hill under the middle, runs east-west."""
    k = Kit(seed)
    k.age = .4
    r, top = k.rng, DL.RAIL_TOP / 100
    for x in (-1.05, 1.05):
        k.pole((x, -.62, top + .26), (x, .62, top + .26), .045, .045, "pole_tar", sides=6)
        for y in (-1, 1):
            for w, t, z in ((.27, .10, 0), (.32, .025, -.055)):                  # tread and flange
                n, c, v = 14, V(x, y * (.53 + z), top + .26), []
                cu, cv, cr = (r.randrange(8) * 256 + 128) / 2048, 1 - (1536 + 128) / 2048, 118 / 2048
                ring = [V(math.cos(6.2832 * i / n) * w, 0, math.sin(6.2832 * i / n) * w) for i in range(n)]
                for s in (-1, 1):
                    k.add([c + p + V(0, s * t / 2, 0) for p in ring], [tuple(range(n))], [[(cu + cr * math.cos(6.2832 * i / n), cv + cr * math.sin(6.2832 * i / n)) for i in range(n)]], "Metal", (0, 0, .35), out=V(0, s, 0))
                pts = [c + p + V(0, s * t / 2, 0) for s in (-1, 1) for p in ring]
                k.add(pts, [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)], [[(i / 9, 1 - 1800 / 2048), ((i + 1) / 9, 1 - 1800 / 2048), ((i + 1) / 9, 1 - 1826 / 2048), (i / 9, 1 - 1826 / 2048)] for i in range(n)], "Metal", (0, 0, .5), True, out="solid")
            k.board((x - .22, y * .72, top + .26), (x + .22, y * .72, top + .26), .3, .08, (0, y, 0), "ends", u0=.55)      # axle box with bolts
    L = 1.85
    for y in (-.66, .66):
        k.board((-L, y, top + .56), (L, y, top + .56), .2, .12, (0, y, 0), "beam_old")
    for s in (-1, 1):
        k.board((s * L, -.8, top + .56), (s * L, .8, top + .56), .24, .12, (s, 0, 0), "red")
        k.pole((s * L, 0, top + .56), (s * (L + .28), 0, top + .56), .06, .09, "pole_tar", sides=8)
        k.rope((s * (L + .1), .14, top + .5), (s * (L + .12), .18, top + .16), 0, .025, "wire")
    for i in range(9):
        k.board((-L + .2 + i * .43, -.86, top + .69), (-L + .2 + i * .43, .86, top + .69), .40, .05, (0, 0, 1), r.choice(("old0", "old1", "old2", "tar0")))
    z = top + .72
    if kind == 0:
        for i in range(3):                                                       # "ingots": painted cloth over boxes of laths
            x = -1.15 + i * 1.15
            for s in (0, 1):
                y = -.4 + s * .8
                bx, by, h, u0 = .42, .32, .72 + r.uniform(-.06, .06), r.random()
                c = [(x - bx, y - by), (x + bx, y - by), (x + bx, y + by), (x - bx, y + by)]
                for p, q in zip(c, c[1:] + c[:1]):
                    k.sheet(lambda u, v: (lerp(p[0], q[0], u) * 1.0 + .03 * math.sin(6 * v + u * 3), lerp(p[1], q[1], u), z + v * h), 2, 2, lambda u, v: (u0 + u * .1, 1 - (614 + 130 * (1 - v)) / 2048), "Paint", None, .3)
                k.sheet(lambda u, v: (lerp(x - bx, x + bx, u), lerp(y - by, y + by, v), z + h - .05 * math.sin(math.pi * u) * math.sin(math.pi * v)), 2, 2, lambda u, v: (u0 + u * .1, 1 - (780 + 100 * v) / 2048), "Paint", None, .25)
    elif kind == 1:
        for y in (-.84, .84):
            for q in range(3):
                k.board((-L, y, z + .12 + q * .24), (L + r.uniform(-.1, .02), y, z + .12 + q * .24 + r.uniform(-.02, .02)), .225, .04, (0, y, 0), r.choice(("old1", "old3", "green", "red")))
            for x in (-1.5, 0, 1.5):
                k.board((x, y * 1.045, z - .1), (x, y * 1.045, z + .78), .12, .04, (0, y, 0), "ends", u0=.52 + r.random() * .3)
        for x in (-L, L):
            for q in range(3):
                k.board((x, -.8, z + .12 + q * .24), (x, .8, z + .12 + q * .24), .225, .04, (x, 0, 0), r.choice(("old1", "old3")))
        k.sheet(lambda u, v: (lerp(-L, L, u), lerp(-.82, .82, v), z + .62 + .42 * math.sin(math.pi * u) ** .6 * math.sin(math.pi * v) ** .6 * (1 + .25 * math.sin(9 * u + 4 * v)) if 0 < u < 1 and 0 < v < 1 else z + .6), 9, 5, lambda u, v: (u * .7, .82 - v * .17), "Felt", None, .1)
        for x in (-1, .2, 1.2):
            k.rope((x, -.86, z + .6), (x + .1, .86, z + .6), -.42, .02, segs=6)
    else:
        for y in (-.6, .6):
            k.board((-.55, y, z), (0, y, z + 1.05), .14, .08, (0, y, 0), "ends", u0=.55)
            k.board((.55, y, z), (0, y, z + 1.05), .14, .08, (0, y, 0), "ends", u0=.7)
        for i, (rr, zz) in enumerate(((.46, .25), (.52, .62))):
            k.barrel((0, 0, z + zz), r=rr, h=.42, kind=(0, 1)[i])
        embers(k, lambda u, v: (.47 * v * math.cos(6.2832 * u), .47 * v * math.sin(6.2832 * u), z + 1.04 + .03 * math.sin(12 * u) * v), 12, 2, lambda u, v: 1 - .6 * v, 2.0)
        k.pole((0, -.75, z + 1.0), (0, .75, z + 1.0), .05, .05, "pole_tar", sides=6)
    return k


# ------------------------------------------------------------------ chimneys
def chimney(lie, i, fallen=False):
    """Barrels or tin round a mast, 22 m (18 m in the small lie), guyed three ways."""
    k = Kit(lie * 1000 + 60 + i)
    st, r = STYLE[lie], k.rng
    k.age = st["age"]
    H, kind = 22.0 * (1 if lie < 3 else .8), (i + lie) % 3
    if not fallen:
        k.pole((0, 0, -.5), (0, 0, H * .52), .16, .13, st["pole"][0])
        k.pole((.2, 0, H * .47), (.05, 0, H - .5), .13, .1, st["pole"][0])
    n = int(H / .87)
    lean = V(r.uniform(-.25, .25), r.uniform(-.25, .25), 0)

    def c(z):
        return lean * (z / H) ** 2 + V(.05 * math.sin(z * .9 + i), .05 * math.sin(z * .7), 0)
    for q in range(4):                                                           # base: painted cloth round a box frame
        a, b = [V(1.15 * x, 1.15 * y, 0) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1), (-1, -1))[q:q + 2]]
        if fallen and q in (1, 2):
            continue
        k.pole(a - V(0, 0, .3), a + V(0, 0, 2.7), .08, .07, r.choice(st["pole"]), sides=6)
        k.sheet(lambda u, v: lerp(a, b, u) * (1.04 - .06 * math.sin(math.pi * u) * math.sin(math.pi * v)) + V(0, 0, .1 + v * 2.5), 4, 4, lambda u, v: (.25 * q + u * .45, v * .49), "Cloth", lambda u, v: .3 * (1 - v) * math.sin(math.pi * u), .35 if not fallen else .02)
        k.board(a * 1.06 + V(0, 0, 2.62), b * 1.06 + V(0, 0, 2.62), .2, .06, a + b, r.choice(st["board"]))

    def drum(p, ax, q, z0, L):
        """One length of the stack: barrels, or tin rolled round hoops."""
        band = (kind == 0) or (kind == 2 and (z0 < H * .45 or z0 > H * .8))
        if band:
            for t in range(max(1, round(L / .87))):
                k.barrel(p + ax * t * .87, ax, .42 if z0 < H * .5 else .36, .88, 0 if (r.random() < .62) else r.randrange(3), dent=.05 if not fallen else .22)
            return
        R, m, zone, x = .47 if z0 < H * .5 else .41, 10, r.randrange(4), unit(np.cross(ax, V(.31, .9, .1)))
        y, v0, v1 = np.cross(ax, x), 1 - 6 / 2048, 1 - 762 / 2048
        sq = 1 if not fallen else .72
        k.sheet(lambda u, v: p + (x * math.cos(6.2832 * u) + y * math.sin(6.2832 * u) * sq) * R * (1 + .012 * math.sin(40 * u)) + ax * L * v * 1.03, m, 3, lambda u, v: ((zone + .02 + .96 * abs(2 * u - 1)) / 4, lerp(v1, v0, v)), "Metal", None)
        k.sheet(lambda u, v: p + (x * math.cos(6.2832 * u) + y * math.sin(6.2832 * u) * sq) * (R + .025) + ax * (L - .12 + v * .16), m, 1, lambda u, v: (.55 + u * .4, 1 - (TIMBER["ends"][0] + 34 + 60 * v) / 2048), "Timber", None, .4)

    if not fallen:
        z = 2.7
        while z < H - .6:
            L = .87 * 2
            drum(c(z) + V(0, 0, z), V(0, 0, 1), 0, z, L)
            z += L
        for z, d in ((H * .48, 5.0 * (.8 if lie == 3 else 1)), (H * .88, 7.0 * (.8 if lie == 3 else 1))):
            for q in range(3):
                a = q * 2.0944 + .5 + i
                guy(k, c(z) + V(0, 0, z) + V(math.cos(a), math.sin(a), 0) * .4, (math.cos(a) * d, math.sin(a) * d, 0), .026)
        k.pole(V(.62, 0, 2.7) + c(3), V(.62, 0, H - 1) + c(H), .035, .035, "pole_new", sides=5)
        for q in range(int((H - 4) / .8)):
            z = 3.2 + q * .8
            k.board(c(z) + V(.4, -.14, z), c(z) + V(.4 + .36, .14, z), .06, .03, (0, 0, 1), "new1")
        sm = 1 - (CHAR["ash"][0] + 300) / 2048
        k.sheet(lambda u, v: c(H) + V(.43 * math.cos(6.2832 * u), .43 * math.sin(6.2832 * u), H - 1.4 + v * 1.4 + .02), 10, 1, lambda u, v: (u * .6, sm + v * .1), "Char", None, .2)   # soot at the mouth
    else:
        a = DL.fall_angle(lie, i)
        d = V(math.cos(a), math.sin(a), 0)
        k.char = (0, 1)
        k.pole((0, 0, -.5), (0, 0, H * .3), .16, .13)
        k.char = None
        flat(k, "scorch", 0, 0, 7, 6.4, a, .03)
        z = 1.2
        while z < H - 1:
            t = 1.74
            if r.random() > .22:
                w = V(-d[1], d[0], 0) * r.uniform(-.5, .5) * (z / H + .3)
                ax = unit(d + V(r.uniform(-.35, .35), r.uniform(-.35, .35), 0))
                drum(d * z + w + V(0, 0, .36 + (.5 if r.random() < .15 else 0)), ax, 0, z, t)
            z += t * 1.02
        k.pole(d * 1.5 + V(0, 0, .5), d * H * .6 + V(.5, .3, .12), .12, .08, "pole", "Char")
        for q in range(9):
            p, an = d * r.uniform(.5, H * .7) + V(r.uniform(-1.5, 1.5), r.uniform(-1.5, 1.5), .05), r.uniform(0, 6.28)
            k.board(p, p + V(math.cos(an), math.sin(an), r.uniform(0, .15)) * r.uniform(.8, 2.4), .15, .03, (0, 0, 1), "board%d" % r.randrange(3), "Char")
        k.rope(d * 3 + V(1, .4, .04), d * H * .7 + V(-1.2, 1, .04), -.0, .024, segs=5)
    return k


# ------------------------------------------------------------------ light strings
POST_H = 5.6


def lights(lie, fallen=False):
    s, st = DL.S[lie], STYLE[lie]
    k = Kit(lie * 1000 + 80)
    k.age = st["age"]
    r, heads, bulbs = k.rng, {}, []
    if fallen:
        k.char = (0, .55)
    for ch in CHAINS:
        for p in ch:
            if p in heads:
                continue
            x, y, h = p[0] * s, p[1] * s, POST_H * r.uniform(.94, 1.06)
            lean = V(r.uniform(-.3, .3), r.uniform(-.3, .3), 0)
            k.pole((x, y, -.4), V(x, y, h) + lean, .13, .10, r.choice(st["pole"]))
            top = V(x, y, h - .25) + lean
            heads[p] = top
            if fallen:
                continue
            k.board(top + V(-.45, -.12, 0), top + V(.45, -.12, r.uniform(-.05, .05)), .12, .07, (0, -1, 0), r.choice(st["board"]))
            for q in (-.36, .36):                                               # porcelain knobs
                k.bulb(top + V(q, -.12, .06), .035, False)
            if r.random() < .5:
                a = r.uniform(0, 6.28)
                guy(k, top, (x + 2.2 * math.cos(a), y + 2.2 * math.sin(a), 0), .022)
            else:
                k.board((x + .5, y, .02), (x, y, 1.2), .12, .06, (0, 1, 0), r.choice(st["board"]))
    k.char = None
    for ch in CHAINS:
        for a, b in zip(ch, ch[1:]):
            p, q = heads[a], heads[b]
            if not fallen:
                bulbs += string_lights(k, p, q, .55, 1.9, .11, .02)
            else:                                                               # wires on the ground, a few bulbs still on them
                m = lerp(p, q, .5) * V(1, 1, 0) + V(r.uniform(-1.5, 1.5), r.uniform(-1.5, 1.5), .04)
                k.rope(p * V(1, 1, r.choice((0, .4))) + V(0, 0, .05), m, .0, .02, "wire", segs=3)
                k.rope(m, q * V(1, 1, 0) + V(.3, .2, .05), 0, .02, "wire", segs=3)
    return k, bulbs


# ------------------------------------------------------------------ switch post
def switch_post(lie, fallen=False):
    """Hut of boards, open to the south: a slate with knife switches, a lamp, the cables go into the ground."""
    k = Kit(lie * 1000 + 90)
    st, r = STYLE[lie], k.rng
    k.age = st["age"]
    W, D, H0, H1 = 1.7, 1.15, 2.75, 2.25                                        # half width, half depth, front and back height
    if fallen:
        flat(k, "scorch", 0, 0, 7.5, 6.5, .4, .035)
        k.char = (.15, .5)
    for x in (-W, 0, W):
        k.pole((x, D, -.3), (x, D, H1), .09, .08, r.choice(st["pole"]), sides=6)
        if x:
            k.pole((x, -D, -.3), (x, -D, H0), .09, .08, r.choice(st["pole"]), sides=6)
    for z in (.5, 1.5):
        k.board((-W, D + .08, z), (W, D + .08, z), .12, .05, (0, 1, 0), st["beam"][0])
    k.board((-W - .3, -D, H0 - .1), (W + .3, -D, H0 - .1), .2, .08, (0, -1, 0), st["beam"][0])
    for q in range(12):
        z = .15 + q * .18
        if z < H1:
            k.board((-W - .1, D + .13, z), (W + .1, D + .13, z), .17, .028, (0, 1, 0), r.choice(st["board"]))
        for s in (-1, 1):
            if r.random() > (.05 if lie < 3 else .15):
                k.board((s * (W + .1), -D * (1 if z < 2.2 else .2), z), (s * (W + .1), D, z), .17, .028, (s, 0, 0), r.choice(st["board"]))
    if fallen:
        k.char = None
        for q in range(6):
            tin(k, (r.uniform(-2, 1), r.uniform(-1.5, 1), .1 + q * .05), (r.uniform(-1, 2), r.uniform(-1, 1.5), .25 + q * .06), (0, 0, 1), .9, r.choice((1, 3)))
        for q in range(14):
            x, y, a = r.uniform(-2, 2), r.uniform(-1.8, 1.8), r.uniform(0, 6.28)
            k.board((x, y, .1), (x + 1.4 * math.cos(a), y + 1.4 * math.sin(a), r.uniform(.1, .6)), .17, .03, (0, 0, 1), "board%d" % r.randrange(3), "Char")
        k.barrel((1.2, -1.9, .29), (1, .3, 0), kind=1, dent=.2)
        return k
    for i in range(5):                                                           # tin roof, held down with a pole and stones
        x = -W - .2 + i * .95
        tin(k, (x + .1, D + .4, H1 + .02), (x + .1, -D - .55, H0 + .13), (0, 0, 1), 1.02, r.choice(((0, 1, 1, 3), (0, 0, 2), (1, 3, 2, 0))[lie - 1]))
    k.pole((-W - .4, D * .3, H1 + .32), (W + .5, D * .3, H1 + .30), .06, .05, st["pole"][0], sides=6)
    for i in range(7):                                                           # floor
        k.board((-W + .1 + i * .55, -D - .1, .06), (-W + .1 + i * .55, D, .06), .5, .05, (0, 0, 1), r.choice(st["board"]))
    # the switchboard: slate on a frame, five knife switches with copper blades and porcelain handles, two gauges
    z0, z1, y = .95, 2.05, .55
    for x in (-1.25, 1.25):
        k.board((x, y + .06, .05), (x, y + .06, z1 + .1), .14, .07, (0, -1, 0), "beam_old")
    ys, hs = METAL["sheet"]
    k.sheet(lambda u, v: (lerp(-1.25, 1.25, u), y, lerp(z0, z1, v)), 4, 2, lambda u, v: (.05 + u * .6, 1 - (ys + 6 + (hs - 12) * (1 - v)) / 2048), "Metal", None, .12)
    for z in (z0, z1):
        k.board((-1.3, y - .02, z), (1.3, y - .02, z), .09, .05, (0, -1, 0), "beam_old")
    for i in range(5):
        x = -.95 + i * .38
        for q in (-.05, .05):
            k.board((x + q, y - .04, 1.25), (x + q, y - .16, 1.62 if i != 3 else 1.30), .035, .012, (1, 0, 0), "ends", u0=.52)
        k.board((x - .10, y - .16, 1.62 if i != 3 else 1.30), (x + .10, y - .16, 1.62 if i != 3 else 1.30), .05, .05, (0, -1, 0), "red")
        k.bulb((x, y - .06, 1.80), .035, False)
        for q in (1.18, 1.68):
            k.board((x - .08, y - .025, q), (x + .08, y - .025, q), .05, .04, (0, -1, 0), "ends", u0=.6)
        k.rope((x, y - .03, z0), (x + r.uniform(-.1, .1), y + .1, .1), 0, .022, "wire")
    for x in (.98,):
        for z in (1.35, 1.72):
            cu, cv, cr = (r.choice((1, 4)) * 256 + 128) / 2048, 1 - (1536 + 128) / 2048, 100 / 2048
            ring = [V(x + .13 * math.cos(6.2832 * i / 10), y - .05, z + .13 * math.sin(6.2832 * i / 10)) for i in range(10)]
            k.add(ring, [tuple(range(10))], [[(cu + cr * math.cos(6.2832 * i / 10), cv + cr * math.sin(6.2832 * i / 10)) for i in range(10)]], "Metal", (0, 0, .9), out=V(0, -1, 0))
    # sign, lamp, seat, the mast that brings the wires in
    k.board((-1.5, -D - .12, H0 - .14), (1.5, -D - .12, H0 - .10), .34, .03, (0, -1, 0), "lime")
    k.sheet(lambda u, v: (lerp(-.72, .72, u), -D - .145, H0 - .33 + v * .4), 2, 1, k.box_uv(PAINT, "stencil"), "Paint", None, .6)
    k.rope((0, -D - .5, H0 + .1), (0, -D - .5, H0 - .22), 0, .014, "wire")
    k.bulb((0, -D - .5, H0 - .32), .12)
    k.barrel((-.7, -.35, .08), r=.27, h=.5, kind=2)
    k.barrel((W + .75, -.4, 0), kind=0)
    k.barrel((W + .95, .45, 0), kind=1)
    k.pole((-W - .8, .6, -.4), (-W - .7, .6, 5.4), .13, .1, st["pole"][0])
    for z in (4.7, 5.05):
        k.board((-W - 1.3, .48, z), (-W - .15, .48, z), .1, .07, (0, -1, 0), "beam_old")
        for q in (-1.2, -.85, -.6, -.25):
            k.bulb((-W + q, .48, z + .1), .04, False)
            k.rope((-W + q, .48, z + .08), (-1.0 + q * .3, .5, H1 + .1), .12, .014, "wire", segs=4)
    k.barrel((2.6, -1.6, 0), kind=1)
    return k


# ------------------------------------------------------------------ yard
def yard(lie):
    """Fire troughs, tar pots, spare stuff."""
    s, st = DL.S[lie], STYLE[lie]
    k = Kit(lie * 1000 + 95)
    k.age = st["age"]
    r, pots = k.rng, []
    for x, y, a in TROUGHS:
        x, y, c, n = x * s, y * s, V(math.cos(a), math.sin(a), 0), V(-math.sin(a), math.cos(a), 0)
        o, L, R = V(x, y, .62), 1.5, .36
        ys, hs = METAL["sheet"]
        u0, rust = r.random(), r.uniform(.2, .6)
        for sgn, RR in ((1, R), (-1, R - .03)):                                  # half pipes of boiler plate, open to the sky
            k.sheet(lambda u, v: o + c * lerp(-L, L, u) + n * math.cos(math.pi * (1 + v)) * RR * sgn + V(0, 0, math.sin(math.pi * (1 + v)) * RR), 3, 6, lambda u, v: (u0 + u * .7, 1 - (ys + 6 + (hs - 12) * v) / 2048), "Metal", None, rust)
        for e in (-1, 1):
            ring = [o + c * L * e + n * math.cos(math.pi * (1 + i / 7)) * R + V(0, 0, math.sin(math.pi * (1 + i / 7)) * R) for i in range(8)]
            k.add(ring, [tuple(range(8))], [[(.4 + .05 * math.cos(i), 1 - (ys + 100 + 60 * math.sin(i)) / 2048) for i in range(8)]], "Metal", (0, 0, rust), out=c * e)
            for q in (-1, 1):
                k.board(o + c * (L - .35) * e + n * q * .5 - V(0, 0, .62), o + c * (L - .35) * e - n * q * .22 + V(0, 0, .1), .1, .05, c, "ends", u0=.55 + r.random() * .3)
        y0 = CHAR["ash"][0]
        k.sheet(lambda u, v: o + c * lerp(-L + .02, L - .02, u) + n * lerp(-R, R, v) * .93 + V(0, 0, -.09 + .07 * math.sin(9 * u) * math.sin(5 * v)), 10, 3, lambda u, v: (u0 + u * .73, 1 - (y0 + 200 + 170 * v) / 2048), "Char", None, .3)
        k.col[-4 * 30:] = [(p[0], p[1], p[2], 1.0) for p in k.col[-4 * 30:]]     # embers all over
        for i in range(5):
            t = r.uniform(-.8, .8) * L
            k.board(o + c * (t - .5) + n * r.uniform(-.2, .2) + V(0, 0, .03), o + c * (t + .5) + n * r.uniform(-.2, .2) + V(0, 0, .12), .13, .04, (0, 0, 1), "board%d" % r.randrange(3), "Char")
        pots.append((float(x), float(y), 60.0, math.degrees(a)))
        for i in range(2):
            k.barrel(V(x, y, 0) + c * (L + .7) + n * (.35 - i * .75), kind=(0, 1)[i], dent=.05)
    # heaps of spare boards, rolls and tin beside the road
    for x, y, a in ((-16, 4, .1), (12, -13.5, 1.6), (14, 20, .4)):
        x, y = x * s, y * s
        for i in range(12):
            q, z = (i % 4) * .22, .05 + (i // 4) * .045
            c = V(math.cos(a), math.sin(a), 0)
            o = V(x, y, z) + V(-c[1], c[0], 0) * q + c * r.uniform(-.25, .25)
            k.board(o - c * 1.9, o + c * 1.9, .19, .035, (0, 0, 1), r.choice(st["board"]))
        roll(k, (x + 1.2, y - 1.3, .3), (x + 3.6, y - 1.1, .3), .3, r.choice(("Cloth", "Felt", "Tarp")))
    crossing(k, 0, -DL.RING_N / 100 * s, st)
    crossing(k, 0, SIDING[0] * s, st, 4.6)
    return k, pots


YARD_LAMPS = ((-46, -2), (0, -33), (40, 2))                                      # east, north in metres at full size; decoy_build.lies puts a lamp over each


def painted_ground(lie):
    s = DL.S[lie]
    k = Kit(lie * 1000 + 97)
    r = k.rng
    for i, road in enumerate(ROADS):
        ribbon(k, "road", [(x * s, y * s) for x, y in road], 4.6 + .5 * (i == 1), 20.5 + 3.1 * i, .03 + .012 * i, (0, 0), 1.0, tongue=3.5)
    for i in range(6):                                                           # trodden cinder round the square
        a = i * 1.05
        flat(k, "scorch", 5.5 * math.cos(a), 5 * math.sin(a), 7, 6, a, .02)
    x, y = SWITCH[0] * s, SWITCH[1] * s
    for n in (1, 2, 3, 4):                                                       # cable runs from the switch post to every hall
        p = DL.plot(lie, n)["local"]
        t = V(p[1] / 100, p[0] / 100)
        o = V(x, y)
        m = lerp(o, t, .5) + V(r.uniform(-2, 2), r.uniform(-2, 2))
        ribbon(k, "cable", [tuple(o), tuple(m), tuple(lerp(o, t, .86))], 1.15, 12.3, .06 + .008 * n, (0, .05, 0), 1.5)
    for x, y in YARD_LAMPS:                                                      # lit ground under the light strings (see Dummy.pool)
        a, b = x * s, y * s
        k.add([(a - 10, b - 8, .19), (a + 10, b - 8, .19), (a + 10, b + 8, .19), (a - 10, b + 8, .19)], [(0, 1, 2, 3)], [[(0, 0), (1, 0), (1, 1), (0, 1)]], "Pool", (0, 0, .5))
    for x, y, q in CRATERS:
        flat(k, "crater%d" % q, x * s, y * s, r.uniform(6.5, 8.5), r.uniform(6, 8), r.uniform(0, 6.28), .05)
    return k


# ------------------------------------------------------------------ the lamp of the opening film
def chain(k, a, b, sag=0.0, size=.055):
    """Real links, every second one turned."""
    a, b = V(*a), V(*b)
    L = np.linalg.norm(b - a) + sag
    n = max(2, round(L / (size * 1.5)))
    pts = [lerp(a, b, i / n) - V(0, 0, sag * 4 * (i / n) * (1 - i / n)) for i in range(n + 1)]
    y, h = METAL["wire"]
    for i in range(n):
        c, ax = (pts[i] + pts[i + 1]) / 2, unit(pts[i + 1] - pts[i])
        x = unit(np.cross(ax, V(.21, .9, .3)))
        z = np.cross(ax, x)
        x = x if i % 2 else z
        nn, m, R, w = 10, 4, size, size * .2
        nm = np.cross(ax, x)
        P, fs, uv = [], [], []
        for q in range(nn):
            t = 6.2832 * q / nn
            o = ax * math.cos(t) * R + x * math.sin(t) * R * .62
            d = unit(o)
            for e in range(m):
                s = 6.2832 * e / m
                P.append(c + o + (d * math.cos(s) + nm * math.sin(s)) * w)
        for q in range(nn):
            for e in range(m):
                f = [(q, e), (q, e + 1), (q + 1, e + 1), (q + 1, e)]
                fs.append(tuple((p % nn) * m + s % m for p, s in f))
                uv.append([((p / nn) * .08 + i * .07, 1 - (y + 2 + (h - 4) * s / m) / 2048) for p, s in f])
        k.add(P, fs, uv, "Metal", (0, 0, k.tone()), True, out="solid")


def opening_lamp():
    """-> (pole, swinging lamp, hook): the lamp's own origin is its hook."""
    k = Kit(4711)
    k.age = .38
    r = k.rng
    top = V(.16, -.10, 6.6)
    k.pole((0, 0, -.6), top, .165, .115, "pole_old", sides=14, segs=8, bend=.10)
    hook = V(1.42, -.16, 5.72)
    at = lambda z: lerp(V(0, 0, 0), top, z / 6.6) + V(0, 0, 0)  # noqa: E731
    k.board(at(5.98) + V(-.42, -.2, 0), at(5.98) + V(1.52, -.1, .02), .13, .08, (0, -1, 0), "old1")          # arm, strut, iron
    k.board(at(5.0) + V(.05, -.18, 0), at(5.95) + V(.95, -.14, 0), .10, .06, (0, -1, 0), "old3")
    for z, w in ((5.98, .19), (5.05, .18), (.95, .21), (.55, .215)):
        k.sheet(lambda u, v: at(z) + V(w * math.cos(6.2832 * u), w * math.sin(6.2832 * u), (v - .5) * .11), 14, 1, lambda u, v: (.5 + u * .25, 1 - (TIMBER["ends"][0] + 16 + 96 * (1 - v)) / 2048), "Timber", None, .45)
    for a in (.5, 2.7, 4.6):                                                     # short props at the foot
        k.board((.95 * math.cos(a), .95 * math.sin(a), -.1), (.17 * math.cos(a), .17 * math.sin(a), 1.0), .12, .06, (-math.sin(a), math.cos(a), 0), r.choice(("old0", "old2", "old3")))
        k.pole((1.0 * math.cos(a), 1.0 * math.sin(a), -.2), (1.02 * math.cos(a), 1.02 * math.sin(a), .22), .04, .035, "pole_old", sides=6)
    k.board(at(6.32) + V(-.5, -.17, 0), at(6.32) + V(.5, -.17, .03), .11, .08, (0, -1, 0), "old2")
    for q in (-.42, -.2, .22, .43):                                              # insulators; one wire goes down the pole, one is torn off
        k.bulb(at(6.32) + V(q, -.17, .10), .042, False)
    k.rope(at(6.36) + V(.22, -.17, .06), hook + V(-.05, 0, .17), .10, .012, "wire", segs=6)
    k.rope(at(6.36) + V(-.42, -.17, .06), at(4.4) + V(-.62, -.35, 0), -.16, .012, "wire", segs=7, free=.8)
    p = [at(z) + V(-.155 + .02 * math.sin(3 * z), -.06, 0) for z in np.linspace(6.2, .1, 9)]
    for a, b in zip(p, p[1:]):
        k.rope(a, b, 0, .014, "wire")
    k.sheet(lambda u, v: at(1.9 + v * .34) + V((u - .5) * .30, -.185 - .02 * math.sin(math.pi * u), 0), 3, 1, lambda u, v: ((1536 + 24 + u * 100) / 2048, 1 - (1808 + 12 + 120 * (1 - v)) / 2048), "Paint", None, .55)
    k.board(at(1.86) + V(-.17, -.17, .2), at(1.86) + V(.17, -.17, .2), .42, .02, (0, -1, 0), "old3")
    chain(k, at(5.92) + V(-.36, -.2, 0), at(4.55) + V(-.40, -.24, 0), 0)          # the loose chain
    chain(k, at(5.92) + V(.6, -.14, 0), at(5.92) + V(1.2, -.12, 0), .34)
    k.sheet(lambda u, v: (lerp(-1.6, 1.7, u), lerp(-1.5, 1.6, v), .10 * max(0, 1 - math.hypot(u - .5, v - .5) * 2.1) + .01), 8, 8, k.box_uv(GROUND, "scorch"), "Ground", None, .7)
    lamp = Kit(4712)
    lamp.age = .5
    chain(lamp, (0, 0, 0), (0, 0, -.42), 0, .042)
    o = V(0, 0, -.66)
    y, h = METAL["bulb"]
    prof = [(.045, .26), (.075, .235), (.085, .10), (.13, .06), (.30, -.05), (.335, -.10), (.325, -.115)]       # enamelled tin shade
    n = 24
    for sgn, a0, a1, t in ((1, .77, .98, .75), (-1, .77, .98, .95)):
        P = [o + V((q - (.006 if sgn < 0 else 0)) * math.cos(6.2832 * i / n), (q - (.006 if sgn < 0 else 0)) * math.sin(6.2832 * i / n), z) for q, z in prof for i in range(n)]
        fs = [((j * n + i), (j * n + (i + 1) % n), ((j + 1) * n + (i + 1) % n), ((j + 1) * n + i))[::sgn] for j in range(len(prof) - 1) for i in range(n)]
        uv = [[(lerp(a0, a1, (i + di) / n), 1 - (y + 5 + 38 * (j + dj) / 6) / 2048) for di, dj in ((0, 0), (1, 0), (1, 1), (0, 1))][::sgn] for j in range(len(prof) - 1) for i in range(n)]
        lamp.add(P, fs, uv, "Metal", (0, 0, t), True)
    P = [(.028, .06), (.05, .02), (.078, -.05), (.072, -.10), (.04, -.135), (.004, -.145)]
    pts = [o + V(q * math.cos(6.2832 * i / 14), q * math.sin(6.2832 * i / 14), z) for q, z in P for i in range(14)]
    lamp.add(pts, [(j * 14 + i, j * 14 + (i + 1) % 14, (j + 1) * 14 + (i + 1) % 14, (j + 1) * 14 + i) for j in range(5) for i in range(14)],
             [[(.05 + (i + di) / 14 * .12, 1 - (y + 6 + 36 * (j + dj) / 5) / 2048) for di, dj in ((0, 0), (1, 0), (1, 1), (0, 1))] for j in range(5) for i in range(14)], "Metal", (0, 0, .6), True, out="solid")
    for a in range(4):                                                           # wire cage
        c = [o + V(q * math.cos(a * .785), q * math.sin(a * .785), z) for q, z in ((.29, -.06), (.20, -.17), (0, -.22), (-.20, -.17), (-.29, -.06))]
        for p, q in zip(c, c[1:]):
            lamp.rope(p, q, 0, .006, "wire")
    for q, z in ((.215, -.155), (.12, -.20)):
        c = [o + V(q * math.cos(6.2832 * i / 12), q * math.sin(6.2832 * i / 12), z) for i in range(13)]
        for a, b in zip(c, c[1:]):
            lamp.rope(a, b, 0, .005, "wire")
    return k, lamp, hook


def soot(k, at, lie, rng):
    """Bakes how near a burning hall is into the free fourth vertex colour of a part that stays when its lie falls: 1 clean ... 0.5 black.
    Strong within about 6 m of a hall, gone at 11 m; the shader makes the edge ragged and shows it only after the fall (wear over 1)."""
    boxes = [(p["local"][1] / 100, p["local"][0] / 100, p["size_ew"] / 200, p["size_ns"] / 200) for p in (DL.plot(lie, n) for n in (1, 2, 3, 4))]

    def near(x, y):
        d = min(math.hypot(max(abs(x - e) - a, 0), max(abs(y - n) - b, 0)) if q < 3 else max(math.hypot(x - e, y - n) - a, 0) for q, (e, n, a, b) in enumerate(boxes))
        t = min(max((d - 1.5) / 9.5, 0), 1)
        return 1 - t * t * (3 - 2 * t)
    level = [near(p[0] + at[0], p[1] + at[1]) for p in k.v]
    odd = {}                                                                      # a few sleepers and boards caught fire on their own
    for part in winding.groups(k.f, len(k.v)):
        if SLOTS[k.slot[part[0]]] == "Timber" and rng.random() < .035:
            odd.update((q, rng.uniform(.75, 1)) for q in part)
    c = 0
    for q, f in enumerate(k.f):
        for i in f:
            if SLOTS[k.slot[q]] != "Char":
                k.col[c] = (*k.col[c][:3], 1 - .5 * max(level[i], odd.get(q, 0)))
            c += 1
    return k


def torn(k, lie):
    """Scraps of canvas and felt that the wind took from the burning halls; only there after the fall."""
    r, s = random.Random(lie * 31 + 5), DL.S[lie]
    left = 26
    while left:
        x, y = r.uniform(-62, 62) * s, r.uniform(-40, 36) * s
        rail = abs(math.hypot(x / (DL.RING_E / 100 * s), y / (DL.RING_N / 100 * s)) - 1)
        inside = any(abs(x - e * s) < le / 2 * s and abs(y - n * s) < de / 2 * s for e, n, le, de in DL.PLOTS.values())
        if inside or rail < .09:
            continue
        w, h, a, u0, ph = r.uniform(.8, 2.6), r.uniform(.6, 1.5), r.uniform(0, 6.28), r.random(), r.uniform(0, 6)
        lane = r.randrange(5)
        k.sheet(lambda u, v: (x + (u - .5) * w * math.cos(a) - (v - .5) * h * math.sin(a) * (1 - .5 * u), y + (u - .5) * w * math.sin(a) + (v - .5) * h * math.cos(a) * (1 - .4 * u),
                              .07 + .10 * abs(math.sin(4 * u + 3 * v + ph)) + .05 * math.sin(9 * v + ph) ** 2), 6, 3,
                lambda u, v: (u0 + u * w / 5.12, 1 - lerp((lane + 1) / 5 - .004, lane / 5 + .004, v)), "Felt", None, r.uniform(.1, .6))
        left -= 1
    return k


def parts(lie):
    s, out = DL.S[lie], {}
    out.update(ring_arcs(lie))
    out.update(siding(lie))
    for i, (e, n) in enumerate(DL.CHIMNEYS):
        out["Chimney_%d%s" % (lie, "ABC"[i])] = (chimney(lie, i), (e * s, n * s))
        out["ChimneyFallen_%d%s" % (lie, "ABC"[i])] = (chimney(lie, i, True), (e * s, n * s))
    out["Lights_%d" % lie] = (lights(lie)[0], (0, 0))
    out["LightsFallen_%d" % lie] = (torn(lights(lie, True)[0], lie), (0, 0))
    p = (SWITCH[0] * s, SWITCH[1] * s)
    out["Switch_%d" % lie], out["SwitchFallen_%d" % lie] = (switch_post(lie), p), (switch_post(lie, True), p)
    out["Yard_%d" % lie] = (yard(lie)[0], (0, 0))
    out["Ground_%d" % lie] = (painted_ground(lie), (0, 0))
    if lie == 2:                                                                 # ring 2 crosses the notch of stair s2
        import trestle_kit
        out["Trestle_2"] = trestle_kit.trestle()
    h = Kit(lie)                                                                 # the glow over the lit yard; its own material in Unreal (decoy_build.haze)
    a, b = DL.RING_E / 100 * s * 1.05, DL.RING_N / 100 * s * 1.10
    h.add([(-a, -b, 13.0 * s / .78), (a, -b, 13.0 * s / .78), (a, b, 13.0 * s / .78), (-a, b, 13.0 * s / .78)], [(0, 1, 2, 3)], [[(0, 0), (1, 0), (1, 1), (0, 1)]], "Ground", (0, 0, .5))
    out["Haze_%d" % lie] = (h, (0, 0))
    r = random.Random(lie * 7 + 1)
    for name in out:
        if name.startswith(("Track_", "Siding_", "Ground_", "Yard_", "Trestle_")):
            soot(*out[name], lie, r)
    return out


WAGONS = DL.WAGONS
