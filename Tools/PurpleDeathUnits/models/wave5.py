"""Carrier (sketch 17C2) and the growth that rides on a taken soldier (09A). Used by build_units.py, which hands over its helpers with take(). Blender metres.
Carrier: +X forward, +Y left. Husk Squad: in the space of the soldier's mesh, who looks along -Y with his left hand at +X."""
import json
import math

import bpy
import numpy as np

import rig_lib as R
import wave4
import wave5_husk

V = lambda *a: np.array(a, float)
unit = lambda v: np.asarray(v, float) / np.linalg.norm(v)
smooth = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((np.asarray(x, float) - a) / (b - a), 0, 1))


def take(names):
    globals().update({k: names[k] for k in ("glass_level", "round_dir", "DRAFT", "ARGS")})


# ------------------------------------------------------------------------------------------------ carrier
LEAN = math.radians(40)
HUB = V(-.95, 0, 5.35)                                                            # the plate from which the arms hang
AXIS = V(math.sin(LEAN), 0, math.cos(LEAN))                                       # from the plate up through the neck into the bag
BAG = HUB + AXIS * 3.95
WIDE, HALF, CAP = 1.62, .84, .98                                                  # the bag: five corners up, five down, two points
RING = 3.35
#        angle round the plate, height of the Crawler's feet, turn of the Crawler; odd = left, front to back
CARGO = ((29, .0, 10), (-31, .42, -14), (91, .52, 4), (-88, .12, 22), (149, .22, -8), (-151, .60, 16))
KNOT = 3.02                                                                       # from the feet of a Crawler to the knot above its head


def bag_frame():
    side = V(0, 1, 0)
    return np.stack([np.cross(side, AXIS), side, AXIS], 1)                       # columns: x, y, z of the bag


def capsid():
    turn = math.radians(72)
    v = [V(0, 0, HALF + CAP)] + [V(WIDE * math.cos(i * turn), WIDE * math.sin(i * turn), HALF) for i in range(5)]
    v += [V(WIDE * math.cos((i + .5) * turn), WIDE * math.sin((i + .5) * turn), -HALF) for i in range(5)] + [V(0, 0, -HALF - CAP)]
    f = []
    for i in range(5):
        j = (i + 1) % 5
        f += [(0, 1 + i, 1 + j), (1 + i, 6 + i, 1 + j), (6 + i, 6 + j, 1 + j), (11, 6 + j, 6 + i)]
    e = sorted({tuple(sorted((t[a], t[b]))) for t in f for a, b in ((0, 1), (1, 2), (2, 0))})
    return np.array(v), f, e


def lobe_share(q):
    """q in the frame of the bag: how far a point belongs to each of the five swelling lobes. Nothing at the ribs between them, nothing near the neck."""
    turn = (np.degrees(np.arctan2(q[:, 1], q[:, 0])) - 18 * (1 - np.clip(q[:, 2] / HALF, -1, 1))) % 360
    out = []
    for i in range(5):
        away = np.abs((turn - (36 + 72 * i) + 180) % 360 - 180)
        out.append(.85 * smooth(38, 14, away) * smooth(-HALF - CAP * .7, -HALF * .4, q[:, 2]) * smooth(HALF + CAP * .92, HALF + CAP * .5, q[:, 2]))
    return np.array(out)


