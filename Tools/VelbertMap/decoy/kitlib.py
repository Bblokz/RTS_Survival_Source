"""Building blocks of the lie, in metres. Stage frame: s = west -> east (left to right for the player), d = south -> north (away from him), z up.
Every part is cut from the lanes of the texture sheets. Vertex colour: R how free the cloth is, G phase of the wind, B tone of the piece, A embers (charred parts only)."""
import math
import os
import random
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
SLOTS = ["Timber", "Cloth", "Tarp", "Felt", "Paint", "Metal", "Char", "Ground", "Pool"]
TILE = {"Timber": 4.096, "Cloth": 5.12, "Tarp": 5.12, "Felt": 5.12, "Paint": 5.12, "Metal": 4.096, "Char": 4.096}
_rows = [("new%d" % i, 84) for i in range(3)] + [("old%d" % i, 84) for i in range(4)] + [("tar%d" % i, 84) for i in range(2)] + \
        [("lime", 84), ("red", 84), ("green", 84), ("pole_tar", 256), ("pole_new", 256), ("pole_old", 200), ("beam_old", 100), ("beam_new", 100), ("ends", 128)]
TIMBER, _y = {}, 0
for _n, _h in _rows:                                                             # same table as tex_timber.LANES
    TIMBER[_n] = (_y, _h)
    _y += _h
METAL = {"tin": (0, 768), "barrel": (768, 440), "sheet": (1208, 328), "lids": (1536, 256), "rail": (1792, 128), "rope": (1920, 48), "wire": (1968, 32), "bulb": (2000, 48)}
CHAR = {"beam0": (0, 128), "beam1": (128, 128), "board0": (256, 84), "board1": (340, 84), "board2": (424, 88), "pole": (512, 256), "rag": (768, 512), "ash": (1280, 768)}
LANES = {"Timber": TIMBER, "Metal": METAL, "Char": CHAR}
PAINT = {"glaze": (0, 0, 2048, 288), "lantern": (0, 288, 2048, 176), "cornice": (0, 464, 2048, 144), "plates": (0, 608, 2048, 288), "pipes": (0, 896, 2048, 128),
         "arch": (0, 1024, 420, 640), "grid": (420, 1024, 420, 640), "gate": (840, 1024, 640, 640), "furnace": (1480, 1024, 568, 640),
         "sign1": (0, 1664, 1024, 144), "sign2": (1024, 1664, 1024, 144), "sign3": (0, 1808, 1024, 144), "stencil": (1024, 1808, 512, 144), "num": (1536, 1808, 512, 144), "plain": (0, 1952, 2048, 96)}
GROUND = {"ballast": (0, 0, 2048, 512), "crater1": (0, 512, 768, 768), "crater2": (768, 512, 640, 640), "scorch": (1408, 512, 640, 640), "road": (0, 1280, 2048, 384), "cable": (0, 1664, 2048, 192),
          "cinder": (0, 1856, 2048, 192)}
V = lambda *a: np.array(a, float)  # noqa: E731


def unit(v):
    return v / (np.linalg.norm(v) + 1e-12)


def lerp(a, b, t):
    return a + (b - a) * t


