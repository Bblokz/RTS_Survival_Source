"""Latcher (sketch 06A), Mortar Bloom (14C) with its throwing tube, and the spore pod it throws. Used by build_units.py, which hands over its helpers with take()."""
import math

import bmesh
import bpy
import numpy as np

import rig_lib as R

V = lambda *a: np.array(a, float)
unit = lambda v: np.asarray(v, float) / np.linalg.norm(v)


def take(names):
    globals().update({k: names[k] for k in ("glass_level", "side_of", "round_dir", "with_turret", "DRAFT", "ARGS")})


# ------------------------------------------------------------------------------------------------ latcher
def latcher():
    """Small body high on six long thin legs of three parts that all bend the same way, so a closing leg curls round what is under it. Stretched, a leg reaches 5.1 m from
    the middle; the corner of a T-34's hull is 3.4 m away."""
    G = R.start("Latcher", ["Flesh", "Glass", "Bone"])
    lib = R.lib
    base, neck, half = 1.55, 2.44, V(.70, .70, .92)
    centre = V(0, 0, neck - .07 + half[2])
    _v, _f, edges, normals, offsets = G["icosahedron"](centre, half)
    rig = R.Rig()
    rig.add("body", "root", (0, 0, base))
    rig.add("head", "body", (0, 0, neck - .08))
    for number, angle in ((1, 32), (2, -32), (3, 90), (4, -90), (5, 148), (6, -148)):
        d = round_dir(angle)
        rig.leg(number, [d * .40 + V(0, 0, base), d * 1.45 + V(0, 0, 2.75), d * 2.42 + V(0, 0, 1.35), d * 2.62])
    rig.socket("Sting", "body", (0, 0, .60), pitch=-90)
    b = G["RealBody"]((-2.75, -2.75, .10), (2.75, 2.75, 4.40), .019, 3)
    b.ellipsoid((0, 0, base), (.40, .40, .17), k=.08)
    b.tube([(0, 0, 1.45), (0, 0, neck)], [.19, .19], k=.05)
    for i in range(6):                                                            # contractile sheath
        b.ellipsoid((0, 0, 1.75 + i * .115), (.31, .31, .064), k=.03)
    b.ellipsoid((0, 0, neck), (.40, .40, .09), k=.05)
    b.tube([(0, 0, base), (0, 0, 1.24), (0, 0, 1.12)], [.20, .13, .09], k=.10)     # the root of the sting
    for i, j in edges:
        path, r, _l = G["spread"]([i, (i + j) / 2, j], [.070, .038, .070], 9)
        b.tube(path, r, k=.035, vess=.5)
    pieces = []

    def add(piece, part, weights):
        piece.part = part
        pieces.append(R.weigh(piece, weights))
    for n, (names, (hip, knee, ankle, tip)) in enumerate(rig.legs):
        d = unit(V(tip[0], tip[1], 0))
        side = np.cross(d, V(0, 0, 1))
        out, down, last = unit(knee - hip), unit(ankle - knee), unit(tip - ankle)
        path, r, _l = G["spread"]([hip - out * .16, (hip + knee) / 2 + V(0, 0, .07), knee], [.125, .096, .088], 11)
        b.tube(path, r, k=.07, vess=.25)
        b.ellipsoid(hip + out * .04, (.150, .150, .135), k=.07)
        b.ellipsoid(knee, (.130, .130, .130), k=.05)
        path, r, _l = G["spread"]([knee, (knee + ankle) / 2 + d * .10, ankle], [.092, .070, .062], 11)
        b.tube(path, r, k=.05, vess=.25)
        b.ellipsoid(ankle, (.096, .096, .096), k=.045)
        end = ankle + (tip - ankle) * .84
        path, r, _l = G["spread"]([ankle, (ankle + end) / 2 + d * .06, end], [.066, .054, .046], 9)
        b.tube(path, r, k=.04, vess=.2)
        b.ellipsoid(end, (.066, .066, .062), k=.03)
        b.vessel(hip + V(0, 0, .12), lambda p, w=knee - hip: w, 1.2, .030, k=.03, branches=1, step=.05, wander=.3)
        b.vessel(knee + d * .09, lambda p, w=down: w, 1.2, .024, k=.03, branches=1, step=.05, wander=.3)
        horn = G["horn_relief"]
        add(G["tube"]("Bone", [end - last * .05, end + (tip - end) * .5 + d * .05, tip], [.050, .040, .005], 7, 6, horn(.15, n + 1), order=(.7, 1)), "claws", names[2])
        for c in (-1, 1):                                                         # two hooks beside it, to hold on with
            way = unit(d * .55 + side * c)
            add(G["tube"]("Bone", [end + V(0, 0, .01), end + way * .15 + V(0, 0, -.02), V(end[0], end[1], .015) + way * .23], [.040, .032, .004], 6, 5, horn(.15, 20 + n * 2 + c), order=(.7, 1)), "hooks", names[2])
        a = math.atan2(d[1], d[0]) + math.radians(29)                             # pin under the base plate, between two legs
        e = V(math.cos(a), math.sin(a), 0)
        add(G["tube"]("Bone", [e * .28 + V(0, 0, base - .02), e * .37 + V(0, 0, base - .24), e * .33 + V(0, 0, base - .44)], [.060, .042, .005], 6, 5, horn(.3, 40 + n), order=(.2, .4)), "pins", "body")
    for i in range(10):                                                           # pale whiskers under the collar
        a = (i + .5) / 10 * math.tau
        e = V(math.cos(a), math.sin(a), 0)
        add(G["tube"]("Bone", [e * .34 + V(0, 0, neck - .02), e * .60 + V(0, 0, neck + .02), e * .74 + V(0, 0, neck - .16), e * .72 + V(0, 0, neck - .40)], [.028, .026, .020, .004], 8, 4,
                      G["horn_relief"](.05, 60 + i), order=(.1, .4)), "whiskers", "head")
    add(G["tube"]("Bone", [V(0, 0, 1.24), V(.012, 0, .92), V(0, 0, .60)], [.080, .052, .004], 9, 7, G["horn_relief"](.2, 9), order=(.3, .6)), "claws", "body")
    for i in range(8):
        a = i / 8 * math.tau
        b.vessel((.30 * math.cos(a), .30 * math.sin(a), 1.66), lambda p: (0, 0, 1), .7, .024, k=.03, branches=1, step=.05, wander=.35)
    planes = (normals, offsets)
    keep = lambda c: G["inside_depth"](c, planes) < .012
    joints = np.array([q for _n, j in rig.legs for q in (j[1], j[2])])
    careful = lambda p: lib.smoothstep(.26, .13, np.min(np.linalg.norm(p[:, None] - joints[None], axis=2), axis=1))
    lean = lambda p: np.min([R.polyline_distance(p, q[1]) for q in rig.legs], axis=0)
    plain = lib.reduce_to
    lib.reduce_to = lambda obj, target: R.protect(obj, careful, target)
    flesh = G["flesh_body"](b, 8200, .26, 13, lambda p: np.clip(np.hypot(p[:, 0], p[:, 1]) / 2.6, 0, 1), keep=keep,
                            soft=lambda p: np.where(p[:, 2] > neck + .1, .55, np.clip(lean(p) / .12, .35, .8)), rope=(.055, .012))
    lib.reduce_to = plain
    flesh.part = "flesh"
    q = lib.coords(flesh.low)
    top = lib.smoothstep(neck - .20, neck + .02, q[:, 2]) * (np.hypot(q[:, 0], q[:, 1]) < .95)
    R.weigh(flesh, R.leg_weights(q, rig, (-.05, .16), (.20, .32), [.085, .065], dict(body=1 - top, head=top)))
    pieces.insert(0, flesh)
    glass = [[(lambda level=level: glass_level(centre, half * (1 if level < 2 else .985), level, .034), "head")] for level in range(4)]
    place = len({q.part for q in pieces})                                         # the split part comes after the others
    ribs = lambda radius: (lambda bones: R.bars(edges, radius, "Flesh", bones, place, radius < .065), "head", True)
    glass[2].append(ribs(.062)), glass[3].append(ribs(.069))
    return R.finish("Latcher", pieces, rig, 2048, .035, .12, .8, dict(flesh=(.46, .20, .11), ribs=(.45, 0, 0), claws=(.5, .28, .16), hooks=(.5, .3, 0), pins=(.5, .3, 0), whiskers=(.5, .25, 0)), DRAFT, glass,
                    pane_slots=["Glass"], split=("flesh", "ribs", lambda c: (c[:, 2] > neck + .16) & (np.hypot(c[:, 0], c[:, 1]) < .95)),
                    after=dict(head=dict(bone="head", centre_cm=R.ue(centre), radii_cm=[round(float(q) * 100, 2) for q in half]), textures_metres=1.0))


