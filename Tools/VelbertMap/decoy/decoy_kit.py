"""The dummies of the three lies. build(lie, n, state) -> Kit; state "Plot" | "Stand" | "Burnt". Run in Blender through preview.py or export.py."""
from kitlib import *

import decoy_layout as DL

STYLE = {1: dict(age=0.42, pole=("pole_tar", "pole_old", "pole_tar"), board=("old0", "old1", "old2", "old3", "tar0"), beam=("beam_old",), felt=(0, 1, 2, 3, 4), cover=("Felt",), patch="Tarp", loose=0.16, miss=0.05),
         2: dict(age=0.60, pole=("pole_new", "pole_new", "pole_old"), board=("new0", "new1", "new2", "lime"), beam=("beam_new",), felt=(0, 1, 3), cover=("Felt", "Tarp", "Tarp", "Felt", "Tarp"), patch="Cloth", loose=0.05, miss=0.02),
         3: dict(age=0.36, pole=("pole_old", "pole_tar"), board=("old1", "old3", "red", "green", "tar1", "lime"), beam=("beam_old", "beam_new"), felt=(2, 3, 4), cover=("Felt", "Felt", "Cloth", "Felt", "Tarp", "Felt"), patch="Tarp", loose=0.25, miss=0.12)}


def sway(x, y, seed):
    return 0.05 * math.sin(0.9 * x + seed) + 0.04 * math.sin(1.7 * y + 2 * seed)


