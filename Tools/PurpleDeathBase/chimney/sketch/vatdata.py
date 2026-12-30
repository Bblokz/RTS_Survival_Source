"""Plays a baked <letter>.npz as the game's shader would: straight line between two rows."""
import numpy as np


class Vat:
    def __init__(self, path):
        z = np.load(path, allow_pickle=False); self.z = {k: z[k] for k in z.files}; self.__dict__.update(self.z); self.mats = [str(m) for m in z["mats"]]; self.rate = float(z["rate"])
        self.still = np.setdiff1d(np.arange(len(self.rest)), self.moving)

    def seconds(self, clip): a, n = getattr(self, "clip_" + clip); return n / self.rate if clip == "loop" else (n - 1) / self.rate

    def at(self, clip, t):
        a0, n = (int(x) for x in getattr(self, "clip_" + clip)); f = t * self.rate
        if clip == "loop": f %= n; a = int(f + 1e-9); b = (a + 1) % n
        else: f = min(max(f, 0), n - 1); a = min(int(f + 1e-9), n - 1); b = min(a + 1, n - 1)
        q = max(f - a, 0); a, b = a0 + a, a0 + b; p = self.rest.astype(np.float64).copy(); val = np.zeros(len(p))
        p[self.moving] += (self.offset_cm[a].astype(float) * (1 - q) + self.offset_cm[b].astype(float) * q) / 100
        val[self.moving] = (self.light[a] * (1 - q) + self.light[b] * q) / 200.0; lamp = (self.lamp[a] * (1 - q) + self.lamp[b] * q) / 200.0       # 1.0 = 200, room to 1.27
        val[self.still] = lamp[self.still_lamp] * self.still_mask + lamp[7] * self.still_deep
        return p, val, lamp
