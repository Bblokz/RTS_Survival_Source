"""The control bunker of 1941: observation storey, lobby whose roof a bomb opened in 1943, the switch panel on the lobby's back wall.

The actor stands at yaw 110: local +Y is the show side (looks south-south-west, to the player), the corner of -X and -Y looks at lie 1.
"""
import math
import random

from mathutils import Vector

import vg_geo as G
from vg_geo import Module, aim, between, blob, box, cut, lathe, plate, rod, slab, tube, xf


def rebar(m, p, d, n, seed, spread=0.7, L=(0.35, 0.8)):
    """Bent reinforcing bars that stick out of a broken edge."""
    r = random.Random(seed)
    d = Vector(d).normalized()
    side = d.cross(Vector((0, 0, 1))).normalized()
    for k in range(n):
        q = Vector(p) + side * (k - (n - 1) / 2) * 0.24 + Vector((0, 0, r.uniform(-0.12, 0.12)))
        a = r.uniform(*L)
        bend = Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1.0, 0.5))) * spread
        m.add(tube([q - d * 0.2, q, q + d * a * 0.5 + bend * 0.12 * a, q + d * a * 0.85 + bend * 0.5 * a], 0.014, 5), "RUST")


def body():
    m = Module("BunkerBody", 1.0, 5)
    c = 0.55
    foot = [(-6 + c, -4.4), (6 - c, -4.4), (6, -4.4 + c), (6, 3.2 - c), (6 - c, 3.2), (-6 + c, 3.2), (-6, 3.2 - c), (-6, -4.4 + c)]
    b = plate([(x * 0.965, y * 0.955) for x, y in foot], -0.7, 2.75)
    b = cut(b, [box((1.2, -0.6, 0.06), (4.9, 2.55, 3.2)), box((2.2, 2.3, 0.06), (3.7, 3.6, 2.12))])
    b = cut(b, [blob((5.25, 2.95, 2.55), (1.15, 0.9, 1.05), 3, 0.35), blob((-5.8, 1.4, 1.2), (0.42, 0.55, 0.5), 8, 0.35), blob((-2.6, 3.05, 1.9), (0.62, 0.32, 0.5), 9, 0.4),
                blob((5.8, -2.3, 0.7), (0.35, 0.7, 0.55), 12, 0.35)], "BROKEN")
    m.add(b, "CONC", grain=(1, 0, 0))
    # roof slab, opened by the bomb above the lobby
    s = G.bevel(plate(foot, 2.75, 3.42), 0.14, 2)
    hole = [(1.75, 0.15), (2.5, -0.35), (3.35, -0.1), (4.2, -0.42), (5.0, 0.2), (5.35, 1.0), (6.6, 1.3), (6.6, 4), (2.35, 4), (2.55, 3.0), (2.0, 2.6), (2.15, 2.1), (1.45, 1.55), (1.85, 1.0)]
    s = cut(s, [plate(hole, 2.0, 4.0)], "BROKEN")
    s = cut(s, [blob((1.5, 2.5, 3.45), (0.55, 0.45, 0.24), 21, 0.4), blob((4.6, -0.55, 3.45), (0.7, 0.5, 0.26), 22, 0.4), blob((-5.9, 2.9, 3.3), (0.6, 0.55, 0.5), 23, 0.4),
                blob((-3.4, 3.2, 3.3), (0.7, 0.28, 0.4), 24, 0.4), blob((5.95, -3.0, 3.2), (0.3, 0.8, 0.45), 25, 0.4)], "BROKEN")
    m.add(s, "CONC", grain=(1, 0, 0))
    rebar(m, (3.3, -0.12, 3.1), (0, 1, -0.1), 6, 1)
    rebar(m, (5.35, 0.75, 3.1), (0.5, 1, -0.2), 4, 2, 0.9)
    rebar(m, (4.75, 2.85, 2.5), (0.8, 0.2, 0.4), 4, 6, 0.9)
    # observation storey, slit round the corner that looks at the lie
    o = plate([(-5.35, -4.0), (0.0, -4.0), (0.5, -3.5), (0.5, 0.15), (0.05, 0.55), (-5.05, 0.55), (-5.5, 0.1), (-5.5, -3.85)], 3.3, 5.0)
    o = cut(o, [box((-5.05, -3.55, 3.45), (0.05, 0.1, 4.92)), box((-4.9, -4.6, 4.12), (-0.5, -3.3, 4.50)), box((-6.2, -3.4, 4.12), (-4.8, -0.9, 4.50))])
    o = cut(o, [blob((0.45, -3.6, 4.8), (0.45, 0.5, 0.4), 31, 0.4), blob((-1.4, 0.6, 4.4), (0.4, 0.2, 0.3), 32, 0.4)], "BROKEN")
    m.add(o, "CONC", grain=(1, 0, 0))
    q = G.bevel(plate([(-5.75, -4.5), (0.35, -4.5), (0.85, -4.0), (0.85, 0.55), (0.4, 0.95), (-5.5, 0.95), (-5.95, 0.5), (-5.95, -4.3)], 5.0, 5.52), 0.20, 2)
    q = cut(q, [blob((0.8, 0.8, 5.4), (0.6, 0.45, 0.42), 41, 0.4), blob((-3.3, -4.5, 5.2), (0.8, 0.26, 0.3), 42, 0.4), blob((-2.2, -1.1, 5.56), (0.75, 0.62, 0.20), 43, 0.45)], "BROKEN")
    m.add(q, "CONC", grain=(1, 0, 0))
    m.add(box((-5.0, -3.5, 3.4), (0.0, 0.05, 3.47)), "DARK")
    m.add(slab((-2.4, 0.78, 3.50), (5.6, 0.42, 0.20), bev=0.03), "CONC", grain=(1, 0, 0))
    # steel lining of the slit
    for z, h in ((4.52, 0.05), (4.10, 0.05)):
        m.add(slab((-2.7, -4.03, z), (4.7, 0.18, h), bev=0.012), "PAINT3")
        m.add(slab((-5.53, -2.15, z), (0.18, 2.8, h), bev=0.012), "PAINT3")
    for x in (-3.9, -2.7, -1.5):
        m.add(slab((x, -4.0, 4.31), (0.10, 0.16, 0.38), bev=0.01), "RUST")
    for x in (-4.3, -3.3, -2.1, -1.0):                                                       # lifted steel flaps over the slit
        m.add(slab((x, -4.24, 4.60), (0.92, 0.46, 0.022), roll=-18 - 6 * (x < -3)), "PAINT3", share="flap", grain=(1, 0, 0), arg=0.15)
    # cable ducts towards the lie
    for x, L in ((-2.2, 1.5), (0.4, 1.5)):
        for dx in (-0.36, 0.36):
            m.add(slab((x + dx, -4.4 - L / 2 + 0.2, 0.10), (0.12, L, 0.44), bev=0.02), "CONC", grain=(0, 1, 0))
        m.add(slab((x, -4.4 - L / 2 + 0.2, -0.03), (0.62, L, 0.12)), "DARK")
        for k, dx in enumerate((-0.2, -0.08, 0.05, 0.18)):
            m.add(tube([(x + dx, -4.3, 0.62 - 0.1 * (k % 2)), (x + dx, -4.55, 0.50), (x + dx * 1.1, -4.8, 0.10), (x + dx, -5.7, 0.08 + 0.02 * k)], 0.035, 6), "RUBBER")
        m.add(slab((x, -4.95, 0.35), (0.86, 0.62, 0.09), yaw=4 if x < 0 else -22, roll=0 if x < 0 else 9, bev=0.015), "CONC", grain=(1, 0, 0))
        m.add(slab((x, -4.32, 0.75), (0.80, 0.14, 0.5), bev=0.02), "PAINT3")
        m.bolts([(x + a * 0.32, -4.39, 0.75 + e * 0.18) for a in (-1, 1) for e in (-1, 1)], (0, -1, 0), 0.03, 0.02, "RUST")
    # door frame and steel door, standing open
    for x in (2.14, 3.76):
        m.add(slab((x, 3.10, 1.08), (0.12, 0.24, 2.16), bev=0.012), "PAINT3")
    m.add(slab((2.95, 3.10, 2.18), (1.74, 0.24, 0.12), bev=0.012), "PAINT3")
    a = math.radians(108)
    hx, hy = 3.72, 3.26
    u = Vector((-math.cos(a), math.sin(a), 0))
    yaw = math.degrees(math.atan2(u.y, u.x))
    n = Vector((-u.y, u.x, 0))
    m.add(slab((hx + u.x * 0.72, hy + u.y * 0.72, 1.08), (1.44, 0.07, 1.98), yaw=yaw, bev=0.014), "PAINT3", arg=0.1, grain=(0, 0, 1))
    for sgn in (1, -1):
        for z in (0.35, 1.08, 1.82):
            p = Vector((hx, hy, z)) + n * 0.055 * sgn
            m.add(between(p + u * 0.06, p + u * 1.38, 0.035, 0.12, bev=0.006), "PAINT3", share="strap")
        m.bolts([Vector((hx, hy, z)) + u * s_ for z in (0.35, 1.08, 1.82) for s_ in (0.15, 0.55, 0.95, 1.3)], n * sgn, 0.022, 0.09, "RUST")
    w0 = Vector((hx, hy, 1.45)) + u
    m.add(lathe([(0.15, 0), (0.15, 0.03), (0.12, 0.03), (0.12, 0)], 14, aim(w0 + n * 0.08, w0 + n), ring=True), "BARE")
    # panel on the back wall: its box and the cables that climb from it
    m.add(slab((3.02, -0.50, 1.32), (1.98, 0.16, 1.98), bev=0.015), "PAINT3")
    for k in range(6):
        x = 2.25 + 0.31 * k
        m.add(tube([(x, -0.52, 2.28), (x, -0.50, 2.62), (x + 0.1 * (k - 2), -0.54, 2.95 + 0.05 * (k % 2))], 0.03, 6), "RUBBER")
    m.add(slab((4.55, 0.4, 0.95), (0.55, 1.1, 0.05)), "TIMBER", grain=(0, 1, 0))
    for y in (0.0, 0.85):
        m.add(slab((4.55, y, 0.48), (0.50, 0.06, 0.92)), "TIMBER", grain=(0, 0, 1))
    m.add(slab((1.30, 0.7, 1.45), (0.2, 0.7, 0.9), bev=0.02), "PAINT2")
    for k in range(3):
        m.add(slab((1.42, 0.48 + 0.22 * k, 1.6), (0.05, 0.10, 0.26), bev=0.01), "CERAMIC", share="fuse")
    # rubble of the opened roof
    r = random.Random(4)
    for k in range(26):
        x, y = (r.uniform(1.5, 4.6), r.uniform(1.2, 2.4)) if k < 13 else (r.uniform(4.2, 5.9), r.uniform(3.2, 4.4))
        z = r.uniform(0.10, 0.34)
        m.add(blob((x, y, 0.06 + z * 0.3), (z, z * r.uniform(0.6, 1), z * r.uniform(0.45, 0.8)), 50 + k, 0.55, 1, 1.2, r.uniform(0, 360)), "BROKEN")
    m.add(slab((4.9, 3.75, 0.34), (1.3, 0.8, 0.34), 24, 22, 8, 0.03), "CONC")
    rebar(m, (5.45, 4.0, 0.55), (1, 0.3, 0.5), 3, 9)
    # low blast wall before the door
    w = cut(slab((1.55, 4.28, 0.55), (2.1, 0.42, 1.5), bev=0.04), [blob((0.5, 4.3, 1.35), (0.55, 0.5, 0.5), 61, 0.4), blob((2.55, 4.3, 1.3), (0.3, 0.4, 0.35), 62, 0.4)], "BROKEN")
    m.add(w, "CONC", grain=(1, 0, 0))
    rebar(m, (0.75, 4.28, 1.05), (-0.6, 0, 1), 3, 11)
    m.add(slab((3.0, 3.95, 0.02), (1.7, 1.6, 0.14), bev=0.02), "CONC")
    # roof things
    for x, y, h in ((-4.4, 2.0, 0.9), (-0.2, 1.9, 0.65)):
        m.add(lathe([(0.17, 0), (0.17, h)], 10, xf((x, y, 3.38))), "GALV", grain=(0, 0, 1))
        m.add(lathe([(0.34, h - 0.10), (0.30, h + 0.04), (0.06, h + 0.18), (0, h + 0.18)], 12, xf((x, y, 3.38))), "GALV", grain=(0, 0, 1))
        m.add(lathe([(0.30, 0), (0.22, 0.12)], 10, xf((x, y, 3.40))), "TAR", grain=(0, 0, 1))
    m.add(slab((-2.5, 2.0, 3.47), (1.0, 1.0, 0.16), bev=0.03), "CONC")
    m.add(slab((-2.5, 2.0, 3.58), (0.82, 0.82, 0.05), bev=0.01), "PAINT3", arg=0.2)
    m.add(slab((-2.5, 2.42, 3.61), (0.5, 0.06, 0.05)), "RUST")
    for k in range(6):                                                                       # rungs to the roof
        z = 0.45 + 0.5 * k
        m.add(tube([(5.78, -1.35, z), (5.98, -1.35, z), (5.98, -0.9, z), (5.78, -0.9, z)], 0.016, 5), "RUST", share="rung")
    for x, y in [(-5.2, 3.18), (-1.0, 3.18), (0.8, 3.18), (5.97, -3.4), (5.97, 0.4), (-5.98, 1.9), (3.5, -4.4)]:  # hooks for the nets of 1941
        m.add(tube([(x, y, 3.22), (x * 1.02, y * 1.03, 3.30), (x * 1.02, y * 1.03, 3.40), (x, y, 3.44)], 0.012, 4), "RUST")
    m.add(rod((-5.0, 0.3, 5.45), (-5.0, 0.3, 7.6), 0.035, 0.012, 6), "GALV")
    for k in range(3):
        m.add(tube(G.sag((-5.0, 0.3, 7.4), [(-5.9, -4.0, 5.5), (0.4, 0.6, 5.5), (-5.8, 0.9, 5.5)][k], 0.05, 4), 0.006, 3), "RUBBER")
    m.add(rod((-3.6, -2.4, 5.3), (-3.6, -2.4, 6.15), 0.09, 0.08, 10), "PAINT3")               # periscope
    m.add(slab((-3.6, -2.47, 6.22), (0.18, 0.26, 0.24), bev=0.02), "PAINT3")
    m.add(slab((-3.6, -2.605, 6.24), (0.13, 0.012, 0.13)), "GLASS")
    r = random.Random(8)                                                                     # what is left of the nets: rags on two wires
    for (ax, ay, az), (bx, by, bz), n_ in (((-5.98, 1.9, 3.42), (-1.0, 3.3, 3.42), 9), ((6.05, -3.4, 3.42), (6.05, 0.4, 3.42), 8)):
        w_ = G.sag((ax, ay, az), (bx, by, bz), 0.12, 8)
        m.add(tube(w_, 0.008, 3), "RUBBER")
        for k in range(n_):
            t = (k + r.uniform(0.1, 0.9)) / n_ * 7.99
            q = Vector(w_[int(t)]).lerp(Vector(w_[int(t) + 1]), t % 1)
            d_ = (Vector((bx, by, 0)) - Vector((ax, ay, 0))).normalized()
            out = Vector((-d_.y, d_.x, 0)) if ay != by and ax != bx else Vector((1, 0, 0))
            L_, W_, sw = r.uniform(0.35, 1.15), r.uniform(0.12, 0.34), r.uniform(-0.3, 0.3)
            m.add(G.sheet(lambda u, v: q + d_ * ((u - 0.5) * W_ * (1 - 0.35 * v) + sw * v * v * L_) + out * (0.05 + 0.10 * math.sin(3 * v + k) + 0.05 * math.sin(7 * u + 4 * v)) - Vector((0, 0, v * L_)), 2, 4, 0.012), "CANVAS", grain=(0, 0, 1))
    m.add(plate([(1.2, -3.9), (5.3, -3.9), (5.4, -1.2), (3.0, -0.75), (1.1, -1.1)], 3.42, 3.446), "TAR", grain=(1, 0, 0))
    m.add(tube([(2.95, 3.15, 2.45), (2.95, 3.45, 2.55), (2.95, 3.62, 2.48)], 0.022, 6), "PAINT3")      # lamp over the door
    m.add(lathe([(0.04, 0.14), (0.20, 0.0), (0.19, -0.01), (0.03, 0.12)], 14, xf((2.95, 3.62, 2.36)), ring=True), "GALV")
    m.hull((-5.75, -4.15, -0.5), (1.2, 3.05, 3.4))
    m.hull((1.2, -4.15, -0.5), (5.75, -0.6, 3.4))
    m.hull((4.9, -0.6, -0.5), (5.75, 2.2, 3.2))
    m.hull((1.2, 2.55, -0.5), (2.2, 3.05, 2.9))
    m.hull((3.7, 2.55, -0.5), (4.9, 3.05, 2.4))
    m.hull((-5.7, -4.2, 3.4), (0.6, 0.7, 5.5))
    m.hull((0.8, 4.07, -0.5), (2.6, 4.49, 1.25))
    m.nav_box(0.0, -0.6, 6.0, 3.9)
    m.sockets.update(entrance_1=(2.95, 4.9, 0), entrance_2=(3.9, 5.2, 0), Lamp=(2.95, 3.62, 2.3), Panel=(3.02, 0.5, 1.6))
    return m