class Kit:
    """One mesh in the making."""

    def __init__(self, seed):
        self.rng = random.Random(seed)
        self.v, self.f, self.uv, self.col, self.slot, self.smooth = [], [], [], [], [], []
        self.cover = ("Felt",)
        self.age = 0.5                                                          # middle tone of the pieces
        self.keep, self.char, self.fate, self.posts = None, None, random.Random(seed + 77), []                   # char = (share that is gone, share that is broken)

    def burnt(self, a, b):
        """What the fire left of a part from a to b: None, or its new ends. Posts first: whatever has lost its posts hangs or lies on the ground."""
        a, b, f = V(*a), V(*b), self.fate
        gone, broken = self.char
        low, high = (a, b) if a[2] <= b[2] else (b, a)
        if self.keep and self.keep((a + b) / 2):
            gone, broken = gone * .30, broken * .30
        elif low[2] > 0.5 and abs(unit(b - a)[2]) < .8 and f.random() < .35:                                  # roof timber went down with the roof: it lies in the heap
            return None
        if abs(unit(b - a)[2]) > 0.8 and low[2] < 0.3:                          # a post
            q = f.random()
            if q < gone * 0.25:
                return None
            if q < gone * 0.25 + broken:
                high = lerp(low, high, f.uniform(0.35, 0.85))
            lean = f.uniform(0, 0.055) * (high[2] - low[2])
            an = f.uniform(0, 6.28)
            high = high + V(math.cos(an) * lean, math.sin(an) * lean, 0)
            self.posts.append((high[0], high[1], high[2]))
            return low, high
        if abs(unit(b - a)[2]) > 0.8:                                           # spliced on top of a post
            under = [p for p in self.posts if math.hypot(low[0] - p[0], low[1] - p[1]) < .9 and p[2] > low[2] - .4]
            if not under or f.random() < (.12 if self.keep and self.keep((a + b) / 2) else .8):
                return None
            if f.random() < .3:
                high = lerp(low, high, f.uniform(.3, .8))
            self.posts.append((high[0], high[1], high[2]))
            return low, high
        if f.random() < gone:
            return None
        held = [p for p in (a, b) if p[2] < 0.5 or any(math.hypot(p[0] - x, p[1] - y) < 1.1 and p[2] < z + 0.5 for x, y, z in self.posts)]
        if len(held) == 2:
            return a, b + V(0, 0, -f.uniform(0, 0.12))
        L = np.linalg.norm(b - a) * f.uniform(0.6, 1.0)
        if len(held) == 1:                                                      # one end still up, the other came down
            p = held[0]
            d = unit(((b if p is a else a) - p) * V(1, 1, 0) + V(f.uniform(-.8, .8), f.uniform(-.8, .8), 0.0001))
            drop = min(p[2] - 0.08, L * 0.94)
            if drop < p[2] - 0.6:
                return None if f.random() < 0.6 else (p, p + V(0, 0, -min(L, p[2] - .1)))
            return p, p + d * math.sqrt(max(L * L - drop * drop, 0.01)) - V(0, 0, drop)
        if f.random() < 0.45:
            return None
        m, an = (a + b) / 2, f.uniform(0, 6.28)
        d = V(math.cos(an), math.sin(an), 0) * L / 2
        return V(m[0], m[1], f.uniform(0.05, 0.12)) - d, V(m[0], m[1], f.uniform(0.08, 0.5)) + d

    # -------------------------------------------------------------- raw
    def add(self, pts, faces, uvs, slot, col, smooth=False, out=None):
        """faces: index tuples; uvs: per face a list of (u, v); col: one (r, g, b) or one per point. out: "solid" turns the part right side out, a vector turns it that way."""
        if out is not None:
            P = np.array(pts, float)
            if isinstance(out, str):
                P = P - P.mean(0)
                side = sum(np.dot(P[f[0]], np.cross(P[f[i]], P[f[i + 1]])) for f in faces for i in range(1, len(f) - 1))
            else:
                f = faces[0]
                side = np.dot(np.cross(P[f[1]] - P[f[0]], P[f[2]] - P[f[0]]), out)
            if side < 0:
                faces, uvs = [tuple(f)[::-1] for f in faces], [list(u)[::-1] for u in uvs]
        n = len(self.v)
        dead = 0.0 if slot == "Char" else 1.0
        full = lambda c: tuple(c) if len(c) == 4 else (*c, dead)  # noqa: E731
        col = [full(c) for c in col] if isinstance(col[0], (tuple, list)) else full(col)
        self.v += [tuple(p) for p in pts]
        one = not isinstance(col[0], (tuple, list))
        for f, uv in zip(faces, uvs):
            self.f.append(tuple(i + n for i in f))
            self.uv += uv
            self.col += [col] * len(f) if one else [col[i] for i in f]
            self.slot.append(SLOTS.index(slot))
            self.smooth.append(smooth)

    def tone(self, spread=0.22):
        return min(1.0, max(0.0, self.age + self.rng.uniform(-spread, spread)))

    def lane(self, slot, name, inset=2.0):
        y, h = LANES[slot][name]
        return 1 - (y + inset) / 2048, 1 - (y + h - inset) / 2048               # v of the top edge, v of the lower edge

    # -------------------------------------------------------------- timber and iron
    def board(self, a, b, w, t, face, lane="old0", slot="Timber", u0=None, twist=0.0):
        """Plank from a to b; face = direction its wide side looks to."""
        if self.char:
            r = self.burnt(a, b)
            if r is None:
                return
            (a, b), slot, w, t = r, "Char", w * 1.15, t * 1.2
            lane = self.fate.choice(("beam0", "beam1") if t > 0.04 else ("board0", "board1", "board2"))
        a, b, face = V(*a), V(*b), V(*face)
        ax = unit(b - a)
        n = unit(face - ax * face.dot(ax))
        if twist:
            c, s = math.cos(twist), math.sin(twist)
            n = n * c + np.cross(ax, n) * s
        w2, n2 = np.cross(n, ax) * w / 2, n * t / 2
        if slot == "Char":
            return self.charred(a, b, [-w2 - n2, w2 - n2, w2 + n2, -w2 + n2], lane)
        L = np.linalg.norm(b - a) / TILE[slot]
        u = self.rng.random() if u0 is None else u0
        v0, v1 = self.lane(slot, lane)
        e = (v1 - v0) * min(1.0, 0.35 * t / max(w, 0.01) + 0.08)
        p = [a - w2 - n2, a + w2 - n2, a + w2 + n2, a - w2 + n2, b - w2 - n2, b + w2 - n2, b + w2 + n2, b - w2 + n2]
        fs = [(3, 2, 6, 7), (1, 0, 4, 5), (2, 1, 5, 6), (0, 3, 7, 4), (0, 1, 2, 3), (7, 6, 5, 4)]
        wide = [(u, v1), (u, v0), (u + L, v0), (u + L, v1)]
        back = [(u + .37, v0), (u + .37, v1), (u + .37 + L, v1), (u + .37 + L, v0)]
        side = [(u, v0 + e), (u, v0), (u + L, v0), (u + L, v0 + e)]
        side2 = [(u, v1), (u, v1 - e), (u + L, v1 - e), (u + L, v1)]
        eu = t / TILE[slot]
        end = [(u, v1), (u, v0), (u + eu, v0), (u + eu, v1)]
        self.add(p, fs, [wide, back, side, side2, end, end], slot, (0, 0, self.tone()), out="solid")

    def pole(self, a, b, r0, r1=None, lane="pole_tar", slot="Timber", sides=8, bend=0.0, segs=1, cap=True, u0=None):
        r1 = r0 if r1 is None else r1
        if self.char and slot == "Timber":
            r = self.burnt(a, b)
            if r is None:
                return
            (a, b), slot, lane, r0, r1 = r, "Char", "pole", r0 * 1.12, r1 * 0.85
        a, b = V(*a), V(*b)
        ax = unit(b - a)
        x = unit(np.cross(ax, V(0.3, 1, 0.1) if abs(ax[2]) > 0.8 else V(0, 0, 1)))
        y = np.cross(ax, x)
        if slot == "Char":
            return self.charred(a, b, [(x * math.cos(q * 1.0472) + y * math.sin(q * 1.0472)) * r0 for q in range(6)], "pole", r1 / r0)
        segs = max(segs, 2 if bend else 1)
        L, u = np.linalg.norm(b - a) / TILE[slot], self.rng.random() if u0 is None else u0
        v0, v1 = self.lane(slot, lane)
        spin = self.rng.random() * 6.28
        pts, fs, uvs = [], [], []
        for k in range(segs + 1):
            t = k / segs
            c = lerp(a, b, t) + x * bend * math.sin(math.pi * t)
            r = lerp(r0, r1, t)
            pts += [c + (x * math.cos(spin + 2 * math.pi * i / sides) + y * math.sin(spin + 2 * math.pi * i / sides)) * r for i in range(sides)]
        for k in range(segs):
            for i in range(sides):
                j = (i + 1) % sides
                fs.append((k * sides + i, k * sides + j, (k + 1) * sides + j, (k + 1) * sides + i))
                va, vb = lerp(v0, v1, i / sides), lerp(v0, v1, (i + 1) / sides)
                uvs.append([(u + L * k / segs, va), (u + L * k / segs, vb), (u + L * (k + 1) / segs, vb), (u + L * (k + 1) / segs, va)])
        tone = self.tone()
        self.add(pts, fs, uvs, slot, (0, 0, tone), True, out="solid")
        if cap:
            q = {"pole_new": 0, "pole_old": 1, "pole_tar": 2}.get(lane, 2)
            cu, cv, cr = (q * 128 + 64) / 2048, 1 - (TIMBER["ends"][0] + 64) / 2048, 60 / 2048
            if slot == "Char":
                cu, cv, cr = 0.1, 1 - 640 / 2048, 0.03
            for k, order in ((segs, 1), (0, -1)):
                ring = pts[k * sides:(k + 1) * sides]
                idx = tuple(range(sides))[::order]
                self.add(ring, [idx], [[(cu + cr * math.cos(2 * math.pi * i / sides), cv + cr * math.sin(2 * math.pi * i / sides)) for i in idx]], slot, (0, 0, tone), out=ax * order)

    def charred(self, a, b, ring, lane, taper=1.0):
        """Burnt timber: eaten thin and pointed where it broke; embers sit in the broken end and a little along the underside."""
        f, n = self.fate, len(ring)
        L, rad = np.linalg.norm(b - a), max(np.linalg.norm(p) for p in ring)
        e = min(0.45, 0.3 * L) / max(L, .01)
        hot = f.random() < 0.45
        ts = (0, e, .55, 1 - e, 1)
        size = (1, 1, lerp(1, taper, .55) * f.uniform(.8, 1), taper * f.uniform(.6, .9), taper * f.uniform(.12, .5))
        glow = (0, 0, 0, .12 * hot, 1.0 * hot)
        up = [p[2] / rad for p in ring]
        tone, u0, (v0, v1) = self.tone(), self.rng.random(), self.lane("Char", lane)
        pts, cols, fs, uvs = [], [], [], []
        for t, s, g in zip(ts, size, glow):
            c = lerp(a, b, t) + V(f.uniform(-1, 1), f.uniform(-1, 1), 0) * rad * .25 * (0 < t < 1)
            pts += [c + p * s for p in ring]
            cols += [(0, 0, tone, g * (1.0 if z < .2 else .35)) for z in up]
        for k in range(len(ts) - 1):
            for i in range(n):
                j = (i + 1) % n
                fs.append((k * n + i, k * n + j, (k + 1) * n + j, (k + 1) * n + i))
                ua, ub, va, vb = u0 + ts[k] * L / 4.096, u0 + ts[k + 1] * L / 4.096, lerp(v0, v1, i / n), lerp(v0, v1, (i + 1) / n)
                uvs.append([(ua, va), (ua, vb), (ub, vb), (ub, va)])
        self.add(pts, fs, uvs, "Char", cols, n > 4, out="solid")

    def rope(self, a, b, sag=0.0, r=0.022, lane="rope", segs=None, free=0.0):
        a, b = V(*a), V(*b)
        segs = segs or (1 if sag == 0 else 8)
        ph = self.rng.random()
        pts, fs, uvs, cols = [], [], [], []
        ax = unit(b - a)
        x = unit(np.cross(ax, V(0, 0, 1)) if abs(ax[2]) < 0.98 else V(1, 0, 0))
        y = np.cross(ax, x)
        v0, v1 = self.lane("Metal", lane)
        L, tone = np.linalg.norm(b - a) / TILE["Metal"], self.tone()
        for k in range(segs + 1):
            t = k / segs
            c = lerp(a, b, t) - V(0, 0, sag * 4 * t * (1 - t))
            pts += [c + x * r * dx + y * r * dy for dx, dy in ((1, 0), (0, 1), (-1, 0), (0, -1))]
            cols += [(free * 4 * t * (1 - t), ph, tone)] * 4
        for k in range(segs):
            for i in range(4):
                j = (i + 1) % 4
                fs.append((k * 4 + i, k * 4 + j, k * 4 + 4 + j, k * 4 + 4 + i))
                va, vb = lerp(v0, v1, i / 4), lerp(v0, v1, (i + 1) / 4)
                uvs.append([(L * k / segs, va), (L * k / segs, vb), (L * (k + 1) / segs, vb), (L * (k + 1) / segs, va)])
        self.add(pts, fs, uvs, "Metal", cols, True, out="solid")

    def barrel(self, base, axis=(0, 0, 1), r=0.29, h=0.88, kind=None, dent=0.0):
        """200 l drum; kind 0 tarred, 1 rust, 2 field grey."""
        base, axis = V(*base), unit(V(*axis))
        x = unit(np.cross(axis, V(0.3, 1, 0.1)))
        y = np.cross(axis, x)
        k = self.rng.randrange(3) if kind is None else kind
        v0, v1 = self.lane("Metal", "barrel")
        n, spin, tone = 12, self.rng.random() * 6.28, self.tone()
        prof = ((0, 1.0), (0.31, 0.985), (0.335, 1.05), (0.36, 0.985), (0.645, 0.985), (0.67, 1.05), (0.695, 0.985), (1.0, 1.0))
        pts, fs, uvs = [], [], []
        for t, m in prof:
            for i in range(n):
                a = spin + 2 * math.pi * i / n
                q = 1 - dent * max(0.0, math.cos(a)) * math.sin(math.pi * t)
                pts.append(base + axis * h * t + (x * math.cos(a) + y * math.sin(a)) * r * m * q)
        for j in range(len(prof) - 1):
            for i in range(n):
                ii = (i + 1) % n
                fs.append((j * n + i, j * n + ii, (j + 1) * n + ii, (j + 1) * n + i))
                ua, ub = (k + i / n) / 3, (k + (i + 1) / n) / 3
                va, vb = lerp(v1, v0, prof[j][0]), lerp(v1, v0, prof[j + 1][0])
                uvs.append([(ua, va), (ub, va), (ub, vb), (ua, vb)])
        self.add(pts, fs, uvs, "Metal", (0, 0, tone), True, out="solid")
        lid = {0: 0, 1: 1, 2: 2}[k] + (3 if self.rng.random() < 0.5 else 0)
        cu, cv, cr = (lid * 256 + 128) / 2048, 1 - (1536 + 128) / 2048, 122 / 2048
        for j, order in ((len(prof) - 1, 1), (0, -1)):
            idx = tuple(range(n))[::order]
            ring = [p - axis * 0.02 * order for p in pts[j * n:(j + 1) * n]]
            self.add(ring, [idx], [[(cu + cr * math.cos(2 * math.pi * i / n), cv + cr * math.sin(2 * math.pi * i / n)) for i in idx]], "Metal", (0, 0, tone), out=axis * order)

    def bulb(self, at, r=0.085, shade=True):
        """Lamp on a socket; the glass is painted amber and glows with the lie."""
        at = V(*at)
        tone, n = self.tone(), 7

        def ringed(prof, umin, umax, smooth=True):
            v0, v1 = self.lane("Metal", "bulb", 6)
            pts = [at + V(rr * math.cos(2 * math.pi * i / n), rr * math.sin(2 * math.pi * i / n), z) for rr, z in prof for i in range(n)]
            fs, uvs = [], []
            for j in range(len(prof) - 1):
                for i in range(n):
                    ii = (i + 1) % n
                    fs.append((j * n + i, j * n + ii, (j + 1) * n + ii, (j + 1) * n + i))
                    ua, ub = lerp(umin, umax, i / n), lerp(umin, umax, (i + 1) / n)
                    va, vb = lerp(v1, v0, j / (len(prof) - 1)), lerp(v1, v0, (j + 1) / (len(prof) - 1))
                    uvs.append([(ua, va), (ub, va), (ub, vb), (ua, vb)])
            self.add(pts, fs, uvs, "Metal", (0, 0, tone), smooth, out="solid")
        u = self.rng.uniform(0.02, 0.38)
        ringed(((0.01, -1.5 * r), (0.8 * r, -1.1 * r), (r, -0.4 * r), (0.7 * r, 0.35 * r), (0.4 * r, 0.8 * r)), u, u + 0.08)
        ringed(((0.42 * r, 0.7 * r), (0.42 * r, 1.7 * r), (0.01, 1.8 * r)), 0.55, 0.60)
        if shade:
            ringed(((2.6 * r, 0.35 * r), (1.0 * r, 1.25 * r), (0.4 * r, 1.4 * r)), 0.78, 0.98)
        return at

    # -------------------------------------------------------------- cloth
    def sheet(self, fn, nu, nv, uvfn, slot, free=None, tone=None, smooth=True):
        """Grid of cloth: fn(u, v) -> point, u and v from 0 to 1; free(u, v) -> 0..1 how far the wind may take it."""
        ph, tone = self.rng.random(), (self.tone(0.16) if tone is None else tone)
        pts, cols, uv = [], [], []
        for j in range(nv + 1):
            for i in range(nu + 1):
                u, v = i / nu, j / nv
                pts.append(V(*fn(u, v)))
                cols.append((min(1.0, max(0.0, free(u, v))) if free else 0.0, (ph + u * 0.3) % 1.0, tone))
                uv.append(uvfn(u, v))
        w = nu + 1
        fs = [(j * w + i, j * w + i + 1, (j + 1) * w + i + 1, (j + 1) * w + i) for j in range(nv) for i in range(nu)]
        self.add(pts, fs, [[uv[k] for k in f] for f in fs], slot, cols, smooth)

    def box_uv(self, table, name, flip=False):
        x, y, w, h = table[name]
        return lambda u, v: ((x + 2 + (w - 4) * (1 - u if flip else u)) / 2048, 1 - (y + h - 2 - (h - 4) * v) / 2048)

    def triangles(self):
        return sum(len(f) - 2 for f in self.f)


