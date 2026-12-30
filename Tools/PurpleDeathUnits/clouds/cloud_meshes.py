"""The meshes of the three clouds: a few hundred small bodies each, four detail levels, nearer level = more and finer bodies. Plain python (numpy).
    python cloud_meshes.py          -> Saved/PurpleFaction/units/clouds/<Unit>.json, read by import_clouds.py and cloud_preview.py
cm, +X forward, +Z up, Unreal's axes (y already mirrored). Every corner carries its body: see cloud_shader.py."""
import json
import os

import numpy as np

OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/clouds/"
os.makedirs(OUT, exist_ok=True)
unit = lambda v: v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)
GOLD = np.pi * (3 - 5 ** .5)


def ico(level):
    """Points and outward triangles of a ball made of 20, 80 or 320 triangles."""
    phi = (1 + 5 ** .5) / 2
    p = unit(np.array([(a, b * phi, 0) for b in (1, -1) for a in (-1, 1)] + [(0, a, b * phi) for b in (1, -1) for a in (-1, 1)] + [(b * phi, 0, a) for b in (1, -1) for a in (-1, 1)], float))
    near = min(np.linalg.norm(p[0] - q) for q in p[1:]) * 1.01
    t = [(i, j, k) for i in range(12) for j in range(i) for k in range(j) if max(np.linalg.norm(p[i] - p[j]), np.linalg.norm(p[j] - p[k]), np.linalg.norm(p[i] - p[k])) < near]
    for _ in range(level):
        points, new, index = list(p), [], {}

        def mid(a, b):
            key = (min(a, b), max(a, b))
            if key not in index:
                index[key] = len(points)
                points.append(unit(points[a] + points[b]))
            return index[key]
        for a, b, c in t:
            x, y, z = mid(a, b), mid(b, c), mid(c, a)
            new += [(a, x, z), (b, y, x), (c, z, y), (x, y, z)]
        p, t = np.array(points), new
    t = np.array(t)
    wrong = np.einsum("ij,ij->i", np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]), p[t].sum(1)) < 0
    t[wrong] = t[wrong][:, ::-1]
    return p, t


ICO = [ico(k) for k in range(3)]


def around(n):
    """n directions spread evenly over the ball."""
    k = np.arange(n) + .5
    z = 1 - 2 * k / n
    return np.stack([np.sqrt(1 - z * z) * np.cos(GOLD * k), np.sqrt(1 - z * z) * np.sin(GOLD * k), z], 1)


