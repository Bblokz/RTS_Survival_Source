"""Simulation and texture writing of the Warsaw living city (copy of ParisMap/living2/vat.py). numpy only; metres, seconds, +X out of the wall, +Z up.

Cloth, sheet metal and cable are simulated (position based dynamics) under a wind that repeats exactly after LOOP seconds. The last
second of the loop is blended into the second before its start, so the clip has no seam. Offsets go to the game as a vertex animation
texture: one column per vertex, one row per frame (row 0 = second 0), RGB = offset from the mesh in cm (Unreal axes: Y mirrored).
"""
import math
import struct
import zlib

import numpy as np

FPS = 20


class Wind:
    """dir * (base + gusts) + small eddies; every part has a whole number of periods in the loop."""
    def __init__(self, loop, direction, base, gusts, eddy=1.5, seed=1, kicks=(), kick_width=0.35):
        rng = np.random.default_rng(seed)
        self.L, self.d, self.base, self.gusts, self.kicks, self.kw = loop, np.array(direction, float) / np.linalg.norm(direction), base, gusts, kicks, kick_width
        n = 7
        self.k = rng.normal(0, 0.9, (n, 3))
        self.n = rng.integers(6, 40, n)
        self.p = rng.uniform(0, 6.28, n)
        self.a = rng.normal(0, 1, (n, 3)) * eddy / math.sqrt(n)

    def speed(self, t):
        u = 2 * math.pi * t / self.L
        s = self.base + sum(a * math.sin(n * u + p) for n, a, p in self.gusts)
        for at, amount in self.kicks:                       # a gust that ends in a slap at second `at`
            q = (t - at + self.L / 2) % self.L - self.L / 2
            s += amount * math.exp(-((q + 1.1 * self.kw) / self.kw) ** 2)
        return s

    def at(self, t, x):
        u = 2 * math.pi * t / self.L
        return self.d * self.speed(t) + (np.sin(self.n * u - x @ self.k.T + self.p)[:, :, None] * self.a[None]).sum(1)


class Body:
    """Particles, distance constraints (coloured, so each colour is solved at once) and triangles that catch the wind."""
    def __init__(self, x, edges, tris, mass=0.25, pinned=()):
        self.x = np.array(x, float)
        self.v = np.zeros_like(self.x)
        self.w = np.full(len(self.x), 1.0 / mass)
        self.w[list(pinned)] = 0.0
        self.home = self.x.copy()
        self.tris = np.array(tris, int).reshape(-1, 3)
        self.groups = []                                    # (i, j, rest, stiffness, one_way)
        colour_of = []
        used = [set() for _ in range(len(self.x))]
        for i, j, rest, k, one in edges:
            c = 0
            while c in used[i] or c in used[j]:
                c += 1
            used[i].add(c); used[j].add(c)
            while len(colour_of) <= c:
                colour_of.append([])
            colour_of[c].append((i, j, rest, k, one))
        for g in colour_of:
            a = np.array(g, float)
            self.groups.append((a[:, 0].astype(int), a[:, 1].astype(int), a[:, 2], a[:, 3], a[:, 4] > 0))

    def step(self, dt, wind, t, planes=(), iterations=8, drag=1.0, damp=0.4, gravity=-9.81, friction=0.5):
        f = np.zeros_like(self.x)
        if len(self.tris):
            a, b, c = (self.x[self.tris[:, k]] for k in range(3))
            n = np.cross(b - a, c - a)
            area = np.linalg.norm(n, axis=1) + 1e-9
            n /= area[:, None]
            m = self.tris[:, 0]
            rel = wind.at(t, (a + b + c) / 3) - (self.v[self.tris]).mean(1)
            push = (0.6 * drag * area / 2 * np.linalg.norm(rel, axis=1) * (rel * n).sum(1))[:, None] * n / 3
            for k in range(3):
                np.add.at(f, self.tris[:, k], push)
        self.v += dt * (f * self.w[:, None] + np.array([0, 0, gravity]) * (self.w > 0)[:, None])
        self.v *= math.exp(-damp * dt)
        fast = np.linalg.norm(self.v, axis=1); over = fast > 22.0
        self.v[over] *= (22.0 / fast[over])[:, None]
        p = self.x + dt * self.v
        hit = 0.0
        for _ in range(iterations):
            for i, j, rest, k, one in self.groups:
                d = p[j] - p[i]
                L = np.linalg.norm(d, axis=1) + 1e-9
                w = self.w[i] + self.w[j]
                s = np.where(w > 0, k * (L - rest) / np.maximum(w, 1e-9) / L, 0.0)
                s = np.where(one & (L < rest), 0.0, s)
                p[i] += (self.w[i] * s)[:, None] * d
                p[j] -= (self.w[j] * s)[:, None] * d
            for axis, sign, level, mask in planes:          # keep sign * p[axis] above level
                under = (sign * p[:, axis] < level) & (self.w > 0)
                if mask is not None:
                    under &= mask(p)
                if under.any():
                    hit = max(hit, float(np.clip(-sign * self.v[under, axis], 0, None).sum()) / len(self.x))
                    p[under, axis] = sign * level
                    o = [q for q in range(3) if q != axis]
                    p[np.ix_(under, o)] += friction * (self.x[np.ix_(under, o)] - p[np.ix_(under, o)]) * 0.4
        self.v = (p - self.x) / dt
        self.x = p
        return hit