def panel(m, lit):
    m.add(slab((3.02, -0.402, 1.32), (1.84, 0.03, 1.84)), "PANEL", grain=(1, 0, 0), arg=lit)


def bags(m, a, b, rows, seed, prefix="bag", step=0.52, kinds=4):
    """Course of sandbags between two points. Four sewn kinds, every bag laid by its own small turn."""
    r = random.Random(seed)
    a, b = Vector(a), Vector(b)
    d = b - a
    L = d.length
    yaw = math.degrees(math.atan2(d.y, d.x))
    for k in range(rows):
        for i in range(max(1, int(L / step) + 1)):
            t = (i + 0.5 + 0.5 * (k % 2)) * step
            if t > L:
                continue
            q = a + d.normalized() * t + Vector((r.uniform(-0.03, 0.03), r.uniform(-0.03, 0.03), 0.10 + 0.175 * k))
            kind = r.randrange(kinds)
            bag = blob((0, 0, 0), (0.30, 0.17, 0.115), 70 + kind, 0.18, 2, 2.1)
            for v in bag.verts:                                                              # pinched ends
                e = abs(v.co.x) / 0.30
                v.co.y *= 1 - 0.32 * max(0, e - 0.55)
                v.co.z *= 1 - 0.45 * max(0, e - 0.55)
            M = xf(q, yaw + r.uniform(-9, 9) + 180 * (r.random() < 0.5), r.uniform(-4, 4), r.uniform(-7, 7))
            bag.transform(M)
            m.add(bag, "SACK", share="%s_%d" % (prefix, kind), grain=M.to_3x3() @ Vector((1, 0, 0)))


