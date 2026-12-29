"""Observation post: riveted steel tower of Shield with a glazed cabin, binoculars on its gallery, and the hut whose wall shows the hill year by year.

Local frame = map frame at yaw 0; the actor stands at yaw 10. The hut opens to -X (south, the player).
"""
import math
import random

from mathutils import Vector

import vg_geo as G
from vg_bunker import bags, crate
from vg_geo import Module, aim, between, blob, box, lathe, rod, slab, tube, xf

CX, CY = 1.4, -1.4                                                                           # middle of the tower
LV = [0.0, 4.1, 8.0, 11.7, 15.2]                                                             # heights of the frames


def half(z):
    return 2.75 - 1.05 * z / 15.2


def corner(k, z):
    a, b = ((-1, -1), (1, -1), (1, 1), (-1, 1))[k % 4]
    return Vector((CX + a * half(z), CY + b * half(z), z))


def angle_bar(m, p0, p1, sx, sy, w=0.17, t=0.022, tag="PAINT", arg=0.0):
    """Two plates at right angles; sx, sy: where the inside of the corner is."""
    p0, p1 = Vector(p0), Vector(p1)
    g = tuple((p1 - p0).normalized())
    a = slab(((0, 0, 0)), (w, t, 1.0))
    b = slab(((0, 0, 0)), (t, w, 1.0))
    for bm, off in ((a, Vector((sx * w / 2, 0, 0))), (b, Vector((0, sy * w / 2, 0)))):
        for v in bm.verts:
            q = p0.lerp(p1, v.co.z + 0.5)
            v.co = Vector((q.x + v.co.x + off.x, q.y + v.co.y + off.y, q.z))
        m.add(bm, tag, grain=g, arg=arg)


def flat(m, p0, p1, n, w=0.12, t=0.016, tag="PAINT", arg=0.0):
    """Flat bar that lies in the plane with the normal n."""
    p0, p1, n = Vector(p0), Vector(p1), Vector(n).normalized()
    d = (p1 - p0).normalized()
    s = d.cross(n).normalized()
    pts = [p + s * (e * w / 2) + n * (f * t / 2) for p in (p0, p1) for e in (-1, 1) for f in (-1, 1)]
    m.add(G.solid(pts, [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]), tag, grain=tuple(d), arg=arg)


