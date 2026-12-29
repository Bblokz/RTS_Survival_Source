"""The houses of the Bergisches Land: five houses, barn, cart shed, transformer house, each as an empty shell and as a ruin, and what remains
after a fall. Metres, front +X (the street), ridge along Y. All builders return an M (vellib). Table HOUSES at the end.
"""
import math
import random

from mathutils import Vector

from vellib import M, UP, X, Y, clamp, fill, nz, smooth, uniq

T_WALL = .30


class Field:
    """Standing height over the plot; bites = (x, y, inner radius, outer radius, low)."""

    def __init__(self, bites, seed):
        self.b, self.o = bites, (seed * 1.7 % 30, seed * 3.1 % 30, 0)

    def __call__(self, x, y):
        h = 99.0
        n = 1.0 * nz((x, y, 0), .25, self.o) + .5 * nz((x, y, 0), .8, self.o)
        for bx, by, ri, ro, low in self.b:
            d = math.hypot(x - bx, y - by) + 1.5 * n
            q = clamp((d - ri) / max(ro - ri, .01))
            if q < 1:
                h = min(h, max(.35, low + (11.5 - low) * q ** 1.4 + .5 * n))
        return h


def blobs(rng, n, s0, s1, t0, t1, r0, r1):
    out = [(rng.uniform(s0, s1), rng.uniform(t0, t1), rng.uniform(r0, r1), rng.uniform(.6, 1.2), rng.uniform(0, 9)) for _ in range(n)]
    return out


def in_blob(bl, s, t, grow=1.0):
    for a, b, r, q, o in bl:
        w = 1 + .30 * math.sin(3 * math.atan2(t - b, s - a) + o) + .15 * math.sin(7 * math.atan2(t - b, s - a) + 2 * o)
        if math.hypot((s - a) / q, t - b) < r * grow * w:
            return True
    return False


