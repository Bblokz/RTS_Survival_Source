"""Round 6: every fire basket of Ger_Velbert gets its own story, and one sign of danger is the same at all of them.

    blender.exe --background --python dth_sites.py            -> V:/RR_Velbert/death/fbx/SM_VEL_DTH_S*.fbx, maps/story.npz, maps/sites.json
S1 the fuel wagon tipped over in the heath, canister flat in a furrow. S2 the burnt orchard, canister upright in a crater. S3 the shelter of the
fire crew, canister through its roof. S0 the dead canister. The sign: a claw of black thorn canes over the canister, black roots run out like a star.
Axes: metres, +X north, +Y WEST (the import mirrors Y), origin = canister on the ground. Ground heights are those of the map (terrain/gen/height.npy).
"""
import json
import math
import os
import sys

import bmesh
import bpy
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dth_mesh as dm
import sites_layout as SL

OUT = "V:/RR_Velbert/death/"
SPOTS = {0: (-24300, 35200), 1: (22400, -12400), 2: (22400, 8200), 3: (24600, 30800)}
WOOD, PLANK, TYRE, COAL, SACK, BAR, SHEET, PIPE, BAG, CUT = range(10)
LIE = dm.turn("y", 15, (0, 0, .50)) @ dm.turn("x", 24)
POSE = {1: dm.turn("z", -55, (0, 0, .40)) @ dm.turn("y", 7) @ dm.turn("x", 30),
        2: dm.turn("z", -62, (-.05, 0, .92)) @ dm.turn("y", 60) @ dm.turn("x", 14),
        3: dm.turn("z", -102, (.1, -.1, 1.02)) @ dm.turn("y", 27) @ dm.turn("x", 20)}
H = np.load("V:/RR_Velbert/terrain/gen/height.npy")
REPORT = {}


def height_at(x, y):
    fi, fj = (50400 - x) / 100, (y + 50400) / 100
    i, j = int(fi), int(fj)
    a, b = fi - i, fj - j
    return (H[i, j] * (1 - b) + H[i, j + 1] * b) * (1 - a) + (H[i + 1, j] * (1 - b) + H[i + 1, j + 1] * b) * a


def ground(site, x, y):
    sx, sy = SPOTS[site]
    return (height_at(sx + 100 * x, sy - 100 * y) - height_at(sx, sy)) / 100


def smooth(a, b, x):
    t = min(max((x - a) / (b - a), 0), 1)
    return t * t * (3 - 2 * t)


def bell(x, wide):
    return math.exp(-(x / wide) ** 2)


class Noise:
    def __init__(self, seed):
        r = np.random.default_rng(seed)
        self.k = [(r.normal(size=2), r.uniform(0, 6.28)) for _ in range(9)]

    def __call__(self, x, y, per_metre):
        return sum(math.sin((k[0] * x + k[1] * y) * per_metre * 2.2 + p) for k, p in self.k) / 5


# ------------------------------------------------------------------------------------------------ earth
def arch(x, y):
    """Outer height of the shelter's iron vault (S3), 0 outside. It lies north-south, its door looks south."""
    v = abs(y - SHELTER[1]) / VAULT
    return 1.62 * math.sqrt(max(0, 1 - v * v)) if abs(x - SHELTER[0]) < 2.3 else 0.0


SHELTER, VAULT = (.25, 2.95), 1.62


def earth_height(site, n):
    c, s = math.cos(math.radians(-55)), math.sin(math.radians(-55))

    def furrow(x, y):
        u, v = x * c + y * s, -x * s + y * c                       # u towards the tail: where it came from
        run = smooth(-1.4, .2, u) * smooth(5.4, 3.0, u)
        side = .46 if v > 0 else .36
        bank = side * bell(abs(v + .12 * n(x, y, .5)) - 1.12, .42) * run * (.8 + .35 * n(x, y, .9))
        nose = .66 * bell(math.hypot((u + 2.15) / .85, v / 1.25), 1)
        return bank + nose + .03 * (1 - run)

    def crater(x, y):
        r, a = math.hypot(x, y), math.atan2(y, x)
        ring = 1.75 + .18 * math.sin(2 * a + 1) + .12 * math.sin(5 * a)
        return (.52 + .16 * math.sin(a * 3 + .6) + .10 * n(x, y, .8)) * bell(r - ring, .55 if r < ring else .95) + .02

    def mantle(x, y):
        dx, dy = x - SHELTER[0], y - SHELTER[1]
        back = smooth(-.9, .5, dx + .25 * n(x, y, .7))              # the front third of the iron lies bare
        v = abs(dy) / 2.75
        dome = 1.92 * math.sqrt(max(0, 1 - v ** 2.2)) * smooth(4.1, 2.0, dx)
        hole = 1 - .95 * bell(math.hypot(x - .2, (y - 1.2) / 1.1), 1.15)  # torn away where the canister went in
        foot = .55 * bell(abs(dy) - 1.95, .55) * smooth(-2.9, -1.9, dx) * smooth(4, 2.5, dx)
        thrown = .34 * bell(math.hypot(x + .1, y + .15) - 1.55, .5) * smooth(1.2, -.5, y)
        return max(dome * back, foot) * hole + thrown

    def worn(x, y):
        off, high, low = (float(v) for v in SL.old_crest(x + .12 * n(x, y, 1.3), y + .12 * n(y, x, 1.3)))
        slid = .20 * bell(math.hypot(x - 2.75 * math.cos(SL.SLUMP), y - 2.75 * math.sin(SL.SLUMP)), 1.0)      # what slid down lies at its foot
        lumps = .07 * n(x + 3, y, 1.4) * bell(off, 1.1)
        return high * bell(off, .42 if off < 0 else .55 + .7 * low) + slid + lumps + .03

    return {0: worn, 1: furrow, 2: crater, 3: mantle}[site]


FEET = {0: ((.25, .15), lambda a: 2.75 + 1.65 * (.5 + .5 * math.cos(a - SL.SLUMP)) ** 3 + .34 * math.sin(3 * a + 1.2) + .20 * math.sin(7 * a) + .12 * math.sin(13 * a + 1)), 1: ((.55, -.85), lambda a: 2.9 + 1.7 * abs(math.cos(a + math.radians(55))) ** 1.6),
        2: ((0, 0), lambda a: 3.5), 3: ((.2, 1.7), lambda a: 3.4 + 1.1 * abs(math.sin(a)) + .5 * max(math.cos(a), 0))}