class Part:
    def __init__(self):
        self.p, self.n, self.uv, self.c, self.t, self.count = [], [], [], [], [], 0

    def add(self, p, n, uv, c, t):
        p = np.asarray(p, float)
        self.p.append(p), self.n.append(np.broadcast_to(n, p.shape)), self.uv.append(np.broadcast_to(uv, (len(p), 2))), self.c.append(np.broadcast_to(c, (len(p), 3))), self.t.append(np.asarray(t) + self.count)
        self.count += len(p)
        return self

    def ball(self, r, level, paint, stretch=(1, 1, 1)):
        p, t = ICO[level]
        return self.add(p * r * np.array(stretch), unit(p / np.array(stretch)), np.stack([np.arctan2(p[:, 1], p[:, 0]) / (2 * np.pi), p[:, 2] * .5 + .5], 1), paint, t)

    def tube(self, path, radii, sides, paint, ends=(None, None), along=None, turn=0.0, caps=True):
        """Pipe along points; radius 0 at an end makes a point. ends: tip value of the paint at both ends (else as given)."""
        path, m = np.asarray(path, float), len(path)
        radii = np.broadcast_to(np.asarray(radii, float), (m,))
        way = unit(np.gradient(path, axis=0))
        side = unit(np.cross(way[0], (0, 0, 1) if abs(way[0][2]) < .8 else (1, 0, 0)))
        rows, normals, uvs, paints = [], [], [], []
        far = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))])
        far = far if along is None else np.asarray(along, float)
        for k in range(m):
            side = unit(side - way[k] * side.dot(way[k]))
            up = np.cross(way[k], side)
            a = np.arange(sides + 1) / sides * 2 * np.pi + turn
            ring = np.outer(np.cos(a), side) + np.outer(np.sin(a), up)
            rows.append(path[k] + ring * radii[k]), normals.append(ring), uvs.append(np.stack([np.full(sides + 1, far[k]), np.arange(sides + 1) / sides], 1))
            c = np.array(paint, float)
            if ends[0] is not None:
                c[2] = ends[0] + (ends[1] - ends[0]) * k / (m - 1)
            paints.append(np.broadcast_to(c, (sides + 1, 3)))
        t = []
        for k in range(m - 1):
            for s in range(sides):
                a, b, c, d = k * (sides + 1) + s, k * (sides + 1) + s + 1, (k + 1) * (sides + 1) + s + 1, (k + 1) * (sides + 1) + s
                if radii[k] > 1e-6:
                    t.append((a, b, d if radii[k + 1] <= 1e-6 else c))
                if radii[k + 1] > 1e-6:
                    t.append((a, c, d))
        count = m * (sides + 1)
        if caps:
            for k, sign in ((0, -1), (m - 1, 1)):
                if radii[k] > 1e-6:
                    rows.append(path[k][None] + sign * way[k] * radii[k] * .55), normals.append(sign * way[k][None]), uvs.append(np.array([[far[k], .5]])), paints.append(paints[k][:1])
                    ring = [k * (sides + 1) + s for s in range(sides + 1)]
                    t += [(ring[s + 1], ring[s], count) if sign < 0 else (ring[s], ring[s + 1], count) for s in range(sides)]
                    count += 1
        return self.add(np.concatenate(rows), np.concatenate(normals), np.concatenate(uvs), np.concatenate(paints), t)

    def spikes(self, r, count, long, thick, sides=3, club=0.0, paint=(1, 0, 0), jitter=.25, rng=None, lift=0.0):
        """Points or little clubs all over a ball."""
        for d in around(count):
            d = unit(d + rng.normal(0, jitter / np.sqrt(count) * 2, 3))
            size = long * rng.uniform(.8, 1.2)
            if club:
                self.tube([d * r * .92, d * (r + size * .7)], [thick, thick * .7], sides, paint, (0, .5), caps=False)
                p, t = ICO[0] if club > thick * 3 else OCTA
                self.add(p * club + d * (r + size * .85), p, (0, 0), (1, 0, 1), t)
            else:
                self.tube([d * r * .9, d * (r + size)], [thick, 0], sides, paint, (.15, 1), caps=False)
        return self


OCTA = (np.array([(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)], float), np.array([(0, 2, 4), (2, 1, 4), (1, 3, 4), (3, 0, 4), (2, 0, 5), (1, 2, 5), (3, 1, 5), (0, 3, 5)]))


class Cloud:
    def __init__(self):
        self.rows, self.count, self.t, self.s, self.bodies = [], 0, [], [], 0

    def put(self, part, place, order, chance, kind, tint, slot=0):
        p, n, uv, c = (np.concatenate(k).astype(float) for k in (part.p, part.n, part.uv, part.c))
        m = len(p)
        self.rows.append(np.concatenate([p + place, unit(n), uv, np.broadcast_to((*place, order, kind, chance), (m, 6)), c, np.full((m, 1), tint)], 1))
        self.t.append(np.concatenate(part.t) + self.count), self.s.append(np.full(sum(len(k) for k in part.t), slot))
        self.count += m
        self.bodies += 1

    def level(self):
        q, t, s = np.concatenate(self.rows), np.concatenate(self.t), np.concatenate(self.s)
        area = np.linalg.norm(np.cross(q[t[:, 1], :3] - q[t[:, 0], :3], q[t[:, 2], :3] - q[t[:, 0], :3]), axis=1)
        t, s = t[area > 1e-5], s[area > 1e-5]
        q = q * np.array([1, -1, 1, 1, -1, 1] + [1] * 2 + [1, -1] + [1] * 8)                # Unreal's y
        r = lambda a, k: np.round(a, k).tolist()
        return dict(p=r(q[:, :3], 3), n=r(q[:, 3:6], 4), uv=r(q[:, 6:8], 4), uv1=r(q[:, 8:10], 4), uv2=r(q[:, 10:12], 5), uv3=r(q[:, 12:14], 6), c=r(q[:, 14:18], 4), t=t.tolist(), s=s.tolist())


