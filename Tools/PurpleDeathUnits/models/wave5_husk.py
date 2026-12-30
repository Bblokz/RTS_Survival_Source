"""Husk Squad (sketch 09A): the growth on a taken rifleman, in three forms from the same pieces. Used by wave5.py. Blender metres in the space of the soldier's mesh:
he looks along -Y, his left is +X. Every point hangs on bones of the soldier's own skeleton; no bone is added, so the growth can follow him with a leader pose."""
import json
import math
import os

import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

import rig_lib as R
import wave4

V = lambda *a: np.array(a, float)
unit = lambda v: np.asarray(v, float) / np.linalg.norm(v)
smooth = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((np.asarray(x, float) - a) / (b - a), 0, 1))
APART = 4.0                                                                       # metres between the three forms while they are built and baked together
FORMS = "ABC"
UNUSED = ("index_", "middle_", "pinky_", "ring_", "thumb_", "ik_", "ball_", "root")


class Skin:
    """The soldier's surface: where it is, which way it looks, and on which bones it hangs."""

    def __init__(self, soldier):
        self.s = soldier
        self.tree = BVHTree.FromPolygons(soldier.points.tolist(), soldier.faces.tolist())
        share = lambda *names: sum(soldier.weights[:, soldier.names.index(n)] for n in names)
        arm, trunk = share("upperarm_l", "upperarm_r", "upperarm_twist_01_l", "upperarm_twist_01_r"), share("thigh_l", "thigh_r", "spine_01", "spine_02", "pelvis")
        x, y, z = np.abs(soldier.points[:, 0]), soldier.points[:, 1], soldier.points[:, 2]
        low, high, thigh = share("spine_01", "pelvis"), share("spine_03", "clavicle_l", "clavicle_r"), share("thigh_l", "thigh_r", "thigh_twist_01_l", "thigh_twist_01_r")
        astray = ((low > .12) & (z > 1.30)) | ((high > .12) & (z < 1.16)) | ((thigh > .12) & (z > 1.06)) | ((arm > .12) & (x < .15))      # a bone that does not belong at this height
        loose = astray | ((arm > .03) & (trunk > .03) & (x < .17)) | ((arm > .03) & (x < .13)) | ((y > .22) & (z > .9))      # his pack and its straps hang on an arm and a thigh at once: the growth may not copy that
        print("PARTS soldier: %d of %d points are loose gear" % (loose.sum(), len(loose)))
        self.dots = KDTree(int((~loose).sum()))
        for k in np.nonzero(~loose)[0]:
            self.dots.insert(soldier.points[k].tolist(), int(k))
        self.dots.balance()
        self.w = soldier.weights.copy()
        for k, n in enumerate(soldier.names):
            if n.startswith(UNUSED):
                parent = n
                while parent.startswith(UNUSED) and parent != "root":
                    parent = soldier.bones[soldier.names.index(parent)]["parent"]
                if parent != "root":
                    self.w[:, soldier.names.index(parent)] += self.w[:, k]
                self.w[:, k] = 0

    def touch(self, p):
        at, n, _i, _d = self.tree.find_nearest(Vector(p))
        return V(*at), V(*n)

    def hit(self, start, toward):
        at, n, _i, _d = self.tree.ray_cast(Vector(start), Vector(unit(V(*toward) - V(*start))))
        assert at is not None, (start, toward)
        return V(*at), V(*n)

    def height(self, points):
        """Distance to the soldier's surface, negative inside him."""
        out = np.empty(len(points))
        for k, p in enumerate(np.asarray(points, float).tolist()):
            at, n, _i, d = self.tree.find_nearest(Vector(p))
            out[k] = d if (Vector(p) - at).dot(n) >= 0 else -d
        return out

    def buried(self, points, deep):
        """Deep inside him: far from his surface, and four of five lines out of the point cross it an odd number of times (his clothes are many open pieces)."""
        out = self.height(points) < -deep
        for k in np.nonzero(out)[0]:
            odd = 0
            for way in ((1, .1, .05), (-1, .05, .1), (.1, 1, -.05), (.05, -1, .1), (.05, .1, -1)):
                at, way, count = Vector(points[k].tolist()), Vector(way).normalized(), 0
                while count < 12:
                    hit = self.tree.ray_cast(at, way)[0]
                    if hit is None:
                        break
                    at, count = hit + way * 1e-4, count + 1
                odd += count % 2
            out[k] = odd >= 4
        return out

    def hang(self, points, soft=.030):
        """Weights of the skin near each point, softer the farther the point is from it."""
        out = np.zeros((len(points), len(self.s.names)))
        for k, p in enumerate(np.asarray(points, float).tolist()):
            near = self.dots.find_n(p, 36)
            d = np.array([q[2] for q in near])
            g = np.exp(-((d - d[0]) / (soft + .5 * d[0])) ** 2)
            out[k] = (self.w[[q[1] for q in near]] * g[:, None]).sum(0)
        out /= out.sum(1)[:, None]
        # over the trunk there is little but gear to copy from: there the spine by height, as his chest has it
        x, y, z = np.array(points, float).reshape(-1, 3).T
        x = np.abs(x)
        trunk = smooth(.23, .13, x - .6 * np.clip(y - .15, 0, .2)) * smooth(.92, 1.04, z) * smooth(1.66, 1.52, z)
        second, third = smooth(1.17, 1.30, z), smooth(1.30, 1.46, z)
        guide = np.zeros_like(out)
        for n, w in (("spine_01", 1 - second), ("spine_02", second - third), ("spine_03", third)):
            guide[:, self.s.names.index(n)] = w
        return self.four(out * (1 - trunk[:, None]) + guide * trunk[:, None])

    @staticmethod
    def four(w):
        w = np.maximum(w - np.sort(w, axis=1)[:, -5][:, None], 0)                 # the fifth goes out at zero, so neighbours do not jump
        return w / w.sum(1)[:, None]

    def bones(self, w):
        return {n: w[:, k] for k, n in enumerate(self.s.names) if w[:, k].max() > 0}


