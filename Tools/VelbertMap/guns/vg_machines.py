"""Machines of the night: sound locator, searchlight, generator truck, limber (atlas Machines). Front = +X."""
import math
import random

from mathutils import Vector

import vg_geo as G
from vg_geo import Module, aim, between, blob, box, lathe, plate, prism, rod, slab, tube, xf


def wheel(m, at, R, w, key, side=1, tag="PAINT", rubber=True):
    """Tyre, rim, hub with nuts; axis = Y."""
    p = Vector(at)
    M = aim(p - Vector((0, side * w / 2, 0)), p + Vector((0, side * 5, 0)))
    m.add(lathe([(R * 0.62, 0.0), (R * 0.93, 0.0), (R, w * 0.18), (R, w * 0.82), (R * 0.93, w), (R * 0.62, w)], 20, M, ring=True), "RUBBER" if rubber else "RUST", share=key + "t", grain=(0, 1, 0))
    m.add(lathe([(R * 0.64, w * 0.25), (R * 0.64, w * 0.80), (R * 0.58, w * 0.80), (R * 0.50, w * 0.55), (R * 0.24, w * 0.62), (R * 0.20, w * 0.95), (0, w * 0.95)], 16, M), tag, share=key + "r", grain=(0, 1, 0), arg=0.2)
    for k in range(6):
        a = k * math.pi / 3
        q = M @ Vector((R * 0.34 * math.cos(a), R * 0.34 * math.sin(a), w * 0.60))
        m.add(lathe([(0.022, 0), (0.018, 0.03), (0, 0.03)], 6, aim(q, q + Vector((0, side, 0)))), "RUST", share="nut")


def trailer(m, L, W, z, R, key):
    """Four-wheeled frame with outriggers and drawbar."""
    for s in (-1, 1):
        m.add(slab((0, s * W * 0.32, z), (L, 0.10, 0.16), bev=0.01), "PAINT")
        for e in (-1, 1):
            wheel(m, (e * L * 0.36, s * (W / 2 + 0.02), R), R, 0.20, key, s)
    for e in (-1, 1):
        m.add(rod((e * L * 0.36, -W / 2, R), (e * L * 0.36, W / 2, R), 0.05, 0.05, 8), "RUST")
        m.add(slab((e * L * 0.36, 0, z - 0.12), (0.14, W * 0.8, 0.12), bev=0.01), "PAINT")
        for s in (-1, 1):                                                                    # outriggers with their plates
            p0, p1 = Vector((e * L * 0.18, s * W * 0.3, z)), Vector((e * L * 0.30, s * (W * 0.5 + 0.75), 0.25))
            m.add(between(p0, p1, 0.09, 0.12, bev=0.008), "PAINT")
            m.add(rod(p1 - Vector((0, 0, 0.22)), p1 + Vector((0, 0, 0.35)), 0.028, 0.028, 8), "BARE")
            m.add(lathe([(0.20, 0), (0.18, 0.04), (0.05, 0.07), (0, 0.07)], 12, xf((p1.x, p1.y, 0.0))), "RUST", share=key + "foot")
    for s in (-1, 1):
        m.add(between((L * 0.45, s * 0.35, z - 0.08), (L * 0.45 + 1.35, 0.03 * s, 0.32), 0.07, 0.09), "PAINT")
    m.add(lathe([(0.07, -0.015), (0.10, -0.015), (0.10, 0.015), (0.07, 0.015)], 12, xf((L * 0.45 + 1.45, 0, 0.32)), ring=True), "BARE")