def every(d, part, a):
    return {"leg_%02d_%s" % (n, part): (side_of(d, n), a) for n in range(1, 7)}


def latcher_shots(d):
    if "--far" in ARGS:
        for k, yaw in enumerate((-40, 60, 180)):
            R.show(d, [(3, {}, (0, 0, 0), None)], "Latcher_far%d.png" % k, (0, 0, 2.2), 8, 15, yaw, high=800, wide=900, samples=12)
        return
    R.show(d, [(0, {}, (0, 0, 0), None)], "Latcher_rest.png", (0, 0, 2.0), 11, 24, -40, high=1100, wide=1200)
    R.show(d, [(0, {}, (0, 0, 0), None)], "Latcher_above.png", (0, 0, 1.6), 16, 58, -40, high=900, wide=1200)
    if "--quick" in ARGS:
        return
    R.show(d, [(0, dict(every(d, "b", 60), **every(d, "c", 40)), (0, -6, 0), None), (0, dict(every(d, "b", -60), **every(d, "c", -50)), (0, 0, 0), None),
               (0, dict(every(d, "a", 35), head=((0, 1, 0), 25)), (0, 6, 0), None)], "Latcher_bent.png", (0, 0, 2.0), 21, 20, 0, wide=1900, high=850)
    names = [b["name"] for b in d["bones"]]
    k = np.array(d["bones"][names.index("leg_01_b")]["at"]) * [.01, -.01, .01]
    for a, word in ((60, "in"), (-60, "out")):
        R.show(d, [(0, dict(every(d, "b", a), **every(d, "c", a)), (0, 0, 0), None)], "Latcher_knee_%s.png" % word, tuple(k), 3.4, 10, 110, wide=1000, high=1000)
    R.show(d, [(n, {}, (0, (n - 1.5) * 5.6, 0), None) for n in range(4)], "Latcher_levels.png", (0, 0, 1.9), 27, 28, 20, wide=1900, high=800)