class Husk:
    def __init__(self, G, skin, form, glass_level):
        self.G, self.skin, self.form, self.glass_level = G, skin, form, glass_level
        self.shift = V(FORMS.index(form) * APART, 0, 0)
        self.b = G["RealBody"]((-.62, -.40, .42), (.62, 1.06, 2.44), .0125, 20 + FORMS.index(form))
        self.pieces, self.glass, self.rng = [], [[], [], [], []], np.random.default_rng(FORMS.index(form) + 3)
        self.rigid = []                                                           # (from, along, bone): the phage itself, stiff

    def add(self, piece, part, w):
        for o in (piece.low, piece.high):
            R.lib.set_coords(o, R.lib.coords(o) + self.shift)
        piece.part = part
        self.pieces.append(R.weigh(piece, self.skin.bones(self.skin.four(w))))

    def one(self, bone):
        w = np.zeros(len(self.skin.s.names))
        w[self.skin.s.names.index(bone)] = 1
        return w

    def phage(self, base, axis, tail, half, bone):
        G, b = self.G, self.b
        axis = unit(axis)
        base = base - axis * .01
        self.base, self.axis, self.bone = base, axis, bone
        b.ellipsoid(base + axis * .02, (.105, .105, .085), k=.05)
        z = np.linspace(0, tail + half[2] * .55, 60)
        rings = .052 + .026 * np.abs(np.sin(z / .062 * math.pi)) + .03 * smooth(.08, 0, z) + .05 * smooth(tail - .01, tail + half[2] * .5, z)
        b.tube([base + axis * q for q in z], rings, k=.010, vess=.0)
        self.centre, self.half = base + axis * (tail + half[2] * .93), np.asarray(half, float)
        _v, _f, edges, self.planes, self.offsets = G["icosahedron"](self.centre, self.half)
        self.rigid.append((base, axis, bone))
        for level in range(4):
            c, h = self.centre + self.shift, self.half
            self.glass[level].append((lambda c=c, h=h, k=level: self.glass_level(c, h * (1 if k < 2 else .985), 1 if k < 2 else 2, .010), bone))
            wide = (.0135, .0135, .0165, .021)[level]
            self.glass[level].append((lambda base_, r=wide, k=level, e=[(V(*p) + self.shift, V(*q) + self.shift) for p, q in edges]: self.ribs(e, r, base_, k < 3), bone, True))

    def ribs(self, edges, radius, base, knots):
        """The seams of the glass head. All in the colour of lit skin in the middle of a swelling: the nearest skin lies in the shade under the head."""
        o, lib = R.bars(edges, radius, "Flesh", base, 1, knots), R.lib
        faces = np.nonzero(R.tags(base, "part") == 1)[0]
        middle = lib.coords(base)[np.array([base.data.polygons[int(k)].vertices[:] for k in faces])].mean(1)
        face = base.data.polygons[int(faces[np.argmin(np.linalg.norm(middle - self.shift - self.lit, axis=1))])]
        uv = np.mean([base.data.uv_layers[0].data[k].uv[:] for k in face.loop_indices], axis=0)
        o.data.uv_layers[0].data.foreach_set("uv", np.tile(uv, len(o.data.loops)).astype(np.float32))
        return o

    def leg(self, start, knee, tip, seed, thick=1.0):
        """A leg of the phage: out of its plate, over a high knee, with a horn point set into the man. Its foot moves with him where it holds him."""
        G, skin = self.G, self.skin
        start, knee = self.base + self.axis * .03 + unit(V(*knee) - self.base) * .06 if start is None else V(*start), V(*knee)
        at, n = skin.touch(tip)
        inside = at - n * .022
        cuff = knee + (inside - knee) * .60 + n * .035 + (knee - self.base) * .05
        path = [start, (start + knee) / 2 + V(0, 0, .035), knee, (knee + cuff) / 2 + (knee - self.base) * .05, cuff]
        radii = np.array([.046, .032, .036, .027, .024]) * thick
        foot = skin.hang([at], .05)[0]

        def weights(piece, a, b):                                                 # a whole ring of the leg has one weight: far from the bones a small difference would tear it
            along = a + (b - a) * self.along(piece)
            t = np.clip((along - .06) / .88, 0, 1)[:, None]
            return (1 - t) * self.one(self.bone) + t * foot
        flesh_part = np.linalg.norm(np.diff(path, axis=0), axis=1).sum()
        flesh_part = flesh_part / (flesh_part + np.linalg.norm(inside - cuff))
        piece = G["tube"]("Flesh", path, radii, 13, 6, self.knots(.10, seed), order=(.1, .7))
        self.add(piece, "legs", weights(piece, 0, flesh_part))
        d = unit(inside - cuff)
        claw = G["tube"]("Bone", [cuff - d * .02, (cuff + inside) / 2 + n * .022, inside], np.array([.026, .021, .003]) * thick, 6, 5, G["horn_relief"](.18, seed, 3), order=(.7, 1))
        self.add(claw, "claws", weights(claw, flesh_part, 1))
        self.b.ellipsoid(at, (.040, .040, .034), k=.03)                           # the skin that has closed round it

    def along(self, piece):
        """How far along a tube each point lies, 0 to 1: the same for all points of a ring."""
        order = np.asarray(self.G["read"](piece.low, "order"), float)
        return (order - order.min()) / (order.max() - order.min())

    def knots(self, scale, seed):
        relief = self.G["skin_relief"](scale, seed)

        def knotted(p, s, a, r):
            h, hollow, vessel = relief(p, s, a, r)
            return h + r * .16 * np.sin(s * 34 + seed) ** 2, hollow, vessel
        return knotted

    def root(self, guide, thick, seed, bows=.05, rings=17):
        """A bent root over the man: laid on his surface through the guide points, lifting off it in bows."""
        skin = self.skin
        line = [V(*q) for q in guide]
        path, _r, long = self.G["spread"](line, [1] * len(line), 26)
        out = []
        for k, p in enumerate(path):
            t = k / 25
            at, n = skin.touch(p)
            end = smooth(0, .12, t) * smooth(1, .90, t)
            out.append(at + n * (-.012 + end * (.020 + bows * max(0, math.sin(t * math.pi * (1.5 + long * 1.6) + seed)) ** 2)))
        out = [out[0]] + [(out[k - 1] + 2 * out[k] + out[k + 1]) / 4 for k in range(1, 25)] + [out[-1]]
        radii = [thick * (1 - .72 * k / 25) * (1 + .18 * math.sin(k * 1.9 + seed)) for k in range(26)]
        piece = self.G["tube"]("Flesh", out, radii, rings, 5, self.knots(.08, seed), order=(.2, .9))
        t, w = self.along(piece), skin.hang(out, .055)
        w = np.stack([np.interp(t, np.linspace(0, 1, 26), w[:, k]) for k in range(w.shape[1])], 1)
        self.add(piece, "roots", w)

    def swell(self, at, size, k=.05):
        self.b.ellipsoid(V(*at), size if hasattr(size, "__len__") else (size,) * 3, k=k)

    def boils(self, at, size, count, r=(.022, .042)):
        for _ in range(count):
            d = unit(self.rng.normal(size=3))
            p = V(*self.b.project(V(*at) + d * V(*size) * 1.6))
            self.b.ellipsoid(p, (self.rng.uniform(*r),) * 3, k=.02)

    def spine(self, at, way, long, seed):
        p = V(*self.b.project(V(*at)))
        n = unit(way)
        side = V(self.rng.uniform(-.3, .3), .3, -.4) * long
        piece = self.G["tube"]("Bone", [p - n * .035, p + n * long * .5 + side * .1, p + n * long + side * .35], [.027, .019, .002], 6, 5, self.G["horn_relief"](.22, seed, 3), order=(.4, 1))
        self.add(piece, "claws", np.repeat(self.skin.hang([p], .05), len(piece.low.data.vertices), 0))

    def flesh(self, tris):
        G, skin, lib = self.G, self.skin, R.lib
        self.b.mould(.007, G["Noise"](5 + FORMS.index(self.form), 7))
        keep = lambda c: ~skin.buried(c, .022) & (G["inside_depth"](c, (self.planes, self.offsets)) < .006)
        tail = lambda p: np.linalg.norm((p - self.base) - ((p - self.base) @ self.axis)[:, None] * self.axis, axis=1)
        careful = lambda p: .8 * ((tail(p) < .13) & ((p - self.base) @ self.axis > .03))
        plain = lib.reduce_to
        lib.reduce_to = lambda obj, target: R.protect(obj, careful, target)
        piece = G["flesh_body"](self.b, tris, .10, 31 + FORMS.index(self.form), lambda p: np.clip(np.linalg.norm(p - self.base, axis=1) / 1.0, 0, 1), keep=keep, soft=lambda p: 0 * p[:, 0] + .55, rope=(.03, .006))
        lib.reduce_to = plain
        q = lib.coords(piece.low)
        w = skin.hang(q, .035)
        ends = np.empty(len(piece.low.data.edges) * 2, np.int32)
        piece.low.data.edges.foreach_get("vertices", ends)
        ends = ends.reshape(-1, 2)
        count = np.maximum(np.bincount(ends.ravel(), minlength=len(q)), 1)[:, None]
        for _ in range(14):                                                       # no jumps from point to point where the nearest cloth changes
            total = np.zeros_like(w)
            np.add.at(total, ends[:, 0], w[ends[:, 1]])
            np.add.at(total, ends[:, 1], w[ends[:, 0]])
            w = .4 * w + .6 * total / count
        for base, axis, bone in self.rigid:                                       # up the tail it goes stiff
            t = (smooth(.0, .09, (q - base) @ axis) * smooth(.24, .15, tail(q)))[:, None]
            w = w * (1 - t) + t * self.one(bone)
        self.pieces.insert(0, None)
        self.add(piece, "flesh", w)
        self.pieces[0] = self.pieces.pop()