def locator_base():
    m = Module("LocatorBase", 1.0, 400)
    trailer(m, 3.0, 1.7, 0.72, 0.42, "lw")
    m.add(slab((0, 0, 0.83), (2.6, 1.7, 0.05), bev=0.006), "TIMBER", grain=(1, 0, 0))
    for k in range(9):
        m.add(slab((-1.2 + 0.3 * k, 0, 0.865), (0.27, 1.72, 0.03)), "TIMBER", grain=(0, 1, 0), arg=k / 9)
    m.add(lathe([(0.52, 0.0), (0.52, 0.10), (0.36, 0.14), (0.20, 0.55), (0.20, 1.02), (0, 1.02)], 16, xf((0, 0, 0.88))), "PAINT", grain=(0, 0, 1))
    m.bolts([(0.45 * math.cos(a), 0.45 * math.sin(a), 0.98) for a in [k * math.pi / 4 for k in range(8)]], (0, 0, 1), 0.026, 0.03, "RUST")
    m.add(slab((-1.0, 0.5, 1.06), (0.42, 0.5, 0.36), bev=0.02), "PAINT2")
    m.add(slab((-1.0, -0.5, 1.12), (0.36, 0.36, 0.05)), "TIMBER")
    m.nav_box(0, 0, 1.75, 1.2)
    m.hull((-1.6, -0.95, 0), (1.6, 0.95, 1.0))
    m.sockets["Turn"] = (0, 0, 1.90)
    return m


def horns():
    """Four horns on their cross, pivot on the turning axis; they look along +X, 25 degrees up."""
    m = Module("LocatorHorns", 1.15, 405)
    m.ground = False
    m.add(lathe([(0.24, -0.02), (0.24, 0.08), (0.14, 0.12), (0.12, 0.45), (0, 0.45)], 14, xf((0, 0, 0))), "PAINT", grain=(0, 0, 1))
    c = Vector((0, 0, 0.75))
    e = math.radians(25)
    d, u = Vector((math.cos(e), 0, math.sin(e))), Vector((-math.sin(e), 0, math.cos(e)))
    y = Vector((0, 1, 0))
    m.add(between(c - y * 1.35, c + y * 1.35, 0.11, 0.13, bev=0.01), "PAINT")
    m.add(between(c - u * 1.0, c + u * 1.15, 0.10, 0.12, bev=0.01), "PAINT")
    m.add(between((0, 0, 0.35), c, 0.16, 0.20), "PAINT")
    prof = [(0.05, 0.0), (0.07, 0.35), (0.12, 0.75), (0.21, 1.10), (0.36, 1.42), (0.56, 1.64), (0.70, 1.72), (0.72, 1.74), (0.69, 1.745), (0.54, 1.66), (0.34, 1.44), (0.19, 1.12), (0.10, 0.77), (0.04, 0.40), (0.0, 0.40)]
    for i, q in enumerate((c - y * 1.25, c + y * 1.25, c + u * 1.10, c - u * 0.85)):
        s = 1.0 if i < 2 else 0.86
        M = aim(q - d * 0.75, q)
        m.add(lathe([(r * s, z * s) for r, z in prof], 20, M), "PAINT" if i != 2 else "PAINT2", grain=tuple(d), arg=0.05 * i)
        for z in (0.75, 1.42):
            r = dict(prof[:7]).get(None, 0.12 if z < 1 else 0.36) * s
            m.add(lathe([(r, z * s - 0.02), (r + 0.022, z * s - 0.02), (r + 0.022, z * s + 0.02), (r, z * s + 0.02)], 20, M, ring=True), "RUST")
        m.add(tube([q - d * 0.75, q - d * 0.95, c - d * 0.9 + (q - c) * 0.35, c - d * 0.75 + Vector((0, 0.2 * (-1) ** i, -0.35))], 0.028, 6), "RUBBER")
    m.add(slab(c - d * 0.75 - Vector((0, 0, 0.42)), (0.24, 0.62, 0.30), bev=0.03), "PAINT")
    for s in (-1, 1):
        m.add(lathe([(0.17, 0), (0.17, 0.025), (0.15, 0.025), (0.15, 0)], 14, aim(c - d * 0.75 + Vector((0, 0.32 * s, -0.42)), c - d * 0.75 + Vector((0, s, -0.42))), ring=True), "BARE")
        m.add(slab((-0.95, 0.42 * s, -0.10), (0.36, 0.34, 0.05), bev=0.01), "TIMBER")
        m.add(between((-0.1, 0.1 * s, 0.0), (-0.95, 0.42 * s, -0.14), 0.05, 0.07), "PAINT")
        m.add(slab((-1.12, 0.42 * s, 0.12), (0.04, 0.32, 0.30), pitch=10), "TIMBER")
    return m