TILE = 10.0
SKIN = dict(straw=(-4.8, 4.8), green=(4.8, 4.8), stone=(-4.8, -4.8), clod=(4.8, -4.8))     # corners of the tile, 40 cm


def soil(site):
    """Thrown-up earth that runs out into the ground: lobed foot, loose clods, stones and tufts up to two metres beyond it."""
    n, r = Noise(70 + site), np.random.default_rng(90 + site)
    height, (centre, reach) = earth_height(site, n), FEET[site]
    sides, rows = 88, 20
    points, faces, uvs, blades = [], [], [], []

    def far(a):
        x, y = math.cos(a), math.sin(a)
        return reach(a) * (1 + .07 * n(x * 2, y * 2, 1) + .05 * n(x * 5, y * 5, 1) + .03 * n(x * 11, y * 11, 1))

    def surface(x, y, share=.5):
        lump = .045 * n(x, y, 1.9) + .03 * n(x + 9, y, 3.7)
        return ground(site, x, y) + height(x, y) * smooth(1.0, .74, share) + lump * smooth(1.02, .8, share) + .05 * smooth(1, .9, share)

    def put(x, y, z):
        points.append((x, y, z))
        uvs.append((.5 + x / TILE, .5 + y / TILE))
        return len(points) - 1

    for i in range(rows + 1):
        for s in range(sides + 1):
            a = 2 * math.pi * (s % sides) / sides
            share = i / (rows - 1)
            d = far(a) * (share if i < rows else 1.05)
            x, y = centre[0] + d * math.cos(a), centre[1] + d * math.sin(a)
            z = surface(x, y, share) - .06 * (i == rows - 1) if i < rows else ground(site, x, y) - .42
            put(x, y, z)
    w = sides + 1
    faces += [(i * w + s, (i + 1) * w + s, (i + 1) * w + s + 1, i * w + s + 1) for i in range(rows) for s in range(sides)]
    solid = len(points)

    def lie(a, share):
        d = far(a) * share
        x, y = centre[0] + d * math.cos(a), centre[1] + d * math.sin(a)
        return np.array([x, y, surface(x, y, min(share, 1)) if share < 1 else ground(site, x, y)])

    def loose(at, size, skin, flat):
        base, k = len(points), 5
        ring = lambda z, wide: [(math.cos(v * 2 * math.pi / k) * wide * r.uniform(.55, 1.3), math.sin(v * 2 * math.pi / k) * wide * r.uniform(.55, 1.3), z + r.uniform(-.2, .2)) for v in range(k)]
        q = np.array(ring(-.35, .9) + ring(.35, .75) + [(r.uniform(-.4, .4), r.uniform(-.4, .4), .55)]) * size * (1, 1, flat)
        q = q @ dm.turn("z", r.uniform(0, 90))[:3, :3].T @ dm.turn("x", r.uniform(-22, 22))[:3, :3].T
        cx, cy = SKIN[skin]
        for v in q:
            points.append(tuple(v + at))
            uvs.append((.5 + (cx + v[0] / size * .13) / TILE, .5 + (cy + (v[1] / size * .6 + v[2] / size * .5) * .13) / TILE))
        for v in range(k):
            nxt = (v + 1) % k
            faces.append((base + v, base + nxt, base + k + nxt, base + k + v))
            faces.append((base + k + v, base + k + nxt, base + 2 * k))

    def tuft(at, size, skin):
        cx, cy = SKIN[skin]
        for _ in range(int(r.integers(9, 14))):
            a, lean, long = r.uniform(0, 6.28), r.uniform(.45, 1.15), size * r.uniform(.6, 1.15)
            along, side = np.array([math.cos(a), math.sin(a), 0]), np.array([-math.sin(a), math.cos(a), 0]) * .012
            root = at + along * .03
            bend = root + along * long * .5 * math.sin(lean) + (0, 0, long * .5 * math.cos(lean) + .02)
            tip = root + along * long * math.sin(lean) * 1.05 + (0, 0, long * .8 * math.cos(lean))
            base = len(points)
            points.extend(map(tuple, (root - side, root + side, bend + side, bend - side, tip)))
            uvs.extend([(.5 + (cx + u) / TILE, .5 + (cy + v) / TILE) for u, v in ((-.16, -.06), (-.16, .06), (0, .06), (0, -.06), (.16, 0))])
            blades.extend(range(base, base + 5))
            faces.extend([(base, base + 1, base + 2, base + 3), (base + 3, base + 2, base + 4), (base + 3, base + 2, base + 1, base), (base + 4, base + 2, base + 3)])

    for _ in range(46):
        loose(lie(r.uniform(0, 6.28), r.uniform(.3, .97)), r.uniform(.05, .16), r.choice(["clod", "clod", "stone"]), .75)
    for _ in range(44):
        share = 1 + .55 * r.uniform(0, 1) ** 1.7
        loose(lie(r.uniform(0, 6.28), share), r.uniform(.05, .15) * (1.45 - .6 * share), r.choice(["clod", "clod", "stone"]), .7)
    for _ in range(24):
        tuft(lie(r.uniform(0, 6.28), r.uniform(.6, 1.35)) - (0, 0, .02), r.uniform(.22, .40), r.choice(["straw", "straw", "green"]))
    mesh = bpy.data.meshes.new("SM_VEL_DTH_S%d_Soil" % site)
    mesh.from_pydata(points, [], faces)
    blade = set(blades)
    mesh.polygons.foreach_set("use_smooth", [min(f) < solid or f[0] in blade for f in faces])
    index = np.array([l.vertex_index for l in mesh.loops])
    mesh.uv_layers.new(name="UVMap").data.foreach_set("uv", np.array(uvs, np.float32)[index].ravel())
    mesh.use_auto_smooth, mesh.auto_smooth_angle = True, math.pi
    mesh.calc_normals_split()
    corner = [tuple(l.normal) for l in mesh.loops]
    mesh.normals_split_custom_set([(0, 0, 1) if int(v) in blade else corner[i] for i, v in enumerate(index)])
    return finish(mesh, ["Soil"])


# ------------------------------------------------------------------------------------------------ the sign: claw and star
BARK, HORN = .74, (.77, .99)                                      # as in dth_growth.py: U ranges of the bark texture, V repeats every metre