def body():
    m = Module("PostTower", 1.0, 300)
    r = random.Random(301)
    for k in range(4):
        a, b = ((-1, -1), (1, -1), (1, 1), (-1, 1))[k]
        c = corner(k, 0)
        m.add(slab((c.x, c.y, 0.05), (0.95, 0.95, 0.75), bev=0.05), "CONC")
        m.add(slab((c.x, c.y, 0.44), (0.52, 0.52, 0.03), bev=0.006), "RUST")
        m.bolts([(c.x + e * 0.2, c.y + f * 0.2, 0.455) for e in (-1, 1) for f in (-1, 1)], (0, 0, 1), 0.030, 0.05, "RUST")
        angle_bar(m, corner(k, 0.42), corner(k, 15.3), -a, -b, 0.20, 0.026, arg=0.1)
        n1, n2 = Vector((0, b, 0)), Vector((a, 0, 0))
        for z in LV[1:]:                                                                     # gusset plates with their rivets
            p = corner(k, z)
            for n, u in ((n1, Vector((-a, 0, 0))), (n2, Vector((0, -b, 0)))):
                q = p + u * 0.24 + n * 0.022
                s = (0.50, 0.018, 0.46) if n is n1 else (0.018, 0.50, 0.46)
                m.add(slab(q, s, bev=0.004), "PAINT", share="gus%d" % (n is n1), arg=0.25)
                m.bolts([q + u * e + Vector((0, 0, f)) for e in (-0.17, -0.06, 0.06, 0.17) for f in (-0.15, 0.15)], n, 0.020, 0.014, "PAINT")
    for i in range(4):
        z0, z1 = LV[i] + (0.45 if i == 0 else 0), LV[i + 1]
        for k in range(4):
            a0, b0, a1, b1 = corner(k, z0), corner(k + 1, z0), corner(k, z1), corner(k + 1, z1)
            n = Vector(((0, -1, 0), (1, 0, 0), (0, 1, 0), (-1, 0, 0))[k])
            if not (i == 0 and k == 3):                                                      # the way in, from the hut
                flat(m, a0 + n * 0.03, b1 + n * 0.03, n, tag="PAINT" if (i + k) % 3 else "RUST")
                flat(m, b0 + n * 0.05, a1 + n * 0.05, n, tag="PAINT" if (i + k) % 4 else "RUST")
                x = (a0 + b1 + b0 + a1) / 4 + n * 0.06
                m.add(lathe([(0.13, 0), (0.13, 0.014), (0, 0.014)], 8, aim(x, x + n)), "PAINT", share="disc")
            m.add(between(a1, b1, 0.09, 0.16, bev=0.006), "PAINT", arg=0.1)
    # landings and flights of timber stairs
    for i in range(4):
        z0, z1 = LV[i] + (0.1 if i == 0 else 0.10), LV[i + 1] + 0.10
        s = 1 if i % 2 == 0 else -1
        h = half(LV[i + 1])
        if i < 3:
            for k in range(5):
                m.add(slab((CX + s * (h - 0.28 - 0.21 * k), CY, z1), (0.19, 2 * h - 0.1, 0.045), yaw=r.uniform(-0.6, 0.6)), "TIMBER", grain=(0, 1, 0))
            m.add(tube([(CX + s * (h - 1.15), CY - h + 0.2, z1 + 1.0), (CX + s * (h - 1.15), CY + h - 1.1, z1 + 1.0)], 0.022, 5), "PAINT")
        y = CY + s * 0.42
        p0, p1 = Vector((CX - s * (half(z0) - 1.2), y, z0)), Vector((CX + s * (h - 1.15), y, z1))
        for e in (-0.36, 0.36):
            m.add(between(p0 + Vector((0, e, 0)), p1 + Vector((0, e, 0)), 0.05, 0.22), "TIMBER", share=None)
        n = 13
        for k in range(1, n):
            q = p0.lerp(p1, k / n)
            m.add(slab(q + Vector((0, 0, 0.05)), (0.24, 0.70, 0.035)), "TIMBER", share="step%d" % (k % 3), grain=(0, 1, 0))
        m.add(tube([p0 + Vector((0, 0.38, 1.0)), p1 + Vector((0, 0.38, 1.0))], 0.022, 5), "PAINT")
        for t in (0.15, 0.5, 0.85):
            q = p0.lerp(p1, t) + Vector((0, 0.38, 0))
            m.add(rod(q, q + Vector((0, 0, 1.0)), 0.016, 0.016, 5), "PAINT", share="post")
    # platform with its gallery
    H, z = 2.75, 15.42
    for k in range(-3, 4):
        m.add(slab((CX, CY + k * 0.86, z - 0.12), (2 * H, 0.10, 0.20), bev=0.008), "PAINT" if k % 3 == 0 else "TIMBER")
    for k in range(26):
        x = CX - H + 0.105 + 0.2125 * k
        m.add(slab((x, CY + r.uniform(-0.05, 0.05), z), (0.195, 2 * H, 0.05), roll=0), "TIMBER", grain=(0, 1, 0), arg=r.random())
    pts = [(CX - H + 0.06, CY - H + 0.06), (CX + H - 0.06, CY - H + 0.06), (CX + H - 0.06, CY + H - 0.06), (CX - H + 0.06, CY + H - 0.06)]
    for i in range(4):
        p, q = Vector((*pts[i], z)), Vector((*pts[(i + 1) % 4], z))
        for zz in (0.55, 1.05):
            m.add(rod(p + Vector((0, 0, zz)), q + Vector((0, 0, zz)), 0.022, 0.022, 6), "PAINT")
        for t in (0, 0.25, 0.5, 0.75):
            w = p.lerp(q, t)
            m.add(rod(w, w + Vector((0, 0, 1.07)), 0.024, 0.024, 6), "PAINT", share="gpost")
        d = (q - p).normalized()
        for t, w in ((0.12, 0.9), (0.40, 1.3), (0.72, 1.5)):                                 # sheets of wind canvas and tin on the rail
            if (i * 3 + int(t * 10)) % 4 == 1:
                continue
            c = p.lerp(q, t + 0.05) + Vector((0, 0, 0.55))
            n_ = Vector((d.y, -d.x, 0)) * 0.03
            m.add(G.sheet(lambda u, v, c=c, d=d, n_=n_, w=w: c + d * ((u - 0.5) * w) + n_ * (1 + math.sin(u * 9)) + Vector((0, 0, (v - 0.5) * 0.92)), 5, 1, 0.012), "CANVAS", grain=tuple(d))
    # cabin: boards below, glass all round, a flat hipped roof
    C, zb = 1.75, z + 0.03
    for i in range(4):
        a = math.radians(90 * i)
        ux, uy = Vector((math.cos(a), math.sin(a), 0)), Vector((-math.sin(a), math.cos(a), 0))
        mid = Vector((CX, CY, 0)) + ux * C
        for k in range(5):
            m.add(slab(mid + Vector((0, 0, zb + 0.11 + 0.19 * k)), (0.045, 2 * C, 0.186), yaw=90 * i, roll=r.uniform(-0.4, 0.4)), "TIMBER" if k else "PAINT", grain=tuple(uy), arg=r.random())
        for e in range(6):
            p = mid + uy * (-C + 2 * C * e / 5)
            m.add(slab(p + Vector((0, 0, zb + 1.20)), (0.075, 0.075, 2.40), yaw=90 * i, bev=0.008), "PAINT", share="mull", grain=(0, 0, 1))
        for zz in (zb + 0.98, zb + 1.62, zb + 2.24):
            m.add(slab(mid + Vector((0, 0, zz)), (0.09, 2 * C, 0.06), yaw=90 * i, bev=0.006), "PAINT", grain=tuple(uy))
        for e in range(5):
            for zz, hh in ((zb + 1.30, 0.58), (zb + 1.93, 0.56)):
                p = mid - ux * 0.01 + uy * (-C + 2 * C * (e + 0.5) / 5) + Vector((0, 0, zz))
                m.add(slab(p, (0.012, 0.62, hh), yaw=90 * i), "GLASS", grain=tuple(uy))
        for k in range(3):                                                                   # brackets under the gallery
            q = mid + uy * (-C + C * k) - Vector((0, 0, 0)) + Vector((0, 0, z - 0.2))
            m.add(between(q + ux * 0.95, q - ux * 0.05 - Vector((0, 0, 0.9)), 0.06, 0.08), "PAINT", share="brk")
    zt = zb + 2.40
    e = C + 0.42
    m.add(G.solid([(CX - e, CY - e, zt), (CX + e, CY - e, zt), (CX + e, CY + e, zt), (CX - e, CY + e, zt), (CX - e, CY - e, zt + 0.10), (CX + e, CY - e, zt + 0.10), (CX + e, CY + e, zt + 0.10), (CX - e, CY + e, zt + 0.10),
                   (CX - 0.5, CY - 0.5, zt + 0.80), (CX + 0.5, CY - 0.5, zt + 0.80), (CX + 0.5, CY + 0.5, zt + 0.80), (CX - 0.5, CY + 0.5, zt + 0.80)],
                  [(0, 1, 2, 3), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 9, 8), (5, 6, 10, 9), (6, 7, 11, 10), (7, 4, 8, 11), (8, 9, 10, 11)]), "TAR", grain=(1, 0, 0))
    for k in range(4):                                                                       # battens on the hips and patches of tin
        a, b = ((-1, -1), (1, -1), (1, 1), (-1, 1))[k]
        m.add(between((CX + a * e, CY + b * e, zt + 0.12), (CX + a * 0.5, CY + b * 0.5, zt + 0.82), 0.07, 0.035), "GALV")
    m.add(slab((CX - 1.25, CY + 0.35, zt + 0.505), (0.85, 0.95, 0.02), pitch=24.4), "GALV")
    m.add(slab((CX + 0.3, CY + 1.4, zt + 0.40), (0.9, 0.8, 0.02), roll=-24.4), "RUST")
    m.add(lathe([(0.30, 0), (0.30, 0.25), (0.42, 0.30), (0.10, 0.52), (0, 0.52)], 10, xf((CX, CY, zt + 0.78))), "GALV", grain=(0, 0, 1))
    m.add(rod((CX + 0.3, CY + 0.3, zt + 0.7), (CX + 0.3, CY + 0.3, zt + 3.0), 0.03, 0.012, 6), "GALV")
    for k in range(3):                                                                       # cups of the wind gauge
        a = 2.09 * k
        p = Vector((CX - 0.35, CY - 0.35, zt + 1.75))
        q = p + Vector((0.26 * math.cos(a), 0.26 * math.sin(a), 0))
        m.add(rod(p, q, 0.010, 0.010, 4), "BARE")
        m.add(lathe([(0.07, 0), (0.05, 0.05), (0, 0.07)], 8, aim(q, q + Vector((-math.sin(a), math.cos(a), 0)))), "BARE", share="cup")
    m.add(rod((CX - 0.35, CY - 0.35, zt + 0.75), (CX - 0.35, CY - 0.35, zt + 1.76), 0.016, 0.014, 5), "GALV")
    # big binoculars on the gallery, south-west corner, they look at the hill in the north-west
    p = Vector((CX - 2.28, CY - 2.25, z))
    m.add(lathe([(0.24, 0), (0.22, 0.05), (0.09, 0.10), (0.075, 1.05), (0.14, 1.12), (0.14, 1.18), (0, 1.18)], 12, xf(p)), "PAINT", grain=(0, 0, 1))
    d = Vector((0.80, -0.58, 0.02)).normalized()
    s = Vector((-d.y, d.x, 0)).normalized()
    c = p + Vector((0, 0, 1.32))
    m.add(slab(c, (0.34, 0.60, 0.16), yaw=math.degrees(math.atan2(d.y, d.x)), bev=0.02), "PAINT")
    for q in (-0.21, 0.21):
        b = c + s * q
        m.add(lathe([(0.055, 0), (0.075, 0.10), (0.095, 0.35), (0.135, 0.75), (0.150, 0.98), (0.150, 1.04), (0.135, 1.04), (0.135, 0.98), (0, 0.98)], 14, aim(b - d * 0.42, b)), "PAINT2", share="tubus", grain=tuple(d))
        m.add(lathe([(0.132, 0.985), (0.09, 1.0), (0, 1.008)], 12, aim(b - d * 0.42, b)), "GLASS", share="lens")
        m.add(rod(b - d * 0.42, b - d * 0.55, 0.045, 0.055, 10), "RUBBER", share="eye")
    m.add(lathe([(0.16, 0), (0.16, 0.02), (0.145, 0.02), (0.145, 0)], 14, aim(c - d * 0.12 - Vector((0, 0, 0.1)) + s * 0.34, c - d * 0.12 - Vector((0, 0, 0.1)) + s), ring=True), "BARE")
    hut(m)
    for k in range(4):
        q = corner(k, 0)
        m.hull((q.x - 0.45, q.y - 0.45, -0.4), (q.x + 0.45, q.y + 0.45, 0.45))
        a = corner(k, 8)
        m.hull((min(q.x, a.x) - 0.15, min(q.y, a.y) - 0.15, 0.3), (max(q.x, a.x) + 0.15, max(q.y, a.y) + 0.15, 8))
        b = corner(k, 15.2)
        m.hull((min(b.x, a.x) - 0.15, min(b.y, a.y) - 0.15, 8), (max(b.x, a.x) + 0.15, max(b.y, a.y) + 0.15, 15.2))
    m.hull((CX - H, CY - H, 15.2), (CX + H, CY + H, 15.5))
    m.hull((CX - 1.85, CY - 1.85, 15.5), (CX + 1.85, CY + 1.85, 18.4))
    m.hull((-1.85, -0.55, -0.3), (-1.65, 4.25, 2.6))
    m.hull((-4.3, 4.1, -0.3), (-1.65, 4.3, 2.4))
    m.hull((-4.3, -0.6, -0.3), (-3.2, -0.45, 1.6))
    m.nav_box(CX, CY, 3.2, 3.2)
    m.nav_box(-2.55, 1.85, 0.95, 2.5)
    m.sockets.update(entrance_1=(-5.4, 0.8, 0), entrance_2=(-5.3, 2.8, 0), Lamp=(-2.6, 1.9, 2.35), Cabin=(CX, CY, zb + 1.7), Reveal=(CX, CY, 17.0))
    return m