def light_base():
    m = Module("SearchlightBase", 1.0, 410)
    trailer(m, 2.8, 1.7, 0.66, 0.40, "sw")
    m.add(plate([(-1.35, -0.7), (1.35, -0.7), (1.35, 0.7), (-1.35, 0.7)], 0.75, 0.79), "PAINT", grain=(1, 0, 0), arg=0.3)
    m.add(lathe([(0.62, 0), (0.62, 0.12), (0.50, 0.18), (0.50, 0.30), (0, 0.30)], 18, xf((0, 0, 0.79))), "PAINT", grain=(0, 0, 1))
    m.bolts([(0.56 * math.cos(k * math.pi / 6), 0.56 * math.sin(k * math.pi / 6), 0.91) for k in range(12)], (0, 0, 1), 0.024, 0.025, "RUST")
    m.add(slab((-1.05, 0.42, 1.0), (0.45, 0.45, 0.42), bev=0.02), "PAINT")
    m.add(tube([(-1.05, 0.62, 0.95), (-1.06, 0.86, 0.80), (-1.12, 1.04, 0.35), (-1.25, 1.22, 0.07), (-1.55, 1.40, 0.03), (-1.95, 1.42, 0.03), (-2.3, 1.28, 0.03), (-2.6, 1.05, 0.03)], 0.035, 6), "RUBBER")
    m.nav_box(0, 0, 1.6, 1.2)
    m.hull((-1.5, -0.95, 0), (1.5, 0.95, 1.05))
    m.sockets["Turn"] = (0, 0, 1.09)
    return m


def light_yoke():
    m = Module("SearchlightYoke", 1.0, 412)
    m.add(lathe([(0.48, 0), (0.48, 0.06), (0, 0.10)], 18), "PAINT", grain=(0, 0, 1))
    for s in (-1, 1):
        m.add(prism([(-0.36, 0.04), (0.36, 0.04), (0.10, 1.18), (-0.10, 1.18)], s * 0.90 - 0.035, s * 0.90 + 0.035), "PAINT", grain=(0, 0, 1))
        m.add(between((0, 0, 0.09), (0, s * 0.93, 0.09), 0.5, 0.10), "PAINT")
        m.add(lathe([(0.10, 0), (0.10, 0.12), (0.06, 0.14), (0, 0.14)], 12, aim((0, s * 0.90, 1.12), (0, s * 3, 1.12))), "BARE")
        m.bolts([(-0.2 + 0.1 * k, s * 0.937, 0.25) for k in range(5)], (0, s, 0), 0.018, 0.012, "PAINT")
    m.add(lathe([(0.19, 0), (0.19, 0.03), (0.165, 0.03), (0.165, 0)], 14, aim((-0.15, 1.05, 0.75), (-0.15, 3, 0.75)), ring=True), "BARE")
    m.sockets["Pitch"] = (0, 0, 1.12)
    return m


