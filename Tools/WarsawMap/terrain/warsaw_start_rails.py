"""The tram line on the start square as one real mesh, SM_WAR_StartRails: flat in the setts where the base is built, torn out and bent up at the western edge, loose
sleepers and setts round the tears. No collision. Nothing is higher than 30 cm inside the building area (60 m) or on a tested vehicle way.
Called by warsaw_dress_gen.py after the heights are final; writes <gen>/start/meshes. Import: run_start.sh <gen folder>."""
import json
import math
import os
import shutil

import numpy as np
from scipy import ndimage

import warsaw_terrain_gen as tg

CURVE = [(3000, -8000), (2100, -6700), (1300, -4900), (950, -3000), (1700, -1300), (2500, 200), (2350, 1500), (1300, 2300)]
PARTS = [(0.0, 2050.0, 0.0, 140.0, 60.0), (2560.0, 5000.0, 24.0, 18.0, 75.0), (5500.0, 7200.0, 16.0, 14.0, 40.0), (7550.0, 11300.0, 12.0, 22.0, 45.0)]      # from, to; how high the two torn ends stand; how far they are pushed aside
TEARS = [(2300.0, 420.0, 16, 230), (5250.0, 260.0, 5, 110), (7370.0, 180.0, 3, 70), (11300.0, 300.0, 5, 80)]             # middle, spread, loose sleepers, loose setts
BEND = 850.0


def curve(hq):
    line = np.array(CURVE, float)
    for _ in range(4):
        line = np.vstack([line[:1], np.stack([0.75 * line[:-1] + 0.25 * line[1:], 0.25 * line[:-1] + 0.75 * line[1:]], 1).reshape(-1, 2), line[-1:]])
    return line + np.asarray(hq, float)


