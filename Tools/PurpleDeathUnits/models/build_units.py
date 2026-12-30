"""Rigged models of the Purple Death units, from their sketches.

    blender --background --factory-startup -t 4 --python build_units.py -- Crawler [--draft] [--shots-only]

Writes Saved/PurpleFaction/units/models: Meshes/<Unit>.json (points, weights, bones, four detail levels), Textures/, Previews/. Agreement: Saved/PurpleFaction/units/CONTRACT.md
"""
import json
import math
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import numpy as np

import rig_lib as R

ARGS = sys.argv[sys.argv.index("--") + 1:]
UNIT, DRAFT = ARGS[0], "--draft" in ARGS
ONLY_SHOTS = "--shots-only" in ARGS
V = lambda *a: np.array(a, float)
round_dir = lambda degrees: V(math.cos(math.radians(degrees)), math.sin(math.radians(degrees)), 0)


def glass_level(centre, half, level, soft):
    """The head at a detail level: rounded edges, chamfered edges, then twenty bare panes."""
    G, lib = R.G, R.lib
    if level == 0:
        return G["glass_shell"](centre, half, soft)
    import bmesh
    v, f, _e, _n, _d = G["icosahedron"](centre, half)
    bm = bmesh.new()
    corners = [bm.verts.new(q) for q in v]
    for t in f:
        bm.faces.new([corners[i] for i in t])
    if level == 1:
        bmesh.ops.bevel(bm, geom=bm.edges[:] + bm.verts[:], offset=soft, offset_type="OFFSET", segments=1, profile=0.5, affect="EDGES", clamp_overlap=True)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    mesh = bpy.data.meshes.new("glass%d" % level)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("glass%d" % level, mesh)
    bpy.context.collection.objects.link(obj)
    lib.unwrap(obj, margin=.01, angle=20)
    return obj


# ------------------------------------------------------------------------------------------------ crawler
def crawler():
    G = R.start("Crawler", ["Flesh", "Glass", "Bone"])
    lib = R.lib
    env = G["sketch_names"](G["SKETCH"] + "04_crawlers/crawlers.py", "\nwhich = sys.argv")
    strands, bodies = [], []
    G["catch"](env, strand=lambda pts, radii, mat, name="": strands.append((pts, radii, mat.name)), sculpt=lambda name, body, mat: bodies.append(body))
    G["catch"](env, solid=lambda *a, **k: None)
    G["finer"](.0125, (-1.15, -1.15, .15), (1.15, 1.15, 3.15))
    env["phage"](0.0, 0, 1)
    lib.Body = G["RealBody"]
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    b = bodies[0]
    base, neck, size = .62, 1.28, 1.3
    old, half = V(0, 0, neck + .5), V(.44, .44, .56) * size
    centre = V(0, 0, neck - .06 + half[2])
    _v, _f, _e, normals, offsets = G["icosahedron"](centre, half)
    rig = R.Rig()
    rig.add("body", "root", (0, 0, base))
    rig.add("head", "body", (0, 0, 1.12))
    # legs: front, middle, rear; odd numbers are the left side (Blender +Y)
    order = [(1, 34), (2, -34), (3, 90), (4, -90), (5, 147), (6, -147)]
    for number, angle in order:
        d = round_dir(angle)
        rig.leg(number, [d * .30 + V(0, 0, base), d * .83 + V(0, 0, 1.12), d * 1.24])
    rig.socket("Sting", "body", (0, 0, .15), pitch=-90)
    pieces, small = [], []
    for pts, radii, _mat in strands:
        pts = [np.array(q) for q in pts]
        if len(radii) == 3 and abs(radii[0] - .06) < 1e-6 and abs(radii[2] - .06) < 1e-6:      # a seam rib of the head
            path, r, _l = G["spread"]([centre + (q - old) * size for q in pts], [q * size for q in (.046, .023, .046)], 9)
            b.tube(path, r, k=.026, vess=.5)
        elif abs(radii[0] - .022) < 1e-6:                                         # whisker of the collar
            small.append(R.weigh(G["tube"]("Flesh", pts, [q * 1.15 for q in radii], 5, 4, G["skin_relief"](.12, 40), order=(.1, .4)), "head"))
        elif abs(radii[0] - .05) < 1e-6 and len(pts) == 2:                        # injector pin
            small.append(R.weigh(G["tube"]("Bone", pts, radii, 3, 5, G["horn_relief"](.3, 3), order=(.1, .4)), "body"))
    print("SMALL", len(small))
    for n, (_names, (hip, knee, tip)) in enumerate(rig.legs):
        out, down = (knee - hip) / np.linalg.norm(knee - hip), (tip - knee) / np.linalg.norm(tip - knee)
        middle = (hip + knee) / 2 + V(0, 0, .05)
        path, r, _l = G["spread"]([hip - out * .12, middle, knee], [.115, .088, .082], 9)
        b.tube(path, r, k=.07, vess=.25)
        b.ellipsoid(hip + out * .02, (.135, .135, .12), k=.07)                    # the swelling out of which the leg grows
        b.ellipsoid(knee, (.120, .120, .120), k=.05)
        b.tube([knee, knee + down * .11, knee + down * .20], [.10, .092, .072], k=.05)      # the skin ends as a cuff on the claw
        a, c = hip + V(0, 0, .09), knee
        b.vessel(a, lambda p, w=c - a: w, .5, .03, k=.03, branches=1, step=.05, wander=.25)
        side = np.cross(down, [0, 0, 1.0])
        outward = np.cross(side, down)
        outward *= np.sign(outward @ (knee - V(0, 0, knee[2]))) / np.linalg.norm(outward)
        claw = G["tube"]("Bone", [knee + down * .06, knee + (tip - knee) * .5 + outward * .085, tip], [.074, .060, .005], 11, 8, G["horn_relief"](.16, n + 1), order=(.6, 1))
        claw.part = "claws"
        pieces.append(R.weigh(claw, rig.legs[n][0][1]))
    for i in range(9):                                                            # vessels climb the tail
        a = i / 9 * math.tau
        b.vessel((.3 * math.cos(a), .3 * math.sin(a), .66), lambda p: (0, 0, 1), .55, .026, k=.03, branches=1, step=.05, wander=.35)
    sting = G["tube"]("Bone", [V(0, 0, .56), V(.012, 0, .36), V(0, 0, .15)], [.075, .05, .004], 7, 7, G["horn_relief"](.25, 9), order=(.3, .6))
    sting.part = "claws"
    pieces.append(R.weigh(sting, "body"))
    for q in small:
        q.part = "small"
        pieces.append(q)
    planes, neck_soft = (normals, offsets), lambda p: np.where(p[:, 2] > neck + .1, .55, np.where(np.hypot(p[:, 0], p[:, 1]) > .45, .7, .8))
    keep = lambda c: G["inside_depth"](c, planes) < .012
    knees = np.array([q[1][1] for q in rig.legs])
    careful = lambda p: lib.smoothstep(.24, .13, np.min(np.linalg.norm(p[:, None] - knees[None], axis=2), axis=1))
    plain = lib.reduce_to
    lib.reduce_to = lambda obj, target: R.protect(obj, careful, target)
    flesh = G["flesh_body"](b, 6700, .26, 11, lambda p: np.clip(np.hypot(p[:, 0], p[:, 1]) / 1.3, 0, 1), keep=keep, soft=neck_soft, rope=(.055, .013))
    lib.reduce_to = plain
    flesh.part = "flesh"
    q = lib.coords(flesh.low)
    top = lib.smoothstep(1.02, 1.20, q[:, 2])
    R.weigh(flesh, R.leg_weights(q, rig, (-.05, .15), (.20, .34), [.075], dict(body=1 - top, head=top)))
    pieces.insert(0, flesh)
    glass = [[(lambda level=level: glass_level(centre, half * (1 if level < 2 else .985), level, .034), "head")] for level in range(4)]
    ribs = lambda radius: (lambda base: R.bars(_e, radius, "Flesh", base, 3, radius < .055), "head", True)      # part 3: the ribs, see split
    glass[2].append(ribs(.052)), glass[3].append(ribs(.058))
    return R.finish("Crawler", pieces, rig, 1024, .032, .10, .7, dict(flesh=(.44, .22, .065), ribs=(.45, 0, 0), claws=(.5, .27, .17), small=(.5, 0, 0)), DRAFT, glass, pane_slots=["Glass"],
                    split=("flesh", "ribs", lambda c: c[:, 2] > neck + .14),
                    after=dict(head=dict(bone="head", centre_cm=R.ue(centre), radii_cm=[round(float(q) * 100, 2) for q in half]), textures_metres=1.0))


