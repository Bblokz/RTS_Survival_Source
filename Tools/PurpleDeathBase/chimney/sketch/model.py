"""The reduced game mesh (numpy only): foot + seven net columns. Every column vertex knows its place on the column's axis, so a pose bends, twists and swells the
column while each strut keeps its own thickness."""
import os
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); TAU = 2 * np.pi
S = [(0, .7, 11.3, 0, .35, 1.02), (-1.7, .2, 9.6, -1.5, .3, .92), (1.7, .3, 9.0, 1.5, .4, .92), (-.8, -1.5, 8.2, -.7, -1.1, .86), (1.1, -1.5, 7.3, 1.1, -1.2, .84),
     (-2.8, -1.0, 6.6, -2.2, -.9, .78), (2.9, -.9, 6.0, 2.1, -.8, .76)]
G = 101; GS = np.linspace(0, 1, G); S0 = .15                             # axis grid; the net starts at S0
MATS = ["Foot", "Net", "Core", "Horn", "Thread"]; NC = len(S)


def ss(a, b, x):
    t = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)


def unit(v): return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def catmull(P, n):
    p = [np.asarray(q, float) for q in P]; p = [2 * p[0] - p[1]] + p + [2 * p[-1] - p[-2]]; m = len(p) - 3; o = []
    for i in range(n):
        t = i / (n - 1) * m; k = min(int(t), m - 1); t -= k; a, b, c, d = p[k:k + 4]
        o.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return np.array(o)


def rodrigues(w, v):
    a = np.linalg.norm(w, axis=1, keepdims=True); k = w / np.maximum(a, 1e-9); c, s = np.cos(a), np.sin(a)
    return v * c + np.cross(k, v) * s + k * (k * v).sum(1, keepdims=True) * (1 - c)