# ------------------------------------------------------------------------------------------------ mortar bloom
def lying_capsid(centre, half):
    """The twenty-sided sac, a corner towards +X. Its corners, edges, faces, and the planes of the faces."""
    turn = R.turn((0, 1, 0), 90)
    v, f, e, _n, _d = R.G["icosahedron"](V(0, 0, 0), V(1, 1, 1))
    v = (v @ turn.T) * half + centre
    normals = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
    normals /= np.linalg.norm(normals, axis=1)[:, None]
    edges = sorted({tuple(sorted((int(t[i]), int(t[(i + 1) % 3])))) for t in f for i in range(3)})
    return v, [(v[i], v[j]) for i, j in edges], f, normals, (normals * v[f[:, 0]]).sum(1)


def lying_glass(centre, half, level, soft):
    """glass_level() builds with a corner on top; this one is laid down."""
    o = glass_level(V(0, 0, 0), V(half[2], half[1], half[0]) / 2, level, soft / 2)                # half as big, for which the test of the shell was made
    R.lib.set_coords(o, R.lib.coords(o) * 2 @ R.turn((0, 1, 0), 90).T + centre)
    return o


def star(at, out, size, seed):
    """The torn, glowing wound of the sketches."""
    G, lib = R.G, R.lib
    side = unit(np.cross(out, [1.0, 0, 0] if abs(out[0]) < .8 else [0, 1.0, 0]))
    other = np.cross(out, side)
    at = at + out * .02
    s = G["RealBody"](tuple(at - size * 1.35), tuple(at + size * 1.35), size / 34, 5)
    for i in range(6):
        t = i / 6 * math.tau + .3
        d = side * math.cos(t) + other * math.sin(t)
        long = size * (1.0 if i % 2 == 0 else .66)
        s.tube([at + out * .012, at + d * long * .5 + out * .016, at + d * long - out * size * .14], [size * .15, size * .096, size * .022], k=.014)
    s.keep_share = .01
    points, quads = s.mesh()
    low, high = lib.new_object("low", points, quads), lib.new_object("high", points, quads)
    lib.reduce_to(low, 380)
    p, n = lib.coords(high), lib.normals(high)
    height, vessel = G["skin_detail"](p, .12, seed)
    lib.set_coords(high, p + n * height[:, None])
    return G["Piece"]("Wound", low, high, 1.0, .5 * vessel, np.clip(1.05 - np.linalg.norm(p - at, axis=1) / (size * .9), .12, 1), 0, .5)


