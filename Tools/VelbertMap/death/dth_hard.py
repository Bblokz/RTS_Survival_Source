"""Demeter canister (whole and torn), fire basket (standing and fallen), its burning filling and the warning sign, one 2048 atlas.

    blender.exe --background --python dth_hard.py
Kinds: 0 painted shell, 1 bare ring, 2 fin, 3 burnt iron, 4 slag, 5 post wood, 6 sign board, 7 inside of the shell, 8 torn edge, 9 white-hot slag, 10 control box
"""
import json
import math
import os
import sys

import bpy
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dth_mesh as dm

OUT = "V:/RR_Velbert/death/"
SHELL, RING, FIN, IRON, SLAG, WOOD, BOARD, INSIDE, EDGE, HOT, BOX = range(11)
RADIUS, SEGMENTS = .55, 28
LIE = dm.turn("y", 15, (0, 0, .50)) @ dm.turn("x", 24)           # nose (-X) in the earth, stencil looks up to the side
PROFILE = [(-1.78, 0), (-1.74, .16), (-1.62, .33), (-1.42, .47), (-1.18, .54), (-1.08, .55)]


def ring(x, wide=.045, high=.022):
    return [(x - wide - .012, RADIUS), (x - wide, RADIUS + high), (x + wide, RADIUS + high), (x + wide + .012, RADIUS)]


def shell_profile():
    profile = PROFILE + ring(-.98) + ring(-.02) + ring(.86) + [(1.02, .55), (1.30, .47), (1.62, .36), (1.66, .33), (1.66, 0)]
    kinds = []
    for a, b in zip(profile[:-1], profile[1:]):
        kinds.append(RING if min(a[1], b[1]) >= RADIUS and max(a[1], b[1]) > RADIUS + .001 else SHELL)
    return profile, kinds


def tail(piece):
    for n in range(4):
        a = math.radians(45 + 90 * n)
        d = np.array([0, math.cos(a), math.sin(a)])
        piece.box(np.array([1.34, 0, 0]) + d * .40, np.array([1.72, 0, 0]) + d * .36, .022, .02, FIN, up=d)
        side = np.cross((1, 0, 0), d) * .011
        plate = [np.array([x, 0, 0]) + d * r for x, r in ((1.12, .50), (1.98, .33), (1.98, .74), (1.56, .74))]
        piece.add([q + s for s in (-side, side) for q in plate], [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)], FIN)
    outer = [(1.60, .725), (1.60, .75), (1.62, .76), (1.96, .76), (1.98, .75), (1.98, .725), (1.60, .725)]
    piece.lathe(outer, SEGMENTS, FIN)


def canister():
    c = dm.Piece("SM_VEL_DTH_Canister")
    profile, kinds = shell_profile()
    c.lathe(profile, SEGMENTS, kinds)
    tail(c)
    for x in (-.55, .5):                                        # lifting lugs
        c.box((x - .09, 0, .56), (x + .09, 0, .56), .05, .10, RING, chamfer=.012)
    c.lathe([(.55, .15), (.585, .15), (.595, .135), (.595, 0)], 14, [RING, RING, RING], axis="z")         # filler cap between the lugs
    return c