def light_head():
    """Drum of 150 cm; pivot on the trunnions, the beam leaves along +X."""
    m = Module("SearchlightHead", 1.1, 414)
    m.ground = False
    M = aim((-0.62, 0, 0), (3, 0, 0))
    m.add(lathe([(0, 0.0), (0.34, 0.02), (0.62, 0.14), (0.76, 0.34), (0.79, 0.50), (0.79, 1.18), (0.83, 1.18), (0.83, 1.26), (0.76, 1.26), (0.76, 1.10), (0, 1.10)], 24, M), "PAINT", grain=(1, 0, 0))
    m.add(lathe([(0.755, 1.112), (0.40, 1.135), (0, 1.145)], 24, M), "LAMP", grain=(1, 0, 0))
    for k in range(-4, 5):                                                                   # shutter blades, open
        y = 0.165 * k
        h = math.sqrt(max(0.0, 0.76 ** 2 - y * y))
        m.add(slab((0.62, y, 0), (0.09, 0.008, 2 * h)), "PAINT", grain=(0, 0, 1))
    m.add(slab((-0.05, 0, 0.86), (0.55, 0.30, 0.18), bev=0.02), "PAINT")
    for k in range(4):
        m.add(slab((-0.25 + 0.13 * k, 0, 0.97), (0.05, 0.34, 0.03)), "RUST", share="vent")
    m.add(slab((-0.1, 0, -0.84), (0.7, 0.26, 0.16), bev=0.02), "PAINT")
    for z in (0.52, 1.14):
        m.add(lathe([(0.79, z - 0.025), (0.812, z - 0.025), (0.812, z + 0.025), (0.79, z + 0.025)], 24, M, ring=True), "RUST")
    m.bolts([M @ Vector((0.835 * math.cos(k * math.pi / 8), 0.835 * math.sin(k * math.pi / 8), 1.22)) for k in range(0)], (0, 0, 1), 0.02, 0.012, "PAINT")
    m.sockets["Beam"] = (0.6, 0, 0)
    return m


