"""Four Hearts built round the beat.  blender ... --python hearts.py -- H I  [test]"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from beat import *

V = 0.095
MUSCLE = dict(tone=(0.026, 0.0085, 0.024), ridge=(0.055, 0.012, 0.046), soft=(0.115, 0.022, 0.060))


def bands(b, p, r, n=9, turns=0.6, w=0.16, a0=0, span=(0.06, 0.94), out=1.0, amount=0.75):
    """Muscle strands that wind round a chamber."""
    p, r = np.asarray(p), np.asarray(r)
    i0, i1 = int(span[0] * (len(p) - 1)), int(span[1] * (len(p) - 1))
    for j in range(n):
        pts, rs = [], []
        for i in range(i0, i1 + 1):
            f = (i - i0) / (i1 - i0)
            x, y, _ = basis(p[min(i + 1, len(p) - 1)] - p[max(i - 1, 0)])
            t = rad(a0 + 360 * j / n + 360 * turns * f)
            pts.append(p[i] + (x * math.cos(t) + y * math.sin(t)) * r[i] * out)
            rs.append(w * (0.35 + 0.65 * math.sin(math.pi * f)))
        b.tube(pts, rs, w * 1.1)
        b.tint("soft", pts, [x * 1.2 for x in rs], amount)


def egg_cup(b, kind, at, r, up=(0, 0, 1), turn=0.0, stalk=None, long=1.1):
    if stalk is not None:
        b.run([stalk, (np.asarray(stalk) + at) / 2, np.asarray(at) - np.asarray(up) * r * 0.6], [r * 0.95, r * 0.7, r * 0.95], 0.5, 10)
    b.socket(at, up, r, 5, turn=turn)
    anchor(at, r * 1.25)
    RIGID.append((egg(kind, at, r, up, long), at))


def roots(b, angles, r0=5.0, w=0.55, pulse=True, z0=0.4):
    for a in angles:
        b.artery(a, r0, 10.2, z0, w, 9, k=0.8)
        if pulse:
            vessel([P(a, r0, z0), P(a, (r0 + 10.2) / 2, 0.1), P(a, 10.2, -0.2)], [w * 1.7, w * 1.4, w * 1.1], 0.4, 0.34, 17, reach=2.0)


def bowl(b, ang, d, r=1.6, back=2.0, z=0.45):
    m = P(ang, d, z)
    b.run([P(ang, back, 1.2), P(ang, (back + d) / 2, 0.7), P(ang, d - r * 0.8, z)], [1.1, 0.8, 0.7], 0.7, 12)
    b.basin(m, r)
    ore = [(m[0], m[1], z - 0.1), 8, 0.40, 0.55]
    return ore


def amber(before):
    m = bpy.data.materials.get("Ore")
    if m:
        m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.30, 0.13, 0.02, 1)


def done(b, ore, mat=None):
    b.finish(living(hide(0.8, **(mat or MUSCLE))))
    loads(ore[0], ore[1], ore[2], ore[3], flat=1)
    amber(None)
    ground_wave()


def H():                                                 # the living heart: two forechambers, two main chambers, great vessels
    b = B(10.6, 10.2, V, 3)
    b.ellipsoid((0, 0.3, 0.0), (5.6, 5.0, 1.0), 1.0)
    lp, lr = b.run([(1.0, 2.0, 4.9), (0.1, 0.5, 4.5), (-1.2, -1.4, 3.6), (-2.2, -3.1, 2.4), (-2.6, -3.9, 1.8)], [2.0, 2.9, 2.75, 1.7, 0.75], 0.3, 30)
    rp, rr = b.run([(3.0, 1.3, 4.2), (2.4, 0.0, 3.7), (1.0, -1.7, 2.9), (-0.8, -3.2, 2.0)], [1.7, 2.2, 1.8, 0.8], 0.22, 26)
    bands(b, lp, lr, 11, 0.42, 0.24)
    bands(b, rp, rr, 9, -0.36, 0.2, 15)
    fa, ra = b.run([(-2.6, 1.8, 5.3), (-3.1, 2.6, 5.0), (-3.0, 3.6, 4.3)], [1.25, 1.55, 1.1], 0.2, 12)     # forechambers, crumpled ears
    fb, rb = b.run([(4.6, 1.6, 4.5), (5.1, 2.5, 4.2), (4.6, 3.6, 3.6)], [1.15, 1.45, 1.0], 0.2, 12)
    for p, r, s in ((fa, ra, 0), (fb, rb, 40)):
        bands(b, p, r, 8, 0.08, 0.2, s, (0.0, 1.0), 0.96, 0.55)
    pipes = []
    for pts, rs in (([(0.6, 2.2, 6.0), (0.0, 2.9, 8.0), (-2.6, 3.9, 8.3), (-5.6, 3.7, 6.0), (-7.0, 2.2, 2.4), (-7.6, 1.2, 0.1)], [1.25, 1.1, 1.0, 0.95, 0.95, 1.1]),
                    ([(1.9, 2.2, 5.6), (3.0, 3.3, 7.6), (5.6, 4.0, 7.0), (7.4, 3.0, 4.0), (7.8, 1.7, 0.1)], [1.1, 0.95, 0.88, 0.88, 1.05]),
                    ([(1.2, 3.2, 5.2), (1.4, 5.0, 6.0), (1.0, 7.0, 3.6), (0.8, 7.8, 0.0)], [1.0, 0.9, 0.85, 1.0])):
        p, r = b.run(pts, rs, 0.45, 34)
        for i in range(5, 30, 4):                        # rings of a windpipe-thick wall
            b.ring(p[i], p[i + 1] - p[i - 1], r[i] * 1.0, 0.13, 0.14, ch="soft", amount=0.35, n=20)
        pipes.append((p, r))
    for p, r, a in ((lp, lr, 60), (rp, rr, 120)):       # crown vessels over the muscle
        for d in (0, 45, -40):
            t = rad(a + d); i = 5
            b.vessel(p[i] + np.array((math.cos(t), -0.3, 1.2)) * r[i], lambda q: (-0.6, -1.0, -0.5), 5.5, 0.2, k=0.12, branches=3, wander=0.35)
    roots(b, (-140, -112, 172, 140, 40, 8, -20))
    ore = bowl(b, -58, 6.6, 1.5, 3.4)
    for i, (at, st) in enumerate((((-6.0, -1.6, 2.3), (-5.2, -0.9, 0.2)), ((-5.0, -5.4, 1.9), (-4.4, -4.8, 0.1)), ((6.2, -1.2, 2.3), (5.4, -0.8, 0.2)))):
        egg_cup(b, "net", at, 1.12, unit((0.05 * at[0] / 6, -0.15, 1)), 20 * i, st)
    chamber(fa, ra, FORE, 0.30, reach=1.5); chamber(fb, rb, FORE, 0.30, reach=1.5)
    chamber(lp, lr, MAIN, 0.25, 0.13, 0.30, reach=1.45, low=(0.6, 1.8)); chamber(rp, rr, MAIN, 0.22, 0.10, -0.12, reach=1.3, low=(0.6, 1.8))
    for p, r in pipes:
        vessel(p, r, 0.38, 0.16, 48)
    done(b, ore)


def I():                                                 # contractile vacuole of Paramecium: canals fill, the middle fires
    b = B(10.6, 9.0, V, 5)
    b.ellipsoid((0, 0, 0.0), (5.4, 5.4, 1.0), 1.0)
    c = np.array((0, 0, 2.7))
    b.ellipsoid(c, (3.35, 3.35, 3.0), 0.3)
    for i in range(14):                                  # muscle from the pole to the rim
        a = 360 * i / 14
        q = [c + np.array((math.cos(rad(a + 26 * f)) * math.cos(rad(e)) * 3.36, math.sin(rad(a + 26 * f)) * math.cos(rad(e)) * 3.36, math.sin(rad(e)) * 3.0))
             for f, e in zip(np.linspace(0, 1, 12), np.linspace(68, -5, 12))]
        b.tube(q, [0.12 + 0.1 * math.sin(math.pi * k / 11) for k in range(12)], 0.2); b.tint("soft", q, 0.27, 0.75)
    b.ring(c + (0, 0, 2.92), (0, 0, 1), 0.95, 0.34, 0.25, wob=0.05, lobes=6, ch="soft")
    b.ellipsoid(c + (0, 0, 3.1), (0.72, 0.72, 1.1), 0.15, carve=True); b.tint("dark", [c + (0, 0, 2.6)], 0.8, 0.95)
    ang = [-90 + 45 * i for i in range(8)]
    canals = [a for a in ang if a != -45]
    for a in canals:
        p, r = b.run([P(a, 2.7, 1.7), P(a, 3.7, 1.35), P(a, 5.1, 1.45), P(a, 6.6, 0.95), P(a, 8.3, 0.35), P(a, 9.9, -0.1)], [0.62, 0.5, 1.25, 0.88, 0.5, 0.28], 0.3, 30)
        bands(b, p[6:24], r[6:24], 6, 0.12, 0.10, 0, (0, 1), 1.0, 0.5)
        chamber(p[4:22], r[4:22], [(k + 0.0, v) for k, v in FORE], 0.42, reach=1.6, low=(-0.4, 0.3))
        vessel(p[20:], r[20:] * 1.2, 0.5, 0.30, 17, reach=2.0)
    ore = bowl(b, -45, 6.3, 1.55, 3.0)
    for i, a in enumerate((-157, 67, -22 + 0)):
        egg_cup(b, "seam", np.array(P(a, 5.55, 3.4)), 1.12, unit((*P(a, 0.2)[:2], 1)), 15 * i, np.array(P(a, 5.0, 0.4)))
    chamber([c + (0, 0, -1.6), c + (0, 0, 1.4)], [3.3, 2.6], MAIN, 0.30, 0.30, 0.22, reach=1.95, full=1.4, low=(0.2, 1.6))
    done(b, ore)


def J():                                                 # heart of a sea squirt: one bent tube that wrings itself out
    b = B(10.6, 9.6, V, 7)
    b.ellipsoid((0, 0.6, 0.0), (6.2, 5.6, 1.0), 1.0)
    path = [(-5.2, -4.6, 0.6), (-5.9, -2.0, 2.6), (-5.0, 1.6, 4.2), (-2.4, 4.0, 5.1), (1.4, 4.3, 5.0), (4.6, 2.2, 4.1), (5.9, -1.0, 2.7), (5.6, -3.4, 0.9)]
    p, r = b.run(path, [1.25, 1.75, 2.1, 2.2, 2.15, 2.0, 1.7, 1.2], 0.35, 64)
    b.run([(-4.6, 1.4, 2.2), (-2.2, 3.7, 2.8), (1.3, 4.0, 2.8), (4.2, 2.0, 2.2)], [1.5, 1.6, 1.6, 1.5], 0.8, 20)      # wall that carries it
    bands(b, p, r, 8, 1.5, 0.19, 0, (0.03, 0.97))
    b.run([p[i] + np.array((0, 0, 1)) * r[i] * 0.98 for i in range(6, 58, 3)], [0.28] * 18, 0.2, 40, ch="horn", amount=0.6)      # the seam of the tube
    roots(b, (-100, -150, 178, 148, 118, 88, 60, 30, 0, -30))
    ore = bowl(b, -80, 5.6, 1.7, 0.5)
    for i, at in enumerate(((-2.5, -0.9, 2.5), (0.0, 0.6, 3.1), (2.5, -0.9, 2.5))):
        egg_cup(b, "whorl", np.array(at), 1.15, unit((0, -0.2, 1)), 20 * i, np.array((at[0], at[1] + 0.3, 0.3)))
    chamber(p, r, MAIN, 0.38, reach=1.4, speed=62.0, low=(0.0, 0.9))
    done(b, ore)


def K():                                                 # water flea heart in a radiolarian cage: stiff horn, moving flesh
    b = B(10.6, 9.8, V, 9)
    b.ellipsoid((0, 0.2, 0.0), (6.4, 6.2, 0.9), 0.9)
    lp, lr = b.run([(1.3, 1.5, 5.3), (0.9, 0.6, 4.6), (-0.2, -0.8, 3.7), (-1.0, -2.0, 2.7)], [1.8, 2.45, 2.2, 0.9], 0.25, 24)
    rp, rr = b.run([(-1.7, 1.8, 5.2), (-1.6, 1.0, 4.5), (-1.3, -0.4, 3.6), (-1.1, -1.8, 2.7)], [1.5, 1.95, 1.65, 0.8], 0.2, 24)
    bands(b, lp, lr, 10, 0.4, 0.23); bands(b, rp, rr, 8, -0.35, 0.2)
    ribs = [-118, -160, 158, 116, 74, 32, -10]
    for n, a in enumerate(ribs):                         # the cage: broad horn staves joined by one hoop
        q, s = curve([P(a, 6.9, -0.3), P(a, 7.1, 2.0), P(a, 6.5, 4.6), P(a, 5.3, 6.6), P(a, 4.4, 7.4)], 26, [0.95, 0.62, 0.48, 0.38, 0.16])
        b.tube(q, s, 0.35); b.tint("horn", q[5:], s[5:] * 1.15 + 0.22, 1.0)
        i = 13
        e = np.array(P(a + (10 if n % 2 else -10), 2.0, 4.8))
        h, k = b.run([q[i], (q[i] + e) / 2 - (0, 0, 0.7), e], [0.42, 0.24, 0.5], 0.35, 14)      # cord that carries the heart
        chamber(h, k, MAIN, 0.2, 0.0, reach=1.6)
    b.ring((0, 0, 4.7), (0, 0, 1), 6.45, 0.3, 0.3, wob=0.015, lobes=7, ch="horn", arc=(-10, 242), n=60)
    for a in (150, 30, 265):                             # vessels from the heart to the ground
        p, r = b.run([P(a, 1.2, 3.4), P(a, 3.0, 2.0), P(a, 4.8, 0.7), P(a, 6.5, 0.0)], [0.95, 0.75, 0.75, 0.6], 0.5, 18)
        vessel(p, r, 0.45, 0.18, 30)
    roots(b, (-100, -140, 180, 137, 95, 53, 12, -28), 6.8)
    ore = bowl(b, -52, 6.6, 1.5, 3.0)
    for i, a in enumerate((-139, 178, 10)):
        at = np.array(P(a, 8.2 if i else 8.0, 1.7))
        egg_cup(b, "plates", at, 1.1, unit((*P(a, 0.2)[:2], 1)), 25 * i, np.array(P(a, 7.6, 0.1)))
    chamber(lp, lr, MAIN, 0.27, 0.15, 0.32, reach=1.5, low=(0.8, 1.9)); chamber(rp, rr, FORE, 0.27, 0.12, -0.15, reach=1.3, low=(0.8, 1.9))
    done(b, ore)


TABLE = {"H": (H, 14, 8.6), "I": (I, 14, 6.5), "J": (J, 14, 7.6), "K": (K, 14, 7.8)}
args = sys.argv[sys.argv.index("--") + 1:]
for k in [a for a in args if a in TABLE]:
    fn, size, h = TABLE[k]
    if "test" in args:
        shoot_beat(os.path.join(HERE, "test"), k, fn, size, h, (4, 10), (800, 500, 10))
    else:
        shoot_beat(HERE, k, fn, size, h, range(FRAMES), (960, 600, 16))
    print("SKETCH", k, flush=True)