def hut(m):
    """Boards and tin, 2.7 x 4.8 m. The front is open and the roof over it has lost its sheets, so that the wall can be read."""
    r = random.Random(310)
    x0, x1, y0, y1 = -4.3, -1.72, -0.55, 4.25
    for k in range(13):
        m.add(slab((x0 + 0.10 + 0.2 * k, (y0 + y1) / 2, 0.06), (0.19, y1 - y0, 0.05), yaw=r.uniform(-0.3, 0.3)), "TIMBER", grain=(0, 1, 0), arg=r.random())
    for k in range(14):                                                                      # back wall, upright boards
        y = y0 + 0.17 + 0.343 * k
        m.add(slab((x1, y, 1.32), (0.035, 0.335, 2.55), roll=r.uniform(-0.5, 0.5)), "TIMBER", grain=(0, 0, 1), arg=r.random())
    for k in range(7):                                                                       # side walls, the west one is half gone
        x = x0 + 0.2 + 0.37 * k
        m.add(slab((x, y1, 1.24 - 0.02 * (6 - k)), (0.36, 0.035, 2.4 - 0.04 * (6 - k))), "TIMBER", grain=(0, 0, 1), arg=r.random())
        h = (0.75, 0.9, 0.7, 1.7, 2.35, 2.4, 2.45)[k]
        m.add(slab((x, y0, h / 2 + 0.05), (0.36, 0.035, h)), "TIMBER", grain=(0, 0, 1), arg=r.random())
    for y in (y0, 1.85, y1):
        for x in (x0 + 0.05, x1 - 0.06):
            m.add(slab((x, y, 1.25), (0.10, 0.10, 2.5 if x > -3 else 2.36), bev=0.01), "TIMBER", grain=(0, 0, 1))
        m.add(between((x0 - 0.25, y, 2.36), (x1 + 0.15, y, 2.66), 0.07, 0.12), "TIMBER")
    for x, z in ((x0 + 0.05, 2.46), (-3.0, 2.60), (x1 - 0.1, 2.74)):
        m.add(between((x, y0 - 0.2, z), (x, y1 + 0.2, z), 0.07, 0.07), "TIMBER")
    for k in range(5):                                                                       # the row of sheets that is left, one hangs
        y = y0 + 0.35 + 1.0 * k
        L = (0.62, 0.70, 0.58, 0.66, 1.75)[k]
        q = Vector((x1 + 0.22, y, 2.82))

        def f(u, v, q=q, L=L):
            return (q.x - v * L, q.y + (u - 0.5) * 0.98, q.z - v * L * 0.116 + 0.014 * math.sin(u * 0.98 / 0.076 * 2 * math.pi))
        m.add(G.sheet(f, 26, 1, 0.004), "GALV" if k != 2 else "RUST", grain=(1, 0, 0))
    m.add(G.sheet(lambda u, v: (-4.55 + 0.35 * v, 0.1 + 0.95 * u, 2.25 - 1.55 * v + 0.014 * math.sin(u * 0.95 / 0.076 * 2 * math.pi)), 26, 1, 0.004), "GALV", grain=(0, 0, 1))
    # the wall: cork board, twelve years, his map, threads from picture to picture
    face = x1 - 0.03
    m.add(slab((face - 0.012, 1.85, 1.52), (0.03, 4.44, 1.52), bev=0.006), "PHOTO", grain=(0, 1, 0), arg=12)
    for z in (0.75, 2.29):
        m.add(slab((face - 0.02, 1.85, z), (0.05, 4.54, 0.06), bev=0.006), "PLANKNEW", grain=(0, 1, 0))
    pins = []
    for k in range(12):
        y, z = -0.08 + 0.56 * (k % 6) + r.uniform(-0.02, 0.02), 1.90 - 0.68 * (k // 6) + r.uniform(-0.02, 0.02)
        m.add(slab((face - 0.034, y, z), (0.52, 0.008, 0.60), yaw=90, roll=0).__class__() if False else _facing(face - 0.034, y, z, 0.52, 0.60, r.uniform(-2.5, 2.5)), "PHOTO", grain=(0, 1, 0), arg=k)
        pins.append(Vector((face - 0.05, y + r.uniform(-0.05, 0.05), z - 0.02)))
        m.add(lathe([(0.013, 0), (0.013, 0.012), (0, 0.02)], 6, aim((face - 0.04, y, z + 0.27), (face - 1, y, z + 0.27))), "BRASS", share="pin")
    m.add(_facing(face - 0.034, 3.62, 1.62, 0.92, 0.70, -1.5), "PHOTO", grain=(0, 1, 0), arg=13)
    m.add(_facing(face - 0.034, 3.62, 1.02, 0.44, 0.36, 3), "PAPER", grain=(0, 1, 0))
    for k in range(11):
        m.add(tube([pins[k], pins[k + 1]], 0.005, 3), "RUST")
    m.add(tube([pins[11], Vector((face - 0.05, 3.62, 1.60))], 0.005, 3), "RUST")
    # bench under it: receivers, dials, telephone, a stool, a stove
    m.add(slab((-2.12, 1.5, 0.66), (0.60, 3.2, 0.05), bev=0.006), "TIMBER", grain=(0, 1, 0))
    for y in (0.0, 1.5, 3.0):
        m.add(slab((-2.12, y, 0.36), (0.52, 0.06, 0.58)), "TIMBER", grain=(0, 0, 1))
    for y, w, h in ((0.3, 0.62, 0.36), (1.05, 0.5, 0.30), (2.6, 0.7, 0.34)):
        m.add(slab((-2.05, y, 0.69 + h / 2), (0.36, w, h), bev=0.02), "PAINT", grain=(0, 1, 0))
        for i in range(2 if w > 0.55 else 1):
            q = Vector((-2.24, y + (i - 0.5) * 0.30 if w > 0.55 else y, 0.69 + h * 0.58))
            m.add(_facing(q.x - 0.006, q.y, q.z, 0.19, 0.19, 0), "DIAL", grain=(0, 1, 0), arg=(i + int(y * 2)) % 4)
        m.add(slab((-2.0, y, 0.70 + h), (0.24, w * 0.5, 0.02)), "RUST")
    m.add(slab((-2.2, 1.85, 0.76), (0.24, 0.20, 0.16), bev=0.03), "RUBBER")
    m.add(tube([(-2.2, 1.74, 0.86), (-2.2, 1.85, 0.90), (-2.2, 1.96, 0.86)], 0.028, 6), "RUBBER")
    m.add(slab((-3.0, 1.2, 0.50), (0.36, 0.36, 0.04), yaw=16, bev=0.006), "TIMBER")
    for a, b in ((-1, -1), (-1, 1), (1, -1), (1, 1)):
        m.add(slab((-3.0 + 0.13 * a, 1.2 + 0.13 * b, 0.28), (0.04, 0.04, 0.42)), "TIMBER", grain=(0, 0, 1), share="stool")
    m.add(lathe([(0.20, 0), (0.22, 0.05), (0.22, 0.62), (0.17, 0.70), (0, 0.70)], 12, xf((-3.75, 3.75, 0.09))), "RUST", grain=(0, 0, 1))
    m.add(tube([(-3.75, 3.75, 0.75), (-3.75, 3.75, 2.2), (-3.75, 4.05, 2.35), (-3.75, 4.45, 2.4), (-3.75, 4.45, 3.4)], 0.065, 8), "GALV")
    for k in range(6):                                                                       # the lamp's cable up the tower
        pass
    m.add(tube([(-2.6, 1.9, 2.55), (-1.8, 1.6, 2.8), (-1.4, 1.0, 3.2), (-1.0, 0.95, 8.0), (-0.7, 0.55, 15.2)], 0.018, 5), "RUBBER")
    m.add(lathe([(0.04, 0.14), (0.24, 0.0), (0.23, -0.01), (0.03, 0.12)], 14, xf((-2.6, 1.9, 2.36)), ring=True), "GALV")
    m.add(rod((-2.6, 1.9, 2.45), (-2.6, 1.9, 2.60), 0.012, 0.012, 5), "RUBBER")


def _facing(x, y, z, w, h, turn):
    """Thin board that looks to -X, w along +Y."""
    a = math.radians(turn)
    bm = box((-0.004, -w / 2, -h / 2), (0.004, w / 2, h / 2))
    for v in bm.verts:
        q = v.co
        v.co = Vector((x + q.x, y + q.y * math.cos(a) - q.z * math.sin(a), z + q.y * math.sin(a) + q.z * math.cos(a)))
    return bm


def state0():
    m = Module("PostShield", 1.2, 320)
    b = _facing(-4.52, 3.55, 1.30, 1.15, 0.69, -2)
    m.add(b, "SIGN", grain=(0, 1, 0), arg=6)
    for y in (3.1, 4.0):
        m.add(slab((-4.46, y, 0.80), (0.07, 0.07, 1.7)), "TIMBER", grain=(0, 0, 1))
    bags(m, (-4.6, -1.0, 0), (-4.6, 0.0, 0), 3, 321, "pb")
    bags(m, (-4.2, -1.3, 0), (-2.4, -1.3, 0), 4, 322, "pb")
    crate(m, (-3.0, 4.75, 0), 8, (0.9, 0.5, 0.4), "pc")
    crate(m, (-2.0, 4.8, 0), -6, (0.9, 0.5, 0.4), "pc")
    # his net from the gallery down one side
    for k in range(5):
        L, W = (1.9, 1.1, 2.4, 1.5, 0.8)[k], (1.15, 0.8, 1.3, 1.0, 0.7)[k]
        q = Vector((CX - 2.78, CY - 2.1 + 1.02 * k, 15.4))
        m.add(G.sheet(lambda u, v, q=q, L=L, W=W, k=k: q + Vector((-0.06 + 0.10 * math.sin(6 * u + 2 * v + k) * v, (u - 0.5) * W, -v * L * (1 - 0.28 * abs(math.sin(5 * u + k * 1.7))))), 7, 5, 0.012), "CANVAS", grain=(0, 0, 1), arg=0.2 * k)
    return m


def state1():
    m = Module("PostOurs", 1.2, 330)
    m.add(lathe([(0, -0.06), (0.08, -0.03), (0.09, 0.02), (0.05, 0.08), (0, 0.09)], 10, xf((-2.6, 1.9, 2.40))), "LAMP")
    zb = 15.45
    m.add(lathe([(0, -0.05), (0.08, -0.02), (0.08, 0.04), (0, 0.08)], 10, xf((CX, CY, zb + 2.0))), "LAMP")
    for i in range(4):                                                                       # warm panes, seen from outside
        a = math.radians(90 * i)
        ux, uy = Vector((math.cos(a), math.sin(a), 0)), Vector((-math.sin(a), math.cos(a), 0))
        for e in ((1, 2, 3), (0, 1, 3), (2,), (1, 2, 4))[i]:
            for z, h, d in ((1.30, 0.54, 0.90), (1.93, 0.52, 0.95)):
                p = Vector((CX, CY, zb + z)) + ux * 1.758 + uy * (-1.75 + 3.5 * (e + 0.5) / 5)
                m.add(slab(p, (0.008, 0.58, h), yaw=90 * i), "PANE", grain=tuple(uy), arg=d)
    m.add(slab((-4.7, 3.7, 0.05), (1.15, 0.69, 0.03), yaw=64, roll=4), "SIGN", grain=(math.cos(math.radians(64)), math.sin(math.radians(64)), 0), arg=6)
    for k in range(2):
        m.add(slab((-3.4 - 0.24 * k, 4.7, 0.24), (0.17, 0.35, 0.47), yaw=5 * k, bev=0.035), "PAINT2", grain=(0, 0, 1))
    crate(m, (-2.3, 4.75, 0), 4, (0.9, 0.5, 0.4), "oc", "PLANKNEW")
    bags(m, (-4.2, -1.3, 0), (-2.4, -1.3, 0), 3, 332, "ob")
    # signal lamp of ours on the gallery
    p = Vector((CX - 2.3, CY + 1.9, 15.45))
    m.add(rod(p, p + Vector((0, 0, 1.1)), 0.03, 0.03, 6), "PAINT2")
    m.add(lathe([(0, -0.16), (0.12, -0.14), (0.17, 0.04), (0.17, 0.08), (0.15, 0.08), (0.15, 0.05), (0, 0.05)], 14, aim(p + Vector((0, 0, 1.25)), p + Vector((-1, -0.2, 1.1)))), "PAINT2")
    m.add(lathe([(0.145, 0.055), (0.08, 0.07), (0, 0.075)], 12, aim(p + Vector((0, 0, 1.25)), p + Vector((-1, -0.2, 1.1)))), "LAMP")
    return m


def modules():
    return [body(), state0(), state1()]