class Canes:
    def __init__(self, seed):
        self.r, self.p, self.f, self.uv, self.c = np.random.default_rng(seed), [], [], [], []

    def _add(self, q, colour):
        self.p.append(tuple(q))
        self.c.append((*colour, min(max(q[2], 0) / 2.6, 1)))
        return len(self.p) - 1

    def cane(self, path, radii, thorns, sides=6, long=(.15, .30), up_only=False):
        path, r = [np.asarray(q, float) for q in path], self.r
        length, rows, frames, n, ring = 0.0, [], [], len(path), None
        for i in range(n):
            along = path[min(i + 1, n - 1)] - path[max(i - 1, 0)]
            along /= np.linalg.norm(along)
            u = np.cross(along, (0, 0, 1) if abs(along[2]) < .9 else (1, 0, 0))
            u /= np.linalg.norm(u)
            w = np.cross(u, along)                                # points up on a lying cane
            ring = u if ring is None else ring                    # the ring's own frame is carried along the cane: no jump, so no pinch where it gets steep
            ring = ring - along * np.dot(ring, along)
            ring /= np.linalg.norm(ring)
            other = np.cross(ring, along)
            length += np.linalg.norm(path[i] - path[i - 1]) if i else 0
            t = i / (n - 1)
            rows.append(([self._add(path[i] + (ring * math.cos(6.2832 * s / sides) + other * math.sin(6.2832 * s / sides)) * radii[i], (t * .7, .5, .6 + .4 * max(math.sin(6.2832 * s / sides), 0))) for s in range(sides + 1)], length))
            frames.append((along, u, w))
        for (a, la), (b, lb) in zip(rows[:-1], rows[1:]):
            for s in range(sides):
                u0, u1 = BARK * s / sides, BARK * (s + 1) / sides
                self.f.append((a[s + 1], a[s], b[s], b[s + 1]))
                self.uv.append(((u1, la), (u0, la), (u0, lb), (u1, lb)))
        start, ids = self._add(path[0] - frames[0][0] * radii[0] * .5, (0, .5, .6)), rows[0][0]                     # the other end may show above the soil
        for s in range(sides):
            self.f.append((ids[s], ids[s + 1], start))
            self.uv.append(((BARK * s / sides, 0), (BARK * (s + 1) / sides, 0), (BARK * (s + .5) / sides, -radii[0])))
        tip = self._add(path[-1] + frames[-1][0] * max(radii[-1] * 4, .06), (1, .5, 1))
        ids = rows[-1][0]
        for s in range(sides):
            self.f.append((ids[s + 1], ids[s], tip))
            self.uv.append(((HORN[1], .1), (HORN[0], .1), (.88, .5)))
        for i in range(1, n - 1):
            for _ in range(thorns):
                along, u, w = frames[i]
                a = r.uniform(.35, 2.8) if up_only else r.uniform(0, 6.28)
                d = u * math.cos(a) + w * math.sin(a)
                across = np.cross(along, d)
                at, size = path[i] + d * radii[i] * .7 + along * r.uniform(-.08, .08), radii[i] * .55 + .012
                reach = r.uniform(*long) * (1.1 - .4 * i / n)
                base = [self._add(at + along * size * 1.5, (.6, 0, .8)), self._add(at - along * size * 1.2 + across * size, (.6, 0, .8)), self._add(at - along * size * 1.2 - across * size, (.6, 0, .8))]
                top = self._add(at + d * reach - along * reach * .35, (.6, 0, 1))
                for j in range(3):
                    self.f.append((base[j], base[(j + 1) % 3], top))
                    self.uv.append(((HORN[0], .02), (HORN[1], .02), (.88, .98)))

    def mesh(self, name):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(self.p, [], self.f)
        mesh.polygons.foreach_set("use_smooth", [True] * len(self.f))
        mesh.uv_layers.new(name="UVMap").data.foreach_set("uv", np.array([c for f in self.uv for c in f], np.float32).ravel())
        # every face has to look away from its own cane: compare with the vertex normals' source, the volume of the whole
        co, tri = np.array(self.p), [(f[0], f[k], f[k + 1]) for f in self.f for k in range(1, len(f) - 1)]
        tri = np.array(tri)
        if np.einsum("ij,ij->i", co[tri[:, 0]], np.cross(co[tri[:, 1]], co[tri[:, 2]])).sum() < 0:
            raise RuntimeError(name + " is inside out")
        layer = mesh.color_attributes.new("Weights", "FLOAT_COLOR", "POINT")
        layer.data.foreach_set("color", np.array(self.c, np.float32).ravel())
        dm.face_out_mesh(mesh)                                    # canes and every single thorn
        return mesh


CLAW = {1: (0, .0), 2: (40, .55), 3: (-25, .45)}                   # turn of the claw, extra height: the upright canister needs a taller one
STAR = {1: lambda a: 6.4, 2: lambda a: 6.6, 3: lambda a: 6.2 - 2.0 * max(math.sin(-a), 0)}         # S3: a wall in the east


def sign_of_danger(site):
    n, k = Noise(70 + site), Canes(200 + site)
    r, height = k.r, earth_height(site, n)
    top = lambda x, y: ground(site, x, y) + max(height(x, y), arch(x, y) if site == 3 else 0)
    turn, more = CLAW[site]
    for i in range(6):                                            # ribs that close over the canister
        a = math.radians(turn + i * 60 + r.uniform(-9, 9))
        out, side = np.array([math.cos(a), math.sin(a)]), np.array([-math.sin(a), math.cos(a)])
        foot, high, bend = r.uniform(1.65, 2.0), r.uniform(2.35, 2.85) + more, r.uniform(-.5, .5)
        path = []
        for j in range(13):
            t = j / 12
            d = foot * (1 - t) ** .75 * (1 + .55 * math.sin(math.pi * t)) - .25 * t
            q = out * d + side * bend * math.sin(math.pi * t)
            z0 = top(*(out * foot))
            path.append((q[0], q[1], z0 - .25 + (high + .25 - z0) * math.sin(math.pi * .5 * min(t * 1.18, 1)) ** .8 - .45 * max(t - .82, 0) / .18))
        thick = r.uniform(.095, .125)
        k.cane(path, [thick * (1.35 - 1.12 * j / 12) for j in range(13)], 2)
    for i in range(9):                                            # roots that run out, dive and come up again
        a0 = math.radians(turn + 20 + i * 40 + r.uniform(-10, 10))
        far, wave, ph, thick = STAR[site](a0) * r.uniform(.78, 1.06), r.uniform(.25, .5), r.uniform(0, 6.28), r.uniform(.15, .20)

        def run(a, d0, d1, thick, wave, ph, steps, thorns, begin=None):
            path, radii = [], []
            for j in range(steps):
                t = j / (steps - 1)
                d = d0 + (d1 - d0) * t
                b = a + wave * math.sin(t * 5 + ph) * (.35 + .4 * t) / max(d * .45, 1)
                x, y = d * math.cos(b), d * math.sin(b)
                size = thick * (1 - .80 * t)
                loop = .24 * max(math.sin(t * 13 + ph), 0) * (1 - t) - .16 * max(-math.sin(t * 13 + ph), 0)
                path.append((x, y, top(x, y) + size * .35 + loop - (.12 if j == steps - 1 else .45 if j == 0 else 0)))
                radii.append(size)
            if begin is not None:                                 # a side root starts inside the root it leaves
                path[0] = begin
                q = np.array(path)
                for _ in range(4):                                # no kink where it leaves
                    q[1:-1] = (q[:-2] + 2 * q[1:-1] + q[2:]) / 4
                path = [tuple(v) for v in q]
            k.cane(path, radii, thorns, up_only=True, long=(.12, .26))
            return path

        main = run(a0, .75, far, thick, wave, ph, 22, 1)
        for start, turned in ((8, .42), (13, -.38)):              # side roots
            x, y, z = main[start]
            d = math.hypot(x, y)
            b = math.atan2(y, x)
            run(b + turned * r.uniform(.5, 1), d, min(d + r.uniform(1.4, 2.5), far * 1.02), thick * .52, wave, ph + 2, 10, 1, (x, y, z))
    return k.mesh("sign%d" % site)