def mortar_bloom():
    """Soft hull: a cup with petals that carries the tube, a sac of pods behind it, six knobbly legs with splayed feet."""
    G = R.start("MortarBloom", ["Flesh", "Bone", "Wound", "Glass"])
    lib = R.lib
    base = 1.65
    rig = R.Rig()
    rig.add("body", "root", (0, 0, base))
    rig.add("tail_01", "body", (-.62, 0, 1.72))
    for number, angle in ((1, 36), (2, -36), (3, 82), (4, -82), (5, 125), (6, -125)):
        d = round_dir(angle)
        rig.leg(number, [d * .62 + V(0, 0, base), d * 2.05 + V(0, 0, 2.95), d * 2.78 + V(0, 0, 1.10), d * 2.98])
    socket = V(.12, 0, 2.30)
    rig.socket("TurretSocket", "body", socket)
    b = G["RealBody"]((-3.5, -3.6, -.12), (3.5, 3.6, 3.5), .032, 3)
    rng = np.random.default_rng(12)
    b.ellipsoid((.05, 0, 1.72), (.88, .80, .46), k=.2)
    b.ellipsoid((.05, 0, 1.36), (.52, .48, .32), k=.2)                            # a soft belly
    b.ellipsoid((.12, 0, 1.98), (.62, .62, .34), k=.15)
    b.ellipsoid((.12, 0, 2.38), (.45, .45, .27), k=.06, carve=True)               # the cup in which the tube turns
    pieces = []

    def add(piece, part, weights):
        piece.part = part
        pieces.append(R.weigh(piece, weights))
    for n, (names, (hip, knee, ankle, tip)) in enumerate(rig.legs):
        d = unit(V(tip[0], tip[1], 0))
        out, down = unit(knee - hip), unit(ankle - knee)
        b.ellipsoid(hip + out * .05, (.34, .34, .30), k=.16)
        for points, radii, count, lumps in (([hip - out * .2, (hip + knee) / 2 + V(0, 0, .10), knee], [.26, .172, .165], 11, 5), ([knee, (knee + ankle) / 2 + d * .12, ankle], [.165, .122, .122], 11, 4),
                                            ([ankle, (ankle + tip) / 2 + d * .05, tip + V(0, 0, .16)], [.122, .092, .105], 8, 2)):
            path, r, _l = G["spread"](points, radii, count)
            b.tube(path, r, k=.08, vess=.2)
            for c in range(lumps):                                                # knuckles
                j = 1 + int((c + .5) / lumps * (count - 2))
                b.ellipsoid(path[j] + rng.uniform(-.025, .025, 3), (r[j] * rng.uniform(1.18, 1.42),) * 3, k=.08)
        b.ellipsoid(knee, (.232, .232, .232), k=.08)
        b.ellipsoid(ankle, (.170, .170, .170), k=.07)
        a0 = math.atan2(d[1], d[0])
        ground = V(tip[0], tip[1], 0)
        for c in range(3):                                                        # a soft splayed foot
            a = a0 + (c - 1) * .85
            e = V(math.cos(a), math.sin(a), 0)
            b.tube([ground + V(0, 0, .16), ground + e * .27 + V(0, 0, .13), ground + e * .55 + V(0, 0, .05)], [.115, .080, .040], k=.05)
        b.vessel(hip + V(0, 0, .2), lambda p, w=knee - hip: w, 1.6, .055, k=.05, branches=2, step=.08, wander=.35)
        b.vessel(knee + d * .2, lambda p, w=down: w, 1.6, .045, k=.05, branches=2, step=.08, wander=.35)
    for i in range(8):
        a = i / 8 * math.tau
        b.vessel((.75 * math.cos(a), .7 * math.sin(a), 1.75), lambda p: (0, 0, 1), .8, .05, k=.05, branches=2, step=.08, wander=.4)
    joints = np.array([q for _n, j in rig.legs for q in (j[1], j[2])])
    careful = lambda p: lib.smoothstep(.50, .28, np.min(np.linalg.norm(p[:, None] - joints[None], axis=2), axis=1))
    plain = lib.reduce_to
    lib.reduce_to = lambda obj, target: R.protect(obj, careful, target)
    flesh = G["flesh_body"](b, 8600, .42, 41, lambda p: np.clip(np.hypot(p[:, 0], p[:, 1]) / 3.2, 0, 1), rope=(.09, .020))
    lib.reduce_to = plain
    q = lib.coords(flesh.low)
    w = R.leg_weights(q, rig, (-.05, .30), (.40, .62), [.16, .12], dict(body=1.0))
    foot = (q[:, 2] < .75) & (np.hypot(q[:, 0], q[:, 1]) > 1.9)                   # the toes lie further from the leg than its skin elsewhere
    near = np.argmin([np.linalg.norm(q[:, :2] - j[-1][:2], axis=1) for _n, j in rig.legs], axis=0)
    for bone in w:
        w[bone] = np.where(foot, 0.0, w[bone])
    for k, (names, _j) in enumerate(rig.legs):
        w[names[2]] = np.where(foot & (near == k), 1.0, w[names[2]])
    add(flesh, "flesh", w)
    pieces.insert(0, pieces.pop())
    # petals round the foot of the tube: a body of their own too
    cup = G["RealBody"]((-1.3, -1.45, 1.75), (1.6, 1.45, 2.85), .018, 9)
    for i in range(8):
        a = (i + .5) / 8 * math.tau
        e, root = V(math.cos(a), math.sin(a), 0), V(.12, 0, 0)
        across, big = V(-e[1], e[0], 0), 1 + .16 * (-1) ** i
        for w in (-1, 0, 1):                                                      # three strands side by side make a leaf
            cup.tube([root + e * .42 + across * .05 * w + V(0, 0, 2.02), root + e * .60 * big + across * .13 * w + V(0, 0, 2.34), root + e * .84 * big + across * .15 * w + V(0, 0, 2.47),
                      root + e * 1.05 * big + across * .09 * w + V(0, 0, 2.42), root + e * 1.16 * big + V(0, 0, 2.28)], [.09, .085, .070, .052, .022], k=.09)
        cup.vessel(root + e * .55 * big + V(0, 0, 2.40), lambda q, w=e: w, .55, .028, k=.03, branches=1, step=.05, wander=.25)
    petals = G["flesh_body"](cup, 1900, .30, 45, lambda p: np.clip(np.hypot(p[:, 0], p[:, 1]) / 1.4, .2, .7), rope=(.06, .012), soft=lambda p: .6 + 0 * p[:, 0])
    add(petals, "petals", "body")
    # the sac of pods: a body of its own, so that no leg pulls at it
    centre, half = V(-1.66, 0, 1.66), V(1.20, 1.06, 1.06)
    sac = G["RealBody"]((-3.2, -1.6, .0), (-.1, 1.6, 3.1), .028, 7)
    corners_, edges, faces, normals, offsets = lying_capsid(centre, half)
    sac.tube([(-.62, 0, 1.69), (-.45, 0, 1.72), (-.25, 0, 1.72)], [.40, .36, .34], k=.18)
    for i, j in edges:
        path, r, _l = G["spread"]([i, (i + j) / 2 * .985 + centre * .015, j], [.128, .072, .128], 9)
        sac.tube(path, r, k=.07, vess=.5)
    first = corners_[int(np.argmax(corners_[:, 0]))]                              # flesh of the neck creeps along the five ribs that leave it
    for i, j in edges:
        for one, two in ((i, j), (j, i)):
            if np.linalg.norm(one - first) < 1e-6:
                sac.tube([one, one + (two - one) * .30, one + (two - one) * .62], [.26, .17, .08], k=.12, vess=.5)
    middles = corners_[faces].mean(1)
    face = int(np.argmax(normals @ unit(V(-.45, -.45, .77))))
    out = normals[face]
    for c in corners_[faces[face]]:                                               # one window has grown shut; there the wound is
        sac.tube([middles[face] - out * .02, middles[face] + (c - middles[face]) * .55 - out * .02, c], [.25, .19, .12], k=.12)
    low_places = sorted([q for q in corners_ if q[2] < centre[2] - .1] + [(i + j) / 2 for i, j in edges if max(i[2], j[2]) < centre[2] + .1], key=lambda q: q[2])[:8]
    for i, q in enumerate(low_places):                                            # roots that hang from the ribs to the street; braced they rest on it
        e = unit(V(q[0] - centre[0], q[1] - centre[1], 0) + V(1e-4, 0, 0))
        sac.tube([q, q + e * .22 + V(0, 0, -.30), q + e * (.34 + .12 * (i % 2)) + V(0, 0, -.56)], [.16, .10, .04], k=.10, vess=.3)
    planes = (normals, offsets)
    skin = G["flesh_body"](sac, 2750, .36, 43, lambda p: np.clip((-p[:, 0]) / 3.2, 0, 1), rope=(.08, .017), keep=lambda c: G["inside_depth"](c, planes) < .015)
    q = lib.coords(skin.low)
    hold = lib.smoothstep(-.42, -.82, q[:, 0])
    add(skin, "sac", dict(body=1 - hold, tail_01=hold))
    add(star(middles[face] + out * .205, out, .36, 9), "wound", "tail_01")
    for i in range(5):                                                            # horns on the back of the hull, where the sac hangs on
        a = math.radians(180 + (i - 2) * 26)
        e = V(math.cos(a), math.sin(a), 0)
        add(G["tube"]("Bone", [e * .62 + V(0, 0, 1.98), e * .88 + V(0, 0, 2.22), e * 1.02 + V(0, 0, 2.52)], [.095, .070, .008], 7, 6, G["horn_relief"](.3, 70 + i), order=(.3, .6)), "horns", "body")
    glass = [[(lambda level=level: lying_glass(centre, half * (1 if level < 2 else .985), level, .05), "tail_01")] for level in range(4)]
    place = len({q.part for q in pieces})
    ribs = lambda radius: (lambda base: R.bars(edges, radius, "Flesh", base, place, radius < .095), "tail_01", True)
    glass[2].append(ribs(.090)), glass[3].append(ribs(.100))
    middle_of = middles[face]

    def on_ribs(c):
        near = np.min([R.polyline_distance(c, [i, j]) for i, j in edges], axis=0)
        return (near < .20) & (c[:, 0] < -.95) & (np.linalg.norm(c - middle_of, axis=1) > .62) & (c[:, 2] > .85)
    return R.finish("MortarBloom", pieces, rig, 2048, .055, .2, 1.1, dict(flesh=(.45, .19, .06), petals=(.42, .17, .05), sac=(.45, .24, .12), ribs=(.45, 0, 0), horns=(.5, .25, .12), wound=(.5, .2, 0)), DRAFT, glass,
                    pane_slots=["Glass"], split=("sac", "ribs", on_ribs),
                    after=dict(textures_metres=1.6, pods=True, head=dict(bone="tail_01", centre_cm=R.ue(centre), radii_cm=[108.0, 108.0, 108.0])))