class Dummy:
    def __init__(self, lie, n):
        self.lie, self.n, self.st = lie, n, STYLE[lie]
        p = DL.plot(lie, n)
        self.W, self.D = p["size_ew"] / 100 - 1.0, p["size_ns"] / 100 - 1.0     # metres east-west, south-north (half a metre of air inside the plot)
        self.seed = lie * 100 + n * 10

    def kit(self, off=0):
        k = Kit(self.seed + off)
        k.age, k.cover = self.st["age"], self.st["cover"]
        return k

    def build(self, state):
        k = self.kit()
        if state == "Plot":
            self.plot(k)
        elif state == "Stand":
            self.frame(k)
            k.rng.seed(self.seed + 5)
            self.skin(k)
            self.pool(k)
        else:
            k.char = (0.34, 0.30)
            side = -1 if (self.lie + self.n) % 2 else 1
            k.keep = lambda p: side * p[0] > self.W * (.5 - self.standing)      # this end still stands, half
            self.frame(k)
            k.rng.seed(self.seed + 6)
            self.remains(k)
        return k

    def pool(self, k):
        """Lit ground in front of the hall: a card with its own additive material that follows the glow of this hall (lamps reach only 12 m)."""
        a, b = -self.W / 2 - 4, self.W / 2 + 4
        y0, y1 = -self.D / 2 - 15, -self.D / 2 + 3
        if isinstance(self, Gasometer):
            y0, y1 = -self.D / 2 - 11, self.D / 2 + 2
        k.add([(a, y0, .2), (b, y0, .2), (b, y1, .2), (a, y1, .2)], [(0, 1, 2, 3)], [[(0, 0), (1, 0), (1, 1), (0, 1)]], "Pool", (0, 0, .5))
        for s in (-1, 1):                                                          # weak light east and west of the hall: U is 2 higher, the material reads that as a third of the strength
            a, b, y0, y1 = s * self.W / 2 - 5, s * self.W / 2 + 5, -self.D / 2 - 4, self.D / 2 + 3
            a, b = (a - 5, b) if s < 0 else (a, b + 5)
            k.add([(a, y0, .17), (b, y0, .17), (b, y1, .17), (a, y1, .17)], [(0, 1, 2, 3)], [[(2, 0), (3, 0), (3, 1), (2, 1)]], "Pool", (0, 0, .5))

    # ---------------------------------------------------------- the empty plot
    def plot(self, k):
        W, D, r, st = self.W / 2, self.D / 2, k.rng, self.st
        ring = [(-W, -D), (0, -D), (W, -D), (W, 0), (W, D), (0, D), (-W, D), (-W, 0)]
        heads = []
        for x, y in ring:
            k.pole((x, y, -0.2), (x + r.uniform(-.05, .05), y, 0.75), 0.05, 0.045, "pole_new", sides=5)
            k.board((x - 0.02, y - 0.07, 0.62), (x + 0.3, y - 0.07, 0.64), 0.14, 0.02, (0, -1, 0), "lime")
            heads.append((x, y, 0.55))
        for a, b in zip(heads, heads[1:] + heads[:1]):
            k.rope(a, b, 0.12, 0.014, segs=6)
        # poles in a stack on bearers
        cx, cy, L = -W * 0.42, D * 0.25, min(9.0, W * 0.8)
        for i in (-0.35, 0.35):
            k.board((cx + i * L, cy - 1.3, 0.08), (cx + i * L, cy + 1.3, 0.08), 0.16, 0.14, (0, 0, 1), "beam_old")
        for row, count in enumerate((7, 6, 4)):
            for i in range(count):
                y, z, e = cy + (i - (count - 1) / 2) * 0.31, 0.30 + row * 0.25, r.uniform(-0.4, 0.4)
                k.pole((cx - L / 2 + e, y, z), (cx + L / 2 + e, y, z), 0.145, 0.115, r.choice(st["pole"]), sides=8)
        k.pole((cx - 1, cy - 2.6, 0.12), (cx + L * 0.55, cy - 1.9, 0.13), 0.14, 0.11, st["pole"][0])
        # rolled canvas and felt, boards
        cx, cy = W * 0.38, -D * 0.28
        for i in range(4):
            roll(k, (cx - 2.4 + r.uniform(-.2, .2), cy + i * 0.72, 0.34), (cx + 2.2, cy + i * 0.72 + r.uniform(-.1, .1), 0.34), 0.34, ("Cloth", "Cloth", "Tarp", "Felt")[i])
        for i in range(2):
            roll(k, (cx - 1.9, cy + 0.36 + i * 0.72, 0.90), (cx + 2.0, cy + 0.36 + i * 0.72, 0.92), 0.32, ("Tarp", "Cloth")[i])
        cx, cy = W * 0.45, D * 0.48
        for row in range(5):
            for i in range(6):
                k.board((cx - 2.4 + r.uniform(-.15, .15), cy + i * 0.22, 0.06 + row * 0.055), (cx + 2.4 + r.uniform(-.15, .15), cy + i * 0.22 + r.uniform(-.03, .03), 0.06 + row * 0.055), 0.19, 0.035, (0, 0, 1), r.choice(st["board"]))
        self.marks(k)
        x0, y0, h = -W * 0.02, -D * 0.05, min(5.4, D * 0.8)                      # one frame is nailed together already and waits on the ground
        for i in range(3):
            k.pole((x0 + i * 2.1, y0, 0.12), (x0 + i * 2.1 + r.uniform(-.05, .05), y0 + h, 0.12), 0.12, 0.09, st["pole"][0])
        for z in (0.3, h * .5, h - .4):
            k.board((x0 - .3, y0 + z, 0.26), (x0 + 4.5, y0 + z + r.uniform(-.05, .05), 0.26), 0.15, 0.05, (0, 0, 1), st["beam"][0])
        k.board((x0, y0 + .4, 0.31), (x0 + 4.2, y0 + h - .5, 0.31), 0.15, 0.03, (0, 0, 1), r.choice(st["board"]))
        for i in range(3):
            k.barrel((-W * 0.55 + i * 0.75, -D * 0.5 + r.uniform(-.2, .2), 0))
        k.barrel((-W * 0.55 + 2.9, -D * 0.52, 0.28), (0.9, 0.4, 0))

    def marks(self, k):
        """Holes for the poles, dug and marked with a stick."""
        r, W, D = k.rng, self.W / 2, self.D / 2
        n = max(4, round(self.W / 4.2))
        for i in range(n + 1):
            for y in (-D + .4, 0, D - .4):
                if y == 0 and i % 2:
                    continue
                x = -W + .4 + i * (self.W - .8) / n
                flat(k, "scorch", x, y, 1.5, 1.4, r.uniform(0, 6.28), 0.03)
                k.board((x + .3, y, -.1), (x + .3, y + r.uniform(-.1, .1), .8), .06, .03, (0, -1, 0), "lime")
        flat(k, "cinder", 0, -D - 0.9, self.W, 1.4)

    def skin(self, k):
        raise NotImplementedError

    def remains(self, k):
        """Rags on the poles, fallen timber, ash, fallen stove pipes."""
        W, D, r = self.W / 2, self.D / 2, k.rng
        n = max(2, round(self.W / 9))
        for i in range(n):                                                       # the ground is black under it
            for j in range(max(1, round(self.D / 9))):
                m = max(1, round(self.D / 9))
                flat(k, "scorch", -W + (i + .5) * self.W / n, -D + (j + .5) * self.D / m, self.W / n * 1.65, self.D / m * 1.65, r.uniform(0, 6.28), 0.03 + 0.012 * (i + n * j))
        keep, k.char = k.char, None
        for _ in range(int(self.W * self.D / 7)):
            x, y, a = r.uniform(-W, W), r.uniform(-D, D), r.uniform(0, 6.28)
            L, z = r.uniform(1.0, 4.2), r.uniform(0.05, 0.18)
            e = (x + L * math.cos(a), y + L * math.sin(a), z + r.uniform(0, 0.35))
            if r.random() < 0.3:
                k.pole((x, y, z + .05), e, 0.12, 0.07, "pole", "Char")
            else:
                k.board((x, y, z), e, 0.17, 0.03, (r.uniform(-.4, .4), 0, 1), r.choice(("board0", "board1", "board2")), "Char")
        y0, hh = CHAR["ash"]
        for _ in range(int(self.W * self.D / 38)):                               # heaps of ash and burnt cloth
            x, y, R, h, sd = r.uniform(-W, W) * .92, r.uniform(-D, D) * .9, r.uniform(0.9, 2.3), r.uniform(0.18, 0.5), r.uniform(0, 9)
            u0 = r.random()
            k.sheet(lambda u, v: (x + math.cos(6.2832 * u) * R * v * (1 + .22 * math.sin(3 * 6.2832 * u + sd)), y + math.sin(6.2832 * u) * R * v * (1 + .2 * math.sin(2 * 6.2832 * u + sd)),
                                  h * (1 - v) ** 1.0 * (1 + .3 * math.sin(4 * 6.2832 * u + sd) * v) - 0.02 * v), 12, 3,
                    lambda u, v: (u0 + v * R * math.cos(6.2832 * u) / 4.096, 1 - (y0 + hh / 2 + v * min(R, .74) / 4.096 * 2048 * math.sin(6.2832 * u)) / 2048), "Char", None, 0.35)
        for _ in range(3):
            k.barrel((r.uniform(-W, W) * .8, r.uniform(-D, D) * .8, 0.28), (math.cos(_ * 2.2), math.sin(_ * 2.2), 0.03), kind=1, dent=0.2)
        self.heap(k)
        self.front_cloth(k)
        self.stump(k)
        for x, y, z in [p for p in k.posts if p[2] > 1.8]:                       # rags stayed on the posts that stayed
            if r.random() > self.rags:
                continue
            w, h, a, u0, y1 = r.uniform(.7, 1.5), r.uniform(1.4, 3.0), r.uniform(-.5, .5) + (0 if abs(y) > D * .8 else 1.57 * r.randrange(2)), r.random(), CHAR["rag"][0]
            c, s_, h = math.cos(a), math.sin(a), min(h, z - .4)
            k.sheet(lambda u, v: (x + (u - .1) * w * c - 0.22 * math.sin(5 * u + 2 * v) * (1 - v) * s_, y + (u - .1) * w * s_ + 0.22 * math.sin(5 * u + 2 * v) * (1 - v) * c, z - 0.1 - h * (1 - v) * (1 - .5 * u) - 1.5 * u ** 1.4), 5, 4,
                    lambda u, v: (u0 + u * w / 4.096, 1 - (y1 + 508 - 504 * v) / 2048), "Char", lambda u, v: (1 - v) * .6 + .4 * u)
        k.char = keep

    def heap(self, k):
        """The roof came down in one piece: felt over broken boards, burnt through, sheets of tin on top."""
        r, seed = k.rng, self.seed
        A, B, H = self.heaps
        cx, cy = self.heap_at()
        bumps = [(r.uniform(-.75, .75) * A, r.uniform(-.7, .7) * B, r.uniform(1.0, 2.6), r.uniform(.15, .6) * H) for _ in range(int(A * B * .28) + 4)]

        def top(x, y):
            """Height of the heap at a place (from its middle, 1 = edge)."""
            d = math.hypot(x / A, y / B) * (1 + .13 * math.sin(3 * math.atan2(y, x) + seed) + .09 * math.sin(5 * math.atan2(y, x) + 2 * seed))
            z = sum(q * math.exp(-((x - bx) ** 2 + (y - by) ** 2) / (w * w)) for bx, by, w, q in bumps)
            return max(0, 1 - d ** 2.4) * (H * .42 + z + .07 * math.sin(3.7 * x + 2.1 * y))
        y0, hh = CHAR["ash"]
        nu, nv, u0 = 34, 9, r.random()

        def fn(u, v):
            a = 6.28319 * u
            x, y = A * 1.12 * v * math.cos(a), B * 1.12 * v * math.sin(a)
            return cx + x, cy + y, top(x, y) + .05 - .09 * v ** 4
        k.sheet(fn, nu, nv, lambda u, v: (u0 + fn(u, v)[0] / 4.096, 1 - (y0 + hh / 2 + (hh / 2 - 6) * math.sin(fn(u, v)[1] * 1.3)) / 2048), "Char", None, .32)
        for i in range(int(A * B * .75)):                                        # felt draped over it
            x, y, a, w, h = r.uniform(-.8, .8) * A, r.uniform(-.8, .8) * B, r.uniform(-.5, .5) + 1.57 * (r.random() < .25), r.uniform(1.6, 4.4), r.uniform(.8, 1.05)
            c, s, lane, du, z0 = math.cos(a), math.sin(a), r.choice(self.st["felt"]), r.random(), r.uniform(.03, .16)

            def strip(u, v):
                px, py = x + (u - .5) * w * c - (v - .5) * h * s, y + (u - .5) * w * s + (v - .5) * h * c
                return cx + px, cy + py, max(top(px, py), .02) + z0 + .07 * math.sin(6 * u + 3 * v + x) + .05 * math.sin(11 * u + y)
            k.sheet(strip, max(3, round(w / .6)), 2, lambda u, v: (du + u * w / 5.12, 1 - lerp((lane + 1) / 5 - .004, lane / 5 + .004, v)), "Felt", None, r.uniform(0, .22))
        for i in range(int(A * B * .85)):                                        # broken boards and rafters stick out of it
            x, y, a, L = r.uniform(-1, 1) * A, r.uniform(-1, 1) * B, r.uniform(0, 6.28), r.uniform(1.4, 4.2)
            z, dz = max(top(x, y), 0), r.uniform(-.2, .55) * L * .4
            p, q = (cx + x - math.cos(a) * L * .4, cy + y - math.sin(a) * L * .4, max(.05, z + .16 - dz)), (cx + x + math.cos(a) * L * .6, cy + y + math.sin(a) * L * .6, max(.06, z + .2 + dz))
            if r.random() < .3:
                k.pole(p, q, .13, .08, "pole", "Char")
            else:
                k.board(p, q, .18, .035, (r.uniform(-.5, .5), r.uniform(-.5, .5), 1), r.choice(("board0", "board1", "board2")), "Char")
        for i in range(max(2, int(A * B * .10))):
            x, y, a = r.uniform(-.7, .7) * A, r.uniform(-.7, .7) * B, r.uniform(0, 6.28)
            c, s = .75 * math.cos(a), .75 * math.sin(a)
            tin(k, (cx + x - c, cy + y - s, top(x - c, y - s) + .22), (cx + x + c, cy + y + s, top(x + c, y + s) + .26), (0, 0, 1), 1.0, r.choice((1, 1, 3)))

    def heap_at(self):
        side = -1 if (self.lie + self.n) % 2 else 1
        return -side * self.W * .10, self.D * .02

    @property
    def heaps(self):
        return self.W * .33, self.D * .40, 1.5

    def front_cloth(self, k):
        """What hangs from the front: the brick canvas, burnt off from below."""
        r, D = k.rng, self.D / 2
        for x, y, z in [p for p in k.posts if abs(p[1] + D) < .9 and p[2] > 3 and k.keep(p)]:
            w, h, u0, a0 = r.uniform(3.0, 4.3), r.uniform(1.0, 2.3), .25 * r.randrange(4), r.uniform(0, 6)
            z = min(z, 5.0)

            def cloth(u, v):
                low = h * (.55 + .45 * math.sin(3.1 * u + a0) ** 2) * (1 - .35 * u)
                return x + (u - .12) * w, y - .16 - .12 * math.sin(math.pi * u) - .10 * math.sin(7 * u + a0) * (1 - v), z - .12 - .45 * math.sin(math.pi * min(1, u * .8)) - low * (1 - v)
            k.sheet(cloth, 9, 4, lambda u, v: (u0 + u * w / 5.12, cloth(u, v)[2] / 5.12), "Cloth", lambda u, v: .8 * (1 - v), .05)
            y1, du = CHAR["rag"][0], r.random()
            k.sheet(lambda u, v: V(*cloth(u, .06)) + V(0, -.03, -1.25 * (1 - v) * (.5 + .5 * math.sin(4 * u + a0) ** 2) + .1), 9, 3, lambda u, v: (du + u * w / 4.096, 1 - (y1 + 508 - 504 * v) / 2048), "Char", lambda u, v: .8 + .2 * (1 - v))

    def stump(self, k):
        """The end that still stands: a corner of front and gable with its painted window, and a piece of roof that hangs in."""
        r, W, D, e = k.rng, self.W / 2, self.D / 2, -1 if (self.lie + self.n) % 2 else 1
        L, H, a0 = self.W * self.standing * 1.05, 4.7, r.uniform(0, 6)

        def ragged(t, seed):                                                     # 0..1: how high the cloth still reaches
            return min(1, max(.10, .74 + .30 * math.sin(5.1 * t + seed) + .16 * math.sin(13 * t + 2 * seed) - .5 * max(0, t - .55)))
        for q, n, sl in ((0, L, "Cloth"), (1, self.D * .8, "Cloth"), (2, L * .55, "Tarp")):

            def wall(u, v):
                z = .1 + (H - .1) * ragged(u, a0 + q) * v
                belly = .20 * math.sin(4.7 * u + q) * math.sin(math.pi * v) + .10 * math.sin(14 * u + a0) * v
                return ((e * (W - u * n), -D - .15 - belly, z), (e * (W + .15 + belly), -D + u * n, z), (e * (W - u * n), D + .12 + belly, z * .8))[q]
            fn = wall if (e < 0) == (q != 1) else (lambda u, v: wall(1 - u, v))
            u0 = .25 * r.randrange(4)
            k.sheet(fn, max(6, round(n / .6)), 6, lambda u, v: (u0 + (u if fn is wall else 1 - u) * n / 5.12, fn(u, v)[2] / 5.12), sl, lambda u, v: .5 * v, .10)
            y1, du = CHAR["rag"][0], r.random()                                  # black fringe along the burnt edge
            k.sheet(lambda u, v: V(*fn(u, 1)) + V(0, -.04 if q == 0 else 0, .55 * v - .28), max(6, round(n / .6)), 1, lambda u, v: (du + u * n / 4.096, 1 - (y1 + (4 + 250 * v)) / 2048), "Char", lambda u, v: .6, None)
        x = e * (W - L * .32)
        k.sheet(lambda u, v: (x + (u - .5) * 2.3, -D - .30, 1.0 + 2.9 * v * min(1, .55 + .6 * math.sin(2 * u + .6))), 4, 4, k.box_uv(PAINT, "grid"), "Paint", lambda u, v: .4 * v, .08)
        for q in range(3):                                                       # felt still nailed to the rafters, torn off towards the heap
            y, lane, du, w = lerp(-D * .85, D * .35, q / 2), r.choice(self.st["felt"]), r.random(), r.uniform(2.4, 3.4)
            n = L * r.uniform(.6, 1.1)
            k.sheet(lambda u, v: (e * (W + .1 - u * n), y + (v - .5) * w * e * -1, H + .5 - .25 * math.sin(math.pi * v) - 3.6 * max(0, u - .45) ** 1.5 * (1 + .4 * math.sin(4 * v + q)) + .12 * math.sin(9 * u + q)), 7, 4,
                    lambda u, v: (du + u * n / 5.12, 1 - lerp((lane + 1) / 5 - .004, lane / 5 + .004, v)), "Felt", lambda u, v: .5 * u, r.uniform(.05, .25))

    rags, standing = 0.5, 0.34