def truck():
    """Lorry of the Soviet type of 1941 with a generator in its box; its louvres stand open."""
    m = Module("GeneratorTruck", 1.0, 420)
    for s in (-1, 1):
        m.add(slab((-0.3, 0.38 * s, 0.78), (5.6, 0.09, 0.18), bev=0.01), "PAINT")
    R = 0.45
    for s in (-1, 1):
        wheel(m, (1.95, 0.78 * s, R), R, 0.20, "tf", s)
        wheel(m, (-1.55, 0.72 * s, R), R, 0.22, "tr", s)
        wheel(m, (-1.55, 0.98 * s, R), R, 0.22, "tr", s)
        a0 = G.sheet(lambda u, v, s=s: (1.95 + 0.62 * math.cos(math.pi * (1.06 - 1.12 * u)), s * (0.64 + 0.30 * v), 0.52 + 0.56 * math.sin(math.pi * (1.06 - 1.12 * u)) + 0.03 * math.sin(math.pi * v)), 10, 2, 0.012)
        m.add(a0, "PAINT", grain=(1, 0, 0), arg=0.2)
        m.add(slab((0.85, 0.82 * s, 0.50), (1.15, 0.28, 0.04), bev=0.006), "TIMBER")
        m.add(slab((-1.55, 0.86 * s, 1.0), (1.25, 0.52, 0.03)), "PAINT", arg=0.2)
    for x in (1.95, -1.55):
        m.add(rod((x, -0.75, R), (x, 0.75, R), 0.055, 0.055, 8), "RUST")
        for s in (-1, 1):
            m.add(tube([(x - 0.6, 0.45 * s, 0.70), (x, 0.45 * s, 0.56), (x + 0.6, 0.45 * s, 0.70)], [0.02, 0.05, 0.02], 6), "RUST", share="leaf")
    # bonnet, radiator, lamps, bumper
    m.add(G.bevel(prism([(1.35, 0.88), (2.55, 0.88), (2.55, 1.42), (2.45, 1.52), (1.35, 1.62)], -0.40, 0.40), 0.05, 2), "PAINT", grain=(1, 0, 0))
    m.add(slab((2.58, 0, 1.16), (0.07, 0.68, 0.72), bev=0.02), "PAINT")
    for k in range(9):
        m.add(slab((2.625, -0.27 + 0.0675 * k, 1.14), (0.02, 0.02, 0.58)), "BARE", share="grill", grain=(0, 0, 1))
    for s in (-1, 1):
        for k in range(6):
            m.add(slab((1.62 + 0.13 * k, 0.405 * s, 1.18), (0.05, 0.03, 0.30), roll=0), "RUST" if k == 2 else "PAINT", share="louv%d" % (k == 2), grain=(0, 0, 1))
        m.add(lathe([(0, -0.12), (0.09, -0.08), (0.12, 0.02), (0.12, 0.05), (0, 0.045)], 12, aim((2.52, 0.60 * s, 1.18), (9, 0.60 * s, 1.18))), "PAINT")
        m.add(slab((2.585, 0.60 * s, 1.205), (0.02, 0.24, 0.15)), "RUBBER")                  # blackout caps
        m.add(slab((2.60, 0.60 * s, 1.18), (0.012, 0.13, 0.03)), "GLASS")
    m.add(slab((2.78, 0, 0.66), (0.07, 1.75, 0.14), bev=0.012), "RUST", grain=(0, 1, 0))
    for s in (-1, 1):                                                                        # horns of the frame carry the bumper
        m.add(between((2.4, 0.38 * s, 0.76), (2.80, 0.42 * s, 0.66), 0.08, 0.13), "RUST")
        m.add(lathe([(0.03, -0.01), (0.05, -0.01), (0.05, 0.01), (0.03, 0.01)], 10, xf((2.86, 0.42 * s, 0.66)), ring=True), "BARE")
    # cab of boards and tin
    m.add(G.bevel(prism([(0.25, 0.86), (1.38, 0.86), (1.38, 1.55), (1.22, 2.18), (0.25, 2.18)], -0.80, 0.80), 0.03), "PAINT", grain=(0, 0, 1), arg=0.1)
    m.add(slab((0.70, 0, 2.21), (1.25, 1.72, 0.06), bev=0.02), "TAR", grain=(1, 0, 0))
    for y in (-0.38, 0.38):
        m.add(slab((1.312, y, 1.86), (0.02, 0.62, 0.48), pitch=-14.3), "GLASS", grain=(0, 1, 0))
    for s in (-1, 1):
        m.add(slab((0.72, 0.807 * s, 1.84), (0.62, 0.016, 0.42)), "GLASS")
        m.add(slab((0.72, 0.805 * s, 1.22), (0.86, 0.02, 0.60)), "PAINT", arg=0.2)
        m.add(slab((0.42, 0.825 * s, 1.42), (0.12, 0.03, 0.03)), "BARE")
    # box body: boards in a steel frame, roof with exhaust and cooler, side flaps up
    m.add(G.bevel(box((-3.0, -1.0, 1.0), (0.10, 1.0, 2.62)), 0.02), "PAINT", grain=(1, 0, 0), arg=0.05)
    for s in (-1, 1):
        for x in (-2.97, -2.0, -0.95, 0.07):
            m.add(slab((x, 1.01 * s, 1.81), (0.06, 0.04, 1.60)), "RUST" if x == -2.0 else "PAINT", grain=(0, 0, 1))
        for z in (1.03, 2.59):
            m.add(slab((-1.45, 1.01 * s, z), (3.1, 0.04, 0.06)), "PAINT", grain=(1, 0, 0))
        for k in range(8):
            m.add(slab((-1.48, 1.02 * s, 1.35 + 0.075 * k), (0.92, 0.05, 0.045), roll=-28 * s), "RUST" if k % 5 == 3 else "GALV", share="slat%d_%d" % (k % 5 == 3, s), grain=(1, 0, 0))
        m.add(slab((-1.48, (1.01 + 0.36) * s, 2.20), (0.98, 0.80, 0.025), roll=26 * s), "PAINT", arg=0.25)
        for x in (-1.9, -1.06):
            m.add(rod((x, 1.02 * s, 1.95), (x, 1.62 * s, 2.36), 0.010, 0.010, 4), "BARE")
    m.add(slab((-1.45, 0, 2.65), (3.25, 2.12, 0.06), bev=0.02), "GALV", grain=(0, 1, 0))
    m.add(slab((-2.2, 0, 2.76), (0.95, 1.05, 0.18), bev=0.02), "PAINT")
    for k in range(7):
        m.add(slab((-2.58 + 0.127 * k, 0, 2.865), (0.05, 0.95, 0.03), pitch=20), "RUST", share="top", grain=(0, 1, 0))
    m.add(tube([(-0.55, 0.55, 2.6), (-0.55, 0.55, 3.05), (-0.70, 0.62, 3.20), (-0.95, 0.70, 3.24)], 0.06, 8), "RUST")
    m.add(lathe([(0.14, 0), (0.14, 0.62)], 12, aim((-1.0, 0.2, 2.78), (-0.2, 0.2, 2.78))), "RUST")
    # rolled tarpaulin, drums of cable, ladder at the back
    m.add(tube([(-0.2, -0.85, 2.78), (-0.25, 0.0, 2.80), (-0.2, 0.85, 2.77)], 0.11, 8), "CANVAS")
    for s in (-1, 1):
        x = -3.32 + 0.0
        m.add(lathe([(0.36, 0), (0.36, 0.04)], 14, aim((x, -0.45 + s * 0.24, 1.55), (x, -0.45 + s * 5, 1.55))), "TIMBER")
        m.add(slab((-2.65, 0.55 * s, 0.62), (0.7, 0.35, 0.30), bev=0.02), "PAINT2")
    m.add(lathe([(0.25, 0), (0.25, 0.48)], 14, aim((-3.32, -0.69, 1.55), (-3.32, 5, 1.55))), "RUBBER")
    m.add(slab((-3.06, 0.45, 1.70), (0.04, 0.75, 1.30), bev=0.008), "PAINT", arg=0.2)
    for z in (0.55, 0.85):
        m.add(slab((-3.12, 0.45, z), (0.10, 0.55, 0.04)), "RUST")
    m.hull((-3.1, -1.05, 0.3), (0.2, 1.05, 2.75))
    m.hull((0.2, -0.9, 0.3), (1.4, 0.9, 2.2))
    m.hull((1.4, -0.9, 0.3), (2.8, 0.9, 1.6))
    m.nav_box(-0.2, 0, 3.1, 1.15)
    m.sockets["Exhaust"] = (-1.0, 0.72, 3.24)
    return m