def mortar_bloom_shots(d):
    R.show(with_turret(d, "MortarBloom_Tube", 0), [(0, {}, (0, 0, 0), None)], "MortarBloom_full.png", (0, 0, 2.3), 16, 24, -60, high=1100, wide=1300)
    R.show(with_turret(d, "MortarBloom_Tube", 0), [(0, {}, (0, 0, 0), None)], "MortarBloom_full_back.png", (0, 0, 2.3), 16, 32, 215, high=1100, wide=1300)
    R.show(d, [(0, {}, (0, 0, 0), None)], "MortarBloom_rest.png", (0, 0, 1.6), 13, 28, -40, high=1000, wide=1300)
    if "--quick" in ARGS:
        return
    R.show(d, [(0, dict(every(d, "b", 60), **every(d, "c", 40)), (0, -7.5, 0), None), (0, dict(every(d, "b", -60), **every(d, "c", -50)), (0, 0, 0), None),
               (0, dict(every(d, "a", 35), tail_01=((0, 0, 1), 25)), (0, 7.5, 0), None)], "MortarBloom_bent.png", (0, 0, 1.9), 25, 22, 0, wide=1900, high=850)
    names = [b["name"] for b in d["bones"]]
    k = np.array(d["bones"][names.index("leg_01_b")]["at"]) * [.01, -.01, .01]
    for a, word in ((60, "in"), (-60, "out")):
        R.show(d, [(0, dict(every(d, "b", a), **every(d, "c", a * .7)), (0, 0, 0), None)], "MortarBloom_knee_%s.png" % word, tuple(k), 4.6, 12, 110, wide=1000, high=1000)
    R.show(d, [(n, {}, (0, (n - 1.5) * 6.8, 0), None) for n in range(4)], "MortarBloom_levels.png", (0, 0, 1.6), 31, 30, 200, wide=1900, high=800)