class House:
    """w along Y, d along X. storeys = heights. skin per side and storey: 'slate', 'frame', 'plaster', 'stone', 'boards', 'brick'."""

    def __init__(self, name, w, d, storeys, pitch, seed, skin, bites=(), hip=0.0, hip_sides='lr', mansard=None, north=(0, 1), decay=.5, soot=0.0, moss=0.0, eaves=.42, verge=.28,
                 base='stone', sag=.12, roof='roof', fires=(), knee=0.0):
        self.m = M(name, seed, north, soot, moss)
        self.m.fires = [(Vector(p), r) for p, r in fires]
        self.rng = random.Random(seed * 17 + 5)
        self.name, self.w, self.d, self.seed, self.skin, self.decay = name, w, d, seed, skin, decay
        self.levels = [0.0]
        for h in storeys:
            self.levels.append(self.levels[-1] + h)
        self.E = self.levels[-1] + knee
        self.tan, self.pitch, self.eaves, self.verge, self.base, self.roofband = math.tan(math.radians(pitch)), pitch, eaves, verge, base, roof
        self.mansard = mansard                                                    # (rise, tan) of the steep lower part
        self.hx, self.hy = d / 2, w / 2
        self.ridge = self.E + self.rise(self.hx)
        self.hip, self.hip_sides = hip, hip_sides                                # height that the hip takes from the top of the gable
        self.field = Field(bites, seed) if bites else None
        self.open = {k: [] for k in 'frbl'}
        self.lost = {}
        self.sag = sag
        self.walls = {'f': (Vector((self.hx, -self.hy, 0)), Y, w), 'r': (Vector((self.hx, self.hy, 0)), -X, d),
                      'b': (Vector((-self.hx, self.hy, 0)), -Y, w), 'l': (Vector((-self.hx, -self.hy, 0)), X, d)}
        self.m.info = dict(kind='ruin' if bites else 'shell', w=w, d=d)
        E, R, hy, o = self.E, self.ridge, self.hy, self.m.off

        def settle(p):
            """Old houses: the ridge sags between the gables, no line is straight."""
            q = p.copy()
            k = clamp((p.z - E * .75) / max(.1, R - E * .75))
            q.z -= sag * k * max(0, 1 - (p.y / hy) ** 2) if abs(p.y) < hy else 0
            a = .035 * smooth(.3, 3, p.z)
            q.x += a * 2 * nz((p.x * .3, p.y, p.z), .23, o)
            q.y += a * 1.4 * nz((p.x, p.y * .3, p.z), .23, (o[1], o[0], 3))
            q.z += .02 * nz(p, .4, o) * smooth(.3, 2, p.z)
            return q
        self.m.post.append(settle)

    # ------------------------------------------------------------ shapes
    def rise(self, dx):
        """Roof height over the eaves at dx metres in from the eaves line."""
        if self.mansard:
            h, t = self.mansard
            run = h / t
            return dx * t if dx < run else h + (dx - run) * self.tan
        return dx * self.tan

    def clean(self, side, s):
        """Whole top line of a wall."""
        if side in 'fb':
            return self.E
        z = self.E + self.rise(min(s, self.d - s))
        return min(z, self.ridge - self.hip) if self.hip and side in self.hip_sides else z

    def at(self, side, s, z=0.0, out=0.0):
        O, U, _ = self.walls[side]
        return O + U * s + U.cross(UP) * out + UP * z

    def torn(self, side, extra=0.0, seed=0):
        """Top line after the damage; steps like broken timber and masonry."""
        memo = {}

        def top(s):
            k = round(s, 3)
            if k not in memo:
                z = self.clean(side, s)
                if self.field:
                    p = self.at(side, clamp(s, .05, self.walls[side][2] - .05), 0, -.15)
                    h = self.field(p.x, p.y)
                    if h < z:
                        z = max(.25, h + random.Random(round(s * 977) + self.seed + ord(side)).uniform(-.35, .35) - extra)
                memo[k] = z
            return memo[k]
        return top

    def hurt(self, side):
        O, U, ln = self.walls[side]
        return self.field and any(self.field(*(O + U * ln * k / 12).xy) < self.clean(side, ln * k / 12) + .3 for k in range(13))

    # ------------------------------------------------------------ walls
    def wall(self, side):
        m, rng = self.m, self.rng
        O, U, ln = self.walls[side]
        ops, top = self.open[side], self.torn(side)
        bad = self.hurt(side)
        prof = [k for k in (self.mansard[0] / self.mansard[1], ln - self.mansard[0] / self.mansard[1])] if self.mansard and side in 'lr' else []
        if side in 'lr':
            prof += [ln / 2]
            if self.hip and side in self.hip_sides:
                r = next(x / 50 for x in range(0, 2000) if self.rise(x / 50) >= self.ridge - self.hip - self.E - 1e-6)
                prof = [p for p in prof if abs(p - ln / 2) > .01] + [r, ln - r]
        su = fill([0, ln] + prof + [o[0] - o[2] / 2 for o in ops] + [o[0] + o[2] / 2 for o in ops], .55 if bad else 1.5)
        zmax = max(self.clean(side, s) for s in su)
        sv = fill([-.4, 0, zmax] + self.levels[1:] + [o[1] for o in ops] + [o[1] + o[3] for o in ops], .6 if bad else 1.5)
        gaps = self.lost.get(side, [])

        def hole(s, t):
            for o in ops:
                if abs(s - o[0]) < o[2] / 2 and o[1] < t < o[1] + o[3]:
                    return 1
            return 2 if in_blob(gaps, s, t) else 0
        for k in range(len(self.levels)):
            z0 = -.4 if k == 0 else self.levels[k]
            z1 = self.levels[k + 1] if k + 1 < len(self.levels) else zmax
            kind = self.skin[side][min(k, len(self.skin[side]) - 1)]
            row = [z for z in sv if z0 - .01 <= z <= z1 + .01]
            if len(row) < 2:
                continue
            under = {'slate': 'boards', 'frame': 'plaster'}.get(kind, kind)
            m.panel(O, U, UP, su, row, under, T_WALL, 'room', {'stone': 'stone', 'brick': 'brick', 'boards': 'timber'}.get(under, 'plaster'), top, hole, seed=self.seed + ord(side),
                    jit=.16 if bad else .1, s0=3.7 * k + ord(side))
            if kind == 'slate':
                self.cladding(side, su, z0 if k else .55, z1, hole, bad, k)
            if kind == 'frame':
                self.frame(side, max(z0, .5 if k == 0 else z0), z1, k, top)
        if self.base:                                                            # plinth of quarry stone
            m.panel(O, U, UP, fill([0, ln] + [o[0] - o[2] / 2 for o in ops if o[1] < .4] + [o[0] + o[2] / 2 for o in ops if o[1] < .4], 1.4), [-.4, .52 + .1 * (ord(side) % 3)], self.base, .1, None,
                    self.base, None, lambda s, t: 1 if any(abs(s - o[0]) < o[2] / 2 + .02 and o[1] < .4 for o in ops) else 0, out=.09, seed=3)
        for o in ops:
            if top(o[0]) > o[1] + o[3] + .25 and not in_blob(gaps, o[0], o[1] + o[3] / 2):
                self.dress(side, *o)
        self.wall_hulls(side, su, top, ops)

    def wall_hulls(self, side, su, top, ops):
        O, U, ln = self.walls[side]
        big = [o for o in ops if o[4] in ('barn', 'pass')]
        cuts = uniq([0, ln / 2, ln] + ([ln / 4, 3 * ln / 4] if side in 'lr' or self.hurt(side) else []) + [o[0] - o[2] / 2 for o in big] + [o[0] + o[2] / 2 for o in big])
        for a, b in zip(cuts, cuts[1:]):
            zs = [top(s) for s in su if a - .01 <= s <= b + .01] or [top((a + b) / 2)]
            over = next((o for o in big if a - .02 <= o[0] - o[2] / 2 and b >= o[0] + o[2] / 2 - .02 or abs((a + b) / 2 - o[0]) < o[2] / 2), None)
            z0 = over[1] + over[3] if over else -.3
            za, zb = top(a if a > 0 else su[0]), top(b)
            if side in 'lr' and not self.hurt(side):
                pts = [(a, z0), (b, z0), (b, zb), (a, za)]
            else:
                z = sorted(zs)[max(0, len(zs) // 3)]
                pts = [(a, z0), (b, z0), (b, z), (a, z)]
            if max(p[1] for p in pts) - z0 < .4:
                continue
            N = U.cross(UP)
            self.m.hulls.append([O + U * s + UP * z + N * q for s, z in pts for q in (.05, -T_WALL)])

    def cladding(self, side, su, z0, z1, hole, bad, k):
        """Slates on battens, proud of the boards, gone in patches; a light ornament row above the ground floor."""
        m, rng = self.m, self.rng
        O, U, ln = self.walls[side]
        n = max(1, round(ln * (z1 - z0) / 22 * (1 + 2.2 * self.decay)))
        off = blobs(rng, n, 0, ln, z0, z1, .25, .55 + .55 * self.decay)
        top = self.torn(side, .25, 7)
        s2 = fill(su, .62 if bad else .95)
        rows = [(z0, z1, 'slate')]
        if k == 1 and z1 - z0 > 2.0:
            rows = [(z0, z0 + 1.5, 'pattern'), (z0 + 1.5, z1, 'slate')]

        def gone(s, t):
            h = hole(s, t)
            return h if h else (2 if in_blob(off, s, t) else 0)
        for a, b, band in rows:
            if b - a < .1:
                continue
            sv = fill([a, b] + [o[j] for o in ((x[1], x[1] + x[3]) for x in self.open[side]) for j in (0, 1) if a < o[j] < b], .5 if bad else .8)
            m.panel(O, U, UP, s2, sv, band, .055, None, 'slate', top, gone, out=.075, seed=self.seed + k, t0=a, s0=ord(side) * 1.3, jit=.11)
        for a, b, r, _, _ in off:                                                # slates that hang at the edge or lie below
            if rng.random() < .8 and not hole(a, b) and b < top(a):
                p = self.at(side, a + rng.uniform(-r, r), b - r * .9, .10)
                m.box(p, (U, (UP * .94 + U * rng.uniform(-.35, .35)).normalized(), (U.cross(UP)).normalized()), (.10, .12, .008), 'slate', omit='-z')
            if rng.random() < .75:
                m.litter([self.at(side, clamp(a + rng.uniform(-.8, .8), .2, ln - .2), .02, rng.uniform(.25, 1.0))], ('slate',))

    def frame(self, side, z0, z1, k, top):
        """Half-timbering: sill, posts, rails, corner braces. Posts stand on where the panel beside them fell."""
        m, rng = self.m, self.rng
        O, U, ln = self.walls[side]
        N, ops = U.cross(UP), [o for o in self.open[side] if o[1] < z1 - .1 and o[1] + o[3] > z0 + .1]
        gable = side in 'lr' and k >= len(self.levels) - 1
        out, w, d = .025, .17, .11
        limit = lambda s: min(z1, self.clean(side, s) - .02)  # noqa: E731

        def stick(s0, za, s1, zb, w=w, stand=False):
            """Cut at the broken top line; a post may stand on by itself for a while."""
            n = 8
            keep = 0
            for i in range(n + 1):
                s, z = s0 + (s1 - s0) * i / n, za + (zb - za) * i / n
                if z > top(s) + (rng.uniform(.3, 1.4) if stand and i > n // 2 else .05):
                    break
                keep = i
            if keep < 2:
                return
            q = keep / n
            m.beam(O + U * s0 + UP * za + N * out, O + U * (s0 + (s1 - s0) * q) + UP * (za + (zb - za) * q) + N * out, w, d, 'timber', up=N, bevel=.014, omit='-z')

        def clear(s, za, zb):
            """Pieces of a post at s that do not cross an opening."""
            parts, z = [], za
            for o in sorted((o for o in ops if abs(s - o[0]) < o[2] / 2 + .05), key=lambda o: o[1]):
                if o[1] - z > .2:
                    parts.append((z, o[1]))
                z = o[1] + o[3]
            return parts + ([(z, zb)] if zb - z > .2 else [])
        half = max(.1, ln / 2)
        ends = lambda z: (max(0, next((s / 20 for s in range(int(half * 20)) if self.clean(side, s / 20) >= z), 0)) if gable else 0)  # noqa: E731
        for z in [z0 + .09, z1 - .09] if not gable else [z0 + .09]:              # sill and plate, in lengths with scarf joints
            e = ends(z)
            c = fill([e + .02, ln - e - .02], 3.4)
            for a, b in zip(c, c[1:]):
                hit = [o for o in ops if o[1] < z < o[1] + o[3] and a < o[0] + o[2] / 2 and b > o[0] - o[2] / 2]
                if hit:
                    o = hit[0]
                    for p, q in ((a, o[0] - o[2] / 2), (o[0] + o[2] / 2, b)):
                        if q - p > .3:
                            stick(p, z, q, z, .19)
                else:
                    stick(a, z, b, z, .19)
        marks = [.09, ln - .09] + [o[0] - o[2] / 2 - .10 for o in ops] + [o[0] + o[2] / 2 + .10 for o in ops]
        posts = fill([p for p in marks if .05 < p < ln - .05], 1.25)
        posts = uniq(posts, .30)
        for s in posts:
            zt = limit(s) - .1
            for a, b in clear(s, z0 + .16, zt):
                if b - a > .3:
                    stick(s, a, s, b, stand=True)
        rails = [z0 + (z1 - z0) * q for q in ((.36, .70) if not gable else (.30, .58, .82))]
        if gable:
            top_z = max(self.clean(side, s) for s in (ln / 2, ln / 3))
            rails = [z0 + 1.05, z0 + 2.1, z0 + 3.15, z0 + 4.2]
            rails = [z for z in rails if z < top_z - .5]
        for z in rails:
            e = ends(z)
            p = [e] + [s for s in posts if e + .1 < s < ln - e - .1] + [ln - e]
            for a, b in zip(p, p[1:]):
                mid = (a + b) / 2
                if any(abs(mid - o[0]) < o[2] / 2 + .05 and o[1] - .1 < z < o[1] + o[3] + .1 for o in ops) or b - a < .25 or rng.random() < .10:
                    continue
                stick(a + .06, z, b - .06, z, .14)
        if not gable:
            for s, sg in ((posts[0], 1), (posts[-1], -1)):                       # corner braces
                run = 1.05
                if not any(abs(s + sg * run / 2 - o[0]) < o[2] / 2 + run / 2 for o in ops):
                    stick(s + sg * run, z0 + .18, s + sg * .08, z1 - .35, .15)
        else:                                                                    # rafters of the gable
            for sg, a, b in ((1, 0, half), (-1, ln, ln - half)):
                n = 7
                for i in range(n):
                    p, q = a + (b - a) * i / n, a + (b - a) * (i + 1) / n
                    if self.clean(side, q) > z0 + .1 and self.clean(side, p) - .12 >= z0 - .05:
                        stick(p, self.clean(side, p) - .13, q, self.clean(side, q) - .13, .17)

    # ------------------------------------------------------------ windows and doors
    def dress(self, side, s, z, w, h, kind, shut=None):
        m, rng, dec = self.m, self.rng, self.decay
        O, U, _ = self.walls[side]
        N = U.cross(UP)
        proud = .085 if self.skin[side][min(sum(z > lv - .01 for lv in self.levels[1:]), len(self.skin[side]) - 1)] == 'slate' else .03
        P = lambda a, b, o: O + U * (s + a) + UP * (z + b) + N * o  # noqa: E731
        if kind in ('win', 'small'):
            c = .11 if kind == 'win' else .08
            for a0, b0, a1, b1, ww in ((-w / 2 - c / 2, -.02, -w / 2 - c / 2, h + .02, c), (w / 2 + c / 2, -.02, w / 2 + c / 2, h + .02, c), (-w / 2 - c - .03, h + c / 2, w / 2 + c + .03, h + c / 2, c + .02),
                                       (-w / 2 - c - .05, -.05, w / 2 + c + .05, -.05, .09)):
                m.beam(P(a0, b0, proud), P(a1, b1, proud), ww, .06 + (.05 if b0 < 0 and b1 < 0 else 0), 'white', up=N, bevel=.01, omit='-z')
            if kind == 'win':                                                    # little cornice on top
                m.beam(P(-w / 2 - c - .09, h + c + .05, proud + .03), P(w / 2 + c + .09, h + c + .05, proud + .03), .05, .12, 'white', up=N, bevel=.012, omit='-z')
            for sg in (-1, 1):                                                   # two casements, one often gone or swung open
                r = rng.random()
                if r < .30 * dec + .05:
                    continue
                lw, swing = w / 2 - .02, (rng.uniform(.5, 1.6) if r > 1 - .32 * dec else 0)
                a = Vector(U) * -sg
                a = (a * math.cos(swing) + N * math.sin(swing)).normalized()
                H = P(sg * (w / 2 - .01), 0, -.09 if not swing else .02)
                n2 = a.cross(UP) if sg < 0 else UP.cross(a)
                for q0, q1, ww in ((Vector((.03, .02, 0)), Vector((.03, h - .02, 0)), .05), (Vector((lw - .03, .02, 0)), Vector((lw - .03, h - .02, 0)), .05), (Vector((.05, .04, 0)), Vector((lw - .05, .04, 0)), .06),
                                   (Vector((.05, h - .04, 0)), Vector((lw - .05, h - .04, 0)), .05), (Vector((.05, h * .60, 0)), Vector((lw - .05, h * .60, 0)), .035)):
                    m.beam(H + a * q0.x + UP * q0.y, H + a * q1.x + UP * q1.y, ww, .045, 'white', up=n2, bevel=0, omit='+x-x')
                for b0, b1 in ((.07, h * .60 - .02), (h * .60 + .02, h - .07)):
                    if rng.random() > .25 + .55 * dec:
                        Q = [H + a * .055 + UP * b0, H + a * (lw - .055) + UP * b0, H + a * (lw - .055) + UP * b1, H + a * .055 + UP * b1]
                        if sg > 0:
                            Q = Q[::-1]
                        if rng.random() < .35:
                            Q = Q[:3]                                            # a shard is left
                        m.face(Q, 'glass', [(0, 0), (.4, 0), (.4, .14), (0, .14)][:len(Q)])
                        m.face(Q[::-1], 'glass', [(0, 0), (.4, 0), (.4, .14), (0, .14)][:len(Q)])
            if kind == 'win' and shut is not False:
                for sg in (-1, 1):
                    r = rng.random()
                    if r < .12 + .38 * dec:
                        if rng.random() < .3:                                    # lies below the window
                            ax = m.turn(.12)
                            m.box(self.at(side, s + sg * w, .10, rng.uniform(.5, 1.1)), ax, (.27, h / 2, .02), 'green', omit='-z')
                        continue
                    hang = rng.uniform(-.16, .16) if r < .30 + .4 * dec else rng.uniform(-.015, .015)
                    open_ = rng.uniform(.08, .5) if rng.random() < .4 else .04
                    a = (U * sg * math.cos(open_) + N * math.sin(open_)).normalized()
                    v = (UP * math.cos(hang) + U * math.sin(hang)).normalized()
                    n2 = (U * -sg * math.sin(open_) + N * math.cos(open_)).normalized()
                    c0 = P(sg * (w / 2 + c + .02), h / 2 - abs(hang) * .4, proud + .045)
                    self.leaf(c0 + a * w * .24, a if sg > 0 else -a, v, n2, w * .46, h * .98)
        elif kind == 'door':
            for a0, b0, a1, b1, ww in ((-w / 2 - .08, 0, -w / 2 - .08, h, .16), (w / 2 + .08, 0, w / 2 + .08, h, .16), (-w / 2 - .22, h + .10, w / 2 + .22, h + .10, .20)):
                m.beam(P(a0, b0, proud), P(a1, b1, proud), ww, .10, 'white', up=N, bevel=.015, omit='-z')
            m.beam(P(-w / 2, h - .42, -.02), P(w / 2, h - .42, -.02), .07, .07, 'white', up=N, bevel=.01)
            if rng.random() > .35 * dec:
                sw = rng.uniform(.1, 1.2)
                a = (U * math.cos(sw) - N * math.sin(sw)).normalized()
                self.leaf(P(-w / 2, (h - .45) / 2, -.06) + a * w / 2, a, UP, a.cross(UP), w - .03, h - .47)
            for i in range(3):                                                   # worn sandstone steps
                m.box(P(rng.uniform(-.03, .03), -.12 - .02 - i * .0, .55 - .0) + UP * (-.06 + .13 * (1 - i)) + N * (.32 * i - .05), (U, N, UP), (w / 2 + .28 + .10 * i, .20, .10), 'stone', omit='-z', bevel=.02)
        elif kind == 'barn':
            m.beam(P(-w / 2 - .14, 0, .03), P(-w / 2 - .14, h + .2, .03), .26, .16, 'timber', up=N, bevel=.02, omit='-z')
            m.beam(P(w / 2 + .14, 0, .03), P(w / 2 + .14, h + .2, .03), .26, .16, 'timber', up=N, bevel=.02, omit='-z')
            m.beam(P(-w / 2 - .4, h + .15, .06), P(w / 2 + .4, h + .15, .06), .30, .22, 'timber', up=N, bevel=.02, omit='-z')
            for sg in (-1, 1):
                sw = rng.uniform(.25, 1.15) if sg < 0 else rng.uniform(.0, .3)
                drop = rng.uniform(.02, .10)
                a = (U * -sg * math.cos(sw) + N * math.sin(sw)).normalized()
                v = (UP + a * -drop).normalized()
                n2 = a.cross(v) if sg < 0 else v.cross(a)
                self.gate(P(sg * w / 2, .04, .06), a, v, n2, w / 2 - .03, h - .10, sg)

    def leaf(self, c, a, v, n, w, h):
        """Panelled leaf in green paint (shutter or door), louvres in the normal map, frame in relief."""
        m = self.m
        sp = .7
        self.u = getattr(self, 'u', 0) + 1
        s0 = .5 * (self.u * 7 % 32)
        Q = [c - a * w / 2 - v * h / 2, c + a * w / 2 - v * h / 2, c + a * w / 2 + v * h / 2, c - a * w / 2 + v * h / 2]
        st = [(s0 + .01, 0), (s0 + .49, 0), (s0 + .49, sp), (s0 + .01, sp)]
        m.face([q + n * .012 for q in Q], 'green', st)
        m.face([q - n * .022 for q in Q][::-1], 'green', st[::-1])
        for i in range(4):
            j = (i + 1) % 4
            m.face([Q[i] - n * .022, Q[j] - n * .022, Q[j] + n * .012, Q[i] + n * .012], 'green', [(s0, .02), (s0 + .4, .02), (s0 + .4, .05), (s0, .05)])
        for b in (-h / 2 + .06, 0, h / 2 - .06):
            m.beam(c - a * w / 2 + v * b + n * .016, c + a * w / 2 + v * b + n * .016, .10, .024, 'green', up=n, bevel=0, omit='-z+x-x')
        for b in (-h * .36, h * .36):                                            # strap hinges
            m.box(c + v * b + n * .034 - a * w * .1, (a, v, n), (w * .36, .018, .006), 'iron', omit='-z+x-x')

    def gate(self, H, a, v, n, w, h, sg):
        """Barn leaf: boards with gaps on a Z frame, long iron straps."""
        m, rng = self.m, self.rng
        k = max(4, round(w / .24))
        for i in range(k):
            if rng.random() < .05 + .12 * self.decay:
                continue
            low = rng.uniform(0, .35) if rng.random() < .35 else 0                # rotten foot
            c = H + a * w * (i + .5) / k + v * (h + low) / 2
            m.box(c, (a, v, a.cross(v)), (w / k / 2 - .008, (h - low) / 2, .018), 'boards' if False else 'plank', bevel=.004)
        q = -n
        for b in (.14, .5, .86):
            m.beam(H + v * h * b + q * .045, H + a * w + v * h * b + q * .045, .15, .05, 'plank', up=n, bevel=.008)
        m.beam(H + a * .08 + v * h * .16 + q * .045, H + a * (w - .08) + v * h * .48 + q * .045, .13, .045, 'plank', up=n, bevel=.008)
        for b in (.17, .83):
            m.box(H + v * h * b + n * .03 + a * w * .42, (a, v, a.cross(v)), (w * .42, .035, .008), 'iron', bevel=.004)

    # ------------------------------------------------------------ roof
    def slope(self, side):
        """One main slope as (origin on the wall plate line, U along the eaves, V up the slope, breaks [(t, dx, z)])."""
        O, U, ln = self.walls[side]
        N = U.cross(UP)
        parts = []
        if self.mansard:
            h, t = self.mansard
            parts = [(-self.eaves * .55, h / t), (h / t, self.hx)]
        else:
            parts = [(-self.eaves, self.hx)]
        return O, U, ln, N, parts

    def roof(self, lost=.4, patch=None, dormers=(), rafters=True):
        m, rng, dec, vg = self.m, self.rng, self.decay, self.verge
        for side in 'fb':
            O, U, ln, N, parts = self.slope(side)
            for q, (d0, d1) in enumerate(parts):
                z0, z1 = self.E + self.rise(d0) if d0 > 0 else self.E + d0 * (self.mansard[1] if self.mansard else self.tan), self.E + self.rise(d1)
                run, S = d1 - d0, math.hypot(d1 - d0, z1 - z0)
                V = (-N * run + UP * (z1 - z0)) / S
                org = O - N * d0 + UP * z0 - U * vg
                L = ln + 2 * vg
                hip = []
                if self.hip:                                                    # cut the corners for the half hips
                    zh = self.ridge - self.hip
                    if z1 > zh:
                        th = (zh - z0) / (z1 - z0) * S
                        hr = self.hip / self.tan * .85
                        hip = [(th, hr)]
                left, right = ('l' in self.hip_sides, 'r' in self.hip_sides) if side == 'f' else ('r' in self.hip_sides, 'l' in self.hip_sides)

                def top(s, S=S, hip=hip, L=L):
                    if hip:
                        th, hr = hip[0]
                        if left:
                            s1 = s / (hr + vg)
                            if s1 < 1:
                                return th + (S - th) * max(0, s1)
                        if right and (L - s) / (hr + vg) < 1:
                            return th + (S - th) * max(0, (L - s) / (hr + vg))
                    return S
                marks = [0, L] + ([hip[0][1] + vg] if hip and left else []) + ([L - hip[0][1] - vg] if hip and right else [])
                n = max(1, round(L * S / 38 * (.5 + 1.6 * dec)))
                deck = blobs(rng, n, .8, L - .8, S * .15, S * .92, .35, .5 + .75 * dec)
                gone = deck + blobs(rng, max(2, round(L * S / 12 * (.4 + 1.2 * lost))), .3, L - .3, 0, S, .20, .55 + .5 * lost)

                def world(s, t):
                    return org + U * s + V * t

                def fallen(s, t, extra=0.0):
                    if not self.field:
                        return False
                    p = world(s, t)
                    return self.field(p.x, p.y) < p.z + .4 + extra
                step = .62 if self.field else 1.0
                su, sv = fill(marks, step), fill([0, S] + (hip[:1] and [hip[0][0]] or []), step)
                h1 = lambda s, t: 2 if fallen(s, t) or in_blob(deck, s, t) else 0  # noqa: E731
                h2 = lambda s, t: 2 if fallen(s, t, .5) or in_blob(gone, s, t, 1.12) else 0  # noqa: E731
                add = (0, .08 if N.dot(m.north) > .3 else 0, 0)
                for dm in dormers:                                               # opening for a dormer on the front
                    if dm[0] == side and q == dm[4]:
                        a, b, tt = dm[1] - dm[2] / 2 + vg, dm[1] + dm[2] / 2 + vg, dm[3]
                        su = fill(su + [a, b], step)
                        sv = fill(sv + [min(S, tt)], step)
                        o1, o2 = h1, h2
                        h1 = lambda s, t, o=o1, a=a, b=b, tt=tt: 1 if a < s < b and t < tt else o(s, t)  # noqa: E731
                        h2 = lambda s, t, o=o2, a=a, b=b, tt=tt: 1 if a < s < b and t < tt else o(s, t)  # noqa: E731
                m.panel(org, U, V, su, sv, 'boards', .03, 'boards', 'timber', top, h1, out=0, seed=self.seed + q, jit=.2, add=(.12, 0, 0), s0=q * 3)
                m.panel(org, U, V, fill(su, step * .8), fill(sv, step * .8), self.roofband, .05, None, 'slate', top, h2, out=.06, seed=self.seed + 5 + q, jit=.17, add=add, s0=q * 5.3 + ord(side))
                for r_ in (patch or []):                                         # repairs: corrugated sheet or felt nailed over a leak
                    if r_[0] == side and q == r_[5]:
                        a, b, ww, hh, band = r_[1], r_[2], r_[3], r_[4], r_[6]
                        if not fallen(a, b) and not in_blob(deck, a, b):
                            m.panel(org, U, V, fill([a - ww / 2, a + ww / 2], .8), fill([b - hh / 2, b + hh / 2], .8), band, .012, band, band, None, None, out=.085, warp=lambda s, t: .025 * math.sin(s * 5 + t * 3), jit=0)
                            m.beam(world(a - ww / 2, b + .1) + V.cross(-U) * .12, world(a + ww / 2, b) + V.cross(-U) * .12, .08, .05, 'plank', up=U.cross(V), bevel=.008)
                if rafters:
                    inner = U.cross(V)
                    k = max(2, round((L - 2 * vg) / 1.05))
                    for i in range(k + 1):
                        s = vg + .1 + (L - 2 * vg - .2) * i / k
                        tm = top(s) - .05
                        if self.field:
                            t = 0.0
                            while t < tm and self.field(*world(s, t).xy) > world(s, t).z - .4:
                                t += .3
                            broken = t < tm
                            tm = min(tm, t + (rng.uniform(.2, 2.4) if broken else 0))
                            if self.field(*world(s, .5).xy) < self.E - .1:
                                continue
                        if tm > .5:
                            m.beam(world(s, .02) - inner * .10, world(s, tm) - inner * .10, .10, .13, 'timber', up=inner, bevel=0, omit='+z', add=(.15, 0, 0))
                # slipped slates below the holes, moss cushions along the courses
                for a, b, r, _, _ in gone:
                    for _ in range(rng.randint(0, 2)):
                        s, t = a + rng.uniform(-r, r), b - r * rng.uniform(.9, 1.3)
                        if 0 < s < L and .1 < t < top(s) - .1 and not h2(s, t):
                            tw = rng.uniform(-.7, .7)
                            aa = (U * math.cos(tw) + V * math.sin(tw)).normalized()
                            m.box(world(s, t) + U.cross(V) * .10, (aa, U.cross(V).cross(aa), U.cross(V)), (.12, .13, .008), 'roof', omit='-z')
                self.gutter(side, q, org, U, V, N, L, top, h1)
                self.roof_hulls(org, U, V, L, S, top, fallen)
        self.ridge_caps()
        if self.hip:
            for side in self.hip_sides:
                self.hip_slope(side, lost)
        self.barge()

    def roof_hulls(self, org, U, V, L, S, top, fallen):
        n = U.cross(V)
        parts = 3 if self.field else 2
        for i in range(parts):
            a, b = L * i / parts, L * (i + 1) / parts
            k = [t / 10 for t in range(1, 10) if not fallen((a + b) / 2, S * t / 10)]
            if len(k) < 5:
                continue
            t1 = S * max(k)
            self.m.hulls.append([org + U * s + V * t + n * q for s in (a, b) for t in (0, min(t1, top(s))) for q in (.05, -.12)])

    def gutter(self, side, q, org, U, V, N, L, top, hole):
        m, rng = self.m, self.rng
        if q and not self.mansard or q:
            return
        c = [0, L * rng.uniform(.3, .45), L * rng.uniform(.6, .8), L]
        for i, (a, b) in enumerate(zip(c, c[1:])):
            if hole((a + b) / 2, .3) or rng.random() < .15 + .30 * self.decay:
                continue
            drop = rng.uniform(.25, .9) if rng.random() < .30 * self.decay + .08 else rng.uniform(0, .04)
            p0, p1 = org + U * a + N * .06 - UP * .02, org + U * b + N * .06 - UP * (.02 + (drop if i % 2 else 0))
            if i % 2 == 0:
                p0 -= UP * drop
            r, seg = .075, 5
            x = (p1 - p0).normalized()
            y = UP.cross(x).normalized() * -1
            ring = lambda p, rr: [p + y * rr * math.cos(math.pi * k / seg) - UP * rr * math.sin(math.pi * k / seg) for k in range(seg + 1)]  # noqa: E731
            A, B, A2, B2 = ring(p0, r), ring(p1, r), ring(p0, r - .012), ring(p1, r - .012)
            for k in range(seg):
                st = [(a, k * .045), (b, k * .045), (b, (k + 1) * .045), (a, (k + 1) * .045)]
                m.face([A[k], B[k], B[k + 1], A[k + 1]], 'zinc', st)
                m.face([A2[k], B2[k], B2[k + 1], A2[k + 1]][::-1], 'zinc', st[::-1], (.1, .35, .1))
        for s in (.25, L - .25):                                                 # down pipes, bent or broken off
            if rng.random() < .25 + .4 * self.decay or hole(s, .3):
                continue
            t = org + U * s + N * .05 - UP * .08
            wp = self.at(side, clamp(s - self.verge, .15, L - 2 * self.verge - .15), t.z - .45, .13)
            foot = Vector((wp.x, wp.y, .15 if rng.random() < .55 else rng.uniform(1.2, 2.6)))
            m.tube(t, wp, .045, seg=6, band='zinc', caps=False)
            m.tube(wp, foot, .045, seg=6, band='zinc')

    def ridge_caps(self):
        m, rng = self.m, self.rng
        r = self.hip / self.tan * .85 if self.hip else -self.verge
        y0, y1 = -self.hy + (r if 'l' in self.hip_sides or not self.hip else -self.verge), self.hy - (r if 'r' in self.hip_sides or not self.hip else -self.verge)
        n = max(3, round((y1 - y0) / .55))
        a = math.atan(self.tan) * .9
        for i in range(n):
            y = y0 + (y1 - y0) * (i + .5) / n
            if rng.random() < .06 + .22 * self.decay or (self.field and self.field(0, y) < self.ridge + .6):
                continue
            band = 'roof' if (i // 4) % 3 else 'zinc'
            for sg in (-1, 1):
                nrm = Vector((sg * math.sin(a), 0, math.cos(a)))
                u = Vector((0, 1, 0)) * -sg
                v = nrm.cross(u)
                m.box(Vector((0, y, self.ridge + .085 + rng.uniform(-.01, .015))) + Vector((sg * math.cos(a), 0, -math.sin(a))) * .12, (u, v, nrm), ((y1 - y0) / n / 2 + .02, .13, .014), band, omit='-z')
        if not self.field or self.field(0, 0) > self.ridge:
            m.beam((0, y0 + .1, self.ridge - .1), (0, y1 - .1, self.ridge - .1), .12, .16, 'timber', bevel=0)

    def hip_slope(self, side, lost):
        """Small slope over the cut gable."""
        m, rng = self.m, self.rng
        O, U, ln = self.walls[side]
        N = U.cross(UP)
        zh, vg = self.ridge - self.hip, self.verge
        half = self.hx - next(x / 100 for x in range(0, 4000) if self.rise(x / 100) >= zh - self.E - 1e-6)
        run = self.hip / self.tan * .85 + vg
        S = math.hypot(run, self.hip)
        V = (-N * run + UP * self.hip) / S
        org = O + U * (ln / 2 - half) + N * vg + UP * zh
        y = abs((O - N * .5).y)
        if self.field and min(self.field(x, math.copysign(y, O.y)) for x in (-half * .5, 0, half * .5)) < self.ridge:
            return
        top = lambda s: S * (1 - abs(s - half) / half) + .001  # noqa: E731
        su, sv = fill([0, half, 2 * half], .6), fill([0, S], .6)
        gone = blobs(rng, 2, .3, 2 * half - .3, .2, S * .7, .2, .3 + .3 * lost)
        m.panel(org, U, V, su, sv, 'boards', .03, 'boards', 'timber', top, None, seed=3)
        m.panel(org, U, V, su, sv, self.roofband, .05, None, 'slate', top, lambda s, t: 2 if in_blob(gone, s, t) else 0, out=.06, seed=4, jit=.15)
        n = U.cross(V)
        for a, b in (((0, 0), (half, S)), ((2 * half, 0), (half, S))):
            m.beam(org + U * a[0] + V * a[1] + n * .08, org + U * b[0] + V * b[1] + n * .08, .16, .05, 'zinc', up=n, bevel=.01, omit='-z')

    def barge(self):
        """White barge boards along the verges."""
        m, rng = self.m, self.rng
        for side in 'lr':
            y = (self.hy + self.verge - .02) * (1 if side == 'r' else -1)
            for sg in (-1, 1):
                pts = [(self.hx + self.eaves * (.55 if self.mansard else 1), self.E - self.eaves * (self.mansard[1] * .55 if self.mansard else self.tan))]
                if self.mansard:
                    r = self.mansard[0] / self.mansard[1]
                    pts.append((self.hx - r, self.E + self.mansard[0]))
                zt = self.ridge - self.hip if self.hip and side in self.hip_sides else self.ridge
                xt = self.hx - next(x / 100 for x in range(0, 4000) if self.rise(x / 100) >= zt - self.E - 1e-6)
                pts.append((xt, zt))
                for (x0, z0), (x1, z1) in zip(pts, pts[1:]):
                    n = max(1, round(math.hypot(x1 - x0, z1 - z0) / 2.4))
                    for i in range(n):
                        a, b = i / n, (i + 1) / n
                        p, q = Vector((sg * (x0 + (x1 - x0) * a), y, z0 + (z1 - z0) * a - .07)), Vector((sg * (x0 + (x1 - x0) * b), y, z0 + (z1 - z0) * b - .07))
                        if rng.random() < .10 + .25 * self.decay or (self.field and min(self.field(*p.xy), self.field(*q.xy)) < max(p.z, q.z) + .3):
                            continue
                        m.beam(p, q, .22, .035, 'white', up=Vector((0, 1 if side == 'r' else -1, 0)), bevel=.008)
        for side in 'fb':                                                        # white eaves cornice
            O, U, ln = self.walls[side]
            c = fill([.02, ln - .02], 2.6)
            top = self.torn(side)
            for a, b in zip(c, c[1:]):
                if rng.random() < .12 + .25 * self.decay or min(top(a), top(b), top((a + b) / 2)) < self.E - .05:
                    continue
                m.beam(self.at(side, a, self.E - .13, .12), self.at(side, b, self.E - .13, .12), .16, .10, 'white', up=U.cross(UP), bevel=.02)

    # ------------------------------------------------------------ inside
    def inside(self, cross=(), floors=True):
        m, rng = self.m, self.rng
        hx, hy, t = self.hx - T_WALL, self.hy - T_WALL, T_WALL
        for k, z in enumerate(self.levels[1:], 1):
            bl = blobs(rng, 1 + int(3 * self.decay), -hy, hy, -hx, hx, .4, .9)
            f = lambda s, u, z=z, bl=bl: 2 if (self.field and self.field(u, -s) < z + .7) or in_blob(bl, -s, u) else 0  # noqa: E731
            step = 1.0 if self.field else 2.2
            m.panel((0, 0, z), -Y, X, fill([-hy, 0, hy], step), fill([-hx, 0, hx], step), 'boards', .05, 'boards', 'timber', None, f, seed=k, jit=.22, add=(.05, 0, .12), lines=True)
            if self.field:
                n = round(2 * hy / 1.0)
                for i in range(n + 1):                                           # joists
                    y = -hy + 2 * hy * i / n
                    ok = [x / 2 for x in range(int(-hx * 2), int(hx * 2) + 1) if self.field(x / 2, y) > z + .2]
                    if len(ok) > 2 and rng.random() < .85:
                        m.beam((min(ok), y, z - .13), (max(ok) + rng.uniform(0, .5), y, z - .13 - (rng.uniform(0, .5) if len(ok) < 3 * hx else 0)), .10, .16, 'timber', bevel=0)
        for y in cross:                                                          # partition with a doorway
            top = lambda s: min(self.E - .05, (self.field(-hx + s, y) if self.field else 99) + random.Random(int(s * 91) + self.seed).uniform(-.3, .2))  # noqa: E731,B023
            m.panel((-hx, y, 0), X, UP, fill([0, 2 * hx, hx - .5, hx + .5], .6 if self.field else 1.5), fill([0, 2.1, self.E], .7 if self.field else 1.5), 'room', .16, 'room', 'plaster', top,
                    lambda s, z: 1 if abs(s - hx) < .5 and z < 2.1 else 0, s0=5, seed=int(y * 10) + 50)

    def chimney(self, x, y, w=.95, d=.62, over=.9, cap=True):
        """Brick stack; it stands longer than the house round it."""
        m, rng = self.m, self.rng
        z1 = self.E + self.rise(self.hx - abs(x)) + over
        if self.field:
            z1 = min(z1, max(self.field(x, y) + 2.6, 2.2))
        whole = z1 >= self.E + self.rise(self.hx - abs(x)) + over - .05
        z0, k = -.3, 0
        while z0 < z1 - .05:                                                    # in lifts: colour and lean change, some mortar gone
            zt = min(z1, z0 + 1.45)
            g = .03 if k else 0
            m.box((x + rng.uniform(-g, g) * .5, y + rng.uniform(-g, g) * .5, (z0 + zt) / 2), (X, Y, UP), (d / 2, w / 2, (zt - z0) / 2), 'brick', omit='-z' + ('' if zt >= z1 - .06 else '+z'), bevel=0,
                  add=(.12 + .25 * (zt > z1 - 1), 0, 0)) if False else self.shaft(x, y, d, w, z0, zt, zt >= z1 - .06)
            z0, k = zt, k + 1
        if whole:
            for dz, g, h in ((-.42, .07, .06), (-.02, .10, .07)):
                m.box((x, y, z1 + dz), (X, Y, UP), (d / 2 + g, w / 2 + g, h), 'brick' if h == .06 else 'stone', bevel=.02, add=(.2, .05, 0))
            for q in (-.24, .24):
                m.tube((x, y + q * w, z1 + .03), (x, y + q * w, z1 + .42), .12, .10, 8, 'brick', add=(.45, 0, 0))
            zr = self.E + self.rise(self.hx - abs(x))                            # lead apron
            m.box((x + (d / 2 + .1) * (1 if x >= 0 else -1), y, zr - .05), (Y, (UP - X * (.8 if x >= 0 else -.8)).normalized().cross(Y).cross(Y) * -1 if False else UP, Y.cross(UP)), (w / 2 + .1, .14, .02), 'zinc')
        else:
            m.litter([(x + rng.uniform(-1, 1), y + rng.uniform(-1.2, 1.2), .1) for _ in range(6)], ('brick',))
        self.m.hulls.append([Vector((x + i * d / 2, y + j * w / 2, z)) for i in (-1, 1) for j in (-1, 1) for z in (0, z1)])

    def shaft(self, x, y, d, w, z0, z1, top):
        m, rng = self.m, self.rng
        c = [Vector((x + d / 2, y - w / 2, 0)), Vector((x + d / 2, y + w / 2, 0)), Vector((x - d / 2, y + w / 2, 0)), Vector((x - d / 2, y - w / 2, 0))]
        zs = [z1 + (rng.uniform(-.25, .1) if top else 0) for _ in range(4)]
        s = 0
        sp = .7
        for i in range(4):
            a, b = c[i], c[(i + 1) % 4]
            ln = (b - a).length
            z = z0
            while z < z1 - .02:
                zt = min(z1, z + sp)
                ta, tb = (zs[i], zs[(i + 1) % 4]) if zt >= z1 - .02 else (zt, zt)
                m.face([a + UP * z, b + UP * z, b + UP * tb, a + UP * ta], 'brick', [(s, 0), (s + ln, 0), (s + ln, tb - z), (s, ta - z)], (.1 + .25 * smooth(3, 9, z), 0, 0))
                z = zt
            s += ln
        if top:
            m.face([c[i] + UP * zs[i] for i in range(4)], 'brick', [(0, 0), (w, 0), (w, d), (0, d)], (.5, 0, 0))

    def corner_boards(self):
        """White corner boards of a slated house."""
        m, rng = self.m, self.rng
        for side in 'frbl':
            O, U, ln = self.walls[side]
            for k in range(len(self.levels) - 1):
                if self.skin[side][min(k, len(self.skin[side]) - 1)] != 'slate':
                    continue
                for s in (.09, ln - .09):
                    z0, z1 = max(.6, self.levels[k]), self.levels[k + 1]
                    zt = min(z1, self.torn(side)(s))
                    if zt - z0 > .6 and rng.random() > .10 + .15 * self.decay:
                        m.beam(self.at(side, s, z0, .09), self.at(side, s, zt - .02, .09), .20, .06, 'white', up=U.cross(UP), bevel=.012, omit='-z')

    def dormer(self, side, y, w, z0, h, slate=True):
        """Upright dormer with its own little gable roof; stands on the slope or on the eaves (z0 = its foot)."""
        m, rng = self.m, self.rng
        O, U, ln = self.walls[side]
        N = U.cross(UP)
        dx = 0 if z0 <= self.E + .05 else next(x / 100 for x in range(0, 4000) if self.rise(x / 100) >= z0 - self.E)
        C = O + U * y - N * (dx - .02)
        rz = (w / 2 + .18) * 1.0
        back = lambda z: next((x / 50 for x in range(0, 2000) if self.rise(x / 50) >= z - self.E), self.hx) - dx  # noqa: E731
        if self.field and self.field(*C.xy) < z0 + h + rz:
            return
        zt = z0 + h
        ww, wh = w * .52, h * .62
        su, sv = uniq([-w / 2, -ww / 2, ww / 2, w / 2, 0]), uniq([0, h * .2, h * .2 + wh, h, h + rz * .5, h + rz])
        prof = lambda s: h + rz * (1 - abs(s) / (w / 2 + .001)) * .92  # noqa: E731
        o = C + UP * z0
        m.panel(o, U, UP, su, sv, 'boards', .14, 'boards', 'white', prof, lambda s, t: 1 if abs(s) < ww / 2 and h * .2 < t < h * .2 + wh else 0)
        m.panel(o, U, UP, fill(su, .5), fill(sv, .5), 'slate', .05, None, 'slate', prof, lambda s, t: 1 if abs(s) < ww / 2 and h * .2 < t < h * .2 + wh else 0, out=.055)
        sv_, self.walls['D'], self.skin['D'], lv, self.levels = self.walls, (o, U, w), ['slate'], self.levels, [0]
        self.dress('D', 0, h * .2, ww, wh, 'win', False)
        self.levels = lv
        del self.walls['D'], self.skin['D'], sv_
        for sg in (-1, 1):                                                       # cheeks and roof
            e = o + U * sg * w / 2
            b0, b1 = max(.05, back(z0)), back(zt)
            P = [e, e + UP * h, e + UP * h - N * b1, e - N * b0]
            st = [(0, 0), (0, h), (b1, h), (b0, 0)]
            if sg < 0:
                P, st = P[::-1], st[::-1]
            m.face(P[::-1] if sg > 0 else P[::-1], 'slate', st[::-1]) if False else (m.face(P[::-1], 'slate', st[::-1]), m.face(P, 'boards', st))
            r0, r1 = o + UP * (h + rz) + N * .22, o + UP * (h + rz) - N * back(zt + rz)
            q0, q1 = e + U * sg * .20 + UP * (h - .20) + N * .22, e + U * sg * .20 + UP * (h - .20) - N * back(zt - .15)
            Q = [q0, r0, r1, q1] if sg < 0 else [q1, r1, r0, q0]
            ln2, sl = (r0 - r1).length, (r0 - q0).length
            st = [(0, 0), (0, sl), (ln2, sl), (ln2 * .8, 0)] if sg < 0 else [(ln2 * .8, 0), (ln2, sl), (0, sl), (0, 0)]
            n2 = (Q[1] - Q[0]).cross(Q[2] - Q[0]).normalized()
            flip = n2.z < 0
            if flip:
                Q, st, n2 = Q[::-1], st[::-1], -n2
            m.face([p + n2 * .05 for p in Q], self.roofband, st, (0, .1, 0))
            m.face([p for p in Q][::-1], 'boards', st[::-1])
            for i in range(4):
                j = (i + 1) % 4
                m.face([Q[i], Q[j], Q[j] + n2 * .05, Q[i] + n2 * .05], 'slate', [(0, 0), (1, 0), (1, .05), (0, .05)])
            m.beam(q0 + N * .02 - UP * .03, r0 + N * .02 - UP * .03, .16, .04, 'white', up=N, bevel=.008)
        m.beam(o + UP * (h + rz + .06) + N * .24, o + UP * (h + rz + .06) - N * (back(zt + rz) - .1), .16, .05, 'zinc', bevel=.015)

    def wire_mast(self, x, y):
        """Iron pipe through the roof with four insulators; its wires are torn and hang over the eaves to the ground. No wire runs from pole to house:
        it would stay in the air when the house falls."""
        m, rng = self.m, self.rng
        z = self.E + self.rise(self.hx - abs(x))
        top = z + 2.0
        m.tube((x, y, z - .3), (x, y, top), .045, seg=7, band='steel')
        for k, dz in enumerate((-.15, -.65)):
            m.beam((x - .42, y, top + dz), (x + .42, y, top + dz), .05, .05, 'steel', bevel=0)
            for sg in (-1, 1):
                insulator(m, (x + sg * .36, y, top + dz + .12), 1.1)
        side = 1 if x >= 0 else -1
        for k in range(3):                                                        # down the slope, over the gutter, loops on the ground
            a = Vector((x + side * .36, y, top + (-.15 if k < 2 else -.65) + .14))
            yy = y + (k - 1) * .5 + rng.uniform(-.2, .2)
            pts = [a]
            for q in (.25, .5, .75, 1.0):
                dx = abs(x) + .3 + (self.hx + self.eaves - abs(x) - .3) * q
                pts.append(Vector((side * dx, y + (yy - y) * q, self.E + self.rise(self.hx - dx) + .16 if dx < self.hx else self.E - (dx - self.hx) * self.tan + .16)))
            e = pts[-1]
            pts += [e + Vector((side * .22, 0, -.5)), Vector((e.x + side * .30, yy, e.z * .5)), Vector((e.x + side * .34, yy + .1, .25))]
            pts += [Vector((e.x + side * (.6 + .16 * g + .35 * math.cos(g * 1.1)), yy + .45 * math.sin(g * 1.1), .04)) for g in range(8)]
            m.wire(pts, .013, 'steel', 3)

    def shed_yard(self, n=10, kinds=('slate', 'timber', 'stone'), reach=1.0):
        """Loose pieces close to the walls."""
        rng = self.rng
        spots = []
        for _ in range(n):
            side = rng.choice('frbl')
            ln = self.walls[side][2]
            spots.append(self.at(side, rng.uniform(0, ln), 0, rng.uniform(.2, reach)))
        self.m.litter(spots, kinds)

    def heap(self, crest=1.5):
        """Rubble inside a ruin where the house above it is missing."""
        f, hx, hy, m = self.field, self.hx - .25, self.hy - .25, self.m

        def h(x, y):
            miss = clamp((self.ridge * .75 - f(x, y)) / (self.ridge * .75))
            edge = smooth(0, .9, min(hx - abs(x), hy - abs(y)) + .5)
            return .10 + crest * miss ** .8 * (.55 + .45 * edge) * (.8 + .6 * nz((x, y, 0), .35, m.off))
        at = m.bed(-hx, hx, -hy, hy, h, self.seed, .85, hull=(2, 3))
        r = self.rng
        pts = []
        for _ in range(int(self.w * self.d * .60)):
            x, y = r.uniform(-hx + .4, hx - .4), r.uniform(-hy + .4, hy - .4)
            if h(x, y) > .3:
                pts.append((x, y, at(x, y)))
        m.litter(pts, ('slate', 'timber', 'timber', 'stone', 'plaster', 'brick', 'zinc'), 1.15)

    def spill(self, n):
        """What rolled out over the broken walls."""
        r, m = self.rng, self.m
        for _ in range(n * 6):
            side = r.choice('frbl')
            s = r.uniform(.3, self.walls[side][2] - .3)
            if self.torn(side)(s) < self.clean(side, s) - .8:
                m.litter([self.at(side, s, .02, r.uniform(.15, 1.25) ** 1.2)], ('slate', 'stone', 'timber', 'plaster', 'brick'), r.uniform(.6, 1.1))
                n -= 1
                if n <= 0:
                    return


# ====================================================================================================================== the pieces
def build(h, cross=(), roof={}, chim=(), corner=True, dormers=(), heap=1.5, inside=True, mast=None):
    for side in 'frbl':
        h.wall(side)
    h.roof(dormers=dormers, **roof)
    if corner:
        h.corner_boards()
    if inside:
        h.inside(cross)
    for c in chim:
        h.chimney(*c)
    if mast and not h.field:
        h.wire_mast(*mast)
    if h.field:
        h.heap(heap)
        h.spill(int(h.w + h.d))
    else:
        h.shed_yard(int((h.w + h.d) * .8))
    return h.m


def cols(ln, n, w, h, z, edge=1.35, kind='win', skip=()):
    return [(edge + (ln - 2 * edge) * i / max(1, n - 1), z, w, h, kind) for i in range(n) if i not in skip]


def slate_house(name, seed, bites=(), decay=.4, **kw):
    """All in slate, white and green: two storeys, half hips, an ornament row over the ground floor."""
    h = House(name, 12.0, 9.2, (2.95, 2.75), 47, seed, {k: ['slate'] for k in 'frbl'}, bites, hip=2.0, decay=decay, **kw)
    W, D = h.w, h.d
    h.open['f'] = cols(W, 5, .95, 1.45, .95, skip=(2,)) + [(W / 2, 0, 1.1, 2.35, 'door')] + cols(W, 5, .95, 1.4, 3.85)
    h.open['b'] = cols(W, 4, .95, 1.35, 1.0, 1.8, skip=(1,)) + [(W * .39, 0, .95, 2.1, 'door')] + cols(W, 4, .95, 1.35, 3.85, 1.8)
    h.open['l'] = cols(D, 3, .9, 1.4, .95, 1.6) + cols(D, 3, .9, 1.35, 3.85, 1.6) + [(D / 2 - .8, 6.35, .7, 1.0, 'small'), (D / 2 + .8, 6.35, .7, 1.0, 'small')]
    h.open['r'] = cols(D, 2, .9, 1.4, .95, 2.4) + cols(D, 3, .9, 1.35, 3.85, 1.6) + [(D / 2, 6.35, .8, 1.05, 'small')]
    return build(h, (-1.2, 2.4), dict(lost=decay, patch=[('f', 3.6, 3.0, 1.9, 1.5, 0, 'sheet'), ('b', 8.5, 2.2, 1.6, 2.2, 0, 'felt')]), [(-.6, -2.4), (.4, 3.4, .75, .6, .8)], mast=(1.4, 4.2))


def frame_house(name, seed, bites=(), decay=.4, **kw):
    """Black timber, white panels, green shutters; the weather gable (left) and the attic in slate."""
    h = House(name, 12.6, 9.4, (2.75, 2.55), 50, seed, {'f': ['frame'], 'b': ['frame'], 'r': ['frame', 'frame', 'frame'], 'l': ['slate']}, bites, hip=1.3, hip_sides='l', decay=decay, sag=.18, **kw)
    W, D = h.w, h.d
    h.open['f'] = cols(W, 5, .9, 1.25, 1.0, 1.4, skip=(3,)) + [(1.4 + (W - 2.8) * .75, 0, 1.15, 2.2, 'door')] + cols(W, 6, .85, 1.2, 3.65, 1.3)
    h.open['b'] = cols(W, 4, .85, 1.1, 1.05, 1.9, skip=(2,)) + [(W * .62, 0, 1.0, 2.05, 'door')] + cols(W, 4, .85, 1.15, 3.65, 1.9)
    h.open['l'] = cols(D, 3, .85, 1.25, 1.0, 1.7) + cols(D, 3, .85, 1.2, 3.65, 1.7) + [(D / 2, 6.1, .8, 1.1, 'small')]
    h.open['r'] = cols(D, 3, .85, 1.2, 1.0, 1.7) + cols(D, 3, .85, 1.15, 3.65, 1.7) + [(D / 2 - .75, 6.1, .65, 1.0, 'small'), (D / 2 + .75, 6.1, .65, 1.0, 'small')]
    h.lost = {'r': [(6.6, 4.6, .55, 1, 1)], 'b': [(3.4, 1.4, .6, 1, 2)]} if not bites else {}
    return build(h, (-2.2, 1.9), dict(lost=decay, patch=[('b', 4.0, 2.4, 2.0, 1.6, 0, 'sheet'), ('f', 9.6, 4.6, 1.5, 1.4, 0, 'plank')]), [(.5, .1), ], corner=True)


def farm_house(name, seed, bites=(), decay=.5, **kw):
    """Long farmhouse: living part on the left over quarry stone, the barn door of the threshing floor on the right."""
    h = House(name, 17.2, 10.4, (3.0, 2.3), 46, seed, {'f': ['stone', 'frame'], 'b': ['stone', 'frame'], 'l': ['stone', 'slate', 'slate'], 'r': ['frame', 'frame', 'boards']}, bites, hip=2.2, decay=decay, sag=.30,
              eaves=.55, moss=.08, **kw)
    W, D = h.w, h.d
    h.open['f'] = cols(9.6, 4, .85, 1.15, 1.05, 1.3, skip=(2,)) + [(6.0, 0, 1.15, 2.15, 'door'), (12.9, 0, 3.5, 3.5, 'barn')] + cols(9.6, 4, .8, 1.05, 3.65, 1.3) + [(16.0, 1.3, .7, .8, 'small')]
    h.open['b'] = cols(W, 5, .8, 1.0, 1.15, 1.6, skip=(3,)) + [(12.3, 0, 1.6, 2.2, 'pass')] + cols(W, 5, .8, 1.0, 3.7, 1.6)
    h.open['l'] = cols(D, 3, .85, 1.15, 1.05, 1.8) + cols(D, 3, .8, 1.1, 3.65, 1.8) + [(D / 2 - 1, 6.0, .7, .9, 'small'), (D / 2 + 1, 6.0, .7, .9, 'small')]
    h.open['r'] = [(2.2, 1.2, .7, .7, 'small'), (D / 2, 0, 1.3, 2.2, 'pass'), (8.2, 1.2, .7, .7, 'small'), (D / 2, 5.6, 1.1, 1.5, 'pass')]
    h.lost = {'b': [(9.3, 4.4, .6, 1, 1)], 'r': [(2.4, 4.1, .55, 1.1, 4)]} if not bites else {}
    return build(h, (.9,), dict(lost=decay, patch=[('f', 12.5, 3.2, 2.6, 2.4, 0, 'sheet'), ('f', 5.0, 5.2, 1.6, 1.4, 0, 'felt'), ('b', 6.0, 3.6, 3.0, 1.9, 0, 'sheet')]), [(-.4, -3.2, 1.1, .7)], corner=True, mast=(1.6, -6.2))


def inn(name, seed, bites=(), decay=.4, **kw):
    """The wayside inn: mansard roof, dormers, slated upper floor with ornament, timber ground floor, sign on an iron arm."""
    h = House(name, 14.6, 10.2, (3.15, 2.75), 27, seed, {'f': ['frame', 'slate'], 'b': ['plaster', 'slate'], 'l': ['slate'], 'r': ['frame', 'slate']}, bites, mansard=(2.75, math.tan(math.radians(68))), decay=decay, sag=.10,
              verge=.24, **kw)
    W, D = h.w, h.d
    h.open['f'] = [(1.5, .95, 1.25, 1.6, 'win'), (3.9, .95, 1.25, 1.6, 'win'), (W / 2, 0, 1.4, 2.5, 'door'), (W - 3.9, .95, 1.25, 1.6, 'win'), (W - 1.5, .95, 1.25, 1.6, 'win')] + cols(W, 7, .9, 1.45, 4.0, 1.4)
    h.open['b'] = cols(W, 5, .9, 1.35, 1.0, 1.6, skip=(1,)) + [(4.4, 0, 1.0, 2.1, 'door')] + cols(W, 5, .9, 1.4, 4.0, 1.6)
    h.open['l'] = cols(D, 3, .9, 1.45, 1.0, 1.9) + cols(D, 3, .9, 1.4, 4.0, 1.9) + [(D / 2, 6.6, .9, 1.3, 'small')]
    h.open['r'] = cols(D, 3, .9, 1.45, 1.0, 1.9) + cols(D, 3, .9, 1.4, 4.0, 1.9) + [(D / 2 - .9, 6.6, .8, 1.2, 'small'), (D / 2 + .9, 6.6, .8, 1.2, 'small')]
    m = build(h, (-2.6, 2.6), dict(lost=decay, patch=[('b', 5.0, 1.4, 1.8, 1.4, 0, 'sheet'), ('b', 9.5, 2.6, 2.4, 1.6, 1, 'felt')]), [(.8, -4.2), (-.8, 4.0)], mast=(1.2, 6.3))
    for y in (W / 2 - 4.3, W / 2, W / 2 + 4.3):
        h.dormer('f', y, 1.75 if abs(y - W / 2) > .1 else 2.5, h.E + .35, 1.55 if abs(y - W / 2) > .1 else 1.8)
    # sign arm at the left of the door
    s, z = W / 2 - 1.75, 3.35
    if h.torn('f')(s) > z + .3:
        a = h.at('f', s, z + .55, .08)
        tip = a + X * 1.45
        m.beam(a, tip, .05, .05, 'iron', bevel=.008)
        m.beam(a - UP * .75, a + X * .9 - UP * .02, .04, .04, 'iron', bevel=.006)
        m.tube(a + UP * .15, a - UP * .9, .03, seg=6, band='iron')
        for q in (.45, 1.25):
            m.beam(a + X * q, a + X * q - UP * .16, .02, .02, 'iron', bevel=0)
        ax = (X, (UP + Y * .06).normalized(), X.cross(UP))
        c = a + X * .85 - UP * .46
        m.plate(c, (X, UP, X.cross(UP)), 1.15, .56, 'signs', 'inn', .025, 'inn')
        for u, v, w2, h2 in ((0, .30, 1.25, .05), (0, -.30, 1.25, .05), (.60, 0, .05, .62), (-.60, 0, .05, .62)):
            m.box(c + X * u + UP * v, ax, (w2 / 2, h2 / 2, .03), 'iron', bevel=.008)
        m.tube(tip - X * .05, tip - X * .05 - UP * .2, .012, seg=5, band='iron')
        L = tip - X * .05 - UP * .36
        m.box(L, (X, Y, UP), (.09, .09, .13), 'glass', bevel=.01)
        m.tube(L + UP * .13, L + UP * .24, .13, .02, 6, 'iron')
    if not bites:                                                                # bench and a table that nobody took away
        y = 4.4
        m.beam((h.hx + .95, y - 1, .45), (h.hx + .95, y + 1, .45), .34, .05, 'plank', bevel=.01)
        for q in (-.8, .8):
            m.beam((h.hx + .95, y + q, 0), (h.hx + .95, y + q, .43), .28, .07, 'plank', up=X, bevel=.01)
    return m


def cottage(name, seed, bites=(), decay=.5, **kw):
    """Small Kotten: quarry stone below, slated gable, a lean-to at the side."""
    h = House(name, 8.6, 7.2, (2.45,), 50, seed, {'f': ['stone'], 'b': ['stone'], 'l': ['stone', 'slate'], 'r': ['stone', 'frame']}, bites, knee=.75, decay=decay, sag=.22, eaves=.5, moss=.14, base=None, **kw)
    W, D = h.w, h.d
    h.open['f'] = [(1.5, .95, .85, 1.1, 'win'), (4.0, 0, 1.05, 2.05, 'door'), (6.6, .95, .85, 1.1, 'win')]
    h.open['b'] = [(2.0, 1.0, .8, 1.0, 'win'), (6.2, 1.0, .8, 1.0, 'win')]
    h.open['l'] = [(2.2, .95, .8, 1.05, 'win'), (5.0, .95, .8, 1.05, 'win'), (D / 2, 3.5, .85, 1.1, 'win')]
    h.open['r'] = [(D / 2, 3.5, .85, 1.1, 'win')]
    m = build(h, (-.6,), dict(lost=decay, patch=[('f', 6.3, 2.4, 1.7, 1.5, 0, 'sheet')]), [(-.3, .4, .85, .6)])
    # lean-to on the right side, boards and felt
    if not bites or h.field(0, h.hy + .5) > 3:
        y0, y1, d, z0, z1 = h.hy, h.hy + 2.3, 4.6, 1.95, 2.75
        for x in (-d / 2 + .1, d / 2 - .1):
            m.beam((x, y1 - .1, 0), (x, y1 - .1, z0), .14, .14, 'timber', bevel=.015)
        m.panel((d / 2, y0, 0), Y, UP, fill([0, 2.3], .8), fill([-.1, z1], .9), 'boards', .035, 'boards', 'timber', lambda s: z1 - (z1 - z0) * s / 2.3, lambda s, t: 1 if .5 < s < 1.6 and t < 1.9 else 0)
        m.panel((d / 2, y1, 0), -X, UP, fill([0, d], .9), [-.1, .9, z0], 'boards', .035, 'boards', 'timber', None, lambda s, t: 2 if in_blob([(3.3, .5, .55, 1, 1)], s, t) else 0)
        m.panel((-d / 2, y1, 0), -Y, UP, fill([0, 2.3], .8), fill([-.1, z1], .9), 'boards', .035, 'boards', 'timber', lambda s: z0 + (z1 - z0) * s / 2.3)
        S = math.hypot(2.6, z1 - z0)
        V = Vector((0, -2.6, (z1 - z0) * 2.6 / 2.3)).normalized()
        o = Vector((d / 2 + .2, y1 + .3, z0 - .08))
        gone = [(3.4, 1.0, .5, 1.1, 2)]
        m.panel(o, -X, V, fill([0, d + .4], .8), fill([0, S], .8), 'boards', .03, 'boards', 'timber', None, lambda s, t: 2 if in_blob(gone, s, t) else 0, add=(.1, 0, 0))
        m.panel(o, -X, V, fill([0, d + .4], .7), fill([0, S], .7), 'felt', .015, None, 'felt', None, lambda s, t: 2 if in_blob(gone, s, t, 1.35) else 0, out=.025, warp=lambda s, t: .012 * math.sin(4 * s + t))
        m.hull_box((-d / 2, y0, -.2), (d / 2, y1, z0))
    return m


def barn(name, seed, bites=(), decay=.6, **kw):
    """Timber barn: boards, wagon doors front and back, sheet over the worst holes."""
    h = House(name, 14.0, 9.4, (3.9,), 45, seed, {'f': ['boards'], 'b': ['boards'], 'l': ['boards', 'boards'], 'r': ['boards', 'boards']}, bites, decay=decay, sag=.34, eaves=.6, moss=.05, **kw)
    W, D = h.w, h.d
    h.open['f'] = [(W / 2, 0, 3.6, 3.45, 'barn'), (2.3, 0, 1.1, 2.0, 'pass')]
    h.open['b'] = [(W / 2, 0, 3.6, 3.45, 'barn')]
    h.open['l'] = [(D / 2, 5.0, 1.2, 1.5, 'pass')]
    h.open['r'] = [(D / 2, 5.0, 1.2, 1.5, 'pass'), (2.4, 1.4, .7, .7, 'small')]
    h.lost = {'f': [(11.6, 1.0, .75, .8, 1)], 'l': [(2.4, 1.0, .8, .8, 3), (7.4, 2.8, .5, .7, 3)], 'b': [(2.6, 2.6, .8, .7, 2)]}
    m = build(h, (), dict(lost=decay, patch=[('f', 3.3, 3.4, 3.2, 2.2, 0, 'sheet'), ('b', 9.6, 4.0, 2.4, 3.0, 0, 'sheet'), ('f', 11.4, 5.4, 1.6, 1.3, 0, 'felt')]), corner=False, inside=False)
    rng = h.rng
    for y in (-W / 2 + .2, -W / 6 - .4, W / 6 + .4, W / 2 - .2):                  # inner frame: it carries the ruin
        zt = 99 if not h.field else h.field(0, y)
        for x in (-2.6, 2.6):
            m.beam((x, y, 0), (x, y, min(5.6, zt + rng.uniform(.2, 1))), .22, .22, 'timber', bevel=.02)
        if zt > 4.2:
            m.beam((-h.hx + .3, y, 3.75), (h.hx - .3, y, 3.75), .20, .24, 'timber', bevel=.02)
            for sg in (-1, 1):
                m.beam((sg * 2.6, y, 2.7), (sg * 3.7, y, 3.7), .14, .14, 'timber', bevel=.012)
    for side in 'frbl':                                                           # rails and cover battens in relief
        O, U, ln = h.walls[side]
        t = h.torn(side)
        big = [o for o in h.open[side] if o[1] < .5]
        for z in (1.3, 2.75) if side in 'lr' else (2.0,):
            for a, b in zip(fill([.1, ln - .1], 2.3), fill([.1, ln - .1], 2.3)[1:]):
                if min(t(a), t(b)) > z + .3 and not any(a < o[0] + o[2] / 2 and b > o[0] - o[2] / 2 for o in big) and rng.random() < .85:
                    m.beam(h.at(side, a, z, .02), h.at(side, b, z, .02), .13, .07, 'timber', up=U.cross(UP), bevel=.012, omit='-z')
    if not bites:                                                                 # old hay on the loft edge and floor
        m.bed(-h.hx + .5, -1.0, 2.6, h.hy - .5, lambda x, y: .0, 1, 1) if False else None
        for x, y, r, z in ((-2.6, 4.6, 1.6, 1.3), (-1.6, 5.4, 1.1, .8)):
            hay_heap(m, x, y, r, z, seed)
    return m


def hay_heap(m, x, y, r, h, seed, band='hay', z0=0.0, rings=5, seg=12):
    o = (seed % 17, 3.0, 1.0)
    P = lambda i, k: Vector((x, y, z0)) + Vector((math.cos(k * 2 * math.pi / seg), math.sin(k * 2 * math.pi / seg), 0)) * (r * math.sin(i / rings * math.pi / 2) * (1 + .22 * nz((i, k % seg, 0), .5, o))) \
        + UP * (h * math.cos(i / rings * math.pi / 2) ** .8 * (1 + .15 * nz((i * .7, k % seg, 2), .6, o)) + (.10 * nz((i * 2.1, k % seg, 5), 1.7, o) if i else 0))  # noqa: E731
    for k in range(seg):
        for i in range(rings):
            a, b, c, d = P(i, k), P(i, k + 1), P(i + 1, k + 1), P(i + 1, k)
            w0, w1 = i * r / rings, (i + 1) * r / rings
            s = k * r * 6.28 / seg
            q = [d, c, b, a] if i else [d, c, a]
            st = [(s, w1), (s + r * .5, w1), (s + r * .5, w0), (s, w0)] if i else [(s, w1), (s + r * .5, w1), (s + r * .2, w0)]
            m.face(q, band, st)


def cart_shed(name, seed, bites=(), decay=.6, **kw):
    """Open shed on posts, felt over boards, one post gone and the corner hanging."""
    m = M(name, seed, kw.get('north', N_W), kw.get('soot', 0), .1)
    rng = random.Random(seed)
    w, d, zf, zb = 8.4, 5.0, 3.15, 2.35
    m.info = dict(kind='shell', w=w, d=d)
    ys = [-w / 2 + .12, -w / 6, w / 6, w / 2 - .12]
    drop = lambda x, y: -.55 * smooth(.5, 4.2, y) * smooth(-1, 2.5, x)  # noqa: E731
    for i, y in enumerate(ys):
        m.box((d / 2 - .1, y, .12), (X, Y, UP), (.2, .2, .22), 'stone', bevel=.03, omit='-z')
        if i < 3:
            m.beam((d / 2 - .1, y, .3), (d / 2 - .1, y, zf - .1), .18, .18, 'timber', bevel=.02)
            for sg in (-1, 1):
                if not (i == 0 and sg < 0):
                    m.beam((d / 2 - .1, y, zf - .95), (d / 2 - .1, y + sg * .75, zf - .16), .11, .11, 'timber', bevel=.01)
        else:
            m.beam((d / 2 + .4, y + .3, .10), (d / 2 - 1.9, y - 1.1, .22), .18, .18, 'timber', bevel=.02)
        m.beam((-d / 2 + .1, y, 0), (-d / 2 + .1, y, zb), .17, .17, 'timber', bevel=.02)
        m.beam((-d / 2 - .4, y, zb + .02), (d / 2 + .45, y, zf + .16 + drop(d / 2, y)), .13, .17, 'timber', bevel=.012)
    for a, b in zip(ys, ys[1:]):
        m.beam((d / 2 - .1, a, zf + drop(d / 2, a)), (d / 2 - .1, b, zf + drop(d / 2, b)), .16, .18, 'timber', bevel=.015)
        m.beam((-d / 2 + .1, a, zb - .05), (-d / 2 + .1, b, zb - .05), .16, .16, 'timber', bevel=.015)
    gaps = blobs(rng, 3, .5, w - .5, .3, 2, .25, .5)
    m.panel((-d / 2, w / 2, 0), -Y, UP, fill([0, w], .8), fill([-.1, zb - .1], .8), 'boards', .035, 'boards', 'timber', None, lambda s, t: 2 if in_blob(gaps, s, t) else 0)
    for y, U, O in ((-w / 2, X, Vector((-d / 2, -w / 2, 0))), (w / 2, -X, Vector((d / 2, w / 2, 0)))):
        top = (lambda s: zb + (zf - zb) * s / d) if U.x > 0 else (lambda s: zb + (zf - zb) * (d - s) / d)
        m.panel(O, U, UP, fill([0, d], .8), fill([-.1, zf], .8), 'boards', .035, 'boards', 'timber', top, (lambda s, t: 2 if s < 1.7 or in_blob([(3.2, 1.2, .5, .8, 1)], s, t) else 0) if U.x < 0 else None)
    V = Vector((-(d + .9), 0, -(zf - zb) * (d + .9) / d))
    S = V.length
    org = Vector((d / 2 + .45, -w / 2 - .35, zf + .30))
    V = -V / S
    org = org - V * S
    L = w + .7
    gone = [(6.6, 3.9, .8, 1, 1), (2.0, 1.6, .45, 1, 3)]
    wp = lambda s, t: drop(-d / 2 + t * .9, s - w / 2)  # noqa: E731
    U = Y
    # slope rises to the front: outside is up, so run along -Y
    org2, U2 = org + Y * L, -Y
    wp2 = lambda s, t: wp(L - s, t)  # noqa: E731
    m.panel(org2, U2, V, fill([0, L], .7), fill([0, S], .7), 'boards', .03, 'boards', 'timber', None, lambda s, t: 2 if in_blob(gone, L - s, t) else 0, warp=wp2, jit=.2) if U2.cross(V).z > 0 else \
        m.panel(org, Y, V, fill([0, L], .7), fill([0, S], .7), 'boards', .03, 'boards', 'timber', None, lambda s, t: 2 if in_blob(gone, s, t) else 0, warp=wp, jit=.2)
    f = lambda s, t: 2 if in_blob(gone + [(4.4, 5.0, .7, 1.3, 2), (7.6, 1.6, 1.3, 1.5, 4), (3.6, .8, 1.5, .8, 5)], s, t, 1.35) else 0  # noqa: E731
    if U2.cross(V).z > 0:
        m.panel(org2, U2, V, fill([0, L], .6), fill([0, S], .6), 'felt', .015, None, 'felt', None, lambda s, t: f(L - s, t), out=.022, warp=wp2, jit=.15)
    else:
        m.panel(org, Y, V, fill([0, L], .6), fill([0, S], .6), 'felt', .015, None, 'felt', None, f, out=.022, warp=wp, jit=.15)
    for a, b, l, k in ((1.0, 2.2, 2.4, 1.9), (5.6, 3.4, 1.7, 1.5)):                # corrugated sheets nailed over the worst leaks
        if U2.cross(V).z > 0:
            m.panel(org2 + U2 * a + V * b, U2, V, fill([0, l], .6), fill([0, k], .6), 'sheet', .008, None, 'sheet', None, None, out=.055, warp=lambda s, t, a=a, b=b: wp2(s + a, t + b), jit=.05)
        else:
            m.panel(org + Y * a + V * b, Y, V, fill([0, l], .6), fill([0, k], .6), 'sheet', .008, None, 'sheet', None, None, out=.055, warp=lambda s, t, a=a, b=b: wp(s + a, t + b), jit=.05)
    m.litter([(rng.uniform(-2, 3), rng.uniform(-4, 4.4), .02) for _ in range(12)], ('timber', 'slate', 'stone'))
    m.hull_box((-d / 2 - .1, -w / 2, -.2), (-d / 2 + .15, w / 2, zb))
    m.hull_box((-d / 2, -w / 2 - .05, -.2), (d / 2, -w / 2 + .15, zb))
    m.hull_box((-d / 2, w / 2 - .15, -.2), (d / 2 - 1.8, w / 2 + .05, zb))
    m.hulls.append([Vector((x, y, z + q)) for x, z in ((-d / 2 - .4, zb), (d / 2 + .4, zf)) for y in (-w / 2 - .3, w / 2 + .3) for q in (0, .22)])
    return m


def transformer(name, seed, bites=(), decay=.4, **kw):
    """Tower station: brick and render, slate pyramid, high-voltage entry with insulators, steel door, warning plate."""
    m = M(name, seed, kw.get('north', N_W), .05, .05)
    rng = random.Random(seed)
    a, H = 1.75, 7.4
    m.info = dict(kind='ruin' if bites else 'shell', w=2 * a, d=2 * a)
    fld = Field(bites, seed) if bites else None
    walls = [(Vector((a, -a, 0)), Y), (Vector((a, a, 0)), -X), (Vector((-a, a, 0)), -Y), (Vector((-a, -a, 0)), X)]
    for i, (O, U) in enumerate(walls):
        def top(s, O=O, U=U):
            p = O + U * clamp(s, .05, 2 * a - .05)
            return min(H, fld(p.x * 2, p.y * 2) + random.Random(int(s * 77) + i).uniform(-.4, .4)) if fld else H
        ops = [(a, 0, 1.1, 2.1)] if i == 0 else []
        ops += [(a, 5.6, 1.3, .7)] if i in (0, 2) else [(a, 3.6, .5, .9)]
        hole = lambda s, t, ops=ops: 1 if any(abs(s - o[0]) < o[2] / 2 and o[1] < t < o[1] + o[3] for o in ops) else 0  # noqa: E731
        su, sv = fill([0, 2 * a] + [o[0] + q * o[2] / 2 for o in ops for q in (-1, 1)], .6), fill([-.3, 0, H, 1.0, 4.9] + [o[1] for o in ops] + [o[1] + o[3] for o in ops], .6)
        off = blobs(rng, 5, 0, 2 * a, .3, H, .25, .6)
        m.panel(O, U, UP, su, sv, 'brick', .28, 'brick', 'brick', top, hole, seed=i, jit=.1)
        m.panel(O, U, UP, su, [z for z in sv if z >= 1.0], 'plaster', .025, None, 'plaster', lambda s: top(s) - .1, lambda s, t: hole(s, t) or (2 if in_blob(off, s, t) else 0), out=.03, seed=i + 9, jit=.12)
        N = U.cross(UP)
        for z, g, hh in ((1.0, .07, .06), (4.95, .06, .07), (H - .1, .16, .10)):  # string courses
            if top(a) > z:
                m.beam(O - U * g + UP * z + N * .04, O + U * (2 * a + g) + UP * z + N * .04, hh * 2, .14, 'stone', up=N, bevel=.02, omit='-z')
        for o in ops:
            if o[1] > 3 and top(o[0]) > o[1] + o[3]:
                for k in range(4):                                               # louvres
                    m.beam(O + U * (o[0] - o[2] / 2) + UP * (o[1] + .1 + k * .19) - N * .06, O + U * (o[0] + o[2] / 2) + UP * (o[1] + .1 + k * .19) - N * .06, .16, .02, 'steel', up=(N + UP).normalized(), bevel=0)
        if i in (0, 2) and top(a) > 6.6:                                         # insulators for three wires
            for q in (-.45, 0, .45):
                c = O + U * (a + q) + UP * 6.75 + N * .10
                insulator(m, c + N * .25 - UP * .05, 1.2)
                m.beam(c - N * .08, c + N * .26 - UP * .07, .035, .035, 'steel', bevel=0)
        if i == 0:
            c = O + U * a + N * .05
            m.box(c + UP * 1.02 + U * .10, (U * math.cos(.35) + N * math.sin(.35), UP, U.cross(UP) * math.cos(.35) - U * math.sin(.35)), (.53, 1.0, .025), 'olive', bevel=.01)
            m.plate(c + UP * 1.45 + N * .16 + U * .12, ((U * math.cos(.35) + N * math.sin(.35)).normalized(), UP, (N * math.cos(.35) - U * math.sin(.35)).normalized()), .42, .42, 'signs', 'voltage', .01)
            m.beam(O + U * (a - .7) + UP * 2.18 + N * .02, O + U * (a + .7) + UP * 2.18 + N * .02, .2, .12, 'concrete', up=N, bevel=.02)
    if not fld:
        g, R = a + .32, 2.3
        c = [Vector((g, -g, H)), Vector((g, g, H)), Vector((-g, g, H)), Vector((-g, -g, H))]
        for i in range(4):
            p, q = c[i], c[(i + 1) % 4]
            U = (q - p).normalized()
            N = U.cross(UP)
            S = math.hypot(g, R)
            V = (-N * g + UP * R) / S
            top = lambda s: S * (1 - abs(s - g) / g) + .001  # noqa: E731
            gone = blobs(rng, 2, .5, 2 * g - .5, .3, S * .6, .2, .45)
            m.panel(p, U, V, fill([0, g, 2 * g], .55), fill([0, S], .55), 'boards', .04, 'boards', 'timber', top)
            m.panel(p, U, V, fill([0, g, 2 * g], .55), fill([0, S], .55), 'roof', .05, None, 'slate', top, lambda s, t: 2 if in_blob(gone, s, t) else 0, out=.055, seed=i, jit=.12)
            m.beam(p + UP * .08, Vector((0, 0, H + R + .08)), .14, .05, 'zinc', bevel=.01)
        m.tube((0, 0, H + R - .05), (0, 0, H + R + .7), .05, .015, 6, 'zinc')
        m.hulls.append([p + UP * .0 for p in c] + [Vector((0, 0, H + R))])
        m.hull_box((-a, -a, -.3), (a, a, H))
    else:
        def h(x, y):
            return 1.5 * smooth(2.6, .6, math.hypot(x - .6, y)) * (.8 + .5 * nz((x, y, 0), .6, m.off)) if False else 1.5 * (1 - smooth(.6, 2.9, math.hypot(x - .8, y)))
        at = m.bed(-a + .2, a + 1.6, -a - .6, a + .6, h, seed, .55, hull=(1, 1))
        m.litter([(x, y, at(x, y)) for x, y in ((rng.uniform(-1, 2.8), rng.uniform(-1.8, 1.8)) for _ in range(26))], ('brick', 'brick', 'slate', 'timber', 'plaster', 'stone'))
        zs = [min(H, fld(sx * a * 2, sy * a * 2)) for sx, sy in ((1, -1), (1, 1), (-1, 1), (-1, -1))]
        for i, (O, U) in enumerate(walls):
            z = min(zs[i], zs[(i + 1) % 4]) + .4
            m.hulls.append([O + U * s + UP * zz + U.cross(UP) * q for s in (0, 2 * a) for zz in (-.3, max(.5, z)) for q in (.04, -.28)])
    return m


def insulator(m, c, k=1.0, band='porcelain'):
    """Bell insulator on its pin: three rings."""
    c = Vector(c)
    m.tube(c - UP * .10 * k, c + UP * .02 * k, .012 * k, seg=5, band='steel', caps=False)
    for z, r0, r1, h in ((.0, .055, .045, .05), (.05, .035, .035, .03), (.08, .048, .025, .05)):
        m.tube(c + UP * z * k, c + UP * (z + h) * k, r0 * k, r1 * k, 7, band)


def remnant(name, w, d, seed, kind='frame', stack=True, **kw):
    """What stays when the house has sunk: a bank of slate, timber and lime over the whole plot, stumps of the plinth, pieces of roof, the chimney foot."""
    m = M(name, seed, kw.get('north', N_W), .05, .02)
    rng = random.Random(seed)
    m.info = dict(kind='remnant', w=w, d=d)
    small = min(w, d) < 5
    hx, hy = d / 2 + (.35 if small else .7), w / 2 + (.35 if small else .7)
    crest, run = min(3.7, 1.0 + .26 * min(w, d)), .6 if small else 2.0

    def h(x, y):
        o = run * 1.9 * nz((x, y, 0), .24, m.off) + run * .7 * nz((x, y, 5), .75, m.off)                                                   # tongues of rubble, up to 2 m past the walls
        e = min(hx, hy) * (1 - ((abs(x) / hx) ** 2.6 + (abs(y) / hy) ** 2.6) ** (1 / 2.6)) + o + .5
        long, short = (y / hy, x / hx) if w >= d else (x / hx, y / hy)
        ridge = math.exp(-((short - .24 * math.sin(long * 2.4 + seed)) / .55) ** 2) * math.exp(-((long - .12) / .85) ** 2)                 # high in the middle, one long back
        return (crest * (.22 + .78 * ridge) * (.86 + .55 * nz((x, y, 0), .30, m.off)) + .35 * nz((x, y, 0), .8, m.off)) * smooth(0, 1.0 if small else 3.6, e) ** (.85 if small else 1.25) - .03
    at = m.bed(-hx - run, hx + run, -hy - run, hy + run, h, seed, .45 if small else .52, -.12, (1, 1) if small else (2, 3))
    for _ in range(int((w + d) * 1.5)):                                           # single slates, stones and laths out on the ground
        a, q = rng.uniform(0, 6.283), rng.uniform(.4, 1.0) * run + .3
        m.litter([(math.copysign(min(abs(math.cos(a)) * 1.35, 1), math.cos(a)) * hx + math.cos(a) * q, math.copysign(min(abs(math.sin(a)) * 1.35, 1), math.sin(a)) * hy + math.sin(a) * q, .02)],
                 ('slate', 'slate', 'timber', 'stone', 'brick'), 1.15)
    edge = 0
    for _ in range(4000):                                                         # the rim is loose pieces, not the edge of a sheet
        x, y = rng.uniform(-hx - run, hx + run), rng.uniform(-hy - run, hy + run)
        if edge < (w + d) * 3 and -.02 < at(x, y) < .32:
            edge += 1
            m.litter([(x, y, max(.02, at(x, y) - .02))], ('slate', 'slate', 'stone', 'timber', 'brick'), 1.3)
    n = int(w * d * 1.0)
    kinds = {'frame': ('slate', 'timber', 'timber', 'plaster', 'stone', 'brick', 'zinc'), 'slate': ('slate', 'slate', 'timber', 'timber', 'stone', 'brick', 'zinc'),
             'stone': ('stone', 'stone', 'slate', 'timber', 'brick'), 'boards': ('timber', 'timber', 'slate', 'timber', 'stone'), 'brick': ('brick', 'brick', 'slate', 'plaster', 'timber')}[kind]
    m.litter([(x, y, at(x, y) - .03) for x, y in ((rng.uniform(-hx + .7, hx - .7), rng.uniform(-hy + .7, hy - .7)) for _ in range(n))], kinds, 1.25)
    base = {'boards': 'stone', 'brick': 'brick'}.get(kind, 'stone')
    for i in range(4):                                                            # stumps, never a closed ring
        O, U, ln = [(Vector((d / 2, -w / 2, 0)), Y, w), (Vector((d / 2, w / 2, 0)), -X, d), (Vector((-d / 2, w / 2, 0)), -Y, w), (Vector((-d / 2, -w / 2, 0)), X, d)][i]
        for a, b in (((0, rng.uniform(.14, .30)),) if i % 2 else ((0, rng.uniform(.12, .26)), (rng.uniform(.45, .7), rng.uniform(.75, .92)))):
            hi = rng.uniform(2.6, 3.4) if i in (seed % 4, (seed + 1) % 4) and a == 0 and not small else rng.uniform(.6, 1.3)      # two stumps that stand out of the heap
            top = lambda s, hi=hi: hi * (.55 + .45 * random.Random(int(s * 53) + seed + i).random())  # noqa: E731,B023
            m.panel(O, U, UP, fill([ln * a, ln * b], .5), [-.3, .5, 1.1, 1.9, 2.7], base, .34, 'room' if hi > 1.1 else base, base, top, None, seed=i, jit=.08)
            z = hi * .7
            if (b - a) * ln > .8:
                m.hulls.append([O + U * s + UP * zz + U.cross(UP) * q for s in (ln * a, ln * b) for zz in (-.2, z) for q in (0, -.34)])
    if not small:
        k = 5 if w * d < 100 else 7
        for i in range(k):                                                        # torn pieces of the roof on the bank
            s = ((i + .5) / k - .5) * w * .86
            x = (.22 if i % 2 else -.20) * d + rng.uniform(-.9, .9)
            yaw, tilt = rng.uniform(-.9, .9) + (math.pi if i % 2 else 0), rng.uniform(.18, .62)
            U = Vector((math.sin(yaw), math.cos(yaw), 0))
            N0 = U.cross(UP)
            V = (-N0 * math.cos(tilt) + UP * math.sin(tilt)).normalized()
            L, S = (rng.uniform(4.6, 6.4), rng.uniform(2.8, 3.9)) if i % 3 == 0 else (rng.uniform(1.6, 3.4), rng.uniform(1.2, 2.3))
            face = ('roof', 'roof', 'bare', 'roof', 'wall', 'roof', 'bare')[(i + seed) % 7]
            o = Vector((x, s, max(.35, h(x, s) - .35))) - U * L / 2 + N0 * S / 2 * math.cos(tilt)
            tp = lambda q, S=S, i=i: S * (.55 + .45 * random.Random(int(q * 31) + i * 7 + seed).random())  # noqa: E731,B023
            bl = blobs(rng, 2, .5, L - .5, .3, S * .8, .25, .5)
            if face == 'wall':                                                    # a piece of framed wall with its lime
                m.panel(o, U, V, fill([0, L], .5), fill([0, S], .5), 'plaster' if base != 'brick' else 'brick', .14, 'plaster', 'timber', tp, None, seed=i, jit=.2)
                for q in fill([.1, L - .1], 1.1):
                    m.beam(o + U * q + U.cross(V) * .03, o + U * q + U.cross(V) * .03 + V * tp(q), .15, .10, 'timber', up=U.cross(V), bevel=0)
                continue
            m.panel(o, U, V, fill([0, L], .6), fill([0, S], .6), 'boards', .03, 'boards', 'timber', tp, None, seed=i, jit=.2, add=(.1, 0, .1))
            if face == 'roof':
                m.panel(o, U, V, fill([0, L], .5), fill([0, S], .5), 'roof', .05, None, 'slate', lambda q, tp=tp: tp(q) - .15, lambda a, b, bl=bl: 2 if in_blob(bl, a, b) else 0, out=.055, seed=i, jit=.15, add=(0, 0, .12))
            n2 = U.cross(V)
            for q in range(4):
                a = L * (q + .5) / 4
                m.beam(o + U * a - n2 * .08 - V * .1, o + U * a - n2 * .08 + V * (tp(a) + rng.uniform(.1, .7)), .10, .13, 'timber', up=n2, bevel=0, omit='+z')
        for _ in range(11):                                                       # long timbers that lean out of the heap
            x, y, a = rng.uniform(-hx + .6, hx - .6), rng.uniform(-hy + .6, hy - .6), rng.uniform(0, 6.28)
            ln = rng.uniform(1.8, 4.2)
            p = Vector((x, y, at(x, y) - .1))
            q = p + Vector((math.cos(a) * ln, math.sin(a) * ln, rng.uniform(.1, 1.2)))
            q.x, q.y = clamp(q.x, -hx - 2.2, hx + 2.2), clamp(q.y, -hy - 2.2, hy + 2.2)      # some lie across the edge
            q.z = max(q.z, .12)
            m.beam(p, q, .16, .16, 'timber', bevel=.014)
        if stack:
            H = House.__new__(House)
            H.m, H.rng = m, rng
            z0 = -.2
            H.shaft(-.4, -.18 * w, .65, .95, z0, 1.25, False)
            H.shaft(-.4, -.18 * w, .65, .95, 1.25, 2.5, True)
            m.hull_box((-.75, -.18 * w - .5, 0), (-.05, -.18 * w + .5, 2.4))
    return m


def bites_half(w, d, side=1):
    """Half of the house is down, one gable and the stack stand."""
    return [(.6, side * w * .42, 2.6, w * .62, .6), (d * .5, side * w * .12, .8, 5.0, 1.0)]


N_W = (-1.0, .05)      # map north in the piece's own frame: fronts (+X) face south, to the player's camera
HOUSES = {
    # key: (builder, keyword arguments, remnant)
    'Slate_A': (slate_house, dict(seed=11, decay=.35), 'Slate'), 'Slate_B': (slate_house, dict(seed=12, decay=.75, bites=bites_half(12, 9.2, 1), soot=.12, fires=[((1, 3, 3.5), 5.5)]), 'Slate'),
    'Frame_A': (frame_house, dict(seed=21, decay=.40), 'Frame'), 'Frame_B': (frame_house, dict(seed=22, decay=.75, bites=bites_half(12.6, 9.4, -1), soot=.10, fires=[((2, -3, 3), 5)]), 'Frame'),
    'Farm_A': (farm_house, dict(seed=31, decay=.50), 'Farm'), 'Farm_B': (farm_house, dict(seed=32, decay=.8, bites=[(1.5, 5.5, 3.4, 9.0, .7), (-4.5, -1.5, .8, 5.0, 2.2)], soot=.10, fires=[((0, 5, 2.5), 6)]), 'Farm'),
    'Inn_A': (inn, dict(seed=41, decay=.38), 'Inn'), 'Inn_B': (inn, dict(seed=42, decay=.75, bites=[(2.5, 5.8, 3.0, 9.5, .7), (5, -1.0, .6, 4.2, 3.0)], soot=.14, fires=[((2, 4, 4), 6)]), 'Inn'),
    'Kotten_A': (cottage, dict(seed=51, decay=.45), 'Kotten'), 'Kotten_B': (cottage, dict(seed=52, decay=.8, bites=[(1.5, 2.6, 1.4, 6.0, .6)], fires=[((1, 1, 2), 4)]), 'Kotten'),
    'Barn_A': (barn, dict(seed=61, decay=.55), 'Barn'), 'Barn_B': (barn, dict(seed=62, decay=.9, bites=[(1, 4.6, 2.6, 8.5, .4), (-4, -2, .5, 3.6, 1.6)], fires=[((0, 4, 2), 5)], soot=.08), 'Barn'),
    'CartShed': (cart_shed, dict(seed=71), None), 'Trafo_A': (transformer, dict(seed=81), 'Trafo'), 'Trafo_B': (transformer, dict(seed=82, bites=[(4.5, 1.5, 2.0, 8.5, 1.0)]), 'Trafo'),
}
REMNANTS = {'Slate': (12.0, 9.2, 111, 'slate'), 'Frame': (12.6, 9.4, 121, 'frame'), 'Farm': (17.2, 10.4, 131, 'frame'), 'Inn': (14.6, 10.2, 141, 'slate'), 'Kotten': (8.6, 7.2, 151, 'stone'),
            'Barn': (14.0, 9.4, 161, 'boards', False), 'Trafo': (3.5, 3.5, 171, 'brick', False)}


def make(key):
    if key.startswith('Remnant_'):
        w, d, seed, *rest = REMNANTS[key[8:]]
        return remnant('SM_VEL_' + key, w, d, seed, *rest)
    fn, kw, rem = HOUSES[key]
    kw = dict(kw)
    kw.setdefault('north', N_W)
    m = fn('SM_VEL_House_' + key, **kw)
    m.info['remnant'] = rem
    return m