def crawler_shots(d):
    rest = {}
    side = lambda n: (lambda v: tuple(np.cross(v / np.linalg.norm(v), [0, 0, 1])))(np.array(d["bones"][[b["name"] for b in d["bones"]].index("leg_%02d_b" % n)]["at"]) * [1, -1, 0])
    knee = lambda a: {"leg_%02d_b" % n: (side(n), a) for n in range(1, 7)}
    hip = lambda a: {"leg_%02d_a" % n: (side(n), a) for n in range(1, 7)}
    R.show(d, [(0, rest, (0, 0, 0), None)], "Crawler_rest.png", (0, 0, 1.3), 6.2, 24, -40, high=1100, wide=1200)
    R.show(d, [(0, knee(60), (0, -3.4, 0), None), (0, knee(-60), (0, 0, 0), None), (0, hip(45), (0, 3.4, 0), None)], "Crawler_bent.png", (0, 0, 1.2), 11.5, 20, 0, wide=1800, high=800)
    R.show(d, [(0, dict(hip(-35), head=((0, 1, 0), 30)), (0, -3.4, 0), None), (0, dict(knee(30), **{"leg_01_a": ((0, 0, 1), 35), "leg_02_a": ((0, 0, 1), -35)}, head=((1, 0, 0), -30)), (0, 0, 0), None)], "Crawler_bent2.png", (0, -1.7, 1.2), 9, 28, -20, wide=1600, high=900)
    names = [b["name"] for b in d["bones"]]
    k = np.array(d["bones"][names.index("leg_01_b")]["at"]) * [.01, -.01, .01]
    R.show(d, [(0, knee(a), (0, 0, 0), None) for a in (0,)], "Crawler_knee.png", tuple(k), 2.0, 20, 60, wide=900, high=900, grid=True)
    R.show(d, [(0, knee(60), (0, 0, 0), None)], "Crawler_knee_in.png", tuple(k), 2.0, 10, 110, wide=900, high=900)
    R.show(d, [(0, knee(-60), (0, 0, 0), None)], "Crawler_knee_out.png", tuple(k), 2.0, 10, 110, wide=900, high=900)
    R.show(d, [(n, rest, (0, (n - 1.5) * 2.9, 0), None) for n in range(4)], "Crawler_levels.png", (0, 0, 1.2), 15, 30, 0, wide=1900, high=800)