LEAN = 50.0                                                                       # degrees the tube points up while the turret's pitch is 0, as the quill leans


def mortar_tube():
    G = R.start("MortarBloom_Tube", ["Flesh", "Bone"])
    lib = R.lib
    axis = V(math.cos(math.radians(LEAN)), 0, math.sin(math.radians(LEAN)))
    side = V(0, 1, 0)
    up = np.cross(axis, side)
    at = lambda s, a=0.0, r=0.0: axis * s + (side * math.cos(a) + up * math.sin(a)) * r
    rig = R.Rig()
    rig.add("B_Turret", "root", (0, 0, 0)), rig.add("B_Gun", "B_Turret", (0, 0, .10)), rig.add("B_Barrel", "B_Gun", at(2.95))
    rig.socket("Muzzle", "B_Barrel", at(3.78), pitch=LEAN)
    b = G["RealBody"]((-.8, -1.3, -.5), (3.5, 1.3, 3.9), .025, 5)
    b.ellipsoid((0, 0, .04), (.47, .47, .34), k=.1)                               # ball that sits in the hull's cup
    b.tube([V(0, 0, .05), at(.45), at(.80)], [.42, .38, .40], k=.12)
    b.tube([at(.7), at(3.0)], [.335, .305], k=.04)
    for i in range(9):                                                            # contractile sheath of beaded rings
        s, r = .80 + i * .255, .475 - i * .009
        for j in range(14):
            a = (j + .5 * (i % 2)) / 14 * math.tau
            b.ellipsoid(at(s, a, r - .105), (.142, .142, .142), k=.035)
    for j in range(6):                                                            # six-cornered plate behind the mouth
        a, a2 = j / 6 * math.tau, (j + 1) / 6 * math.tau
        b.tube([at(3.12), at(3.12, a, .68)], [.32, .20], k=.14)
        b.tube([at(3.12, a, .66), at(3.12, a2, .66)], [.155, .155], k=.10)
        b.vessel(at(.9, a, .5), lambda p: axis, 2.0, .05, k=.05, branches=2, step=.07, wander=.3)
        b.vessel(at(.12, a + .4, .42), lambda p: axis, 2.6, .062, k=.04, branches=3, step=.07, wander=.45)      # thick veins that come up out of the socket
        a3 = a + math.radians(12)                                                 # sinews that pull the sheath together
        b.tube([at(.30, a3, .36), at(.80, a3, .56), at(1.6, a3, .57), at(2.4, a3, .56), at(3.05, a3, .60)], [.07, .062, .050, .055, .08], k=.03, vess=.6)
    b.tube([at(3.05), at(3.40)], [.42, .37], k=.12)
    for j in range(6):                                                            # the mouth: six leaves peeled back
        a = j / 6 * math.tau
        b.vessel(at(3.30, a + .1, .36), lambda p, q=at(0, a, 1): q + axis * .4, .65, .032, k=.03, branches=2, step=.05, wander=.3)
        for w in (-1, 0, 1):
            b.tube([at(3.25, a + .24 * w, .33), at(3.56, a + .27 * w, .40), at(3.80, a + .23 * w, .60), at(3.88, a + .13 * w, .84), at(3.78, a, 1.02)], [.12, .105, .085, .065, .028], k=.08)
    b.capsule(at(2.95), at(3.95), .20, .31, k=.04, carve=True)
    pieces = []
    share = lambda q: np.clip((q @ axis - .85) / 2.0, 0, 1)
    flesh = G["flesh_body"](b, 5200, .40, 47, lambda p: np.clip(p @ axis / 3.8, 0, 1), rope=(.070, .023))
    flesh.part = "flesh"
    w = share(lib.coords(flesh.low))
    pieces.append(R.weigh(flesh, dict(B_Gun=1 - w, B_Barrel=w)))
    for j in range(6):
        a = (j + .5) / 6 * math.tau
        horn = G["tube"]("Bone", [at(3.10, a, .55), at(3.44, a, .84), at(3.80, a, .92), at(4.12, a, .84)], [.110, .086, .056, .005], 9, 7, G["horn_relief"](.25, 80 + j), order=(.6, 1))
        horn.part = "horns"
        pieces.append(R.weigh(horn, "B_Barrel"))
    noise = lib.Noise(61, 1.5, 2) if hasattr(lib, "Noise") else G["Noise"](61, 1.5, 2)

    def pale(q, vessel):
        """Purple at the socket, pale lilac at the mouth. The purple reaches up in tongues, and the veins stay purple."""
        streaks = noise(np.stack([q @ axis * .45, q @ side * 2.2, q @ up * 2.2], -1))
        return np.clip(lib.smoothstep(.6, 3.1, q @ axis + .55 * streaks) * (1 - .65 * np.clip(vessel * 1.3, 0, 1)), 0, .92)
    return R.finish("MortarBloom_Tube", pieces, rig, 1024, .05, .2, .38, dict(flesh=(.45, .20, .12), horns=(.5, .25, .14)), DRAFT, after=dict(textures_metres=1.6, pale=True), pale=pale)