class Model:
    def __init__(self, kind):
        self.kind = kind; z = np.load(os.path.join(HERE, "foot.npz"))
        self.axis, self.tan, self.u, self.v, self.len = [], [], [], [], []
        for x, y, H, dx, dy, r in S:
            c = catmull([(x + dx * .12, y + dy * .12, 2.3), (x + dx * .5, y + dy * .5, H * .62), (x + dx, y + dy, H)], 1001)
            d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(c, axis=0), axis=1))]); c = np.stack([np.interp(GS * d[-1], d, c[:, k]) for k in range(3)], 1)
            t = unit(np.gradient(c, axis=0)); u = unit(np.cross(t, (0, 1, 0))); self.axis.append(c); self.tan.append(t); self.u.append(u); self.v.append(np.cross(t, u)); self.len.append(d[-1])
        self.P = {k: [] for k in ("rest", "col", "s", "q0", "sec", "kind", "mask", "out", "occ", "hinge")}; self.F, self.FM, self.n = [], [], 0
        for i in range(NC): self.column(i)
        # foot last: stalk vertices follow the axis of their column, all others are still
        v = z["v"]; col = np.full(len(v), -1); sv = np.zeros(len(v)); q0 = np.zeros_like(v); far = np.zeros(len(v)) + 9
        for i in range(NC):
            c = self.axis[i]; j = np.linalg.norm(v[:, None] - c[None], axis=2); k = j.argmin(1); d = j.min(1); hit = (k > 0) & (d < .75) & (d < far)
            col[hit], sv[hit], far[hit] = i, GS[k[hit]] , d[hit]; q0[hit] = v[hit] - c[k[hit]]
        self.near = np.stack([np.linalg.norm(v - np.array([x + dx * .1, y + dy * .1, 2.0]), axis=1) for x, y, H, dx, dy, r in S], 1)
        self.foot_n = z["n"]; self.first_foot = self.n
        self.add(v, z["f"], "Foot", col=col, s=sv, q0=q0, sec=0 * v, kind=3, mask=np.ones(len(v)), out=ss(.55, .95, z["occ"]), occ=z["occ"])
        for k in self.P: self.P[k] = np.concatenate(self.P[k])
        self.__dict__.update(self.P); self.faces, self.face_mat = np.concatenate(self.F).astype(np.int32), np.concatenate(self.FM); self.foot = np.arange(self.first_foot, self.n)
        self.colv = [np.nonzero(self.col == i)[0] for i in range(NC)]

    def add(self, p, f, mat, **kw):
        n = len(p); P = self.P; P["rest"].append(np.asarray(p, float))
        for k in ("col", "s", "q0", "sec", "kind", "mask", "out", "occ", "hinge"):
            d = kw.get(k, 0 if k != "occ" else 1.0); P[k].append(np.broadcast_to(np.zeros(3) if (k == "hinge" and k not in kw) else np.asarray(d, float), (n, 3) if k in ("q0", "sec", "hinge") else (n,)).copy())
        self.F.append(np.asarray(f) + self.n); self.FM.append(np.full(len(f), MATS.index(mat))); self.n += n

    def at(self, i, s):
        s = np.asarray(s, float); g = lambda A: np.stack([np.interp(s, GS, A[i][:, k]) for k in range(3)], -1); t = unit(g(self.tan)); c = g(self.axis)
        c = c + t * (np.maximum(s - 1, 0) * self.len[i])[..., None]; u = g(self.u); u = unit(u - t * (u * t).sum(-1, keepdims=True)); return c, t, u, np.cross(t, u)

    @staticmethod
    def tube_faces(n, sides, flip=False):
        k, m = np.meshgrid(np.arange(n - 1), np.arange(sides), indexing="ij"); a, b, c, d = k * sides + m, k * sides + (m + 1) % sides, (k + 1) * sides + (m + 1) % sides, (k + 1) * sides + m
        f = np.concatenate([np.stack([a, b, c], -1).reshape(-1, 3), np.stack([a, c, d], -1).reshape(-1, 3)]); return f[:, ::-1] if flip else f

    def tube(self, i, s, q0, rad, sides, mat, kind, mask=None, flat=1.0, tip=False):
        """Tube whose centre line is axis(s) + q0; flat > 1 = deeper than wide (a rib)."""
        c, t, u, v = self.at(i, s); line = c + q0; d = unit(np.gradient(line, axis=0)); o = unit(q0 - d * (q0 * d).sum(1, keepdims=True)); w = np.cross(d, o)
        a = np.arange(sides) / sides * TAU; sec = (np.cos(a)[None, :, None] * o[:, None] * flat + np.sin(a)[None, :, None] * w[:, None]) * np.asarray(rad)[:, None, None]
        p = (line[:, None] + sec).reshape(-1, 3); k = np.cos(a)[None].repeat(len(s), 0)
        inner = np.clip(.5 - .5 * k, 0, 1) ** 1.3
        self.add(p, self.tube_faces(len(s), sides), mat, col=i, s=np.repeat(s, sides), q0=np.repeat(q0, sides, 0), sec=sec.reshape(-1, 3), kind=kind,
                 mask=(inner * (1 if mask is None else mask[:, None])).ravel(), out=np.clip(.5 + .5 * k, 0, 1).ravel(), occ=(.45 + .55 * np.clip(.5 + .5 * k, 0, 1)).ravel())

    def radius(self, i, u):
        """Net radius over u = 0 (base) .. 1 (tip): a basket that closes round the stalk and under the crown."""
        r = S[i][5]; b = r * (.42 + .62 * np.sin(np.pi * np.clip(u * .93 + .08, 0, 1)) ** .6); b = b * (1 - ss(.86, 1.0, u)) + .27 * r * ss(.86, 1.0, u)
        return .30 + (b - .30) * ss(-.04, .16, u)

    def column(self, i):
        r = S[i][5]; rng = np.random.default_rng(i + 3); n = 19; t0 = np.linspace(0, 1, n); fam = 1.5 * np.pi / 1.0           # the two families cross at every second ring
        for w in (-1, 1):
            for k in range(6):
                a = k / 6 * TAU + w * t0 * fam; bell = np.sin(np.pi * t0)
                t = t0 + .020 * bell * np.sin(2 * a - 5 * t0 + 1.7 * i); b = a + .15 * np.sin(2 * a + 6 * t0 + i) * np.sqrt(np.maximum(bell, 0))       # crooked, but both families bend alike
                s = S0 + (1 - S0) * t; c, tt, u, v = self.at(i, s); q = (u * np.cos(b)[:, None] + v * np.sin(b)[:, None]) * self.radius(i, t)[:, None]
                node = np.where(np.arange(n) % 2 == 0, 1.30, .80); rad = .128 * (.55 + .5 * r) * (1.15 - .42 * t) * node * rng.uniform(.85, 1.2)
                self.tube(i, s, q, rad, 5, "Net", 0, flat=1.25)
        # core
        sides, m = 12, 18; a = np.arange(sides) / sides * TAU
        if self.kind == "A": prof = lambda t: r * (.09 + .29 * np.sin(np.pi * np.clip(t, 0, 1) ** .85) ** .8)
        elif self.kind == "B": prof = lambda t: r * (.26 - .06 * t) * (1 + .12 * np.cos(TAU * 6 * t))
        else: sides, m = 8, 12; a = np.arange(sides) / sides * TAU; prof = lambda t: r * (.16 - .09 * t)
        t = np.linspace(0, 1, m); s = S0 - .05 + (1.0 - S0 + .03) * t; c, tt, u, v = self.at(i, s)
        g = 1 + (.10 if self.kind == "A" else .05) * np.sin(3 * a[None] + 7 * t[:, None] + i); R = np.maximum(prof(t), .015)[:, None] * g
        q = (u[:, None] * np.cos(a)[None, :, None] + v[:, None] * np.sin(a)[None, :, None]) * R[..., None]
        self.add((c[:, None] + q).reshape(-1, 3), self.tube_faces(m, sides), "Core", col=i, s=np.repeat(s, sides), q0=q.reshape(-1, 3), kind=1, mask=1.0, out=.5)
        if self.kind == "C":
            for w in (0, 1):
                m = 34; t = np.linspace(.02, .97, m); b = w * np.pi + t * TAU * 1.9 + i; s = S0 + (1 - S0) * t; c, tt, u, v = self.at(i, s)
                R = r * .36 * np.sin(np.pi * np.clip(t * .9 + .07, 0, 1)) ** .6; q = (u * np.cos(b)[:, None] + v * np.sin(b)[:, None]) * R[:, None]
                self.tube(i, s, q, r * .140 * (1.1 - .55 * t) * (1 + .22 * np.sin(t * 38 + w)), 5, "Thread", 2); self.P["mask"][-1][:] = 1.0
        # crown: a bud of horn thorns on the tip; it opens for the haze
        c, tt, u, v = (x[0] for x in self.at(i, np.array([1.0])))
        for k in range(6):
            b = (k + .5 * (i % 2)) / 6 * TAU + rng.uniform(-.12, .12); o = u * np.cos(b) + v * np.sin(b); h = o * r * .25; m = 5; x = np.linspace(0, 1, m); size = r * rng.uniform(.55, .75)
            line = o * (.10 * np.sin(x * np.pi * .9) - .17 * x ** 2)[:, None] * r * 1.1 + tt * (x * size - .10 * r)[:, None]; d = unit(np.gradient(line, axis=0)); e = unit(np.cross(d, np.cross(tt, o))); f = np.cross(d, e)
            aa = np.arange(5) / 5 * TAU; sec = (line[:, None] + (e[:, None] * np.cos(aa)[None, :, None] + f[:, None] * np.sin(aa)[None, :, None]) * (.15 * r * (1 - x) ** .7 + .006)[:, None, None]).reshape(-1, 3)
            self.add(c + h + sec, self.tube_faces(m, 5), "Horn", col=i, s=1.0, q0=h, sec=sec, kind=4, mask=np.repeat((1 - x) ** 2, 5), out=np.repeat(x, 5), hinge=np.cross(tt, o))

    # ------------------------------------------------------------ pose
    def pose(self, st):
        """st: list of 7 dicts on the axis grid: om (G,3) rotation, stretch, phi, net, core, light (G,), open. Returns offsets and light per vertex."""
        off = np.zeros((self.n, 3)); val = np.zeros(self.n)
        for i, c in enumerate(st):
            I = self.colv[i]; s = self.s[I]; T = self.tan[i]; d = rodrigues(c["om"], T) * c["stretch"][:, None] * self.len[i] / (G - 1)
            ax = self.axis[i][0] + np.concatenate([np.zeros((1, 3)), np.cumsum((d[1:] + d[:-1]) / 2, axis=0)])
            d0 = T * self.len[i] / (G - 1); a0 = self.axis[i][0] + np.concatenate([np.zeros((1, 3)), np.cumsum((d0[1:] + d0[:-1]) / 2, axis=0)])
            g = lambda A: np.stack([np.interp(s, GS, A[:, k]) for k in range(3)], 1) if A.ndim == 2 else np.interp(s, GS, A)
            kind = self.kind_[I] if hasattr(self, "kind_") else self.P["kind"][I]; q0, sec = self.q0[I], self.sec[I]
            rho = np.where((kind == 0) | (kind == 4), g(c["net"]), np.where(kind == 1, g(c["core"]), np.where(kind == 2, g(c.get("thread", c["net"])), g(c.get("stalk", np.ones(G))))))
            h = kind == 4
            if h.any(): sec = sec.copy(); sec[h] = rodrigues(unit(self.hinge[I][h]) * c["open"], sec[h])
            t = unit(g(T)); q = rodrigues(t * g(c["phi"])[:, None], rho[:, None] * q0 + sec); q = rodrigues(g(c["om"]), q)
            off[I] = g(ax) - g(a0) + q - (self.q0[I] + self.sec[I]); val[I] = g(c["light"])
        return off, val