def grid(rows, cols, point, size, stretch=0.9, shear=0.35, bend=0.10):
    """point(r, c) with r (down) and c 0..1 -> metres at the start. size = (length down, width) of the flat cloth."""
    x = [point(r / rows, c / cols) for r in range(rows + 1) for c in range(cols + 1)]
    at = lambda r, c: r * (cols + 1) + c
    dr, dc = size[0] / rows, size[1] / cols
    e = []
    for r in range(rows + 1):
        for c in range(cols + 1):
            for a, b, rest, k in ((1, 0, dr, stretch), (0, 1, dc, stretch), (1, 1, math.hypot(dr, dc), shear), (1, -1, math.hypot(dr, dc), shear),
                                  (2, 0, 2 * dr, bend), (0, 2, 2 * dc, bend)):
                if r + a <= rows and 0 <= c + b <= cols and k > 0:
                    e.append((at(r, c), at(r + a, c + b), rest, k, 0))
    t = []
    for r in range(rows):
        for c in range(cols):
            q = (at(r, c), at(r, c + 1), at(r + 1, c + 1), at(r + 1, c))
            t += [(q[0], q[1], q[2]), (q[0], q[2], q[3])] if (r + c) % 2 else [(q[0], q[1], q[3]), (q[1], q[2], q[3])]
    return x, e, t, at


def run(body, wind, loop, planes=(), substeps=12, warm=8.0, blend=1.2, hook=None, **kw):
    """-> frames (loop * FPS, n, 3) and the hit strength of every frame. hook(body, t) runs before each step."""
    dt = 1.0 / FPS / substeps
    pre, count, k = int(warm * FPS), int(round(loop * FPS)), int(blend * FPS)
    out, hits = [], []
    for f in range(pre + count):
        t = (f - pre) / FPS
        out.append(body.x.copy())
        h = 0.0
        for s in range(substeps):
            if hook:
                hook(body, t + s * dt)
            h = max(h, body.step(dt, wind, t + s * dt, planes, **kw))
        hits.append(h)
    out, hits = np.array(out), np.array(hits)
    clip, before = out[pre:].copy(), out[pre - k:pre]
    s = (np.arange(1, k + 1) / (k + 1)); s = (s * s * (3 - 2 * s))[:, None, None]
    clip[-k:] = clip[-k:] * (1 - s) + before * s
    return clip, hits[pre:]


def normals(frames, tris):
    n = np.zeros_like(frames)
    a, b, c = (frames[:, tris[:, k]] for k in range(3))
    f = np.cross(b - a, c - a)
    for k in range(3):
        for q in range(len(tris)):
            n[:, tris[q, k]] += f[:, q]
    return n / (np.linalg.norm(n, axis=2, keepdims=True) + 1e-9)


def write_exr(path, rgb):
    """Half float, no compression. rgb: (h, w, 3), first row on top."""
    h, w, _ = rgb.shape
    def attr(name, kind, data): return name.encode() + b"\0" + kind.encode() + b"\0" + struct.pack("<i", len(data)) + data
    ch = b"".join(c + b"\0" + struct.pack("<iBBBBii", 1, 0, 0, 0, 0, 1, 1) for c in (b"B", b"G", b"R")) + b"\0"
    box = struct.pack("<4i", 0, 0, w - 1, h - 1)
    head = struct.pack("<ii", 20000630, 2) + attr("channels", "chlist", ch) + attr("compression", "compression", b"\0") + attr("dataWindow", "box2i", box) + \
        attr("displayWindow", "box2i", box) + attr("lineOrder", "lineOrder", b"\0") + attr("pixelAspectRatio", "float", struct.pack("<f", 1)) + \
        attr("screenWindowCenter", "v2f", struct.pack("<ff", 0, 0)) + attr("screenWindowWidth", "float", struct.pack("<f", 1)) + b"\0"
    row = 8 + 6 * w
    start = len(head) + 8 * h
    data = rgb.astype("<f2")
    with open(path, "wb") as f:
        f.write(head + struct.pack("<%dQ" % h, *[start + row * y for y in range(h)]))
        for y in range(h):
            f.write(struct.pack("<ii", y, 6 * w) + data[y, :, 2].tobytes() + data[y, :, 1].tobytes() + data[y, :, 0].tobytes())


def write_png(path, rgb8):
    h, w, _ = rgb8.shape
    raw = b"".join(b"\0" + rgb8[y].tobytes() for y in range(h))
    def chunk(t, d): return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))
