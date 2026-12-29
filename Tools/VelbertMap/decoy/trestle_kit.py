"""The timber trestle that carries ring 2 over the notch of stair s2 (decision of main, 29 December; numbers of `bridges`: V:/RR_Velbert/bridges/s2_trestle.txt).

Posts more than 3.5 m from the stair axis, nothing between its walls, nothing below z 861 over the stair (its landing lies at z 540).
Map x of the parts; the ring runs north-south here."""
import os
import sys

import numpy

sys.path[:0] = [os.path.dirname(os.path.abspath(__file__)), "V:/RR_Velbert/terrain"]
from kitlib import *  # noqa: E402

import decoy_layout as DL  # noqa: E402

X0 = 4100.0
START, END = 3400.0, 4700.0
BENTS = (3425.0, 3645.0, 3780.0, 3905.0, 4668.0)
AXIS = 4293.0                                                                     # of the stair where the ring crosses
CX, CY = DL.CENTRE[2]


def ring_y(x):
    return CY - DL.RING_E * DL.S[2] * math.sqrt(1 - ((x - CX) / (DL.RING_N * DL.S[2])) ** 2)


Y0 = ring_y(X0)
Z = numpy.load("V:/RR_Velbert/terrain/gen/height.npy")


def ground(d, s):
    """Metres against the hill under the point d north, s east of the origin."""
    q, c = (50400 - X0 - d * 100) / 100, (Y0 + s * 100 + 50400) / 100
    i, j = int(q), int(c)
    a, b = q - i, c - j
    return float((Z[i, j] * (1 - a) + Z[i + 1, j] * a) * (1 - b) + (Z[i, j + 1] * (1 - a) + Z[i + 1, j + 1] * a) * b - DL.HILL) / 100


def mid(d):
    return (ring_y(X0 + d * 100) - Y0) / 100


def trestle():
    k = Kit(2950)
    k.age, r = .55, k.rng
    P = lambda d, off, z: V(mid(d) + off, d, z)                                    # noqa: E731
    a, b = (START - X0) / 100, (END - X0) / 100
    bents = [(x - X0) / 100 for x in BENTS]
    span0, span1 = bents[3], bents[4]
    # deck: old planks across with uneven ends, some new, one doubled over a hole
    d = a
    while d < b:
        w = r.uniform(.19, .27)
        z = -.045 + r.uniform(-.012, .012)
        k.board(P(d, -r.uniform(1.62, 1.95), z), P(d, r.uniform(1.62, 1.9), z), w, .055, (0, 0, 1), r.choice(("old0", "old1", "old3", "tar0", "tar1", "new0", "red", "lime")))
        d += w + r.uniform(.01, .05)
    for x, off in ((-1.9, -1.5), (1.6, 1.45), (3.9, -1.5)):
        k.board(P(x, off - .35, -.005), P(x + .1, off + .35, -.005), .42, .04, (0, 0, 1), "new2")
    # stringers: telegraph poles, side by side over the bents
    for off in (-1.3, -.55, .55, 1.3):
        for q, (u, v) in enumerate(zip(bents, bents[1:])):
            o = off + .07 * (q % 2)
            k.pole(P(u - .35, o, -.20), P(v + .3, o + r.uniform(-.03, .03), -.20), .115, .10, r.choice(("pole_tar", "pole_old", "pole_new", "pole_tar")))
    for off in (-.93, .93):                                                       # flat iron under the long span
        k.board(P(span0 - .9, off, -.30), P(span1 + .1, off, -.30), .16, .045, (0, 0, 1), "ends", u0=.6)
    for q, u in enumerate(bents):
        k.board(P(u, -1.85 - r.uniform(0, .25), -.42), P(u + r.uniform(-.04, .04), 1.85 + r.uniform(0, .2), -.42), .22, .20, (0, 0, 1), "beam_old" if q != 3 else "beam_new")
        feet = []
        for off in (-1.45, 0.0, 1.45):
            foot = off * 1.3
            z = ground(u, mid(u) + foot)
            if z > -.75:                                                          # the bank is right below: old sleepers instead of a post
                if z < -.45:
                    k.board(P(u, off - .5, -.56), P(u, off + .5, -.56), .26, .14, (0, 0, 1), "beam_old")
                continue
            k.pole(P(u, foot, z - .8), P(u, off, -.42), .15, .12, r.choice(("pole_tar", "pole_old", "pole_new")))
            k.board(P(u - .3, foot - .02, z + .03), P(u + .22, foot, z + .05), .30, .10, (0, 0, 1), "old2")
            feet.append((off, foot, z))
            if z < -2 and r.random() < .7:                                        # a fresh piece nailed over a crack
                h = lerp(z, -.4, r.uniform(.35, .6))
                k.board(P(u - .17, lerp(foot, off, .4), h - .45), P(u - .17, lerp(foot, off, .6), h + .45), .16, .05, (0, -1, 0), "new1")
        if len(feet) >= 2:
            (o0, f0, z0), (o1, f1, z1) = feet[0], feet[-1]
            k.board(P(u + .19, f0, z0 + .35), P(u + .19, o1, -.6), .17, .045, (0, 1, 0), "old1")
            k.board(P(u - .19, f1, z1 + .35), P(u - .19, o0, -.6), .17, .045, (0, 1, 0), "new0" if q % 2 else "red")
            if min(z0, z1) < -2.6:
                k.board(P(u - .24, f0, lerp(z0, -.4, .5)), P(u - .24, f1, lerp(z1, -.4, .5) + .1), .17, .05, (0, 1, 0), "old3")
    # along the track: braces on the slope, knees under the long span that stay short of the stair's walls
    for off in (-1.62, 1.62):
        z = ground(bents[2], mid(bents[2]) + off)
        k.board(P(bents[2], off, z + .5), P(span0, off, -.7), .17, .05, (1, 0, 0), r.choice(("old0", "new1")))
        k.board(P(bents[1], off, -.6), P(bents[2], off, z + .4), .16, .05, (1, 0, 0), "old1")
        k.pole(P(span0, off * .8, -1.55), P(span0 + 1.15, off * .8, -.34), .07, .065, "pole_new", sides=6)
    # handrails, one place mended with rope
    for side in (-1, 1):
        last = None
        for q in range(6):
            u = lerp(a + .6, b - .6, q / 5)
            p = P(u, side * 1.88, .95 + r.uniform(-.06, .06))
            k.pole(P(u, side * 1.88, -.30), p, .05, .045, r.choice(("pole_old", "pole_new")), sides=6)
            if last is not None and (side < 0 or q != 3):
                k.board(last, p, .11, .035, (1, 0, 0), r.choice(("old1", "old0", "new2")))
            elif last is not None:
                k.rope(last, p, .18, .018)
            last = p
    return k, ((Y0 - CY) / 100, (X0 - CX) / 100)