def build(dress, resample):
    g, rng = dress.g, np.random.default_rng(66)
    hq = np.array(g.feature("hq").points[0], float)
    pts = np.array([p for p, _ in resample(curve(hq), 40.0)])
    s = np.r_[0.0, np.cumsum(np.hypot(*np.diff(pts, axis=0).T))]
    tan = np.gradient(pts, axis=0)
    tan /= np.linalg.norm(tan, axis=1)[:, None]

    def heights(x, y):
        return ndimage.map_coordinates(g.Z.astype(float), [(tg.SIZE_X / 2.0 - np.atleast_1d(x)) / 100.0, (np.atleast_1d(y) + tg.SIZE_Y / 2.0) / 100.0], order=1)
    ground = lambda p: float(heights(p[0], p[1])[0])
    v, uv, f, m = [], [], [], []

    def quad(corners, slot):
        a = len(v)
        v.extend(corners)
        uv.extend([(0, 0), (1, 0), (1, 1), (0, 1)])
        f.extend([(a, a + 1, a + 2), (a, a + 2, a + 3)])
        m.extend([slot, slot])

    def solid(ring0, ring1, slot):
        """A bar between two rings of four corners. Winding is set per face from the middle, so all faces look outward (left-handed: clockwise from outside)."""
        middle = (np.mean(ring0, axis=0) + np.mean(ring1, axis=0)) / 2.0
        faces = [[ring0[k], ring0[(k + 1) % 4], ring1[(k + 1) % 4], ring1[k]] for k in range(4)] + [list(ring0), list(ring1)]
        for c in faces:
            c = np.array(c)
            out = np.cross(c[1] - c[0], c[2] - c[0]) @ (c.mean(axis=0) - middle)
            quad(list(c if out > 0 else c[::-1]), slot)

    def box(c, yaw, pitch, roll, half, slot):
        cy, sy, cp, sp, cr, sr = (fn(q) for q in (yaw, pitch, roll) for fn in (math.cos, math.sin))
        a = np.array([cp * cy, cp * sy, sp]) * half[0]
        b0, n0 = np.array([-sy, cy, 0.0]), np.array([-sp * cy, -sp * sy, cp])
        b, n = (b0 * cr + n0 * sr) * half[1], (n0 * cr - b0 * sr) * half[2]
        ring = [b + n, -b + n, -b - n, b - n]
        c = np.asarray(c, float)
        solid([c - a + q for q in ring], [c + a + q for q in ring], slot)

    def at(d):
        k = int(np.clip(np.searchsorted(s, d), 1, len(s) - 1))
        w = float(np.clip((d - s[k - 1]) / max(s[k] - s[k - 1], 1e-6), 0.0, 1.0))
        return pts[k - 1] * (1.0 - w) + pts[k] * w, tan[k]
    sleepers = 0
    for s0, s1, up0, up1, aside in PARTS:
        s1 = min(s1, float(s[-1]) - 10.0)
        if s1 - s0 < 300.0:
            continue
        lift = lambda d: up0 * max(0.0, 1.0 - (d - s0) / BEND) ** 2 + up1 * max(0.0, 1.0 - (s1 - d) / BEND) ** 2
        push0, push1 = aside * (0.0 if up0 == 0.0 else float(rng.choice([-1.0, 1.0]))), aside * float(rng.choice([-1.0, 1.0]))
        push = lambda d: push0 * max(0.0, 1.0 - (d - s0) / BEND) ** 2 + push1 * max(0.0, 1.0 - (s1 - d) / BEND) ** 2
        for side in (-1.0, 1.0):                                                # two rails; one of the torn ends stands higher and both spread
            rings, high = [], 1.0 if side > 0 else 0.60
            for d in np.arange(s0 + (0.0 if side > 0 else 110.0), s1 - (0.0 if side < 0 else 90.0), 45.0):
                p, t = at(d)
                n = np.array([-t[1], t[0]])
                q = p + n * (side * (72.0 + 0.25 * lift(d)) + push(d) * high)
                z = ground(q) + 5.0 + lift(d) * high
                a, low = np.array([n[0], n[1], 0.0]) * 4.5, np.array([0.0, 0.0, 15.0])
                c = np.array([q[0], q[1], z])
                rings.append([c - a, c + a, c + a - low, c - a - low])
            for r0, r1 in zip(rings[:-1], rings[1:]):
                solid(r0, r1, 0)
        for d in np.arange(s0 + 35.0, s1 - 20.0, 78.0):
            near = min(d - s0 if up0 > 10.0 else 1e9, s1 - d if up1 > 10.0 else 1e9)
            if rng.random() > (0.90 if near < BEND * 1.2 else 0.30):            # further in the setts still cover them
                continue
            p, t = at(d)
            p, up, loose = p + np.array([-t[1], t[0]]) * push(d) * 0.8, lift(d) * 0.75, near < BEND
            box((p[0], p[1], ground(p) - 4.0 + up), math.atan2(t[1], t[0]) + math.pi / 2.0 + math.radians(rng.normal(0.0, 8.0 if loose else 2.0)), 0.0,
                math.radians(rng.normal(0.0, 7.0 if loose else 1.0)), (float(rng.uniform(112, 128)), 12.5, 7.5), 1)
            sleepers += 1
    for middle, wide, loose, stones in TEARS:
        for _ in range(loose):
            p = at(middle + rng.normal(0.0, wide))[0] + rng.normal(0.0, 170.0, 2)
            box((p[0], p[1], ground(p) + 5.0), rng.uniform(0, 6.28), rng.normal(0.0, 0.08), rng.normal(0.0, 0.12), (float(rng.uniform(60, 125)), 12.5, 7.5), 1)
        for _ in range(stones):
            p = at(middle + rng.normal(0.0, wide))[0] + rng.normal(0.0, 190.0, 2)
            box((p[0], p[1], ground(p) + float(rng.uniform(0.0, 7.0))), rng.uniform(0, 6.28), rng.normal(0.0, 0.35), rng.normal(0.0, 0.35), (9.5, 7.0, 7.0), 3)            # not 2: the FBX script moves slot 2 into slot 1
    v = np.array(v)
    up = v[:, 2] - heights(v[:, 0], v[:, 1])
    ways = np.full(tg.SHAPE, 1e9)
    with open(os.path.join(tg.OUT, "nav_ways.json")) as handle:
        for route in json.load(handle)["routes"].values():
            for cls, e in route.items():
                if e and cls != "infantry":
                    ways = np.minimum(ways, g.dist_line(np.array(e["way"], float)[:, :2]))
    high = v[up > 30.0]
    inside = float(up[np.hypot(v[:, 0] - hq[0], v[:, 1] - hq[1]) < 6000.0].max())
    lane = min(float(g.at(ways, *p[:2])) for p in high) / 100.0 if len(high) else -1.0
    if inside > 34.0 or 0.0 <= lane < 5.0:
        raise RuntimeError("start rails: %.0f cm high inside the building area, high parts %.1f m from a tested way" % (inside, lane))
    pivot = np.array([hq[0], hq[1], round(ground(hq))])
    out = os.path.join(tg.OUT, "start")
    shutil.rmtree(out + "/meshes", ignore_errors=True)
    os.makedirs(out + "/meshes")
    np.savez_compressed(out + "/meshes/SM_WAR_StartRails.npz", v=(v - pivot).astype(np.float32), uv=np.array(uv, np.float32), f=np.array(f, np.int32), m=np.array(m, np.int32),
                        slots=np.array(["MI_WAR_OldRail", "MI_WAR_OldSleeper", "MI_WAR_LooseSett", "MI_WAR_LooseSett"]))
    with open(out + "/start.json", "w") as handle:
        json.dump({"at": pivot.tolist()}, handle)
    return "start rails: %d triangles, %d sleepers in line, inside the building area at most %.0f cm high, high parts %.0f m from the nearest tested vehicle way" % (len(f), sleepers, inside, lane)