# ------------------------------------------------------------------------------------------------ ram
def ram():
    G = R.start("Ram", ["Flesh", "Plate", "Bone", "Wound"])
    lib = R.lib
    env = G["sketch_names"](G["SKETCH"] + "round2/12_ram/b1.py", "\nshot(")
    strands, bodies, girdle = [], [], []
    G["catch"](env, strand=lambda pts, radii, mat, name="": strands.append((pts, radii, mat.name)), sculpt=lambda name, body, mat: bodies.append(body),
               shoot_here=lambda *a, **k: None, gap_wall=lambda *a, **k: None, measure=lambda: None, girdles=lambda b, rows, cols, m, **k: girdle.append((b, rows, cols, k)))
    G["finer"](.028)
    env["build"]()
    lib.Body = G["RealBody"]
    barrel, rows, cols, k = girdle[0]
    wound = k["wound"]
    rig, pieces, covers = R.Rig(), [], []
    rig.add("body", "root", (0, 0, barrel.zc))
    for ri, (x0, x1) in enumerate(zip(rows[:-1], rows[1:])):
        for c in range(cols):
            if (ri, c) == wound:
                xm = (x0 + x1) / 2
                a = c / cols * math.tau + math.pi / 2 + barrel.twist * xm
                star_at, star_out = np.array(barrel.at(xm, a, .0)), np.array(barrel.out(xm, a))
                continue
            piece, middle = G["plate"](barrel, x0, x1, cols, c, barrel.twist)
            if middle[2] < .22:                                                   # the belly is bare skin, closed: nothing slides over the ground on glass
                bpy.data.objects.remove(piece.low), bpy.data.objects.remove(piece.high)
                continue
            piece.part = "plates"
            pieces.append(R.weigh(piece, "body"))
            covers.append((x0, x1, c))
    b = bodies[0]
    side = np.cross(star_out, [1.0, 0, 0])
    b.ellipsoid(star_at - star_out * .03, (.30, .24, .10), k=.12)
    for i in range(11):
        a = i / 11 * math.tau
        b.vessel(np.array(barrel.at(1.2, a, .0)), lambda q: (1, 0, 0), .9, .04, k=.05, branches=2, step=.08, wander=.45)
        p = star_at + V(1, 0, 0) * math.cos(a) * .3 + side * math.sin(a) * .22
        b.vessel(p, lambda q, d=star_at - p: d, .22, .026, k=.03, branches=1, step=.05, wander=.4)
    for i in range(8):                                                            # and along the belly, which shows when the Ram climbs over something
        p = np.array(barrel.at(-1.3 + i * .32, -math.pi / 2 + (.5 if i % 2 else -.5), .0))
        b.vessel(p, lambda q: (1, 0, 0), .6, .034, k=.05, branches=2, step=.08, wander=.5)

    def seen(c):
        """False for skin that lies well under a plate."""
        a = np.arctan2((c[:, 2] - barrel.zc) / barrel.rz, c[:, 1] / barrel.ry) - barrel.twist * c[:, 0] - math.pi / 2 + math.pi / cols
        place = np.mod(a / (math.tau / cols), cols)
        hidden = np.zeros(len(c), bool)
        for x0, x1, col in covers:
            hidden |= (c[:, 0] > x0 + .16) & (c[:, 0] < x1 - .16) & (place > col + .24) & (place < col + .76)
        return ~hidden
    teeth = horns = 0
    for n, (pts, radii, mat) in enumerate(strands):
        if mat.startswith("Tooth"):
            teeth += 1
            root = np.array(pts[0])
            inward = V(0, 0, barrel.zc) - V(0, root[1], root[2])                  # the root closes to a point inside the skin
            rig.add("jaw_%02d" % teeth, "body", root)
            pts = [np.array(q) for q in pts]
            end = pts[-1] - pts[-2]
            pts = [root + inward * .35 - V(.10, 0, 0)] + pts + [pts[-1] + end / np.linalg.norm(end) * .05]      # closed at the point too: the jaws open
            q = G["tube"]("Bone", pts, [.01] + list(radii) + [.003], 18, 8, G["horn_relief"](.44, n, 4), order=(.6, 1))
            q.part = "teeth"
            pieces.append(R.weigh(q, "jaw_%02d" % teeth))
        elif mat.startswith("Horn"):
            horns += 1
            q = G["tube"]("Bone", pts, radii, 8, 8, G["horn_relief"](.35, n, 6), order=(.5, 1))
            q.part = "horns"
            pieces.append(R.weigh(q, "body"))
    # The hairs carry it: thick, and in the rest pose every one stands on the ground. The wave comes from the leg code.
    hairs = {}
    for name, way, a in (("l", 1, -.42), ("r", -1, math.pi + .42)):
        for i in range(14):
            x = 1.02 - i * (2.40 / 13)
            root = np.array(barrel.at(x, a, -.04))
            foot = V(x - .15, way * (barrel.ry * barrel.rad(x) + .33), 0)
            bone = "cilia_%s_%02d" % (name, i + 1)
            rig.add(bone, "body", root)
            hairs[bone] = R.ue(foot)
            middle = root + (foot - root) * .45 + V(.05, way * .15, .10)
            inside = root + (V(x, 0, barrel.zc) - root) * .12
            q = G["tube"]("Flesh", [inside, root, middle, foot], [.07, .098, .080, .016], 8, 6, G["skin_relief"](.22, 60 + i % 5), order=(.5, 1))
            q.part = "hairs"
            pieces.append(R.weigh(q, bone))
    print("PARTS teeth %d horns %d hairs %d plates %d" % (teeth, horns, len(hairs), len(covers)))
    at = star_at + star_out * .055
    star = G["RealBody"](tuple(at - .36), tuple(at + .36), .008, 5)
    for i in range(6):
        t = i / 6 * math.tau + .3
        d = V(1, 0, 0) * math.cos(t) + side * math.sin(t)
        long = .27 * (1.0 if i % 2 == 0 else .66)
        star.tube([at + star_out * .012, at + d * long * .5 + star_out * .016, at + d * long - star_out * .045], [.040, .026, .006], k=.014)
    star.keep_share = .01
    points, quads = star.mesh()
    low, high = lib.new_object("low", points, quads), lib.new_object("high", points, quads)
    lib.reduce_to(low, 420)
    p, n = lib.coords(high), lib.normals(high)
    height, vessel = G["skin_detail"](p, .12, 9)
    lib.set_coords(high, p + n * height[:, None])
    star = G["Piece"]("Wound", low, high, 1.0, .5 * vessel, np.clip(1.05 - np.linalg.norm(p - at, axis=1) / .24, .12, 1), 0, .5)
    star.part = "wound"
    pieces.append(R.weigh(star, "body"))
    flesh = G["flesh_body"](b, 5200, .40, 23, lambda p: np.clip(np.abs(p[:, 0]) / 2.6, 0, 1), keep=seen, swell=0.0, rope=(.085, .02))
    flesh.part = "flesh"
    pieces.insert(0, R.weigh(flesh, "body"))
    return R.finish("Ram", pieces, rig, 2048, .055, .2, 1.0, dict(flesh=(.45, .18, .05), plates=(.45, .20, .11), teeth=(.5, .24, .17), horns=(.5, .22, .12), hairs=(.45, .22, .11), wound=(.5, .2, 0)),
                    DRAFT, after=dict(hair_tips_cm=hairs, textures_metres=1.4))