def form_a(h):
    """Rides on his back: the phage stands high above him, five bent legs hold his shoulders and hips. Left shoulder and arm swollen."""
    at, _n = h.skin.hit((0, .95, 1.62), (0, .0, 1.36))
    h.phage(at, (.13, .40, .90), .33, (.205, .205, .255), "spine_03")
    h.leg(None, (.47, .20, 1.93), (.235, .02, 1.42), 1)
    h.leg(None, (-.46, .26, 1.90), (-.225, .10, 1.42), 2)
    h.leg(None, (.60, .46, 1.42), (.18, .02, .93), 3)
    h.leg(None, (-.58, .48, 1.36), (-.18, .02, .90), 4)
    h.leg(None, (-.06, .84, 1.22), (-.03, .16, .88), 5)
    arm, low = h.skin.s.place("upperarm_l"), h.skin.s.place("lowerarm_l")
    h.swell(arm + V(.015, .01, .03), (.135, .125, .125))
    h.lit = arm + V(.09, .02, .13)
    h.swell(arm + (low - arm) * .42, (.100, .100, .105), .06)
    h.swell(arm + (low - arm) * .80, (.070, .072, .072), .05)
    h.swell(arm + V(-.09, .05, .07), (.10, .09, .075), .06)
    h.swell(at + V(.05, -.05, .02), (.17, .085, .13), .06)
    h.boils(arm + V(.02, .02, .04), (.13, .12, .12), 8)
    for k, (d, way, long) in enumerate((((.10, .02, .12), (.7, .1, .8), .13), ((.13, .08, .02), (.9, .5, .2), .12), ((.03, .10, .13), (.2, .6, .8), .10))):
        h.spine(arm + V(*d) * 1.6, way, long, 60 + k)
    h.root([at + V(.06, 0, -.04), (.16, .22, 1.12), (.19, .08, .92), (.21, -.02, .70), (.20, .02, .48), (.17, -.04, .30)], .034, 1)
    h.root([at + V(-.05, 0, -.05), (-.14, .20, 1.08), (-.17, .08, .88), (-.19, -.02, .66), (-.19, .04, .44)], .030, 2)
    h.root([(.17, -.02, 1.44), (.07, -.13, 1.34), (-.05, -.13, 1.18), (-.13, -.08, 1.02)], .026, 3, .03)
    h.root([(.13, .06, 1.52), (.09, .06, 1.62), (.115, .02, 1.72)], .024, 4, .015, 12)
    h.root([arm + (low - arm) * .7, low + V(.02, .0, .02), low + (h.skin.s.place("hand_l") - low) * .75], .026, 5, .02, 12)