def carrier():
    """T4 with a head blown up with gas. The tail is folded like a bellows; six slack arms hang from the plate, each with a knot of three horn hooks closed round the head of a Crawler."""
    G = R.start("Carrier", ["Flesh", "Bone"])
    wave4.sound_charts(G)
    lib = R.lib
    turned = bag_frame()
    rig = R.Rig()
    rig.add("body", "root", HUB)
    rig.add("neck_01", "body", HUB + AXIS * .62)
    rig.add("neck_02", "neck_01", HUB + AXIS * 1.32)
    rig.add("head", "neck_02", HUB + AXIS * 2.06)
    for i in range(5):
        a = math.radians(36 + 72 * i)
        rig.add("lobe_%02d" % (i + 1), "head", BAG + turned @ V(.75 * math.cos(a), .75 * math.sin(a), .15))
    b = G["RealBody"]((-5.0, -4.2, 2.1), (4.4, 4.2, 10.9), .036, 6)
    # bag: every face of the capsid is blown out between its ribs
    v, faces, edges = capsid()
    world = lambda q: BAG + turned @ np.asarray(q, float)
    b.ellipsoid(BAG, (1.38, 1.38, 1.40), k=.10)
    for z in (-.55, .55):
        b.ellipsoid(world((0, 0, z)), (1.0, 1.0, 1.0), k=.12)
    for f in faces:
        c = v[list(f)].mean(0)
        a, e, g = (v[k] for k in f)
        o = np.cross(e - a, g - a)
        o = unit(o) * np.sign(o @ c)
        b.ellipsoid(world(c - o * .42), (.70,) * 3, k=.030)
        for k in f:                                                               # the cushion is lumpy, as if quilted
            b.ellipsoid(world(c + (v[k] - c) * .46 + o * .0), (.27,) * 3, k=.10)
    for s, t in edges:                                                            # and pinched in along its ribs
        line = [v[s] + (v[t] - v[s]) * q for q in np.linspace(0, 1, 9) if 11 not in (s, t) or q < .5]
        b.tube([world(p + unit(p) * .10) for p in line], [.15] * len(line), k=.05, carve=True)
    # neck: bellows, folded askew
    z = np.linspace(.0, 2.55, 130)
    folds = .38 + .12 * smooth(.35, 0, z) + .20 * smooth(2.05, 2.55, z)
    way = np.array([HUB + AXIS * q + turned @ V(.05 * math.sin(q * 4), .05 * math.sin(q * 3 + 1), 0) for q in z])
    b.tube(way, folds, k=.015, vess=.0)
    for i in range(6):
        middle, tilt = HUB + AXIS * (.52 + .32 * i), .10 * math.sin(i * 2.3 + 1)
        wide = .44 + .03 * math.sin(i * 1.7) + .05 * (i > 4)
        ring = [middle + turned @ V(wide * math.cos(a), wide * math.sin(a), tilt * math.cos(a - i)) for a in np.linspace(0, math.tau, 25)]
        b.tube(ring, [.125 + .015 * math.sin(3 * a + i) for a in np.linspace(0, math.tau, 25)], k=.02, vess=.15)
    # plate: a collar with six roots of arms, and the spike under it
    b.ellipsoid(HUB, (.78, .78, .42), k=.18)
    down = -AXIS
    b.tube([HUB, HUB + down * .55, HUB + down * 1.0], [.42, .20, .05], k=.20)
    rng = np.random.default_rng(12)
    chains, pieces = [], []

    def add(piece, part, weights):
        piece.part = part
        pieces.append(R.weigh(piece, weights))
    joints = {}
    for n, (angle, lift, spin) in enumerate(CARGO, 1):
        out = round_dir(angle)
        feet = V(HUB[0], 0, 0) + out * RING + V(0, 0, lift)
        knot = feet + V(0, 0, KNOT)
        local = turned.T @ out
        k = math.atan2(local[1], local[0])
        root = HUB + turned @ V(.66 * math.cos(k), .66 * math.sin(k), -.04)
        reach = (knot - root) * [1, 1, 0]
        elbow = root + reach * .90 + V(0, 0, (knot[2] - root[2]) * .40)
        middle = root + reach * .50 + V(0, 0, .26 + (knot[2] - root[2]) * .10)
        names = ["arm_%02d_%s" % (n, t) for t in ("a", "b", "c")]
        rig.add(names[0], "body", root)
        rig.add(names[1], names[0], middle)
        rig.add(names[2], names[1], elbow)
        hand = "claw_%02d" % n
        rig.add(hand, names[2], knot)
        chains.append((names + [hand], [root, middle, elbow, knot, knot - V(0, 0, .6)]))
        joints[n] = (root, middle, elbow, knot)
        path, r, _l = G["spread"]([root - reach * .12, root, middle, elbow], [.30, .27, .185, .150], 40)
        swell = 1 + .10 * np.sin(np.linspace(0, 5 * math.tau, 40) + n)
        b.tube(path, r * swell, k=.11, vess=.10)
        b.ellipsoid(root, (.34, .34, .31), k=.14)
        b.ellipsoid(elbow, (.21, .21, .20), k=.06)
        path, r, _l = G["spread"]([elbow, (elbow + knot) / 2 + reach * .035, knot], [.150, .112, .135], 26)
        b.tube(path, r, k=.05, vess=.10)
        b.ellipsoid(knot, (.235, .235, .20), k=.06)
        b.vessel(root + V(0, 0, .22), lambda p, w=elbow - root: w, 2.4, .040, k=.05, branches=3, step=.08, wander=.30)
        for i in range(3):                                                        # the hooks: closed they meet under the widest part of the head
            t = math.radians(spin + 60 + 120 * i)
            c = V(math.cos(t), math.sin(t), 0)
            bone = "%s_%d" % (hand, i + 1)
            base = knot + c * .13 - V(0, 0, .03)
            rig.add(bone, hand, base)
            hook = [base - c * .06, knot + c * .50 + V(0, 0, .02), knot + c * .83 - V(0, 0, .52), knot + c * .80 - V(0, 0, 1.10), knot + c * .50 - V(0, 0, 1.62)]
            add(G["tube"]("Bone", hook, [.085, .125, .098, .064, .004], 13, 7, G["horn_relief"](.16, n * 3 + i), order=(.6, 1)), "claws", bone)
            b.ellipsoid(base + c * .07, (.115, .115, .105), k=.05)
        rig.socket("Cargo_%02d" % n, hand, feet, yaw=-spin)
    rig.socket("Entrance_01", "root", V(0, 0, 0))                                # where the load climbs in and out
    # ribs of the bag, pale, sunk into the creases
    def lobes_of(p):
        q = (p - BAG) @ turned
        s = lobe_share(q) * .5
        w = {"lobe_%02d" % (i + 1): s[i] for i in range(5)}
        w["head"] = 1 - s.sum(0)
        return w
    centre_out = lambda q: unit(q - V(0, 0, np.clip(q[2], -.7, .7)))
    for i, (s, t) in enumerate(edges):
        a, c = v[s], v[t]
        if 11 in (s, t):                                                          # into the neck
            c = c if s != 11 else a
            a, c = (v[s] if t == 11 else v[t]), V(0, 0, -HALF - CAP * .72)
        line = []
        for q in np.linspace(0, 1, 7):
            p = a + (c - a) * q
            o = turned @ centre_out(p)
            line.append(world(p) + o * (-.005 + .085 * 4 * q * (1 - q)))
        add(G["tube"]("Bone", line, [.120, .078, .064, .058, .064, .078, .120], 9, 6, G["horn_relief"](.02, 40 + i, 3), order=(.2, .4)), "ribs", {})
        R.weigh(pieces[-1], lobes_of(lib.coords(pieces[-1].low)))
    for i, p in enumerate(v[:11]):                                                # knobs where ribs meet
        o = turned @ centre_out(p)
        at = world(p) - o * .005
        add(G["tube"]("Bone", [at - o * .10, at - o * .01, at + o * .085, at + o * .13], [.06, .185, .125, .012], 5, 8, G["horn_relief"](.02, 80 + i, 4), order=(.2, .4)), "ribs", {})
        R.weigh(pieces[-1], lobes_of(lib.coords(pieces[-1].low)))
    for f in faces:                                                               # vessels spread over each blown-out face
        c = v[list(f)].mean(0)
        o = unit(c)
        for j in range(3):
            goal = v[f[j]] * .55 + c * .45
            start = V(*b.project(world(c + o * .5)))
            b.vessel(start, lambda p, w=world(goal) - world(c): w, .85, .034, k=.045, branches=2, step=.07, wander=.55)
    for i in range(10):
        a = i / 10 * math.tau
        b.vessel(HUB + turned @ V(.55 * math.cos(a), .55 * math.sin(a), .25), lambda p: AXIS, .5, .034, k=.04, branches=1, step=.07, wander=.35)
    b.mould(.016, G["Noise"](7, 1.6))
    knots = np.array([q[3] for q in joints.values()] + [q[2] for q in joints.values()])
    neck = lambda p: (lambda h: np.linalg.norm(p - HUB - h[:, None] * AXIS, axis=1) < .95)((p - HUB) @ AXIS) * smooth(.15, .4, (p - HUB) @ AXIS) * smooth(2.7, 2.3, (p - HUB) @ AXIS)
    careful = lambda p: np.maximum(lib.smoothstep(.75, .30, np.min(np.linalg.norm(p[:, None] - knots[None], axis=2), axis=1)), .8 * neck(p))
    plain = lib.reduce_to
    lib.reduce_to = lambda obj, target: R.protect(obj, careful, target)
    flesh = G["flesh_body"](b, 8400, .55, 13, lambda p: np.clip(1 - (p[:, 2] - 2.6) / 7, 0, 1), soft=lambda p: np.where((p - BAG) @ AXIS > -1.9, .8, .9), rope=(.12, .022))
    lib.reduce_to = plain
    q = lib.coords(flesh.low)
    along = (q - HUB) @ AXIS
    near_axis = np.linalg.norm((q - HUB) - along[:, None] * AXIS, axis=1)
    n1, n2, hd = (smooth(a - .16, a + .16, along) for a in (.62, 1.32, 2.06))
    trunk = dict(body=1 - n1, neck_01=n1 * (1 - n2), neck_02=n2 * (1 - hd))
    share = lobe_share((q - BAG) @ turned) * hd
    trunk.update({"lobe_%02d" % (i + 1): share[i] for i in range(5)})
    trunk["head"] = hd - share.sum(0)
    rig.legs = chains
    weights = R.leg_weights(q, rig, (-.02, .34), (.42, .62), [.16, .10, .10], trunk)
    rig.legs = []
    low_neck = along < 2.0
    add(flesh, "flesh", weights)
    pieces.insert(0, pieces.pop())
    print("CARRIER arms", {n: [round(float(x), 2) for x in q[3]] for n, q in joints.items()}, "near axis", round(float(near_axis[low_neck].max()), 2))
    R.corners.pane = 1.0
    return R.finish("Carrier", pieces, rig, 2048, .07, .30, .9, dict(flesh=(.42, .165, .062), ribs=(.45, .16, .07), claws=(.45, .26, .13)), DRAFT, cone=58,
                    after=dict(textures_metres=2.6, daylight=True, cargo=dict(unit="Crawler", sockets=["Cargo_%02d" % n for n in range(1, 7)], hooks={"Cargo_%02d" % n: ["claw_%02d_%d" % (n, i) for i in (1, 2, 3)] for n in range(1, 7)})))