class Saw(Dummy):
    """Saw-tooth shed: rows of roof glass look south, felt slopes fall north, a brick front of canvas."""
    H, RISE = 5.2, 2.5

    def setup(self):
        self.teeth = max(2, round(self.D / 4.6))
        self.pitch = self.D / self.teeth
        self.nb = max(4, round(self.W / 4.2))
        self.bay = self.W / self.nb

    def roof_z(self, d):
        """Height of the roof d metres north of the front."""
        t = (d % self.pitch) / self.pitch if d < self.D - 1e-6 else 1.0
        return self.H + self.RISE * (1 - t)

    def walls(self, k):
        W, D = self.W / 2, self.D / 2
        return dict(front=Wall(k, (-W, -D), (W, -D), self.H, self.bay, seed=self.seed), east=Wall(k, (W, -D), (W, D), self.roof_z, self.pitch / 2, seed=self.seed + 1),
                    west=Wall(k, (-W, D), (-W, -D), lambda t: self.roof_z(self.D - t), self.pitch / 2, seed=self.seed + 2))

    def frame(self, k):
        self.setup()
        st, W, D, r = self.st, self.W / 2, self.D / 2, k.rng
        w = self.walls(k)
        w["front"].poles(0.14, st["pole"], 0.5)
        w["front"].rails((0.6, 2.6, 4.7), st["beam"])
        for side in ("east", "west"):
            w[side].poles(0.12, st["pole"], 0.3)
            w[side].rails((0.6, 2.7, 4.8), st["beam"])
        for j in range(self.teeth):
            y0 = -D + j * self.pitch
            y1 = y0 + self.pitch
            for i in range(self.nb + 1):
                x = -W + i * self.bay
                if 0 < i < self.nb:
                    if j or True:
                        k.pole((x, y0 + 0.02, -0.3), (x + r.uniform(-.06, .06), y0, self.H + self.RISE + r.uniform(0.0, 0.18)), 0.12, 0.09, r.choice(st["pole"]))
                    k.board((x, y0, self.H + self.RISE - 0.26), (x, y1, self.H - 0.26), 0.16, 0.07, (1, 0, 0), r.choice(st["beam"]))
                    if i % 2:
                        k.pole((x, y0 + 0.1, 2.2), (x, y0 + self.pitch * 0.55, self.H + self.RISE * 0.42), 0.06, 0.05, r.choice(st["pole"]), sides=6)
            for q in range(4):
                t = 0.06 + q * 0.29
                for i in range(self.nb):
                    x = -W + i * self.bay
                    k.board((x - 0.1, y0 + t * self.pitch, self.H + self.RISE * (1 - t) - 0.17), (x + self.bay + 0.1, y0 + t * self.pitch, self.H + self.RISE * (1 - t) - 0.17 + r.uniform(-.03, .03)), 0.10, 0.05, (0, 0.5, 1), r.choice(st["beam"]))
        for i in range(self.nb + 1):                                             # raking struts behind: nothing here stands by itself
            x = -W + i * self.bay
            k.pole((x, D, -0.3), (x, D, self.H + 0.25), 0.12, 0.09, r.choice(st["pole"]))
            if i % 2 == 0:
                k.pole((x + 0.15, D + 2.6, -0.15), (x + 0.1, D + 0.1, self.H * 0.82), 0.09, 0.07, r.choice(st["pole"]), sides=6)
        for i in range(0, self.nb, 2):
            x = -W + i * self.bay
            k.board((x, D + 0.1, 0.5), (x + self.bay, D + 0.12, self.H - 0.4), 0.13, 0.03, (0, 1, 0), r.choice(st["board"]))

    def skin(self, k):
        st, W, D, r, w = self.st, self.W / 2, self.D / 2, k.rng, self.walls(k)
        f, nb, bay = w["front"], self.nb, self.bay
        gate = nb // 2 if self.lie != 3 else 1
        torn = nb - 2                                                            # one bay hangs open: poles and lamp behind it can be seen
        f.canvas("Cloth", skip=(torn, 1 if gate != 1 else 3))
        t0, t1 = torn * bay + 0.05, (torn + 1) * bay - 0.05
        k.sheet(lambda u, v: f.at(lerp(t0, t1, u), lerp(0.5 + 3.0 * u ** 2.2, self.H - 0.05, v), 0.02 + 0.55 * (1 - v) ** 2 * u), 8, 8,
                lambda u, v: (u * bay / 5.12, lerp(0.5 + 3.0 * u ** 2.2, self.H, v) / 5.12), "Cloth", lambda u, v: (1 - v) * (0.3 + 0.7 * u), 0.62)
        new = 1 if gate != 1 else 3                                              # one bay was sewn anew: unpainted canvas with a chalk window on it
        f.canvas("Tarp" if self.lie != 2 else "Cloth", skip=[i for i in range(nb) if i != new], tone=0.95)
        for i in range(nb):
            c = (i + 0.5) * bay
            if i == gate:
                f.picture("gate", c, 0.22, 4.1, 3.9)
            elif i == torn:
                continue
            elif i == nb - 1:
                f.picture("grid", c, 0.95, 2.35, 3.5)
            else:
                f.picture("arch", c, 0.95, 2.45, 3.6)
        f.band("cornice", 0.0, 0.52, 7.3, follow_top=True)
        f.picture(("sign1", "sign2", "sign3")[self.lie - 1], (gate + 0.5) * bay, self.H - 0.95, 6.4, 0.92, 0.10, 8, 2, 0.05)
        f.picture("stencil", 0.55 * bay - 1.6, 0.35, 1.5, 0.42, 0.07, 2, 1, 0)
        f.planks(0.0, 0.62, st["board"], t0=0.0, t1=(torn) * bay, off=0.10)
        # gable ends: west in brick with one tarp, east boarded with gaps
        w["west"].canvas("Cloth")
        for i in range(self.teeth):
            w["west"].picture("grid", (i + 0.25) * self.pitch + 0.4, 1.0, 1.9, 2.9)
        w["west"].planks(0, 0.5, st["board"], off=0.08)
        w["east"].planks(0.1, self.H - 0.1, st["board"], gap=0.10, miss=0.10)
        for i in range(self.teeth):                                              # canvas in the gables above the boards
            a = i * self.pitch
            k.sheet(lambda u, v, a=a: w["east"].at(a + u * self.pitch, lerp(self.H - 0.25, max(self.H + 0.02, self.roof_z(a + min(u * self.pitch, self.pitch - .02))), v), 0.02), 6, 4,
                    lambda u, v, a=a: ((a + u * self.pitch) / 5.12, v * self.RISE / 5.12 + 0.2), "Cloth", lambda u, v: 0.3 * math.sin(math.pi * u))
        # teeth
        for j in range(self.teeth):
            y0 = -D + j * self.pitch
            zr = self.H + self.RISE
            strip = ("glaze", "lantern")[(j + self.lie) % 2]
            x0, y, ww, hh = PAINT[strip]
            u0, n = r.random(), nb // 2
            for i in range(n):                                                   # roof glass: one sheet over two bays
                a, b = lerp(-W, W, i / n), lerp(-W, W, (i + 1) / n)
                base = self.H - (0.12 if j == 0 else -0.08)
                k.sheet(lambda u, v, a=a, b=b, base=base: (lerp(a, b, u), y0 - 0.14 - 0.10 * math.sin(math.pi * v) * abs(math.sin(2 * math.pi * u)) - 0.012 * (i % 2), lerp(base, zr - 0.05 - 0.10 * abs(math.sin(2 * math.pi * u)), v)), 10, 3,
                        lambda u, v, a=a, b=b: (u0 + (lerp(a, b, u) + W) / 9.0, 1 - (y + hh - 2 - (hh - 4) * v) / 2048), "Paint", lambda u, v: 0.25 * math.sin(math.pi * v), 0.5)
            open_strip = ((W * 0.35, W * 0.62, 2),) if j == 1 else ()

            def slope(s, q, y0=y0, zr=zr):
                t = q / self.run
                x = -s
                sag = (0.13 * abs(math.sin(math.pi * (x + W) / self.bay)) - 0.05) * math.sin(math.pi * min(t * 1.1, 1)) + 0.04 * abs(math.sin(math.pi * t * 3.4))
                return x, y0 - 0.22 + t * (self.pitch + 0.10), zr + 0.06 - t * self.RISE - sag + sway(x, y0 + q, self.seed)
            self.run = math.hypot(self.pitch, self.RISE)
            felt_roof(k, slope, -W - 0.2, W + 0.2, self.run, lanes=st["felt"], loose=st["loose"], miss=st["miss"] if j else 0.0, holes=open_strip)
            for i in range(nb + 1):                                              # battens and stones hold the felt down
                x = -W + i * bay + r.uniform(-.3, .3)
                if r.random() < 0.8:
                    a, b = slope(-x, 0.1), slope(-x - r.uniform(-.2, .2), self.run - r.uniform(0.1, 1.2))
                    k.board((a[0], a[1], a[2] + 0.12), (b[0], b[1], b[2] + 0.14), 0.07, 0.035, (0, .4, 1), r.choice(st["board"]))
            k.board((-W - .3, y0 - 0.2, zr + 0.10), (0.1, y0 - 0.22, zr + 0.13), 0.24, 0.035, (0, -.2, 1), r.choice(st["board"]))
            k.board((0, y0 - 0.2, zr + 0.14), (W + .3, y0 - 0.2, zr + 0.09), 0.24, 0.035, (0, -.2, 1), r.choice(st["board"]))
        a = r.uniform(-W * 0.7, -W * 0.45)                                        # a patch of sheeting roped over the old felt
        self.patch(k, a, a + 5.6, 1 if self.teeth > 1 else 0)
        # stove pipes of tin and barrels: smoke for the pilot
        for x, j in ((-W * 0.12, 0), (W * 0.55, self.teeth - 1)):
            y, z = -D + (j + 0.45) * self.pitch, self.H + self.RISE * 0.5
            for q in range(3):
                k.barrel((x + r.uniform(-.03, .03), y, z + q * 0.87), r=0.31, dent=0.06)
            for q in range(3):
                an = 0.6 + q * 2.1
                k.rope((x + 0.3 * math.cos(an), y + 0.3 * math.sin(an), z + 2.3), (x + 1.5 * math.cos(an), y + 1.5 * math.sin(an), z - 0.2 - 0.5 * math.sin(an)), 0, 0.014, "wire")
        # guy ropes and a row of lamps under the cornice
        for i in range(0, nb + 1):
            x = -W + i * bay
            guy(k, (x, -D - 0.1, self.H + 0.2), (x + r.uniform(-.5, .5), -D - r.uniform(2.6, 3.4), 0))
        for sx in (-1, 1):
            for j in range(self.teeth):
                y = -D + j * self.pitch
                guy(k, (sx * (W + .1), y, self.H + self.RISE - 0.2), (sx * (W + r.uniform(3.0, 3.9)), y + r.uniform(-.4, .4), 0))
        for i in range(0, nb, 2):
            string_lights(k, (-W + i * bay, -D - 0.55, self.H + 0.12), (-W + min(nb, i + 2) * bay, -D - 0.55, self.H + 0.10), 0.35, 2.2)
        k.bulb((-W + (torn + 0.5) * bay, -D + 1.5, 3.2), 0.12)                    # the lamp behind the torn bay
        k.rope((-W + (torn + 0.5) * bay, -D + 1.5, 5.3), (-W + (torn + 0.5) * bay, -D + 1.5, 3.3), 0, 0.014, "wire")

    def patch(self, k, a, b, j):
        D, W = self.D / 2, self.W / 2
        y0, u0 = -D + j * self.pitch, k.rng.random()

        def fn(u, v):
            t = lerp(0.92, 0.02, v)
            x = lerp(b, a, u)
            return x + 0.25 * (v - .5), y0 - 0.2 + t * self.pitch, self.H + self.RISE * (1 - t) + 0.17 - 0.10 * abs(math.sin(math.pi * (x + W) / self.bay)) + 0.03 * math.sin(4 * u + 6 * v)
        k.sheet(fn, 9, 7, lambda u, v: (u0 + u * (b - a) / 5.12, v * self.run / 5.12), self.st["patch"], lambda u, v: 0.3 * math.sin(math.pi * u))
        for u in (0.03, 0.35, 0.68, 0.97):
            p, q = fn(u, 1), fn(u, 0)
            k.rope((p[0], p[1] - .02, p[2] + .05), (q[0], q[1], q[2] + .05), -0.02, 0.02, segs=4)