def form_b(h):
    """Grips his helmet: six short legs over the head, one of them across the face. Right side of the neck, the back and the right thigh swollen."""
    at, _n = h.skin.hit((-.03, .50, 2.45), (0, .07, 1.72))
    h.phage(at, (-.24, .50, .83), .20, (.200, .200, .250), "head")
    h.leg(None, (.27, .02, 2.02), (.100, -.05, 1.655), 1, .85)
    h.leg(None, (-.31, .00, 2.00), (-.100, -.05, 1.655), 2, .85)
    h.leg(None, (.10, -.24, 1.99), (.040, -.10, 1.69), 3, .85)
    h.leg(None, (.40, .33, 1.86), (.17, .10, 1.50), 4, .95)
    h.leg(None, (-.46, .36, 1.82), (-.18, .12, 1.49), 5, .95)
    h.leg(None, (.05, .62, 1.72), (.02, .20, 1.44), 6, .95)
    thigh, knee, arm = h.skin.s.place("thigh_r"), h.skin.s.place("calf_r"), h.skin.s.place("upperarm_r")
    h.lit = (-.22, .20, 1.50)
    h.swell((-.09, .10, 1.52), (.115, .105, .095), .06)
    h.swell((-.14, .17, 1.42), (.13, .11, .13), .06)
    h.swell(arm + V(-.01, .05, .02), (.105, .095, .10), .06)
    h.swell(thigh + (knee - thigh) * .30 + V(-.045, .015, 0), (.105, .115, .17), .06)
    h.swell(thigh + (knee - thigh) * .68 + V(-.035, .010, 0), (.080, .088, .12), .06)
    h.boils(thigh + (knee - thigh) * .35 + V(-.05, .01, 0), (.10, .11, .16), 7)
    h.boils((-.14, .18, 1.46), (.12, .11, .12), 6)
    for k, (p, way, long) in enumerate((((-.24, .30, 1.60), (-.5, .7, .6), .13), ((-.12, .36, 1.56), (-.1, .8, .6), .15), ((-.30, .22, 1.48), (-.9, .5, .3), .11), ((-.34, .04, .80), (-1, .1, .2), .11), ((-.33, .10, .70), (-1, .4, -.1), .09))):
        h.spine(p, way, long, 70 + k)
    h.root([(-.10, .02, 1.60), (-.10, -.10, 1.44), (-.02, -.13, 1.28), (.08, -.12, 1.12), (.14, -.06, .98)], .030, 1, .035)
    h.root([(.08, .08, 1.60), (.13, .14, 1.46), (.17, .20, 1.24), (.18, .10, 1.02), (.19, .02, .82), (.19, .0, .62)], .030, 2)
    h.root([(-.14, .26, 1.36), (-.17, .20, 1.12), (-.18, .06, .95)], .032, 3, .05, 12)
    h.root([(-.17, -.06, .72), (-.18, -.06, .52), (-.21, .02, .36), (-.18, .10, .22)], .030, 4, .04, 13)
    h.root([arm + V(-.04, .05, .02), h.skin.s.place("lowerarm_r") + V(0, .05, .03), h.skin.s.place("lowerarm_r") * .4 + h.skin.s.place("hand_r") * .6 + V(0, .04, .02)], .026, 5, .025, 12)


