"""Everything of the workshop that is not a mill: chimney, goods shed, wagons, signal, and the small things of the yard.

    bash bl.sh yard.py <chimney|shed|wagons|props ...> [shots] [export] [tag=<name>]
Chimney and shed give _Body and _Ruin like the mills (class AVelbertMill). Wagons and props stand on z = 0 (wagons: rail head), long side along Y.
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vel_lib as L  # noqa: E402
from vel_lib import *  # noqa: E402,F401,F403
from vel_lib import _bm  # noqa: E402


# ------------------------------------------------------------------ chimney
def chimney(ruin):
    b = Build("Chimney", 71, ruin, "BRICK")
    m, rng = b.body, b.rng
    m.moss, m.dust = .5, .35
    H = 24.0

    def rad(z):
        return 1.62 - .55 * (z - 3.2) / (H - 3.2)
    m.add(cbox((0, 0, 1.2), (4.2, 4.2, 3.2)), "STONE", 1.2), m.add(cbox((0, 0, 2.95), (4.5, 4.5, .34)), "STONE", 1.2)
    top = 8.6 if ruin else H
    prof = [(rad(3.1), 3.1), (rad(top), top)]
    shaft = m.add(revolve(prof, 8, (0, 0), math.pi / 8, 2 * math.pi + math.pi / 8), "BRICK", 1.3)
    if ruin:                                                                  # hollow stump, torn higher on the west side
        m.carve(shaft, [revolve([(.75, 3.6), (.75, 9)], 8, (0, 0))], "BRICK")
        m.bite((.4, 1.6, 8.6), (1.7, 1.6, 2.9), 5, .8, (.5, .3, .2)), m.bite((-1.2, -.5, 9.2), (1.2, 1.2, 1.6), 6, .8, (.5, .3, .2))
    for z in (5.2, 8.0, 10.8, 13.4, 16.0, 18.4, 20.6):                         # iron bands
        if z < top - .8:
            m.add(revolve([(rad(z) + .05, z), (rad(z) + .055, z + .02), (rad(z) + .055, z + .13), (rad(z) + .04, z + .15)], 8, (0, 0), math.pi / 8, 2 * math.pi + math.pi / 8), "M:cast", keep=True)
            m.add(cbox((-(rad(z)) * .96, .3, z + .08), (.12, .34, .22)), "M:bare", keep=True)
    # firebox side: iron door, duct towards mill 2
    m.add(cbox((-2.13, 0, .95), (.1, 1.15, 1.35)), "M:cast", keep=True), m.add(cbox((-2.2, .1, .95), (.06, .8, .1)), "M:bare", keep=True)
    m.add(box((-.9, -4.6, -.3), (.9, -2.0, 1.15)), "BRICK", 1.1), m.add(box((-1.05, -4.7, 1.15), (1.05, -2.0, 1.3)), "STONE", 1.1)
    m.add(box((-.7, -4.72, .1), (.7, -4.58, .95)), "P:soot", keep=True)
    for i, (x, y) in enumerate(((1.9, 2.6), (2.7, 1.5), (-1.5, 2.7))):          # coal and ash at the foot
        m.add(blob((x, y, 0), (.8, 1.0, .45), 40 + i, .3, floor=-.2), "SCRAP" if i else "BALLAST", keep=True)
    if not ruin:
        for r, z, h in ((rad(H) + .10, H - 1.3, .22), (rad(H) + .20, H - 1.08, .25), (rad(H) + .32, H - .83, .3), (rad(H) + .14, H - .53, .5)):       # corbelled head
            m.add(revolve([(r - .2, z - .02), (r, z), (r, z + h), (r - .25, z + h + .03)], 8, (0, 0), math.pi / 8, 2 * math.pi + math.pi / 8), "STONE" if h == .3 else "BRICK", 1.2)
        m.add(revolve([(rad(H) - .32, H - .1), (rad(H) - .30, H + .12), (rad(H) + .02, H + .10), (rad(H) + .06, H - .1)], 8, (0, 0), math.pi / 8, 2 * math.pi + math.pi / 8, True), "M:cast", keep=True)
        m.add(revolve([(.7, H - .02), (.05, H - .01)], 8, (0, 0)), "P:soot", keep=True)
        for z in [3.3 + .38 * k for k in range(53)]:                           # climbing irons, some gone
            if rng.random() > .12:
                r = rad(z) * .93
                m.add(tube([(-r, .34, z), (-r - .17, .34, z), (-r - .17, -.06, z), (-r, -.06, z)], .018, 4), "M:cast", keep=True)
        m.beam((.6, .5, H), (.62, .52, H + 2.0), .04, .04, "M:bare", keep=True)
        m.add(tube([(.8, .7, H - .1), (rad(12) * .75, rad(12) * .72, 12), (rad(4) * .75, rad(4) * .72, 4), (1.9, 1.9, 3.0), (2.15, 2.15, 0)], .02, 4), "M:bare", keep=True)
        m.smoke += [(Vector((0, 0, H + .3)), 4.6, .95), (Vector((-2.2, 0, 1.4)), 1.8, .8)]
        # a plate jacket where the shaft cracked
        m.add(revolve([(rad(11.2) + .06, 11.2), (rad(12.7) + .06, 12.7)], 8, (0, 0), math.pi / 8 + math.pi / 2, math.pi / 8 + math.pi * 1.5), "M:plate_primer", keep=True)
        m.hull_box((-2.1, -2.1, -.4), (2.1, 2.1, 3.1)), m.hull_ring((0, 0), 1.65, 3.0, 1.2, H, 8)
    else:
        m.smoke.append((Vector((0, 0, 7)), 6, .8))
        # the shaft fell along the foot of the yard, to the east, in three drums
        for (y0, y1, x, z, r) in ((3.4, 6.6, .2, 1.0, 1.35), (7.4, 9.6, .9, .85, 1.2), (10.8, 12.4, 1.3, .7, 1.1)):
            p, q = Vector((x, y0, z)), Vector((x + .4, y1, z - .1))
            t = cylinder(p, q, r, r * .95, 8)
            part = m.add(t, "BRICK", 1.0)
            m.carve(part, [cylinder(p - (q - p) * .1, q + (q - p) * .1, r * .55, r * .5, 8)], "BRICK")
            m.bite((x + .7, y0 + .2, z + r), (1.2, 1.3, 1.0), int(y0 * 10), .5, (.45, .3, .2)), m.bite((x - .5, y1, z + .3), (1.4, .9, 1.4), int(y1 * 10), .5, (.45, .3, .2))
        for i, (y, h, r) in enumerate(((2.6, 1.3, 2.4), (7.0, 1.0, 2.0), (10.6, .9, 1.9), (13.2, .5, 1.6))):
            m.rubble(.5, y, r, r * .9, h, 300 + i, "BRICK", wood=0)
        m.hull_box((-2.1, -2.1, -.4), (2.1, 2.1, 4.0)), m.hull_box((-1.2, 3.0, -.4), (2.4, 12.6, 1.4))
    return b


# ------------------------------------------------------------------ goods shed: long side along Y, tracks to the north (+X), road side south
def shed(ruin):
    b = Build("GoodsShed", 83, ruin, "BRICK")
    m, rng = b.body, b.rng
    m.moss, m.dust = .6, .4
    HX, HY, ZE, ZR, PZ = 3.9, 10.6, 5.0, 7.0, 1.15
    m.add(box((-HX - .9, -HY - .8, -.4), (HX + 1.25, HY + .8, PZ - .16)), "STONE", 1.8)          # platform of quarry stone with a timber deck
    n = 40
    for k in range(n):
        y0 = -HY - .8 + (2 * HY + 1.6) * k / n
        for x0, x1 in ((-HX - .95, -HX + .1), (HX - .1, HX + 1.3)):
            m.add(box((x0, y0 + .015, PZ - .16 + rng.uniform(-.015, .02)), (x1 + rng.uniform(-.05, .03), y0 + (2 * HY + 1.6) / n - .015, PZ + rng.uniform(-.01, .025))), rng.choice(["T:boards_old", "T:grey", "T:boards_old", "T:boards_new"]), keep=True)
    m.add(box((-HX, -HY, PZ - .2), (HX, HY, PZ)), "FLOOR", 2.4, keep=True)
    S = Slope((-HX - 1.5, -HY - .7, ZE - .35), (-HX - 1.5, HY + .7, ZE - .35), (0, -HY - .7, ZR), (0, HY + .7, ZR), .24, 21, .05)
    N = Slope((HX + 1.7, HY + .7, ZE - .45), (HX + 1.7, -HY - .7, ZE - .45), (0, HY + .7, ZR), (0, -HY - .7, ZR), .24, 23, .05)
    wounds = [(-.5, 3.2, 4.6), (1.5, -8.4, 3.2)]

    def keeps(sl):
        def keep(u, v):
            p = sl.at(u, v)
            return all(math.hypot(p.x - x, p.y - y) > r * (.7 + .6 * nz((p.x, p.y, 3), .5, 31)) for x, y, r in wounds)
        return keep if ruin else None
    slab(m, S, "FELT", 1.25, .10, keeps(S), jag=.3 if ruin else 0, seed=5), slab(m, N, "FELT", 1.6, .10, keeps(N), jag=.3 if ruin else 0, seed=6)
    rafters(m, S, 1.5, .1, .16, "T:grey", keeps(S)), rafters(m, N, 1.8, .1, .16, "T:grey", keeps(N))
    gutter(m, S, (-1, 0, 0), "M:tin_rust", (.03, .97), PZ, 1.5)
    posts = [-HY + 2 * HY * k / 6 for k in range(7)]
    for x, o in ((-HX, -1), (HX, 1)):
        F = frame((x, 0, 0), (0, 1, 0), (o, 0, 0))
        doors = (1, 4) if o < 0 else (2, 5)
        for k, y in enumerate(posts):
            if ruin and abs(y - 3.2) < 2.5:
                m.beam((x, y, PZ), (x - o * 1.4, y + .6, 3.4), .22, .22, "T:char", keep=True)
                continue
            m.beam((x, y, PZ - .1), (x, y, ZE), .24, .24, "T:tar", slice=1.4)
            m.beam((x, y, ZE - 1.0), (x + o * 1.35, y, ZE - .42), .14, .18, "T:tar", keep=True)
        m.beam((x, -HY, ZE - .1), (x, HY, ZE - .1), .24, .28, "T:tar", slice=1.6)
        for k in range(6):                                                     # boarded bays, sliding doors in two of them
            a, c = posts[k] + .12, posts[k + 1] - .12
            if ruin and (k in (3, 4) or rng.random() < .25):
                continue
            if k in doors:
                w = c - a
                m.add(lbox(F, a - .3, c + w * .8, .14, .21, 3.86, 3.98), "M:bare", keep=True)
                shut = rng.random() < .5
                s0 = a if shut else a + w * .62
                q = 7
                for j in range(q):
                    m.add(lbox(F, s0 + w * j / q + .01, s0 + w * (j + 1) / q - .01, .13, .18, PZ + .05, 3.84), "T:green" if rng.random() > .2 else "T:boards_old", keep=True)
                for z in (1.5, 3.4):
                    m.add(lbox(F, s0, s0 + w, .18, .23, z, z + .16), "T:grey", keep=True)
                m.beam(F @ Vector((s0 + .1, .205, 1.7)), F @ Vector((s0 + w - .1, .205, 3.4)), .05, .15, "T:grey", keep=True)
                m.add(lbox(F, a, c, .02, .10, 3.95, ZE - .2), "T:boards_old", 1.5)
                m.quad([F @ Vector(p) for p in ((a, -.06, PZ), (c, -.06, PZ), (c, -.06, 3.95), (a, -.06, 3.95))], "P:soot", F.to_3x3() @ Vector((0, 1, 0)))
                continue
            q = 13
            for j in range(q):
                if rng.random() < .04:
                    continue
                m.add(lbox(F, a + (c - a) * j / q + .008, a + (c - a) * (j + 1) / q - .008, .03 + rng.uniform(0, .015), .07 + rng.uniform(0, .015), PZ + rng.uniform(0, .1), ZE - .2), rng.choice(["T:boards_old"] * 5 + ["T:grey", "T:grey", "T:boards_new"]), keep=True)
            m.add(lbox(F, a, c, -.06, .03, 2.6, 2.75), "T:tar", keep=True)
    for o in (-1, 1):                                                          # gables of brick with a painted sign and a round window
        G = frame((0, o * HY, 0), (1, 0, 0), (0, o, 0))
        b.wall(G, [(-HX, PZ - .2), (HX, PZ - .2), (HX, ZE), (0, ZR - .15), (-HX, ZE)], .34, "BRICK", [dict(kind="window", s=-1.7, z=2.0, w=1.2, h=1.7, arch=True), dict(kind="window", s=1.7, z=2.0, w=1.2, h=1.7, arch=True)])
        m.quad([G @ Vector(p) for p in ((-1.4, .03, 4.7), (1.4, .03, 4.7), (1.4, .03, 5.5), (-1.4, .03, 5.5))], "P:sign_gate" if o < 0 else "P:sign_smoke", (0, o, 0))
        m.beam((-HX - 1.4, o * (HY + .6), ZE - .4), (0, o * (HY + .6), ZR - .05), .06, .26, "T:grey", keep=True), m.beam((HX + 1.6, o * (HY + .6), ZE - .5), (0, o * (HY + .6), ZR - .05), .06, .26, "T:grey", keep=True)
    if not ruin:
        patch(m, S, "tin", .12, .32, .1, .7, 201, .10), patch(m, S, "tarp", .55, .74, .35, 1.0, 202, .10), patch(m, S, "boards", .84, .93, .1, .4, 203, .10), pipe(m, S, .47, .72, 1.3), patch(m, N, "tin_grey", .3, .5, .2, .8, 204, .1)
        ridge(m, S, "FELT", .13)
        # goods on the road side: crates, barrels of grease, a sack truck
        for i, (y, s) in enumerate(((-8.8, .9), (-7.7, .7), (-8.7, .62), (1.6, .8), (2.5, .6))):
            z = PZ + s / 2 + (.9 if i == 2 else 0)
            m.add(cbox((-HX - .45, y, z), (s, s * 1.2, s), rng.uniform(-.2, .2)), "P:crate", keep=True, fit=True)
    else:
        m.smoke.append((Vector((0, 3, 3)), 8, .9))
        for i, (x, y, r, h) in enumerate(((-.6, 3.4, 3.2, 1.5), (1.4, -8.2, 2.2, 1.1), (-5.0, 3.6, 1.8, .5))):
            m.rubble(x, y, r, r * 1.2, h + PZ * (abs(x) < 4), 330 + i, "BRICK", wood=12, sheet="M:tin_rust"), shards(m, x, y, r, r * 1.2, h + PZ * (abs(x) < 4), "FELT", 14, i, (.9, .6, .02))
        m.bite((-1, HY, 6.0), (3.0, 1.2, 1.8), 34, .7, (.45, .3, .2))
    for y0 in (HY + .8,):                                                      # ramp for the sack trucks
        m.add(prism([(y0, -.3), (y0 + 4.2, -.3), (y0 + 4.2, 0.02), (y0, PZ - .02)], -1.4, 1.4, frame((-1.5, 0, 0), (0, 1, 0), (1, 0, 0))), "STONE", 1.4)
    t = 2.2 if ruin else ZE
    m.hull_box((-HX - .9, -HY - .8, -.4), (HX + 1.25, HY + .8, PZ)), m.hull_box((-HX, -HY, PZ), (HX, HY, t))
    if not ruin:
        m.hull([(x, y, z) for y in (-HY - .6, HY + .6) for x, z in ((-HX - 1.4, ZE - .3), (HX + 1.6, ZE - .4), (0, ZR + .1))])
    return b


# ------------------------------------------------------------------ wagons: z = 0 is the rail head
def chassis(m, length):
    hl = length / 2
    for x in (-.95, .95):
        m.beam((x, -hl, .92), (x, hl, .92), .10, .26, "M:cast", slice=2.0)
    for y in (-hl, hl):
        o = 1 if y > 0 else -1
        m.beam((-1.35, y, .95), (1.35, y, .95), .16, .34, "T:tar", keep=True)
        for x in (-.88, .88):                                                  # buffers
            m.add(cylinder((x, y, .98), (x, y + o * .42, .98), .10, .08, 8), "M:cast", keep=True), m.add(cylinder((x, y + o * .42, .98), (x, y + o * .48, .98), .22, .20, 12), "M:bare", keep=True)
        m.add(tube([(0, y, .95), (0, y + o * .22, .9), (0, y + o * .2, .55), (.02, y + o * .1, .45)], .035, 5), "M:bare", keep=True)
    for y in (-length * .27, length * .27):
        m.beam((-.75, y, .47), (.75, y, .47), .13, .13, "M:cast", keep=True)
        for x in (-.75, .75):
            o = 1 if x > 0 else -1
            m.add(cylinder((x - .05 * o, y, .47), (x + .07 * o, y, .47), .50, .47, 16), "M:cast", keep=True)
            m.add(cylinder((x + .07 * o, y, .47), (x + .085 * o, y, .47), .47, .47, 16), "M:bare", keep=True)
            m.add(cylinder((x + .08 * o, y, .47), (x + .12 * o, y, .47), .36, .34, 12), "M:cast", keep=True)
            m.add(cbox((x + .22 * o, y, .5), (.18, .28, .28)), "M:cast", keep=True)
            m.add(tube([(x + .22 * o, y - .5, .82), (x + .22 * o, y, .66), (x + .22 * o, y + .5, .82)], .045, 5), "M:cast", keep=True)
            for s in (-.32, .32):
                m.beam((x + .2 * o, y + s * .5, .35), (x + .2 * o, y + s, .85), .03, .08, "M:cast", keep=True)
    m.add(tube([(-1.0, -length * .1, .6), (-1.0, length * .12, .55), (-1.25, length * .22, .72)], .03, 5), "M:bare", keep=True)            # brake lever


def planks(m, x0, x1, y0, y1, z0, z1, n, tags, rng, axis="z"):
    """Boards laid along Y, stacked in z (walls) or x (floors)."""
    for k in range(n):
        if axis == "z":
            a, c = z0 + (z1 - z0) * k / n, z0 + (z1 - z0) * (k + 1) / n
            m.add(box((x0, y0, a + .008), (x1, y1, c - .008)), rng.choice(tags), 2.4)
        else:
            a, c = x0 + (x1 - x0) * k / n, x0 + (x1 - x0) * (k + 1) / n
            m.add(box((a + .008, y0, z0), (c - .008, y1, z1)), rng.choice(tags), 2.4)


def wagon_coal():
    m = Model("SM_VEL_Wagon_Coal", 91)
    m.coal = True
    m.moss, m.dust, rng = .3, .6, random.Random(3)
    Lh = 4.2
    chassis(m, 2 * Lh)
    planks(m, -1.4, 1.4, -Lh, Lh, 1.08, 1.15, 9, ["T:grey"], rng, "x")
    for x in (-1.4, 1.34):
        planks(m, x, x + .06, -Lh, Lh, 1.15, 2.45, 5, ["T:boards_old", "T:tar", "T:grey", "T:boards_old", "T:green"], rng)
        for k in range(7):
            y = -Lh + 2 * Lh * k / 6
            m.add(box((x - .07 if x < 0 else x + .06, y - .06, 1.0), (x if x < 0 else x + .13, y + .06, 2.5)), "M:cast", keep=True)
        m.add(box((x - .02, -Lh, 2.45), (x + .08, Lh, 2.50)), "M:bare", keep=True)
        m.add(box((x - .10 if x < 0 else x + .06, -1.1, 1.18), (x if x < 0 else x + .16, 1.1, 2.4)), "M:plate_primer", keep=True)
    for y in (-Lh, Lh - .06):
        for k in range(5):
            m.add(box((-1.34, y, 1.15 + .26 * k + .008), (1.34, y + .06, 1.15 + .26 * (k + 1) - .008)), rng.choice(["T:boards_old", "T:grey", "T:tar"]), keep=True)
    m.add(blob((0, -1.4, 1.75), (1.3, 2.7, .95), 5, .22, 3, floor=1.2), "SCRAP", keep=True), m.add(blob((.1, 2.3, 1.6), (1.25, 1.9, .55), 9, .25, 3, floor=1.2), "BALLAST", keep=True)
    m.hull_box((-1.5, -Lh - .4, 0), (1.5, Lh + .4, 2.5))
    return m


def wagon_van():
    """Covered goods van of about 1900: vertical boards, felt roof patched with tin, one door open."""
    m = Model("SM_VEL_Wagon_Van", 93)
    m.moss, m.dust, rng = .5, .5, random.Random(8)
    Lh, ZT = 4.4, 3.25
    chassis(m, 2 * Lh)
    planks(m, -1.4, 1.4, -Lh, Lh, 1.08, 1.15, 5, ["T:grey"], rng, "x")
    for x in (-1.4, 1.34):
        o = -1 if x < 0 else 1
        n = 30
        for k in range(n):
            y0, y1 = -Lh + 2 * Lh * k / n, -Lh + 2 * Lh * (k + 1) / n
            if abs((y0 + y1) / 2) < .95:
                continue
            m.add(box((x, y0 + .006, 1.15), (x + .06, y1 - .006, ZT - .02)), rng.choice(["T:green"] * 5 + ["T:boards_old", "T:boards_new"]), keep=True)
        m.add(box((x + .03, -.95, 1.15), (x + .05, .95, ZT)), "P:soot", keep=True)
        d = 0 if o > 0 else 1.35
        e0, e1 = (x - .07, x - .02) if o < 0 else (x + .08, x + .13)
        for k in range(7):
            m.add(box((e0, -.98 + d + .28 * k + .006, 1.18), (e1, -.98 + d + .28 * (k + 1) - .006, ZT - .06)), "T:boards_old" if k % 3 else "T:green", keep=True)
        for z in (1.4, 2.9):
            m.add(box((e0 + .04 * o, -.98 + d, z), (e1 + .04 * o, .98 + d, z + .1)), "M:cast", keep=True)
        m.add(box((e0, -2.4, ZT - .05), (e1 + .03 * o, 2.6, ZT + .03)), "M:bare", keep=True)
        for y in (-Lh + .06, -2.7, -1.0, 1.0, 2.7, Lh - .06):
            m.add(box((min(x + .06 * o, x + .1 * o), y - .05, 1.0), (max(x + .06 * o, x + .1 * o) + .06, y + .05, ZT)), "M:cast", keep=True)
        for a, c in ((-2.7, -1.0), (1.0, 2.7)):
            m.beam((x + (.1 if o > 0 else -.04), a, 1.2), (x + (.1 if o > 0 else -.04), c, 3.1), .04, .08, "M:cast", keep=True)
        m.quad([(x + (.075 if o > 0 else -.015), y_, z) for y_, z in ((-4.0, 1.7), (-3.0, 1.7), (-3.0, 2.3), (-4.0, 2.3))], "P:chart", (o, 0, 0))
    for y, o in ((-Lh, -1), (Lh, 1)):
        for k in range(10):
            a, c = -1.4 + 2.8 * k / 10, -1.4 + 2.8 * (k + 1) / 10
            m.add(box((a + .006, min(y, y - .06 * o), 1.15), (c - .006, max(y, y - .06 * o), ZT + .3 * (1 - ((a + c) / 2.8) ** 2))), rng.choice(["T:green", "T:green", "T:boards_old"]), keep=True)
        m.beam((-1.3, y + .03 * o, 1.2), (0, y + .03 * o, 3.2), .05, .1, "M:cast", keep=True), m.beam((1.3, y + .03 * o, 1.2), (0, y + .03 * o, 3.2), .05, .1, "M:cast", keep=True)
    arc = [(-1.55 + 3.1 * k / 8, ZT + .36 * (1 - (-1 + 2 * k / 8) ** 2)) for k in range(9)]
    for k in range(8):                                                         # roof in lengths, each a bit off
        y0, y1 = -Lh - .12 + (2 * Lh + .24) * k / 8, -Lh - .12 + (2 * Lh + .24) * (k + 1) / 8
        dz = rng.uniform(-.015, .02)
        m.add(prism([(x, z + dz) for x, z in arc] + [(x, z + dz + .06) for x, z in reversed(arc)], y0, y1 + .05, Matrix(((1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1)))), "FELT" if k not in (2, 5) else "M:tin_rust", 1.0)
    m.add(cylinder((0, 1.9, ZT + .3), (0, 1.9, ZT + .75), .12, .12, 8), "M:cast", keep=True), m.add(cylinder((0, 1.9, ZT + .78), (0, 1.9, ZT + .92), .24, .05, 8), "M:tin_rust", keep=True)
    m.hull_box((-1.5, -Lh - .4, 0), (1.5, Lh + .4, ZT + .3))
    return m


def wagon_flat():
    """Stake wagon with a gun barrel, track lengths and a covered engine: what comes in broken goes out again."""
    m = Model("SM_VEL_Wagon_Flat", 95)
    m.moss, m.dust, rng = .3, .55, random.Random(12)
    Lh = 4.9
    chassis(m, 2 * Lh)
    n = 34
    for k in range(n):
        y0, y1 = -Lh + 2 * Lh * k / n, -Lh + 2 * Lh * (k + 1) / n
        m.add(box((-1.4, y0 + .01, 1.08), (1.4 + rng.uniform(-.03, .03), y1 - .01, 1.15 + rng.uniform(-.01, .015))), rng.choice(["T:boards_old", "T:grey", "T:grey", "T:boards_new", "T:tar"]), keep=True)
    for x in (-1.42, 1.42):
        for k in range(6):
            y = -Lh + .5 + (2 * Lh - 1.0) * k / 5
            if (x, k) != (-1.42, 2):
                m.beam((x, y, 1.0), (x + rng.uniform(-.05, .05), y, 2.15), .08, .08, "M:cast" if k % 2 else "T:grey", keep=True)
    gun_barrel(m, (.75, -4.4, 1.42), (.62, 1.2, 1.42), .11, True)
    for y in (-3.6, .3):
        m.beam((.2, y, 1.22), (1.2, y, 1.22), .16, .16, "T:tar", keep=True)
    track_length(m, (-.5, -4.3), (-.5, -.6), 1.17, .55, 4)
    track_length(m, (-.45, -4.1), (-.55, -1.4), 1.30, .55, 5)
    engine(m, Vector((0, 2.9, 1.15)), .0, True)
    m.hull_box((-1.5, -Lh - .4, 0), (1.5, Lh + .4, 2.1))
    return m


# ------------------------------------------------------------------ things that lie about in a tank workshop
def gun_barrel(m, p, q, r, brake=True):
    """Barrel from the breech end p to the muzzle q: sleeve, step, muzzle brake."""
    p, q = Vector(p), Vector(q)
    d = q - p
    at = [p + d * t for t in (0, .10, .12, .45, .47, .93, 1.0)]
    m.add(cylinder(at[0], at[1], r * 1.75, r * 1.75, 12), "M:bare", keep=True), m.add(cylinder(at[1], at[3], r * 1.3, r * 1.15, 12), "M:plate_primer", keep=True)
    m.add(cylinder(at[3], at[5], r, r * .8, 12), "M:tank", keep=True)
    if brake:
        u = d.normalized()
        for a, b_, k in ((0, .16, 1.5), (.16, .22, .95), (.22, .38, 1.5), (.38, .44, .95), (.44, .52, 1.35)):
            m.add(cylinder(at[5] + u * a, at[5] + u * b_, r * k, r * k, 12), "M:cast" if k > 1 else "P:soot", keep=True)


def track_length(m, a, b_, z, w=.6, seed=1, links=None):
    """A run of single track links on the ground from a to b_."""
    rng = random.Random(seed)
    p, q = Vector((*a, z)), Vector((*b_, z))
    d = (q - p)
    n = links or max(3, round(d.length / .16))
    yaw = math.atan2(d.y, d.x)
    bms, pins = [], []
    for k in range(n):
        c = p + d * ((k + .5) / n)
        t = yaw + rng.uniform(-.02, .02)
        dz = .012 * math.sin(k * .7 + seed)
        bms.append(cbox((c.x, c.y, c.z + .03 + dz), (d.length / n * .86, w, .05), t))
        pins.append(cbox((c.x, c.y, c.z + .085 + dz), (.05, .07, .09), t)), pins.append(cbox((c.x + math.cos(t) * d.length / n * .5, c.y + math.sin(t) * d.length / n * .5, c.z + .035 + dz), (.05, w * .96, .045), t))
    m.add(merged(bms), "M:cast", keep=True), m.add(merged(pins), "M:bare", keep=True)


def road_wheel(m, c, r=.42, tilt=0.0, yaw=0.0, stand=False, tag="M:tank"):
    c = Vector(c)
    ax = Vector((math.cos(yaw) * math.cos(tilt), math.sin(yaw) * math.cos(tilt), math.sin(tilt))) if stand else Vector((math.sin(tilt) * math.cos(yaw), math.sin(tilt) * math.sin(yaw), math.cos(tilt)))
    m.add(cylinder(c - ax * .05, c + ax * .05, r, r, 16), "P:tarpaper", keep=True)                                                       # rubber tyre
    m.add(cylinder(c - ax * .06, c + ax * .062, r * .84, r * .84, 16), tag, keep=True), m.add(cylinder(c + ax * .062, c + ax * .11, r * .26, r * .22, 10), "M:cast", keep=True)
    side = ax.orthogonal().normalized()
    up = ax.cross(side)
    m.add(merged([cylinder(c + (side * math.cos(a) + up * math.sin(a)) * r * .60 + ax * .06, c + (side * math.cos(a) + up * math.sin(a)) * r * .60 + ax * .08, .035, .03, 6) for a in [k * math.pi / 4 for k in range(8)]]), "M:bare", keep=True)


def engine(m, o, yaw=0.0, tarp=False):
    """Twelve-cylinder petrol engine on a wooden cradle, about 1.3 x 1.0 x 1.2 m, long side along Y."""
    R = Matrix.Translation(o) @ Matrix.Rotation(yaw, 4, "Z")

    def put(bm, tag):
        bm.transform(R)
        m.add(bm, tag, keep=True)
    for x in (-.42, .42):
        put(box((x - .08, -.95, 0), (x + .08, .95, .16)), "T:tar")
    for y in (-.6, .6):
        put(box((-.6, y - .08, .16), (.6, y + .08, .34)), "T:grey")
    put(prism([(-.25, .34), (.25, .34), (.34, .62), (.30, .72), (-.30, .72), (-.34, .62)], -.68, .68, Matrix.Identity(4)), "M:cast")
    for s in (-1, 1):                                                          # two banks at 60 degrees with their covers
        B = Matrix.Translation((s * .20, 0, .70)) @ Matrix.Rotation(s * math.radians(30), 4, "Y")
        put(box((-.13, -.64, 0), (.13, .64, .34), B), "M:plate_primer"), put(box((-.10, -.66, .34), (.10, .66, .44), B), "M:bare")
        for k in range(6):
            y = -.53 + .212 * k
            put(cylinder(B @ Vector((s * .13, y, .16)), B @ Vector((s * .30, y, .10)), .04, .04, 6), "M:cast"), put(cylinder(B @ Vector((0, y, .44)), B @ Vector((0, y, .49)), .035, .03, 6), "M:bare")
        put(cylinder(B @ Vector((s * .32, -.66, .10)), B @ Vector((s * .32, .7, .10)), .07, .07, 8), "M:cast")
    for y in (-.34, .30):
        put(revolve([(.05, 1.10), (.20, 1.12), (.22, 1.18), (.22, 1.30), (.16, 1.36), (.02, 1.37)], 12, (0, y)), "M:tank")
    put(cylinder((0, .68, .55), (0, .80, .55), .34, .34, 16), "M:bare"), put(cylinder((0, -.68, .60), (0, -.78, .60), .16, .16, 12), "M:cast")
    put(tube([(.1, -.7, .9), (.35, -.78, 1.0), (.5, -.5, .75), (.52, .2, .5)], .028, 5), "M:bare")
    if tarp:
        S = Slope(o + Vector((-.8, -.1, .85)), o + Vector((-.8, 1.1, .75)), o + Vector((.75, -.1, .9)), o + Vector((.75, 1.1, .8)), .0, 4, .06)
        slab(m, S, "P:canvas_olive", .22, .02, None, "P:canvas_grey", "P:canvas_grey", lambda u, v: .62 * math.sin(math.pi * v) ** .6 * (1 - .15 * u), 0, (0, 1, 0, 1), .02, 6)
        m.parts[-1].fit = "area"


def baulks(m, x, y, z, layers, seed=1, along=0.0):
    """Cribbing: crossed layers of sleepers."""
    rng = random.Random(seed)
    for k in range(layers):
        for e in (-.36, .36):
            t = along + (math.pi / 2 if k % 2 else 0) + rng.uniform(-.05, .05)
            c = Vector((x, y, z + .11 + .21 * k)) + Vector((-math.sin(t), math.cos(t), 0)) * e
            d = Vector((math.cos(t), math.sin(t), 0)) * .58
            m.beam(c - d, c + d, .24, .20, rng.choice(["T:tar", "T:grey", "T:grey", "T:boards_old"]), keep=True)


def props():
    """name -> model; each stands on z = 0 round its own origin."""
    out = {}

    def new(name, seed, moss=.25, dust=.7):
        m = Model("SM_VEL_Yard_" + name, seed)
        m.moss, m.dust = moss, dust
        out[name] = m
        return m
    m = new("Stand", 1)                                                        # cribbing under a tank hull: long side of the tank along X, hull floor at 0.62
    for i, (x, y) in enumerate(((-1.7, -.75), (-1.7, .75), (1.5, -.75), (1.5, .75))):
        baulks(m, x, y, 0, 3, 10 + i)
    m.add(cylinder((-2.6, 1.9, 0), (-2.6, 1.9, .5), .13, .09, 8), "M:cast", keep=True), m.add(tube([(-2.6, 1.9, .3), (-3.3, 2.1, .7)], .025, 5), "M:bare", keep=True)              # jack and its bar
    m.add(cbox((-.2, 2.1, .03), (1.2, .8, .06), .2), "M:cast", keep=True), m.add(cbox((-.2, 2.1, .064), (1.08, .68, .004), .2), "P:soot", keep=True)                              # drip pan
    track_length(m, (-2.9, -2.45), (2.7, -2.3), 0.0, .62, 7)
    road_wheel(m, (1.2, 2.2, .07)), road_wheel(m, (1.32, 2.3, .20), tag="M:plate_primer"), road_wheel(m, (2.1, 2.0, .38), .42, .28, 1.3, True)

    m = new("Engine", 2)
    engine(m, Vector((0, 0, 0)), .12), engine(m, Vector((.15, 2.5, 0)), -.25, True)
    m.add(cbox((-1.3, .2, .42), (.7, 1.6, .06), .06), "T:boards_new", keep=True)
    for dx, dy in ((-1.55, -.45), (-1.05, -.45), (-1.55, .85), (-1.05, .85)):
        m.beam((dx, dy, 0), (dx, dy, .4), .08, .08, "T:grey", keep=True)
    m.add(cbox((-1.3, -.2, .58), (.4, .6, .24), .1), "M:plate_paint", keep=True), m.add(cbox((-1.25, .55, .50), (.35, .3, .1), -.2), "M:bare", keep=True)
    m.add(cbox((.1, -1.5, .03), (1.1, .8, .06), -.2), "M:cast", keep=True)

    m = new("Barrels", 3)                                                      # gun barrels on trestles
    for y in (-2.2, 1.6):
        m.beam((-1.5, y, .62), (1.5, y, .62), .2, .2, "T:tar", keep=True)
        for x in (-1.2, 1.2):
            m.beam((x - .25, y, 0), (x, y, .6), .12, .12, "T:grey", keep=True), m.beam((x + .25, y, 0), (x, y, .6), .12, .12, "T:grey", keep=True)
    for i, (x, r, ln) in enumerate(((-1.0, .12, 5.6), (-.35, .10, 5.1), (.3, .12, 6.1), (.95, .09, 4.3))):
        gun_barrel(m, (x, -2.7 + .15 * i, .74 + r), (x + .04 * i, -2.7 + ln, .74 + r), r, i != 3)
    gun_barrel(m, (1.9, 2.6, .16), (2.4, -2.2, .13), .11, False)

    m = new("Tracks", 4)
    for i, (x, l0, l1, w) in enumerate(((-1.5, -3.2, 3.1, .62), (-.7, -2.8, 3.4, .62), (.2, -3.3, 2.2, .52), (.95, -2.0, 3.0, .52))):
        track_length(m, (x, l0), (x + .1, l1), 0, w, 20 + i)
    track_length(m, (-.75, -2.0), (-.65, 1.4), .13, .62, 27)
    rng = random.Random(6)                                                     # one length rolled up
    k0 = 18
    for k in range(k0 + 10):
        a, r = 2 * math.pi * k / k0, .30 + .10 * k / k0
        m.add(cbox((2.1, 1.6 + r * math.cos(a), .52 + r * math.sin(a)), (.52, .13, .05), 0, 0, a + math.pi / 2), "M:cast", keep=True)

    m = new("Wheels", 5)
    for i, (x, y, n) in enumerate(((0, 0, 6), (.95, .1, 4), (.4, .95, 5), (-.6, .85, 2))):
        for k in range(n):
            road_wheel(m, (x + .03 * math.sin(k * 2 + i), y + .03 * math.cos(k * 3 + i), .06 + .125 * k), tag=("M:tank", "M:plate_primer", "M:tank")[(k + i) % 3])
    road_wheel(m, (1.45, -.5, .40), .42, .25, .4, True)
    for z in (0, 1):                                                           # sprocket
        m.add(cylinder((-1.2, -.6, .06 + .3 * z), (-1.2, -.6, .10 + .3 * z), .44, .44, 18), "M:cast", keep=True)
        m.add(merged([cbox((-1.2 + .47 * math.cos(a), -.6 + .47 * math.sin(a), .08 + .3 * z), (.10, .07, .04), a) for a in [2 * math.pi * k / 18 for k in range(18)]]), "M:bare", keep=True)
    m.add(cylinder((-1.2, -.6, .0), (-1.2, -.6, .46), .2, .2, 12), "M:tank", keep=True)

    m = new("Coal", 6, .15, .5)
    m.coal = True
                                                  # coal bay of old sleepers
    for k in range(4):
        for a, c in (((-2.4, -2.0), (-2.4, 2.0)), ((-2.4, -2.0), (1.6, -2.0)), ((-2.4, 2.0), (1.6, 2.0))):
            m.beam((*a, .12 + .24 * k), (*c, .12 + .24 * k + .02 * (k % 2)), .15, .23, ["T:tar", "T:grey", "T:tar", "T:boards_old"][k], slice=1.4)
    for x, y in ((-2.55, -1.0), (-2.55, 1.0), (-.8, -2.15), (-.8, 2.15), (1.4, -2.15), (1.4, 2.15)):
        m.beam((x, y, -.2), (x, y, 1.15), .14, .14, "M:cast", keep=True)
    m.add(blob((-.7, 0, .1), (1.75, 1.85, 1.15), 3, .2, 3, floor=-.1), "SCRAP", keep=True), m.add(blob((1.1, .4, 0), (1.3, 1.5, .4), 5, .3, 3, floor=-.1), "SCRAP", keep=True)
    m.smoke.append((Vector((-.6, 0, .5)), 2.8, .75))
    m.beam((1.6, -.9, .3), (.6, -.2, 1.2), .05, .05, "T:boards_new", keep=True), m.add(cbox((1.72, -.98, .2), (.3, .28, .03), .6, .6), "M:bare", keep=True)

    m = new("Scrap", 7, .35, .7)                                               # cut-up armour, sheets, a bent gun shield
    m.add(blob((0, 0, 0), (2.4, 2.9, .75), 8, .3, 3, floor=-.15), "SCRAP", keep=True)
    rng = random.Random(77)
    for k in range(26):
        a, d = rng.uniform(0, 6.28), math.sqrt(rng.random()) * 2.5
        s = (rng.uniform(.5, 1.6), rng.uniform(.4, 1.1), rng.uniform(.03, .10))
        m.add(cbox((d * math.cos(a), d * 1.15 * math.sin(a), .8 * max(0, 1 - d / 2.7) + .15), s, rng.uniform(0, 6.28), rng.uniform(-.6, .6), rng.uniform(-.6, .6)), rng.choice(["M:tank", "M:plate_primer", "M:tin_rust", "M:tin_rust", "M:plate_paint", "M:cast", "M:bare"]), keep=True)
    for k in range(7):
        a = rng.uniform(0, 6.28)
        m.add(tube([(1.2 * math.cos(a), 1.2 * math.sin(a), .5), (2.0 * math.cos(a + .2), 2.0 * math.sin(a + .2), rng.uniform(.6, 1.3)), (2.7 * math.cos(a + .1), 2.7 * math.sin(a + .1), .1)], .035, 5), rng.choice(["M:cast", "M:bare"]), keep=True)
    road_wheel(m, (-1.4, 1.5, .55), .42, .6, .4), gun_barrel(m, (-1.8, -2.2, .4), (1.6, -1.0, .9), .10, False)

    m = new("Bench", 8)                                                        # welder's corner: bench, vice, bottles, plates against a rack
    m.add(box((-.45, -1.3, .82), (.45, 1.3, .92)), "T:boards_old", 1.0)
    for x, y in ((-.36, -1.2), (.36, -1.2), (-.36, 1.2), (.36, 1.2)):
        m.beam((x, y, 0), (x, y, .82), .10, .10, "T:tar", keep=True)
    m.add(cbox((-.25, .8, 1.02), (.18, .32, .2)), "M:cast", keep=True), m.add(cbox((-.25, .98, 1.06), (.2, .06, .14)), "M:bare", keep=True), m.add(cbox((.1, -.5, .97), (.5, .7, .1), .2), "M:plate_paint", keep=True)
    m.add(cbox((-.1, .2, .96), (.3, .3, .08), .5), "M:bare", keep=True), m.add(cbox((0, -.1, .3), (.7, 1.9, .05)), "T:grey", keep=True), m.add(cbox((.0, .4, .45), (.5, .6, .26), .1), "P:crate", keep=True, fit=True)
    for k, t in enumerate(("M:plate_primer", "M:tank", "M:bare", "M:tin_rust")):
        m.add(cbox((1.5 + .10 * k, .3 - .12 * k, .72 - .05 * k), (.05, 2.0 - .2 * k, 1.5 - .1 * k), .03 * k, .22), t, keep=True)
    for y in (-.8, 1.3):
        m.beam((1.95, y, 0), (1.95, y, 1.5), .08, .08, "M:cast", keep=True)
    m.beam((1.95, -.9, 1.4), (1.95, 1.4, 1.4), .08, .08, "M:cast", keep=True)

    m = new("Buffer", 9)                                                       # end of the siding; the wagon comes from -Y, z = 0 is the ground, rail head at 0.28
    for x in (-.75, .75):
        m.add(tube([(x, -1.4, .28), (x, -.5, .36), (x, .1, .75), (x, .35, 1.25)], .06, 6), "M:cast", keep=True), m.beam((x, 1.6, .15), (x, .3, 1.15), .10, .12, "M:cast", keep=True)
    m.beam((-1.45, .12, 1.26), (1.45, .12, 1.26), .32, .36, "T:tar", keep=True)
    for x in (-1.1, 0, 1.1):
        m.add(cbox((x, -.05, 1.26), (.34, .03, .34)), "P:paint_white", keep=True, fit=True)
    for x in (-.88, .88):
        m.add(cylinder((x, -.05, 1.26), (x, -.22, 1.26), .22, .20, 12), "M:cast", keep=True)
    m.add(blob((0, 1.3, 0), (1.9, 1.3, .7), 4, .25, 3, floor=-.2), "MUD", keep=True), m.beam((-1.3, 1.5, .1), (1.3, 1.5, .1), .2, .24, "T:grey", keep=True)

    m = new("SwitchStand", 10)
    m.beam((-.5, 0, .06), (.9, 0, .06), .24, .16, "T:tar", keep=True), m.add(cbox((.45, 0, .3), (.3, .22, .34)), "M:cast", keep=True)
    m.add(tube([(.45, 0, .4), (.45, .62, .95)], .03, 6), "M:bare", keep=True), m.add(cylinder((.45, .60, .93), (.45, .74, 1.05), .10, .10, 8), "M:cast", keep=True)
    m.add(cylinder((.45, 0, .4), (.45, 0, 1.45), .035, .035, 6), "M:cast", keep=True), m.add(cbox((.45, 0, 1.62), (.26, .26, .34)), "M:plate_paint", keep=True), m.add(cbox((.32, 0, 1.62), (.01, .18, .18)), "P:paint_white", keep=True, fit=True)
    m.beam((-.5, 0, .2), (-2.4, 0, .2), .04, .04, "M:bare", keep=True)

    m = new("Signal", 11, .4, .4)                                              # semaphore: mast of two U-irons, arm at danger, small lamp
    for x in (-.13, .13):
        m.beam((x, 0, -.3), (x * .6, 0, 6.6), .06, .10, "M:cast", slice=1.6)
    for k in range(11):
        z = .5 + .56 * k
        m.beam((-.13, 0, z), (.12, 0, z + .5), .02, .05, "M:bare" if k % 4 == 1 else "M:cast", keep=True)
    m.add(cbox((0, 0, .1), (.8, .8, .4)), "STONE", keep=True), m.add(revolve([(.09, 6.6), (.12, 6.68), (.09, 6.8), (.02, 7.0)], 8), "M:cast", keep=True)
    m.add(box((-.10, -.18, 6.05), (-.06, 1.5, 6.33)), "M:plate_primer", keep=True), m.quad([(-.105, y, z) for y, z in ((1.0, 6.07), (1.25, 6.07), (1.25, 6.31), (1.0, 6.31))], "P:paint_white", (-1, 0, 0))
    m.add(cylinder((-.10, -.35, 6.2), (-.06, -.35, 6.2), .16, .16, 10), "M:bare", keep=True)
    m.add(cbox((.05, -.35, 5.9), (.24, .22, .34)), "M:cast", keep=True), m.quad([(-.075, -.35 + a, 5.92 + c) for a, c in ((-.07, -.07), (.07, -.07), (.07, .07), (-.07, .07))], "G:lamp", (-1, 0, 0))
    for e in (-.17, .17):
        m.beam((.30, e, 0), (.26, e, 5.6), .035, .035, "M:cast", keep=True)
    for k in range(14):
        m.beam((.30, -.17, .4 + .38 * k), (.30, .17, .4 + .38 * k), .03, .03, "M:cast", keep=True)
    m.add(tube([(.0, .25, .5), (.0, .2, 3), (-.03, .1, 6.1)], .012, 4), "M:bare", keep=True), m.add(cbox((.0, .32, .75), (.12, .3, .5)), "M:cast", keep=True)

    m = new("Culvert", 12, .8, .4)                                            # timber ramp and planks for the wagons of the siding: end ramp for tanks
    for k in range(9):
        m.beam((-1.7, -2.0 + .45 * k, .10 + .115 * k), (1.7, -2.0 + .45 * k, .10 + .115 * k), .44, .16, "T:grey" if k % 3 else "T:boards_old", keep=True)
    for x in (-1.4, 1.4):
        m.beam((x, -2.2, -.02), (x, 1.9, .98), .24, .24, "T:tar", keep=True), m.beam((x, 1.7, -.2), (x, 1.7, .95), .26, .26, "T:tar", keep=True)
    for name, lx, ly, seed in (("Setts_A", 6.0, 14.0, 31), ("Setts_B", 5.0, 9.0, 32)):              # paving before the doors: straight side at +X against the wall, the others lost in the cinder
        m = new(name, seed, .3, .28)
        c = .5
        for k in range(int(ly / 2) + 1):                                    # a trodden, oily yard, not swept stone
            m.smoke.append((Vector((0, k * 2 - ly / 2, 0)), 4.5, .42))
        nx, ny = int(lx / c), int(ly / c)

        def there(i, j):
            if not (0 <= i < nx and 0 <= j < ny):
                return False
            rim = min((i + .5) * c, (j + .5) * c, (ny - j - .5) * c)
            return rim > .1 + 4.4 * nz((i * c, j * c, seed), .8, seed) ** 1.9
        cells = [(i, j) for i in range(nx) for j in range(ny) if there(i, j)]
        ids, pts = {}, []
        for i, j in cells:
            for q in ((i, j), (i, j + 1), (i + 1, j + 1), (i + 1, j)):
                if q not in ids:
                    ids[q] = len(pts)
                    rim = any(not there(q[0] - a, q[1] - b_) for a in (0, 1) for b_ in (0, 1)) and q[0] < nx
                    x, y = q[0] * c - lx / 2, q[1] * c - ly / 2
                    pts.append((x + (.3 * (nz((x, y, 5), .9, seed) - .5) if rim else 0), y + (.3 * (nz((x, y, 9), .9, seed) - .5) if rim else 0), -.09 if rim else .035 + .05 * nz((x, y, 1), .45, seed)))
        bm = _bm(pts, [tuple(ids[q] for q in ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))) for i, j in cells])
        bm.normal_update()
        if sum(f.normal.z for f in bm.faces) < 0:
            bmesh.ops.reverse_faces(bm, faces=bm.faces)
        m.add(bm, "SETTS", keep=True)
        rng = random.Random(seed)
        edge = [q for q in ids if any(not there(q[0] - a, q[1] - b_) for a in (0, 1) for b_ in (0, 1)) and q[0] < nx - 1]
        for q in rng.sample(edge, min(len(edge), 22)):                          # setts that came loose
            x, y = q[0] * c - lx / 2 + rng.uniform(-.5, .3), q[1] * c - ly / 2 + rng.uniform(-.4, .4)
            m.add(cbox((x, y, .03), (.17, .20, .15), rng.uniform(0, 3), rng.uniform(-.4, .4), rng.uniform(-.4, .4)), "STONE", keep=True)

    m = new("Slabs", 33, .3, .3)
    for k in range(-2, 3):
        m.smoke.append((Vector((k * 2, -1, 0)), 5.5, .55))
    # hardstand of concrete slabs under a tank on its stands; long side along X like the stand
    rng = random.Random(33)
    for i in range(4):
        for j in range(3):
            x, y = -3 + 2 * i, -3 + 2 * j
            if (i, j) == (3, 0):                                               # one is gone
                m.add(blob((x, y, -.05), (1.0, 1.0, .12), 4, .3, 3, floor=-.2), "BALLAST", keep=True)
                continue
            z, t, u = rng.uniform(-.045, -.02), rng.uniform(-.012, .012), rng.uniform(-.012, .012)
            if (i, j) in ((0, 2), (2, 1)):                                     # broken in two, the halves lean against each other
                m.add(cbox((x - .48, y, z), (.93, 1.95, .18), .02, t + .03, u), "FLOOR", keep=True), m.add(cbox((x + .5, y, z), (.95, 1.95, .18), -.03, t - .03, u), "FLOOR", keep=True)
            else:
                m.add(cbox((x, y, z), (1.95, 1.95, .18), rng.uniform(-.008, .008), t, u), "FLOOR", keep=True)

    m = new("Load_A", 34, .1, .5)                                              # on a truck, z = 0 is the bed: an engine under canvas, two crates
    engine(m, Vector((-.35, 0, .12)), math.pi / 2, True)
    for x in (-1.2, .5):
        m.beam((x, -.8, .06), (x, .8, .06), .12, .12, "T:grey", keep=True)
    m.add(cbox((1.25, -.45, .3), (.7, .75, .6), .04), "P:crate", keep=True, fit=True), m.add(cbox((1.25, .42, .24), (.72, .7, .48), -.06), "P:crate", keep=True, fit=True)
    m.add(cbox((1.22, .40, .60), (.5, .5, .22), .3), "M:plate_paint", keep=True)

    m = new("Load_B", 35, .1, .5)                                              # road wheels, crates, lathe parts, a rolled track
    for k in range(5):
        road_wheel(m, (-1.1, -.4 + .01 * k, .07 + .125 * k), tag=("M:tank", "M:plate_primer")[k % 2])
    for k in range(3):
        road_wheel(m, (-1.05, .5, .07 + .125 * k), tag="M:tank")
    m.add(cbox((.0, -.42, .34), (.95, .8, .68), .03), "P:crate", keep=True, fit=True), m.add(cbox((.05, .48, .22), (1.0, .75, .44), -.05), "P:crate", keep=True, fit=True), m.add(cbox((.05, .46, .54), (.6, .6, .2), .2), "M:cast", keep=True)
    for k in range(28):
        a, r = 2 * math.pi * k / 18, .30 + .10 * k / 18
        m.add(cbox((1.2, -.05 + r * math.cos(a), .50 + r * math.sin(a)), (.52, .13, .05), 0, 0, a + math.pi / 2), "M:cast", keep=True)
    m.beam((-1.6, .92, .08), (1.6, .88, .08), .10, .10, "M:bare", keep=True)
    out["Ramp"] = out.pop("Culvert")
    out["Ramp"].name = "SM_VEL_Yard_Ramp"
    for m in out.values():
        if not m.hulls and m.name.rsplit("_", 1)[1] in ("Stand", "Engine", "Barrels", "Wheels", "Coal", "Scrap", "Bench", "Buffer"):
            lo, hi = [1e9] * 3, [-1e9] * 3
            for p in m.parts:
                a, c = L.C._bbox(p.bm)
                lo, hi = [min(u, v) for u, v in zip(lo, a)], [max(u, v) for u, v in zip(hi, c)]
            m.hull_box(lo, hi)
    return out


# ------------------------------------------------------------------ run
def main():
    import bpy
    a = sys.argv[sys.argv.index("--") + 1:]
    tag = next((x[4:] for x in a if x.startswith("tag=")), "a")
    for kit in [k for k in ("chimney", "shed", "wagons", "props") if k in a]:
        L.C.reset()
        built = []
        if kit in ("chimney", "shed"):
            fn = chimney if kit == "chimney" else shed
            for ruin in (False, True):
                built.append(L.finish(fn(ruin).body))
        elif kit == "wagons":
            built = [L.finish(m) for m in (wagon_coal(), wagon_van(), wagon_flat())]
        else:
            built = [L.finish(m) for n, m in props().items() if "new" not in a or n[:5] in ("Setts", "Slabs", "Load_")]      # new: a look at the last pieces only
        if "shots" in a:
            L.stage()
            p = L.OUT + "pics/%s_%s_" % (kit, tag)
            obs = [o for o, _h, _i in built]
            if kit in ("chimney", "shed"):
                gap = 16 if kit == "chimney" else 0
                for o in obs:
                    r = o.name.endswith("Ruin")
                    o.location = (0, -gap / 2 if r else gap / 2, 0) if kit == "chimney" else ((-13 if r else 0), 0, 0)
                L.shoot(p + "night.jpg", (-5 if kit == "shed" else 0, 4 if kit == "chimney" else 0, 5 if kit == "chimney" else 2), 30, 52 if kit == "chimney" else 57)
                L.shoot(p + "day.jpg", (-5 if kit == "shed" else 0, 4 if kit == "chimney" else 0, 5 if kit == "chimney" else 2), 30, 52 if kit == "chimney" else 57, night=False)
            elif kit == "wagons":
                for i, o in enumerate(obs):
                    o.location = (4 - 5.5 * i, 0, 0.28)
                L.shoot(p + "night.jpg", (-1.5, 0, 1), 15, 50, lamps=[(-8, 0, 4, "amber", 500, 14)]), L.shoot(p + "day.jpg", (-1.5, 0, 1), 15, 50, night=False)
            else:
                for i, o in enumerate(obs):
                    o.location = (7 - 7.5 * (i // 4), -(-13 + 8.5 * (i % 4)), 0)
                L.shoot(p + "night.jpg", (0, 0, 0), 17, 55, lamps=[(3, -9, 4, "amber", 500, 14), (3, 6, 4, "amber", 500, 14), (-5, -2, 4, "amber", 500, 14)]), L.shoot(p + "day.jpg", (0, 0, 0), 17, 55, night=False)
            for o in obs:
                o.location = (0, 0, 0)
        if "export" in a:
            bpy.ops.wm.save_as_mainfile(filepath="V:/RR_Velbert/blender/workshop/%s.blend" % kit, compress=True)
            L.export(built, kit)


main()