def torn():
    """The gas blew the upper side open: jagged petals, both walls, a fragment beside it."""
    r = np.random.default_rng(7)
    c = dm.Piece("SM_VEL_DTH_CanisterTorn")
    profile, kinds = shell_profile()
    fine, fine_kinds = [], []
    for (a, b, k) in zip(profile[:-1], profile[1:], kinds):      # rings close enough for a jagged hole
        parts = max(1, int((b[0] - a[0]) / .14))
        for i in range(parts):
            fine.append((a[0] + (b[0] - a[0]) * i / parts, a[1] + (b[1] - a[1]) * i / parts))
            fine_kinds.append(k)
    fine.append(profile[-1])
    n = SEGMENTS
    jag = r.uniform(-.22, .22, 64)
    noise = [(r.uniform(2, 6, 3) * r.choice([-1, 1], 3), r.uniform(0, 6.28)) for _ in range(6)]

    def crumple(q):
        q = np.asarray(q, float)
        push = sum(math.sin(float(np.dot(k, q)) + ph) for k, ph in noise) / 6
        near = math.exp(-((q[0] + .05) / .9) ** 2)
        radial = np.array([0, q[1], q[2]]) / max(math.hypot(q[1], q[2]), 1e-3)
        return q + radial * push * .10 * near + np.array([0, 0, -.05 * near * max(q[2], 0)])

    def is_open(i, s):
        x = (fine[i][0] + fine[i + 1][0]) / 2
        a = abs((360 * (s + .5) / n - 90 + 180) % 360 - 180)      # degrees from the top
        half = 66 * max(0.0, 1 - ((x + .05) / .92) ** 2) ** .5
        return a < half * (1 + jag[(i * 3 + (0 if 360 * s / n < 90 else 31)) % 64])

    for wall, kind_of in ((0, None), (.028, INSIDE)):
        rest = [(x, max(rad - wall, 0) * math.cos(2 * math.pi * s / n), max(rad - wall, 0) * math.sin(2 * math.pi * s / n)) for x, rad in fine for s in range(n)]
        points = [crumple(q) for q in rest]
        faces, ks = [], []
        for i in range(len(fine) - 1):
            for s in range(n):
                if is_open(i, s):
                    continue
                q = (i * n + s, i * n + (s + 1) % n, (i + 1) * n + (s + 1) % n, (i + 1) * n + s)
                faces.append(q if wall else q[::-1])
                ks.append(kind_of if wall else fine_kinds[i])
        base = c.add(points, faces, 0, rest)
        c.kind[-len(faces):] = ks
        assert base >= 0
    for side in (-1, 1):                                          # petals along both lips
        for i in range(7):
            x = -.72 + i * .22 + r.uniform(-.04, .04)
            half = 66 * max(0.0, 1 - ((x + .05) / .92) ** 2) ** .5
            a0 = math.radians(90 + side * half)
            foot = np.array([x, RADIUS * math.cos(a0), RADIUS * math.sin(a0)])
            out = np.array([0, math.cos(a0), math.sin(a0)])
            up = np.array([0, -side * -math.sin(a0), side * -math.cos(a0)]) * -1
            long, wide = r.uniform(.32, .62), r.uniform(.11, .15)
            spine, rest, at, bend = [], [], foot, r.uniform(.1, .5)
            for k in range(5):
                t = k / 4
                w = wide * (1 - t ** 1.6) + .008
                spine += [at + (-w, 0, 0), at + (w * r.uniform(.6, 1.1), 0, 0)]
                rest += [foot + (-w, 0, t * .4), foot + (w, 0, t * .4)]
                bend += r.uniform(.30, .55)
                at = at + (up * math.cos(bend) + out * math.sin(bend)) * long / 4 + (r.uniform(-.03, .03), 0, 0)
            thick = out * .012
            top, low = [crumple(foot) - foot + q + thick for q in spine], [crumple(foot) - foot + q - thick for q in spine]
            quads = [(2 * k, 2 * k + 1, 2 * k + 3, 2 * k + 2) for k in range(4)]
            c.add(top + low, quads + [tuple(10 + v for v in q[::-1]) for q in quads], SHELL, rest + rest)
            c.kind[-4:] = [EDGE] * 4
            rim = [(2 * k, 2 * k + 2, 12 + 2 * k, 10 + 2 * k) for k in range(4)] + [(2 * k + 1, 11 + 2 * k, 13 + 2 * k, 2 * k + 3) for k in range(4)]
            c.add(top + low, rim, EDGE, rest + rest)
    tail(c)
    whole = c.moved(LIE)
    flat = dm.Piece("part")                                       # a blown-off plate on the ground
    grid = [(x, y, .05 + .16 * (abs(y) / .5) ** 1.5 + .05 * math.sin(6 * x)) for x in (-.45, -.15, .2, .42) for y in (-.42, -.2, 0, .24, .46)]
    cells = [(i * 5 + j, (i + 1) * 5 + j, (i + 1) * 5 + j + 1, i * 5 + j + 1) for i in range(3) for j in range(4) if (i, j) not in ((0, 0), (2, 3))]
    flat.add(grid, cells, SHELL)
    flat.add([(x, y, z - .02) for x, y, z in grid], [q[::-1] for q in cells], EDGE)
    for matrix in (dm.turn("z", 35, (.9, -1.75, 0)), dm.turn("z", 160, (-.3, 1.9, .02)) @ np.diag([.7, .7, 1, 1])):
        m = flat.moved(matrix)
        whole.add(m.p, m.f, 0, m.rest)
        whole.kind[-len(m.kind):] = m.kind
    return whole


