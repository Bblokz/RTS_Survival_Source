"""Modules of the gun places, the ammunition road, the wires, the signs and the bomb graveyard (atlas Works).

Walls: 2.4 m along X, the face looks to -Y (into the pad), the earth lies behind them at +Y. Things stand on z = 0.
"""
import math
import random

from mathutils import Vector

import vg_geo as G
from vg_bunker import bags, crate
from vg_geo import Module, aim, between, blob, box, lathe, rod, slab, tube, xf


def log(m, p0, p1, r, share=None, tag="BARK", seg=8, bend=0.0):
    p0, p1 = Vector(p0), Vector(p1)
    d = (p1 - p0).normalized()
    if bend or r > 0.12:
        mid = (p0 + p1) / 2 + Vector((0, 0, bend))
        q = [p0, p0.lerp(mid, 0.5), mid, mid.lerp(p1, 0.5), p1]
        bm = tube(q, [r, r * 0.99, r * 0.97, r * 0.95, r * 0.92], seg)
    else:
        bm = tube([p0, p1], [r, r * 0.93], seg)
    m.add(bm, tag, share=share, grain=d)


def log_wall(kind):
    """0, 1: sound; 2: burst inwards by a near hit."""
    m = Module("LogWall%d" % kind, 1.0, 20 + kind)
    r = random.Random(30 + kind)
    z, k = 0.10, 0
    while z < 1.38:
        q = r.uniform(0.095, 0.125)
        z += q
        a, b = -1.24 - r.uniform(0, 0.12), 1.24 + r.uniform(0, 0.12)
        if kind == 2 and z > 0.45:
            cut_ = r.uniform(-0.5, 0.6)
            log(m, (a, 0.14, z), (cut_, 0.14 - 0.3 * r.random(), z - r.uniform(0, 0.25)), q, None, "CHAR" if k % 3 else "BARK")
            if r.random() < 0.6:
                log(m, (cut_ + r.uniform(0.1, 0.5), 0.05, z - 0.1), (b, 0.14, z), q * 0.97, None, "BARK")
        else:
            flip = 1 if (k + kind) % 2 else -1
            log(m, (a * flip, 0.14 + r.uniform(-0.03, 0.03), z), (b * flip, 0.14 + r.uniform(-0.03, 0.03), z), q)
        z += q * 0.92
        k += 1
    for x in (-0.85, 0.05, 0.92):
        h = 1.62 + r.uniform(-0.12, 0.16)
        if kind == 2 and x > -0.5:
            log(m, (x, -0.02, -0.3), (x + 0.1, -0.32, 0.55 + 0.3 * r.random()), 0.085, None, "CHAR")
            continue
        log(m, (x, -0.06, -0.3), (x + r.uniform(-0.04, 0.04), -0.03, h), 0.085)
        m.add(tube([(x - 0.09, 0.02, h - 0.22), (x, -0.15, h - 0.2), (x + 0.09, 0.02, h - 0.18), (x + 0.02, 0.34, h - 0.36)], 0.008, 4), "RUST")
    if kind == 2:
        for i in range(5):
            log(m, (r.uniform(-1.2, 1), -r.uniform(0.3, 1.0), 0.08), (r.uniform(-1.0, 1.4), -r.uniform(0.2, 1.3), 0.08 + r.uniform(0, 0.25)), r.uniform(0.07, 0.11), None, ("CHAR", "BARK")[i % 2])
        clods(m, 10, (-1.2, 1.2), (-1.3, 0.3), 41)
    m.nav_box(0, 0.25, 1.25, 0.4)
    return m


def clods(m, n, xr, yr, seed, size=(0.10, 0.30)):
    r = random.Random(seed)
    for k in range(n):
        s = r.uniform(*size)
        m.add(blob((r.uniform(*xr), r.uniform(*yr), s * 0.25), (s, s * r.uniform(0.6, 1), s * r.uniform(0.4, 0.75)), seed * 3 + k, 0.5, 1, 1.4, r.uniform(0, 360)), "EARTH")


def sheet_wall(kind):
    """Corrugated iron held by old rails. 1: kicked in."""
    m = Module("SheetWall%d" % kind, 1.0, 50 + kind)
    r = random.Random(52 + kind)
    for k, (x0, w) in enumerate(((-1.24, 0.95), (-0.42, 0.92), (0.38, 0.92))):
        top, lean = 1.42 + r.uniform(-0.08, 0.10), r.uniform(0.0, 0.05)
        fold = 0.55 if kind == 1 and k == 1 else 0.0

        def f(u, v, x0=x0, w=w, top=top, lean=lean, fold=fold, k=k):
            z = -0.1 + v * (top + 0.1)
            y = 0.06 + 0.012 * k + 0.018 * math.sin(u * w / 0.076 * 2 * math.pi) + lean * v - fold * max(0, v - 0.45) ** 1.3 * (1.3 + 0.5 * u)
            return (x0 + u * w, y, z - fold * 0.55 * max(0, v - 0.45) ** 1.4)
        m.add(G.sheet(f, 36, 4 if fold else 1, 0.004), "GALV", grain=(0, 0, 1))
    for x in (-0.95, 0.0, 0.95):                                                             # rails
        h = 1.62 + r.uniform(-0.1, 0.15)
        t = 0.35 if kind == 1 and x == 0.0 else 0.0
        for (w, d, y) in ((0.12, 0.018, -0.005), (0.018, 0.11, -0.06), (0.065, 0.032, -0.125)):
            m.add(between((x, y, -0.3), (x + t * 0.4, y - t, h), w, d) if False else slab((x + t * 0.2, y - t * 0.5, h / 2 - 0.1), (w, d, h + 0.3), roll=math.degrees(math.atan2(t, h)), bev=0.004), "RUST", share="rail%d_%d" % (kind, int(w * 1000)) if t == 0 and False else None, grain=(0, 0, 1))
    m.add(between((-1.28, -0.02, 0.98), (1.28, -0.02, 1.02), 0.05, 0.14, bev=0.006), "TIMBER")
    if kind == 1:
        clods(m, 9, (-0.8, 0.8), (-1.2, 0.0), 57)
    m.nav_box(0, 0.25, 1.25, 0.4)
    return m