def crate(m, at, yaw, size=(1.0, 0.5, 0.42), key=None, tag="TIMBER", lid=True):
    """Ammunition crate: boards, battens, rope handles."""
    M = xf(at, yaw)
    sx, sy, sz = size

    def put(bm, t, k, g):
        bm.transform(M)
        m.add(bm, t, share=None if key is None else key + k, grain=M.to_3x3() @ Vector(g))
    put(G.bevel(box((-sx / 2 + 0.03, -sy / 2 + 0.03, 0.02), (sx / 2 - 0.03, sy / 2 - 0.03, sz - 0.03)), 0.01), tag, "c", (1, 0, 0))
    if lid:
        put(slab((0, 0, sz - 0.015), (sx, sy, 0.03), bev=0.006), tag, "l", (1, 0, 0))
    for s in (-1, 1):
        put(slab((s * (sx / 2 - 0.10), 0, sz / 2), (0.07, sy + 0.02, sz - 0.01), bev=0.006), tag, "b%d" % s, (0, 1, 0))
        put(tube([(s * (sx / 2 - 0.02), -0.12, sz * 0.62), (s * (sx / 2 + 0.05), -0.05, sz * 0.5), (s * (sx / 2 + 0.05), 0.05, sz * 0.5), (s * (sx / 2 - 0.02), 0.12, sz * 0.62)], 0.014, 5), "ROPE", "r%d" % s, (0, 1, 0))