def check():
    """What `bridges` asked for, on the finished mesh."""
    k, _ = trestle()
    over = [p for p in k.v if abs(p[1] * 100 + X0 - AXIS - (p[0] * 100) * .087) < 340]
    posts = [p for p in k.v if p[2] < -.75]
    print("TRESTLE lowest point over the stair z %.0f (must be over 861); posts and braces stay %.2f m from the axis (over 3.5); %d tris" % (
        900 + 100 * min(p[2] for p in over), min(abs(p[1] * 100 + X0 - AXIS - p[0] * 100 * .087) for p in posts) / 100, k.triangles()))


if __name__ == "__main__":                                                        # picture on the real ground: trestle_kit.py -- <out name>
    import bpy

    import lie_kit as LK
    import preview as PV
    check()
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    k, _ = trestle()
    PV.mesh(k, "SM_trestle")
    for name, (q, at) in LK.ring_arcs(2).items():
        PV.mesh(q, "SM_" + name, 0, (at[1] - (X0 - CX) / 100, -(at[0] - (Y0 - CY) / 100), 0))
    PV.ground()
    f = bpy.data.objects["Field"]
    m, n = f.data.materials[0], 61
    bpy.data.objects.remove(f)
    me = bpy.data.meshes.new("Notch")
    pts = [(d, -s, ground(d, s)) for d in (i * .6 - 18 for i in range(n)) for s in (j * .6 - 18 for j in range(n))]
    me.from_pydata(pts, [], [(i * n + j, i * n + j + 1, (i + 1) * n + j + 1, (i + 1) * n + j) for i in range(n - 1) for j in range(n - 1)])
    me.materials.append(m)
    bpy.context.scene.collection.objects.link(bpy.data.objects.new("Notch", me))
    out = sys.argv[sys.argv.index("--") + 1]
    PV.shoot("V:/RR_Velbert/decoy/pics/%s_play.jpg" % out, "play", "night", [])
    PV.shoot("V:/RR_Velbert/decoy/pics/%s_near.jpg" % out, "near", "night", [], (0, 0, -1))
    PV.shoot("V:/RR_Velbert/decoy/pics/%s_side.jpg" % out, "side", "day", [], (0, 0, -1.5))
    PV.shoot("V:/RR_Velbert/decoy/pics/%s_west.jpg" % out, "close", "day", [], (0, 1.5, -1.5))
