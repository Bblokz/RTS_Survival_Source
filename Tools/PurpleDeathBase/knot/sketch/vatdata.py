"""Reads <letter>.npz and plays it exactly as the game would: two rows of the texture blended, two clips cross-faded, the alarm added on top by shader maths."""
import numpy as np
TAU = 2 * np.pi
def ss(a, b, x): t = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)
ALARM = 5.6                                                                                       # seconds an alarm lives after the enemy is last felt entering
class Vat:
    def __init__(self, f): z = np.load(f); self.__dict__.update({k: z[k] for k in z.files}); self.n = len(self.rest); self.info = {str(c): (int(a), int(b), float(s)) for c, a, b, s in zip(self.clip_names, self.clip_start, self.clip_rows, self.clip_seconds)}
    def rows(self, clip, t):
        a, n, T = self.info[clip]; loops = clip != "sleep"; x = (t / T % 1.0 if loops else min(t / T, 1.0)) * (n - 1); i = min(int(x), n - 2); f = x - i; r = self.offset[a + i].astype(float) * (1 - f) + self.offset[a + i + 1].astype(float) * f; return r
    def impulses(self, clip, t):
        """Version A only: running light and bulge from path length, line number and the clock."""
        k = 0 if clip == "idle" else 1; n, T, v = int(self.pulse_n[k]), float(self.pulse_T[k]), float(self.pulse_v[k]); L, G = np.zeros(self.n), np.zeros(self.n); ok = self.line >= 0
        for q in range(n):
            for back in (0, 1): x = self.path[ok] - v * ((t - self.pulse_t0[k][self.line[ok]] - q * T / n) % T + back * T); f = np.where(x > 0, np.exp(-(x / .22) ** 2), np.exp(x / 1.9)); L[ok] = np.maximum(L[ok], f); G[ok] = np.maximum(G[ok], np.exp(-((x + .15) / .42) ** 2))
        return L * self.line_gain, G * self.line_gain
    def envelope(self, t):
        x = t - self.delay; r = 1.0 if self.calm > .9 else .7; q = np.maximum(x - .75 * r, 0); up = ss(0, r, x) * (1 + .10 * np.exp(-q * 2.5) * np.sin(q * 6)); return up * ss(5.0, 3.4, x)
    def frame(self, clips, alarms=()):
        """clips: [(name, time, weight)]; alarms: [(direction in radians, seconds since the enemy stepped on)]. Returns positions, light, alarm share."""
        off, L = np.zeros((self.n, 3)), np.zeros(self.n); swell = np.zeros(self.n)
        for c, t, w in clips:
            r = self.rows(c, t); off[self.moving] += r[:, :3] * w; L[self.moving] += r[:, 3] * w
            if self.pulse_n[0] and c != "sleep": l, g = self.impulses(c, t); L += l * w; swell += .30 * g * w
            if self.pulse_n[0] and c == "sleep": l, g = self.impulses("idle", 0); k = ss(1.0, .1, t); L += l * w * k; swell += .30 * g * w * k
        red = np.zeros(self.n)
        for ang, t in alarms:                                                                     # the calm loop steps back while the alarm holds, so nothing listens the wrong way
            if 0 <= t < ALARM + 1.5: k = 1 - float(self.calm) * np.clip(self.envelope(t), 0, 1); off *= k[:, None]; L = L * (k if self.calm > .9 else .35 + .65 * k)
        for ang, t in alarms:
            if not 0 <= t < ALARM + 1.5: continue
            e = self.envelope(t); c, s = np.cos(ang), np.sin(ang); m = self.modes.astype(float); q = [c, s, 1]; lin = c * m[0] + s * m[1] + m[2]; sq = c * c * m[3] + s * s * m[4] + c * s * m[5] + c * m[6] + s * m[7]; off[self.moving] += e[self.moving, None] * lin + (e[self.moving] ** 2)[:, None] * sq
            wedge = ss(*self.wedge, self.side @ [c, s]); d = np.maximum(self.path, 0) / 6.0; x = t - np.where(self.zone == 0, d, self.delay); throb = .62 + .38 * np.cos(TAU * (np.minimum(self.path, 9) / 2.4 - 1.35 * t)); hold = ss(0, .14, x) * ss(4.4, 3.2, x); zone = np.array([1.0, .62, .55, 1.0])[self.zone]
            l = hold * wedge * throb * zone * self.alarm_mask; l = np.where(self.zone == 3, hold * (.55 + .45 * np.cos(TAU * 1.35 * t)), l); red = np.maximum(red, l); swell += np.where(self.zone == 0, .42 * hold * wedge * (.35 + .65 * throb), .10 * hold * wedge * (self.zone == 1))
        L = L * (1 - ss(0, .45, red)); share = red / (red + .6 * L + 1e-4) * (red > 1e-4); L = L + red; off += self.radial * swell[:, None]; off[self.still] = 0; return self.rest + off, L, ss(.12, .35, share)