def form_c(h):
    """Hangs low on his back and leans out to his right; long legs reach from his shoulders to his calves. He is bent under a hunch, his left thigh is swollen."""
    at, _n = h.skin.hit((-.14, .95, 1.36), (-.05, .0, 1.22))
    h.phage(at, (-.50, .52, .69), .32, (.205, .205, .255), "spine_02")
    h.leg(None, (.40, .52, 1.62), (.15, .10, 1.50), 1)
    h.leg(None, (-.44, .22, 1.70), (-.17, .10, 1.50), 2)
    h.leg(None, (.52, .56, 1.02), (.185, .06, .50), 3, 1.05)
    h.leg(None, (-.52, .52, .92), (-.185, .06, .46), 4, 1.05)
    h.leg(None, (.02, .84, 1.02), (.03, .16, .90), 5)
    thigh, knee = h.skin.s.place("thigh_l"), h.skin.s.place("calf_l")
    h.lit = (.06, .30, 1.80)
    h.swell((.02, .25, 1.52), (.21, .17, .17), .07)
    h.swell((.06, .24, 1.67), (.145, .13, .13), .06)
    h.swell((.13, .16, 1.42), (.12, .12, .12), .06)
    h.swell(at + V(.03, -.04, .02), (.13, .08, .12), .06)
    h.swell(thigh + (knee - thigh) * .28 + V(.050, .015, 0), (.110, .118, .17), .06)
    h.swell(thigh + (knee - thigh) * .70 + V(.035, .010, 0), (.080, .088, .12), .06)
    h.boils((.05, .27, 1.58), (.19, .16, .18), 12)
    h.boils(thigh + (knee - thigh) * .35 + V(.05, .01, 0), (.10, .11, .16), 6)
    for k, (p, way, long) in enumerate((((.04, .36, 1.84), (.05, .55, .85), .18), ((.19, .32, 1.74), (.45, .5, .75), .15), ((-.13, .36, 1.70), (-.4, .6, .7), .14), ((.05, .50, 1.60), (.1, 1, .4), .14), ((.35, .04, .78), (1, .2, .1), .10))):
        h.spine(p, way, long, 80 + k)
    h.root([(.06, .10, 1.62), (.10, -.03, 1.56), (.09, -.12, 1.42), (.0, -.13, 1.25), (-.10, -.09, 1.06)], .030, 1, .035)
    h.root([at + V(.06, 0, -.05), (.16, .18, .98), (.20, .06, .86)], .032, 2, .05, 12)
    h.root([at + V(-.03, 0, -.06), (-.13, .18, .96), (-.18, .02, .80), (-.17, -.06, .58), (-.19, .0, .40)], .030, 3)
    h.root([(.19, -.05, .72), (.18, -.06, .52), (.22, .02, .36), (.18, .10, .22)], .030, 4, .04, 13)
    h.root([(-.10, .16, 1.52), (-.20, .10, 1.44), h.skin.s.place("lowerarm_r") + V(0, .05, .03)], .026, 5, .025, 12)