def spread(n, r0, r1, z0, z1, rng, power=.62):
    """Places in a low heap: more of them near the middle, lower towards the side. Never the axis itself, because a path needs a radius."""
    a, u = rng.uniform(0, 2 * np.pi, n), rng.uniform(0, 1, n)
    r = r0 + (r1 - r0) * u ** power
    z = z0 + (z1 - z0) * rng.uniform(0, 1, n) ** 1.1 * (1 - .55 * (r / r1) ** 2)
    return np.stack([r * np.cos(a), r * np.sin(a), z], 1)


def even(n, rng, low=0.0, high=1.0):
    """Orders spread evenly, so a kind of body dies all the time and not all at once."""
    return (low + (high - low) * (rng.permutation(n) + rng.uniform(.2, .8, n)) / n).clip(.002, .998)


def corona(r, level, rng, red):
    """Spike virus: glass ball with a crown of clubs."""
    part, paint = Part(), (0, red, 0)
    if level == 0:
        return part.ball(r, 2 if r > 27 else 1, paint).spikes(r, 20 if r > 27 else 14, r * .42, r * .055, 3, r * .15, rng=rng)
    if level == 1:
        return part.ball(r, 1, paint).spikes(r, 12, r * .44, r * .07, 3, r * .17, rng=rng)
    if level == 2:
        return part.ball(r, 0, paint).spikes(r, 9, r * .50, r * .16, 3, rng=rng)
    return part.ball(r * 1.1, 0, paint).spikes(r, 5, r * .5, r * .22, 3, rng=rng)


def filo(long, thick, rings, sides, rng, red, hook=True):
    """Ebola type: a tail that swims behind its head; the head is bent back like a shepherd's crook. Local x = way along the path, all of it 0 or behind."""
    s = np.linspace(0, 1, rings)
    path = np.stack([-s * long, thick * .5 * np.sin(s * 9 + rng.uniform(0, 6)), np.zeros(rings)], 1)
    if hook:
        bend = np.clip(1 - s / .30, 0, 1)
        angle, r = bend * 4.4, long * .085
        path[:, 0] = np.where(bend > 0, -.30 * long + np.sin(angle) * r, path[:, 0])
        path[:, 2] = np.where(bend > 0, (1 - np.cos(angle)) * r, 0)
        path[:, 0] -= path[:, 0].max()
    width = thick * (.55 + .45 * np.sin(np.pi * np.clip(s * .9 + .1, 0, 1)) ** .6)
    width[-1] = 0
    return Part().tube(path, width, sides, (0, red, .6), along=s * long * .06)


def purple(level):
    rng, c = np.random.default_rng(11), Cloud()
    big, mid, small, long, short = ((13, 60, 260, 16, 34), (13, 54, 190, 15, 20), (12, 38, 70, 11, 0), (10, 20, 0, 8, 0))[level]
    for k, (place, order) in enumerate(zip(spread(13, 45, 310, 80, 250, np.random.default_rng(3), .8), even(13, np.random.default_rng(4), .15, 1))):
        if k < big:
            r = (44, 27, 37, 24, 33, 25, 40, 22, 30, 23, 35, 21, 29)[k]
            c.put(corona(r, level, np.random.default_rng(100 + k), 1.0 if k % 3 == 0 else 0), place, order, (k * .618 + .1) % 1, 0, (k * .37) % 1)
    places, orders, chances = spread(60, 40, 370, 30, 270, np.random.default_rng(5)), even(60, np.random.default_rng(6)), np.random.default_rng(7).uniform(0, 1, 60)
    for k in range(mid):
        r = 10.5 + 7.5 * chances[k]
        part, q = Part(), np.random.default_rng(200 + k)
        part.ball(r, 1 if level == 0 else 0, (0, float(k % 7 == 0), 0)).spikes(r, (10, 8, 5, 4)[level], r * .55, r * (.13, .15, .24, .28)[level], 3, rng=q)
        c.put(part, places[k], orders[k], chances[k], 0, q.uniform())
    places, orders, chances = spread(260, 20, 430, 15, 290, np.random.default_rng(8), .56), even(260, np.random.default_rng(9)), np.random.default_rng(10).uniform(0, 1, 260)
    for k in range(small):
        r, q = (4.8 + 3.8 * chances[k]) * (1, 1.12, 1.5, 1)[level], np.random.default_rng(400 + k)
        part = Part().add(OCTA[0] * r, OCTA[0], (0, 0), (0, 0, 0), OCTA[1])
        c.put(part.spikes(r * .7, (5, 3, 3, 3)[level], r * 1.1, r * .32, 3, rng=q), places[k], orders[k], chances[k], 0, q.uniform())
    places, orders = spread(16, 125, 370, 50, 220, np.random.default_rng(12), .8), even(16, np.random.default_rng(13), .1, 1)
    for k in range(long):
        q = np.random.default_rng(600 + k)
        c.put(filo(140 + 110 * ((k * .618) % 1), 10 + 6 * ((k * .37) % 1), (22, 15, 10, 7)[level], (6, 5, 4, 3)[level], q, float(k % 4 == 0)), places[k], orders[k], (k * .618 + .37) % 1, 1, q.uniform())
    places, orders, chances = spread(34, 120, 410, 25, 260, np.random.default_rng(14)), even(34, np.random.default_rng(15)), np.random.default_rng(16).uniform(0, 1, 34)
    for k in range(short):
        q = np.random.default_rng(700 + k)
        c.put(filo(52 + 30 * chances[k], 5.5, (9, 7)[level], (4, 3)[level], q, 0.0), places[k], orders[k], chances[k], 1, q.uniform())
    return c