class Tree:
    """Nearest points, Blender's own search."""

    def __init__(self, p):
        from mathutils.kdtree import KDTree
        self.tree = KDTree(len(p))
        for k, q in enumerate(p.tolist()):
            self.tree.insert(q, k)
        self.tree.balance()

    def query(self, p):
        return (np.array([self.tree.find(q)[2] for q in np.asarray(p, float).tolist()]),)


def cargo_check(d):
    """The real Crawler on every socket: how near do two of them come, and how near the hooks and the arms? Standing legs, legs spread, legs hanging; arms still and swinging."""
    c = json.load(open(R.MESHES + "Crawler.json"))
    names = [b["name"] for b in d["bones"]]
    side = lambda n: (lambda v: tuple(np.cross(v / np.linalg.norm(v), [0, 0, 1])))(np.array(c["bones"][[b["name"] for b in c["bones"]].index("leg_%02d_b" % n)]["at"]) * [1, -1, 0])
    poses = dict(standing={}, spread={"leg_%02d_a" % n: (side(n), -35) for n in range(1, 7)}, hanging={"leg_%02d_b" % n: (side(n), -28) for n in range(1, 7)}, kicking={"leg_%02d_b" % n: (side(n), 28) for n in range(1, 7)})
    crawlers = {}
    for k, pose in poses.items():
        for level in (1, 3):
            p, _n = R.bend(c, level, pose)
            t = np.array(c["lods"][level]["t"])
            crawlers[k, level] = np.concatenate([p, p[t].mean(1)])
    hub = V(HUB[0], 0, 0)
    rows = {}
    for swing in (0, 4, 6, 8, 10):
        for name in poses if not swing else ("standing", "hanging"):
            worst = 1e9, ""
            for step in range(8 if swing else 1):
                clouds = []
                for n, s in enumerate(d["sockets"], 1):
                    k = names.index("claw_%02d" % n)
                    at, elbow = (np.array(d["bones"][names.index(q)]["at"]) * [.01, -.01, .01] for q in ("claw_%02d" % n, "arm_%02d_c" % n))
                    p = crawlers[name, 3 if swing else 1] @ R.turn((0, 0, 1), -s["yaw"]).T + np.array(s["at"]) * [.01, -.01, .01]
                    if swing:                                                     # each arm swings by itself about its elbow, any way
                        r = np.random.default_rng(step * 7 + n)
                        a = r.uniform(0, math.tau)
                        p = (p - elbow) @ R.turn((math.cos(a), math.sin(a), 0), swing).T + elbow
                    clouds.append(p)
                trees = [Tree(p) for p in clouds]
                for i, j in ((0, 1), (0, 2), (1, 3), (2, 4), (3, 5), (4, 5)):      # neighbours in the ring
                    m = trees[i].query(clouds[j])[0].min()
                    if m < worst[0]:
                        worst = m, "Cargo_%02d/%02d" % (i + 1, j + 1)
            rows["%s, arms swing %d" % (name, swing)] = (round(worst[0] * 100, 1), worst[1])
    print("PARTS cargo, least distance between two Crawlers in cm:", rows)
    own = np.array(d["lods"][0]["p"]) * [.01, -.01, .01]
    w = np.zeros((len(own), len(names)), bool)
    for i, row in enumerate(d["lods"][0]["w"]):
        for b, _s in row:
            w[i, b] = True
    for name in ("standing", "spread"):
        least = {}
        for n, s in enumerate(d["sockets"], 1):
            p = crawlers[name, 1] @ R.turn((0, 0, 1), -s["yaw"]).T + np.array(s["at"]) * [.01, -.01, .01]
            dist = Tree(p).query(own)[0]
            hook = w[:, [k for k, q in enumerate(names) if q.startswith("claw_%02d" % n)]].any(1)
            least[n] = (round(dist[hook].min() * 100, 1), round(dist[~hook].min() * 100, 1))
        print("PARTS cargo %s, own hooks / rest of the Carrier to the Crawler, cm:" % name, least)
    return poses