def ram_shots(d):
    names = [b["name"] for b in d["bones"]]
    at = {b["name"]: np.array(b["at"]) * [.01, -.01, .01] for b in d["bones"]}
    wave = {n: ((0, 1, 0), 32 * math.sin(int(n[-2:]) * .9 + (n[6] == "r"))) for n in names if n.startswith("cilia")}
    jaws = {n: ((0, 0, 1), 24 * (1 if at[n][1] >= 0 else -1)) for n in names if n.startswith("jaw")}
    R.show(d, [(0, {}, (0, 0, 0), None)], "Ram_rest.png", (.2, 0, .6), 8.5, 26, 40, high=950, wide=1400)
    R.show(d, [(0, {}, (0, 0, 0), None)], "Ram_side.png", (.2, 0, .6), 8.5, 5, 90, high=700, wide=1400)
    R.show(d, [(0, dict(wave, **jaws), (0, 0, 0), None)], "Ram_moved.png", (.2, 0, .6), 8.5, 26, -40, high=950, wide=1400)
    R.show(d, [(0, dict(wave, body=((1, 0, 0), 180)), (0, 0, .5), None)], "Ram_belly.png", (.2, 0, 1.1), 8.5, 40, 60, high=950, wide=1400)
    R.show(d, [(n, {}, (0, (n - 1.5) * 3.0, 0), None) for n in range(4)], "Ram_levels.png", (0, 0, .6), 16, 32, 20, wide=1900, high=800)