class Wall:
    """A line of poles with canvas between them. Goes from p0 to p1 with its outside on the right hand; height(t) in metres along the wall."""

    def __init__(self, kit, p0, p1, height, bay, foot=0.25, seed=0, sag=0.13):
        self.k, self.a, self.b = kit, V(*p0, 0), V(*p1, 0)
        self.L = float(np.linalg.norm(self.b - self.a))
        self.ax = unit(self.b - self.a)
        self.out = np.cross(self.ax, V(0, 0, 1))
        self.n = max(1, round(self.L / bay))
        self.bay = self.L / self.n
        self.h = height if callable(height) else (lambda t: height)
        self.foot, self.sag = foot, sag
        r = random.Random(seed)
        self.amp = [r.uniform(0.5, 1.35) for _ in range(self.n + 1)]
        self.phase = [r.uniform(0, 6.28) for _ in range(6)]

    def belly(self, t, z):
        """How far the cloth stands out of the line of poles: hollow between them, tight at top and foot."""
        t = min(max(t, 0.0), self.L)
        i = min(int(t / self.bay), self.n - 1)
        q, h = (t - i * self.bay) / self.bay, max(self.h(t), 0.1)
        y = min(max(z / h, 0), 1)
        b = max(0.0, math.sin(math.pi * q)) ** 0.8 * (0.25 + 0.75 * math.sin(math.pi * min(y * 1.05, 1))) * self.amp[i]
        return self.sag * b + 0.022 * math.sin(2.1 * t + self.phase[0]) * math.sin(1.7 * z + self.phase[1]) + 0.014 * math.sin(5.3 * t + self.phase[2] + 0.8 * z)

    def at(self, t, z, off=0.0):
        """Point on the canvas (off = metres in front of it)."""
        return self.a + self.ax * t + self.out * (0.13 + self.belly(t, z) + off) + V(0, 0, z)

    def poles(self, r=0.13, lanes=("pole_tar",), over=0.35, sides=8):
        for i in range(self.n + 1):
            t = i * self.bay
            p = self.a + self.ax * t
            h = self.h(min(max(t, 0.02), self.L - 0.02)) + self.k.rng.uniform(0.1, over)
            lean = V(self.k.rng.uniform(-.05, .05), self.k.rng.uniform(-.05, .05), 0)
            self.k.pole(p - V(0, 0, 0.3), p + V(0, 0, h) + lean, r, r * 0.8, self.k.rng.choice(lanes), sides=sides)

    def rails(self, zs, lanes=("beam_old",)):
        for z in zs:
            for i in range(self.n):
                t0, t1 = i * self.bay - 0.15, (i + 1) * self.bay + 0.15
                if z < min(self.h(max(t0, 0.02)), self.h(min(t1, self.L - 0.02))) + 0.1:
                    self.k.board(self.a + self.ax * t0 + V(0, 0, z + self.k.rng.uniform(-.04, .04)) - self.out * 0.16, self.a + self.ax * t1 + V(0, 0, z + self.k.rng.uniform(-.04, .04)) - self.out * 0.16,
                                 0.14, 0.06, -self.out, self.k.rng.choice(lanes))

    def canvas(self, slot="Cloth", foot=None, skip=(), z0=None, step=0.55, tone=None):
        """One sheet per bay, each with its own piece of the pattern; edges overlap, the foot hangs loose."""
        base = self.foot if z0 is None else z0
        for i in range(self.n):
            if i in skip:
                continue
            t0, t1 = i * self.bay - (0.0 if i == 0 else 0.10), (i + 1) * self.bay + (0.0 if i == self.n - 1 else 0.10)
            lift = [self.k.rng.uniform(-0.10, 0.14) for _ in range(4)]
            off = 0.012 * (i % 2)
            u0 = 0.25 * self.k.rng.randrange(4) + (0 if slot == "Cloth" else self.k.rng.random())
            v0 = 0.0 if slot == "Cloth" else self.k.rng.random()

            def fn(u, v, t0=t0, t1=t1, lift=lift, off=off):
                t = lerp(t0, t1, u)
                top = self.h(min(max(t, 0.01), self.L - 0.01)) - 0.05 * abs(math.sin(math.pi * u * 4))
                low = base + lift[0] * math.sin(math.pi * u) + lift[1] * math.sin(3 * math.pi * u) * 0.6
                z = lerp(low, top, v)
                kick = 0.10 * max(0.0, 1 - v * 5) * (1 + math.sin(9 * u + lift[2] * 40))
                return self.at(t, z, off + kick)
            top = max(self.h(min(max(t0, .01), self.L - .01)), self.h(min(t1, self.L - .01)))
            nv = max(3, round((top - base) / step))
            self.k.sheet(fn, max(4, round((t1 - t0) / step)), nv,
                         lambda u, v, t0=t0, t1=t1, u0=u0, v0=v0, fn=fn: (u0 + u * (t1 - t0) / 5.12, v0 + fn(u, v)[2] / 5.12), slot,
                         lambda u, v: 0.8 * max(0.0, math.sin(math.pi * u)) * max(0.0, 1 - v) ** 0.7 + 0.5 * max(0, 1 - v * 4), tone)

    def picture(self, name, t, z, w, h, off=0.05, cols=5, rows=6, free=0.25):
        """A painted piece (window, gate, sign) sewn on, following the canvas behind it."""
        uv = self.k.box_uv(PAINT, name)
        self.k.sheet(lambda u, v: self.at(t + (u - 0.5) * w, z + v * h, off + 0.02 * math.sin(7 * u + 3 * v)), cols, rows, uv, "Paint", lambda u, v: free * math.sin(math.pi * u) * math.sin(math.pi * v), 0.5)

    def band(self, name, z, h, tile, off=0.045, t0=0.0, t1=None, follow_top=False, step=0.7):
        """Long painted strip (cornice, pipes): tiles along the wall."""
        t1 = self.L if t1 is None else t1
        x, y, w, hh = PAINT[name]
        u0 = self.k.rng.random()

        def fn(u, v):
            t = lerp(t0, t1, u)
            zz = (self.h(min(max(t, .01), self.L - .01)) - h + z if follow_top else z) + v * h
            return self.at(t, zz, off)
        self.k.sheet(fn, max(2, round((t1 - t0) / step)), 1, lambda u, v: (u0 + u * (t1 - t0) / tile, 1 - (y + hh - 2 - (hh - 4) * v) / 2048), "Paint", None, 0.5)

    def planks(self, z0, z1, lanes, gap=0.07, t0=0.0, t1=None, off=0.05, miss=0.06):
        """Lying boards, joints on the poles, a few missing or hanging."""
        t1 = self.L if t1 is None else t1
        z = z0 + 0.09
        rng = self.k.rng
        while z < z1:
            t = t0 + rng.uniform(-0.12, 0.05)
            while t < t1 - 0.4:
                n = min(rng.choice((1, 1, 2)) * self.bay, t1 - t + rng.uniform(0, 0.25))
                if rng.random() > miss:
                    drop = -rng.uniform(0.1, 0.5) if rng.random() < 0.04 else rng.uniform(-0.02, 0.02)
                    a, b = self.a + self.ax * t + V(0, 0, z), self.a + self.ax * (t + n) + V(0, 0, z + drop)
                    o = self.out * (0.17 + off + rng.uniform(0, 0.025))
                    self.k.board(a + o, b + o, 0.165, 0.028, self.out, rng.choice(lanes), twist=rng.uniform(-0.05, 0.05))
                t += n + 0.012
            z += 0.165 + rng.uniform(0.3, 1.0) * gap