def carrier_shots(d):
    poses = cargo_check(d)
    c = json.load(open(R.MESHES + "Crawler.json"))

    def pack(pose=None, level=0, shift=(0, 0, 0)):
        def draw():
            skin, bone, glass = (bpy.data.materials.new(n) for n in ("cFlesh", "cBone", "cGlass"))
            for m, colour, rough in ((skin, (.04, .014, .046), .3), (bone, (.33, .27, .20), .4), (glass, (.06, .004, .008), .08)):
                m.use_nodes = True
                m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value, m.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = (*colour, 1), rough
            q, n = R.bend(c, level, pose or {})
            for s in d["sockets"]:
                turn = R.turn((0, 0, 1), -s["yaw"]).T
                o = lib_object("crawler", q @ turn + np.array(s["at"]) * [.01, -.01, .01] + shift, c["lods"][level]["t"])
                for m in (skin, glass, bone):
                    o.data.materials.append(m)
                kind = np.array([{"Flesh": 0, "Glass": 1, "Bone": 2}[c["slots"][k]] for k in c["lods"][level]["s"]], np.int32)
                o.data.polygons.foreach_set("material_index", kind)
                o.data.use_auto_smooth, o.data.auto_smooth_angle = True, math.radians(50)
                for f in o.data.polygons:
                    f.use_smooth = True
        return draw
    lib_object = lambda name, p, t: R.lib.new_object(name, p, np.array(t))
    rest, up = [(0, {}, (0, 0, 0), None)], V(0, 0, 3.0)
    flying = [(0, {}, up, None)]
    R.show(d, flying, "Carrier_rest.png", (0, 0, 8.2), 23, 22, -38, wide=1300, high=1100, also=pack(shift=up))
    R.show(d, flying, "Carrier_game.png", (0, 0, 5), 30, 56, -38, lens=54, wide=640, high=420, samples=64, also=pack(shift=up))
    if "--quick" in ARGS:
        return
    R.show(d, flying, "Carrier_empty.png", (0, 0, 8.2), 23, 16, 140, wide=1300, high=1100)
    R.show(d, flying, "Carrier_above.png", (0, 0, 7), 30, 88, -90, wide=1200, high=1000, also=pack(shift=up))
    R.show(d, rest, "Carrier_claw.png", (HUB[0] + 2.7, 1.5, 2.6), 7.5, 14, 60, wide=1000, high=1000, also=pack())
    R.show(d, rest, "Carrier_under.png", (-.9, 0, 5.2), 9, -22, 30, wide=1200, high=900)
    open_, wave = {}, {}
    for n in range(1, 7):
        out = unit((np.array(next(b for b in d["bones"] if b["name"] == "claw_%02d" % n)["at"]) * [.01, -.01, 0]) - V(HUB[0], 0, 0))
        side = np.cross(out, V(0, 0, 1))
        wave["arm_%02d_a" % n] = (side, 14 * math.sin(n * 2.1))
        wave["arm_%02d_c" % n] = (V(math.cos(n), math.sin(n), 0), 16)
        for i in (1, 2, 3):
            b, h = (np.array(next(q for q in d["bones"] if q["name"] == k)["at"]) * [.01, -.01, .01] for k in ("claw_%02d_%d" % (n, i), "claw_%02d" % n))
            open_["claw_%02d_%d" % (n, i)] = (np.cross(unit((b - h) * [1, 1, 0]), V(0, 0, 1)), 32)
    big = {}
    at = {b["name"]: np.array(b["at"]) * [.01, -.01, .01] for b in d["bones"]}
    turned = bag_frame()
    for i, k in enumerate((1.16, 1.0, 1.12, .94, 1.16)):
        name = "lobe_%02d" % (i + 1)
        big[name] = (np.eye(3) * k, at[name] + unit(at[name] - BAG) * (k - 1) * .6)
    R.show(d, [(0, dict(wave, **open_), up, None)], "Carrier_open.png", (0, 0, 8.2), 23, 20, -60, wide=1300, high=1100)
    R.show(d, [(0, dict(world=big), up, None)], "Carrier_lobes.png", BAG + up, 9, 30, -50, wide=1000, high=900)
    R.show(d, [(0, dict(neck_01=((0, 1, 0), 14), neck_02=((0, 1, 0), 14), head=((1, 0, 0), 18), body=((0, 1, 0), 8)), up, None)], "Carrier_lean.png", (0, 0, 8.2), 23, 20, -70, wide=1300, high=1100)
    R.show(d, [(n, {}, V(0, (n - 1.5) * 9.4, 0) + up, None) for n in range(4)], "Carrier_levels.png", (0, 0, 7), 48, 34, 0, wide=1900, high=800)