def husk_squad(soldier, glass_level, draft):
    G = R.start("HuskSquad", ["Flesh", "Glass", "Bone"])
    wave4.sound_charts(G)
    skin = Skin(soldier)
    rig = R.Rig()
    rig.bones = [(b["name"], b["parent"] if k else "", soldier.stand.at[k] * [.01, -.01, .01]) for k, b in enumerate(soldier.bones)]
    pieces, glass, heads = [], [[], [], [], []], {}
    for form, build in zip(FORMS, (form_a, form_b, form_c)):
        h = Husk(G, skin, form, glass_level)
        build(h)
        h.flesh(2850)
        pieces += h.pieces
        for level in range(4):
            glass[level] += h.glass[level]
        heads[form] = dict(bone=h.bone, centre_cm=R.ue(h.centre), radii_cm=[round(float(q) * 100, 2) for q in h.half])
        print("HUSK", form, "base", h.base.round(2), "head", h.centre.round(2), {p: sum(len(q.low.data.polygons) for q in h.pieces if q.part == p) for p in ("flesh", "legs", "roots", "claws")})
    pieces.sort(key=lambda q: q.part != "flesh")
    record = R.finish("HuskSquad", pieces, rig, 1024, .012, .05, .30, dict(claws=(.6, .34, .22), flesh=(.42, .16, .045), legs=(.5, .25, .12), roots=(.42, .14, 0)), draft, glass, cone=60, pane_slots=["Glass"],
                      after=dict(textures_metres=.6, daylight=True))
    for k, bone in enumerate(record["bones"]):
        bone["turn"] = soldier.bones[k]["world"][3:7]                             # of the bone itself in the space of the mesh, as the soldier has it
    whole = record.pop("lods")
    for i, form in enumerate(FORMS):
        lods = []
        for lod in whole:
            p = np.array(lod["p"])
            mine = np.round(p[:, 0] / 100 / APART) == i
            new, t = np.cumsum(mine) - 1, np.array(lod["t"])
            tri = mine[t[:, 0]]
            assert (mine[t].all(1) == tri).all()
            pick = lambda key: [q for q, m in zip(lod[key], mine) if m]
            lods.append(dict(p=(p[mine] - [i * APART * 100, 0, 0]).round(4).tolist(), n=pick("n"), uv=pick("uv"), c=pick("c"), w=pick("w"), t=new[t[tri]].tolist(), s=[q for q, m in zip(lod["s"], tri) if m]))
        json.dump(dict(record, name="HuskSquad_" + form, texture_of="HuskSquad", leader="/Game/RTS_Survival/Blueprints/Squads/SquadUnits/SkeletonsRus/RusSoldier/SK_RussianSoldier", head=heads[form], lods=lods), open(R.MESHES + "HuskSquad_%s.json" % form, "w"))
        print("BUILT HuskSquad_%s: triangles %s, corners %s" % (form, [len(q["t"]) for q in lods], [len(q["p"]) for q in lods]))
    os.remove(R.MESHES + "HuskSquad.json")
    return record