# ------------------------------------------------------------------------------------------------ canister and basket: moved copies of the finished ones
def take(name):
    with bpy.data.libraries.load("V:/RR_Velbert/blender/death/vel_dth_hard.blend") as (have, want):
        want.objects = [name]
    obj = want.objects[0]
    return obj.data.copy()


def coords(mesh):
    out = np.empty(len(mesh.vertices) * 3, np.float32)
    mesh.vertices.foreach_get("co", out)
    return out.reshape(-1, 3).astype(float)


def set_coords(mesh, co):
    mesh.vertices.foreach_set("co", np.asarray(co, np.float32).ravel())
    mesh.update()


def posed(site, torn):
    mesh = take("SM_VEL_DTH_Canister" + ("Torn" if torn else ""))
    co = coords(mesh)
    m = POSE[site] @ np.linalg.inv(LIE)
    new = co @ m[:3, :3].T + m[:3, 3]
    if torn:                                                      # blown-off plates stay on the ground
        plate = np.hypot(co[:, 1], co[:, 2] - .5) > 1.22
        turn = dm.turn("z", {1: 200, 2: 70, 3: 130}[site], (0, 0, .12 if site != 3 else .05))
        new[plate] = co[plate] @ turn[:3, :3].T + turn[:3, 3]
        for which in (co[:, 1] > 0, co[:, 1] < 0):
            q = plate & which
            x, y = new[q, 0].mean(), new[q, 1].mean()
            new[q, 2] += ground(site, x, y) + earth_height(site, Noise(70 + site))(x, y) * .8
    set_coords(mesh, new)
    return mesh


def hull(name, points, faces):
    piece = dm.Piece(name)
    piece.add(points, faces, 0)
    return dm.to_object(piece)


BOX = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]


def canister_hull(name, site):
    m = POSE[site]
    pts = np.array([(x, y, z) for x in (-1.6, 1.95) for y in (-.52, .52) for z in (-.52, .52)]) @ m[:3, :3].T + m[:3, 3]
    if np.linalg.det(m[:3, :3]) < 0:
        raise RuntimeError("mirrored pose")
    return hull("UCX_%s_00" % name, pts, BOX)


def basket_forms():
    """S2: a low basket on stub legs. S3: the tall one, one leg sunk, it leans. S1 keeps the first one."""
    out = {}
    for fallen in (False, True):
        low = take("SM_VEL_DTH_Basket")
        co = coords(low)
        z = co[:, 2]
        co[:, 2] = np.where(z < 2.2, z * .42, z - 2.2 * .58)
        wide = np.interp(z, [0, 2.2, 3.2], [1.12, 1.25, 1.25])
        co[:, :2] *= wide[:, None]
        lean = take("SM_VEL_DTH_Basket")
        cl = coords(lean)
        bend = np.clip((cl[:, 2] - .8) / 2.4, 0, 1)
        cl[:, 0] += .10 * bend ** 2
        cl = cl @ dm.turn("y", 11)[:3, :3].T @ dm.turn("x", -4)[:3, :3].T
        cl[:, 2] -= .10
        if fallen:
            co = topple(co, 78, .9, 14)
            cl = topple(cl, 80, 1.2, -20)
        set_coords(low, co)
        set_coords(lean, cl)
        tail = "Fallen" if fallen else ""
        out["S2_Basket" + tail], out["S3_Basket" + tail] = low, lean
    low, lean = take("SM_VEL_DTH_Embers"), take("SM_VEL_DTH_Embers")
    co, cl = coords(low), coords(lean)
    co = co * (1.25, 1.25, 1) - (0, 0, 2.2 * .58)
    cl[:, 0] += .10 * np.clip((cl[:, 2] - .8) / 2.4, 0, 1) ** 2
    cl = cl @ dm.turn("y", 11)[:3, :3].T @ dm.turn("x", -4)[:3, :3].T - (0, 0, .10)
    set_coords(low, co)
    set_coords(lean, cl)
    out["S2_Embers"], out["S3_Embers"] = low, lean
    return out


def topple(p, degrees, back, turn):
    q = p.copy()
    b = np.clip((q[:, 2] - q[:, 2].max() * .4) / 2, 0, 1)
    q[:, 1] += .22 * b ** 2
    q = q @ dm.turn("y", degrees)[:3, :3].T @ dm.turn("x", 8)[:3, :3].T
    q[:, 2] = np.maximum(q[:, 2] - np.percentile(q[:, 2], 2), -.06 + .02 * np.sin(q[:, 0] * 9))
    q[:, 0] -= back
    return q @ dm.turn("z", turn)[:3, :3].T