# ------------------------------------------------------------------------------------------------ quill walker
def shield(axis, up, radius, half, thick, seed, slim=.0):
    """A plate of volcanic glass over part of a limb: a closed pillow whose rim goes down into the skin. axis: from its thick lip to its low end, which lies under
    the lip of the next plate; radius: of the skin at both ends; half: half its angle in degrees; slim: how much narrower the lip is."""
    G, lib = R.G, R.lib
    a, b = (np.asarray(q, float) for q in axis)
    d = (b - a) / np.linalg.norm(b - a)
    up = up - d * (up @ d)
    up /= np.linalg.norm(up)
    side, long, half = np.cross(d, up), np.linalg.norm(b - a), math.radians(half)
    wide = 2 * half * (radius[0] + radius[1]) / 2

    def surface(u, t, sink):
        corner = abs(2 * u - 1) ** 5 * .10
        along = corner + (1 - 2 * corner) * t
        swing = (2 * u - 1) * half * (1 - slim * (1 - t) ** 2)
        round_ = lambda s, w: math.sqrt(max(0.0, 1 - (1 - min(1.0, s / w)) ** 2))
        edge = round_(min(u, 1 - u) * wide, thick * .8) * round_(t * long, thick * .5) * round_((1 - t) * long, thick)
        lift = .012 + (thick * (1 - .55 * t) + .15 * thick * math.exp(-((t * long - thick * .4) / (thick * .35)) ** 2) + .25 * thick * math.sin(math.pi * u)) * edge
        r = radius[0] + (radius[1] - radius[0]) * along + lift - sink
        return a + d * long * along + (up * math.cos(swing) + side * math.sin(swing)) * r

    def grid(us, ts):
        nu, nt = len(us), len(ts)
        points = [surface(u, t, 0) for t in ts for u in us]
        faces = [(i * nu + j, (i + 1) * nu + j, (i + 1) * nu + j + 1, i * nu + j + 1) for i in range(nt - 1) for j in range(nu - 1)]
        border = [(j, 0) for j in range(nu - 1)] + [(nu - 1, i) for i in range(nt - 1)] + [(j, nt - 1) for j in range(nu - 1, 0, -1)] + [(0, i) for i in range(nt - 1, 0, -1)]
        ring, new = [i * nu + j for j, i in border], len(points)
        points += [surface(us[j], ts[i], thick * .75) for j, i in border]
        m = len(ring)
        faces += [(ring[k], ring[(k + 1) % m], new + (k + 1) % m, new + k) for k in range(m)]
        obj = lib.new_object("plate", np.array(points), np.array(faces))
        mid, n = np.array([f.center for f in obj.data.polygons]), np.array([f.normal for f in obj.data.polygons])
        away = mid - a - ((mid - a) @ d)[:, None] * d
        if ((n * away).sum(1) * np.array([f.area for f in obj.data.polygons])).sum() < 0:
            obj.data.flip_normals()
        return obj, np.array([(u, t) for t in ts for u in us] + [(us[j], ts[i]) for j, i in border])
    low, share = grid([0, .04, .13, .32, .5, .68, .87, .96, 1], [0, .02, .07, .2, .45, .75, .92, 1])
    fine = lambda n: list(.5 - .5 * np.cos(np.linspace(0, math.pi, n)))
    high, s = grid(fine(48), fine(56))
    p, n = lib.coords(high), lib.normals(high)
    rings = np.abs(np.sin((s[:, 1] * 3 + .35 * G["Noise"](seed, 1.2)(p)) * math.pi)) ** 8
    lib.set_coords(high, p + n * (.004 * G["Noise"](seed + 1, 2.2)(p) - .002 * rings)[:, None])
    return G["Piece"]("Plate", low, high, 1 - .10 * rings, .05 * np.clip(rings, 0, 1), 0, 0, .3 + .2 * share[:, 1])