# ------------------------------------------------------------------ roofs
def felt_roof(k, fn, s0, s1, w, strips=None, lanes=(0, 1, 2, 3, 4), slot="Felt", miss=0.0, step=0.6, seg=(4.5, 9.0), loose=0.1, holes=()):
    """Strips of felt laid along the eaves, from the eaves up, each lapping over the one below.
    fn(s, q) -> point, q metres down from the ridge (0) to the eaves (w). holes: (s0, s1, strip) left open."""
    n = max(1, round(w / 0.98))
    pitch = w / n
    for j in range(n):
        s = s0
        first = True
        while s < s1 - 0.05:
            e = min(s1, s + k.rng.uniform(*seg) * (k.rng.random() if first else 1.0) + 0.4)
            if s1 - e < 1.2:
                e = s1
            first = False
            gone = k.rng.random() < miss or any(a < e and b > s and j == q for a, b, q in holes)
            if not gone:
                lane, u0, skew, tone = k.rng.choice(lanes), k.rng.random(), k.rng.uniform(-0.035, 0.035), min(1.0, max(0.0, k.age + k.rng.choice((-.34, -.15, 0, .05, .18, .5))))
                q0, q1 = max(0.0, j * pitch - 0.10), (j + 1) * pitch + (0.05 if j < n - 1 else 0.12)
                curl = k.rng.uniform(0.15, 0.42) if k.rng.random() < loose else 0.0
                a, b, lap = s - 0.06, e + 0.06, 0.012 * (n - j) % 0.03

                def pt(u, v, a=a, b=b, q0=q0, q1=q1, curl=curl, skew=skew, lap=lap):
                    p = V(*fn(lerp(a, b, u), lerp(q1, q0, v) + skew * (u - 0.5)))
                    up = 0.018 + lap + 0.045 * (1 - v) ** 2 + curl * max(0, (u - 0.72) / 0.28) ** 2 * (1 - v)
                    return p + V(0, 0, up)
                L = b - a
                y1, y0 = (lane + 1) / 5, lane / 5
                stuff = k.rng.choice(k.cover) if slot == "Felt" else slot
                if stuff == "Felt":
                    uv = lambda u, v, u0=u0, L=L, y0=y0, y1=y1: (u0 + u * L / 5.12, 1 - lerp(y1 - 0.004, y0 + 0.004, v))  # noqa: E731
                else:
                    uv = lambda u, v, u0=u0, L=L, vv=k.rng.random(): (u0 + u * L / 5.12, vv + v * 0.2)  # noqa: E731
                k.sheet(pt, max(2, round(L / step)), 2, uv, stuff, lambda u, v, c=curl: 0.10 * (1 - v) + (1.0 if c else 0.0) * max(0, (u - 0.7) / 0.3) * (1 - v), tone)
            s = e


