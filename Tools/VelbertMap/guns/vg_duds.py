"""Atlas Duds: what the player must read from 45 to 50 m height as bombs of 1943. Sizes: case of 8000 lb 0.94 m thick, drum of its tail 1.17 m; case of 4000 lb 0.8 m; case of 2000 lb 0.54 m.

TailStand: nose down, body and tail out of the ground. CookieOpen: lies on its side, one half torn open. TailTorn: a tail unit without its bomb. TailSmall: 2000 lb, leaning. z = 0 is the ground."""
import math
import random

from mathutils import Vector

import vg_geo as G
from vg_geo import Module, aim, lathe, nz, tube, xf

PAINT, IN = "DUDPAINT", "RUST"


def skin(rad, za, zb, a0, a1, nu, nv, thick=0.014, bend=None):
    """Curved sheet round Z: rad(a, v) radius, za(a) and zb(a) its lower and upper edge, a in degrees; bend(point, a, v) moves a point."""
    def fn(u, v):
        a = a0 + (a1 - a0) * u
        z = za(a) + (zb(a) - za(a)) * v
        r, t = rad(a, v), math.radians(a)
        p = Vector((r * math.cos(t), r * math.sin(t), z))
        return bend(p, a, v) if bend else p
    return G.sheet(fn, nu, nv, thick)


def jag(seed, deep, fine=5.0):
    """Torn edge: long teeth and small ones."""
    return lambda a: deep * (0.6 * abs(nz((math.cos(math.radians(a)) * 1.3, math.sin(math.radians(a)) * 1.3, 0), 1.6, seed)) + 0.4 * abs(nz((math.cos(math.radians(a)), math.sin(math.radians(a)), 0), fine, seed + 3))) * 2


def body(m, M, R, z0, z1, seed, dent=0.035, seg=22, bands=True):
    """Case from z0 up to z1, where the tail begins; dented and not quite round."""
    n = 7
    prof = [(R * (0.90 if k == n else 1.0), z0 + (z1 - z0) * k / n) for k in range(n + 1)]
    b = lathe([(0, z0)] + prof + [(0, z1)], seg)
    for v in b.verts:
        d = 1 + dent * nz(v.co, 2.4, seed)
        v.co.x *= d
        v.co.y *= d
    b.transform(M)
    ax = M.to_3x3() @ Vector((0, 0, 1))
    m.add(b, PAINT, grain=ax, arg=0.12)
    if bands:
        for z, w, tag in ((z1 - 0.10, 0.030, IN), (z1 - 0.40, 0.045, "DUDRED")):
            m.add(lathe([(R * 0.96, z - w), (R * 1.035, z - w), (R * 1.035, z + w), (R * 0.96, z + w)], seg, M, ring=True), tag, grain=ax)


def tail(m, M, R, L, seed, gone=(), bent=(), drum=((10, 210), (235, 330)), crush=0.0, torn=False):
    """Tail unit from z = 0: cone, four fins of sheet, drum in pieces. gone and bent: numbers of fins. crush: how flat the drum is on its +x side. torn: the lower edge is ripped from the case."""
    ax = M.to_3x3() @ Vector((0, 0, 1))
    r1, r2, D = R * 0.90, R * 0.30, R * 1.24
    cone = lambda z: r1 + (r2 - r1) * max(0, min(1, z / (L * 0.96)))
    rip = jag(seed, 0.17) if torn else (lambda a: 0.0)
    lip = lambda p, a, v: p * 1.0 + Vector((p.x, p.y, 0)) * (0.35 * (1 - v) ** 5 * (0.4 + abs(nz(p, 2.5, seed + 9)))) if torn else p
    c = skin(lambda a, v: cone((rip(a) + (L * 0.96 - rip(a)) * v)) * (1 + 0.03 * nz((a * 0.02, v * 2, 0), 2, seed)), rip, lambda a: L * 0.96, 0, 360, 24, 8, 0.012, lip)
    c.transform(M)
    m.add(c, PAINT, grain=ax, arg=0.05)
    m.add(lathe([(0, L * 0.95), (r2 * 1.12, L * 0.95), (r2 * 1.12, L * 0.99), (r2 * 0.6, L * 1.02), (0, L * 1.02)], 14, M), IN, grain=ax)

    def squash(p):
        k = max(0.0, p.x / D)
        return Vector((p.x * (1 - crush * k), p.y * (1 + 0.25 * crush * k), p.z))
    for i in range(4):
        if i in gone:
            continue
        a, curl = math.radians(45 + 90 * i), (0.55 if i in bent else 0.05)
        out, side = Vector((math.cos(a), math.sin(a), 0)), Vector((-math.sin(a), math.cos(a), 0))
        notch = 0.16 * L if i in bent else 0.02 * L

        def fn(u, v, out=out, side=side, curl=curl, notch=notch, i=i):
            z = L * (0.20 + 0.80 * v)
            edge = min(D * 0.985, cone(L * 0.20) + 0.02 + (D - cone(L * 0.20)) * v / 0.42)              # leading edge runs out, then up along the drum
            r = cone(z) * 0.92 + (edge - cone(z) * 0.92) * u
            w = curl * D * (u ** 2.2) * (0.25 + 0.75 * v) + 0.014 * nz((u * 2, v * 3, i), 1.5, seed)
            top = -notch * u * abs(nz((u * 3, i, 0), 3.0, seed + 5))
            return squash(out * (r - 0.35 * w * u) + side * w + Vector((0, 0, z + top)))
        f = G.sheet(fn, 7, 8, 0.013)
        f.transform(M)
        m.add(f, PAINT, grain=ax, arg=0.10 if i in bent else 0.0)
    for k, (a0, a1) in enumerate(drum):
        cut = jag(seed + 20 + k, 0.10)
        low, high = lambda a, cut=cut: L * 0.60 + 0.5 * cut(a), lambda a, cut=cut: L * 1.0 - cut(a + 50)

        def bend(p, a, v, a0=a0, a1=a1, k=k):
            e = max(0.0, 1 - min(a - a0, a1 - a) / 38.0) if a1 - a0 < 359 else 0.0                     # the open ends stand away from the round
            q = p + Vector((p.x, p.y, 0)) * (0.42 * e * e * (1 if k % 2 == 0 else -0.6))
            return squash(q)
        r = skin(lambda a, v: D * (1 + 0.015 * nz((a * 0.03, v, k), 2, seed + 7)), low, high, a0, a1, max(8, int((a1 - a0) / 11)), 4, 0.014, bend)
        r.transform(M)
        m.add(r, PAINT, grain=ax, arg=0.16)
        for zz in (0.63, 0.96):                                                                      # stiff rim, broken off where the drum is
            pts = [M @ squash(bend(Vector((D * 1.012 * math.cos(math.radians(a)), D * 1.012 * math.sin(math.radians(a)), L * zz)), a, 0)) for a in [a0 + 14 + (a1 - a0 - 28) * j / 12 for j in range(13)]]
            m.add(tube(pts, 0.013, 5), IN)