def corkscrew(long, wide, thick, turns, rings, sides, start, phase, red=1.0, solid=0.0):
    s = np.linspace(0, 1, rings)
    a = s * turns * 2 * np.pi + phase
    taper = np.minimum(1, 4.5 * np.minimum(s, 1 - s) + .30)
    path = np.stack([-start - s * long, wide * np.cos(a) * taper, wide * np.sin(a) * taper], 1)
    return Part().tube(path, thick * taper ** .7, sides, (solid, red, 0), along=s * long * 1.25)


def rust(level):
    c = Cloud()
    chains = ((205, 95), (330, 60), (280, 165), (130, 215), (360, 130), (240, 40), (130, 70), (175, 140), (305, 230), (125, 150), (390, 90), (255, 120))[:(12, 12, 10, 8)[level]]
    order = iter(even(130, np.random.default_rng(21), .05, 1))
    for k, (r, z) in enumerate(chains):
        a, chance, q = k * 2.4 + .4, (k * .618 + .22) % 1, np.random.default_rng(800 + k)
        place = np.array([r * np.cos(a), r * np.sin(a), z])
        cells, at = 6 + k % 4, 0.0
        for j in range(cells):
            size = (.72 + .5 * np.sin(np.pi * (j + .7) / (cells + .4))) * (1.45 if k % 3 == 0 else 1.08)      # thick in the middle, thin at both ends
            long = 56 * size
            part = corkscrew(long, 9 * size, 8.6 * size * (1, 1, 1.08, 1.25)[level], 1.35, (12, 8, 6, 4)[level], (6, 5, 4, 3)[level], at, j * 1.9)
            c.put(part, place, next(order), chance, 2, q.uniform())
            if level < 2 and (j in (0, cells - 1) or (level == 0 and j % 3 == 1)):                          # a thin whip at the ends and here and there on the side
                s = np.linspace(0, 1, (12, 7)[level])
                tail = np.stack([-(at + long if j else -34) - s * 36 * (1 if j else 1), 7 * np.cos(s * 14) * (1 - .6 * s), 7 * np.sin(s * 14) * (1 - .6 * s)], 1)
                c.put(Part().tube(tail, 1.5 * (1 - .7 * s), 3, (0, 0, 0), along=s * 30, caps=False), place, .9, chance, 2, .3)
            at += long * .93
    n = (110, 80, 40, 16)[level]
    places, orders, chances = spread(110, 60, 420, 20, 280, np.random.default_rng(22)), even(110, np.random.default_rng(23)), np.random.default_rng(24).uniform(0, 1, 110)
    for k in range(n):
        size = (.45 + .35 * chances[k]) * (1, 1.1, 1.3, 1.6)[level]
        c.put(corkscrew(50 * size, 8.5 * size, 7.4 * size, 1.3, (7, 5, 4, 4)[level], (4, 3, 3, 3)[level], 0, k), places[k], orders[k], chances[k], 1, (k * .618) % 1)
    n = (46, 30, 12, 0)[level]                                                                                # flakes of rust from what it has eaten
    places, orders, chances = spread(46, 60, 400, 15, 260, np.random.default_rng(25)), even(46, np.random.default_rng(26)), np.random.default_rng(27).uniform(0, 1, 46)
    for k in range(n):
        q = np.random.default_rng(900 + k)
        w, d, h = q.uniform(5, 11) * (1, 1.1, 1.4)[level], q.uniform(3.5, 8), .7
        corner = np.array([(-w, -d * .6), (w * .7, -d), (w, d * .5), (-w * .3, d)])
        part = Part()
        for z, way in ((h, 1), (-h, -1)):
            part.add(np.c_[corner, np.full(4, z)], (0, 0, way), np.c_[corner[:, 0] + 20, corner[:, 1] * .02], (1, 0, q.uniform(.2, 1)), [(0, 1, 2), (0, 2, 3)] if way > 0 else [(0, 2, 1), (0, 3, 2)])
        c.put(part, places[k], orders[k], chances[k], 0, q.uniform())
    return c