def mortar_tube_shots(d):
    back = lambda x: (lambda a: (-math.cos(a) * x, 0, -math.sin(a) * x))(math.radians(LEAN))
    R.show(d, [(0, {}, (0, -2.6, .5), None), (0, {}, (0, 0, .5), {"B_Barrel": back(.55)}), (0, {}, (0, 2.6, .5), {"B_Barrel": back(-.3)})], "MortarBloom_Tube_squeezed.png", (1.2, 0, 1.9), 12, 14, 40, wide=1800, high=900)
    R.show(d, [(n, {}, (0, (n - 1.5) * 2.4, .5), None) for n in range(4)], "MortarBloom_Tube_levels.png", (1.2, 0, 1.9), 14, 25, 20, wide=1800, high=800)


# ------------------------------------------------------------------------------------------------ the pod
def spore_pod():
    """Flies along +X, its middle in the origin, threads of slime behind it."""
    G = R.start("SporePod", ["Flesh"])
    lib = R.lib
    r = .29
    b = G["RealBody"]((-1.0, -.6, -.6), (.8, .6, .6), .014, 2)
    b.tube([V(-r * .6, 0, 0), V(r * .6, 0, 0)], [r, r * .78], k=.1)
    for i in range(24):
        z = 1 - 2 * (i + .5) / 24
        a, w = i * math.pi * (3 - 5 ** .5), math.sqrt(1 - z * z)
        b.ellipsoid(V(math.cos(a) * w * 1.25, math.sin(a) * w, z) * r * .95, (r * .27,) * 3, k=.035)
    pieces = []
    for i in range(5):
        a = i / 5 * math.tau
        e = V(0, math.cos(a), math.sin(a))
        q = G["tube"]("Flesh", [V(-r * .5, 0, 0) + e * r * .45, V(-r * 1.7, 0, 0) + e * r * .55, V(-r * 2.7, 0, 0) + e * r * .35, V(-r * (3.5 + .5 * (i % 2)), 0, .02) + e * r * .5], [.075, .045, .026, .003], 7, 5,
                      G["skin_relief"](.12, 90 + i), order=(.6, 1))
        q.part = "threads"
        pieces.append(R.weigh(q, "root"))
    flesh = G["flesh_body"](b, 1700, .20, 53, lambda p: np.clip(.5 - p[:, 0], 0, 1), rope=(.05, .010))
    flesh.part = "flesh"
    pieces.insert(0, R.weigh(flesh, "root"))
    return R.finish("SporePod", pieces, R.Rig(), 512, .03, .10, .5, dict(flesh=(.45, .20, .09), threads=(.5, .3, 0)), DRAFT, after=dict(static=True, textures_metres=.6))


def spore_pod_shots(d):
    R.show(d, [(n, {}, (0, (n - 1.5) * 1.3, .8), None) for n in range(4)], "SporePod_levels.png", (-.2, 0, .8), 6, 15, 40, wide=1600, high=600)


BUILDS = dict(Latcher=latcher, MortarBloom=mortar_bloom, MortarBloom_Tube=mortar_tube, SporePod=spore_pod)
SHOTS = dict(Latcher=latcher_shots, MortarBloom=mortar_bloom_shots, MortarBloom_Tube=mortar_tube_shots, SporePod=spore_pod_shots)