# ------------------------------------------------------------------------------------------------ the taken soldier
class Frame:
    """Places and turns of bones: rows of x, y, z, quaternion (x, y, z, w), scale in Unreal's axes and cm."""

    def __init__(self, rows):
        q = np.array(rows, float)
        x, y, z, w = (q[:, 3:7] / np.linalg.norm(q[:, 3:7], axis=1)[:, None]).T
        self.turn = np.stack([np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], -1), np.stack([2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], -1),
                              np.stack([2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], -1)], 1)
        self.at, self.size = q[:, :3], q[:, 7]


class Soldier:
    """The Russian soldier with his rifle, bones and real poses, from dump_soldier.py. Points in and out: Blender metres in the space of his mesh; he looks along -Y, his left is +X."""
    MIRROR = np.array([1.0, -1, 1])

    def __init__(self):
        d = json.load(open(R.OUT + "Hosts/Soldier.json"))
        self.poses, self.gun = json.load(open(R.OUT + "Hosts/SoldierPoses.json")), json.load(open(R.OUT + "Hosts/SoldierGun.json"))
        self.bones = d["bones"]
        self.names, self.stand = [b["name"] for b in self.bones], Frame([b["world"] for b in self.bones])
        lod = d["lods"][0]
        self.points, self.faces, self.uvs = np.array(lod["points"]) * self.MIRROR / 100, np.array(lod["faces"]), np.array(lod["uvs"])
        self.weights = np.zeros((len(self.points), len(self.names)))
        for i, row in enumerate(lod["weights"]):
            for b, w in row:
                self.weights[i, b] = w
        a, b, c = (self.points[self.faces[:, k]] for k in range(3))
        n = np.cross(b - a, c - a)
        if (n * (a - V(0, 0, .95)))[:, :2].sum() < 0:
            self.faces, self.uvs = self.faces[:, ::-1], self.uvs[:, ::-1]
        self.rifle = next(p for p in json.load(open(R.OUT + "Hosts/Mosin.json")) if p["name"] == "StaticMesh")

    def place(self, bone):
        return self.stand.at[self.names.index(bone)] * self.MIRROR / 100

    def frame(self, pose):
        """pose: None (as in his file) or (clip, number of the moment 0..4)."""
        return Frame(self.poses[pose[0]][pose[1]]["bones"]) if pose else self.stand

    def moved(self, points, weights, pose):
        """Points with weights over all his bones, taken along by a pose."""
        if pose is None:
            return np.asarray(points, float)
        now, p, out = self.frame(pose), np.asarray(points, float) * self.MIRROR * 100, np.zeros((len(points), 3))
        for k in np.nonzero(weights.max(0) > 0)[0]:
            use = weights[:, k] > 0
            m = now.turn[k] @ self.stand.turn[k].T
            out[use] += weights[use, k, None] * ((p[use] - self.stand.at[k]) @ m.T * (now.size[k] / self.stand.size[k]) + now.at[k])
        return out * self.MIRROR / 100

    def rifle_points(self, pose):
        now, k = self.frame(pose), self.names.index(self.gun["bone"])
        seat = Frame([self.gun["gun"]])
        p = np.array(self.rifle["points"]) @ seat.turn[0].T + seat.at[0]
        return (p @ now.turn[k].T + now.at[k]) * self.MIRROR / 100

    def draw(self, pose=None, offset=(0, 0, 0), turn=0, picture="T_RussianSoldierAtlas_Diffuse.png", rifle=True):
        spin = R.turn((0, 0, 1), turn).T
        skin = bpy.data.materials.get(picture[:40]) or bpy.data.materials.new(picture[:40])
        if not skin.use_nodes:
            skin.use_nodes = True
            t = skin.node_tree
            image = t.nodes.new("ShaderNodeTexImage")
            image.image = bpy.data.images.load(R.OUT + "Hosts/" + picture, check_existing=True)
            image.image.alpha_mode = "NONE"
            t.links.new(image.outputs[0], t.nodes["Principled BSDF"].inputs["Base Color"])
            t.nodes["Principled BSDF"].inputs["Roughness"].default_value = .8
        o = R.lib.new_object("soldier", self.moved(self.points, self.weights, pose) @ spin + np.asarray(offset, float), self.faces)
        o.data.uv_layers.new(name="UVMap").data.foreach_set("uv", (self.uvs.reshape(-1, 2) * [1, -1] + [0, 1]).astype(np.float32).ravel())
        o.data.materials.append(skin)
        parts = [o]
        if rifle:
            wood = bpy.data.materials.get("Rifle") or bpy.data.materials.new("Rifle")
            wood.use_nodes = True
            wood.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.11, .055, .022, 1)
            f = np.array(self.rifle["faces"])
            parts.append(R.lib.new_object("rifle", self.rifle_points(pose) @ spin + np.asarray(offset, float), f[:, ::-1]))
            parts[-1].data.materials.append(wood)
        for o in parts:
            o.data.use_auto_smooth, o.data.auto_smooth_angle = True, math.radians(60)
            for f in o.data.polygons:
                f.use_smooth = True