# ------------------------------------------------------------------------------------------------ in his real poses
S = np.diag([1.0, -1, 1])


def follow(soldier, record, pose):
    """The pose for R.bend: every bone where the soldier has it."""
    if pose is None:
        return {}
    now = soldier.frame(pose)
    return dict(world={n: (S @ (now.turn[k] @ soldier.stand.turn[k].T) @ S, now.at[k] * [.01, -.01, .01]) for k, n in enumerate(soldier.names)})


def check(soldier, record):
    """All moments of all clips: how far edges stretch, how much sinks into the man, into the ground or into the rifle."""
    lod = record["lods"][0]
    rest, _n = R.bend(record, 0, {})
    t = np.array(lod["t"])
    edges = np.unique(np.sort(np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), 1), axis=0)
    long = np.linalg.norm(rest[edges[:, 0]] - rest[edges[:, 1]], axis=1)
    edges, long = edges[long > .006], long[long > .006]
    names = np.array(soldier.names)
    main = names[[max(row, key=lambda q: q[1])[0] for row in lod["w"]]]
    glass = np.isin(np.arange(len(rest)), t[np.array(lod["s"]) == record["slots"].index("Glass")])
    some = np.arange(0, len(rest), 5)
    outside = Skin(soldier).height(rest[some]) > .012
    rows = []
    for clip in soldier.poses:
        for k in range(5):
            pose = clip, k
            q, _n = R.bend(record, 0, follow(soldier, record, pose))
            man = soldier.moved(soldier.points, soldier.weights, pose)
            ratio = np.linalg.norm(q[edges[:, 0]] - q[edges[:, 1]], axis=1) / long
            tree = BVHTree.FromPolygons(man.tolist(), soldier.faces.tolist())
            into = 0
            for p in q[some[outside]].tolist():
                at, n, _i, d = tree.find_nearest(Vector(p))
                into += d > .02 and (Vector(p) - at).dot(n) < 0
            gun = KDTree(len(q))
            for i, p in enumerate(q.tolist()):
                gun.insert(p, i)
            gun.balance()
            rifle = min(gun.find(p)[2] for p in soldier.rifle_points(pose)[::4].tolist())
            floor = min(0.0, np.percentile(man[:, 2], 2))
            worst = int(np.argmax(ratio))
            rows.append(dict(clip=clip, k=k, stretch=float(ratio.max()), at="%s %s" % (main[edges[worst, 0]], rest[edges[worst, 0]].round(2)), p99=float(np.percentile(ratio, 99)), squeeze=float(np.percentile(ratio, 1)), into=100 * into / max(1, outside.sum()), rifle=float(rifle * 100),
                             under=float((q[:, 2] < floor - .03).mean() * 100), deep=float((floor - q[:, 2].min()) * 100), head=float((floor - q[glass, 2].min()) * 100)))
    print("PARTS %s in %d moments of %d clips" % (record["name"], len(rows), len(soldier.poses)))
    for key, high in (("stretch", 1), ("p99", 1), ("into", 1), ("rifle", 0), ("under", 1), ("head", 1)):
        top = sorted(rows, key=lambda r: -r[key] if high else r[key])
        seen, out = set(), []
        for r in top:
            if r["clip"] not in seen:
                seen.add(r["clip"])
                out.append("%s/%d %.2f%s" % (r["clip"], r["k"], r[key], " " + r["at"] if key == "stretch" else ""))
        print("PARTS   %s: %s" % (key, "; ".join(out[:7])))
    return rows


