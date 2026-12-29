"""Mill 2, the rolling hall of about 1890: brick, cast-iron windows, glass lantern, tarred felt roof under welded plates. Footprint 18 x 40 m, yard south."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from vel_lib import *  # noqa: E402,F401,F403

XA, XN, X1, HY = -8.7, -1.6, 8.7, 19.7                                         # aisle front, nave front, back, half length
ZA, ZT, ZE, RX, RZ = 4.9, 6.7, 8.3, 3.55, 10.1                                  # aisle eave, aisle top, nave eave, ridge


def build(ruin=False):
    b = Build("Mill2", 23, ruin, "BRICK")
    m, rng = b.body, b.rng
    m.moss, m.dust = .42, .45
    A = Slope((XA - .35, -HY - .2, ZA), (XA - .35, HY + .2, ZA), (XN, -HY - .2, ZT), (XN, HY + .2, ZT), .10, 2.3, .05)
    S = Slope((XN - .35, -HY - .2, ZE), (XN - .35, HY + .2, ZE), (RX, -HY - .2, RZ), (RX, HY + .2, RZ), .12, 5.1, .05)
    N = Slope((X1 + .35, HY + .2, ZE), (X1 + .35, -HY - .2, ZE), (RX, HY + .2, RZ), (RX, -HY - .2, RZ), .12, 8.3, .05)
    wounds = [(-5.5, 6.0, 6.4), (3.5, -4.5, 6.6), (4.0, 14.5, 5.6), (-4.5, -14.5, 4.6), (7.5, 5, 4)]

    def keep_of(sl):
        def keep(u, v):
            p = sl.at(u, v)
            return all(math.hypot(p.x - x, p.y - y) > r * (.7 + .6 * nz((p.x, p.y, 3), .5, 17)) for x, y, r in wounds)
        return keep if ruin else None
    ka, ks, kn = keep_of(A), keep_of(S), keep_of(N)

    # --- south front: ten bays, pilasters, two gates
    F = frame((XA, 0, 0), (0, 1, 0), (-1, 0, 0))
    bays = [-HY + 1.97 + 3.94 * k for k in range(10)]
    gates = {2: -1, 7: 1}
    ops = [dict(kind="window", s=s, z=1.25, w=2.1, h=3.0, arch=True) for k, s in enumerate(bays) if k not in gates]
    ops += [dict(kind="door", s=bays[k], z=0, w=3.3 if k == 2 else 3.4, h=4.1, tag="T:green" if k == 2 else "T:boards_old", open=.9, open_left=.0 if k == 2 else .5, rail=1.1, lintel="M:plate_primer") for k in gates]
    ops[4] = dict(kind="bricked", s=bays[6 if 6 not in gates else 5], z=1.25, w=2.1, h=2.6, tag="STONE")
    b.wall(F, [(-HY, -.4), (HY, -.4), (HY, ZA + .02), (-HY, ZA + .02)], .55, "BRICK", ops)
    for k in range(11):
        s = -HY + 3.94 * k
        s = clamp(s, -HY + .33, HY - .33)
        m.add(lbox(F, s - .33, s + .33, -.05, .20, -.4, ZA - .35), "BRICK", 1.8)
        m.add(lbox(F, s - .40, s + .40, -.05, .27, -.4, .75), "STONE")
        m.add(lbox(F, s - .38, s + .38, -.05, .26, ZA - .35, ZA - .12), "STONE")
    for k in range(int(HY * 2 / .42)):                                         # dentils under the eave
        s = -HY + .21 + k * .42
        m.add(lbox(F, s - .11, s + .11, -.05, .16, ZA - .32, ZA - .10), "BRICK", keep=False)
    m.add(lbox(F, -HY, HY, -.05, .20, ZA - .10, ZA + .02), "BRICK", 3)

    # --- nave front above the aisle: a strip of small windows
    Fn = frame((XN, 0, 0), (0, 1, 0), (-1, 0, 0))
    b.wall(Fn, [(-HY, -.4), (HY, -.4), (HY, ZE + .1), (-HY, ZE + .1)], .5, "BRICK",
           [dict(kind="hole", s=s, z=-.1, w=3.0, h=4.4) for s in bays[1::2]] + [dict(kind="window", s=s, z=ZT + .35, w=2.3, h=.95, lintel="M:cast") for s in bays])
    Fb = frame((X1, 0, 0), (0, 1, 0), (1, 0, 0))
    b.wall(Fb, [(-HY, -.4), (HY, -.4), (HY, ZE + .1), (-HY, ZE + .1)], .55, "BRICK",
           [dict(kind="window", s=s, z=2.2, w=1.9, h=3.6, arch=True, lit=.6) for s in bays[::2]] + [dict(kind="bricked", s=s, z=2.2, w=1.9, h=3.0, tag="STONE") for s in (bays[3],)])
    for k in range(6):
        s = clamp(-HY + 7.88 * k, -HY + .35, HY - .35)
        m.add(lbox(Fb, s - .35, s + .35, -.05, .3, -.4, ZE - .3), "BRICK", 2.2)

    # --- gables with stepped parapet
    for o in (1, -1):
        G = frame((0, o * HY, 0), (1, 0, 0), (0, o, 0))
        steps = [(XN, ZE + .5), (XN + 1.5, ZE + .5), (XN + 1.5, RZ + .05), (RX - 1.5, RZ + .05), (RX - 1.5, RZ + 1.0), (RX + 1.5, RZ + 1.0), (RX + 1.5, RZ + .05), (X1 - 1.6, RZ + .05), (X1 - 1.6, ZE + .5), (X1, ZE + .5)]
        ops = [dict(kind="window", s=RX, z=6.3, w=2.2, h=3.0, arch=True)] + [dict(kind="window", s=s, z=1.6, w=1.9, h=3.4, arch=True) for s in ((.6, 6.6) if o > 0 else (.8, RX, 6.4))]
        if o > 0:
            ops.append(dict(kind="door", s=RX, z=0, w=3.0, h=3.4, tag="M:plate_paint", open=.4, rail=.8))
        b.wall(G, [(XN, -.4), (X1, -.4)] + steps[::-1], .55, "BRICK", ops)
        for (p, q) in ((0, 1), (2, 3), (4, 5), (6, 7), (8, 9)):
            m.add(lbox(G, steps[p][0] - .1, steps[q][0] + .1, -.68, .13, steps[p][1], steps[p][1] + .17), "STONE", 1.5)
        b.wall(G, [(XA, -.4), (XN, -.4), (XN, ZT + .55), (XA, ZA + .5)], .55, "BRICK", [dict(kind="window", s=-5.2, z=1.4, w=1.9, h=2.9, arch=True)])
        for k in range(8):
            t0, t1 = k / 8, (k + 1) / 8 - .006
            m.beam((XA - .1 + (XN - XA) * t0, o * (HY - .27), ZA + .58 + (ZT - ZA) * t0), (XA - .1 + (XN - XA) * t1, o * (HY - .27), ZA + .58 + (ZT - ZA) * t1), .72, .15, "STONE")

    # --- roofs
    slab(m, A, "FELT", 1.1, .14, ka, jag=.3 if ruin else .1)
    lx, lv = 1.55, 1 - 1.95 / S.w if False else None                            # lantern half width; the felt stops under it
    slab(m, S, "FELT", 1.1, .14, ks, jag=.3 if ruin else .1)
    slab(m, N, "FELT", 1.5, .14, kn, jag=.3 if ruin else .1)
    rafters(m, A, 1.97, .12, .22, "M:plate_primer", ka), rafters(m, S, 1.97, .12, .22, "M:plate_primer", ks), rafters(m, N, 1.97, .12, .22, "M:plate_primer", kn)
    gutter(m, A, (-1, 0, 0), "M:tin_rust", (.1, .5, .9)), gutter(m, S, (-1, 0, 0), "M:tin_grey", (.3, .8), ZT + .2, .3)
    for y in [-HY + 3.94 * k for k in range(1, 10)]:                             # iron trusses
        if ruin and rng.random() < .5:
            x = rng.uniform(-3, 4)
            m.beam((x, y, .5), (x + rng.uniform(3, 5), y + rng.uniform(-3, 3), rng.uniform(1.5, 5.5)), .14, .3, "M:tin_rust" if rng.random() < .3 else "M:plate_primer", keep=True)
            continue
        m.beam((XN, y, ZE - .1), (X1 - .4, y, ZE - .1), .12, .16, "M:plate_primer", keep=True)
        for t in (.2, .5, .8):
            x = XN + (X1 - XN) * t
            m.beam((x, y, ZE - .1), (x + .7, y, ZE + 1.0), .08, .08, "M:plate_primer", keep=True)
        m.add(cylinder((XN + .25, y, 0), (XN + .25, y, ZT - .3), .16, .13, 8), "M:cast", keep=True)
    # glass lantern along the ridge
    y0, y1, w, zb, zt = -14.6, 13.2, 2.0, RZ - .85, RZ + 1.55
    L_ = Slope((RX - w, y0, zb + .75), (RX - w, y1, zb + .75), (RX - .12, y0, zt), (RX - .12, y1, zt), .06, 3, .02)
    R_ = Slope((RX + w, y1, zb + .75), (RX + w, y0, zb + .75), (RX + .12, y1, zt), (RX + .12, y0, zt), .06, 4, .02)
    kl = ks
    if not ruin:
        glazing(b, L_, pane=1.2, rows=2, patched=.27, seed=6), glazing(b, R_, pane=1.7, rows=1, patched=.35, seed=7)
        m.beam((RX, y0 - .2, zt + .06), (RX, y1 + .2, zt + .06), .36, .14, "M:tin_grey", slice=1.6)
        for o in (-1, 1):
            m.add(box((RX + o * w - .08, y0, zb - .6), (RX + o * w + .08, y1, zb + .8)), "M:plate_paint", 1.6, keep=True)
        for y, o in ((y0, -1), (y1, 1)):
            G = frame((0, y, 0), (1, 0, 0), (0, o, 0))
            m.add(prism([(RX - w, zb - .5), (RX + w, zb - .5), (RX + w, zb + .75), (RX, zt), (RX - w, zb + .75)], -.06, .06, G), "M:tin_rust", keep=True)
    else:
        for k in range(14):
            y = y0 + (y1 - y0) * k / 13
            if ks(clamp((y + HY) / (2 * HY)), .8) or rng.random() < .3:
                for o in (-1, 1):
                    m.beam((RX + o * w, y, zb), (RX, y + rng.uniform(-.2, .2), zt - rng.uniform(0, .5)), .07, .12, "M:cast", keep=True)

    if not ruin:
        # box skylights on the aisle, two of them welded shut with armour plate
        for k, u in enumerate((.10, .30, .50, .74, .92)):
            if k in (1, 4):
                patch(m, A, "plate", u - .055, u + .055, .26, .80, 60 + k, .15)
                continue
            K = Slope(A.at(u - .045, .30, .45), A.at(u + .045, .30, .45), A.at(u - .045, .74, .85), A.at(u + .045, .74, .85), 0, k, 0)
            m.add(A.box(u - .048, u + .048, .28, .76, .0, .46), "T:grey", keep=True)
            glazing(b, K, pane=.9, rows=2, patched=.18, seed=70 + k, base=.06)
            m.runs.append((A, u, .28, 1.0, "rust"))
        patch(m, A, "tin", .37, .455, .05, .62, 61, .15), patch(m, A, "tarp", .60, .685, .10, .86, 62, .15), patch(m, A, "tin", .82, .87, .35, .97, 63, .15)
        patch(m, S, "plate", .06, .15, .12, .52, 64, .15), patch(m, S, "tin", .70, .80, .08, .50, 65, .15), patch(m, N, "tin", .3, .5, .2, .7, 66, .15)
        for u in (.27, .56, .90):
            cowl(m, S, u, .24, .95)
        cowl(m, A, .565, .70, .7), pipe(m, A, .21, .55, 2.6, .16), pipe(m, A, .98, .7, 1.6), ladder(m, A, .24, .03, .98), ladder(m, S, .42, .02, .45)
        # riveted water tank on the west end of the nave
        tx, ty, tz = RX - .2, -17.4, RZ - .25
        for dx in (-1.1, 1.1):
            for dy in (-1.1, 1.1):
                m.beam((tx + dx, ty + dy, tz - 1.2), (tx + dx * .9, ty + dy * .9, tz + 1.0), .14, .14, "M:plate_primer", keep=True)
        m.add(cylinder((tx, ty, tz + 1.0), (tx, ty, tz + 1.14), 1.75, seg=14), "T:grey", keep=True)
        m.add(revolve([(1.55, tz + 1.14), (1.6, tz + 1.8), (1.6, tz + 3.2), (1.64, tz + 3.25), (1.64, tz + 3.33), (.12, tz + 3.85)], 16, (tx, ty)), "M:plate_paint", keep=True)
        for z in (1.7, 2.45):
            m.add(revolve([(1.6, tz + z - .05), (1.66, tz + z - .05), (1.66, tz + z + .05), (1.6, tz + z + .05)], 16, (tx, ty), closed_profile=True), "M:tin_rust", keep=True)
        m.add(tube([(tx - 1.6, ty + .3, tz + 1.4), (tx - 2.2, ty + .3, tz + 1.2), (tx - 2.3, ty + .3, tz - .9), (XN - .2, ty + .3, ZE + .5), (XN - .25, ty + .3, ZT + .4)], .07, 6), "M:tin_rust", keep=True)
        for s in (bays[2] - 2.4, bays[7] + 2.45, bays[5]):
            b.lamp(F, s, 4.2)
        q = [F @ Vector(p) for p in ((bays[7] + 2.0, .22, 2.0), (bays[7] + 3.1, .22, 2.0), (bays[7] + 3.1, .22, 3.1), (bays[7] + 2.0, .22, 3.1))]
        m.quad(q, "P:sign_smoke", (-1, 0, 0))
        for k in (2, 7):
            y = bays[k]
            b.lit.quad([(XA + 4.8, y + a, z) for a, z in ((-2.4, .1), (2.4, .1), (2.4, 4.2), (-2.4, 4.2))], "G:glass_lit", (-1, 0, 0))
        m.smoke.append((Vector((RX, 0, RZ + 1)), 5, .45))
    else:
        m.smoke.append((Vector((1, 2, 5)), 13, .75))

    # --- floor, craneway, benches
    m.add(box((XA + .3, -HY + .3, -.35), (X1 - .3, HY - .3, .04)), "FLOOR", 2.4, keep=True)
    m.beam((XN + .6, -HY + .6, 6.0), (XN + .6, HY - .6, 6.0 if not ruin else 2.5), .26, .5, "M:plate_primer", keep=True)
    m.beam((X1 - .8, -HY + .6, 6.0), (X1 - .8, HY - .6, 6.0), .26, .5, "M:plate_primer", keep=True)
    if not ruin:
        m.add(box((XN + .6, -3.4, 6.3), (X1 - .8, -2.9, 6.9)), "M:tank", keep=True), m.add(box((XN + .6, -1.9, 6.3), (X1 - .8, -1.4, 6.9)), "M:tank", keep=True)
    else:
        m.beam((XN + 1, -3, 5.6), (X1 - 2, 1.0, 1.2), .4, .55, "M:tank", keep=True)
        for c, r, i in (((XA, 6.2, 4.3), (2.0, 5.6, 4.0), 13), ((XN, 5.5, 7.6), (1.8, 5.0, 3.0), 14), ((X1, 4, 7.4), (2.0, 6.0, 4.2), 15), ((RX, HY, 9.5), (4.6, 2.0, 3.8), 16), ((XA, -14.5, 4.9), (1.8, 3.2, 2.6), 17),
                        ((XN, -5, 7.8), (1.8, 4.2, 2.6), 18), ((RX + 1, -HY, 10.6), (3.4, 2.0, 2.6), 19), ((X1, -13, 8.0), (2.0, 4.0, 2.6), 20)):
            m.bite(c, r, i, .7, (.55, .5, .31))
        for i, (x, y, rx, ry, h) in enumerate(((-5.2, 6.4, 3.4, 5.6, 2.6), (3.6, -4.5, 4.6, 5.4, 2.7), (4.4, 14, 3.6, 4.4, 2.8), (-5.0, -14.6, 3.0, 3.6, 1.8), (6.4, 5, 2.0, 4.6, 1.8), (-1, 0, 2.4, 3.2, 1.3))):
            m.rubble(x, y, rx, ry, h, 80 + i, "BRICK", wood=6)
            shards(m, x, y, rx, ry, h, "FELT", 9, i, (1.3, 1.0, .03)), shards(m, x, y, rx, ry, h, "P:glass_dark", 5, i + 9, (.9, .6, .03))
        m.add(revolve([(1.5, 3.2), (1.6, 3.9), (1.6, 5.3), (1.6, 5.4)], 14, (0, 0)), "M:plate_paint", keep=True).bm.transform(Matrix.Translation((2.0, -15.6, -.6)) @ Matrix.Rotation(1.25, 4, "X") @ Matrix.Translation((0, 0, -3.4)))

    m.hull([(x, y, z) for y in (-HY, HY) for x, z in ((XA, -.4), (X1, -.4), (X1, 2.4 if ruin else ZE), (XN, 2.4 if ruin else ZE), (XA, 2.2 if ruin else ZA))])
    if not ruin:
        m.hull([(x, y, z) for y in (-HY, HY) for x, z in ((XN - .3, ZE), (X1 + .3, ZE), (RX, RZ + .12))])
        m.hull([(x, y, z) for y in (y0, y1) for x, z in ((RX - w, RZ - .9), (RX + w, RZ - .9), (RX + w, zb + .8), (RX - w, zb + .8), (RX, zt))])
    m.nav_box((-9, -20), (9, 20))
    return b


if __name__ == "__main__":
    import run_mill
    run_mill.main("mill2", build, lamps=[(-9.8, y, 3.8, "amber", 420, 11) for y in (-12.2, 12.3, 2)] + [(-6.5, y, 3.0, "amber", 700, 11) for y in (-9.9, 9.8)])