def basket():
    b = dm.Piece("SM_VEL_DTH_Basket")
    low, high, deck, top = .82, .30, 2.30, 3.12
    corner = [(1, 1), (-1, 1), (-1, -1), (1, -1)]
    at = lambda c, z: np.array([c[0] * (low + (high - low) * z / deck), c[1] * (low + (high - low) * z / deck), z])
    for c in corner:                                              # angle irons
        inward = np.array([-c[0], 0, 0]), np.array([0, -c[1], 0])
        for n, d in enumerate(inward):
            shift = d * .035
            b.box(at(c, -.12) + shift, at(c, deck + .06) + shift, .012 if n else .075, .075 if n else .012, IRON, up=(0, 1, 0), chamfer=0)
        b.box(at(c, -.1) - (0, 0, .05), at(c, .05), .26, .26, IRON, up=(1, 0, 0), chamfer=.02)
    for c, d in zip(corner, corner[1:] + corner[:1]):
        b.box(at(c, .78), at(d, .78), .012, .06, IRON)
        b.box(at(c, .80), at(d, 2.1), .012, .05, IRON)
        b.box(at(d, .80), at(c, 2.1), .012, .05, IRON)
        b.box(at(c, 2.16), at(d, 2.16), .014, .07, IRON)
    rad = lambda z: .36 + (.66 - .36) * ((z - deck) / (top - deck)) ** .8
    for z, wide in ((deck + .02, .07), (deck + .30, .055), (deck + .56, .055), (top - .03, .085)):
        r0 = rad(z)
        b.lathe([(z - wide / 2, r0), (z - wide / 2, r0 + .014), (z + wide / 2, r0 + .017), (z + wide / 2, r0 + .003), (z - wide / 2, r0)], 18, IRON, axis="z")
    for n in range(14):
        a = 2 * math.pi * n / 14
        d, z0 = np.array([math.cos(a), math.sin(a), 0]), deck
        for z1 in (deck + .30, top + .10 + .05 * (n % 3)):
            b.box(d * (rad(z0) + .02) + (0, 0, z0), d * (rad(min(z1, top)) + .02) + (0, 0, z1), .042, .010, IRON, up=d)
            z0 = z1
    b.lathe([(deck - .03, 0), (deck - .03, .34), (deck + .01, .37), (deck + .01, 0)][::-1][::-1], 18, IRON, axis="z")
    heap(b, SLAG, 0.0)
    b.box((low * .72 + .06, low * .72 + .06, 1.02), (low * .72 + .06, low * .72 + .06, 1.42), .24, .16, BOX, up=(1, 1, 0), chamfer=.015)       # switch box
    b.box((.68, .68, 1.02), (.80, .84, .0), .028, .028, IRON)
    return b


def heap(piece, kind, grow):
    """Slag of old magnesium bars: a lumpy heap that fills the basket."""
    r = np.random.default_rng(3)
    rows, n = 6, 18
    points = [(0, 0, 3.12 + grow)]
    for i in range(1, rows + 1):
        t = i / rows
        for s in range(n):
            a = 2 * math.pi * (s + .5 * (i % 2)) / n
            rr = (.60 + grow) * min(t * 1.15, 1) * r.uniform(.9, 1.06)
            z = 3.12 + grow - .20 * t ** 2 - (.55 if i == rows else 0) + r.uniform(-.055, .055) * (i < rows)
            points.append((rr * (.72 if i == rows else 1) * math.cos(a), rr * (.72 if i == rows else 1) * math.sin(a), z))
    faces = [(0, 1 + s, 1 + (s + 1) % n) for s in range(n)]
    for i in range(rows - 1):
        for s in range(n):
            faces.append((1 + i * n + s, 1 + (i + 1) * n + s, 1 + (i + 1) * n + (s + 1) % n, 1 + i * n + (s + 1) % n))
    piece.add(points, faces, kind)