# ------------------------------------------------------------------------------------------------ wagon, shelter
def wheel(rad):
    w = dm.Piece("wheel")
    w.lathe([(-.045, rad - .10), (-.045, rad - .012), (.045, rad - .012), (.045, rad - .10), (-.045, rad - .10)], 20, WOOD)
    w.lathe([(-.05, rad - .014), (-.05, rad), (.05, rad), (.05, rad - .014)], 20, TYRE)
    w.lathe([(-.17, 0), (-.17, .055), (-.10, .085), (.10, .085), (.17, .055), (.17, 0)], 10, [TYRE, WOOD, WOOD, WOOD, TYRE])
    for i in range(10):
        a = 2 * math.pi * i / 10
        d = np.array([0, math.cos(a), math.sin(a)])
        w.box(d * .07, d * (rad - .09), .05, .036, WOOD, up=(1, 0, 0), chamfer=.008)
    return w


def blob(piece, at, size, kind, r, turn=0.0, squash=1.0, rows=5, n=9):
    """A sack or sandbag: a pillow with a tied or folded end."""
    pts, faces = [], []
    for i in range(rows + 1):
        t = i / rows
        w = math.sin(math.pi * min(max(t, .04), .96)) ** .45
        for s in range(n):
            a = 2 * math.pi * s / n
            flat = math.copysign(abs(math.sin(a)) ** .8, math.sin(a))
            pts.append(((t - .5) * size[0], math.cos(a) * w * size[1] / 2 * r.uniform(.94, 1.06), (flat * w * .5 * squash) * size[2] * r.uniform(.94, 1.06)))
    for i in range(rows):
        for s in range(n):
            faces.append((i * n + s, i * n + (s + 1) % n, (i + 1) * n + (s + 1) % n, (i + 1) * n + s))
    faces += [tuple(range(n))[::-1], tuple(rows * n + s for s in range(n))]
    faces = [f[::-1] for f in faces]
    m = dm.turn("z", turn, at) @ dm.turn("x", r.uniform(-8, 8)) @ dm.turn("y", r.uniform(-7, 7))
    q = np.array(pts) @ m[:3, :3].T + m[:3, 3]
    piece.add(q, faces, kind, pts + np.array(at) * 0)


def join(target, piece):
    base = len(target.p)
    target.p += piece.p
    target.rest += [(a + base * .013, b, c) for a, b, c in piece.rest]       # every part gets its own wood and rust
    target.f += [tuple(base + i for i in f) for f in piece.f]
    target.kind += piece.kind


def wagon():
    """Four-wheeled ladder wagon with fuel for the baskets, tipped on its side; coal, sacks and magnesium bars run out. Origin: middle of the spill."""
    r = np.random.default_rng(12)
    b = dm.Piece("body")
    for i in range(5):
        b.box((-1.62 + r.uniform(-.04, .04), -.42 + i * .21, .86), (1.62 + r.uniform(-.06, .04), -.42 + i * .21, .86), .195, .035, PLANK, chamfer=.006)
    for y in (-.36, .36):
        b.box((-1.70, y, .78), (1.70, y, .78), .09, .12, WOOD, chamfer=.012)
    for x in (-1.12, 1.12):
        b.box((x, -.62, .60), (x, .62, .60), .12, .13, WOOD, chamfer=.014)
        b.box((x, -.55, .72), (x, .55, .72), .11, .08, WOOD, chamfer=.01)
    for side in (-1, 1):
        lean = lambda z: side * (.52 + (z - .86) * .42)
        for z in (.92, 1.62):
            b.box((-1.78, lean(z), z), (1.78, lean(z), z), .07, .08, WOOD, chamfer=.012)
        for i in range(11):
            x = -1.6 + i * .32
            if (i, side) in ((3, 1), (7, -1), (8, -1)):
                continue
            b.box((x, lean(.90), .90), (x + r.uniform(-.02, .02), lean(1.70), 1.70), .035, .045, WOOD, up=(1, 0, 0), chamfer=.006)
        b.box((-1.72, lean(1.25), 1.25), (.5, lean(1.27), 1.27), .03, .16, PLANK, chamfer=.005)
    for x in (-1.68, 1.68):
        for z in (1.02, 1.24):
            b.box((x, -.56, z), (x, .56, z), .03, .19, PLANK, chamfer=.005)
    b.box((1.2, 0, .58), (3.75, .10, .50), .085, .095, WOOD, chamfer=.016)            # pole
    b.box((3.35, -.42, .52), (3.38, .48, .52), .06, .06, WOOD, chamfer=.01)
    front, back = wheel(.48), wheel(.60)
    for x, y, w, z in ((1.12, .74, front, .60), (-1.12, .74, back, .60), (-1.12, -.74, back, .60)):
        join(b, w.moved(dm.turn("z", 90, (x, y, z)) @ dm.turn("x", r.uniform(0, 40))))
    tipped = b.moved(dm.turn("z", 28, (.55, .35, .80)) @ dm.turn("x", 104) @ dm.turn("y", 3) @ dm.turn("z", 0, (0, 0, -.86)))
    lift = -np.asarray(tipped.p)[:, 2].min() - .07
    out = tipped.moved(dm.turn("z", 0, (0, 0, lift)), "SM_VEL_DTH_S1_Wagon")
    join(out, front.moved(dm.turn("z", 40, (-1.35, -1.9, .10)) @ dm.turn("y", 84)))                 # the fourth wheel came off
    heap, rows, n = dm.Piece("coal"), 7, 16
    centre, pts, faces = (-.75, -.35), [], []
    pts.append((centre[0], centre[1], .50))
    for i in range(1, rows + 1):
        for s in range(n):
            a, t = 2 * math.pi * s / n, i / rows
            d = 1.35 * t * (1 + .22 * math.sin(2 * a + 1) + .12 * math.sin(5 * a)) * r.uniform(.93, 1.07)
            pts.append((centre[0] + d * math.cos(a), centre[1] + d * math.sin(a) * .8, .50 * (1 - t) ** 1.2 + r.uniform(-.05, .05) * (i < rows) - .10 * (i == rows)))
    faces += [(0, 1 + s, 1 + (s + 1) % n) for s in range(n)]
    faces += [(1 + i * n + s, 1 + (i + 1) * n + s, 1 + (i + 1) * n + (s + 1) % n, 1 + i * n + (s + 1) % n) for i in range(rows - 1) for s in range(n)]
    heap.add(pts, faces, COAL)
    for _ in range(26):                                            # single lumps
        a, d, z = r.uniform(0, 6.28), r.uniform(.9, 2.0), r.uniform(.05, .10)
        at = np.array([centre[0] + d * math.cos(a), centre[1] + d * math.sin(a) * .85, z * .6])
        heap.box(at - (z, 0, 0), at + (z, z * .5, .02), z * 1.6, z * 1.5, COAL, chamfer=z * .4)
    join(out, heap)
    goods = dm.Piece("goods")
    for x, y, turn, z in ((-1.75, .75, 20, .17), (-1.35, 1.25, 75, .17), (-2.15, .15, -35, .16), (-1.65, .95, 50, .42), (.35, -1.35, 10, .16), (.95, -1.15, 80, .16)):
        blob(goods, (x, y, z), (.82, .46, .32), SACK, r, turn)
    for _ in range(17):                                            # bars of magnesium: the only pale metal of the place
        a, d = r.uniform(-2.6, .4), r.uniform(.6, 1.9)
        at, t = np.array([-.2 + d * math.cos(a), -.8 + d * math.sin(a) * .7, r.uniform(.045, .09)]), r.uniform(0, 3.14)
        half = np.array([math.cos(t), math.sin(t), r.uniform(-.05, .05)]) * .26
        goods.box(at - half, at + half, .085, .07, BAR, chamfer=.012)
    crate(goods, (1.15, -1.75, .22), 25)
    join(out, goods)
    return out


