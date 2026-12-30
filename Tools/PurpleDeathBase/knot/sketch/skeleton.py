"""Centre lines of sketch A (same layout and random numbers as nerve.py). Every tube of the building is one strand.
Pure numpy, used by prep.py (shape) and motion.py (movement)."""
import math, random
import numpy as np
TAU, H, N = 2 * math.pi, 6.4, 5
KNOT, KNOT_R = np.array([0, .1, 3.3]), 1.0
SIGNAL_NODE = .3625                                                  # helix parameter of the crossing where the knot's ties hold on

def pol(r, a, z=0.0): return np.array([r * math.cos(a), r * math.sin(a), z])
def rad(t): return 2.7 * (1 - t) ** 1.7 + 1.25 - .1 * math.sin(math.pi * t)
def helix(d, i, t): return pol(rad(t), (i + (.5 if d > 0 else 0)) / N * TAU + d * t * 2.6, H * t - .1)

def smooth(pts, r, step=.16):
    """Catmull-Rom through the points, samples about 'step' apart."""
    P = np.array(pts, float); r = np.array(r, float); P = np.vstack([2 * P[0] - P[1], P, 2 * P[-1] - P[-2]]); out, rr = [], []
    for s in range(len(P) - 3):
        a, b, c, d = P[s:s + 4]; n = max(2, int(np.linalg.norm(c - b) / step + .5))
        for k in range(n + (s == len(P) - 4)):
            t = k / n; out.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3)); rr.append(r[s] + (r[s + 1] - r[s]) * t)
    return np.array(out), np.array(rr)

def arc(P): return np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])

class Strand:
    def __init__(self, kind, P, r, line=-1, path0=0.0, sign=1, parent=-1, side=None):
        self.kind, self.P, self.r, self.line, self.parent = kind, P, r, line, parent
        self.s = arc(P); self.path = path0 + sign * self.s; self.T = np.gradient(P, axis=0); self.T /= np.linalg.norm(self.T, axis=1)[:, None]; self.side = side

def build():
    S = []; rng = random.Random(2); r0, r1, th = 3.8, 6.7, .27; foot_path = {}
    for i in range(10):                                              # nerve cords, one at each foot of the net
        a = (i + rng.uniform(0, 0)) / 10 * TAU; f = rng.uniform(.45, .62); mid = pol(r0 + (r1 - r0) * f, a + rng.uniform(-.12, .12), .06)
        P, r = smooth([pol(r0, a, -.0), pol(r0 + (r1 - r0) * f * .45, a + rng.uniform(-.1, .1), .12), mid], [th * 1.05, th * .85, th * .72])
        side = pol(1, a)[:2]; forks = []
        for s in (-1, 1):
            e = pol(r1 * rng.uniform(.9, 1.06), a + s * rng.uniform(.13, .24), .02); q = (mid + e) / 2 + np.array([rng.uniform(-.2, .2), rng.uniform(-.2, .2), .05])
            forks.append((smooth([mid, q, e], [th * .66, th * .46, .045]), smooth([q, q + (e - q) * .5 + pol(.25, a + s * 1.5), q + (e - q) * .7 + pol(.75, a + s * 1.2)], [th * .42, th * .3, .04])))
        L = max(arc(x[0][0])[-1] for x in forks); foot_path[i] = L + arc(P)[-1]
        S.append(Strand("cord", P, r, i, foot_path[i], -1, side=side))
        for (F, fr), (G, gr) in forks:
            S.append(Strand("fork", F, fr, i, L, -1, side=side)); k = int(np.argmin(np.linalg.norm(F - G[0], axis=1))); S.append(Strand("fork", G, gr, i, L - arc(F)[k], -1, side=side))
    nodes = {}
    for d in (-1, 1):
        for i in range(N):
            P = np.array([helix(d, i, n / 52) for n in range(53)]); r = np.array([(.27 if d > 0 else .20) * (1 - .3 * n / 52) * (1 + .2 * math.sin(n * .55 + i)) for n in range(53)])
            line = 2 * i + (1 if d > 0 else 0); S.append(Strand("helix", P, r, line, foot_path[line], 1)); S[-1].d = d
            if d > 0: nodes[i] = (helix(d, i, SIGNAL_NODE), foot_path[line] + np.interp(SIGNAL_NODE * 52, range(53), S[-1].s), line)
    top = np.mean([s.path[-1] for s in S if s.kind == "helix"])
    S.append(Strand("ring", np.array([pol(1.17 + .07 * math.cos(k / 4 * TAU), k / 40 * TAU, H + .17 * math.cos(5 * k / 40 * TAU - 4.7)) for k in range(41)]), .20 + .035 * np.cos(np.arange(41) / 4 * TAU), -1, top, 0))
    for i in range(11):                                              # forked feelers
        a = i / 11 * TAU + .1; l = 2.3 if i % 2 else 3.0; k = pol(l * .62, a + .1, H + (1.0 if i % 2 else 1.55))
        P, r = smooth([pol(.7, a, H + .1), pol(l * .3, a, H + .75), k], [.25, .20, .15], .14); S.append(Strand("feeler", P, r, i, top + .4, 1, side=pol(1, a)[:2])); me = len(S) - 1
        for s in (-1, 1):
            e = pol(l * 1.12, a + s * .2, H + (1.25 if i % 2 else 2.3) + s * .15); Q, q = smooth([k, (k + e) / 2 + np.array([0, 0, .15]), e], [.15, .11, .085], .14)
            S.append(Strand("branch", Q, q, i, S[me].path[-1], 1, me, side=pol(1, a)[:2]))
    P, r = smooth([(0, 0, H), (.15, 0, 5.3), KNOT + [0, 0, KNOT_R * .9]], [.42, .26, .34]); S.append(Strand("stalk", P, r, -1, top + 2, -1))
    for i, (p, path, line) in nodes.items():                         # ties: they hold the knot in the net and bring the impulses to it
        u = (p - KNOT) / np.linalg.norm(p - KNOT); e = KNOT + u * KNOT_R * .93
        P, r = smooth([p, (p + e) / 2 + np.array([0, 0, -.22]), e], [.15, .085, .15], .1); S.append(Strand("tie", P, r, line, path, 1)); S[-1].node = i
    return S

def thread(n=110):
    """The red thread: one closed, tangled coil inside the glass knot."""
    t = np.arange(n) / n * TAU
    p = np.stack([np.sin(2 * t) + .55 * np.sin(5 * t + .4), np.cos(2 * t) * .9 - .55 * np.cos(5 * t + .4), .95 * np.sin(3 * t + .7) + .25 * np.cos(4 * t)], 1)
    return KNOT + p / np.linalg.norm(p, axis=1).max() * KNOT_R * .74