class Rolling(Dummy):
    """Long rolling hall: round roof of tin and felt, a raised lantern along the ridge, tall windows and two painted furnace mouths."""
    H, RISE = 4.7, 2.9

    def setup(self):
        self.nb = max(5, round(self.W / 4.0))
        self.bay = self.W / self.nb
        self.y0 = self.D * 0.06                                                 # ridge a little north of the middle: more roof for the camera

    def z(self, y):
        D = self.D / 2
        t = (y - self.y0) / ((D - self.y0) if y > self.y0 else (D + self.y0))
        return self.H + self.RISE * (1 - abs(t) ** 1.8)

    def walls(self, k):
        W, D, b = self.W / 2, self.D / 2, self.D / max(3, round(self.D / 3.4))
        return dict(front=Wall(k, (-W, -D), (W, -D), self.H, self.bay, seed=self.seed), east=Wall(k, (W, -D), (W, D), lambda t: self.z(t - D), b, seed=self.seed + 1),
                    west=Wall(k, (-W, D), (-W, -D), lambda t: self.z(D - t), b, seed=self.seed + 2))

    LY, LH = 1.55, 1.35                                                         # lantern: half depth, height

    def frame(self, k):
        self.setup()
        st, W, D, r, w = self.st, self.W / 2, self.D / 2, k.rng, self.walls(k)
        w["front"].poles(0.14, st["pole"], 0.4)
        w["front"].rails((0.6, 2.4, 4.3), st["beam"])
        for q in ("east", "west"):
            w[q].poles(0.12, st["pole"], 0.15)
            w[q].rails((0.6, 2.6, 4.4), st["beam"])
        ys = [lerp(-D, D, i / 8) for i in range(9)]
        for i in range(self.nb + 1):
            x = -W + i * self.bay
            k.pole((x, D, -.3), (x, D, self.H + .2), .12, .09, r.choice(st["pole"]))
            for s in (-1, 1):
                k.pole((x, self.y0 + s * self.LY, -.3), (x, self.y0 + s * self.LY, self.H + self.RISE + self.LH - .1), .13, .09, r.choice(st["pole"]))
            for a, b in zip(ys, ys[1:]):
                k.board((x, a, self.z(a) - .18), (x, b, self.z(b) - .18), .16, .06, (1, 0, 0), r.choice(st["beam"]))
            if i % 2 == 0:
                k.pole((x + .15, D + 2.4, -.15), (x + .1, D + .1, self.H * .8), .09, .07, r.choice(st["pole"]), sides=6)
                k.board((x, -D + .2, 2.6), (x, self.y0 - self.LY, self.H + self.RISE - .5), .13, .04, (1, 0, 0), r.choice(st["board"]))
        for y in ys[1:-1]:
            for i in range(self.nb):
                x = -W + i * self.bay
                k.board((x - .1, y, self.z(y) - .12), (x + self.bay + .1, y, self.z(y) - .12 + r.uniform(-.03, .03)), .1, .05, (0, .2, 1), r.choice(st["beam"]))

    def skin(self, k):
        st, W, D, r, w = self.st, self.W / 2, self.D / 2, k.rng, self.walls(k)
        f, nb, bay = w["front"], self.nb, self.bay
        fires = (1, nb - 3) if self.lie != 2 else (nb // 2 - 1, nb // 2)
        bare = nb - 1 if self.lie != 3 else 2                                   # a bay of boards only
        f.canvas("Cloth", skip=(bare,))
        f.planks(.05, self.H - .05, st["board"], t0=bare * bay, t1=(bare + 1) * bay, gap=.13, miss=.10)
        for i in range(nb):
            c = (i + .5) * bay
            if i in fires:
                f.picture("furnace", c, .2, 3.75, 3.9, .07)
            elif i != bare:
                f.picture("grid", c, .75, 2.5, 3.45)
        f.band("pipes", -.12, .55, 5.1, .12, 0, bare * bay, follow_top=True)
        f.picture(("sign2", "sign1", "sign3")[self.lie - 1], (fires[0] + 1.55) * bay, self.H - .72, 5.6, .8, .2, 8, 2, .05)
        f.planks(0, .5, st["board"], t0=0, t1=bare * bay, off=.10)
        for q in ("west", "east"):
            w[q].canvas("Cloth" if q == "west" else self.st["patch"])
            w[q].planks(0, .9, st["board"], off=.08)
        w["west"].picture("gate", self.D * .55, .2, 4.0, 4.0)
        # roof
        S, N = [], []
        for y, out in ((self.y0 - self.LY + .1, S), (self.y0 + self.LY - .1, N)):   # arc length from the lantern to the eaves
            end = -D - .25 if out is S else D + .3
            p = [(lerp(y, end, i / 40), self.z(max(-D, min(D, lerp(y, end, i / 40))))) for i in range(41)]
            q = [0.0]
            for a, b in zip(p, p[1:]):
                q.append(q[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
            out += [p, q]

        def roof(side):
            p, q = S if side < 0 else N

            def fn(s, d):
                y, z = np.interp(d, q, [a[0] for a in p]), np.interp(d, q, [a[1] for a in p])
                x = s if side < 0 else -s
                t = d / q[-1]
                return x, y, z + .06 - (.11 * abs(math.sin(math.pi * (x + W) / bay)) - .04) * math.sin(math.pi * min(1, t * 1.1)) + sway(x, y, self.seed) * .6
            return fn, q[-1]
        fs, ls = roof(-1)
        fn, ln = roof(1)
        n = max(1, round(ls / .98))
        lamps = (1, 2) if self.lie != 3 else (1,)
        holes = [(-W + (i + .12) * bay, -W + (i + .88) * bay, q) for i in range(0, nb, 2) for q in lamps]
        felt_roof(k, fs, -W - .25, W + .25, ls, lanes=st["felt"], loose=st["loose"], miss=st["miss"])
        felt_roof(k, fn, -W - .25, W + .25, ln, lanes=st["felt"], loose=st["loose"], miss=st["miss"])
        uv = k.box_uv(PAINT, "glaze")
        for i in range(0, nb, 2):                                                # roof lights: painted cloth in a wooden frame, laid on the felt
            a, b, q0, q1 = -W + (i + .1) * bay, -W + (i + .9) * bay, ls * .22, ls * .60
            du = r.randrange(5) * .125
            k.sheet(lambda u, v: V(*fs(lerp(a, b, u), lerp(q1, q0, v))) + V(0, 0, .13 - .04 * math.sin(math.pi * u) * math.sin(math.pi * v)), 6, 3, lambda u, v: (du + u * .36, uv(0, v)[1]), "Paint", lambda u, v: .3 * math.sin(math.pi * u) * math.sin(math.pi * v), .5)
            for p, q in (((a, q0), (b, q0)), ((a, q1), (b, q1)), ((a, q0), (a, q1)), ((b, q0), (b, q1))):
                k.board(V(*fs(*p)) + V(0, 0, .14), V(*fs(*q)) + V(0, 0, .14), .13, .05, (0, -.4, 1), r.choice(st["board"]))
        for i in range(1, nb, 2):                                                # sheets of tin over the leaks
            for _ in range(r.choice((2, 3, 4))):
                x, q = -W + (i + r.uniform(.05, .95)) * bay, ls * r.uniform(.12, .55)
                a, b = V(*fs(x, q + 1.5)), V(*fs(x + r.uniform(-.08, .08), q))
                tin(k, a + V(0, 0, .10), b + V(0, 0, .13), (0, -.3, 1), 1.0, r.choice(((0, 1, 1, 3), (0, 0, 2, 3), (1, 1, 2, 3))[self.lie - 1]))
        for i in range(nb + 1):
            x = -W + i * bay + r.uniform(-.2, .2)
            pts = [V(*fs(x, ls * t)) + V(0, 0, .11) for t in (.02, .34, .66, .99)]
            for a, b in zip(pts, pts[1:]):
                k.board(a, b, .08, .035, (0, -.3, 1), r.choice(st["board"]))
        # the lantern
        zt, y0 = self.H + self.RISE + self.LH, self.y0
        px, py, pw, ph = PAINT["lantern"]
        for s in (-1, 1):
            m = nb if s < 0 else nb // 2
            for i in range(m):
                a, b = (lerp(-W + .6, W - .6, (i + e) / m) * (1 if s < 0 else -1) for e in (0, 1))
                zb = self.z(y0 - self.LY) - .05
                k.sheet(lambda u, v, a=a, b=b: (lerp(a, b, u), y0 + s * (self.LY + .12 + .05 * math.sin(math.pi * v)), lerp(zb, zt - .06 - .05 * abs(math.sin(2 * math.pi * u)), v)), 6, 2,
                        lambda u, v, a=a, b=b: (.3 + lerp(a, b, u) / 6.2, 1 - (py + ph - 2 - (ph - 4) * v) / 2048) if s < 0 else ((a + (b - a) * u) / 5.12, v * .25), "Paint" if s < 0 else "Cloth", lambda u, v: .2 * math.sin(math.pi * v), .5)
        for s in (-1, 1):
            felt_roof(k, lambda x, q, s=s: (-s * x, y0 + s * q * .965, zt + .42 - q * .26 + sway(x, q, self.seed + 3) * .6), -W + .2, W - .2, self.LY + .4, lanes=st["felt"], loose=st["loose"] * .6)
        for s in (-1, 1):                                                        # gable of the lantern
            k.sheet(lambda u, v: (s * (W - .55), y0 + s * lerp(-self.LY, self.LY, u), lerp(self.H + self.RISE - .4, zt + .38 * (1 - abs(2 * u - 1)), v)), 4, 2, lambda u, v: (u * .6, v * .4), "Tarp", None)
        for i in range(3):                                                       # tar-barrel stacks on the ridge
            x = lerp(-W * .7, W * .7, i / 2) + r.uniform(-.5, .5)
            for q in range(2):
                k.barrel((x + r.uniform(-.03, .03), y0, zt + .28 + q * .87), dent=.07)
            for a in (.5, 2.6, 4.7):
                k.rope((x + .3 * math.cos(a), y0 + .3 * math.sin(a), zt + 1.8), (x + 1.9 * math.cos(a), y0 + 1.2 * math.sin(a), zt + .1), 0, .014, "wire")
        for i in range(nb + 1):
            x = -W + i * bay
            guy(k, (x, -D - .1, self.H + .15), (x + r.uniform(-.5, .5), -D - r.uniform(2.4, 3.2), 0))
        for s in (-1, 1):
            for y in (-D * .5, D * .5):
                guy(k, (s * (W + .1), y, self.z(y) - .2), (s * (W + r.uniform(2.8, 3.6)), y + r.uniform(-.4, .4), 0))
        for i in range(0, nb - 1, 2):
            string_lights(k, (-W + i * bay, -D - .5, self.H + .25), (-W + (i + 2) * bay, -D - .5, self.H + .22), .35, 2.0)


class Crane(Dummy):
    """Crane bay: a small steep hall, and beside it an open craneway of painted lattice with a bridge crane of boards."""
    H = 5.8

    def setup(self):
        self.side = -1 if self.lie != 2 else 1                                  # where the hall stands
        self.x0 = self.side * self.W * .5
        self.hw = self.W * .40                                                  # length of the hall
        self.nb = max(4, round(self.W / 4.4))
        self.bay = self.W / self.nb
        a, b = sorted((self.x0, self.x0 - self.side * self.hw))
        self.ha, self.hb = a, b

    def z(self, y):
        return self.H - .5 + 3.4 * (1 - abs(y - .8) / (self.D / 2 + (.8 if y < .8 else -.8)))

    def walls(self, k):
        D, a, b = self.D / 2, self.ha, self.hb
        return dict(front=Wall(k, (a, -D), (b, -D), self.H - .5, self.hw / max(2, round(self.hw / 3.6)), seed=self.seed), east=Wall(k, (b, -D), (b, D), lambda t: self.z(t - D), self.D / 3, seed=self.seed + 1),
                    west=Wall(k, (a, D), (a, -D), lambda t: self.z(D - t), self.D / 3, seed=self.seed + 2))

    def lattice(self, k, a, b, h, lane, n):
        """Steelwork made of boards: two chords and a zigzag."""
        a, b = V(*a), V(*b)
        up, ax = V(0, 0, h), unit(b - a)
        out = np.cross(ax, V(0, 0, 1))
        for z in (V(0, 0, 0), up):
            for i in range(max(1, n // 2)):
                m = max(1, n // 2)
                k.board(lerp(a, b, i / m) + z, lerp(a, b, (i + 1) / m) + z, .22, .07, out, lane)
        for i in range(n):
            p, q = lerp(a, b, i / n), lerp(a, b, (i + 1) / n)
            k.board(p + (up if i % 2 else 0) - out * .06, q + (0 if i % 2 else up) - out * .06, .14, .04, out, lane)

    def frame(self, k):
        self.setup()
        st, D, r, w = self.st, self.D / 2, k.rng, self.walls(k)
        for q in w.values():
            q.poles(.13, st["pole"], .2)
            q.rails((.6, 2.7, 4.8), st["beam"])
        a, b = self.ha, self.hb
        for i in range(4):
            x = lerp(a, b, i / 3)
            k.pole((x, .8, -.3), (x, .8, self.z(.8) - .1), .13, .1, r.choice(st["pole"]))
            k.pole((x, D, -.3), (x, D, self.H - .4), .12, .1, r.choice(st["pole"]))
            for y in (-D, D):
                k.board((x, y, self.H - .80), (x, .8, self.z(.8) - .32), .16, .06, (1, 0, 0), r.choice(st["beam"]))
        for t in (.12, .5, .88):
            for s in (-1, 1):
                y = .8 + s * t * (D + (-.8 if s > 0 else .8))
                k.board((a, y, self.z(y) - .26), (b, y, self.z(y) - .26), .1, .05, (0, .3 * s, 1), r.choice(st["beam"]))
        paint = ("red", "green", "lime")[self.lie - 1]
        c, e = (b, self.W / 2) if self.side < 0 else (-self.W / 2, a)            # the craneway
        n = max(3, round((e - c) / 4.2))
        for i in range(n + 1):
            x = lerp(c, e, i / n) + (.5 if i == 0 and self.side < 0 else 0) - (.5 if i == n and self.side > 0 else 0)
            for y in (-D, D):
                k.pole((x, y, -.3), (x, y, self.H + .35), .15, .12, r.choice(st["pole"]))
                s = 1 if y > 0 else -1
                k.pole((x, y + s * 1.7, -.2), (x, y + s * .1, self.H * .72), .09, .07, r.choice(st["pole"]), sides=6)
        for y in (-D, D):
            self.lattice(k, (c, y, self.H + .1), (e, y, self.H + .1), .85, paint, max(6, round((e - c) / 1.5)))
        # the bridge
        x = lerp(c, e, .58 if self.side < 0 else .42)
        self.bx = x
        for dx in (-.75, .75):
            self.lattice(k, (x + dx, -D - .5, self.H + 1.05), (x + dx, D + .5, self.H + 1.05), .95, ("lime", "red", "green")[self.lie - 1], max(6, round(self.D / 1.3)))
        for i in range(7):
            y = lerp(-D, D, i / 6)
            k.board((x - .8, y, self.H + 1.02), (x + .8, y, self.H + 1.02), .2, .05, (0, 0, 1), r.choice(st["board"]))

    def skin(self, k):
        st, D, r, w, a, b = self.st, self.D / 2, k.rng, self.walls(k), self.ha, self.hb
        f = w["front"]
        f.canvas("Cloth")
        f.picture("gate", f.L * .5, .2, 4.2, 4.0)
        for s in (.12, .88):
            f.picture("arch", f.L * s, .9, 1.9, 2.9)
        f.band("cornice", 0, .5, 7.3, follow_top=True)
        f.planks(0, .55, st["board"], off=.09)
        for q, wall in (("west", w["west"]), ("east", w["east"])):
            open_side = (q == "east") == (self.side < 0)
            if open_side:                                                        # towards the craneway: boards above, open below, light falls out
                wall.planks(3.2, self.H - .6, st["board"], gap=.09, miss=.07)
                wall.picture("furnace", wall.L * .5, .15, 3.4, 3.6, .03)
            else:
                wall.canvas("Cloth")
                wall.picture("grid", wall.L * .32, 1.2, 1.9, 2.9)
                wall.picture("grid", wall.L * .68, 1.2, 1.9, 2.9)
            k.sheet(lambda u, v, wall=wall: wall.at(u * wall.L, lerp(self.H - .7, max(self.H - .6, wall.h(min(max(u * wall.L, .02), wall.L - .02))), v), .02), 8, 3, lambda u, v: (u * self.D / 5.12, v * .6), "Cloth", None)
        zr, run = self.z(.8), []
        for s in (-1, 1):
            dy = D + (.8 if s < 0 else -.8)
            L = math.hypot(dy, 3.4) + .3
            fn = lambda x, q, s=s, L=L, dy=dy: (-s * x + (a + b) / 2 * (1 + s), .8 + s * q / (L - .3) * dy, zr + .05 - q / (L - .3) * 3.4 - .10 * math.sin(math.pi * min(1, q / L)) * abs(math.sin(math.pi * (x - a) / (b - a) * 3)) + sway(x, q, self.seed) * .6)  # noqa: E731
            run.append((fn, L))
            felt_roof(k, fn, a - .3, b + .3, L, lanes=st["felt"], loose=st["loose"], miss=st["miss"] * .6)
        fn, L = run[0]
        for t in (.2, .8) if self.lie != 3 else (.5,):                           # two roof lights
            x0, x1 = lerp(a, b, t) - 1.5, lerp(a, b, t) + 1.5
            du = r.randrange(6) * .125
            k.sheet(lambda u, v: V(*fn(lerp(x0, x1, u), lerp(L * .66, L * .24, v))) + V(0, 0, .15), 5, 3, lambda u, v: (du + u * .3, k.box_uv(PAINT, "glaze")(0, v)[1]), "Paint", None, .5)
            for p, q in (((x0, .24), (x1, .24)), ((x0, .66), (x1, .66)), ((x0, .24), (x0, .66)), ((x1, .24), (x1, .66))):
                k.board(V(*fn(p[0], p[1] * L)) + V(0, 0, .16), V(*fn(q[0], q[1] * L)) + V(0, 0, .16), .13, .05, (0, -.4, 1), r.choice(st["board"]))
        for i in range(5):
            x = lerp(a, b, r.uniform(.05, .95))
            tin(k, V(*fn(x, L * .5 + 1.2)) + V(0, 0, .12), V(*fn(x, L * .5 - .3)) + V(0, 0, .13), (0, -.6, 1), 1.0)
        for i in range(4):
            x = lerp(a - .2, b + .2, i / 3)
            k.board(V(*fn(x, .05)) + V(0, 0, .11), V(*fn(x, L - .1)) + V(0, 0, .12), .08, .035, (0, -.6, 1), r.choice(st["board"]))
        k.board((a - .3, .8, zr + .12), (b + .3, .8, zr + .10), .3, .04, (0, 0, 1), r.choice(st["board"]))
        x = lerp(a, b, .3)
        for q in range(4):
            k.barrel((x + r.uniform(-.03, .03), 2.2, zr - 1.1 + q * .87), dent=.06)
        for an in (.4, 2.5, 4.6):
            k.rope((x + .3 * math.cos(an), 2.2 + .3 * math.sin(an), zr + 2.2), (x + 2.2 * math.cos(an), 2.2 + 1.8 * math.sin(an), zr - .3 - .5 * abs(math.sin(an))), 0, .014, "wire")
        # on the bridge: a cab of painted cloth, a rope and a hook made of a barrel
        x, zb = self.bx, self.H + 1.1
        kab = Wall(k, (x - .9, -D * .35 - .9), (x + .9, -D * .35 - .9), 1.75, 1.8, foot=0, seed=3, sag=.04)
        for p, q in (((x - .9, -1), (x + .9, -1)), ((x + .9, -1), (x + .9, 1)), ((x + .9, 1), (x - .9, 1)), ((x - .9, 1), (x - .9, -1))):
            c = V(p[0], -D * .35 + p[1] * .9, zb), V(q[0], -D * .35 + q[1] * .9, zb)
            k.sheet(lambda u, v: lerp(c[0], c[1], u) + V(0, 0, v * 1.75), 3, 3, lambda u, v: (.02 + u * .17, 1 - (610 + 284 * (1 - v)) / 2048), "Paint", None, .5)
        kab.picture("lantern", .9, .85, 1.5, .62, -.10, 3, 1, 0)
        felt_roof(k, lambda s, q: (s, -D * .35 + 1.1 - q, zb + 1.8 - .06 * q), x - 1.1, x + 1.1, 2.2, lanes=st["felt"], loose=0)
        for dx in (-.16, .16):
            k.rope((x + dx, D * .25, zb), (x + dx * .6, D * .25, 2.5), 0, .028, "wire")
        k.barrel((x, D * .25, 1.65), (0, 0, 1), .34, .88, 0)
        k.board((x - .8, D * .25, 1.55), (x + .8, D * .25, 1.55), .3, .16, (0, 0, 1), "red")
        # under the crane: ingots of barrels, a heap of canvas painted hot
        c, e = (b, self.W / 2) if self.side < 0 else (-self.W / 2, a)
        for i in range(3):
            for q in range(3):
                k.barrel((lerp(c, e, .16) + i * .78 + r.uniform(-.05, .05), -D * .45 + q * .8, 0), kind=(0, 1, 0)[q])
        cx, cy, R = lerp(c, e, .40 if self.side < 0 else .7), -D * .1, min(2.2, D * .42)
        embers(k, lambda u, v: (cx + math.cos(6.2832 * u) * R * v * (1 + .12 * math.sin(18.85 * u)), cy + math.sin(6.2832 * u) * R * v * (1 + .1 * math.sin(12.57 * u + 1)), 1.25 * (1 - v ** 1.5) + .02 + .16 * math.sin(25.1 * u + 9 * v) * v * (1 - v)), 18, 6,
               lambda u, v: max(0, 1 - v * 1.15) * (.6 + .4 * math.sin(31.4 * u + 8 * v)))
        for i in range(5):
            an = i * 1.26
            k.pole((cx + 1.05 * R * math.cos(an), cy + 1.05 * R * math.sin(an), .12), (cx + 1.05 * R * math.cos(an + 1.1), cy + 1.05 * R * math.sin(an + 1.1), .12), .1, .09, r.choice(st["pole"]), sides=6)
        flat(k, "cinder", (c + e) / 2, -D * .55, abs(e - c), 2.2)
        for x in np.linspace(a, b, 4):
            guy(k, (x, -D - .1, self.H - .4), (x + r.uniform(-.4, .4), -D - r.uniform(2.3, 3.0), 0))
        for y in (-D, D):
            s = 1 if y > 0 else -1
            for x in (c + .5, (c + e) / 2, e - .3):
                guy(k, (x, y, self.H + .3), (x + r.uniform(-.5, .5), y + s * r.uniform(3.0, 3.8), 0))
        string_lights(k, (c, -D, self.H + 1.35), (e, -D, self.H + 1.35), .3, 1.7)
        string_lights(k, (c, D, self.H + 1.35), (e, D, self.H + 1.35), .3, 1.7)
        k.bulb((self.bx, D * .1, self.H + .7), .13)


class Gasometer(Dummy):
    """The felt gasometer: a drum of painted cloth and felt inside a guide frame of telegraph poles. Its ribs are real, because they are what burns."""
    rags, standing = 0.8, 0.46

    def heap_at(self):
        return 0, 0

    @property
    def heaps(self):
        return self.W * .42, self.W * .42, 2.9

    def front_cloth(self, k):
        """The painted skin slid down its posts and hangs in folds."""
        r = k.rng
        for x, y, z in [p for p in k.posts if p[2] > 5 and math.hypot(p[0], p[1]) > self.r - .5][::2]:
            a, w, h, z = math.atan2(y, x), r.uniform(1.8, 3.2), r.uniform(3.0, 6.0), min(z, self.h) - r.uniform(0, 3)
            R, u0, a0 = math.hypot(x, y) + .12, r.random(), r.uniform(0, 6)
            px, py, pw, ph = PAINT["plates"]

            def skin(u, v):
                b, low = a + (u - .3) * w / R, h * (.6 + .4 * math.sin(4 * u + a0) ** 2)
                q = R + .15 * math.sin(9 * u + a0)
                return q * math.cos(b), q * math.sin(b), max(.3, z - 2.6 * u ** 1.5 - low * (1 - v) * (1 - .4 * u))
            k.sheet(skin, 7, 5, lambda u, v: (u0 + u * w / 12.6, 1 - (py + ph - 3 - (ph - 6) * v) / 2048), "Paint", lambda u, v: .7 * (1 - v), .04)

    def stump(self, k):
        """A third of the shell stands, open to the inside like a broken egg."""
        r, e, m = k.rng, -1 if (self.lie + self.n) % 2 else 1, 9
        px, py, pw, ph = PAINT["plates"]
        a0 = r.uniform(0, 6)
        lim = lambda t: self.h * min(.92, max(.06, .16 + .62 * math.sin(math.pi * t) ** 1.4 + .10 * math.sin(17 * t + a0) + .07 * math.sin(41 * t)))  # noqa: E731
        for i in range(m):
            for j in range(8):
                z0, z1, u0 = 1.75 * j, 1.75 * (j + 1), (i * 3 + j * 5) % 8 / 8
                if min(lim(i / m), lim((i + 1) / m)) < z0 + .2:
                    continue

                def fn(u, v):
                    t = (i + u) / m
                    a = math.pi / 2 * e + (t - .5) * 2.5
                    q = self.r + .1 + .16 * math.sin(6 * t * 6.28 + a0) * (z0 + v * 1.75) / self.h + .06 * math.sin(3 * z0 + 9 * t)
                    return q * math.sin(a), -q * math.cos(a), min(lerp(z0, z1, v), lim(t))
                slot = "Paint" if (i * 7 + j * 3) % 5 else "Felt"
                if slot == "Paint":
                    k.sheet(fn, 3, 2, lambda u, v: (u0 + u * .16, 1 - (py + ph - 3 - (ph - 6) * v) / 2048), slot, lambda u, v: .15 * j / 8, r.uniform(.05, .3))
                else:
                    k.sheet(fn, 3, 2, lambda u, v: (u0 + u * .4, .2 + v * .19), slot, lambda u, v: .15 * j / 8, .1)
        y1, du = CHAR["rag"][0], r.random()
        k.sheet(lambda u, v: ((self.r + .16) * math.sin(math.pi / 2 * e + (u - .5) * 2.5), -(self.r + .16) * math.cos(math.pi / 2 * e + (u - .5) * 2.5), lim(u) + 1.0 * v - .6), 40, 1, lambda u, v: (du + u * 5, 1 - (y1 + 4 + 380 * v) / 2048), "Char", lambda u, v: .3, None)

    def setup(self):
        self.R = self.W / 2 - .55                                               # guide frame
        self.HT = self.W * 1.02
        self.n = 14 if self.lie != 3 else 11
        self.r = self.R - 1.25                                                  # the drum
        self.h = self.HT * .74
        self.dome = self.r * .20

    def p(self, i, R, z=0.0, n=None):
        a = 2 * math.pi * (i + .5) / (n or self.n)
        return V(R * math.sin(a), -R * math.cos(a), z)

    def frame(self, k):
        self.setup()
        st, r, n = self.st, k.rng, self.n
        rings = [self.HT * q for q in (.045, .27, .515, .76, .985)]
        cut = [0, .37, .70, 1.0]
        for i in range(n):                                                       # spliced posts: three poles on top of each other
            for q in range(3):
                z0, z1 = self.HT * cut[q] - (.35 if q == 0 else .5), self.HT * cut[q + 1] + (.3 if q < 2 else r.uniform(.1, .5))
                off = .13 * (q % 2)
                k.pole(self.p(i, self.R + off, z0), self.p(i, self.R + off, z1), .17 - .025 * q, .14 - .025 * q, r.choice(st["pole"]))
                if q and not k.char:
                    for dz in (.0, .3):
                        c = self.p(i, self.R + .06, self.HT * cut[q] - .35 + dz)
                        k.pole(c - V(0, 0, .06), c + V(0, 0, .06), .25, .25, "ends", sides=8, cap=False)
        for j, z in enumerate(rings):
            for i in range(n):
                a, b = self.p(i, self.R - .16, z), self.p(i + 1, self.R - .16, z)
                k.board(a, b, .24, .07, a + b - V(0, 0, 2 * z), r.choice(st["beam"]) if self.lie != 2 else "red")
                if j == 4 or j == 2:                                             # catwalks
                    k.board(self.p(i, self.R - .5, z + .16), self.p(i + 1, self.R - .5, z + .16), .5, .05, (0, 0, 1), r.choice(st["board"]))
                if j < 4 and (i + j) % (1 if self.lie == 2 else 2) == 0:
                    a, b = self.p(i, self.R + .18, z), self.p(i + 1, self.R + .18, rings[j + 1])
                    if (i // 2 + j) % 2:
                        a[2], b[2] = b[2], a[2]
                    k.board(a, b, .15, .04, self.p(i + .5, 1), r.choice(st["board"]))
        m = n * 2                                                                # ribs of the drum
        for i in range(m):
            a = self.p(i, self.r - .05, 0, m)
            k.pole(a - V(0, 0, .2), a + V(0, 0, self.h), .085, .065, r.choice(st["pole"]), sides=6)
            top = V(0, 0, self.h + self.dome)
            if i % 2 == 0:
                q = lerp(a + V(0, 0, self.h - .05), top, .5) + V(0, 0, self.dome * .22)
                k.board(a + V(0, 0, self.h - .1), q, .15, .05, (0, 0, 1), r.choice(st["beam"]))
                k.board(q, top, .15, .05, (0, 0, 1), r.choice(st["beam"]))
        for q in range(7):
            z = self.h * (q + .3) / 6.6
            for i in range(n):
                k.board(self.p(i, self.r - .16, z), self.p(i + 1, self.r - .16, z), .13, .04, self.p(i + .5, 1), r.choice(st["beam"]))
        k.pole((0, 0, -.3), (0, 0, self.h + self.dome), .2, .15, st["pole"][0])

    def skin(self, k):
        st, r, n, R = self.st, k.rng, self.n, self.r
        m = 48

        def at(a, z, off=0.0):
            """a in turns, starting south and going east."""
            rib = abs(math.sin(math.pi * a * n * 2))
            rr = R + .10 - .10 * rib * (.4 + .6 * math.sin(math.pi * min(1, z / self.h))) + off + .03 * math.sin(9 * a * 6.28 + z)
            return V(rr * math.sin(6.2832 * a), -rr * math.cos(6.2832 * a), z)
        # five lifts, each of its own stuff: painted plates, felt, plates, brick canvas nobody painted over, plates
        lifts = {1: ("plates", "plates", "Felt", "plates", "plates"), 2: ("plates", "Cloth", "plates", "plates", "plates"), 3: ("Felt", "plates", "Tarp", "plates")}[self.lie]
        q = len(lifts)
        px, py, pw, ph = PAINT["plates"]
        for j, kind in enumerate(lifts):
            z0, z1 = self.h * j / q - (.12 if j else -.12), self.h * (j + 1) / q
            parts = 6
            for i in range(parts):
                a0, a1 = (i + .5 * (j % 2)) / parts, (i + 1 + .5 * (j % 2)) / parts + .004
                kk = kind if r.random() > .14 else r.choice(("Tarp", "Felt"))
                u0, L = r.random(), (a1 - a0) * 2 * math.pi * R
                plate = (.72, .95, .62)[(i + j) % 3]
                hang = j == q - 2 and i == 0 and self.lie != 2                    # one sheet has come off at a corner
                rep = max(1, round((z1 - z0) / 1.75))

                def fn(u, v):
                    loose = max(0, (u - .72) / .28) ** 1.6 * (1 - (v % 1.0 if v < 1 else 1)) if hang else 0
                    return at(lerp(a0, a1, u), lerp(z0, z1, v) + 1.8 * loose * (1 - v) * 0 + loose * 1.3, .012 * ((i + j) % 2) + .9 * loose)
                nu, nv = m // parts, 4 * rep if kk == "plates" else 4
                if kk == "plates":                                              # the lane repeats up the drum: one sheet per repeat
                    for t in range(rep):
                        k.sheet(lambda u, v, t=t: fn(u, (t + v) / rep), nu, 2, lambda u, v: (u0 + u * L / 12.6, 1 - (py + ph - 3 - (ph - 6) * v) / 2048), "Paint", lambda u, v: .22 * math.sin(math.pi * u), plate)
                elif kk == "Felt":
                    hh = z1 - z0
                    s = max(1, round(hh / 1.0))
                    for t in range(s):
                        lane, tone, du = r.choice(st["felt"]), k.tone(.34), r.random()
                        k.sheet(lambda u, v, t=t: fn(u, (t + v * 1.06) / s) + unit(fn(u, .5) * V(1, 1, 0)) * (.035 * (1 - v)), nu, 1, lambda u, v: (du + u * L / 5.12, 1 - lerp((lane + 1) / 5 - .004, lane / 5 + .004, v)), "Felt", lambda u, v: .15 * (1 - v), tone)
                else:
                    k.sheet(fn, nu, 4, lambda u, v: (u0 + u * L / 5.12, v * (z1 - z0) / 5.12), kk, lambda u, v: .3 * math.sin(math.pi * u) * math.sin(math.pi * v))
            for i in range(n):                                                   # a batten on each lap
                z = z1 - .1
                k.board(at(i / n, z, .06), at((i + 1) / n, z, .06), .13, .035, at((i + .5) / n, 0), r.choice(st["board"]))
        # the lid: felt in wedges, tarred over
        rings = 5
        for j in range(rings):
            q0, q1 = j / rings, (j + 1) / rings
            parts = (3, 5, 7, 9, 11)[j]
            for i in range(parts):
                a0, a1 = i / parts, (i + 1) / parts + .006
                lane, tone, du, L = r.choice(st["felt"]), min(1, max(0, k.age + r.choice((-.34, -.15, 0, .1, .45)))), r.random(), (a1 - a0) * 6.2832 * R * q1
                curl = r.uniform(.2, .5) if r.random() < st["loose"] else 0

                def lid(u, v):
                    q, a = lerp(q1 + .02, max(0, q0 - .03), v), 6.2832 * lerp(a0, a1, u)
                    z = self.h + self.dome * (1 - q ** 1.7) + .06 + .02 * (rings - j) * (1 - v) - .07 * abs(math.sin(a * n)) * q + curl * max(0, (u - .7) / .3) ** 2 * (1 - v)
                    return (R + .16) * q * math.sin(a), -(R + .16) * q * math.cos(a), z
                k.sheet(lid, max(3, m // parts), 2, lambda u, v: (du + u * L / 5.12, 1 - lerp((lane + 1) / 5 - .004, lane / 5 + .004, v)), "Felt", lambda u, v: .1 + (curl > 0) * max(0, u - .7) * 3 * (1 - v), tone)
        w = 6.2832 * R / 7.3
        k.sheet(lambda u, v: at(u, self.h - 1.05 + v * .95, .075), m, 1, lambda u, v: (u * round(w), 1 - (PAINT['pipes'][1] + 126 - 124 * v) / 2048), 'Paint', None, .8)      # painted gutter under the lid
        for i in range(n):
            a = i / n
            x = V(math.sin(6.2832 * a), -math.cos(6.2832 * a), 0)
            k.board(x * R * .22 + V(0, 0, self.h + self.dome * .95 + .12), x * R * .98 + V(0, 0, self.h + self.dome * .06 + .14), .09, .035, (0, 0, 1), r.choice(st["board"]))
        for q in range(2):
            k.barrel((0, 0, self.h + self.dome - .1 + q * .87), kind=q, dent=.05)
        # painted band with the number, ladder, lamps, ropes
        num = k.box_uv(PAINT, ("sign1", "sign2", "sign3")[self.lie - 1])
        w = 6.0 / (6.2832 * R)
        k.sheet(lambda u, v: at((u - .5) * w, self.h * .60 + v * .95, .10), 10, 2, num, "Paint", None, .5)
        a = .075
        for d in (-.22, .22):
            c = V(math.cos(6.2832 * a), math.sin(6.2832 * a), 0) * d
            k.pole(at(a, 0, .22) + c, at(a, self.h + .8, .22) + c, .05, .045, "pole_new", sides=5)
        for i in range(int(self.h / .42)):
            c = V(math.cos(6.2832 * a), math.sin(6.2832 * a), 0) * .3
            k.board(at(a, .4 + i * .42, .27) - c, at(a, .4 + i * .42, .27) + c, .07, .03, at(a, 0), "new1")
        for z in (self.HT * .515 + 1.0, self.HT * .985 + 1.0):
            for i in range(n):
                string_lights(k, self.p(i, self.R + .05, z), self.p(i + 1, self.R + .05, z), .22, 2.4, .10)
        for i in range(n):
            f = self.p(i, self.R + 2.9 if i % 2 else self.R + 2.1)
            guy(k, self.p(i, self.R + .1, self.HT * (.52 if i % 2 else .3)), f, .028)


KIND = {"saw": Saw, "rolling": Rolling, "crane": Crane, "gasometer": Gasometer}


def dummy(lie, n):
    return KIND[DL.KINDS[lie].get(n, "gasometer")](lie, n)