def quill_walker():
    G = R.start("QuillWalker", ["Flesh", "Glass", "Plate", "Bone"])
    lib = R.lib
    centre, half = V(0, 0, 3.9), V(1.05, 1.05, 1.2)
    _v, _f, edges, normals, offsets = G["icosahedron"](centre, half)
    neck, base = 2.70, 1.3
    rig = R.Rig()
    rig.add("body", "root", (0, 0, base))
    rig.add("head", "body", (0, 0, neck - .1))
    order = [(1, 30), (2, -30), (3, 90), (4, -90), (5, 150), (6, -150)]
    for number, angle in order:
        d = round_dir(angle)
        rig.leg(number, [d * .70 + V(0, 0, base), d * 2.05 + V(0, 0, 2.6), d * 2.96 + V(0, 0, .34), d * 3.05])
    top = V(0, 0, centre[2] + half[2])
    rig.socket("TurretSocket", "head", top + V(0, 0, .02))
    b = G["RealBody"]((-3.5, -3.5, -.1), (3.5, 3.5, 5.6), .034, 3)
    b.ellipsoid((0, 0, base), (.88, .88, .27))                                    # base plate
    for i in range(6):                                                            # contractile sheath
        b.ellipsoid((0, 0, 1.58 + i * .21), (.56, .56, .13), k=.06)
    b.tube([(0, 0, 1.2), (0, 0, 2.75)], [.34, .34], k=.05)
    b.ellipsoid((0, 0, neck + .06), (.56, .56, .20), k=.10)                       # cup of the head
    b.ellipsoid(top - V(0, 0, .06), (.30, .30, .17), k=.10)                       # knob that holds the quill
    for i, j in edges:
        path, r, _l = G["spread"]([i, (i + j) / 2, j], [.105, .060, .105], 9)
        b.tube(path, r, k=.05, vess=.5)
    pieces = []

    def add(piece, part, weights):
        piece.part = part
        pieces.append(R.weigh(piece, weights))
    for n, (names, (hip, knee, ankle, tip)) in enumerate(rig.legs):
        d = tip / np.linalg.norm(tip)
        out, down = (knee - hip) / np.linalg.norm(knee - hip), (ankle - knee) / np.linalg.norm(ankle - knee)
        path, r, _l = G["spread"]([hip - out * .2, (hip + knee) / 2 + V(0, 0, .06), knee], [.24, .19, .165], 11)
        b.tube(path, r, k=.12, vess=.2)
        b.ellipsoid(hip + out * .06, (.28, .28, .25), k=.12)
        b.ellipsoid(knee, (.245, .245, .245), k=.08)
        path, r, _l = G["spread"]([knee, (knee + ankle) / 2 + d * .10, ankle], [.17, .135, .095], 11)
        b.tube(path, r, k=.08, vess=.2)
        b.ellipsoid(ankle, (.135, .135, .125), k=.06)
        b.vessel(hip + V(0, 0, -.18), lambda p, w=knee - hip: w, 1.4, .05, k=.05, branches=2, step=.08, wander=.35)
        for turn in (-1, 1):
            b.vessel(knee + np.cross(d, V(0, 0, 1)) * .16 * turn + down * .2, lambda p, w=down: w, 1.6, .042, k=.04, branches=2, step=.08, wander=.35)
        a0 = math.atan2(d[1], d[0])
        for c in range(3):                                                        # three toes, flat on the ground
            e = V(math.cos(a0 + (c - 1) * .9), math.sin(a0 + (c - 1) * .9), 0)
            foot = V(ankle[0], ankle[1], 0)
            add(G["tube"]("Bone", [ankle - V(0, 0, .02), foot + e * .27 + V(0, 0, .19), foot + e * .52], [.075, .066, .008], 8, 7, G["horn_relief"](.18, 10 * n + c), order=(.7, 1)), "claws", names[2])
        shin = np.linalg.norm(ankle - knee)
        for c, (t, long) in enumerate(((.42, .34), (.72, .25))):                  # two thorns on the shin
            p = knee + (ankle - knee) * t + d * .06
            way = d + V(0, 0, .5)
            way /= np.linalg.norm(way)
            add(G["tube"]("Bone", [p - way * .06, p + way * long * .7, p + way * long - down * long * .6], [.075, .05, .006], 6, 6, G["horn_relief"](.2, 90 + 10 * n + c), order=(.6, 1)), "thorns", names[1])
        # two shields on the outside of the upper leg; the one at the hip lies over the other
        up = V(0, 0, 1) - out * out[2]
        along = lambda t: hip + (knee - hip) * t + V(0, 0, .06) * math.sin(math.pi * t)
        add(shield((along(.55), along(.02)), up, (.215, .30), 76, .115, 200 + n, slim=.12), "plates", names[0])
        add(shield((along(.93), along(.44)), up, (.185, .205), 76, .105, 220 + n, slim=.15), "plates", names[0])
        a = a0 + math.radians(30)                                                 # short horns under the base plate, between the legs
        e = V(math.cos(a), math.sin(a), 0)
        add(G["tube"]("Bone", [e * .66 + V(0, 0, 1.25), e * .92 + V(0, 0, .78), e * .84 + V(0, 0, .50)], [.10, .055, .008], 7, 6, G["horn_relief"](.3, 300 + n), order=(.3, .6)), "horns", "body")
    for i in range(6):                                                            # pale rings of the sheath
        circle = [V(math.cos(a), math.sin(a), 0) * .545 + V(0, 0, 1.685 + i * .21) for a in np.linspace(math.pi, 3 * math.pi, 13)]      # the join lies under the shield
        add(G["tube"]("Bone", circle, [.036] * 13, 15, 5, G["horn_relief"](.0, 400 + i), order=(.2, .4)), "rings", "body")
    # shield over the back: three broad plates down the neck and the sheath, each under the lip of the one above
    for i, (z0, z1, r0, r1, wide) in enumerate(((2.10, 2.74, .70, .60, 70), (1.64, 2.26, .74, .60, 80), (1.20, 1.80, .98, .63, 64))):
        add(shield((V(0, 0, z0), V(0, 0, z1)), V(-1, 0, 0), (r0, r1), wide, .15, 500 + i, slim=.3), "plates", "body")
    joints = np.array([q for _n, j in rig.legs for q in (j[1], j[2])])
    careful = lambda p: lib.smoothstep(.46, .26, np.min(np.linalg.norm(p[:, None] - joints[None], axis=2), axis=1))
    planes = (normals, offsets)
    keep = lambda c: G["inside_depth"](c, planes) < .02
    plain = lib.reduce_to
    lib.reduce_to = lambda obj, target: R.protect(obj, careful, target)
    flesh = G["flesh_body"](b, 11500, .42, 31, lambda p: np.clip(np.hypot(p[:, 0], p[:, 1]) / 3.0, 0, 1), keep=keep, soft=lambda p: np.where(p[:, 2] > neck + .3, .7, 1.0), rope=(.09, .020))
    lib.reduce_to = plain
    flesh.part = "flesh"
    q = lib.coords(flesh.low)
    head = lib.smoothstep(neck - .22, neck + .08, q[:, 2]) * (np.hypot(q[:, 0], q[:, 1]) < 1.3)
    R.weigh(flesh, R.leg_weights(q, rig, (-.05, .28), (.36, .60), [.15, .10], dict(body=1 - head, head=head)))
    pieces.insert(0, flesh)
    R.corners.pane = 3.0
    glass = [[(lambda level=level: glass_level(centre, half * (1 if level < 2 else .985), level, .038), "head")] for level in range(4)]
    ribs = lambda radius: (lambda base: R.bars(edges, radius, "Flesh", base, base_part["ribs"], radius < .1), "head", True)
    base_part = dict(ribs=len({q.part for q in pieces}))                          # the split part comes after the others
    glass[2].append(ribs(.095)), glass[3].append(ribs(.105))
    return R.finish("QuillWalker", pieces, rig, 2048, .055, .2, 1.1,
                    dict(flesh=(.45, .20, .06), ribs=(.45, 0, 0), claws=(.5, .28, .14), thorns=(.5, .25, 0), horns=(.5, .25, 0), rings=(.45, .2, 0), plates=(.45, .22, .10)),
                    DRAFT, glass, pane_slots=["Glass"], split=("flesh", "ribs", lambda c: (c[:, 2] > neck + .22) & (np.hypot(c[:, 0], c[:, 1]) < 1.4)),
                    after=dict(head=dict(bone="head", centre_cm=R.ue(centre), radii_cm=[round(float(q) * 100, 2) for q in half]), textures_metres=1.4))