def crate(piece, at, turn):
    c = dm.Piece("crate")
    for y in (-.24, .24):
        for z in (-.12, .03):
            c.box((-.42, y, z + .02), (.42, y, z + .02), .025, .135, PLANK, chamfer=.004)
        c.box((-.36, y * 1.09, -.19), (-.36, y * 1.09, .11), .03, .07, WOOD, up=(1, 0, 0))
        c.box((.36, y * 1.09, -.19), (.36, y * 1.09, .11), .03, .07, WOOD, up=(1, 0, 0))
    for x in (-.41, .41):
        c.box((x, -.23, -.04), (x, .23, -.04), .025, .29, PLANK, chamfer=.004)
    c.box((-.41, 0, -.17), (.41, 0, -.17), .46, .025, PLANK)
    join(piece, c.moved(dm.turn("z", turn, at)))


def shelter():
    """Vault of corrugated iron, half in the earth, with a timber front and sandbags; its east side is broken in."""
    r = np.random.default_rng(31)
    s = dm.Piece("SM_VEL_DTH_S3_Shelter")
    cx, cy = SHELTER
    rings, segs = 24, 18

    def skin(rad, i, j):
        x = -2.2 + 4.4 * i / rings
        a = math.pi * j / segs
        lap = .018 * ((i * 5 // rings) % 2)
        q = np.array([x, -math.cos(a) * (rad + lap), 1.0 * math.sin(a) * (rad + lap)])
        near = bell(math.hypot((x - .05) / 1.0, (j - 2.5) / 5.0), 1)                  # j small = east
        q[1] += near * .62
        q[2] -= near * .34 * math.sin(a)
        q += near * .05 * np.array([math.sin(5 * x + j), math.sin(3 * x + 2 * j), math.cos(4 * x + j)])
        return q

    gone = {(i, j) for i in range(9, 16) for j in range(1, 7) if ((i - 12) / 3.6) ** 2 + ((j - 3.4) / 2.9) ** 2 < 1 + .25 * math.sin(i * 3 + j * 5)}
    for rad, flip in ((1.60, False), (1.575, True)):
        pts = [skin(rad, i, j) + (cx, cy, 0) for i in range(rings + 1) for j in range(segs + 1)]
        rest = [((-2.2 + 4.4 * i / rings), rad * math.pi * j / segs, 0) for i in range(rings + 1) for j in range(segs + 1)]
        w = segs + 1
        faces = [(i * w + j, (i + 1) * w + j, (i + 1) * w + j + 1, i * w + j + 1) for i in range(rings) for j in range(segs) if (i, j) not in gone]
        s.add(pts, [f[::-1] for f in faces] if not flip else faces, SHEET, rest)
    for i, j, up, out in ((9, 4, .5, .2), (11, 6, .55, -.1), (14, 6, .45, -.25), (15, 3, .5, .3), (10, 1, .3, .5)):       # torn tongues of iron
        at = skin(1.6, i, j) + (cx, cy, 0)
        q = [at + (-.17, 0, 0), at + (.17, 0, 0), at + (.10, -out, up * .7), at + (-.04, -out * 1.6, up)]
        s.add(q + [v + np.array([0, .012, .012]) for v in q], [(0, 1, 2, 3), (7, 6, 5, 4)], CUT, [(v[0], v[2], 0) for v in q] * 2)
    x = cx - 2.22                                                   # timber front, door in the middle, looks south
    for y in (-1.25, -.46, .46, 1.25):
        s.box((x, cy + y, -.2), (x, cy + y, 1.02 if abs(y) > 1 else 1.42), .13, .13, WOOD, up=(1, 0, 0), chamfer=.012)
    s.box((x - .02, cy - .80, 1.44), (x - .02, cy + .78, 1.40), .14, .15, WOOD, chamfer=.014)
    for y0, y1 in ((-1.42, -.50), (.50, 1.42)):
        for i in range(6):
            z = .06 + i * .205
            cut = math.sqrt(max(.04, 1 - (z / 1.6) ** 2)) * 1.52
            a, b2 = max(y0, -cut), min(y1, cut)
            if b2 - a > .12:
                s.box((x + .05, cy + a, z), (x + .05, cy + b2, z + r.uniform(-.012, .012)), .032, .19, PLANK, chamfer=.005)
    door = dm.Piece("door")
    for i in range(4):
        door.box((0, .11 + i * .205, .04), (0, .11 + i * .205, 1.32 - .03 * (i % 2)), .19, .035, PLANK, up=(1, 0, 0), chamfer=.005)
    for z in (.3, 1.05):
        door.box((-.03, .02, z), (-.03, .82, z + .02), .03, .11, WOOD, chamfer=.006)
    join(s, door.moved(dm.turn("z", 118, (x - .05, cy - .44, 0)) @ dm.turn("x", 3)))
    s.box((cx + 2.18, cy - 1.45, .7), (cx + 2.18, cy + 1.45, .7), .04, 1.7, PLANK)                                      # back wall, dark
    s.lathe([(.9, .075), (2.55, .075), (2.55, .06), (.9, .06)], 12, PIPE, axis="z")
    n0 = len(s.p) - 48
    for i in range(n0, len(s.p)):
        s.p[i] = (s.p[i][0] + cx + 1.05, s.p[i][1] + cy + .75, s.p[i][2])
    cap = dm.Piece("cap")
    cap.lathe([(2.62, .15), (2.74, .02), (2.74, 0)], 12, PIPE, axis="z")
    cap.lathe([(2.61, 0), (2.62, .15)], 12, PIPE, axis="z")
    join(s, cap.moved(dm.turn("z", 0, (cx + 1.05, cy + .75, 0))))
    for side in (-1, 1):                                             # sandbags beside the door, stacked like bricks
        for row in range(4):
            for i in range(3 - row // 2):
                at = (x - .42 + .10 * row + r.uniform(-.03, .03), cy + side * (.92 + i * .50 + .22 * (row % 2) - .1), .12 + row * .185)
                if side < 0 and row == 3:
                    continue
                blob(s, at, (.58, .36, .25), BAG, r, 90 + r.uniform(-9, 9))
    for x2, y2, turn in ((-3.2, 1.25, 30), (-3.05, 4.75, 100)):
        blob(s, (x2 + cx + .2, y2 - .2, .11), (.58, .36, .25), BAG, r, turn)
    return s


# ------------------------------------------------------------------------------------------------ fruit trees
class Tree:
    """Tubes with the bark in U 0..0.42, the lime-washed foot in 0.44..0.74, broken ends in 0.77..0.99; V repeats every metre."""

    def __init__(self, seed):
        self.r, self.p, self.f, self.uv = np.random.default_rng(seed), [], [], []

    def tube(self, path, radii, sides, u0=0.0, u1=.42, v0=0.0, broken=True, lime=None):
        n, rows, length = len(path), [], v0
        for i in range(n):
            along = path[min(i + 1, n - 1)] - path[max(i - 1, 0)]
            along = along / np.linalg.norm(along)
            u = np.cross(along, (0, 1, .1))
            u /= np.linalg.norm(u)
            w = np.cross(along, u)
            length += np.linalg.norm(path[i] - path[i - 1]) if i else 0
            base = len(self.p)
            for s in range(sides + 1):
                a = 2 * math.pi * s / sides
                gnarl = 1 + .10 * math.sin(3 * a + i * 1.3) * (sides > 5)
                self.p.append(tuple(path[i] + (u * math.cos(a) + w * math.sin(a)) * radii[i] * gnarl))
            rows.append((base, length))
        for i in range(n - 1):
            (a, la), (b, lb) = rows[i], rows[i + 1]
            lo, hi = (.44, .74) if lime is not None and i < lime else (u0, u1)
            for s in range(sides):
                q0, q1 = lo + (hi - lo) * s / sides, lo + (hi - lo) * (s + 1) / sides
                self.f.append((a + s, a + s + 1, b + s + 1, b + s))
                self.uv.append(((q0, la), (q1, la), (q1, lb), (q0, lb)))
        along = path[-1] - path[-2]
        self.p.append(tuple(path[-1] + along / np.linalg.norm(along) * radii[-1] * (2.2 if broken else 5)))
        tip, last = len(self.p) - 1, rows[-1][0]
        for s in range(sides):
            self.f.append((last + s, last + s + 1, tip))
            self.uv.append(((.77 + .22 * s / sides, .05), (.77 + .22 * (s + 1) / sides, .05), (.88, .45)))

    def grow(self, at, heading, length, radius, depth, sides=5):
        r, steps = self.r, 5 if depth else 4
        path, radii, d = [at], [radius], heading / np.linalg.norm(heading)
        for i in range(steps):
            d = d + r.normal(size=3) * .20 + np.array([0, 0, .10 if depth else .16])
            d /= np.linalg.norm(d)
            path.append(path[-1] + d * length / steps)
            radii.append(radius * (1 - .62 * (i + 1) / steps))
        self.tube(path, radii, sides, broken=depth > 0 or r.random() < .5)
        if depth == 0:
            return
        for i in range(2, steps + 1):
            for _ in range(2 if i == steps else 1):
                side = r.normal(size=3)
                side -= d * side.dot(d)
                side[2] = abs(side[2]) * .5
                if r.random() < .88:
                    self.grow(path[i], d * .55 + side / max(np.linalg.norm(side), .1) * .95, length * r.uniform(.50, .72), radii[i] * .72, depth - 1, 4)


def tree(name, seed, crown, lean, gone=0.0, fallen=False):
    t = Tree(seed)
    r = t.r
    foot = [np.array([lean * (z / 1.3) ** 1.5 + .03 * math.sin(z * 5), .04 * math.sin(z * 4 + seed), z]) for z in (-.35, 0, .18, .5, .85, 1.12, 1.35)]
    t.tube(foot, [.30, .235, .185, .165, .155, .15, .165], 9, lime=5)
    top = foot[-1]
    t.p.append(tuple(foot[0] + (0, 0, -.10)))                        # the torn-off end of the trunk below the ground
    for s in range(9):
        t.f.append((s + 1, s, len(t.p) - 1))
        t.uv.append(((.77 + .22 * (s + 1) / 9, .05), (.77 + .22 * s / 9, .05), (.88, .3)))
    for i in range(6):                                              # root flare
        a = 2 * math.pi * i / 6 + .3
        d = np.array([math.cos(a), math.sin(a), 0])
        t.tube([d * .10 + (0, 0, .24), d * .32 + (0, 0, .05), d * (.85 if fallen else .55) + (0, 0, -.12 if not fallen else r.uniform(-.25, .1))], [.09, .07, .03], 5)
    for i in range(crown):                                          # low wide crown of a pruned fruit tree
        a = 2 * math.pi * i / crown + r.uniform(-.3, .3)
        d = np.array([math.cos(a), math.sin(a), .85])
        short = gone and abs(math.sin(a / 2)) < gone
        t.grow(top - (0, 0, .08), d, .55 if short else r.uniform(1.25, 1.6), .10, 0 if short else 2)
    mesh = bpy.data.meshes.new(name)
    co = np.array(t.p)
    if fallen:                                                      # torn out by the blast: lies on its crown, roots in the air
        m = dm.turn("z", 0, (-1.2, 0, .55)) @ dm.turn("y", 76)
        co = co @ m[:3, :3].T + m[:3, 3]
        co[:, 2] = np.where(co[:, 2] < .05, .05 + (co[:, 2] - .05) * .18, co[:, 2])
    mesh.from_pydata([tuple(v) for v in co], [], t.f)
    mesh.polygons.foreach_set("use_smooth", [True] * len(t.f))
    mesh.uv_layers.new(name="UVMap").data.foreach_set("uv", np.array([c for f in t.uv for c in f], np.float32).ravel())
    tri = np.array([(f[0], f[k], f[k + 1]) for f in t.f for k in range(1, len(f) - 1)])
    if np.einsum("ij,ij->i", co[tri[:, 0]], np.cross(co[tri[:, 1]], co[tri[:, 2]])).sum() < 0:
        mesh.flip_normals()
    trunk = [(x, y, z) for x in (-.22, .22) for y in (-.22, .22) for z in (0, 2.2)] if not fallen else [(x, y, z) for x in (-1.1, 1.9) for y in (-.4, .4) for z in (0, .9)]
    return finish(mesh, ["DeadWood"], [hull("UCX_%s_00" % name, trunk, BOX)])


# ------------------------------------------------------------------------------------------------ output
def finish(mesh, materials, hulls=(), box=None):
    """One material per slot, faces keep their index; triangulates and writes the FBX. box: footprint for the navigation (Unreal cm)."""
    obj = bpy.data.objects.new(mesh.name, mesh)
    bpy.context.collection.objects.link(obj)
    if [m.name for m in mesh.materials] != materials:             # clear() also sets every face to slot 0
        if len(materials) > 1:
            raise RuntimeError("%s has slots %s" % (mesh.name, [m.name for m in mesh.materials]))
        mesh.materials.clear()
        mesh.materials.append(bpy.data.materials.get(materials[0]) or bpy.data.materials.new(materials[0]))
    dm.select([obj])
    if "Soil" not in materials:                                    # its own normals would get lost
        obj.modifiers.new("t", "TRIANGULATE")
        bpy.ops.object.modifier_apply(modifier="t")
    co = coords(obj.data) * 100
    REPORT[obj.name] = dict(tris=dm.tris(obj), min_cm=co.min(0).round(1).tolist(), max_cm=co.max(0).round(1).tolist(), hulls=len(hulls), slots=materials)
    dm.export(OUT + "fbx/%s.fbx" % obj.name, obj, hulls)
    for h in hulls:
        bpy.data.objects.remove(h)
    return obj


def merged(name, first, second):
    """The canister (slot 0) and the sign (slot 1) as one mesh: the torn canister replaces both, so the sign goes when the growth comes."""
    a, b = bpy.data.objects.new(name, first), bpy.data.objects.new("b", second)
    for o, m in ((a, "Hard"), (b, "Briar")):
        bpy.context.collection.objects.link(o)
        o.data.materials.clear()
        o.data.materials.append(bpy.data.materials.get(m) or bpy.data.materials.new(m))
        for layer in [l for l in o.data.attributes if l.name in ("kind", "rest")]:
            o.data.attributes.remove(layer)
    if "Weights" not in first.color_attributes:
        layer = first.color_attributes.new("Weights", "FLOAT_COLOR", "POINT")
        layer.data.foreach_set("color", np.ones(len(first.vertices) * 4, np.float32))
    second.use_auto_smooth, second.auto_smooth_angle = True, math.pi
    dm.select([a, b])
    bpy.ops.object.join()
    mesh = a.data
    mesh.name = name
    kept = [m.name for m in mesh.materials]
    bpy.data.objects.remove(a)
    if kept != ["Hard", "Briar"]:
        raise RuntimeError("slots %s" % kept)
    return mesh


bpy.ops.wm.read_factory_settings(use_empty=True)
if os.environ.get("DTH_SOIL0") == "1":                            # only the old mound; nothing else is written anew
    soil(0)
    known = json.load(open(OUT + "maps/sites.json"))
    known.update(REPORT)
    json.dump(known, open(OUT + "maps/sites.json", "w"), indent=1)
    bpy.ops.wm.save_as_mainfile(filepath="V:/RR_Velbert/blender/death/vel_dth_s0_soil.blend", compress=True)
    print("REPORT", json.dumps(REPORT))
    sys.exit(0)
story = [dm.to_object(wagon()), dm.to_object(shelter(), 35)]
dm.unwrap(story, .0025)
maps = dm.texel_maps(story, 2048, ao_size=256, rays=20)
np.savez_compressed(OUT + "maps/story.npz", **maps)
REPORT["story"] = dict(px_per_m=maps["px_per_m"], used=float((maps["kind"] >= 0).mean()))
for o in story:
    m = o.data.copy()
    name = o.name
    bpy.data.objects.remove(o)
    m.name = name
    for layer in [l for l in m.attributes if l.name in ("kind", "rest")]:
        m.attributes.remove(layer)
    if "Wagon" in name:
        hulls = [hull("UCX_%s_00" % name, [(x, y, z) for x in (-1.5, 1.9) for y in (-.9, 1.6) for z in (0, 1.5)], BOX)]
    else:
        (cx, cy) = SHELTER
        hulls = [hull("UCX_%s_00" % name, [(x, y, z) for x in (cx - 2.3, cx + 2.3) for y in (cy - 1.65, cy + 1.65) for z in (0, 1.3)], BOX)]
    finish(m, ["Story"], hulls)
for site in (0, 1, 2, 3):
    soil(site)
for site in (1, 2, 3):
    name = "SM_VEL_DTH_S%d_Canister" % site
    finish(merged(name, posed(site, False), sign_of_danger(site)), ["Hard", "Briar"], [canister_hull(name, site)])
    torn = posed(site, True)
    torn.name = name + "Torn"
    for layer in [l for l in torn.attributes if l.name in ("kind", "rest")]:
        torn.attributes.remove(layer)
    finish(torn, ["Hard"], [canister_hull(name + "Torn", site)])
for name, mesh in basket_forms().items():
    mesh.name = "SM_VEL_DTH_" + name
    for layer in [l for l in mesh.attributes if l.name in ("kind", "rest")]:
        mesh.attributes.remove(layer)
    high = 1.9 if "S2" in name else 3.0
    finish(mesh, ["Hard"], [] if "Fallen" in name or "Embers" in name else [hull("UCX_%s_00" % mesh.name, [(x, y, z) for x in (-.85, .85) for y in (-.85, .85) for z in (0, high)], BOX)])
tree("SM_VEL_DTH_S2_Tree_A", 4, 5, .10)
tree("SM_VEL_DTH_S2_Tree_B", 11, 5, -.18, gone=.75)
tree("SM_VEL_DTH_S2_Tree_C", 23, 5, .05, fallen=True)
json.dump(REPORT, open(OUT + "maps/sites.json", "w"), indent=1)
bpy.ops.wm.save_as_mainfile(filepath="V:/RR_Velbert/blender/death/vel_dth_sites.blend", compress=True)
print("REPORT", json.dumps(REPORT))