NOTHING = dict(name="Host", slots=["Plain"], bones=[dict(name="root", parent="", at=[0.0, 0, 0])], daylight=True, lods=[dict(p=[[0, 0, -100.5], [1, 0, -100], [0, 1, -100]], n=[[0, 0, 1.0]] * 3, uv=[[0, 0]] * 3, w=[[[0, 1]]] * 3, t=[[0, 1, 2]], s=[0])])
LOOK_AT = [None, ("Idle_Rifle_Hip", 0), ("Anim_SquadUnit_Jog", 0), ("Anim_SquadUnit_Sprint", 2), ("Base_Fire_Rifle_Ironsights", 0), ("CrouchFire", 0), ("Prone_Fire_1", 0), ("Stand_To_Prone", 2), ("Prone_To_Stand", 2), ("Anim_CrouchCover_Idle", 0),
           ("Anim_RTS_RollToCover", 2), ("Death_1", 4), ("Death_2", 4), ("AN_Infantry_CrouchDeath_Back_Anim", 4), ("Reload_Rifle_Ironsights", 2), ("AN_Infantry_March_RifleShoulder", 1)]


def soldier_look(_d):
    s = Soldier()

    def draw():
        for k, pose in enumerate(LOOK_AT):
            s.draw(pose, ((k % 8 - 3.5) * 1.9, (k // 8) * -3.0 + 1.5, 0), 35)
    R.show(NOTHING, [(0, {}, (0, 0, 0), None)], "Host_soldier.png", (0, 0, .7), 19, 25, -90, wide=1900, high=900, samples=16, also=draw)


BUILDS = dict(Carrier=carrier, Soldier=lambda: R.start("Host", ["Plain"]), HuskSquad=lambda: wave5_husk.husk_squad(Soldier(), glass_level, DRAFT))
SHOTS = dict(Carrier=carrier_shots, Soldier=soldier_look, HuskSquad=lambda _d: wave5_husk.shots(Soldier(), ARGS))