def lattice(r, level, sides, thick):
    """Basket of six-sided holes: the lines between the middles of the triangles of a ball."""
    p, t = ICO[level]
    middle, edges = unit(p[t].mean(1)), {}
    for i, f in enumerate(t):
        for a, b in ((0, 1), (1, 2), (2, 0)):
            edges.setdefault(tuple(sorted((f[a], f[b]))), []).append(i)
    part = Part()
    for a, b in edges.values():
        part.tube([middle[a] * r, middle[b] * r], [thick, thick], sides, (1, 0, .35), caps=False)
    return part


def radiolarian(r, level, fine, spines, rng, red):
    """Glass ball inside a bony basket with long needles. fine: 2 = holes of a football, 1 = twelve big holes, 0 = only a ball with needles."""
    part = lattice(r, fine - 1, 3, r * (.055 if fine == 2 else .085)) if fine else Part()
    part.ball(r * (.78 if fine else .8), 1 if r > 40 else 0, (0, red, 0))
    for d in around(spines):
        d, long = unit(d + rng.normal(0, .12, 3)), r * rng.uniform(.75, 1.25)
        side = unit(np.cross(d, (0.3, .2, 1)))
        path = [d * r * .9, d * (r + long * .5), d * (r + long) + side * long * .16]
        part.tube(path if r > 20 and level < 2 else [path[0], path[2]], [r * .085, r * .05, 0] if r > 20 and level < 2 else [r * .11, 0], 4 if r > 40 and level == 0 else 3, (1, 0, 0), (.3, 1), caps=False)
    return part