def with_turret(d, turret, pitch):
    """The hull and its turret mesh in the socket, to see how they fit."""
    if not os.path.exists(R.MESHES + turret + ".json"):
        return d
    other = json.load(open(R.MESHES + turret + ".json"))
    q = other["lods"][0]
    turn = R.turn((0, 1, 0), -pitch)
    hull, at = d["lods"][0], np.array(next(s for s in d["sockets"] if s["name"] == "TurretSocket")["at"])
    n, m = len(hull["p"]), [1, -1, 1]
    lod = dict(hull)
    lod["p"] = hull["p"] + (((np.array(q["p"]) * m) @ turn.T) * m + at).tolist()
    lod["n"] = hull["n"] + (((np.array(q["n"]) * m) @ turn.T) * m).tolist()
    for key in ("uv", "c", "w"):
        lod[key] = hull[key] + (q[key] if key != "w" else [[[2, 1.0]]] * len(q["w"]))
    lod["t"] = hull["t"] + (np.array(q["t"]) + n).tolist()
    lod["s"] = hull["s"] + [len(d["slots"]) + k for k in q["s"]]
    return dict(d, slots=d["slots"] + ["%s@%s" % (k, turret) for k in other["slots"]], lods=[lod])


def side_of(d, n, part="b"):
    at = np.array(d["bones"][[b["name"] for b in d["bones"]].index("leg_%02d_%s" % (n, part))]["at"]) * [1, -1, 0]
    return tuple(np.cross(at / np.linalg.norm(at), [0, 0, 1]))


def quill_walker_shots(d):
    knee = lambda a: {"leg_%02d_b" % n: (side_of(d, n), a) for n in range(1, 7)}
    hip = lambda a: {"leg_%02d_a" % n: (side_of(d, n), a) for n in range(1, 7)}
    foot = lambda a: {"leg_%02d_c" % n: (side_of(d, n), a) for n in range(1, 7)}
    names = [b["name"] for b in d["bones"]]
    k = np.array(d["bones"][names.index("leg_01_b")]["at"]) * [.01, -.01, .01]
    R.show(d, [(0, {}, (0, 0, 0), None)], "QuillWalker_rest.png", (0, 0, 2.3), 14, 24, -40, high=1100, wide=1200)
    R.show(with_turret(d, "QuillWalker_Quill", 0), [(0, {}, (0, 0, 0), None)], "QuillWalker_full.png", (.6, 0, 3.4), 19, 20, -60, high=1100, wide=1300)
    if "--full" in ARGS:
        return
    R.show(d, [(0, {}, (0, 0, 0), None)], "QuillWalker_back.png", (0, 0, 2.3), 14, 24, 200, high=1100, wide=1200)
    R.show(d, [(0, dict(knee(60), **foot(40)), (0, -7.5, 0), None), (0, dict(knee(-60), **foot(-40)), (0, 0, 0), None), (0, dict(hip(40), head=((0, 1, 0), 20)), (0, 7.5, 0), None)],
           "QuillWalker_bent.png", (0, 0, 2.3), 25, 20, 0, wide=1900, high=850)
    R.show(d, [(0, knee(60), (0, 0, 0), None)], "QuillWalker_knee_in.png", tuple(k), 4.0, 14, 110, wide=900, high=900)
    R.show(d, [(0, knee(-60), (0, 0, 0), None)], "QuillWalker_knee_out.png", tuple(k), 4.0, 14, 110, wide=900, high=900)
    R.show(d, [(n, {}, (0, (n - 1.5) * 7, 0), None) for n in range(4)], "QuillWalker_levels.png", (0, 0, 2.2), 34, 28, 20, wide=1900, high=800)