def state0():
    m = Module("BunkerShield", 1.35, 7)
    panel(m, 0)
    # his men only listen here: heat glass on a tripod on the roof, telephone, bags, his stencil
    c = Vector((-1.3, -1.8, 5.5))
    for k in range(3):
        a = math.radians(30 + 120 * k)
        m.add(rod(c + Vector((0.55 * math.cos(a), 0.55 * math.sin(a), 0)), c + Vector((0, 0, 1.0)), 0.025, 0.02, 6), "PAINT")
    m.add(slab(c + Vector((0, 0, 1.17)), (0.34, 0.62, 0.32), yaw=20, bev=0.03), "PAINT")
    m.add(rod(c + Vector((0.09, -0.28, 1.2)), c + Vector((0.18, -0.55, 1.22)), 0.12, 0.14, 12), "PAINT")
    m.add(rod(c + Vector((0.178, -0.54, 1.22)), c + Vector((0.186, -0.565, 1.222)), 0.12, 0.12, 12), "GLASS")
    m.add(tube([c + Vector(p) for p in ((0, 0.3, 1.1), (0.3, 0.7, 0.05), (1.4, 1.6, 0.03), (2.0, 2.4, 0.03), (2.35, 2.6, -1.9), (2.6, 3.2, -2.0))], 0.02, 5), "RUBBER")
    bags(m, (-5.2, -2.6, 5.52), (-5.2, 0.2, 5.52), 2, 11, "b0")
    bags(m, (-4.6, 0.55, 5.52), (-2.4, 0.55, 5.52), 2, 12, "b0")
    m.add(slab((0.9, 3.09, 1.75), (1.35, 0.04, 0.81), bev=0.006), "SIGN", grain=(1, 0, 0), arg=8)
    m.add(slab((4.5, 0.45, 1.09), (0.26, 0.34, 0.20), yaw=12, bev=0.03), "RUBBER")
    m.add(tube([(4.5, 0.32, 1.24), (4.42, 0.45, 1.27), (4.5, 0.60, 1.24)], 0.03, 6), "RUBBER")
    crate(m, (-0.4, 3.85, 0.0), 12)
    m.sockets["Glass"] = tuple(c + Vector((0, 0, 1.17)))
    return m