def limber():
    m = Module("Limber", 1.0, 430)
    for s in (-1, 1):
        wheel(m, (0, 0.88 * s, 0.55), 0.55, 0.20, "lm", s)
        m.add(between((0.15, 0.40 * s, 0.62), (2.15, 0.04 * s, 0.50), 0.07, 0.10, bev=0.008), "PAINT")
    m.add(rod((0, -0.85, 0.55), (0, 0.85, 0.55), 0.06, 0.06, 8), "RUST")
    m.add(slab((0, 0, 0.72), (0.95, 1.30, 0.14), bev=0.012), "PAINT", grain=(0, 1, 0))
    m.add(lathe([(0.34, 0), (0.34, 0.06), (0.10, 0.10), (0.07, 0.36), (0, 0.40)], 16, xf((-0.12, 0, 0.79))), "BARE", grain=(0, 0, 1))
    m.add(lathe([(0.07, -0.02), (0.11, -0.02), (0.11, 0.02), (0.07, 0.02)], 12, xf((2.25, 0, 0.50)), ring=True), "BARE")
    m.add(slab((0.55, 0, 0.90), (0.42, 1.05, 0.28), bev=0.02), "PAINT2", grain=(0, 1, 0))
    m.add(tube([(0.9, 0.1, 0.80), (1.4, 0.2, 0.75), (1.9, 0.12, 0.66)], 0.05, 6), "CANVAS")
    m.add(rod((1.6, 0.0, 0.55), (1.6, 0.1, 0.0), 0.03, 0.03, 6), "RUST")
    m.nav_box(0.5, 0, 1.6, 1.0)
    m.hull((-0.6, -1.0, 0), (0.9, 1.0, 1.1))
    return m


def modules():
    return [locator_base(), horns(), light_base(), light_yoke(), light_head(), truck()]