def tarp_roof(k, fn, s0, s1, w, size=5.0, slot="Tarp", step=0.6, skip=()):
    """Large sheets thrown over the frame, roped down."""
    n = max(1, round((s1 - s0) / size))
    for i in range(n):
        if i in skip:
            continue
        a, b = lerp(s0, s1, i / n) - 0.12, lerp(s0, s1, (i + 1) / n) + 0.12
        u0, v0, up = k.rng.random(), k.rng.random(), 0.02 + 0.03 * (i % 2)
        k.sheet(lambda u, v: V(*fn(lerp(a, b, u), lerp(w + 0.15, 0, v))) + V(0, 0, up), max(3, round((b - a) / step)), max(3, round(w / step)),
                lambda u, v: (u0 + u * (b - a) / 5.12, v0 + v * w / 5.12), slot, lambda u, v: 0.35 * math.sin(math.pi * u) * math.sin(math.pi * v))


def roll(k, a, b, r, slot="Cloth"):
    """Rolled canvas or felt, tied twice."""
    a, b = V(*a), V(*b)
    ax, L, n = unit(b - a), np.linalg.norm(b - a), 10
    x = unit(np.cross(ax, V(0, 0, 1)))
    y, u0, tone, m = np.cross(ax, x), k.rng.random(), k.tone(), 5
    pts = [lerp(a, b, j / m) + (x * math.cos(6.283 * i / n) + y * math.sin(6.283 * i / n) * 0.88) * r * (1 + 0.05 * math.sin(5 * i + 3 * j)) * (0.87 if j in (1, 4) else 1) for j in range(m + 1) for i in range(n)]
    fs = [(j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i) for j in range(m) for i in range(n)]
    uv = [[(u0 + L * (j + dj) / m / 5.12, (i + di) * 6.283 * r / n / 5.12) for di, dj in ((0, 0), (1, 0), (1, 1), (0, 1))] for j in range(m) for i in range(n)]
    k.add(pts, fs, uv, slot, (0, 0, tone), True, out="solid")
    for j, s in ((0, -1), (m, 1)):
        k.add(pts[j * n:j * n + n], [tuple(range(n))], [[(u0 + r * math.cos(6.283 * i / n) / 5.12, r * math.sin(6.283 * i / n) / 5.12) for i in range(n)]], slot, (0, 0, tone * 0.6), out=ax * s)


