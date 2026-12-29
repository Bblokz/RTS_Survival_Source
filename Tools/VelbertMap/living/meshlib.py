"""Building blocks for generate.py (Blender 4.0). Centimetres, +Z up, +X north, +Y WEST (Unreal mirrors Y); the player looks north, so show sides face -X.
Every vertex carries its motion (motion.py) in UV channels 1-6. LODs drop whole parts, so moving pieces never tear. Method: Warsaw's LivingRiver."""
import math
import random

import bpy
import bmesh
from mathutils import Matrix, Vector

import motion as M
from textures_layout import CELLS, LIGHTS, SUB

SLOTS = ["Solid", "Cloth", "Light", "Own"]              # Own: geometry of another package with its own textures
SOLID, CLOTH, LIGHT, OWN = range(4)
LAYERS = ("Atlas", "Glow", "Motion", "PivotXY", "PivotZ", "Speed", "Axis")
STILL = (M.STATIC, (0, 0, 0), (0, 0, 1), 0.0, 0.0, 0.0)
I4 = Matrix.Identity(4)
FACE_AXES = ((1, 2), (0, 2), (0, 1))                    # the two directions inside a box face, per face normal


def atlas(cell, s, t):
    """s, t 0..1 from the top left of the cell or of a named part of it."""
    x0, y0, x1, y1 = 0, 0, 1, 1
    if cell in LIGHTS:                                  # another texture: only for the Light slot
        x0, y0, x1, y1 = LIGHTS[cell]
        s, t = min(max(s, .02), .98), min(max(t, .02), .98)
        return x0 + (x1 - x0) * s, 1 - (y0 + (y1 - y0) * t)
    if cell in SUB:
        cell, x0, y0, x1, y1 = SUB[cell]
    y, x = divmod(CELLS.index(cell), 4)
    m = 0.010
    s, t = min(max(s, m), 1 - m), min(max(t, m), 1 - m)
    return (x + x0 + (x1 - x0) * s) / 4, 1 - (y + y0 + (y1 - y0) * t) / 4


def rot(deg, axis):
    return Matrix.Rotation(math.radians(deg), 4, axis)


def at(x, y, z):
    return Matrix.Translation((x, y, z))