# ------------------------------------------------------------------------------------------------ the quill on top of it
def quill():
    """The spine of the growth that the owner knows (SM_PD_Quill) with its own textures, leaning forward, with thicker bristles: +X is where it throws."""
    from collections import Counter
    G = R.start("QuillWalker_Quill", ["Flesh"])
    lib = R.lib
    with bpy.data.libraries.load("D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisDeathSpines/Work/SM_PD_Quill.blend") as (src, dst):
        dst.objects = ["SM_PD_Quill"]
    obj = dst.objects[0]
    mesh = obj.data
    label = list(range(len(mesh.vertices)))

    def find(i):
        while label[i] != i:
            label[i] = label[label[i]]
            i = label[i]
        return i
    for e in mesh.edges:
        x, y = find(e.vertices[0]), find(e.vertices[1])
        label[max(x, y)] = min(x, y)
    root = np.array([find(i) for i in range(len(label))])
    sizes = Counter(root.tolist())
    p = lib.coords(obj).astype(float)
    index = np.array([f.vertices[:] for f in mesh.polygons])
    uv = np.empty(len(mesh.loops) * 2, np.float32)
    mesh.uv_layers["UVMap"].data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 3, 2)
    mesh.calc_normals_split()
    colour = np.stack([np.zeros(len(p)), G["read"](obj, "vess"), G["read"](obj, "ao"), G["read"](obj, "order")], -1)
    bristles = [r for r, k in sizes.items() if k == 10]
    mast = max(sizes, key=sizes.get)
    rows = {}
    pitch, scale = math.radians(42), .62
    turn = np.array([[math.cos(pitch), 0, math.sin(pitch)], [0, 1, 0], [-math.sin(pitch), 0, math.cos(pitch)]])
    foot = V(-.05, 0, .30)                                                        # cut above the foot's broken ground
    fine = mesh.copy()
    levels = []
    for level, (share, every, fat) in enumerate(((1, 1, 2.2), (.42, 1, 2.6), (.16, 2, 3.6), (.05, 4, 4.2))):
        q = p.copy()
        chosen = set(bristles[::every])
        for r in chosen:
            ids = np.nonzero(root == r)[0]
            for k in range(3):
                ring = ids[k * 3:k * 3 + 3]
                q[ring] = q[ring].mean(0) + (q[ring] - q[ring].mean(0)) * fat
        objects = []
        for part in ("mast", "bristles"):
            keep = np.array([(root[t[0]] == mast and p[t, 2].max() > .30) if part == "mast" else root[t[0]] in chosen for t in index])
            used, inverse = np.unique(index[keep].ravel(), return_inverse=True)
            o = lib.new_object(part, np.maximum(q[used], [-9, -9, -9]), inverse.reshape(-1, 3))
            o.data.uv_layers.new(name="UVMap").data.foreach_set("uv", uv[keep].astype(np.float32).ravel())
            if part == "mast" and share < 1:
                lib.apply_modifier(o, "DECIMATE", ratio=share, use_collapse_triangulate=True)
            now = lib.coords(o).astype(float)
            tree = R.KDTree(len(used))
            for n, v in enumerate(q[used]):
                tree.insert(v, n)
            tree.balance()
            c = np.clip(colour[used][[tree.find(v)[1] for v in now]], 0, 1)
            lib.set_coords(o, ((now - foot) * scale @ turn.T).astype(np.float32))
            R.tag(o, "slot", 0)
            w = np.zeros((len(now), 3))
            w[:, 2] = 1
            objects.append(R.corners(o, w, c, ["Flesh"], ()))
            if level == 0 and part == "mast":
                shape = lib.coords(o)
        levels.append(R.merge(objects))
    top = shape[np.argsort(shape @ turn[:, 2])[-12:]].mean(0)
    muzzle = top + V(.45, 0, .1)
    everything = np.array(levels[0]["p"])
    print("PARTS bristles %d, mast top %s, muzzle %s, box %s %s" % (len(bristles), top.round(2), muzzle.round(2), everything.min(0).round(0), everything.max(0).round(0)))
    rig = R.Rig()
    rig.add("B_Turret", "root", (0, 0, 0)), rig.add("B_Gun", "B_Turret", (0, 0, .10))
    rig.socket("Muzzle", "B_Gun", muzzle)
    e = fine.vertices
    area = np.linalg.norm(np.cross(p[index[:, 1]] - p[index[:, 0]], p[index[:, 2]] - p[index[:, 0]]), axis=1) / 2
    flat = np.abs((uv[:, 1, 0] - uv[:, 0, 0]) * (uv[:, 2, 1] - uv[:, 0, 1]) - (uv[:, 2, 0] - uv[:, 0, 0]) * (uv[:, 1, 1] - uv[:, 0, 1])) / 2
    record = dict(name="QuillWalker_Quill", slots=["Flesh"], bones=[dict(name=n, parent=q, at=R.ue(v)) for n, q, v in rig.bones],
                  sockets=[dict(name=n, bone=b_, at=R.ue(v), pitch=x, yaw=y) for n, b_, v, x, y in rig.sockets], legs=[],
                  uv=dict(metres_per_uv=float(np.sqrt(area.sum() / flat.sum())) * scale), texture=0,
                  like="/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Organisms/MI_PD_Quill", lods=levels)
    json.dump(record, open(R.MESHES + "QuillWalker_Quill.json", "w"))
    print("BUILT QuillWalker_Quill: triangles %s, corners %s" % ([len(q["t"]) for q in levels], [len(q["p"]) for q in levels]))
    return record


def quill_shots(d):
    R.show(d, [(n, {}, (0, (n - 1.5) * 3.4, .4), None) for n in range(4)], "QuillWalker_Quill_levels.png", (.9, 0, 1.4), 17, 16, 60, wide=1900, high=800)


BUILDS = dict(Crawler=crawler, Ram=ram, QuillWalker=quill_walker, QuillWalker_Quill=quill)
SHOTS = dict(Crawler=crawler_shots, Ram=ram_shots, QuillWalker=quill_walker_shots, QuillWalker_Quill=quill_shots)

import wave2                                                                      # Latcher, Mortar Bloom, tube and pod

wave2.take(globals())
BUILDS.update(wave2.BUILDS), SHOTS.update(wave2.SHOTS)

import wave3                                                                      # the worms

wave3.take(globals())
BUILDS.update(wave3.BUILDS), SHOTS.update(wave3.SHOTS)

import wave4                                                                      # Burster, growth on a taken tank

wave4.take(globals())
BUILDS.update(wave4.BUILDS), SHOTS.update(wave4.SHOTS)

import wave5                                                                      # Carrier, growth on a taken soldier

wave5.take(globals())
BUILDS.update(wave5.BUILDS), SHOTS.update(wave5.SHOTS)
LETTER = next((q[8:] for q in ARGS if q.startswith("--lines=")), "")
if LETTER:                                                                        # only the glass lines anew, on the finished body
    R.start(UNIT, [])
    data = wave3.lines(wave3.SHAPES[UNIT](), json.load(open(R.MESHES + UNIT + ".json")), LETTER)
elif ONLY_SHOTS:
    R.start(UNIT, [])
    known = R.MESHES + UNIT + ".json"
    data = json.load(open(known)) if os.path.exists(known) else None              # the husks are three files, their pictures read them themselves
else:
    data = BUILDS[UNIT]()
if "--no-shots" not in ARGS:
    SHOTS[UNIT](data)
print("PDU_DONE", UNIT)
