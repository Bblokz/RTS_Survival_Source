"""The big forms of all outer walls of the Paris houses in one picture: soot over burnt windows, water runs, damp, lost facing, tone, shade.
  python look_big.py           (normally: sh go.sh big in the kit's folder: writes the wall shapes, runs this, builds the kit)
In: Saved/Paris/ruins2/look/big/<piece>.npz from parislook.shape(). Out: T_ParisRelief_Big.png (2048, linear) and the kit's big_layout.json.
  R soot and dirt   G lost facing (threshold against the chip height, so its edge follows the stones)   B tone / 2   A openness"""
import json
import zlib
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage as nd

LOOK = Path(__file__).resolve().parents[4] / 'Saved' / 'Paris' / 'ruins2' / 'look'
KIT = Path('D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisHaussmann')
SIZE, PAD, PARTY, LINE0, STOREY = 2048, 3, 15, 0.8, 3.2
BURNT = {('SM_ParisHaus_B1_BurnedShell', 0)}      # the burning house: every window sooted, also beside the opening (hardly any wall is left above them), 10 % darker


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Wall:
    def __init__(self, piece, i, z, k):
        self.w, self.h, self.z0, self.kind = z['%d_box' % i].tolist()
        self.tri, self.ledges, self.open, self.k = z['%d_tri' % i], z['%d_ledges' % i], z['%d_open' % i], k
        self.rng = np.random.default_rng(zlib.crc32(('%s/%d' % (piece, i)).encode()))
        self.nx, self.ny = int(np.ceil(self.w * k)) + 2 * PAD, int(np.ceil(self.h * k)) + 2 * PAD
        self.X, self.Y = np.meshgrid((np.arange(self.nx) + 0.5 - PAD) / k, (np.arange(self.ny) + 0.5 - PAD) / k)      # metres from the lower left corner

    def noise(self, size, octaves=3, gain=0.5, flat=1.0):
        """Soft noise with blobs of `size` metres, mean 0, deviation 1. flat > 1: wider than high."""
        out, amp = 0, 1.0
        for _ in range(octaves):
            sx, sy = size * flat, size
            nx, ny = int(self.w / sx) + 5, int(self.h / sy) + 5
            g = self.rng.normal(0, 1, (ny, nx))
            c = [self.Y / sy + 1.5 + self.rng.random(), self.X / sx + 1.5 + self.rng.random()]
            out = out + amp * nd.map_coordinates(g, c, order=2, mode='nearest')
            size, amp = size / 2, amp * gain
        return (out - out.mean()) / (out.std() + 1e-6) if out.size > 400 else out

    def raster(self):
        mask, red, green = np.zeros((3, self.ny, self.nx), 'f')
        for q in self.tri:
            p = q[:, :2] * self.k + PAD - 0.5
            lo, hi = np.floor(p.min(0)).astype(int), np.ceil(p.max(0)).astype(int) + 1
            lo, hi = np.maximum(lo, 0), np.minimum(hi, (self.nx, self.ny))
            x, y = np.meshgrid(np.arange(lo[0], hi[0]), np.arange(lo[1], hi[1]))
            (ax, ay), (bx, by), (cx, cy) = p
            det = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
            if abs(det) < 1e-6 or not x.size:
                continue
            u = ((by - cy) * (x - cx) + (cx - bx) * (y - cy)) / det
            v = ((cy - ay) * (x - cx) + (ax - cx) * (y - cy)) / det
            m = (u > -0.001) & (v > -0.001) & (u + v < 1.001)
            s = np.s_[lo[1]:hi[1], lo[0]:hi[0]]
            mask[s] = np.where(m, 1, mask[s])
            for dst, i in ((red, 2), (green, 3)):
                dst[s] = np.where(m, u * q[0, i] + v * q[1, i] + (1 - u - v) * q[2, i], dst[s])
        return mask > 0.5, red, green

    def run(self, dirt, solid, x, y, length, width, power):
        """One water run from (x, y) down: starts full, gets thinner and fainter, ends where the wall ends."""
        k, rng = self.k, self.rng
        i0 = int(y * k + PAD)
        n = int(length * k)
        phase, sway = rng.random(2) * 6.28, rng.uniform(0.0, 0.03)
        for j in range(n):
            i = i0 - j
            if not 0 <= i < self.ny:
                break
            s = j / n
            cx = (x + sway * np.sin(j / k * 3 + phase[0]) + 0.4 * sway * np.sin(j / k * 9 + phase[1])) * k + PAD - 0.5
            c = int(round(min(max(cx, 0), self.nx - 1)))
            if j > 3 and not solid[i, c]:
                break
            half = max(0.65, 0.5 * width * k * (1 - 0.6 * s))
            a, b = max(0, int(cx - 3 * half)), min(self.nx, int(cx + 3 * half) + 2)
            f = power * (1 - s) ** 0.8 * np.exp(-0.5 * ((np.arange(a, b) - cx) / half) ** 2)
            dirt[i, a:b] = np.maximum(dirt[i, a:b], f)

    def paint(self):
        k, rng, X, Y = self.k, self.rng, self.X, self.Y
        solid, red, green = self.raster()
        inv = nd.distance_transform_edt(~solid, return_distances=False, return_indices=True)
        red, green = nd.gaussian_filter(red[tuple(inv)], 0.35 * k), nd.gaussian_filter(green[tuple(inv)], 0.25 * k)
        party, Z = self.kind == PARTY, Y + self.z0
        # ---- openings and edges, column by column: a head has wall above and nothing below, a sill or a broken top the other way round
        s = solid[PAD:-PAD, PAD:-PAD].astype(int)
        up = np.diff(np.vstack([np.zeros((1, s.shape[1]), int), s, np.zeros((1, s.shape[1]), int)]), axis=0)       # +1 wall begins here, -1 ends
        heads, tops = [], []
        for c in range(s.shape[1]):
            on, off = np.nonzero(up[:, c] == 1)[0], np.nonzero(up[:, c] == -1)[0]
            x = (c + 0.5) / k
            for j, i in enumerate(on):
                gap = (i - off[j - 1]) / k if j else i / k
                if 0.9 < gap < 4.6 and i / k + self.z0 > 1.2:
                    heads.append((x, i / k))
            tops += [(x, i / k, j + 1 < len(on) or (len(off) > j + 1)) for j, i in enumerate(off)]

        def groups(points, dy=0.12):
            out = []
            for p in points:
                for g in out:
                    if abs(g[-1][0] - p[0]) < 2.6 / k + 0.06 and abs(g[-1][1] - p[1]) < dy:
                        g.append(p)
                        break
                else:
                    out.append([p])
            return out
        dirt = np.zeros_like(X, 'f')
        rag, puff = self.noise(0.55), self.noise(1.3)
        for g in groups(heads):
            x0, x1, zh = g[0][0], g[-1][0], np.median([p[1] for p in g])
            w = x1 - x0
            if not 0.5 < w < 3.4 or party:
                continue
            burnt = rng.choice([1.0, 0.65, 0.12], p=(0.55, 0.30, 0.15))
            burnt = 1.0 if self.key in BURNT else burnt
            high = rng.uniform(1.6, 3.2) * (0.45 + 0.55 * burnt) * min(1.3, w / 1.2)
            up_ = (Y - zh) / high
            side = np.abs(X - (x0 + x1) / 2 - 0.10 * puff * np.clip(up_, 0, 1)) / (0.5 * w * (1.02 + 0.35 * np.sin(np.clip(up_, 0, 1) * 2.4)))
            f = (1 - ss(0.62, 1.12, side + 0.13 * rag)) * (1 - ss(0.25, 1.10, up_ + 0.12 * puff)) * (up_ > -0.35 / high)
            f = f * np.where(up_ < 0, 0.7, 1.0)
            dirt = np.maximum(dirt, burnt * 0.95 * f * (0.86 + 0.14 * np.clip(rag, -2, 1)))
            if self.key in BURNT:
                out = np.hypot((X - (x0 + x1) / 2) / (0.5 * w + 0.62 + 0.16 * puff), (Y - zh - 0.25) / (1.15 + 0.25 * rag))
                dirt = np.maximum(dirt, 0.85 * (1 - ss(0.45, 1.05, out)))
        # ---- water runs: only below ledges, sills and broken tops, most of the wall stays free
        runs = np.zeros_like(X, 'f')
        led = {d: groups([tuple(p[:2]) for p in self.ledges if p[2] == d]) for d in (0.0, 1.0)}
        sources = [(g, 0.55, 1.0) for g in led[1.0]] + [(g, 0.30, 0.7) for g in led[0.0]]
        sources += [(g, 0.55 if g[0][2] else 0.35, 0.85) for g in groups(tops, 0.4)]
        for g, per_m, power in sources:
            x0, x1 = g[0][0], g[-1][0]
            if x1 - x0 < 0.15:
                continue
            for _ in range(rng.poisson(per_m * (x1 - x0) * (0.6 if party else 1.0))):
                x = rng.uniform(x0, x1) if rng.random() < 0.55 else (x0 + 0.05 + abs(rng.normal(0, 0.08)) if rng.random() < 0.5 else x1 - 0.05 - abs(rng.normal(0, 0.08)))
                y = min(g, key=lambda p: abs(p[0] - x))[1]
                long_ = float(np.clip(rng.lognormal(-0.15, 0.65), 0.3, 3.0))
                wide = float(np.clip(rng.lognormal(-2.4, 0.6), 0.04, 0.34))
                self.run(runs, solid, x, y, long_, wide, power * rng.uniform(0.35, 0.95))
                if rng.random() < 0.35:                                                  # a second, thinner one beside it
                    self.run(runs, solid, x + rng.uniform(-0.25, 0.25), y, long_ * rng.uniform(0.3, 0.8), wide * 0.5, power * rng.uniform(0.3, 0.7))
        # shade and grime right under a ledge
        under = np.zeros_like(X, 'f')
        for g in led[1.0] + led[0.0]:
            for x, y in g:
                c = int(x * k + PAD)
                d = y - Y[:, max(0, c - 1):c + 2]
                under[:, max(0, c - 1):c + 2] = np.maximum(under[:, max(0, c - 1):c + 2], np.where(d > -0.02, np.exp(-(np.maximum(d, 0) / 0.30) ** 1.3), 0))
        under = nd.gaussian_filter(under, 0.7)
        # ---- damp at the foot
        foot = 1.55 + 0.45 * nd.gaussian_filter1d(self.noise(1.6, 2)[self.ny // 2], 2)[None]
        damp = (1 - ss(0.35, 1.0, Z / np.clip(foot, 0.8, 2.8) + 0.10 * rag)) if self.z0 < 0.8 else 0 * X
        # ---- lost facing in fields of 1 to 4 m
        inside = nd.distance_transform_edt(solid) / k
        above = np.full_like(X, 9.0)
        for x, y, _ in tops:
            c = int(x * k + PAD)
            above[:, c] = np.where(Y[:, c] <= y, np.minimum(above[:, c], y - Y[:, c]), above[:, c])
        score = self.noise(2.6, 2, 0.45, 1.25) + 0.45 * rag + 1.1 * np.exp(-above / 0.55) + 0.5 * np.exp(-inside / 0.12) + 0.5 * np.exp(-np.maximum(Z, 0) / 0.5) + 1.5 * (green - green[solid].mean())
        share = float(np.clip(0.75 * green[solid].mean() + rng.uniform(0.0, 0.08), 0.12, 0.36))
        q = np.quantile(score[solid], 1 - share)
        width = 0.22
        lost = ss(q - width, q + width, score)
        up15, up5 = [np.roll(lost, -max(1, int(round(m * k))), 0) for m in (0.17, 0.06)]          # the wall a little higher up: does it still stand forward?
        lip = np.clip(lost - 0.5 * (up15 + up5), 0, 1)                                            # its shadow on the core
        low = np.clip(0.5 * (np.roll(lost, -max(1, int(0.08 * k)), 0) + np.roll(lost, -1, 0)) - lost, 0, 1)   # light on the lower rim
        # ---- fields of tone, storeys, edges
        tone = 1 + 0.175 * np.clip(self.noise(2.6, 2, 0.45, 1.2), -1.8, 1.8) + 0.035 * np.clip(self.noise(0.7, 2), -2, 2)
        storey = np.floor((Z - LINE0) / STOREY).astype(int) + 2
        tone *= 1 + 0.06 * rng.normal(0, 1, 12)[np.clip(storey, 0, 11)]
        tone *= 1 - 0.16 * np.exp(-np.abs(np.mod(Z - LINE0 + 0.5 * STOREY, STOREY) - 0.5 * STOREY) / 0.05) * (0.6 + 0.4 * np.clip(rag, -1, 1))       # dark joint at the floors
        tone *= 1 + 0.17 * np.exp(-inside / 0.05) * ss(-0.6, 0.6, rag)                         # chipped, light arrises
        tone *= (1 - 0.60 * lip) * (1 + 0.25 * low) * (1 - 0.13 * lost)            # the core lies deeper: darker, with a shadow under the upper rim
        o = nd.zoom(self.open, (self.ny / self.open.shape[0], self.nx / self.open.shape[1]), order=1, grid_mode=True, mode='nearest')
        o = np.clip(1.10 - 0.80 * (1 - o), 0.1, 1) * (1 - 0.62 * under)
        if party:
            soot = 0.75 * red + 0.5 * runs + 0.25 * damp
            lost = np.clip(0.8 * green + 0.5 * (lost - share), 0, 1)
        else:
            # a wall without windows has no soot of its own: large soft fields of it, so that it is not one bright plane
            blank = np.clip(1 - 0.35 * len([g for g in groups(heads) if g[-1][0] - g[0][0] > 0.5]), 0, 1)
            veil = ss(-0.9, 1.5, self.noise(3.6, 2, 0.4, 0.8) + 0.5 * ss(0, self.h, Y))
            soot = (0.10 + 0.25 * blank) * red + 0.32 * blank * veil + dirt + 0.62 * runs + 0.42 * under * (0.8 + 0.2 * rag) + 0.72 * damp + 0.14 * ss(-0.3, 1.6, self.noise(0.9, 2))
            lost = 0.10 + 0.85 * lost + 0.10 * green + 0.22 * ss(0.5, 1.6, self.noise(0.75, 2))
        tone = tone * (0.90 if self.key in BURNT else 1.0)
        self.info = dict(m2=solid.sum() / k / k, soot=float(np.mean(soot[solid])), runs=float((runs[solid] > 0.15).mean()), lost=float(lost[solid].mean()), tone=float(tone[solid].mean()), open=float(o[solid].mean()))
        return np.stack([soot, lost, tone / 2, o], -1)[::-1]


def pack(walls, size):
    """Shelves, highest first. Returns the places or None."""
    x = y = shelf = 0
    out = {}
    for w in sorted(walls, key=lambda w: (-w.ny, -w.nx, w.key)):
        if x + w.nx > size:
            x, y, shelf = 0, y + shelf, 0
        if y + w.ny > size or w.nx > size:
            return None
        out[w.key] = (x, y)
        x, shelf = x + w.nx, max(shelf, w.ny)
    return out


def main():
    files = sorted((LOOK / 'big').glob('*.npz'))
    k = 40.0
    while True:
        walls = []
        for f in files:
            z = np.load(f)
            for i in range(int(z['count'])):
                w = Wall(f.stem, i, z, k)
                w.key = (f.stem, i)
                walls.append(w)
        place = pack(walls, SIZE)
        if place:
            break
        k -= 0.5
    img = np.zeros((SIZE, SIZE, 4), 'f')
    img[...] = (0, 0, 0.5, 1)
    pieces, total = {}, []
    for w in walls:
        x, y = place[w.key]
        img[y:y + w.ny, x:x + w.nx] = w.paint()
        pieces.setdefault(w.key[0], []).append([x, y, round(w.w, 4), round(w.h, 4)])
        total.append(w.info)
    Image.fromarray(np.clip(img * 255 + 0.5, 0, 255).astype('u1'), 'RGBA').save(LOOK / 'textures' / 'T_ParisRelief_Big.png')
    json.dump(dict(px_per_m=k, size=SIZE, pieces=pieces), open(KIT / 'big_layout.json', 'w'))
    m = np.array([t['m2'] for t in total])
    print('%d walls, %.0f m2, %.1f cm a pixel;' % (len(walls), m.sum(), 100 / k), ', '.join('%s %.3f' % (n, sum(t[n] * a for t, a in zip(total, m)) / m.sum()) for n in ('soot', 'runs', 'lost', 'tone', 'open')))


if __name__ == '__main__':
    main()