def clod(m, n, r0, r1, seed, size=(0.10, 0.24)):
    r = random.Random(seed)
    for k in range(n):
        a, q, s = r.uniform(0, 6.28), r.uniform(r0, r1), r.uniform(*size)
        m.add(G.blob((q * math.cos(a), q * math.sin(a), s * 0.2), (s, s * r.uniform(0.6, 1), s * r.uniform(0.4, 0.75)), seed * 5 + k, 0.5, 1, 1.3, r.uniform(0, 360)), "EARTH")


def tail_stand():
    m = Module("TailStand", 1.0, 401)
    M = xf((0, 0, 0.36), 0) @ xf((0, 0, 0), 0, 14, 5)
    body(m, M, 0.47, -0.95, 0.0, 402)
    tail(m, M, 0.47, 1.36, 403, bent=(1,), drum=((-60, 75), (112, 248)))
    clod(m, 9, 0.5, 0.95, 404)
    return m


def tail_small():
    m = Module("TailSmall", 1.1, 411)
    M = xf((0, 0, 0.27), 0) @ xf((0, 0, 0), 0, 31, -8)
    body(m, M, 0.27, -0.85, 0.0, 412, seg=18)
    tail(m, M, 0.27, 1.05, 413, gone=(2,), bent=(3,), drum=((-75, 118),))
    clod(m, 7, 0.36, 0.7, 414, (0.08, 0.18))
    return m


def tail_torn():
    """On its side, resting on the drum and on the ripped lower edge."""
    m = Module("TailTorn", 1.0, 421)
    M = xf((-0.52, 0, 0.36), 0) @ xf((0, 0, 0), 0, -83, 0)                                               # +Z of the unit to +x, its +x down
    tail(m, M, 0.38, 1.15, 423, bent=(0, 3), drum=((-150, 60), (95, 170)), crush=0.42, torn=True)
    r = random.Random(424)
    for k in range(4):                                                                               # strips of sheet round it
        x, y, w, l = r.uniform(-1.0, 0.8), r.choice((-1, 1)) * r.uniform(0.6, 0.95), r.uniform(0.07, 0.13), r.uniform(0.25, 0.42)
        f = G.sheet(lambda u, v, l=l, w=w, k=k: ((u - 0.5) * l, (v - 0.5) * w * (1.3 - u), 0.02 + 0.55 * l * u ** 2 + 0.01 * nz((u * 3, v, k), 2, 425)), 6, 2, 0.012)
        f.transform(xf((x, y, 0.02), r.uniform(0, 360)))
        m.add(f, PAINT, arg=0.25)
    return m