def fog(level):
    c = Cloud()
    big = [(0, 0, 215, 92)] + [(520 * np.cos(a), 520 * np.sin(a), z, r) for a, z, r in ((.5, 165, 56), (2.7, 190, 50), (4.6, 150, 60))]
    for k, (x, y, z, r) in enumerate(big):
        fine = 2 if level == 0 or (level == 1 and k == 0) else 1 if level < 3 else 0
        c.put(radiolarian(r, level, fine, (16, 14, 12, 9)[level] if k == 0 else (13, 12, 9, 7)[level], np.random.default_rng(50 + k), 1.0 if k in (0, 2) else 0.0), (x + 25, y, z), (.97, .55, .3, .75)[k], (k * .618 + .3) % 1, 0, (k * .37 + .2) % 1)
    places, orders, chances = spread(11, 200, 960, 110, 260, np.random.default_rng(31), .7), even(11, np.random.default_rng(32)), np.random.default_rng(33).uniform(0, 1, 11)
    for k in range((11, 11, 9, 7)[level]):
        c.put(radiolarian(30 + 17 * chances[k], level, 1 if level < 2 else 0, (10, 9, 7, 6)[level], np.random.default_rng(60 + k), float(k % 4 == 0)), places[k], orders[k], chances[k], 0, (k * .37) % 1)
    places, orders, chances = spread(60, 120, 1080, 60, 290, np.random.default_rng(34), .6), even(60, np.random.default_rng(35)), np.random.default_rng(36).uniform(0, 1, 60)
    for k in range((60, 44, 24, 8)[level]):
        c.put(radiolarian((11 + 9 * chances[k]) * (1, 1.1, 1.35, 1.7)[level], level, 0, (8, 6, 5, 4)[level], np.random.default_rng(80 + k), 0.0), places[k], orders[k], chances[k], 0, (k * .618) % 1)
    sheets, rings, sides = ((3, 9, 28), (3, 8, 24), (2, 6, 20), (2, 5, 16))[level]
    for k in range(sheets):                                                                               # lowest first: drawn from the ground up
        lift = k / (sheets - 1)
        rows, uv = [np.zeros((1, 2))], []
        for j in range(1, rings + 1):
            a = np.arange(sides) / sides * 2 * np.pi + (j % 2) * np.pi / sides
            rows.append(j / rings * np.stack([np.cos(a), np.sin(a)], 1) / np.cos(np.pi / sides) ** (j == rings))
        q = np.concatenate(rows)
        r = np.linalg.norm(q, axis=1).clip(0, 1)
        dome = lambda r: 45 + (55 + 170 * lift) * (1 - np.clip(r, 0, 1) ** 2.2) ** .8 * (.35 + .65 * lift) - 25 * r ** 3
        z, fall = dome(r), np.minimum((dome(r) - dome(np.minimum(r + .02, 1))) / (.02 * 1250), .6)
        lean = np.c_[q / np.maximum(r, 1e-6)[:, None] * fall[:, None], np.ones(len(q))]
        t = [(0, 1 + s, 1 + (s + 1) % sides) for s in range(sides)]
        for j in range(1, rings):
            a, b = 1 + (j - 1) * sides, 1 + j * sides
            for s in range(sides):
                n = (s + 1) % sides
                t += [(a + s, b + s, a + n), (a + n, b + s, b + n)] if j % 2 == 0 else [(a + s, b + s, b + n), (a + s, b + n, a + n)]
        part = Part().add(np.c_[q * 1250, z], unit(lean), q, (0, 0, 0), t)
        c.put(part, (0, 0, 0), 0, 0, 0, 0, slot=1)
        c.rows[-1][:, 8], c.rows[-1][:, 9] = lift, -1 / sheets                                             # Uv1; y is turned over below
        c.bodies -= 1
    return c


MAKE = dict(PurpleSwarm=(purple, ["Body"], (1.0, .75, .42, .25)), RustSwarm=(rust, ["Body"], (1.0, .75, .42, .25)), SporeFog=(fog, ["Body", "Fog"], (1.0, .95, .55, .32)))
REACH = dict(PurpleSwarm=(560, 380), RustSwarm=(600, 400), SporeFog=(1320, 420))                            # bounds the cloud needs at rest: radius, height; import_clouds.py adds room for diving, trailing and walls

if __name__ == "__main__":
    for name, (make, slots, screen) in MAKE.items():
        levels = [make(k) for k in range(4)]
        d = dict(name=name, slots=slots, screen=screen, reach=REACH[name], lods=[c.level() for c in levels], bodies=[c.bodies for c in levels])
        json.dump(d, open(OUT + name + ".json", "w"))
        print(name, "bodies", d["bodies"], "triangles", [len(q["t"]) for q in d["lods"]], "corners", [len(q["p"]) for q in d["lods"]], [[int(sum(1 for s in q["s"] if s == k)) for k in range(len(slots))] for q in d["lods"]])
        for q in d["lods"]:                                                                                # closed bodies: the volume must be positive before y is mirrored
            p, t = np.array(q["p"]) * [1, -1, 1], np.array(q["t"])[np.array(q["s"]) == 0]
            assert np.einsum("ij,ij->i", p[t[:, 0]], np.cross(p[t[:, 1]], p[t[:, 2]])).sum() > 0, name
            face, own = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]), (np.array(q["n"]) * [1, -1, 1])[t].sum(1)
            print("   faces against their normals: %.4f" % (np.einsum("ij,ij->i", face, own) < 0).mean())