def sleeper_wall(kind):
    """Railway sleepers laid on edge between posts, tarred, with the plates of the rails still on them."""
    m = Module("SleeperWall%d" % kind, 1.0, 60 + kind)
    r = random.Random(61 + kind)
    for k in range(5 if kind == 0 else 4):
        z = 0.14 + 0.265 * k
        a = r.uniform(-0.1, 0.1)
        m.add(slab((a, 0.13 + r.uniform(-0.02, 0.02), z), (2.5, 0.16, 0.255), roll=r.uniform(-2, 2), bev=0.016), "CHAR" if k % 2 == 0 else "TIMBER", grain=(1, 0, 0), arg=0.2)
        if (k + kind) % 2:
            for s in (-1, 1):
                m.add(slab((a + 0.72 * s, 0.035, z), (0.36, 0.03, 0.17), bev=0.006), "RUST", share="tie%d" % kind)
                m.bolts([(a + 0.72 * s + e, 0.018, z + f) for e, f in ((-0.13, -0.05), (0.13, 0.05))], (0, -1, 0), 0.022, 0.03, "RUST")
    for x in (-0.8, 0.8):
        m.add(slab((x, -0.03, 0.70), (0.16, 0.14, 2.0), yaw=r.uniform(-6, 6), bev=0.014), "TIMBER", grain=(0, 0, 1))
    if kind == 1:
        m.add(slab((0.35, -0.45, 0.42), (2.5, 0.16, 0.255), 12, 16, 25, 0.016), "CHAR", grain=(1, 0.2, 0.28))
        clods(m, 8, (-1, 1), (-1.0, 0), 67)
    m.nav_box(0, 0.25, 1.25, 0.4)
    return m


def bag_wall(kind):
    """0: five courses, 1: three courses, 2: burst."""
    m = Module("BagWall%d" % kind, 0.9, 70 + kind)
    rows = (6, 4, 3)[kind]
    for k in range(rows):
        bags(m, (-1.3, 0.12 + 0.03 * k, 0.175 * k), (1.3, 0.12 + 0.03 * k, 0.175 * k), 1, 71 + kind * 9 + k, "wbag")
    bags(m, (-1.2, 0.42, 0.0), (1.2, 0.42, 0.0), 2, 77 + kind, "wbag")
    if kind == 2:
        r = random.Random(5)
        for k in range(7):
            x, y = r.uniform(-1, 1), -r.uniform(0.2, 1.3)
            a = r.uniform(0, 180)
            bags(m, (x, y, 0), (x + 0.5 * math.cos(math.radians(a)), y + 0.5 * math.sin(math.radians(a)), 0), 1, 90 + k, "wbag")
        clods(m, 8, (-1, 1), (-1.3, 0.2), 93)
    m.nav_box(0, 0.25, 1.25, 0.4)
    return m


def gabion():
    """Wicker basket of earth."""
    m = Module("Gabion", 0.9, 80)
    r = random.Random(81)
    for k in range(9):                                                                       # rings of woven rods
        z = 0.08 + 0.125 * k
        pts = [((0.41 + 0.02 * math.sin(k) + 0.028 * (1 if (i + k) % 2 else -1)) * math.cos(i * math.pi / 8), (0.41 + 0.028 * (1 if (i + k) % 2 else -1)) * math.sin(i * math.pi / 8), z + r.uniform(-0.012, 0.012)) for i in range(17)]
        m.add(tube(pts, 0.052, 5), "BARK", share="wick%d" % (k % 3) if k > 2 and False else None, grain=(0, 0, 1))
    for i in range(8):
        a = (i + 0.5) * math.pi / 4
        m.add(rod((0.42 * math.cos(a), 0.42 * math.sin(a), -0.1), (0.43 * math.cos(a), 0.43 * math.sin(a), 1.22 + r.uniform(0, 0.14)), 0.024, 0.016, 5), "BARK")
    m.add(blob((0, 0, 1.02), (0.41, 0.41, 0.24), 8, 0.35, 2, 2.0), "EARTH")
    m.nav_box(0, 0, 0.45, 0.45)
    return m


def fascine():
    m = Module("Fascine", 0.9, 83)
    r = random.Random(84)
    for k in range(17):
        a, q = k * 2.399, 0.045 * math.sqrt(k) * 1.15
        y, z = q * math.cos(a), 0.21 + q * math.sin(a)
        m.add(tube([(-1.25 + r.uniform(-0.15, 0.1), y, z), (0, y * 1.05 + r.uniform(-0.02, 0.02), z), (1.25 + r.uniform(-0.1, 0.18), y, z)], r.uniform(0.026, 0.042), 5), "BARK", grain=(1, 0, 0))
    for x in (-0.8, 0.02, 0.85):
        m.add(lathe([(0.225, -0.012), (0.235, 0.0), (0.225, 0.012), (0.205, 0.0)], 12, aim((x, 0, 0.21), (5, 0, 0.21)), ring=True), "RUST")
    return m


# ------------------------------------------------------------------ ammunition
SH = [(0.0, 0.0), (0.066, 0.0), (0.072, 0.04), (0.076, 0.10), (0.076, 0.38), (0.068, 0.47), (0.048, 0.58), (0.022, 0.66), (0.0, 0.675)]


def shell(m, p, d, share="sh", tag="SHELL", s=1.0):
    """15 cm shell, base at p, nose towards d."""
    p, d = Vector(p), Vector(d).normalized()
    m.add(lathe([(r * s, z * s) for r, z in SH], 10, aim(p, p + d)), tag, share=share, grain=d)


def shell_stack():
    """Pyramid on skids, noses to the pad, a tarpaulin over one end."""
    m = Module("ShellStack", 1.15, 100)
    for y in (0.14, 0.52):
        m.add(slab((0, y, 0.05), (2.2, 0.12, 0.10), bev=0.01), "TIMBER")
    r = random.Random(101)
    for row in range(5):
        n = 13 - row
        for k in range(n):
            x = (k - (n - 1) / 2) * 0.158
            shell(m, (x, 0.62 + r.uniform(-0.02, 0.02), 0.178 + 0.135 * row), (0, -1, 0), "sh%d" % ((k * 3 + row) % 4), "SHELL" if (k * 3 + row) % 4 else "SHELLHE")
    for s in (-1, 1):
        m.add(slab((1.13 * s, 0.33, 0.34), (0.08, 0.10, 0.75), pitch=0, bev=0.01), "TIMBER", grain=(0, 0, 1))
    m.nav_box(0, 0.33, 1.2, 0.4)
    return m