def cookie_open():
    """The case lies along x. x < 0: whole, dented. x > 0: burst along the top, three tongues of sheet stand up, the pale filling is broken inside."""
    m = Module("CookieOpen", 1.0, 431)
    R = 0.40
    M = xf((0, 0, 0.30), 0) @ xf((0, 0, 0), 0, -86, 0)                                                 # +Z of the case to +x, slightly raised
    ax = M.to_3x3() @ Vector((0, 0, 1))
    n = 7
    b = lathe([(0, -1.34), (R * 0.80, -1.34), (R * 0.97, -1.27)] + [(R, -1.20 + 1.10 * k / n) for k in range(n + 1)] + [(0, -0.10)], 24)
    for v in b.verts:
        d = 1 - 0.13 * math.exp(-((v.co.z + 0.75) ** 2) * 9) * max(0, -v.co.x / R) + 0.02 * nz(v.co, 2.2, 432)
        v.co.x, v.co.y = v.co.x * d, v.co.y * d
    b.transform(M)
    m.add(b, PAINT, grain=ax, arg=0.10)
    for z, w, tag in ((-1.12, 0.035, IN), (-0.86, 0.05, "DUDRED"), (-0.12, 0.04, IN)):
        m.add(lathe([(R * 0.95, z - w), (R * 1.04, z - w), (R * 1.04, z + w), (R * 0.95, z + w)], 24, M, ring=True), tag, grain=ax)
    rip = jag(433, 0.12)                                                                             # case frame: -x is up
    lower = skin(lambda a, v: R * (1 + 0.02 * nz((a * 0.02, v * 2, 0), 2, 434)), lambda a: -0.10, lambda a: 1.30 - 0.7 * rip(a), -118, 118, 22, 8, 0.016,
                 lambda p, a, v: p + Vector((p.x, p.y, 0)) * (0.55 * max(0, abs(a) / 118 - 0.72) * (0.35 + v)))
    lower.transform(M)
    m.add(lower, PAINT, grain=ax, arg=0.20)
    for k, (z0, z1, sgn, high, curl) in enumerate(((0.02, 0.44, 1, 0.62, 0.55), (0.50, 0.86, -1, 0.72, 0.75), (0.78, 1.22, 1, 0.50, 0.95))):          # tongues, rooted at the lip of the opening
        def fn(u, v, z0=z0, z1=z1, sgn=sgn, high=high, curl=curl, k=k):
            t = math.radians(sgn * 118)
            root = Vector((R * 1.16 * math.cos(t), R * 1.16 * math.sin(t), 0))
            wide = 1 - 0.55 * u - 0.25 * u * abs(nz((u * 4, v * 5, k), 1.5, 435))
            z = (z0 + z1) / 2 + (z1 - z0) * (v - 0.5) * wide + 0.10 * u * nz((k, 0, 0), 1.7, 436)
            up, side = math.sin(1.25 * u) * high, sgn * curl * high * u ** 2
            return root + Vector((-up, side, z)) + Vector((0, 0.02 * nz((u * 3, v * 3, k), 2, 437), 0))
        f = G.sheet(fn, 9, 4, 0.016)
        f.transform(M)
        m.add(f, PAINT, grain=ax, arg=0.25)

    def fill(u, v):                                                                                  # broken cast filling: high at the whole half, crumbled towards the end
        z, y = -0.10 + 1.18 * u, (v - 0.5) * 2
        h = 0.20 - 0.32 * u + 0.10 * nz((u * 3, v * 2, 0), 1.6, 438) + 0.05 * nz((u * 9, v * 6, 1), 1.6, 439) - 0.10 * y * y
        w = math.sqrt(max(0.02, 1 - min(0.9, abs(h) / R) ** 2)) * R * 0.97
        return Vector((-h, y * w, z))
    f = G.sheet(fill, 16, 8, 0)
    f.transform(M)
    f.normal_update()
    if sum(q.normal.z for q in f.faces) < 0:
        import bmesh
        bmesh.ops.reverse_faces(f, faces=f.faces[:])
    m.add(f, "AMATOL", grain=ax)
    r = random.Random(440)
    for k in range(11):                                                                              # lumps of it on the ground
        x, y, s = r.uniform(0.5, 1.9), r.uniform(-0.75, 0.75), r.uniform(0.06, 0.15)
        m.add(G.blob((x, y, s * 0.35), (s, s * r.uniform(0.6, 1), s * r.uniform(0.5, 0.8)), 441 + k, 0.5, 1, 1.4, r.uniform(0, 360)), "AMATOL")
    P = xf((1.72, -0.62, 0.27), 24) @ xf((0, 0, 0), 0, -58, 0)                                          # end plate, thrown off, stands in the earth
    m.add(lathe([(0, 0), (R * 0.98, 0), (R * 1.02, 0.02), (R * 0.98, 0.045), (R * 0.55, 0.045), (R * 0.50, 0.025), (0, 0.025)], 24, P), PAINT, arg=0.22, grain=(0, 1, 0))
    m.bolts([P @ Vector((R * 0.78 * math.cos(t), R * 0.78 * math.sin(t), 0.045)) for t in [k * 6.283 / 10 for k in range(10)]], P.to_3x3() @ Vector((0, 0, 1)), 0.03, 0.025, "RUST", key="plate")
    return m


def modules():
    return [tail_stand(), tail_small(), tail_torn(), cookie_open()]
