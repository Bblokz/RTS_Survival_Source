"""Where the haze sprites and spores are at a moment of the film: loop, release, sleep, wake (sleep backwards at double speed)."""
import math, random
import numpy as np
from motion import HAZE, S, NC
HOLD = 1.2; WIND = np.array([-.42, .16, 0.0])


class Haze:
    max_puffs, max_motes = 150, 420

    def __init__(self, letter, vat):
        self.v = vat; T, R, S_ = (vat.seconds(c) for c in ("loop", "release", "sleep")); self.T, self.R, self.SL = T, R, S_; self.start = dict(loop=0, release=T, sleep=T + R, wake=T + R + S_ + HOLD); self.end = T + R + 1.5 * S_ + HOLD
        lo, rel = HAZE[letter]; self.ev = []
        for t, i, size, lit in lo: self.ev.append((t, i, size, lit, 0)); self.ev.append((t - T, i, size, lit, 0))          # tail of the loop before, so the film can start anywhere
        self.ev += [(T + t, i, size, lit, 1) for t, i, size, lit in rel]
        self.P, self.M = [], []; rng = random.Random(ord(letter))
        for t, i, size, lit, big in self.ev:
            r = S[i][5]; clip, tt = ("loop", t % T) if not big else ("release", t - T); at = self.tip(i, clip, tt); up = np.array(self.up(i, clip, tt)); n = 9 if big else 6
            for k in range(n):
                self.P.append((t + k * (.11 if big else .16), at, up, size * r * rng.uniform(.8, 1.2), lit, (5.2 if big else 4.2) * rng.uniform(.8, 1.1), np.array([rng.gauss(0, 1) for _ in range(3)]), rng.uniform(0, 6.28), big))
            for k in range(26 if big else 13):
                self.M.append((t + rng.uniform(0, 1.0), at, up, size * r, lit, rng.uniform(3, 6), np.array([rng.gauss(0, 1) for _ in range(3)]), rng.uniform(.028, .062), rng.uniform(0, 6)))

    def ids(self, i): return np.nonzero((self.v.col == i) & (self.v.kind == 4))[0]
    def tip(self, i, clip, t): return self.v.at(clip, t)[0][self.ids(i)].mean(0)
    def up(self, i, clip, t):
        I = self.ids(i).reshape(6, 5, 5); p = self.v.at(clip, t)[0]; d = p[I[:, -1]].mean((0, 1)) - p[I[:, 0]].mean((0, 1)); return d / np.linalg.norm(d)

    def timeline(self, fps):
        o = []
        for k in range(int(round(self.end * fps))):
            t = k / fps
            for c in ("wake", "sleep", "release", "loop"):
                if t >= self.start[c] - 1e-9: o.append((c, t - self.start[c])); break
        return o

    def sample(self, clip, t):
        return self.v.at("sleep", max(self.SL - 2 * t, 0)) if clip == "wake" else self.v.at(clip, t)

    def clock(self, clip, t): return self.start[clip] + t

    def puffs(self, clip, t):
        now = self.clock(clip, t); o = []
        for t0, at, up, size, lit, life, g, spin, big in self.P:
            a = now - t0
            if not 0 < a < life: continue
            x = a / life; go = 1 - math.exp(-1.5 * a); pos = at + up * size * (2.5 if big else 1.9) * go + (WIND + (0, 0, .30)) * a * (.6 + .4 * x) + g * size * (.12 + .42 * go); fade = min(1, a / .9) ** 1.5 * (1 - x) ** 1.4
            o.append((pos, size * (1.0 + 2.5 * go + .7 * x), (.40 if big else .44) * fade, lit * (.62 if big else 1.0) * math.exp(-a / (1.1 if big else .8)), spin + .12 * a))
        return o[:self.max_puffs]

    def motes(self, clip, t):
        now = self.clock(clip, t); o = []
        for t0, at, up, size, lit, life, g, s, spin in self.M:
            a = now - t0
            if not 0 < a < life: continue
            x = a / life; go = 1 - math.exp(-1.2 * a); pos = at + up * size * 3.2 * go * (1 + .3 * g[0]) + (WIND * 1.2 + (0, 0, .25)) * a + g * size * (.10 + .75 * go) + .12 * np.sin(a * 2 + g * 3)
            o.append((pos, s * min(1, a / .2) * min(1, (1 - x) * 4), lit * math.exp(-a / 1.6), spin + a))
        return o[:self.max_motes]