class Mesh:
    def __init__(self, name, seed=1):
        self.name, self.rng = name, random.Random(seed)
        self.verts, self.faces, self.hulls = [], [], []
        self.part, self.w, self.slot, self.x, self.glow = STILL, 1.0, SOLID, I4.copy(), (M.DARK, 0.0)
        self.pushed = []

    # ---- state
    def move(self, kind, pivot=(0, 0, 0), axis=(1, 0, 0), amount=0.0, cycles=0.0, phase=0.0):
        """All following vertices belong to this moving part; pivot and axis go through the current transform. Waves: axis is the direction of travel."""
        axis = (self.x.to_3x3() @ Vector(axis)).normalized()
        self.part, self.w = (kind, tuple(self.x @ Vector(pivot)), tuple(axis), amount, cycles, phase), 1.0

    def turn(self, kind, pivot, axis, degrees, cycles=0.0, phase=0.0):
        """A turning part: degrees and direction as in Blender (right hand); Unreal mirrors Y, so the stored sign is the other one."""
        if kind == M.SPIN:
            self.move(kind, pivot, axis, 0.0, -cycles if degrees >= 0 else cycles, phase)
        else:
            self.move(kind, pivot, axis, -degrees, cycles, phase)

    def orbit(self, pivot, reach, cycles, phase, flap):
        """Something that flies round `pivot`; flap = cm the wing tips beat (stored in the pitch of the axis)."""
        self.part, self.w = (M.ORBIT, tuple(self.x @ Vector(pivot)), (math.cos(math.radians(flap)), 0.0, math.sin(math.radians(flap))), reach, cycles, phase), 0.0

    def still(self):
        self.part, self.w = STILL, 1.0

    def push(self, m):
        self.pushed.append(self.x)
        self.x = self.x @ m

    def pop(self):
        self.x = self.pushed.pop()

    def light(self, program=M.DARK, phase=0.0):
        self.glow = (program, phase)

    def keep(self):
        return self.slot, self.glow, self.part, self.w

    def back(self, state):
        self.slot, self.glow, self.part, self.w = state

    # ---- raw
    def v(self, co, uv, w=None):
        self.verts.append((self.x @ Vector(co), uv, self.part, self.w if w is None else w, self.glow))
        return len(self.verts) - 1

    def face(self, idx, smooth=False):
        self.faces.append((tuple(idx), self.slot, smooth))

    def out(self, points, uvs, centre):
        """A flat face that looks away from `centre` (all in local space)."""
        p = [Vector(q) for q in points]
        n = (p[1] - p[0]).cross(p[2] - p[0])
        order = range(len(p)) if n.dot(sum(p, Vector()) / len(p) - Vector(centre)) >= 0 else range(len(p) - 1, -1, -1)
        self.face([self.v(p[i], uvs[i]) for i in order])

    # ---- shapes
    def box(self, centre, size, cell="iron", r=None, bevel=None, show=False):
        """Box with worn (chamfered) edges. show: the -X and +X faces carry the whole cell (shutters, painted walls)."""
        c, half, r = Vector(centre), Vector(size) / 2, r or I4
        e = (0.0 if min(size) < 3.5 else min(min(size) * 0.16, 2.2)) if bevel is None else bevel
        s0, t0 = self.rng.random(), self.rng.random()

        def uv(axis, p):
            a, b = FACE_AXES[axis]
            if show and axis == 0:
                return atlas(cell, 0.5 + p[1] / size[1] * (-1 if p[0] < 0 else 1), 0.5 - p[2] / size[2])
            if size[a] > size[b] and cell in ("boards", "newboards", "timber"):              # grain runs along the long side
                a, b = b, a
            ds, dt = min(size[a] / 220, 0.98), min(size[b] / 220, 0.98)
            return atlas(cell, s0 * (1 - ds) + ds * (p[a] / size[a] + 0.5), t0 * (1 - dt) + dt * (0.5 - p[b] / size[b]))

        def corner(axis, sign, i, j):
            a, b = FACE_AXES[axis]
            p = Vector((0, 0, 0))
            p[axis], p[a], p[b] = sign * half[axis], i * (half[a] - e), j * (half[b] - e)
            return p

        def put(points, axis):
            self.out([c + (r @ p) for p in points], [uv(axis, p) for p in points], c)
        for axis in range(3):
            for sign in (-1, 1):
                put([corner(axis, sign, i, j) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))], axis)
        if e <= 0:
            return
        signs = (-1, 1)
        for a in range(3):                                                                    # twelve edges, each between a face of axis a and one of axis b
            b = (a + 1) % 3
            for sa in signs:
                for sb in signs:
                    points = []
                    for axis, sign, other, so, k in ((a, sa, b, sb, -1), (a, sa, b, sb, 1), (b, sb, a, sa, 1), (b, sb, a, sa, -1)):
                        points.append(corner(axis, sign, *(so if d == other else k for d in FACE_AXES[axis])))
                    put(points, a)
        for sx in signs:
            for sy in signs:
                for sz in signs:
                    put([corner(0, sx, sy, sz), corner(1, sy, sx, sz), corner(2, sz, sx, sy)], 0)

    def beam(self, a, b, w, h=None, cell="timber", bevel=None):
        a, b = Vector(a), Vector(b)
        self.box((a + b) / 2, (w, h or w, (b - a).length), cell, (b - a).to_track_quat("Z", "Y").to_matrix().to_4x4(), bevel)

    def tube(self, points, radius, sides=6, cell="iron", weight=None, caps=True):
        points = [Vector(p) for p in points]
        radii = radius if isinstance(radius, (list, tuple)) else [radius] * len(points)
        rings, length, side = [], 0.0, None
        total = max(sum((q - p).length for p, q in zip(points[:-1], points[1:])), 1e-3)
        for i, p in enumerate(points):
            ahead = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
            ref = side.cross(ahead) if side is not None and side.cross(ahead).length > 0.2 else (Vector((0, 0, 1)) if abs(ahead.z) < 0.9 else Vector((1, 0, 0)))
            side = ahead.cross(ref).normalized()
            up = ahead.cross(side)                                                             # so the ring runs right-handed round the way ahead: faces look outwards
            length += (p - points[i - 1]).length if i else 0.0
            w = None if weight is None else weight(i / (len(points) - 1))
            rings.append([self.v(p + (side * math.cos(2 * math.pi * k / sides) + up * math.sin(2 * math.pi * k / sides)) * radii[i],
                                 atlas(cell, k / sides, length / max(total, 220)), w) for k in range(sides + 1)])
        for a, b in zip(rings[:-1], rings[1:]):
            for k in range(sides):
                self.face((a[k], a[k + 1], b[k + 1], b[k]), True)
        if caps:
            self.face(rings[0][:-1][::-1])
            self.face(rings[-1][:-1])

    def lathe(self, profile, sides, cell, centre=(0, 0, 0), smooth=True, cap=None, floor=None):
        """profile [(radius, z)] turned about Z, outside when it runs upwards. cap/floor: cell of a closing disc on top / below."""
        c, run = Vector(centre), [0.0]
        for (r0, a), (r1, b) in zip(profile[:-1], profile[1:]):
            run.append(run[-1] + math.hypot(r1 - r0, b - a))
        ring = [(math.cos(2 * math.pi * k / sides), math.sin(2 * math.pi * k / sides)) for k in range(sides + 1)]
        wide = max(p[0] for p in profile)
        flat = cell in ("hot", "coal", "stone") and max(p[1] for p in profile) - min(p[1] for p in profile) < 0.6 * wide      # a dish or disc: seen from above, no rings
        rings = [[self.v(c + Vector((radius * x, radius * y, z)), atlas(cell, .5 + .48 * x * radius / wide, .5 + .48 * y * radius / wide) if flat else atlas(cell, k / sides, 1 - way / max(run[-1], 1e-3)))
                  for k, (x, y) in enumerate(ring)] for (radius, z), way in zip(profile, run)]
        for a, b in zip(rings[:-1], rings[1:]):
            for k in range(sides):
                self.face((a[k], a[k + 1], b[k + 1], b[k]), smooth)
        for name, (radius, z), up in ((cap, profile[-1], True), (floor, profile[0], False)):
            if name:
                idx = [self.v(c + Vector((radius * x, radius * y, z)), atlas(name, 0.5 + 0.46 * x, 0.5 + 0.46 * y)) for x, y in ring[:-1]]
                self.face(idx if up else idx[::-1])

    def drum(self, a, b, profile, sides, cell, cap=None, floor=None):
        """A lathe whose axis runs from a to b; profile z counts from a."""
        a, b = Vector(a), Vector(b)
        self.push(Matrix.Translation(a) @ (b - a).to_track_quat("Z", "Y").to_matrix().to_4x4())
        self.lathe(profile, sides, cell, cap=cap, floor=floor)
        self.pop()

    def torus(self, centre, big, small, cell="iron", frame=None, sides=14, ring=6):
        self.push(at(*centre) @ (frame or I4))
        self.lathe([(big + small * math.cos(2 * math.pi * k / ring), small * math.sin(2 * math.pi * k / ring)) for k in range(ring + 1)], sides, cell)
        self.pop()

    def spokes(self, centre, radius, count, w, h, cell="iron", frame=None):
        """Spokes round the local Z axis of `frame`."""
        self.push(at(*centre) @ (frame or I4))
        for k in range(count):
            self.push(rot(360 * k / count, "Z"))
            self.box((radius / 2, 0, 0), (radius, w, h), cell, bevel=0.0)
            self.pop()
        self.pop()

    def sheet(self, rows, cols, point, weight, cell, s_span=(0.0, 1.0), t_span=(0.0, 1.0), slot=CLOTH):
        """Cloth or a light card: point(r, c), weight(r, c) with r, c 0..1; r runs down the cell."""
        was, self.slot, grid = self.slot, slot, []
        for i in range(rows + 1):
            r = i / rows
            grid.append([self.v(point(r, j / cols), atlas(cell, s_span[0] + (s_span[1] - s_span[0]) * j / cols, t_span[0] + (t_span[1] - t_span[0]) * r), weight(r, j / cols)) for j in range(cols + 1)])
        for i in range(rows):
            for j in range(cols):
                self.face((grid[i][j], grid[i][j + 1], grid[i + 1][j + 1], grid[i + 1][j]), True)
        self.slot = was

    def chain(self, a, c, sag=0.0, link=16, thick=2.6, weight=None):
        a, c = Vector(a), Vector(c)
        n = max(2, int((c - a).length / link))
        pts = [a.lerp(c, k / n) - Vector((0, 0, 4 * sag * (k / n) * (1 - k / n))) for k in range(n + 1)]
        for k, (p, q) in enumerate(zip(pts[:-1], pts[1:])):
            self.w = 1.0 if weight is None else weight((k + 0.5) / n)
            self.box((p + q) / 2, (thick * (2.8 if k % 2 else 1), thick * (1 if k % 2 else 2.8), (q - p).length * 1.16), "chain", (q - p).to_track_quat("Z", "Y").to_matrix().to_4x4(), 0.0)
        self.w = 1.0

    def rope(self, a, c, sag=0.0, radius=2.0, cell="rope", weight=None, parts=8, sides=5):
        a, c = Vector(a), Vector(c)
        self.tube([a.lerp(c, k / parts) - Vector((0, 0, 4 * sag * (k / parts) * (1 - k / parts))) for k in range(parts + 1)], radius, sides, cell, weight, False)

    def sparks(self, origin, count, cycles, speed, spread, direction=(0, 0, 1), size=3.8, seed=5, share=None):
        """Little crossed slivers that fly from `origin`. share: the point of the cycle at which they start (hammer blow); else spread over the cycle."""
        rng, state = random.Random(seed), self.keep()
        self.slot, self.glow = LIGHT, (M.SPARKLE, 0.0)
        for _ in range(count):
            way = (Vector(direction).normalized() + Vector([rng.gauss(0, spread) for _ in range(3)])).normalized()
            o = Vector(origin) + Vector([rng.uniform(-3, 3) for _ in range(3)])
            self.move(M.SPARK, o, way, speed * rng.uniform(0.45, 1.15), cycles, rng.random() if share is None else (1.0 - share - rng.uniform(0, 0.03)) % 1.0)
            first = way.orthogonal().normalized()
            for a in (first, way.cross(first)):
                q = [o - way * size * 1.9 - a * size * .5, o + way * size * 1.9 - a * size * .5, o + way * size * 1.9 + a * size * .5, o - way * size * 1.9 + a * size * .5]
                self.face([self.v(p, atlas("spark", float(n in (1, 2)), float(n > 1))) for n, p in enumerate(q)])
        self.back(state)

    def lamp_shade(self, centre, radius=20, frame=None, bulb=True, phase=0.0, sides=12):
        """Enamel shade, open below, with a bulb; centre = top of the shade."""
        self.push(at(*centre) @ (frame or I4))
        glow, R = self.glow, radius
        self.light()
        self.lathe([(R, -R * .62), (R * .92, -R * .52), (R * .42, -R * .16), (R * .20, -R * .08), (R * .20, R * .16)], sides, "shade", cap="steel")
        self.lathe([(R * .20, -R * .10), (R * .42, -R * .19), (R * .90, -R * .55), (R * .99, -R * .63)], sides, "white")
        if bulb:
            self.light(M.BULB, phase)
            self.lathe([(0.5, -R * .62), (R * .16, -R * .54), (R * .19, -R * .40), (R * .09, -R * .22)], 8, "bulb")
            self.light(M.CONE, phase)
            slot, self.slot = self.slot, LIGHT
            self.lathe([(R * 4.6, -R * 8.2), (R * 2.7, -R * 4.6), (R * .95, -R * .75)], sides, "beam")
            self.slot = slot
        self.glow = glow
        self.pop()

    def moths(self, centre, count, reach, seed=3):
        rng, state = random.Random(seed), self.keep()
        self.slot = CLOTH
        self.light()
        for _ in range(count):
            p, size = Vector(centre) + Vector([rng.uniform(-.3, .3) * reach for _ in range(3)]), rng.uniform(3.4, 5.2)
            self.orbit(p, reach * rng.uniform(0.35, 0.7), rng.choice((7, 9, 10, 12, 13)), rng.uniform(0, 6.2), size * 0.7)
            for side in (-1, 1):
                q = ((-size, 0), (size, 0), (size, side * size * 1.3), (-size, side * size * 1.3))
                self.face([self.v(p + Vector((x, y, 0)), atlas("moth", 0.5 + 0.5 * y / (size * 1.3), 0.5 - 0.5 * x / size), abs(y) / (size * 1.3)) for x, y in q][::side])
        self.back(state)

    def card(self, centre, size, piece, cell, r=None):
        """One of the 16 pieces (column, row) of a card field."""
        q = ((-size, -size, .02, .98), (size, -size, .98, .98), (size, size, .98, .02), (-size, size, .02, .02))
        self.face([self.v(Vector(centre) + ((r or I4) @ Vector((x, y, 0))), atlas(cell, (piece[0] + s) / 4, (piece[1] + t) / 4)) for x, y, s, t in q])

    def hull(self, centre, size, r=None):
        self.hulls.append((self.x @ at(*centre) @ (r or I4), Vector(size)))

    # ---- lower detail
    def lod(self, share, suffix):
        """The same object without its smallest parts; each kind of motion and each material keeps at least one part."""
        parent = list(range(len(self.verts)))

        def root(i):
            while parent[i] != i:
                parent[i] = parent[parent[i]]
                i = parent[i]
            return i
        seen = {}
        for i, v in enumerate(self.verts):                                                    # boxes are loose faces: join what touches and moves alike
            key = (round(v[0].x, 2), round(v[0].y, 2), round(v[0].z, 2), v[2])
            parent[root(i)] = root(seen.setdefault(key, i))
        for idx, _s, _m in self.faces:
            for i in idx[1:]:
                parent[root(i)] = root(idx[0])
        parts = {}
        for f in self.faces:
            parts.setdefault(root(f[0][0]), []).append(f)

        def rank(faces):
            pts = [self.verts[i][0] for f in faces for i in f[0]]
            size = sorted(max(p[k] for p in pts) - min(p[k] for p in pts) for k in range(3))
            return (size[2] * (size[1] + 3)) / max(1, sum(len(f[0]) - 2 for f in faces)) ** 0.5
        want, have, chosen, kinds = share * sum(len(f[0]) - 2 for f in self.faces), 0, [], set()
        for g in sorted(parts.values(), key=rank, reverse=True):
            n, key = sum(len(f[0]) - 2 for f in g), (g[0][1], self.verts[g[0][0][0]][2][0])
            if have + n <= want or key not in kinds:
                chosen, have = chosen + g, have + n
                kinds.add(key)
        used = sorted({i for f in chosen for i in f[0]})
        new = {i: k for k, i in enumerate(used)}
        low = Mesh(self.name + suffix)
        low.verts = [self.verts[i] for i in used]
        low.faces = [([new[i] for i in f[0]], f[1], f[2]) for f in chosen]
        return low

    # ---- to Blender
    def build(self):
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata([v[0] for v in self.verts], [], [f[0] for f in self.faces])
        slots = sorted({f[1] for f in self.faces})
        for s in slots:
            name = "VEL_LIV_" + SLOTS[s]
            mesh.materials.append(bpy.data.materials.get(name) or bpy.data.materials.new(name))
        for poly, f in zip(mesh.polygons, self.faces):
            poly.material_index, poly.use_smooth = slots.index(f[1]), f[2]
        for n in LAYERS:
            mesh.uv_layers.new(name=n)
        layers = [mesh.uv_layers[n] for n in LAYERS]                                           # fetched after all exist: adding one moves the others
        for loop in mesh.loops:
            _co, uv, (kind, piv, axis, amount, cycles, phase), w, glow = self.verts[loop.vertex_index]
            ax, ay, az = axis[0], -axis[1], axis[2]
            yaw = math.degrees(math.atan2(ay, ax)) if abs(ax) + abs(ay) > 1e-5 else 0.0
            data = (uv, glow, (kind, w), (piv[0], -piv[1]), (piv[2], amount), (cycles, phase), (yaw, math.degrees(math.asin(max(-1, min(1, az))))))
            for layer, value in zip(layers, data):
                layer.data[loop.index].uv = value
        bm = bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.calc_area() < 1e-4], context="FACES")
        bm.to_mesh(mesh)
        bm.free()
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        return obj