def shell_row():
    """Shells stood ready in two rows on a plank, three laid down."""
    m = Module("ShellRow", 1.15, 105)
    m.add(slab((0, 0.0, 0.025), (2.0, 0.50, 0.05), bev=0.008), "PLANKNEW")
    for k in range(17):
        shell(m, (-0.92 + 0.205 * (k // 2) + 0.05 * (k % 2), -0.11 + 0.21 * (k % 2), 0.05), (0.02 * math.sin(k), 0.02 * math.cos(3 * k), 1), "rh%d" % (k % 3), ("SHELLHE", "SHELL", "SHELL")[k % 3])
    for k, a in enumerate((20, 34, -12)):
        shell(m, (-0.7 + 0.5 * k, -0.62, 0.078), (math.cos(math.radians(a)), math.sin(math.radians(a)), 0), "rh%d" % k, ("SHELLHE", "SHELL", "SHELL")[k])
    return m


def case(m, p, d, share, L=0.52):
    """Brass cartridge case, open mouth."""
    p, d = Vector(p), Vector(d).normalized()
    m.add(lathe([(0.0, 0.0), (0.088, 0.0), (0.088, 0.012), (0.080, 0.016), (0.078, L), (0.072, L), (0.072, L - 0.10), (0.0, L - 0.11)], 10, aim(p, p + d)), "BRASS", share=share, grain=d)


def case_rack():
    m = Module("CaseRack", 1.15, 110)
    for x in (-0.62, 0.62):
        for y in (0.05, 0.45):
            m.add(slab((x, y, 0.50), (0.06, 0.06, 1.0), bev=0.006), "TIMBER", grain=(0, 0, 1))
    for z in (0.10, 0.52, 0.94):
        m.add(slab((0, 0.25, z), (1.34, 0.50, 0.035), bev=0.005), "TIMBER")
        if z < 0.9:
            for k in range(12):
                if (k * 7 + int(z * 10)) % 9 == 4:
                    continue
                case(m, (-0.52 + 0.21 * (k % 6), 0.14 + 0.21 * (k // 6), z + 0.018), (0, 0, 1), "cs%d" % (k % 3), 0.36)
    for s in (-1, 1):
        m.add(between((0.62 * s, 0.47, 0.1), (-0.62 * s, 0.47, 0.9), 0.02, 0.06), "TIMBER")
    m.nav_box(0, 0.25, 0.7, 0.3)
    return m


def case_heap():
    """Spent cases, thrown behind the gun."""
    m = Module("CaseHeap", 1.15, 112)
    r = random.Random(113)
    for k in range(26):
        lvl = 0 if k < 17 else 1
        rad = r.uniform(0, 1.05 - 0.6 * lvl)
        a, b = r.uniform(0, 6.28), r.uniform(0, 6.28)
        case(m, (rad * math.cos(a), rad * math.sin(a), 0.085 + 0.15 * lvl), (math.cos(b), math.sin(b), r.uniform(-0.05, 0.25) * lvl), "hp%d" % (k % 4), 0.36)
    return m


def crate_shells(open_=False):
    m = Module("CrateOpen" if open_ else "CrateStack", 1.0, 115 + open_)
    if open_:
        crate(m, (0, 0, 0), 0, (0.95, 0.55, 0.32), "cr", "PLANKNEW", lid=False)
        for k in range(3):
            shell(m, (-0.36, -0.17 + 0.17 * k, 0.345), (1, 0, 0), "co%d" % k, "SHELL" if k else "SHELLHE")
        m.add(slab((0.08, 0.48, 0.17), (0.95, 0.55, 0.03), roll=62, bev=0.006), "PLANKNEW")
        for k in range(5):
            a = k * 1.3
            m.add(tube([(0.1 + 0.4 * math.cos(a), -0.6 + 0.2 * math.sin(a), 0.02), (0.2 + 0.4 * math.cos(a + 0.5), -0.6 + 0.2 * math.sin(a + 0.4), 0.05), (0.05 + 0.5 * math.cos(a + 1), -0.55 + 0.25 * math.sin(a + 1), 0.02)], 0.02, 4), "ROPE")
    else:
        for i, (x, y, z, yaw) in enumerate(((-0.52, 0, 0, 2), (0.53, 0.03, 0, -3), (-0.50, 0.60, 0, 1), (0.54, 0.62, 0, 4), (-0.38, 0.05, 0.34, 6), (0.60, 0.55, 0.34, -4), (-0.45, 0.58, 0.34, 0), (0.0, 0.32, 0.68, 14))):
            crate(m, (x, y, z), yaw, (0.95, 0.55, 0.33), "ck%d" % (i % 2), ("TIMBER", "PLANKNEW")[i % 2])
        m.nav_box(0, 0.3, 1.05, 0.65)
    return m


def tarp_stack(kind):
    """A stack under canvas: only its shape and its feet show; ropes and stones hold the cloth."""
    m = Module("TarpStack%d" % kind, 1.0, 120 + kind)
    lx, ly, h = ((2.6, 1.3, 1.15), (3.4, 1.6, 1.45))[kind]
    from mathutils import noise

    def f(u, v):
        x, y = (u - 0.5) * 2, (v - 0.5) * 2
        q = max(abs(x) ** 3.2, abs(y) ** 3.2)
        r_ = max(abs(x), abs(y))
        z = h * (1 - G.smooth(0.62, 0.98, r_)) + 0.10 * h * noise.noise(Vector((x * 2.2, y * 1.7, kind * 5)))
        z -= 0.10 * h * math.exp(-((x - 0.25) ** 2) * 30) * (1 - q * 0.5)
        flare = 1 + 0.10 * G.smooth(0.7, 1.0, r_) * (1 + 0.8 * math.sin(9 * math.atan2(y, x) + kind))
        return (x * lx / 2 * flare, y * ly / 2 * flare, max(z, 0.02 + 0.03 * math.sin(14 * u) * math.sin(11 * v)))
    m.add(G.sheet(f, 22, 14, 0.015), "CANVAS", grain=(1, 0, 0))
    for k in range(3):
        x = (-0.32, 0.03, 0.35)[k] * lx
        pts = [f(x / lx + 0.5, v) for v in (0.02, 0.14, 0.22, 0.35, 0.5, 0.65, 0.78, 0.86, 0.98)]
        m.add(tube([Vector(p) + Vector((0, 0, 0.03)) for p in pts], 0.014, 4), "ROPE")
    r = random.Random(122)
    for k in range(8):
        a = k * math.pi / 4 + 0.3
        s = r.uniform(0.12, 0.2)
        m.add(blob((lx * 0.54 * math.cos(a), ly * 0.56 * math.sin(a), s * 0.3), (s, s * 0.8, s * 0.6), 130 + k, 0.4, 1), "BROKEN")
    for k in range(4):
        m.add(slab((-lx * 0.36 + lx * 0.24 * k, -ly * 0.52, 0.06), (0.14, 0.4, 0.12), bev=0.01), "TIMBER", grain=(0, 1, 0))
    m.nav_box(0, 0, lx / 2, ly / 2)
    return m


def shelter(kind):
    """Ammunition niche: log posts, log roof under earth and turf, open to -Y. 1: the roof has come down."""
    m = Module("Shelter%d" % kind, 1.0, 140 + kind)
    r = random.Random(141 + kind)
    for x in (-1.75, 1.75):
        for y in (0.0, 2.0):
            log(m, (x, y, -0.2), (x, y, 1.75 if kind == 0 else (1.75 if x < 0 else 0.7)), 0.12)
    for x in (-1.9, 1.9):
        for k in range(6 if kind == 0 else 4):
            log(m, (x, -0.1, 0.12 + 0.25 * k), (x, 2.2, 0.12 + 0.25 * k), 0.12, "side%d" % (k % 2))
    for k in range(6):
        log(m, (-2.0, 2.2, 0.12 + 0.25 * k), (2.0, 2.2, 0.12 + 0.25 * k), 0.12, "back%d" % (k % 2))
    if kind == 0:
        log(m, (-2.15, -0.02, 1.84), (2.15, -0.02, 1.84), 0.13)
        log(m, (-2.15, 2.05, 1.84), (2.15, 2.05, 1.84), 0.13)
        for k in range(17):
            x = -2.05 + 0.256 * k
            log(m, (x, -0.42 - r.uniform(0, 0.18), 2.07), (x, 2.5 + r.uniform(0, 0.2), 2.07), r.uniform(0.11, 0.128), "roof%d" % (k % 4) if False else None)
        m.add(blob((0.15, 1.15, 2.15), (2.0, 1.25, 0.42), 9, 0.22, 3, 1.4), "EARTH")
        for i in range(3):
            shell(m, (-1.3 + 0.17 * i, 1.2, 0.09), (0, -1, 0.0), "st%d" % (i % 2))
        for i in range(3):
            crate(m, (0.55, 1.1, 0.33 * i), 90 + 5 * i, (0.95, 0.55, 0.33), "sc", "TIMBER")
        for i in range(12):
            shell(m, (-1.35 + 0.17 * (i % 6), 1.35, 0.25 + 0.16 * (i // 6)), (0, -1, 0), "st%d" % (i % 2))
        # lintel board and curtain of sacking, pushed aside
        m.add(G.sheet(lambda u, v: (1.05 + 0.62 * u, -0.10 + 0.05 * math.sin(u * 22), 1.70 - 1.45 * v), 12, 3, 0.012), "SACK", grain=(0, 0, 1))
    else:
        for k in range(15):
            x = -2.0 + 0.27 * k
            low = G.smooth(-1.0, 1.6, x + r.uniform(-0.3, 0.3))
            log(m, (x + r.uniform(-0.15, 0.15), -0.5 + 0.5 * low * r.random(), 1.98 * (1 - low) + 0.35 * low * r.uniform(0.4, 1.3)), (x + r.uniform(-0.25, 0.25), 2.4 - 0.2 * r.random(), 1.98 - 0.55 * low), 0.115, None, "CHAR" if k in (5, 6, 8, 9, 11, 12) else "BARK")
        m.add(blob((-1.1, 1.5, 2.02), (1.0, 1.0, 0.30), 12, 0.35, 2, 1.6), "EARTH")
        clods(m, 22, (-1.2, 2.4), (-1.7, 1.4), 145, (0.12, 0.38))
        for i in range(7):
            shell(m, (r.uniform(-1.4, 1.6), -r.uniform(0.7, 1.9), 0.075), (math.cos(i * 2.1), math.sin(i * 2.1), 0), "sx%d" % (i % 2), "SHELLHE" if i % 2 else "SHELL")
    m.nav_box(0, 1.05, 2.1, 1.35)
    m.hull((-2.05, -0.1, -0.3), (-1.75, 2.3, 1.9))
    m.hull((1.75, -0.1, -0.3), (2.05, 2.3, 1.9))
    m.hull((-2.05, 2.05, -0.3), (2.05, 2.3, 1.9))
    m.hull((-2.1, -0.5, 1.95), (2.1, 2.6, 2.5))
    return m


# ------------------------------------------------------------------ small things of a gun place
def stakes():
    """Aiming stakes, red and white in paint that has gone."""
    m = Module("AimStakes", 1.0, 150)
    for i, (x, y, t) in enumerate(((0, 0, 2), (0.5, 2.4, -3), (-0.2, 5.0, 4))):
        for k in range(5):
            z0 = -0.2 + 0.44 * k
            a = math.tan(math.radians(t))
            m.add(rod((x + a * z0, y, z0), (x + a * (z0 + 0.44), y, z0 + 0.44), 0.024, 0.024, 6), "CERAMIC" if k % 2 else "PAINT", share="stk%d" % k, grain=(0, 0, 1))
        m.add(lathe([(0.024, 0), (0.05, 0.02), (0.05, 0.09), (0, 0.11)], 8, xf((x + a * 2.0, y, 2.0))), "BRASS", share="stlamp")
    return m


def table():
    """Fire direction corner: field table, plotting board, telephone, stool, map case, shaded lantern without its light."""
    m = Module("FireTable", 1.2, 155)
    m.add(slab((0, 0, 0.78), (1.5, 0.85, 0.045), bev=0.006), "PLANKNEW")
    for x in (-0.62, 0.62):
        m.add(between((x, -0.36, 0.0), (x, 0.36, 0.76), 0.06, 0.04), "TIMBER", share="tleg")
        m.add(between((x + 0.05, 0.36, 0.0), (x + 0.05, -0.36, 0.76), 0.06, 0.04), "TIMBER")
    m.add(slab((-0.28, -0.02, 0.81), (0.78, 0.60, 0.008), yaw=6), "PHOTO", grain=(math.cos(0.105), math.sin(0.105), 0), arg=13)
    m.add(slab((0.40, 0.18, 0.815), (0.30, 0.21, 0.006), yaw=-14), "PAPER", grain=(0.97, -0.242, 0))
    m.add(slab((0.55, -0.2, 0.89), (0.26, 0.18, 0.18), yaw=8, bev=0.02), "PAINT")
    m.add(tube([(0.55, -0.31, 0.99), (0.55, -0.2, 1.03), (0.55, -0.09, 0.99)], 0.028, 6), "RUBBER")
    m.add(tube([(0.68, -0.2, 0.84), (0.95, -0.15, 0.6), (1.05, 0.0, 0.03), (1.6, 0.3, 0.02), (2.4, 0.2, 0.02)], 0.012, 4), "RUBBER")
    m.add(slab((-0.25, -0.85, 0.44), (0.38, 0.34, 0.035), yaw=12, bev=0.005), "TIMBER")
    for a, b in ((-1, -1), (-1, 1), (1, -1), (1, 1)):
        m.add(slab((-0.25 + 0.14 * a, -0.85 + 0.12 * b, 0.21), (0.035, 0.035, 0.42)), "TIMBER", grain=(0, 0, 1))
    m.add(slab((-0.62, 0.26, 0.90), (0.16, 0.16, 0.20), bev=0.015), "PAINT")
    m.add(slab((-0.62, 0.26, 1.02), (0.21, 0.21, 0.03), bev=0.006), "PAINT")
    return m


def lantern():
    """Blackout lantern on a stake; its lens glows when the place is in use."""
    m = Module("Lantern", 1.2, 158)
    log(m, (0, 0, -0.3), (0.03, 0, 1.25), 0.045)
    m.add(slab((0.02, -0.12, 1.22), (0.17, 0.17, 0.24), bev=0.015), "PAINT")
    m.add(slab((0.02, -0.14, 1.36), (0.24, 0.26, 0.03), bev=0.006), "PAINT")
    m.add(lathe([(0.055, 0), (0.045, 0.02), (0, 0.03)], 10, aim((0.02, -0.20, 1.21), (0.02, -1, 1.21))), "LAMP")
    m.add(tube([(0.02, -0.05, 1.36), (0.02, -0.08, 1.48), (0.02, -0.18, 1.48), (0.02, -0.2, 1.37)], 0.008, 4), "RUST")
    return m


def barrels():
    m = Module("Barrels", 1.0, 160)
    pr = [(0, 0.0), (0.27, 0.0), (0.285, 0.02), (0.285, 0.28), (0.297, 0.295), (0.285, 0.31), (0.285, 0.56), (0.297, 0.575), (0.285, 0.59), (0.285, 0.86), (0.27, 0.88), (0.26, 0.865), (0, 0.865)]
    for k, (x, y, t) in enumerate(((0, 0, "PAINT"), (0.62, 0.1, "RUST"), (0.28, 0.58, "PAINT2"))):
        m.add(lathe(pr, 14, xf((x, y, 0), 40 * k)), t, grain=(0, 0, 1))
        m.add(lathe([(0.035, 0), (0.035, 0.03), (0, 0.03)], 8, xf((x + 0.15, y, 0.865))), "RUST", share="bung")
    m.add(lathe(pr, 14, aim((-0.9, -0.35, 0.29), (-0.75, 0.6, 0.29))), "PAINT", grain=(0.15, 0.95, 0), arg=0.3)
    m.nav_box(0.1, 0.2, 0.75, 0.6)
    return m


def tools():
    m = Module("Tools", 1.0, 163)
    for k, (x, a) in enumerate(((0, 4), (0.35, -8), (0.75, 10))):
        p0, p1 = Vector((x, 0.05, 1.35)), Vector((x + math.sin(math.radians(a)) * 1.3, -0.35, 0.22))
        m.add(rod(p0, p1, 0.018, 0.018, 6), "PLANKNEW")
        d = (p1 - p0).normalized()
        if k < 2:
            m.add(G.sheet(lambda u, v, p1=p1, d=d: p1 + d * (v * 0.30) + Vector(((u - 0.5) * 0.23 * (1 - 0.5 * v ** 3), 0.05 * (2 * u - 1) ** 2 - 0.02, 0)), 4, 4, 0.006), "BARE", grain=tuple(d))
        else:
            m.add(tube([p1 + Vector((-0.28, -0.02, 0.06)), p1, p1 + Vector((0.26, 0.02, 0.05))], [0.010, 0.028, 0.014], 6), "BARE")
    m.add(lathe([(0.11, 0), (0.145, 0.28), (0.15, 0.28), (0.138, 0.28), (0.10, 0.02), (0, 0.02)], 12, xf((1.25, -0.2, 0))), "GALV", grain=(0, 0, 1))
    m.add(tube([(1.10, -0.2, 0.27), (1.12, -0.2, 0.40), (1.25, -0.2, 0.44), (1.38, -0.2, 0.40), (1.40, -0.2, 0.27)], 0.006, 4), "RUST")
    return m


def duckboard():
    m = Module("Duckboard", 0.9, 165)
    r = random.Random(166)
    for y in (-0.28, 0.28):
        m.add(slab((0, y, 0.035), (2.4, 0.08, 0.07), bev=0.006), "TIMBER")
    for k in range(12):
        if k == 7:
            continue
        m.add(slab((-1.12 + 0.205 * k, r.uniform(-0.03, 0.03), 0.082), (0.13, 0.78, 0.024), yaw=r.uniform(-3, 3), bev=0.004), "TIMBER", grain=(0, 1, 0))
    return m


def platform():
    """Corduroy road under a self-propelled gun of 45 tons: logs across, pressed down and polished by the tracks, black with oil in the middle. 7.2 x 4.3 m, the gun looks along X."""
    m = Module("GunMat", 0.75, 168)
    r = random.Random(169)
    for k in range(31):
        x = -3.6 + 0.24 * k
        if k in (8, 23) and False:
            continue
        L, q = 4.3 + r.uniform(-0.35, 0.4), r.uniform(0.105, 0.125)
        y = r.uniform(-0.15, 0.15)
        pts = [Vector((x + r.uniform(-0.02, 0.02), y + L * (t - 0.5), z)) for t, z in ((0, 0.03), (0.17, -0.035), (0.29, -0.03), (0.5, 0.015), (0.71, -0.03), (0.83, -0.035), (1, 0.03))]
        m.add(tube(pts, q, 7), "DECK", grain=(0, 1, 0))
    for s_ in (-1, 1):
        log(m, (-3.75, 2.0 * s_, 0.12), (3.7, 2.02 * s_, 0.12), 0.10)
        for x in (-2.9, 0.1, 3.0):
            m.add(tube([(x, 1.88 * s_, 0.02), (x, 1.93 * s_, 0.225), (x, 2.08 * s_, 0.225), (x, 2.14 * s_, 0.02)], 0.012, 5), "RUST")
    return m


def track_links():
    """Spare links of a heavy gun: a stack, a length laid out, two pins and a sledge."""
    m = Module("TrackLinks", 1.1, 176)
    r = random.Random(177)

    def link(c, yaw, pitch=0.0, k=0):
        M = xf(c, yaw, pitch)
        g = tuple(M.to_3x3() @ Vector((0, 1, 0)))
        for nm, bm in (("p", G.bevel(box((-0.075, -0.30, 0.0), (0.075, 0.30, 0.045)), 0.012)), ("c", box((-0.02, -0.28, 0.045), (0.02, 0.28, 0.066))),
                       ("h", G.bevel(prism_h(), 0.008)), ("n1", rod((-0.085, -0.29, 0.022), (-0.085, 0.29, 0.022), 0.022, 0.022, 6))):
            bm.transform(M)
            m.add(bm, "RUST" if (k % 3) else "BARE", share="lk%s%d" % (nm, int(k % 3 > 0)), grain=g)

    def prism_h():
        return G.prism([(-0.05, -0.10), (0.05, -0.10), (0.02, 0.0), (-0.02, 0.0)], -0.03, 0.03)
    for k in range(13):
        link((-1.1 + 0.172 * k, 0.06 * math.sin(k * 0.5), 0.11 - 0.005 * (k % 2)), 3 * math.sin(k * 0.5), 0, k + 1)
    for k in range(9):
        link((-0.5 + 0.22 * (k % 3) + r.uniform(-0.03, 0.03), 0.95 + 0.02 * k, 0.11 + 0.12 * (k // 3)), r.uniform(-12, 12), 0, k)
    m.add(rod((0.6, 0.7, 0.03), (0.95, 1.35, 0.03), 0.02, 0.02, 6), "BARE")
    m.add(rod((0.8, 0.65, 0.03), (1.05, 1.3, 0.03), 0.02, 0.02, 6), "RUST")
    m.add(rod((0.35, 0.55, 0.06), (1.2, 0.62, 0.06), 0.018, 0.018, 6), "PLANKNEW")
    m.add(slab((1.24, 0.62, 0.07), (0.11, 0.20, 0.11), yaw=5, bev=0.012), "BARE")
    m.nav_box(0, 0.4, 1.2, 0.6)
    return m


def net_pole():
    m = Module("NetPole", 1.0, 170)
    log(m, (0, 0, -0.4), (0.06, 0.03, 3.0), 0.06, None, "BARK", 7)
    m.add(tube([(0.06, 0.03, 2.9), (0.5, 0.6, 1.5), (0.95, 1.2, 0.0)], 0.008, 4), "ROPE")
    m.add(lathe([(0.16, 0), (0.16, 0.03), (0, 0.05)], 10, xf((0.06, 0.03, 2.98))), "TIMBER")
    log(m, (0.95, 1.2, -0.2), (1.0, 1.3, 0.25), 0.03, None, "BARK", 6)
    return m


# ------------------------------------------------------------------ wires, signs
def wire_pole(kind):
    """Short field telephone pole, cut in the next wood. 1: leans, its arm is broken."""
    m = Module("WirePole%d" % kind, 1.0, 180 + kind)
    lean = 0.05 if kind == 0 else 0.42
    top = Vector((lean, 0, 3.35))
    log(m, (0, 0, -0.4), top, 0.075, None, "BARK", 8, 0.02)
    m.add(slab((lean * 0.92, -0.09, 3.05), (0.07, 1.15, 0.09), roll=0 if kind == 0 else 24, bev=0.008), "TIMBER", grain=(0, 1, 0.4 * kind))
    for y in ((-0.5, 0.42) if kind == 0 else (-0.45,)):
        z = 3.10 + (y * 0.44 if kind else 0)
        m.add(rod((lean * 0.92, y - 0.05, z - 0.02), (lean * 0.92, y - 0.05, z + 0.10), 0.010, 0.010, 5), "RUST")
        m.add(lathe([(0.020, 0.06), (0.036, 0.06), (0.030, 0.10), (0.036, 0.12), (0.024, 0.15), (0, 0.16)], 10, xf((lean * 0.92, y - 0.05, z + 0.02))), "CERAMIC", share="ins")
    for s in (-1, 1):
        m.add(tube([(lean * 0.6, 0, 2.1), (0.5 * s, 0.5, 1.0), (0.9 * s, 0.9, 0.0)], 0.006, 3), "RUST")
    m.add(slab((lean * 0.45, -0.10, 1.45), (0.16, 0.05, 0.22), bev=0.01), "PAINT")
    if kind == 1:
        m.add(tube([(lean, -0.4, 3.0), (0.6, -0.8, 1.2), (0.9, -1.3, 0.05), (1.6, -1.6, 0.03), (1.9, -1.1, 0.03), (1.4, -0.8, 0.03)], 0.010, 4), "RUBBER")
    return m


def wire_span():
    """Two sagging wires, 20 m between two poles that stand along X."""
    m = Module("WireSpan", 0.35, 185)
    m.cull = False
    for y, d in ((-0.55, 0.85), (0.37, 0.7)):
        m.add(tube(G.sag((0, y, 3.27), (20, y, 3.27), d, 14), 0.011, 4), "RUBBER", grain=(1, 0, 0))
    return m


def cable_ground():
    """Field wire on the ground with stones and a joint, 5 m."""
    m = Module("CableGround", 0.6, 187)
    r = random.Random(188)
    m.add(tube([(0.36 * k, 0.10 * math.sin(k * 0.45 * math.pi) * r.uniform(0.4, 1.2) * (0 if k in (0, 14) else 1), 0.018) for k in range(15)], 0.016, 5), "RUBBER", grain=(1, 0, 0))
    for x in (1.1, 3.4):
        m.add(blob((x, 0.03, 0.05), (0.13, 0.10, 0.08), int(x * 7), 0.4, 1), "BROKEN")
    m.add(lathe([(0.03, 0), (0.035, 0.06), (0.03, 0.12)], 6, aim((2.2, 0.03, 0.035), (3, 0.05, 0.035))), "ROPE")
    return m


SIGNS = {"Battery": (0, 1.5, 0.5625), "Ammo": (1, 0.96, 0.64), "Shield": (2, 0.62, 0.62), "Place": (3, 1.9, 0.475), "Duds": (4, 0.62, 0.775), "LightsOut": (5, 1.2, 0.6),
         "Post": (6, 1.15, 0.69), "Weight": (7, 0.68, 0.68)}


def sign(name):
    """Tin board on one or two posts; reads from -X (south), the player's side."""
    k, w, h = SIGNS[name]
    m = Module("Sign" + name, 1.5, 200 + k)
    r = random.Random(210 + k)
    zc = 1.0 + h / 2 + (0.35 if name in ("Battery", "Place") else 0.1)
    t = r.uniform(-3, 3)
    two = w > 1.0
    for y in ((-w * 0.36, w * 0.36) if two else (0,)):
        if k % 2 == 0:
            m.add(slab((0.07, y, zc / 2 + h * 0.18), (0.09, 0.09, zc + h * 0.5), pitch=t * 0.4, bev=0.01), "TIMBER", grain=(0, 0, 1))
        else:
            log(m, (0.08, y, -0.3), (0.08, y + 0.02, zc + h * 0.55), 0.05)
    # picture: x of the picture runs to the viewer's right = east = +Y
    b = slab((0.0, 0, zc), (w, 0.024, h), yaw=90, roll=0, bev=0.004)
    for v in b.verts:
        q = v.co - Vector((0, 0, zc))
        a = math.radians(t)
        v.co = Vector((q.x, q.y * math.cos(a) - q.z * math.sin(a), q.y * math.sin(a) + q.z * math.cos(a) + zc))
    m.add(b, "SIGN", grain=(0, math.cos(math.radians(t)), math.sin(math.radians(t))), arg=k)
    for dz in (-0.33, 0.33):
        m.add(slab((0.022, 0, zc + dz * h), (0.026, w * 0.96, 0.07), bev=0.004), "TIMBER", grain=(0, 1, 0))
    m.bolts([(-0.012, y * w * 0.40, zc + z * h * 0.36) for y in (-1, 1) for z in (-1, 1)], (-1, 0, 0), 0.016, 0.010, "RUST")
    for i in range(4):
        a = i * 1.7
        m.add(blob((0.05 + 0.2 * math.cos(a), 0.2 * math.sin(a), 0.03), (0.13, 0.10, 0.08), 220 + i + k, 0.4, 1), "BROKEN")
    return m


# ------------------------------------------------------------------ duds of 1943
def bomb(m, L, R, M, tail=1.0, nose=0.8, tag="BOMB", share=None, fins=True, dent=0.0, seed=0, seg=16):
    """British medium capacity bomb along +Z of M: nose down at z = 0."""
    prof = [(0, 0), (R * 0.30, 0.02 * L), (R * 0.62, 0.07 * L * nose), (R * 0.90, 0.17 * L * nose), (R, 0.28 * L * nose), (R * 1.005, 0.45 * L), (R, 0.60 * L), (R * 0.86, 0.72 * L), (R * 0.55, 0.84 * L), (R * 0.50, 0.86 * L)]
    b = lathe(prof, seg)
    from mathutils import noise
    for v in b.verts:
        d = 0.02 + dent
        v.co *= 1 + d * noise.noise(Vector(v.co) * 2.2 + Vector((seed, 0, 0)))
    b.transform(M)
    g = M.to_3x3() @ Vector((0, 0, -1))
    m.add(b, tag, grain=g)
    m.add(lathe([(R * 0.98, 0.33 * L), (R * 1.05, 0.335 * L), (R * 1.05, 0.355 * L), (R * 0.98, 0.36 * L)], seg, M, ring=True), "RUST")
    for s in (-1, 1):                                                                        # lugs
        m.add(slab((0, 0, 0), (0.05, 0.03, 0.10), bev=0.006).copy() if False else _put(slab((R + 0.02, 0, (0.45 + 0.09 * s) * L), (0.06, 0.03, 0.07), bev=0.006), M), "RUST")
    if fins:                                                                                 # cone and ring of the tail
        m.add(lathe([(R * 0.52, 0.86 * L), (R * 0.30, 1.10 * L * tail), (R * 0.28, 1.12 * L * tail), (0, 1.12 * L * tail)], seg, M), "RUST")
        for k in range(4):
            a = math.radians(45 + 90 * k)
            f = G.prism([(R * 0.42, 0.90 * L), (R * 0.97, 0.98 * L), (R * 0.97, 1.13 * L * tail), (R * 0.26, 1.13 * L * tail)], -0.004, 0.004)
            f.transform(M @ xf((0, 0, 0), math.degrees(a)))
            m.add(f, "RUST")
        m.add(lathe([(R * 0.96, 0.98 * L), (R * 0.985, 0.98 * L), (R * 0.985, 1.13 * L * tail), (R * 0.96, 1.13 * L * tail)], seg, M, ring=True, a0=20 if dent else 0, a1=330 if dent else 360), "RUST")


def _put(bm, M):
    bm.transform(M)
    return bm


def thrown(m, r0, seed, n=26):
    """Ring of earth and slate thrown up where it went in."""
    r = random.Random(seed)
    for k in range(n):
        a = 2 * math.pi * k / n + r.uniform(-0.1, 0.1)
        s = r.uniform(0.14, 0.36)
        q = r0 * r.uniform(0.85, 1.5)
        m.add(blob((q * math.cos(a), q * math.sin(a), s * 0.18), (s, s * r.uniform(0.6, 1), s * r.uniform(0.35, 0.7)), seed * 5 + k, 0.5, 1, 1.3, r.uniform(0, 360)), "EARTH")
    m.add(blob((0, 0, -0.06), (r0 * 0.95, r0 * 0.95, 0.12), seed, 0.15, 2, 2.0), "DARK")


def duds():
    out = []
    a = Module("Dud500", 1.0, 230)
    thrown(a, 0.62, 231)
    bomb(a, 1.25, 0.165, xf((0.08, 0, -0.25), 30, 0, 0) @ xf((0, 0, 0), 0, -28, 0), seed=1)
    out.append(a)
    b = Module("Dud1000", 1.0, 232)
    thrown(b, 0.85, 233, 32)
    bomb(b, 1.75, 0.23, xf((-0.2, 0.1, -0.55), 200, 0, 0) @ xf((0, 0, 0), 0, -16, 8), dent=0.05, seed=2)
    out.append(b)
    c = Module("DudCookie", 1.0, 234)                                                        # 4000 lb: a boiler that lies on its side, split at the seam
    M = xf((-1.25, 0.1, 0.20), 12) @ xf((0, 0, 0), 0, -88, 0)
    prof = [(0, 0.0), (0.30, 0.0), (0.37, 0.05), (0.385, 0.09), (0.38, 0.12), (0.38, 1.18), (0.392, 1.20), (0.392, 1.24), (0.38, 1.26), (0.38, 2.38), (0.37, 2.44), (0.33, 2.46), (0.0, 2.46)]
    from mathutils import noise
    q = lathe(prof, 20)
    for v in q.verts:
        v.co.x *= 1 - 0.10 * math.exp(-((v.co.z - 1.6) ** 2) * 6) * (1 if v.co.x > 0 else 0)
        v.co *= 1 + 0.015 * noise.noise(Vector(v.co) * 2)
    q.transform(M)
    c.add(q, "BOMB", grain=M.to_3x3() @ Vector((0, 0, 1)))
    for z in (0.55, 1.22, 1.9):
        c.add(lathe([(0.375, z - 0.03), (0.395, z - 0.03), (0.395, z + 0.03), (0.375, z + 0.03)], 20, M, ring=True), "RUST")
    c.bolts([M @ Vector((0.2 * math.cos(t), 0.2 * math.sin(t), 2.46)) for t in (0, 2.09, 4.19)], M.to_3x3() @ Vector((0, 0, 1)), 0.05, 0.04, "BRASS")
    thrown(c, 1.35, 235, 34)
    out.append(c)
    d = Module("DudSticks", 1.1, 236)                                                        # incendiary sticks, some burnt out, white ash
    r = random.Random(237)
    for k in range(24):
        x, y, t = r.gauss(0, 0.8), r.gauss(0, 0.7), r.uniform(0, 360)
        up = r.random() < 0.4
        M = xf((x, y, -0.06 if up else 0.03), t) @ xf((0, 0, 0), 0, -r.uniform(5, 30) if up else -r.uniform(80, 92), 0)
        n_ = r.randrange(3)
        s = lathe([(0, 0), (0.026, 0), (0.029, 0.01), (0.029, 0.30)], 6)
        s.transform(M)
        d.add(s, ("GALV", "CHAR", "GALV")[n_], share="stick%d" % n_, grain=M.to_3x3() @ Vector((0, 0, 1)))
        s = lathe([(0.029, 0.30), (0.027, 0.31), (0.027, 0.50), (0, 0.50)], 6)
        s.transform(M)
        d.add(s, "RUST", share="stail", grain=M.to_3x3() @ Vector((0, 0, 1)))
    clods(d, 10, (-1.2, 1.2), (-1.2, 1.2), 238, (0.08, 0.2))
    out.append(d)
    e = Module("DudOpened", 1.1, 240)                                                        # somebody opened this one: plate off, fuse beside it on a cloth, tools
    bomb(e, 1.75, 0.23, xf((-0.95, 0.0, 0.24), 5) @ xf((0, 0, 0), 0, -90, 0), fins=False, seed=4)
    M = xf((-0.95, 0.0, 0.24), 5) @ xf((0, 0, 0), 0, -90, 0)
    e.add(lathe([(0.115, 1.49), (0.115, 1.515), (0.085, 1.515), (0.085, 1.40), (0, 1.40)], 14, M), "BARE")
    e.add(lathe([(0.10, 0), (0.12, 0.02), (0.12, 0.05), (0, 0.06)], 14, xf((0.85, 0.35, 0.0), 0, 6)), "RUST")
    e.add(G.sheet(lambda u, v: (0.35 + 0.9 * u, -0.85 + 0.62 * v, 0.02 + 0.015 * math.sin(9 * u + 4 * v)), 6, 5, 0.008), "CANVAS")
    e.add(lathe([(0, 0), (0.035, 0), (0.035, 0.09), (0.022, 0.11), (0.022, 0.20), (0, 0.20)], 10, aim((0.55, -0.55, 0.07), (0.8, -0.5, 0.07))), "BRASS")
    e.add(tube([(0.9, -0.75, 0.05), (1.1, -0.45, 0.05)], 0.012, 6), "BARE")
    e.add(slab((1.12, -0.42, 0.05), (0.10, 0.06, 0.03), yaw=56, bev=0.006), "BARE")
    e.add(tube([(0.62, -0.78, 0.05), (0.72, -0.36, 0.05)], 0.010, 6), "PLANKNEW")
    e.add(slab((-0.4, -0.7, 0.07), (0.16, 0.30, 0.14), yaw=20, bev=0.01), "PAINT2")
    for x in (-0.75, 0.35):                                                                  # chocks
        e.add(slab((x, 0.30, 0.07), (0.14, 0.16, 0.14), roll=20, bev=0.01), "TIMBER")
        e.add(slab((x, -0.28, 0.07), (0.14, 0.16, 0.14), roll=-20, bev=0.01), "TIMBER")
    clods(e, 8, (-1.4, 1.4), (0.5, 1.2), 241, (0.1, 0.24))
    out.append(e)
    f = Module("DudMarker", 1.1, 243)                                                        # target indicator, burst: thin case, coloured stars
    M = xf((0.1, 0.1, -0.35), 130) @ xf((0, 0, 0), 0, -40, 0)
    f.add(lathe([(0.20, 0), (0.205, 0.0), (0.205, 0.95), (0.20, 0.95)], 16, M, 30, 300, True), "GALV", grain=M.to_3x3() @ Vector((0, 0, 1)))
    f.add(lathe([(0.17, 0.05), (0.18, 0.05), (0.18, 0.7), (0.17, 0.7)], 14, M, 60, 280, True), "RUST")
    r = random.Random(244)
    for k in range(14):
        a, q = r.uniform(0, 6.28), r.uniform(0.35, 1.3)
        f.add(lathe([(0, 0), (0.035, 0), (0.035, 0.09), (0, 0.09)], 8, aim((q * math.cos(a), q * math.sin(a), 0.035), (q * math.cos(a) + math.cos(k), q * math.sin(a) + math.sin(k), 0.035))), ("BRASS", "CHAR")[k % 2], share="star%d" % (k % 2))
    thrown(f, 0.55, 245, 20)
    out.append(f)
    return out


def hit_rim():
    """Where a shell of 21 cm came down between the walls."""
    m = Module("HitRim", 0.8, 246)
    thrown(m, 1.35, 247, 40)
    r = random.Random(248)
    for k in range(9):
        a, q = r.uniform(0, 6.28), r.uniform(1.6, 3.0)
        p = Vector((q * math.cos(a), q * math.sin(a), 0.06))
        m.add(tube([p, p + Vector((r.uniform(-0.3, 0.3), r.uniform(-0.3, 0.3), r.uniform(0, 0.12)))], [r.uniform(0.03, 0.06), 0.01], 5), ("RUST", "CHAR")[k % 2])
    return m


def crest_clods(kind):
    """Slate and clods on the crest of a fresh bank, 2.4 m along X."""
    m = Module("CrestClods%d" % kind, 0.8, 255 + kind)
    r = random.Random(256 + kind)
    for k in range(20):
        s = r.uniform(0.07, 0.24)
        x, y = r.uniform(-1.25, 1.25), abs(r.gauss(0, 0.75))
        m.add(blob((x, y, -0.02 - 0.28 * max(0, y - 0.7)), (s, s * r.uniform(0.6, 1), s * r.uniform(0.35, 0.7)), 700 + 40 * kind + k, 0.5, 1, 1.4, r.uniform(0, 360)), "EARTH")
    for k in range(4):                                                                       # roots and splinters
        x, y, a = r.uniform(-1.1, 1.1), r.uniform(0, 0.9), r.uniform(0, 6.28)
        m.add(tube([(x, y, 0.0), (x + 0.2 * math.cos(a), y + 0.2 * math.sin(a), 0.08), (x + 0.42 * math.cos(a + 0.4), y + 0.42 * math.sin(a + 0.4), 0.03)], [0.02, 0.016, 0.006], 5), "BARK")
    return m


def warn_stakes():
    """Six stakes with wire and rags round a dud, radius 2.4 m."""
    m = Module("WarnStakes", 1.0, 250)
    r = random.Random(251)
    pts = [(2.4 * math.cos(a) * r.uniform(0.85, 1.1), 2.4 * math.sin(a) * r.uniform(0.85, 1.1)) for a in [k * math.pi / 3 + 0.2 for k in range(6)]]
    tops = []
    for k, (x, y) in enumerate(pts):
        t = Vector((x + r.uniform(-0.12, 0.12), y + r.uniform(-0.12, 0.12), r.uniform(0.85, 1.1)))
        log(m, (x, y, -0.2), t, 0.032, None, "BARK", 6)
        tops.append(t - Vector((0, 0, 0.12)))
    for k in range(5):
        m.add(tube(G.sag(tops[k], tops[k + 1], 0.10, 5), 0.007, 4), "RUST")
        for i in range(2):
            q = tops[k].lerp(tops[k + 1], 0.3 + 0.4 * i) - Vector((0, 0, 0.08))
            d = (tops[k + 1] - tops[k]).normalized()
            m.add(G.sheet(lambda u, v, q=q, d=d, i=i: q + d * ((u - 0.5) * 0.13) + Vector((0.03 * math.sin(4 * v), 0.03 * math.sin(5 * v + i), -0.30 * v)), 1, 3, 0.006), "SACK", share="rag", grain=(0, 0, 1))
    return m


def modules():
    return ([log_wall(k) for k in range(3)] + [sheet_wall(0), sheet_wall(1), sleeper_wall(0), sleeper_wall(1)] + [bag_wall(k) for k in range(3)] + [gabion(), fascine()] +
            [shell_stack(), shell_row(), case_rack(), case_heap(), crate_shells(), crate_shells(True), tarp_stack(0), tarp_stack(1), shelter(0), shelter(1)] +
            [stakes(), table(), lantern(), barrels(), tools(), duckboard(), platform(), track_links(), net_pole(), wire_pole(0), wire_pole(1), wire_span(), cable_ground()] +
            [sign(n) for n in SIGNS] + duds() + [hit_rim(), warn_stakes(), crest_clods(0), crest_clods(1)])