def embers():
    e = dm.Piece("SM_VEL_DTH_Embers")
    heap(e, HOT, .025)
    return e


def fallen(source):
    """Knocked over by the salvo; one leg bent, the cage flat on its side."""
    m = source.moved(np.eye(4), "SM_VEL_DTH_BasketFallen")
    p = np.asarray(m.p)
    bend = np.clip((p[:, 2] - 1.2) / 2, 0, 1)
    p[:, 1] += .25 * bend ** 2
    p[:, 0] *= 1 - .18 * bend
    q = p @ dm.turn("y", 84)[:3, :3].T
    q = q @ dm.turn("x", 9)[:3, :3].T
    q[:, 2] = np.maximum(q[:, 2] - np.percentile(q[:, 2], 2), -.06 + .02 * np.sin(q[:, 0] * 9))
    q[:, 0] -= 1.2
    m.p = [tuple(v) for v in q]
    return m


def sign():
    s = dm.Piece("SM_VEL_DTH_Sign")
    s.box((0, 0, -.2), (.03, .02, 1.75), .09, .09, WOOD, up=(1, 0, 0), chamfer=.012)
    for n, z in enumerate((1.20, 1.45)):                          # two boards, not quite level
        s.box((.07, -.58, z + .02 * n), (.07, .58, z + .035 - .05 * n), .035, .235, BOARD, up=(0, 0, 1), chamfer=.008)
    return s


def box_hull(name, obj, lo=None, hi=None):
    co = np.array([v.co[:] for v in obj.data.vertices])
    lo, hi = co.min(0) if lo is None else np.array(lo), co.max(0) if hi is None else np.array(hi)
    piece = dm.Piece("UCX_%s_00" % name)
    piece.add([(x, y, z) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (max(lo[2], 0), hi[2])],
              [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)], 0)
    return dm.to_object(piece)


bpy.ops.wm.read_factory_settings(use_empty=True)
stand = basket()
pieces = [canister().moved(LIE), torn(), stand, embers(), sign()]
objects = [dm.to_object(p) for p in pieces]
dm.unwrap(objects, .0022)
lying = dm.to_object(fallen(stand), votes=dm.VOTES[stand.name])                               # same faces in the same order: takes the UV of the standing one
if len(lying.data.loops) != len(objects[2].data.loops):
    raise RuntimeError("fallen basket has other faces than the standing one")
lying.data.uv_layers.new(name="UVMap")
uv = np.empty(len(lying.data.loops) * 2, np.float32)
objects[2].data.uv_layers[0].data.foreach_get("uv", uv)
lying.data.uv_layers[0].data.foreach_set("uv", uv)
maps = dm.texel_maps(objects, 2048)
np.savez_compressed(OUT + "maps/hard.npz", **maps)
report = {"px_per_m": maps["px_per_m"], "used": float((maps["kind"] >= 0).mean())}
material = bpy.data.materials.new("Hard")
for o in objects + [lying]:
    o.data.materials.append(material)
    co = np.array([v.co[:] for v in o.data.vertices]) * 100
    report[o.name] = {"tris": dm.tris(o), "min_cm": co.min(0).round(1).tolist(), "max_cm": co.max(0).round(1).tolist()}
    hulls = []
    if "Canister" in o.name:
        hulls = [box_hull(o.name, o, (-1.55, -.55, 0), (1.95, .55, 1.15))]
    elif o.name.endswith("Basket"):
        hulls = [box_hull(o.name, o, (-.8, -.8, 0), (.8, .8, 3.0))]
    dm.export(OUT + "fbx/%s.fbx" % o.name, o, hulls)
    for h in hulls:
        bpy.data.objects.remove(h)
json.dump(report, open(OUT + "maps/hard.json", "w"), indent=1)
bpy.ops.wm.save_as_mainfile(filepath="V:/RR_Velbert/blender/death/vel_dth_hard.blend", compress=True)
print("REPORT", json.dumps(report))