def shots(soldier, args):
    records = {f: json.load(open(R.MESHES + "HuskSquad_%s.json" % f)) for f in FORMS}
    if "--no-check" not in args:
        for f in FORMS:
            check(soldier, records[f])

    def scene(file, cast, target, distance, pitch, yaw, **more):
        """cast: (form or None, pose, offset, turn)"""
        if os.environ.get("PDU_SHOT", "") not in file:
            return
        merged = None
        for form, pose, offset, spin in cast:
            if form is None:
                continue
            q, n = R.bend(records[form], more.get("level", 0), follow(soldier, records[form], pose))
            m = R.turn((0, 0, 1), spin)
            q, n, lod = (q @ m.T + offset) * [100, -100, 100], n @ m.T * [1, -1, 1], records[form]["lods"][more.get("level", 0)]
            if merged is None:
                merged = dict(p=[], n=[], uv=[], c=[], w=[], t=[], s=[])
            merged["t"] += (np.array(lod["t"]) + len(merged["p"])).tolist()
            merged["p"] += q.tolist()
            merged["n"] += n.tolist()
            merged["w"] += [[[0, 1.0]]] * len(q)
            for key in ("uv", "c", "s"):
                merged[key] += lod[key]
        d = dict(records["A"], bones=[dict(name="root", parent="", at=[0.0, 0, 0])], lods=[merged])

        def men():
            for form, pose, offset, spin in cast:
                soldier.draw(pose, offset, spin, picture="Husk_Uniform.png" if form and os.path.exists(R.OUT + "Hosts/Husk_Uniform.png") else "T_RussianSoldierAtlas_Diffuse.png")
        R.show(d, [(0, {}, (0, 0, 0), None)], file, target, distance, pitch, yaw, also=men, **{k: v for k, v in more.items() if k != "level"})
    hip, aim, jog, run = ("Idle_Rifle_Hip", 0), ("Base_Fire_Rifle_Ironsights", 0), ("Anim_SquadUnit_Jog", 0), ("Anim_SquadUnit_Sprint", 2)
    scene("HuskSquad_rest.png", [(f, hip, ((i - 1) * 2.3, 0, 0), 25) for i, f in enumerate(FORMS)], (0, 0, 1.1), 9.5, 14, -90, wide=1800, high=850)
    six = [("A", jog, (-1.6, -1.0, 0), 80), ("B", run, (.1, -1.2, 0), 86), ("C", ("Anim_SquadUnit_Jog", 2), (1.8, -.7, 0), 92), ("B", aim, (-1.0, 1.1, 0), 98), ("C", hip, (.7, .9, 0), 84), ("A", aim, (2.4, 1.3, 0), 90)]
    scene("HuskSquad_game.png", six + [(None, jog, (-4.4, .2, 0), 90), (None, aim, (-5.6, 1.2, 0), 86)], (-1.2, 0, .8), 30, 56, -90, lens=80, wide=760, high=460, samples=64)
    if "--quick" in args:
        return
    scene("HuskSquad_back.png", [(f, hip, ((i - 1) * 2.3, 0, 0), 205) for i, f in enumerate(FORMS)], (0, 0, 1.1), 9.5, 18, -90, wide=1800, high=850)
    walk = [("A", ("Anim_SquadUnit_Jog", 1)), ("B", ("Anim_SquadUnit_Jog", 3)), ("C", ("Anim_SquadUnit_Jog", 0)), ("A", run), ("C", run)]
    scene("HuskSquad_walk.png", [(f, p, ((i - 2) * 2.0, 0, 0), 60) for i, (f, p) in enumerate(walk)], (0, 0, 1.1), 14.5, 14, -90, wide=1900, high=750)
    fire = [("A", aim), ("B", aim), ("C", ("CrouchFire", 0)), ("A", ("Anim_CrouchCover_Idle", 0)), ("B", ("CrouchFire", 0))]
    scene("HuskSquad_fire.png", [(f, p, ((i - 2) * 2.0, 0, 0), 60) for i, (f, p) in enumerate(fire)], (0, 0, 1.1), 14.5, 14, -90, wide=1900, high=750)
    scene("HuskSquad_prone.png", [(f, ("Prone_Fire_1", 0), (.3, (1 - i) * 1.9, 0), 90) for i, f in enumerate(FORMS)], (0, 0, .3), 11, 30, -90, wide=1700, high=950)
    scene("HuskSquad_dead.png", [(f, (c, 4), ((i - 1) * 2.6, 0, 0), 20) for i, (f, c) in enumerate((("A", "Death_1"), ("B", "Death_2"), ("C", "AN_Infantry_CrouchDeath_Back_Anim")))], (0, .5, .3), 11, 34, -90, wide=1800, high=850)
    for level in range(1, 4):
        scene("HuskSquad_level%d.png" % level, [(f, hip, ((i - 1) * 2.3, 0, 0), 25) for i, f in enumerate(FORMS)], (0, 0, 1.1), 9.5, 14, -90, wide=1200, high=570, level=level)
