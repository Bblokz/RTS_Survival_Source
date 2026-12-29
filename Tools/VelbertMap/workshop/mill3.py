"""Mill 3, the timber-framed forge hall: pantiles, black beams, a steel lean-to of tank plates, open hammer bay with bare rafters at the east end.
Footprint 18 x 34 m, yard south. Also the water side: SM_VEL_MillWheel (origin on the axle) and SM_VEL_MillRace (flume, cheeks, dry race; origin of mill 3)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from vel_lib import *  # noqa: E402,F401,F403
from vel_lib import _bm  # noqa: E402

XF, XM, X1, HY = -8.7, -3.5, 8.7, 16.7                                         # lean-to front, main front, back, half length
ZE, RX, RZ = 6.4, 2.8, 12.5
BAY = 2.6                                                                      # y of the partition; east of it the hammer bay
WHEEL_Y, WHEEL_X, AXLE_Z = 5.0, -10.0, 2.35


def framing(b, F, s0, s1, z0, z1, bay=1.9, windows=(), rails=(0.5,), top=None, seed=1, braces=True, infill=True):
    """Half-timbered wall: thin infill, posts, rails and braces standing 4 cm proud. top(s) = height of a gable."""
    m, rng = b.body, random.Random(seed)
    n = max(2, round((s1 - s0) / bay))
    pos = [s0 + (s1 - s0) * k / n for k in range(n + 1)]
    if infill:
        poly = [(s0, z0), (s1, z0), (s1, z1)] + ([] if top is None else [(s, top(s)) for s in reversed([s0 + (s1 - s0) * k / 12 for k in range(1, 12)])]) + [(s0, z1)]
        b.wall(F, poly, .22, "INFILL", [dict(kind="window", s=(pos[k] + pos[k + 1]) / 2, z=z, w=(pos[1] - pos[0]) - .36, h=h, bar="T:grey", lintel="T:tar") for k, z, h in windows], surround="T:tar")

    def bar(p, q, w=.2):
        m.beam(F @ Vector((p[0], -.08, p[1])), F @ Vector((q[0], -.08, q[1])), .26, w, "T:tar", slice=1.6)
    for k, s in enumerate(pos):
        zt = z1 if top is None else top(s)
        m.beam(F @ Vector((s, -.08, z0)), F @ Vector((s, -.08, zt - .05)), .26 if k in (0, n) else .2, .26, "T:tar", slice=1.6)
    rows = [z0 + .1] + [z0 + (z1 - z0) * r for r in rails] + [z1 - .08]
    for z in rows:
        bar((s0, z), (s1, z), .22)
    if top is not None:
        z = z1 + 1.55
        while any(top(s) > z + .5 for s in pos):
            inside = [s0 + (s1 - s0) * i / 40 for i in range(41) if top(s0 + (s1 - s0) * i / 40) > z]
            bar((inside[0], z), (inside[-1], z), .18)
            z += 1.6
    if braces:
        for a, bb, d in ((0, 1, 1), (n - 1, n, -1)) + (((n // 2, n // 2 + 1, 1),) if n > 5 else ()):
            lo, hi = rows[0], rows[-1]
            bar((pos[a], lo if d > 0 else hi), (pos[bb], hi if d > 0 else lo), .18)


def build(ruin=False):
    b = Build("Mill3", 37, ruin, "INFILL")
    m, rng = b.body, b.rng
    m.moss, m.dust = .75, .35
    S = Slope((XM - .55, -HY - .45, ZE - .40), (XM - .55, HY + .45, ZE - .40), (RX, -HY - .45, RZ), (RX, HY + .45, RZ), .46, 7.7, .09)
    N = Slope((X1 + .5, HY + .45, ZE - .36), (X1 + .5, -HY - .45, ZE - .36), (RX, HY + .45, RZ), (RX, -HY - .45, RZ), .46, 3.1, .09)
    ub = (BAY + HY + .45) / (2 * HY + .9)                                       # the bay in u
    wounds = [(-1, -6.5, 6.6), (5, 8.5, 6.2), (1.5, -14.5, 4.2), (6.5, -3, 4.4)]

    def broken(sl):
        def keep(u, v):
            p = sl.at(u, v)
            return all(math.hypot(p.x - x, p.y - y) > r * (.7 + .6 * nz((p.x, p.y, 3), .5, 27)) for x, y, r in wounds)
        return keep
    ks, kn = broken(S), broken(N)

    def tiles_s(u, v):                                                        # the hammer bay keeps its tiles only near the ridge and at the verge
        p = S.at(u, v)
        if ruin and not ks(u, v):
            return False
        return not (u > ub + .01 and v < .74 + .16 * nz((p.x, p.y, 0), .9, 5) and u < .955)

    # --- main walls
    Fs, Fn = frame((XM, 0, 0), (0, 1, 0), (-1, 0, 0)), frame((X1, 0, 0), (0, 1, 0), (1, 0, 0))
    m.add(box((XM - .06, -HY, -.4), (XM + .34, BAY, .85)), "STONE", 1.8), m.add(box((X1 - .4, -HY, -.4), (X1 + .06, HY, .95)), "STONE", 1.8)
    framing(b, Fs, -HY, BAY, .85, ZE, 1.93, [(k, 4.75, 1.05) for k in (0, 1, 7, 8)] + [(k, 1.75, 1.7) for k in (2, 7)], (.30, .66), seed=2)
    framing(b, Fn, -HY, HY, .95, ZE, 2.09, [(k, 2.6, 1.5) for k in (1, 4, 7, 10, 13)], (.28, .68), seed=3)

    def gable(x):
        return min(ZE + (x - XM) * (RZ - ZE) / (RX - XM), ZE + (X1 - x) * (RZ - ZE) / (X1 - RX)) + .02
    for o in (-1, 1):
        G = frame((0, o * HY, 0), (1, 0, 0), (0, o, 0))
        m.add(box((XM, o * HY - .34 if o > 0 else -HY - .06, -.4), (X1, o * HY + .06 if o > 0 else -HY + .34, .95)), "STONE", 1.8)
        framing(b, G, XM, X1, .95, ZE, 2.03, [(1, 2.3, 1.7), (3, 2.3, 1.7), (4, 2.3, 1.7)] if o < 0 else [(4, 2.3, 1.7), (5, 2.3, 1.7)], (.30, .66), gable, 4 + o)
        w = [G @ Vector(p) for p in ((RX - .8, .07, 8.3), (RX + .8, .07, 8.3), (RX + .8, .07, 9.7), (RX - .8, .07, 9.7))]
        out = (0, o, 0)
        if not ruin:                                                          # window high in the gable
            m.quad(w, "P:glass_dark", out)
            for e in (-.88, .88, 0):
                m.add(lbox(G, RX + e - .07, RX + e + .07, 0, .13, 8.2, 9.8), "T:tar")
            b.lit.quad([p + Vector(out) * .015 for p in w], "G:glass_lit", out), b.dark.quad([p + Vector(out) * .05 for p in w], "P:cover_board", out)
        for sl, x0 in ((S, 0), (N, 0)):                                        # verge boards
            u = (.008 if o < 0 else .992) if sl is S else (.992 if o < 0 else .008)
            for k in range(2 if ruin and o < 0 else 4):
                m.beam(sl.at(u, k / 4, -.02), sl.at(u, (k + 1) / 4, -.02), .07, .34, "T:grey", keep=not ruin)
    P = frame((0, BAY, 0), (1, 0, 0), (0, 1, 0))                                # partition to the hammer bay
    framing(b, P, XM, X1, 0.0, ZE, 2.03, (), (.5,), gable, 9)

    # --- gabled hoist house over the lean-to
    ZF, ZW, YZ, HW, ZP = XM - .75, 6.1, -7.4, 2.5, 10.9
    fz = frame((ZF, YZ, 0), (0, 1, 0), (-1, 0, 0))

    def zg(s):
        return 8.6 + (HW - abs(s)) * (ZP - 8.6) / HW
    if not ruin:
        framing(b, fz, -HW, HW, ZW, 8.6, 1.25, [(0, ZW + .75, 1.3), (3, ZW + .75, 1.3)], (.45,), zg, 11, braces=False)
        for o in (-1, 1):
            m.add(prism([(ZF, ZW), (ZF, 8.6), (RX - 1.6, 8.6)], -.12, 0, frame((0, YZ + o * HW, 0), (1, 0, 0), (0, o, 0))), "T:boards_old", 1.4, keep=True)
            m.beam((ZF, YZ + o * HW, 8.55), (RX - 1.8, YZ + o * HW, 8.55), .2, .2, "T:tar", keep=True)
            W = Slope((ZF - .45, YZ + o * (HW + .4), 8.25), (RX + .3, YZ + o * (HW + .4), 8.25), (ZF - .45, YZ, ZP + .1), (RX + .3, YZ, ZP + .1), .04, 13 + o, .05)
            slab(m, W, "PANTILE", 1.0, .16), m.runs.append((S, .27 + .08 * o, .62, .5, "soot"))
            for k in range(3):
                m.beam(W.at(.01, k / 3, -.02), W.at(.01, (k + 1) / 3, -.02), .07, .3, "T:grey", keep=True)
        ridge(m, W, "PANTILE", .15)
        dw = [fz @ Vector(p) for p in ((-1.15, .06, ZW + .25), (1.15, .06, ZW + .25), (1.15, .06, 8.45), (-1.15, .06, 8.45))]
        m.quad(dw, "P:glass_dark", (-1, 0, 0)), b.lit.quad([p + Vector((-.015, 0, 0)) for p in dw], "G:glass_lit", (-1, 0, 0))
        for o in (-1, 1):                                                      # hatch leaves, folded back
            b.lit.add(lbox(fz, *sorted((o * 1.2, o * 2.3)), .07, .13, ZW + .25, 8.45), "T:green")
            b.dark.add(lbox(fz, *sorted((0.01 * o, o * 1.15)), .07, .13, ZW + .25, 8.45), "T:green")
        m.beam((ZF - 1.9, YZ, ZP - .75), (ZF + 1.5, YZ, ZP - .75), .2, .28, "T:tar", keep=True)
        m.beam((ZF - 1.2, YZ, ZP - .85), (ZF - .02, YZ, ZP - 1.8), .1, .12, "T:tar", keep=True)
        m.add(cylinder((ZF - 1.6, YZ - .06, ZP - 1.1), (ZF - 1.6, YZ + .06, ZP - 1.1), .19, seg=10), "M:cast", keep=True)
        m.add(tube([(ZF - 1.78, YZ, ZP - 1.1), (ZF - 1.78, YZ, 6.2)], .022, 4), "M:bare", keep=True)
        m.add(cbox((ZF - 1.78, YZ, 5.9), (.7, 1.0, .5), .2), "M:cast", keep=True)

    # --- main roof
    slab(m, S, "PANTILE", 1.0, .18, tiles_s, jag=.32 if ruin else .14, seed=3), slab(m, N, "PANTILE", 1.4, .18, kn if ruin else None, jag=.32 if ruin else .1)
    rafters(m, S, .95, .15, .2, keep=ks if ruin else None), rafters(m, N, 1.4, keep=kn if ruin else None)
    for v in (.12, .28, .44, .60):                                              # battens left on the bare rafters
        for k in range(4):
            if rng.random() < .75 and not ruin:
                a = ub + .02 + (.94 - ub) * k / 4
                m.add(S.box(a, a + (.94 - ub) / 4 * rng.uniform(.7, 1.02), v + rng.uniform(-.01, .01), v + .012, .0, .05), "T:grey", keep=True)
    ridge(m, S, "PANTILE", .18, keep=ks if ruin else None), gutter(m, N, (1, 0, 0), "M:tin_rust"), gutter(m, S, (-1, 0, 0), "M:tin_grey", (.02, .53), 4.9, .4)
    for y in (-13, -9.6, -6.2, -2.8, 6.2, 9.9, 13.4):
        if ruin and rng.random() < .5:
            m.beam((XM + .8, y, .4), (X1 - 2.5, y + rng.uniform(-3, 3), rng.uniform(2, 5)), .28, .34, "T:char", keep=True)
            continue
        t = "T:tar"
        m.beam((XM, y, ZE - .05), (X1 - .2, y, ZE - .05), .28, .36, t, keep=True), m.beam((RX, y, ZE), (RX, y, RZ - .7), .24, .24, t, keep=True)
        for x in (XM + .3, X1 - .5):
            m.beam((x, y, ZE + .1), (RX, y, RZ - .7), .2, .28, t, keep=True)
        if y > BAY:
            m.beam((XM + .1, y, 0), (XM + .1, y, ZE), .32, .32, t, slice=1.5)
            for o in (-1, 1):
                m.beam((XM + .1, y + o * 1.4, ZE - .3), (XM + .1, y, ZE - 1.7), .16, .2, t)
    m.beam((XM + .1, BAY, ZE - .1), (XM + .1, HY, ZE - .1), .3, .4, "T:tar", slice=1.5)
    if not ruin:
        patch(m, S, "plate", .335 + .10, .335 + .19, .12, .36, 91), patch(m, S, "tin", .02, .15, .30, .74, 92), patch(m, S, "boards", .37, .47, .60, .86, 93)
        patch(m, S, "tarp", .165 - .01, .185 + .03, .70, .95, 94), patch(m, N, "tin", .4, .6, .2, .7, 95)
        pipe(m, S, .12, .84, 1.6), pipe(m, S, .505, .5, 1.9, .16), ladder(m, S, .515, .02, .99)
        stack(m, RX + 1.5, -11.8, 9, 15.4, 1.3, 1.5, "BRICK", pots=2, lean=.015)
        # two smoke hoods over the hearths
        for y in (-1.0, 12.2):
            hz = RZ - .3
            m.add(revolve([(1.15, hz - .9), (1.05, hz + .5), (.55, hz + 1.35), (.48, hz + 2.6)], 4, (0, 0)), "M:tin_rust", keep=True).bm.transform(Matrix.Translation((RX, y, 0)) @ Matrix.Rotation(math.pi / 4, 4, "Z"))
            m.add(cbox((RX, y, hz + 2.95), (1.5, 1.5, .06), 0, .05, .04), "M:tin_grey", keep=True)
            for dx, dy in ((-.3, -.3), (.3, .3), (.3, -.3), (-.3, .3)):
                m.beam((RX + dx, y + dy, hz + 2.5), (RX + dx * 1.5, y + dy * 1.5, hz + 2.95), .04, .04, "M:cast", keep=True)
            m.smoke.append((Vector((RX, y, hz + 1.6)), 4.2, .95)), m.runs.append((S, (y + HY + .45) / (2 * HY + .9), 1.0, 1.4, "soot"))
        # canvas and boards over the hammer bay when the valley must be dark
        slab(b.dark, S, "P:canvas_olive", .8, .03, lambda u, v: not tiles_s(u, v), "P:canvas_grey", "P:canvas_grey", lambda u, v: .22 + .22 * nz((u * 34, v * 11, 3), .8), .0, (ub + .01, .955, 0, .92), .05, 8)
        b.dark.parts[-1].fit = "area"
        for k in range(5):
            u = ub + .03 + (.90 - ub) * k / 4
            b.dark.add(tube([S.at(u, .0, .35), S.at(u, .45, .62), S.at(u, .9, .5)], .022, 4), "T:grey", keep=True)

    # --- lean-to of steel: corrugated sheets and tank plates on old rails
    T = Slope((XF - .25, -HY, 3.55), (XF - .25, BAY - .3, 3.55), (XM - .02, -HY, 5.05), (XM - .02, BAY - .3, 5.05), .75 if ruin else .10, 15, .12 if ruin else .05)
    kt = broken(T) if ruin else None
    nu, nv = 19, 3
    for i in range(nu):
        for j in range(nv):
            u, v = i / nu, j / nv
            if kt and (not kt(u + .02, v + .1) or rng.random() < .22):
                continue
            z = .02 + .04 * ((i + j) % 2) + rng.uniform(0, .02)
            m.add(T.box(u + rng.uniform(-.003, .003), u + 1.05 / nu, v - .01, v + 1.10 / nv, z, z + .035, rng.uniform(-.05, .05) if ruin else rng.uniform(-.01, .01)), rng.choice(["M:tin_rust", "M:tin_rust", "M:tin_grey"]), keep=True)
    m.runs += [(T, .2, .8, 1.5, "rust"), (T, .7, .9, 2.5, "soot")]
    if not ruin:
        patch(m, T, "plate", .55, .70, .30, .92, 101, .10), patch(m, T, "tarp2", .27, .40, .02, .7, 102, .08), pipe(m, T, .84, .55, 1.7, .16)
    for i in range(9):
        y = -HY + .15 + (BAY + HY - .6) * i / 8
        if ruin and rng.random() < .4:
            continue
        m.beam((XF + .15, y, -.2), (XF + .15, y, 3.55), .16, .2, "M:tin_rust" if i % 3 == 0 else "M:plate_primer", keep=True)
        m.beam((XF + .15, y, 3.48), (XM, y, 4.9), .12, .18, "M:plate_primer", keep=True)
    W = frame((XF, 0, 0), (0, 1, 0), (-1, 0, 0))
    y = -HY
    gates = [(-12.4, -8.2), (-4.4, -.2)]
    while y < BAY - .4:                                                       # wall of plates of all kinds between the two gates
        w = min(rng.choice([.95, .95, 1.9, 1.4]), BAY - .3 - y)
        g = next((g for g in gates if y + w > g[0] and y < g[1]), None)
        if g:
            if y < g[0] - .2:
                w = g[0] - y
            else:
                y = g[1]
                continue
        if ruin and rng.random() < .35:
            y += w
            continue
        kind = "M:tin_rust" if w < 1 and rng.random() < .6 else "M:tin_grey" if w < 1 else rng.choice(["M:plate_primer", "M:tank", "M:plate_paint", "M:tank"])
        h = 3.35 + rng.uniform(-.15, .1)
        d = rng.uniform(.0, .06)
        m.add(lbox(W, y, y + w + .04, d, d + (.035 if w < 1 else .06), -.1, h), kind, 1.7)
        y += w
    for g0, g1 in gates:                                                     # canvas drops in the gates: rolled up when lit, down when dark
        m.add(cylinder((XF - .1, g0, 3.4), (XF - .1, g1, 3.4), .05, seg=6), "M:bare", keep=True)
        if ruin:
            continue
        b.lit.add(cylinder((XF - .1, g0, 3.22), (XF - .1, g1, 3.22), .21, seg=9), "P:canvas_olive", keep=True)
        n = 8
        cloth = [[(XF - .12 - .10 * math.sin(k * 2.2), g0 + (g1 - g0) * k / n, z) for k in range(n + 1)] for z in (.1, 3.35)]
        for k in range(n):
            b.dark.quad([cloth[0][k], cloth[0][k + 1], cloth[1][k + 1], cloth[1][k]], "P:canvas_olive", (-1, 0, 0))
        b.lit.quad([(XM - .4, y_, z) for y_, z in ((g0 - .3, .1), (g1 + .3, .1), (g1 + .3, 3.8), (g0 - .3, 3.8))], "G:glass_lit", (-1, 0, 0))
    b.wall(frame((0, -HY, 0), (1, 0, 0), (0, -1, 0)), [(XF, -.4), (XM, -.4), (XM, 4.9), (XF, 3.45)], .3, "BRICK", [dict(kind="window", s=-6.2, z=1.3, w=2.0, h=1.5)])
    if not ruin:
        b.lamp(W, -6.3, 3.4), b.lamp(W, 1.4, 3.4), b.lamp(frame((XM, 0, 0), (0, 1, 0), (-1, 0, 0)), 15.6, 4.6)

    # --- hammer bay: open yard side with posts, the still half of the trip hammer, forge
    m.add(box((XM + .3, BAY + .1, -.35), (X1 - .3, HY - .3, .05)), "FLOOR", 1.6, keep=True), m.add(box((XM + .3, -HY + .3, -.35), (X1 - .3, BAY - .2, .05)), "FLOOR", 2.4, keep=True)
    m.add(box((XF, -HY + .1, -.35), (XM + .3, BAY, .04)), "FLOOR", 2.4, keep=True), m.add(box((XF, BAY, -.35), (XM + .3, HY, .02)), "BALLAST", 1.6, keep=True)
    for y in (7.4, 11.8, 16.3):
        m.beam((XF + .2, y, -.2), (XF + .2, y, 3.3), .24, .24, "T:grey", slice=1.0), m.add(cbox((XF + .2, y, .15), (.55, .55, .5)), "STONE")
        if not ruin or y > 9:
            m.beam((XF + .1, y, 3.35), (XM, y, 5.0), .16, .22, "T:tar")
    if not ruin:
        m.beam((XF + .2, 7.0, 3.35), (XF + .2, HY, 3.35), .22, .24, "T:grey", slice=1.6)
        Q = Slope((XF - .2, 12.0, 3.45), (XF - .2, HY + .2, 3.45), (XM - .1, 12.0, 5.1), (XM - .1, HY + .2, 5.1), .05, 19, .04)
        slab(m, Q, "PANTILE", .8, .12, lambda u, v: nz((u * 5, v * 5, 1), .9, 3) < .66), rafters(m, Q, .9, .1, .14, "T:grey")
    hx, hy = -1.0, 9.9
    m.add(cbox((hx, hy, .3), (1.7, 1.5, .7)), "STONE", .8), m.add(cylinder((hx, hy, .05), (hx, hy, .62), .52, .48, 12), "T:grey", keep=True), m.add(cbox((hx, hy, .73), (.62, .5, .24)), "M:bare", keep=True)
    for x in (hx - .85, hx + .85):                                              # frame of the hammer: two heavy posts with a bearing beam
        m.beam((x, 6.8, -.2), (x, 6.8, 2.6), .5, .5, "T:grey", slice=.9), m.beam((x, 6.8, 1.2), (x, 8.0, .1), .24, .28, "T:tar", keep=True)
        m.add(cbox((x, 6.8, 1.5), (.56, .56, .30)), "M:cast", keep=True)
    m.beam((hx - 1.3, 6.8, 2.75), (hx + 1.3, 6.8, 2.75), .5, .42, "T:tar", keep=True)
    for x in (XM - .1, .6):                                                    # bearings of the shaft
        m.add(cbox((x, WHEEL_Y, .95), (.6, .8, 2.3)), "STONE", .9), m.add(cbox((x, WHEEL_Y, 2.0), (.5, .7, .24)), "M:cast", keep=True)
    m.add(box((4.6, 10.4, 0), (7.2, 13.8, 1.0)), "BRICK", .9), m.add(box((4.5, 10.3, 1.0), (7.3, 13.9, 1.14)), "M:cast", keep=True), m.add(blob((5.7, 12.1, 1.1), (.9, 1.2, .28), 3, .3), "SCRAP", keep=True)
    m.add(prism([(4.2, 2.4), (7.6, 2.4), (6.6, 4.6), (5.4, 4.6)], -1.9, 1.9, frame((0, 12.1, 0), (1, 0, 0), (0, 1, 0))), "M:tin_rust", keep=True), m.add(cylinder((6.0, 12.1, 4.6), (RX + .4, 12.2, RZ - .9), .36, seg=9), "M:tin_rust", keep=True)
    if not ruin:
        b.lit.add(blob((5.7, 12.1, 1.22), (.62, .85, .22), 5, .35), "G:lamp", keep=True)
        b.lit.quad([(7.25, y_, z) for y_, z in ((10.7, 1.2), (13.5, 1.2), (13.5, 2.3), (10.7, 2.3))], "G:glass_lit", (-1, 0, 0))
        for i, (x, y) in enumerate(((3.6, 15.2), (-2.4, 14.6), (3.4, 8.2))):   # stock, tongs, coal
            m.add(blob((x, y, .1), (.9, .8, .55), 30 + i, .3, floor=-.2), "SCRAP", keep=True)
        for k in range(9):
            m.beam((1.9 + .16 * (k % 3), 13.0, .14 + .13 * (k // 3)), (2.0 + .16 * (k % 3), 16.0, .14 + .13 * (k // 3)), .11, .11, rng.choice(["M:bare", "M:tin_rust", "M:cast"]), keep=True)
        for y in (13.2, 15.6):
            b.lit.add(cbox((X1 - 1.0, y, 4.2), (.16, .5, .22)), "G:lamp", keep=True)
    else:
        m.smoke.append((Vector((1, 0, 5)), 12, .85))
        for c, r, i in (((XM, -6.5, 5.6), (2.2, 5.0, 4.0), 23), ((X1, -4, 5.6), (2.0, 5.0, 3.6), 24), ((X1, 9, 5.8), (2.0, 5.4, 3.4), 25), ((RX, HY, 10), (4.8, 2.0, 3.4), 26), ((RX - 2, -HY, 9.6), (4.6, 2.0, 3.6), 27), ((2, BAY, 9), (5, 1.6, 4), 28)):
            m.bite(c, r, i, .85, (.6, .7, .4))
        for i, (x, y, rx, ry, h) in enumerate(((-.8, -6.6, 4.4, 5.4, 2.6), (5.2, 8.4, 3.0, 4.6, 2.2), (2, -14, 4.0, 2.2, 1.7), (6.6, -2.4, 2.0, 4.4, 1.9), (-6.4, -6, 2.0, 4.0, 1.1), (2.0, 2.2, 3.0, 2.4, 1.6))):
            m.rubble(x, y, rx, ry, h, 110 + i, "BRICK", wood=11), shards(m, x, y, rx, ry, h, "PANTILE", 34, i, (.42, .3, .04))

    top = 2.4 if ruin else ZE
    m.hull([(x, y, z) for y in (-HY, BAY) for x, z in ((XM, -.4), (X1, -.4), (X1, top), (XM, top))]), m.hull([(x, y, z) for y in (-HY, BAY) for x, z in ((XF, -.4), (XM, -.4), (XM, 2 if ruin else 5.0), (XF, 1.6 if ruin else 3.5))])
    m.hull([(x, y, z) for y in (BAY, HY) for x, z in ((3.4, -.4), (X1, -.4), (X1, top), (3.4, top))]), m.hull([(x, y, z) for y in (BAY, HY) for x, z in ((XF, -.4), (3.4, -.4), (3.4, 1.4), (XF, 1.2))])
    if not ruin:
        m.hull([(x, y, z) for y in (-HY - .4, HY + .4) for x, z in ((XM - .5, ZE - .3), (X1 + .5, ZE - .3), (RX, RZ + .15))])
        m.hull([(x, y, z) for x in (ZF, RX) for y, z in ((YZ - HW, 6.0), (YZ + HW, 6.0), (YZ + HW, 8.6), (YZ, ZP), (YZ - HW, 8.6))])
    m.nav_box((-9, -17), (9, 17))
    return b


def wheel():
    """Overshot wheel, still: origin on the axle, axle = local X. Shaft with cams runs north into the hammer bay."""
    m = Model("SM_VEL_MillWheel", 51)
    m.moss, m.dust, rng = .9, .5, random.Random(5)
    R, W, n = 2.2, 1.2, 28
    for x in (-W / 2, W / 2):
        for k in range(8):                                                      # felloes: eight pieces a side, two of them new wood
            a0, a1 = 2 * math.pi * k / 8 + .01, 2 * math.pi * (k + 1) / 8 - .01
            pts = [(math.cos(a0 + (a1 - a0) * i / 4) * r, math.sin(a0 + (a1 - a0) * i / 4) * r) for r, seq in ((R, range(5)), (R - .46, range(4, -1, -1))) for i in seq]
            m.add(prism(pts, x - .045, x + .045, Matrix(((0, 1, 0, 0), (1, 0, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1)))), "T:boards_new" if k in (2, 5) else "T:grey" if k % 2 else "T:tar", keep=True)
        for k in range(8):
            a = 2 * math.pi * k / 8 + .2
            m.beam((x * .9, math.cos(a) * .2, math.sin(a) * .2), (x * .95, math.cos(a) * (R - .15), math.sin(a) * (R - .15)), .12, .15, "T:tar" if k % 3 else "T:grey", keep=True)
    for k in range(n):                                                          # buckets
        if k in (6, 7, 19):
            continue
        a = 2 * math.pi * k / n
        p, q, r = [(math.cos(a + d) * rr, math.sin(a + d) * rr) for d, rr in ((0, R - .44), (0.02, R - .22), (.17, R + .01))]
        m.beam((-W / 2, (p[0] + q[0]) / 2, (p[1] + q[1]) / 2), (W / 2, (p[0] + q[0]) / 2, (p[1] + q[1]) / 2), .035, .24, "T:boards_old", keep=True)
        bm = _bm([(x, *c) for x in (-W / 2, W / 2) for c in (q, r, (r[0] * .985, r[1] * .985), (q[0] * .985, q[1] * .985))], [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)])
        m.add(bm, "T:boards_old" if k % 6 else "T:boards_new", keep=True)
    end = 10.6                                                                 # shaft to x = 0.6 of the mill
    m.add(cylinder((-.95, 0, 0), (end, 0, 0), .24, seg=10), "T:grey", 1.2, keep=True), m.add(cylinder((-1.05, 0, 0), (-.9, 0, 0), .10, seg=8), "M:bare", keep=True)
    for x in (-.75, .75, 2.2, 4.3, 6.4, 8.0, 10.0, end - .1):
        m.add(cylinder((x - .05, 0, 0), (x + .05, 0, 0), .262, seg=10), "M:cast", keep=True)
    for k in range(4):                                                          # cams under the tail of the helve (mill x = -1.0)
        a = k * math.pi / 2 + .5
        m.beam((9.0, 0, 0), (9.0, math.cos(a) * .52, math.sin(a) * .52), .2, .13, "M:bare", keep=True)
    m.add(cylinder((3.2, 0, 0), (3.34, 0, 0), .85, seg=16), "T:grey", keep=True), m.add(revolve([(.85, 3.2), (.9, 3.2), (.9, 3.34), (.85, 3.34)], 16, closed_profile=True), "M:tin_rust", keep=True).bm.transform(Matrix.Rotation(math.pi / 2, 4, "Y"))
    m.hull([(x, math.cos(a) * R, math.sin(a) * R) for x in (-W / 2, W / 2) for a in [k * math.pi / 4 for k in range(8)]])
    return m


def race():
    """Flume on trestles from the east, wheel cheeks, dry tail race with a culvert mouth. Local to mill 3."""
    m = Model("SM_VEL_MillRace", 61)
    m.moss, m.dust, rng = 1.1, .55, random.Random(8)
    zt, w, y0, y1 = AXLE_Z + 2.32, 1.15, WHEEL_Y - .3, 24.0

    def z(y):
        return zt + .012 * (y - y0) + .05 * noise.noise(Vector((y * .5, 3, 1)))
    ys = [y0 + (y1 - y0) * k / 8 for k in range(9)]
    for k in range(8):
        a, c = ys[k], ys[k + 1]
        for j, dx in enumerate((-.45, -.15, .15, .45)):
            if k == 5 and j == 2:
                continue
            m.beam((WHEEL_X + dx, a, z(a)), (WHEEL_X + dx, c + .02, z(c)), .30, .07, "T:boards_old" if rng.random() < .7 else "T:grey", keep=True)
        for o in (-1, 1):
            for j in range(2):
                if k == 6 and j == 1 and o < 0:
                    continue
                m.beam((WHEEL_X + o * .62, a, z(a) + .16 + .28 * j), (WHEEL_X + o * .62, c + .03, z(c) + .16 + .28 * j), .06, .27, "T:tar" if (k + j) % 3 else "T:boards_new" if k == 2 else "T:grey", keep=True)
    for i, y in enumerate(ys):                                                  # yokes and trestles
        m.beam((WHEEL_X - .85, y, z(y) - .12), (WHEEL_X + .85, y, z(y) - .12), .16, .18, "T:tar", keep=True), m.beam((WHEEL_X - .75, y, z(y) + .62), (WHEEL_X + .75, y, z(y) + .62), .12, .10, "T:grey", keep=True)
        for o in (-1, 1):
            m.beam((WHEEL_X + o * .70, y, z(y) - .1), (WHEEL_X + o * .70, y, z(y) + .66), .10, .10, "T:grey", keep=True)
            if i % 2 == 0 and i > 0:
                m.beam((WHEEL_X + o * .55, y, z(y) - .15), (WHEEL_X + o * 1.0, y, -.3), .22, .22, "T:tar", keep=True, slice=1.4), m.add(cbox((WHEEL_X + o * 1.0, y, .08), (.6, .6, .45)), "STONE", keep=True)
        if i % 2 == 0 and i > 0:
            m.beam((WHEEL_X - .9, y, 1.0), (WHEEL_X + .72, y, 3.6), .08, .16, "T:grey", keep=True), m.beam((WHEEL_X + .9, y + .1, 1.0), (WHEEL_X - .72, y + .1, 3.6), .08, .16, "T:grey", keep=True)
    m.beam((WHEEL_X - .3, y1 + .1, z(y1) - .1), (WHEEL_X - .5, y1 + 3.6, .15), .3, .07, "T:boards_old", keep=True), m.beam((WHEEL_X + .2, y1 + .1, z(y1)), (WHEEL_X + .7, y1 + 3.0, .4), .3, .07, "T:grey", keep=True)
    m.rubble(WHEEL_X, y1 + 2.4, 1.1, 1.6, .5, 5, wood=5)
    for x in (WHEEL_X - .95, WHEEL_X + .95):                                     # wheel cheeks with bearings
        m.add(prism([(WHEEL_Y - 1.5, -.4), (WHEEL_Y + 1.5, -.4), (WHEEL_Y + 1.2, .8), (WHEEL_Y + .42, 2.05), (WHEEL_Y - .42, 2.05), (WHEEL_Y - 1.2, .8)], -.22, .22, Matrix(((0, 1, 0, x), (1, 0, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1)))), "STONE", .9, keep=True)
        m.add(cbox((x, WHEEL_Y, 2.12), (.5, .8, .18)), "M:cast", keep=True)
    ya, yb = WHEEL_Y - 9.2 + 2.0, WHEEL_Y + 2.8                                    # race: kerbs and bed on the ground
    ya = max(ya, BAY - 1.2)
    n = 8
    for o in (-1, 1):
        for k in range(n):
            y = ya + (yb - ya) * (k + .5) / n
            m.add(m.block((WHEEL_X + o * .98, y, .16), (.44, (yb - ya) / n * .98, .62), rng, .05), "STONE", keep=True)
    m.add(box((WHEEL_X - .85, ya, -.3), (WHEEL_X + .85, yb, .06)), "MUD", .9, keep=True), m.add(m.block((WHEEL_X, yb + .2, .2), (2.3, .5, .7), rng, .04), "STONE", keep=True)
    F = frame((WHEEL_X, ya, 0), (1, 0, 0), (0, 1, 0))                              # culvert: arch and a low hump of stone
    for k in range(7):
        a0, a1 = math.pi * k / 7 + .02, math.pi * (k + 1) / 7 - .02
        m.add(prism([(math.cos(a) * r, .05 + math.sin(a) * r * .8) for a, r in ((a0, .8), (a0, 1.2), (a1, 1.2), (a1, .8))], -1.6, .12, F), "STONE", .8, keep=True)
    m.add(prism([(-.8, 0), (.8, 0), (.6, .55), (0, .7), (-.6, .55)], -.9, -.8, F), "P:soot", keep=True)
    for i in range(7):
        m.add(m.block((WHEEL_X + rng.uniform(-.7, .7), rng.uniform(ya + .3, yb - .3), .08), (.4, .3, .22), rng), "STONE", keep=True)
    m.hull_box((WHEEL_X - 1.2, ya - 1.6, -.3), (WHEEL_X + 1.2, yb + .5, .6))
    for i, y in enumerate(ys):
        if i % 2 == 0 and i > 0:
            m.hull_box((WHEEL_X - 1.2, y - .3, -.3), (WHEEL_X + 1.2, y + .3, zt))
    m.nav_box((WHEEL_X - 1.3, ya - 1.7), (WHEEL_X + 1.3, y1 + 4))
    return m


if __name__ == "__main__":
    import run_mill
    a = sys.argv[sys.argv.index("--") + 1:]
    run_mill.main("mill3", build, lamps=[(-9.8, -6.3, 3.0, "amber", 420, 11), (-9.8, 1.4, 3.0, "amber", 420, 11), (-6.2, -10.3, 2.8, "amber", 600, 10), (-6.2, -2.3, 2.8, "amber", 600, 10), (3.6, 12, 2.4, "furnace", 900, 12), (-4.4, 15.6, 4.0, "amber", 420, 10)],
                  extra=[(wheel, (WHEEL_X, WHEEL_Y, AXLE_Z)), (race, (0, 0, 0))])