def embers(k, fn, nu, nv, hot, scale=1.0):
    """A bed of ash; hot(u, v) = how much of it still glows."""
    y0, u0, a = CHAR["ash"][0], k.rng.random(), len(k.col)

    def uv(u, v):
        p = fn(u, v)
        return u0 + p[0] * scale / 4.096, 1 - (y0 + 384 + 370 * math.sin(p[1] * scale * 1.3)) / 2048
    k.sheet(fn, nu, nv, uv, "Char", None, .35)
    w = nu + 1
    hots = [hot(i / nu, j / nv) for j in range(nv + 1) for i in range(nu + 1)]
    ids = [q for j in range(nv) for i in range(nu) for q in (j * w + i, j * w + i + 1, (j + 1) * w + i + 1, (j + 1) * w + i)]
    k.col[a:] = [(*c[:3], hots[q]) for c, q in zip(k.col[a:], ids)]


def flat(k, name, x, y, w, h, yaw=0.0, z=0.035, n=1):
    """Piece of the ground sheet lying on the hill."""
    c, s = math.cos(yaw), math.sin(yaw)
    k.sheet(lambda u, v: (x + (u - .5) * w * c - (v - .5) * h * s, y + (u - .5) * w * s + (v - .5) * h * c, z), n, n, k.box_uv(GROUND, name), "Ground", None, 0.5)