def state1():
    m = Module("BunkerOurs", 1.35, 9)
    panel(m, 1)
    # bulbs of the panel, lamp over the door, a work lamp and the floodlight on the roof
    for x, y in [(180, 240), (345, 240), (200, 430), (415, 440), (100, 335), (520, 335), (310, 205), (310, 465), (640, 424), (745, 424), (850, 424)]:
        px, pz = 3.02 - 0.92 + x / 1024 * 1.84, 1.32 + 0.92 - y / 1024 * 1.84
        m.add(lathe([(0.030, 0), (0.024, 0.016), (0, 0.022)], 8, aim((px, -0.389, pz), (px, 1, pz))), "LAMP", share="pbulb")
    m.add(lathe([(0, -0.06), (0.07, -0.03), (0.08, 0.02), (0.05, 0.08), (0, 0.09)], 10, xf((2.95, 3.62, 2.38))), "LAMP")
    m.add(tube([(3.9, -0.45, 2.6), (3.9, -0.12, 2.68), (3.9, -0.02, 2.60)], 0.018, 5), "PAINT3")
    m.add(lathe([(0.03, 0.12), (0.17, 0.0), (0.16, -0.01), (0.02, 0.10)], 12, xf((3.9, 0.0, 2.5)), ring=True), "GALV")
    m.add(lathe([(0, -0.05), (0.06, -0.02), (0.06, 0.03), (0, 0.07)], 10, xf((3.9, 0.0, 2.5))), "LAMP")
    c = Vector((-1.3, -3.3, 5.5))
    for k in range(3):
        a = math.radians(30 + 120 * k)
        m.add(rod(c + Vector((0.5 * math.cos(a), 0.5 * math.sin(a), 0)), c + Vector((0, 0, 1.1)), 0.022, 0.02, 6), "PAINT2")
    d = Vector((-0.6, -1, -0.32)).normalized()
    p = c + Vector((0, 0, 1.28))
    m.add(lathe([(0.0, -0.20), (0.14, -0.18), (0.25, -0.02), (0.27, 0.12), (0.25, 0.12), (0.23, 0.0), (0, 0.0)], 16, aim(p, p + d)), "PAINT2")
    m.add(lathe([(0.235, 0.09), (0.12, 0.115), (0, 0.12)], 16, aim(p, p + d)), "LAMP")
    m.add(tube([c + Vector(q) for q in ((0, 0.1, 1.1), (0.4, 0.8, 0.05), (1.6, 2.6, 0.03), (2.3, 4.2, 0.0), (2.5, 4.4, -2.0), (3.2, 5.0, -2.1), (3.8, 5.0, -3.0))], 0.02, 5), "RUBBER")
    m.add(slab((-0.4, 3.95, 0.10), (1.35, 0.04, 0.81), yaw=28, roll=84, bev=0.006), "SIGN", grain=(1, 0.5317, 0), arg=8)      # his board lies in the mud
    for s in (-1, 1):                                                                        # cable drum and canisters of ours
        x = -2.0 + s * 0.28
        m.add(lathe([(0.42, 0), (0.42, 0.05)], 14, aim((x, 3.85, 0.42), (x + s, 3.85, 0.42))), "TIMBER", grain=(0, 0, 1))
    m.add(lathe([(0.27, 0), (0.27, 0.58)], 14, aim((-2.29, 3.85, 0.42), (5, 3.85, 0.42))), "RUBBER")
    for k in range(3):
        m.add(slab((-3.4 - 0.24 * k, 3.6 + 0.04 * k, 0.24), (0.17, 0.35, 0.47), yaw=4 * k, bev=0.035), "PAINT2", grain=(0, 0, 1))
        m.add(rod((-3.4 - 0.24 * k, 3.72 + 0.04 * k, 0.46), (-3.4 - 0.24 * k, 3.76 + 0.04 * k, 0.55), 0.03, 0.03, 8), "PAINT2", share="cap")
    m.sockets["Floodlight"] = tuple(p)
    return m


def duct():
    """Piece of cable duct, 3 m along Y, for the way to the lie."""
    m = Module("CableDuct", 1.0, 13)
    for dx in (-0.36, 0.36):
        m.add(slab((dx, 0, 0.08), (0.12, 3.0, 0.40), bev=0.02), "CONC", grain=(0, 1, 0))
    m.add(slab((0, 0, -0.05), (0.62, 3.0, 0.12)), "DARK")
    for k, dx in enumerate((-0.2, -0.08, 0.05, 0.18)):
        m.add(tube([(dx, -1.5, 0.08), (dx + 0.03 * (k % 2), -0.5, 0.10), (dx - 0.03, 0.5, 0.08), (dx, 1.5, 0.08)], 0.035, 6), "RUBBER")
    for y, yaw, roll, dz in ((-1.18, 2, 0, 0), (-0.56, -3, 0, 0), (0.72, 26, 7, 0.03), (1.22, 1, 0, 0)):
        m.add(slab((0.05 * (roll > 0), y, 0.325 + dz), (0.86, 0.58, 0.08), yaw=yaw, roll=roll, bev=0.015), "CONC", grain=(1, 0, 0))
    return m


def modules():
    return [body(), state0(), state1(), duct()]
