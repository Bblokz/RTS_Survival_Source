"""Mill 1, the old hammer mill: quarry stone, slate roof mended with everything a tank shop has. Footprint 18 x 36 m, south (-x) is the yard."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from vel_lib import *  # noqa: E402,F401,F403


X0, X1, HY = -5.6, 8.7, 17.7                                                   # main hall
EAVE_S, EAVE_N, RX, RZ = 4.6, 5.2, 2.6, 12.6
WX, WY, WE, WR = -8.7, 4.6, 5.3, 10.3                                          # yard gable: front, half width, eave, ridge


def dormer(b, S, u, v, w=2.0, h=1.25, roof="M:tin_rust"):
    """Shed dormer on the south slope."""
    m, p = b.body, S.at(u, v, .1)
    back = 2.4
    prof = [(p.x, p.z - .5), (p.x, p.z + h + .35), (p.x + back, p.z + h + .85), (p.x + back, p.z - .5)]
    M = Matrix(((1, 0, 0, 0), (0, 1, 0, p.y), (0, 0, 1, 0), (0, 0, 0, 1)))
    m.add(prism(prof, -w / 2, w / 2, M), "T:boards_old", keep=True)
    F = frame((p.x, p.y, 0), (0, 1, 0), (-1, 0, 0))
    for s in (-w / 2, w / 2):
        m.add(lbox(F, s - .09, s + .09, -.05, .08, p.z - .1, p.z + h + .35), "T:tar", keep=True)
    m.add(lbox(F, -w / 2 - .1, w / 2 + .1, -.05, .14, p.z - .12, p.z + .1), "T:grey", keep=True)
    m.add(lbox(F, -.05, .05, 0, .08, p.z + .1, p.z + h + .2), "T:tar", keep=True)
    for s0, s1 in ((-w / 2 + .09, -.05), (.05, w / 2 - .09)):
        q = [F @ Vector(k) for k in ((s0, .012, p.z + .1), (s1, .012, p.z + .1), (s1, .012, p.z + h + .15), (s0, .012, p.z + h + .15))]
        m.quad(q, "P:glass_dark", (-1, 0, 0))
        if not b.ruin:
            b.lit.quad([k + Vector((-.012, 0, 0)) for k in q], "G:glass_lit", (-1, 0, 0))
            b.dark.quad([k + Vector((-.05, 0, 0)) for k in q], "G:cover_crack" if u < .3 else "P:cover_board", (-1, 0, 0))
    R = Slope((p.x - .35, p.y - w / 2 - .25, p.z + h + .28), (p.x - .35, p.y + w / 2 + .25, p.z + h + .28), (p.x + back, p.y - w / 2 - .25, p.z + h + .86), (p.x + back, p.y + w / 2 + .25, p.z + h + .86))
    if roof == "SLATE":
        slab(m, R, "SLATE", 1.2, .08)
    else:
        patch(m, R, "tin", 0, 1, 0, 1, int(u * 100), .02)


def build(ruin=False):
    b = Build("Mill1", 11, ruin)
    m, rng = b.body, b.rng
    m.moss, m.dust = .60, .35
    S = Slope((X0 - .45, -HY - .3, EAVE_S - .42), (X0 - .45, HY + .3, EAVE_S - .42), (RX, -HY - .3, RZ), (RX, HY + .3, RZ), .38, 1.7, .06)
    N = Slope((X1 + .35, HY + .3, EAVE_N - .40), (X1 + .35, -HY - .3, EAVE_N - .40), (RX, HY + .3, RZ), (RX, -HY - .3, RZ), .38, 4.2, .06)
    wounds = [(-1.5, 7.5, 6.8), (2.5, -10.5, 5.2), (6.5, 14.5, 4.6), (0, -1.0, 4.2)]

    def keep_of(sl):
        def keep(u, v):
            p = sl.at(u, v)
            return all(math.hypot(p.x - x, p.y - y) > r * (.75 + .5 * nz((p.x, p.y, 3), .5, 7)) for x, y, r in wounds)
        return keep if ruin else None
    ks, kn = keep_of(S), keep_of(N)

    # --- walls
    F_s = frame((X0, 0, 0), (0, 1, 0), (-1, 0, 0))
    F_n = frame((X1, 0, 0), (0, 1, 0), (1, 0, 0))
    b.wall(F_s, [(-HY, -.4), (HY, -.4), (HY, EAVE_S), (-HY, EAVE_S)], .6, "STONE", [
        dict(kind="window", s=s, z=1.35, w=1.7, h=2.5, arch=True) for s in (7.3, 10.7, 14.1)] + [
        dict(kind="hole", s=0, z=-.1, w=7.4, h=4.4), dict(kind="window", s=-15.2, z=1.7, w=1.3, h=1.5), dict(kind="window", s=-7.6, z=1.7, w=1.3, h=1.5)])
    b.wall(F_n, [(-HY, -.4), (HY, -.4), (HY, EAVE_N), (-HY, EAVE_N)], .6, "STONE", [
        dict(kind="window", s=s, z=1.8, w=1.2, h=1.7, lit=.5) for s in (-14, -9, 2, 7, 13)] + [dict(kind="bricked", s=-3.5, z=.4, w=2.2, h=2.8)])
    gable = [(X0, -.4), (X1, -.4), (X1, EAVE_N + .12), (RX, RZ + .16), (X0, EAVE_S + .12)]
    for y, o in ((HY, 1), (-HY, -1)):
        F = frame((0, y, 0), (1, 0, 0), (0, o, 0))
        ops = [dict(kind="window", s=s, z=1.5, w=1.6, h=2.4, arch=True) for s in (-2.7, 5.9)] + [dict(kind="window", s=RX, z=7.6, w=1.7, h=2.1, arch=True), dict(kind="door", s=1.6, z=0, w=3.4, h=3.5, tag="T:boards_old", open=.5, rail=.9)]
        if o < 0:
            ops = [dict(kind="window", s=s, z=1.5, w=1.6, h=2.4, arch=True) for s in (-3.0, .6, 4.2)] + [dict(kind="window", s=RX, z=7.6, w=1.4, h=1.6), dict(kind="bricked", s=7.3, z=.0, w=1.4, h=2.3, tag="BRICK")]
        b.wall(F, gable, .6, "STONE", ops)
        for (xa, za), (xb, zb) in (((X0 - .3, EAVE_S - .1), (RX, RZ + .2)), ((X1 + .25, EAVE_N - .1), (RX, RZ + .2))):      # coping stones on the gable
            for k in range(9):
                t0, t1 = k / 9 + .004, (k + 1) / 9 - .004
                m.beam((xa + (xb - xa) * t0, y - o * .25, za + (zb - za) * t0 + .16), (xa + (xb - xa) * t1, y - o * .25, za + (zb - za) * t1 + .16 + rng.uniform(-.02, .02)), .62, .16, "STONE")
        for x, zt in ((X0, EAVE_S), (X1, EAVE_N)):                               # quoins
            for k in range(int(zt / .42)):
                l, w = (.95, .55) if k % 2 else (.55, .95)
                sx = 1 if x < 0 else -1
                cx = x + sx * (l / 2 - .06)
                cy = y - o * (w / 2 - .06)
                m.add(cbox((cx, cy, .21 + k * .42), (l, w, .385)), "STONE", 0)
    for y in (6.0, 9.0, 12.4, 15.8):                                            # buttresses
        m.add(prism([(0, -.4), (.85, -.4), (.55, 1.7), (.12, 3.3), (0, 3.5)], -.35, .35, Matrix(((-1, 0, 0, X0), (0, 1, 0, y), (0, 0, 1, 0), (0, 0, 0, 1)))), "STONE", 1.5)
    for y in (-16, -11.5, -6, -.5, 4.5, 10):
        m.add(prism([(0, -.4), (.8, -.4), (.5, 1.9), (.1, 3.8), (0, 4.0)], -.35, .35, Matrix(((1, 0, 0, X1), (0, 1, 0, y), (0, 0, 1, 0), (0, 0, 0, 1)))), "STONE", 1.8)

    # --- yard gable
    F_w = frame((WX, 0, 0), (0, 1, 0), (-1, 0, 0))
    b.wall(F_w, [(-WY, -.4), (WY, -.4), (WY, WE + .1), (0, WR + .15), (-WY, WE + .1)], .6, "STONE",
           [dict(kind="door", s=0, z=0, w=5.4, h=4.35, open=.62, open_left=.35, rail=.98), dict(kind="window", s=0, z=5.75, w=2.0, h=2.5, arch=True)])
    for o in (-1, 1):
        F = frame((0, o * WY, 0), (1, 0, 0), (0, o, 0))
        b.wall(F, [(WX, -.4), (X0 + .3, -.4), (X0 + .3, WE), (WX, WE)], .6, "STONE", [dict(kind="window", s=-7.1, z=1.7, w=1.2, h=1.7)])
        for k in range(8):
            t0, t1 = k / 8 + .004, (k + 1) / 8 - .004
            p, q = Vector((WX + .22, o * (WY + .32), WE + .02)), Vector((WX + .22, 0, WR + .36))
            m.beam(p + (q - p) * t0, p + (q - p) * t1, .66, .17, "STONE")
        for k in range(12):
            l, w = (.95, .55) if k % 2 else (.55, .95)
            m.add(cbox((WX + l / 2 - .06, o * (WY - w / 2 + .06), .21 + k * .42), (l, w, .385)), "STONE", 0)
    W = {}
    for o in (-1, 1):
        W[o] = Slope((WX - .05, o * (WY + .42), WE - .32), (.4, o * (WY + .42), WE - .32), (WX - .05, 0, WR + .06), (.4, 0, WR + .06), .05, 6 + o, .05)
        kw = keep_of(W[o])
        slab(m, W[o], "SLATE", 1.3, .15, kw, jag=.3 if ruin else .1)
        rafters(m, W[o], 1.1, keep=kw)
    ridge(m, W[1], keep=keep_of(W[1]))
    if not ruin:
        patch(m, W[1], "tin_grey", .30, .62, .22, .80, 5)
        patch(m, W[-1], "boards", .12, .42, .40, .78, 6)
    m.beam((WX - 1.7, 0, WR - .75), (WX + 1.0, 0, WR - .75), .24, .30, "T:tar")       # hoist beam over the door
    m.beam((WX - 1.1, 0, WR - .85), (WX - .02, 0, WR - 1.9), .12, .14, "T:tar")
    m.add(cylinder((WX - 1.45, -.07, WR - 1.12), (WX - 1.45, .07, WR - 1.12), .20, seg=10), "M:cast", keep=True)
    m.add(tube([(WX - 1.62, 0, WR - 1.1), (WX - 1.62, 0, 5.2), (WX - 1.6, .05, 4.85)], .025, 5), "M:bare", keep=True)
    if not ruin:
        sg = [F_w @ Vector(k) for k in ((3.0, .06, 2.1), (4.3, .06, 2.1), (4.3, .06, 3.4), (3.0, .06, 3.4))]
        m.quad(sg, "P:sign_gate", (-1, 0, 0))
        m.add(lbox(F_w, 2.97, 4.33, .0, .05, 2.07, 3.43), "M:cast")
        b.lamp(F_w, -3.45, 4.1), b.lamp(F_w, 3.6, 4.3), b.lamp(F_s, 12.4, 4.0)

    # --- main roof
    slab(m, S, "SLATE", 1.0, .17, ks, jag=.35 if ruin else .12)
    slab(m, N, "SLATE", 1.5, .17, kn, jag=.35 if ruin else .12)
    rafters(m, S, 1.2, keep=ks), rafters(m, N, 1.5, keep=kn)
    ridge(m, S, keep=ks)
    gutter(m, S, (-1, 0, 0), pipes=(.985,))
    gutter(m, N, (1, 0, 0), "M:tin_rust")
    for y in (-14, -9.4, -4.8, 0, 4.8, 9.4, 14):                                  # trusses
        if ruin and rng.random() < .45:
            m.beam((X0 + .8, y, .4), (X1 - 2.5, y + rng.uniform(-3, 3), rng.uniform(2.0, 4.8)), .26, .32, "T:char", keep=True)
            continue
        m.beam((X0 + .2, y, EAVE_S + .1), (X1 - .2, y, EAVE_S + .1), .26, .34, "T:tar", keep=True)
        m.beam((RX, y, EAVE_S), (RX, y, RZ - .9), .24, .24, "T:tar", keep=True)
        m.beam((X0 + .4, y, EAVE_S + .2), (RX, y, RZ - .8), .2, .28, "T:tar", keep=True)
        m.beam((X1 - .3, y, EAVE_N + .1), (RX, y, RZ - .8), .2, .28, "T:tar", keep=True)
    if not ruin:
        patch(m, S, "tin", .635, .80, .16, .56, 21)
        patch(m, S, "plate", .865, .955, .52, .80, 22)
        patch(m, S, "boards", .07, .20, .50, .86, 23)
        patch(m, S, "tarp", .235, .36, .08, .50, 24)
        patch(m, S, "tin", .40, .475, .70, .95, 25)
        pipe(m, S, .30, .72, 1.9), pipe(m, S, .82, .70, 1.3), pipe(m, S, .345, .62, 1.2, .10)
        ladder(m, S, .225, .02, .995)
        m.runs += [(S, .155, .16, 1.0, "soot"), (S, .915, .13, 1.0, "soot"), (S, .56, .60, .9, "rust"), (S, .30, 1.0, 1.0, "soot"), (S, .68, 1.0, 2.6, "soot")]
        patch(m, N, "tin", .20, .42, .2, .6, 26), patch(m, N, "tarp2", .62, .74, .3, .7, 27)
        dormer(b, S, .155, .16), dormer(b, S, .915, .13, roof="SLATE"), dormer(b, S, .43 + .13, .60, 1.6, 1.0)
        # smoke louvre on the ridge
        y0, y1, z = 4.0, 8.6, RZ - .35
        for o in (-1, 1):
            F = frame((RX + o * .95, 0, 0), (0, 1, 0), (o, 0, 0))
            for k in range(5):
                q = [F @ Vector(p) for p in ((y0, .0 + .10, z + .18 + k * .22), (y1, .10, z + .18 + k * .22), (y1, -.06, z + .36 + k * .22), (y0, -.06, z + .36 + k * .22))]
                m.beam((q[0] + q[3]) / 2, (q[1] + q[2]) / 2, .22, .035, "M:tin_rust" if k % 3 else "T:boards_old", keep=True)
            for y in (y0, (y0 + y1) / 2, y1):
                m.beam((RX + o * .9, y, z - .7), (RX + o * .9, y, z + 1.4), .13, .13, "T:tar", keep=True)
            q = [Vector((RX + o * .80, y, zz)) for y, zz in ((y0, z), (y1, z), (y1, z + 1.3), (y0, z + 1.3))]
            m.quad(q, "P:soot", (o, 0, 0))
            b.lit.quad([p + Vector((o * .01, 0, 0)) for p in q], "G:glass_lit", (o, 0, 0))
            R = Slope((RX + o * 1.45, y0 - .4, z + 1.25), (RX + o * 1.45, y1 + .4, z + 1.25), (RX, y0 - .4, z + 2.15), (RX, y1 + .4, z + 2.15))
            slab(m, R, "SLATE", 1.4, .10) if o < 0 else patch(m, R, "tin", 0, 1, 0, 1, 31, 0)
        ridge(m, Slope((RX - 1, y0 - .4, 0), (RX - 1, y1 + .4, 0), (RX, y0 - .4, z + 2.2), (RX, y1 + .4, z + 2.2)), skip=0)
        for y in (y0, y1):
            m.add(prism([(RX - .9, z), (RX + .9, z), (RX + .9, z + 1.3), (RX, z + 2.1), (RX - .9, z + 1.3)], -.05, .05, frame((0, y, 0), (1, 0, 0), (0, 1, 0))), "T:boards_old", keep=True)
        m.smoke.append((Vector((RX, 6.3, RZ + 1)), 4.4, .75))
        stack(m, 1.1, -7.2, 8.6, 14.6, 1.25, 1.7, pots=2, lean=.012)
        stack(m, 4.6, 13.6, 8.4, 13.9, 1.0, 1.0, "BRICK", pots=1, lean=-.015)
    else:
        stack(m, 1.1, -7.2, 0, 9.4, 1.25, 1.7, pots=0, lean=.03)
        m.smoke.append((Vector((0, 5, 4)), 11, .75))

    # --- west lean-to: coal and iron store
    T = Slope((WX - .25, -HY, 2.75), (WX - .25, -WY - .35, 2.75), (X0 + .02, -HY, 4.05), (X0 + .02, -WY - .35, 4.05), .06, 9, .05)
    kt = keep_of(T) if ruin else None
    slab(m, T, "FELT", 1.3, .08, kt)
    if not ruin:
        patch(m, T, "tin", .02, .56, .0, .98, 41, .05)
        patch(m, T, "plate", .72, .93, .15, .8, 42, .05)
    rafters(m, T, 1.5, keep=kt)
    F_l = frame((WX + .1, 0, 0), (0, 1, 0), (-1, 0, 0))
    b.wall(F_l, [(-HY, -.4), (-WY - .5, -.4), (-WY - .5, 1.05), (-HY, 1.05)], .4, "BRICK")
    n = 9
    for k in range(n + 1):
        y = -HY + .1 + (HY - WY - .7) * k / n
        m.beam((WX + .2, y, .9), (WX + .2, y, 2.8), .18, .18, "T:grey", slice=1.2)
        if k < n:
            y1 = y + (HY - WY - .7) / n
            if k in (2, 5, 6) or (ruin and rng.random() < .5):
                if not ruin:
                    q = [Vector((WX + .16, a, zz)) for a, zz in ((y + .08, 1.1), (y1 - .08, 1.1), (y1 - .08, 2.45), (y + .08, 2.45))]
                    m.quad(q, "P:glass_dark", (-1, 0, 0))
                    b.lit.quad([p + Vector((-.012, 0, 0)) for p in q], "G:glass_lit", (-1, 0, 0))
                    b.dark.quad([p + Vector((-.06, 0, 0)) for p in q], "P:cover_board", (-1, 0, 0))
            else:
                for j in range(3):
                    a = y + (y1 - y) * j / 3
                    m.add(box((WX + .08, a + .01, 1.02), (WX + .13, a + (y1 - y) / 3 - .01, 2.72 + rng.uniform(-.06, .06))), rng.choice(["T:boards_old", "T:boards_old", "T:green"]))
    b.wall(frame((0, -HY, 0), (1, 0, 0), (0, -1, 0)), [(WX + .1, -.4), (X0, -.4), (X0, 3.9), (WX + .1, 2.6)], .4, "BRICK")

    # --- east porch: posts, bare rafters under a camouflage net (the net is a component of the Blueprint)
    for y in (5.4, 9.4, 13.4, 17.4):
        if ruin and y > 8:
            continue
        m.beam((WX + .2, y, -.2), (WX + .2, y, 3.0), .22, .22, "T:tar", slice=1.0)
        m.beam((WX + .2, y, 3.05), (X0 + .1, y, 4.1), .16, .2, "T:tar")
        m.add(cbox((WX + .2, y, .1), (.5, .5, .5)), "STONE")
    if not ruin:
        m.beam((WX + .2, 5.0, 3.05), (WX + .2, 17.7, 3.05), .2, .22, "T:grey", slice=2)

    # --- inside
    if not ruin:                                                              # warm light on what stands behind the open door
        b.lit.quad([(X0 + 5.5, y, z) for y, z in ((-4.2, .1), (4.2, .1), (4.2, 4.4), (-4.2, 4.4))], "G:glass_lit", (-1, 0, 0))
    m.add(box((X0 + .3, -HY + .3, -.35), (X1 - .3, HY - .3, .04)), "FLOOR", 2.4, keep=True)
    m.add(box((WX + .3, -WY + .3, -.35), (X0 + .3, WY - .3, .04)), "FLOOR", 2.4, keep=True)
    for y in (-13, -9, 9, 13):
        m.add(box((X1 - 1.6, y - 1.4, .8), (X1 - .7, y + 1.4, .9)), "M:plate_paint", keep=True)
        for yy in (y - 1.3, y + 1.3):
            m.add(box((X1 - 1.5, yy - .06, 0), (X1 - .8, yy + .06, .8)), "M:cast", keep=True)
    if ruin:
        m.bite((X0, 9.8, 4.2), (2.2, 4.6, 3.6), 3, .8)
        m.bite((RX, HY, 9.4), (4.6, 2.0, 3.8), 4, .7)
        m.bite((X1, -9, 4.8), (2.0, 4.4, 3.0), 5, .7)
        m.bite((WX, -2.6, 8.4), (2.4, 3.4, 4.4), 6, .8)
        m.bite((X1, 12.5, 4.0), (2.2, 5.4, 3.4), 7, .8)
        m.bite((RX - 2, -HY, 9.0), (4.0, 2.0, 2.6), 8, .6)
        for i, (x, y, rx, ry, h) in enumerate(((-1.8, 8, 4.6, 6.2, 2.9), (3, -10, 5, 5.2, 2.4), (5, 13, 3.4, 4.0, 2.4), (-6.8, 10.2, 1.9, 4.8, 1.2), (-4.6, -1.0, 3.4, 3.6, 1.7), (7.2, -4, 1.8, 4, 1.3))):
            m.rubble(x, y, rx, ry, h, 50 + i, wood=7)
            shards(m, x, y, rx, ry, h, "SLATE", 26, i)

    # --- collision
    m.hull([(x, y, z) for y in (-HY, HY) for x, z in ((X0, -.4), (X1, -.4), (X1, 2.2 if ruin else EAVE_N), (X0, 2.2 if ruin else EAVE_S))])
    if not ruin:
        m.hull([(x, y, z) for y in (-HY - .3, HY + .3) for x, z in ((X0 - .45, EAVE_S - .3), (X1 + .35, EAVE_N - .3), (RX, RZ + .15))])
        m.hull([(x, y, z) for x in (WX, X0) for y, z in ((-WY, -.4), (WY, -.4), (WY, WE), (0, WR), (-WY, WE))])
        m.hull([(x, y, z) for x in (X0, 0) for y, z in ((WY, WE), (0, WR), (-WY, WE))])
        m.hull([(x, y, z) for y in (-HY, -WY) for x, z in ((WX, -.4), (X0, -.4), (X0, 4.1), (WX, 2.8))])
    m.nav_box((-9, -18), (9, 18))
    return b


if __name__ == "__main__":
    import run_mill
    run_mill.main("mill1", build, lamps=[(-9.8, -3.45, 3.6, "amber", 420, 11), (-9.8, 3.6, 3.8, "amber", 420, 11), (-5, 0, 3.2, "amber", 700, 12), (-6.6, 12.4, 3.4, "amber", 420, 10)])