def tin(k, a, b, up, w, zone=None):
    """Corrugated sheet from a to b (along the waves), w wide; zone 0 galvanised, 1 rust, 2 red lead, 3 tarred."""
    a, b = V(*a), V(*b)
    ax = unit(b - a)
    n = unit(V(*up) - ax * V(*up).dot(ax))
    sd, L, q = np.cross(ax, n), np.linalg.norm(b - a), k.rng.randrange(4) if zone is None else zone
    v0, v1 = 1 - 4 / 2048, 1 - 764 / 2048
    r = k.rng.uniform(0, 0.02)
    k.sheet(lambda u, v: a + sd * (u - .5) * w + ax * L * v + n * (0.02 * math.sin(3 * v + 9 * u) + r), 3, 3, lambda u, v: ((q + 0.01 + u * min(w / 1.024, 0.98)) / 4, lerp(v1, v0, min(v * L / 1.536, 1))), "Metal")


def guy(k, top, foot, thick=0.024):
    """Rope from the pole head to a driven peg."""
    top, foot = V(*top), V(*foot)
    d = unit((top - foot) * V(1, 1, 0))
    k.pole(foot - V(0, 0, 0.12) + d * 0.05, foot + V(0, 0, 0.34) - d * 0.13, 0.045, 0.038, "pole_new", sides=5)
    k.rope(top, foot + V(0, 0, 0.22) - d * 0.07, 0.10, thick, segs=4, free=0.25)


def string_lights(k, a, b, sag, every=1.6, r=0.085, wire=0.018):
    """Cable with bulbs. Returns the bulb positions."""
    a, b = V(*a), V(*b)
    k.rope(a, b, sag, wire, "wire", segs=10)
    n = max(1, round(np.linalg.norm(b - a) / every))
    out = []
    for i in range(n):
        t = (i + 0.5) / n
        p = lerp(a, b, t) - V(0, 0, sag * 4 * t * (1 - t) + 0.12)
        k.rope(p + V(0, 0, 0.13), p + V(0, 0, 0.02), 0, 0.012, "wire")
        out.append(k.bulb(p, r, shade=False))
    return out
