"""Mesh and map helpers of the fire baskets of Ger_Velbert (Blender 4.0, numpy only, metres, Z up).

A Piece collects vertices, faces, a surface kind per face and a rest position per vertex (the shape before it was bent, tilted or torn),
so paint, rust and stencils follow the metal. atlas() unwraps all pieces together and writes per texel: rest position, position, normal,
kind and occlusion. dth_paint.py makes base colour, normal and ORM from that.
"""
import math

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree


VOTES = {}


class Piece:
    def __init__(self, name):
        self.name, self.p, self.rest, self.f, self.kind = name, [], [], [], []

    def add(self, points, faces, kind, rest=None):
        base = len(self.p)
        self.p += [tuple(map(float, q)) for q in points]
        self.rest += [tuple(map(float, q)) for q in (points if rest is None else rest)]
        self.f += [tuple(base + i for i in face) for face in faces]
        self.kind += [kind] * len(faces)
        return base

    def box(self, a, b, wide, high, kind, up=(0, 0, 1), chamfer=0.0):
        """A bar from a to b; chamfer cuts the four long edges."""
        a, b = np.asarray(a, float), np.asarray(b, float)
        along = (b - a) / np.linalg.norm(b - a)
        side = np.cross(along, up)
        if np.linalg.norm(side) < 1e-3:
            side = np.cross(along, (1, 0, 0))
        side /= np.linalg.norm(side)
        top = np.cross(side, along)
        w, h, c = wide / 2, high / 2, chamfer
        ring = [(w - c, -h), (w, -h + c), (w, h - c), (w - c, h), (-w + c, h), (-w, h - c), (-w, -h + c), (-w + c, -h)] if c else \
            [(w, -h), (w, h), (-w, h), (-w, -h)]
        n = len(ring)
        points = [end + side * x + top * y for end in (a, b) for x, y in ring]
        faces = [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)] + [tuple(range(n - 1, -1, -1)), tuple(range(n, 2 * n))]
        self.add(points, faces, kind)

    def lathe(self, profile, segments, kinds, axis="x", start=0.0):
        """profile: (along, radius) from low to high along; kinds: one per ring gap. Radius 0 closes an end."""
        points, faces, kind = [], [], []
        for x, r in profile:
            for s in range(segments):
                a = start + 2 * math.pi * s / segments
                points.append((x, r * math.cos(a), r * math.sin(a)) if axis == "x" else (r * math.cos(a), r * math.sin(a), x))
        for i in range(len(profile) - 1):
            (x0, r0), (x1, r1) = profile[i], profile[i + 1]
            is_washer = min(r0, r1) > .3 and abs(x1 - x0) < .5 * abs(r1 - r0)      # as one island it would waste its whole middle
            if is_washer:
                arc = max(2, segments // 6)
                for first in range(0, segments, arc):
                    last = min(first + arc, segments)
                    base = len(points)
                    points += [points[row * segments + s % segments] for row in (i, i + 1) for s in range(first, last + 1)]
                    m = last - first + 1
                    for j in range(m - 1):
                        q = (base + j, base + j + 1, base + m + j + 1, base + m + j)
                        faces.append(q if axis == "z" else q[::-1])
                        kind.append(kinds[i] if isinstance(kinds, (list, tuple)) else kinds)
                continue
            for s in range(segments):
                q = (i * segments + s, i * segments + (s + 1) % segments, (i + 1) * segments + (s + 1) % segments, (i + 1) * segments + s)
                faces.append(q if axis == "z" else q[::-1])
                kind.append(kinds[i] if isinstance(kinds, (list, tuple)) else kinds)
        base = len(self.p)
        self.p += points
        self.rest += points
        self.f += [tuple(base + i for i in f) for f in faces]
        self.kind += kind

    def moved(self, matrix, name=None):
        out = Piece(name or self.name)
        q = np.asarray(self.p) @ np.asarray(matrix)[:3, :3].T + np.asarray(matrix)[:3, 3]
        out.p, out.rest, out.f, out.kind = [tuple(v) for v in q], list(self.rest), list(self.f), list(self.kind)
        return out


def turn(axis, degrees, at=(0, 0, 0)):
    a = math.radians(degrees)
    c, s = math.cos(a), math.sin(a)
    m = np.eye(4)
    i, j = {"x": (1, 2), "y": (2, 0), "z": (0, 1)}[axis]
    m[i, i], m[i, j], m[j, i], m[j, j] = c, -s, s, c
    m[:3, 3] = at
    return m


def face_out(bm, given=None, rays=20, seed=3):
    """Turns every part so that its faces look at the open side: the game draws only front faces, Blender both, so nobody sees the fault here.
    Inside a part neighbours are made to agree; then rays from both sides vote (more of them get away on the outside, also for the inner wall
    of a tube that is open at an end). given: the votes of a sister mesh with the same faces. Returns the votes."""
    bm.faces.ensure_lookup_table()
    bm.verts.ensure_lookup_table()
    part, parts = {}, []
    for f in bm.faces:
        if f.index in part:
            continue
        part[f.index], members, todo = False, [f.index], [f]                     # value: turned against its first face
        while todo:
            a = todo.pop()
            for l in a.loops:
                for m in l.edge.link_loops:
                    b = m.face
                    if b.index in part or len(l.edge.link_faces) != 2:
                        continue
                    part[b.index] = part[a.index] != (m.vert == l.vert)
                    members.append(b.index)
                    todo.append(b)
        parts.append(members)
    votes = given
    if votes is None:
        tree, r, votes = BVHTree.FromBMesh(bm), np.random.default_rng(seed), []
        ball = r.normal(size=(rays, 3))
        ball /= np.linalg.norm(ball, axis=1)[:, None]
        for members in parts:
            area = np.array([bm.faces[i].calc_area() for i in members])
            pick = members if len(members) <= 24 else r.choice(members, 24, p=area / area.sum())
            score = 0.0
            for i in pick:
                f = bm.faces[i]
                n, c = f.normal * (-1 if part[i] else 1), f.calc_center_median()
                if n.length < .5:
                    continue
                for side in (1, -1):
                    for d in ball:
                        d = Vector(d + np.array(n) * side * 1.02).normalized()
                        hit = tree.ray_cast(c + n * side * .0015, d)
                        score += side * f.calc_area() * (min(hit[3], 2.0) * .05 if hit[0] is not None else 1.0 if d.z > -.05 else 0)      # not down: heaps have no floor
            votes.append(score < 0)
    if len(votes) != len(parts):
        raise RuntimeError("sister mesh has other parts")
    for members, vote in zip(parts, votes):
        for i in members:
            if part[i] != vote:
                bm.faces[i].normal_flip()
    return votes


def face_out_mesh(mesh):
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(mesh)
    face_out(bm)
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def to_object(piece, smooth=40, votes=None):
    mesh = bpy.data.meshes.new(piece.name)
    mesh.from_pydata(piece.p, [], piece.f)
    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    layer = mesh.attributes.new("kind", "INT", "FACE")
    layer.data.foreach_set("value", piece.kind)
    layer = mesh.attributes.new("rest", "FLOAT_VECTOR", "POINT")
    layer.data.foreach_set("vector", np.asarray(piece.rest, np.float32).ravel())
    obj = bpy.data.objects.new(piece.name, mesh)
    bpy.context.collection.objects.link(obj)
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bmesh.ops.triangulate(bm, faces=bm.faces)
    VOTES[piece.name] = face_out(bm, votes)
    bm.to_mesh(mesh)
    bm.free()
    mesh.use_auto_smooth, mesh.auto_smooth_angle = True, math.radians(smooth)
    mesh.update()
    return obj


def select(objects):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objects:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]


def unwrap(objects, margin):
    for o in objects:
        if not o.data.uv_layers:
            o.data.uv_layers.new(name="UVMap")
    select(objects)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=margin, area_weight=0.3, correct_aspect=False, scale_to_bounds=False)
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.average_islands_scale()
    bpy.ops.uv.pack_islands(rotate=True, rotate_method="ANY", scale=True, margin_method="FRACTION", margin=margin, shape_method="CONCAVE")
    bpy.ops.object.mode_set(mode="OBJECT")


def texel_maps(objects, size, ao_size=320, rays=28, ao_reach=0.7, shared=()):
    """Rasterises the UV layout. shared: names whose texels are those of another piece (same UV), left out here."""
    out = {k: np.zeros((size, size, n), np.float32) for k, n in (("rest", 3), ("pos", 3), ("nor", 3), ("ao", 1))}
    out["kind"], out["piece"] = np.full((size, size), -1, np.int16), np.full((size, size), -1, np.int16)
    scale = []
    for number, o in enumerate(objects):
        if o.name in shared:
            continue
        mesh = o.data
        mesh.calc_loop_triangles()
        mesh.calc_normals_split()
        co = np.array([v.co[:] for v in mesh.vertices], np.float32)
        rest = np.array([v.vector[:] for v in mesh.attributes["rest"].data], np.float32)
        uv = np.array([l.uv[:] for l in mesh.uv_layers[0].data], np.float32)
        nor = np.array([l.normal[:] for l in mesh.loops], np.float32)
        kinds = [d.value for d in mesh.attributes["kind"].data]
        for t in mesh.loop_triangles:
            v, l = list(t.vertices), list(t.loops)
            p = np.stack([uv[l][:, 0] * size - .5, (1 - uv[l][:, 1]) * size - .5], 1)
            lo, hi = np.maximum(np.floor(p.min(0)).astype(int) - 1, 0), np.minimum(np.ceil(p.max(0)).astype(int) + 2, size)
            d = (p[1, 0] - p[0, 0]) * (p[2, 1] - p[0, 1]) - (p[2, 0] - p[0, 0]) * (p[1, 1] - p[0, 1])
            if abs(d) < 1e-6 or np.any(hi <= lo):
                continue
            area = np.linalg.norm(np.cross(co[v[1]] - co[v[0]], co[v[2]] - co[v[0]]))
            if area > 1e-8:
                scale.append((math.sqrt(abs(d) / area), area))
            x, y = np.meshgrid(np.arange(lo[0], hi[0]), np.arange(lo[1], hi[1]))
            b = ((p[1, 0] - x) * (p[2, 1] - y) - (p[2, 0] - x) * (p[1, 1] - y)) / d
            c = ((p[2, 0] - x) * (p[0, 1] - y) - (p[0, 0] - x) * (p[2, 1] - y)) / d
            w = np.stack([b, c, 1 - b - c], -1)
            slack = 0.75 / max(math.sqrt(abs(d)), 1.0)
            inside = w.min(-1) > -slack
            if not inside.any():
                continue
            yy, xx, w = y[inside], x[inside], np.clip(w[inside], 0, 1)
            w /= w.sum(-1, keepdims=True)
            out["rest"][yy, xx], out["pos"][yy, xx], out["nor"][yy, xx] = w @ rest[v], w @ co[v], w @ nor[l]
            out["kind"][yy, xx], out["piece"][yy, xx] = kinds[t.polygon_index], number
        occlusion(o, out, number, size, ao_size, rays, ao_reach)
    s = np.array(scale)
    out["px_per_m"] = float((s[:, 0] * s[:, 1]).sum() / s[:, 1].sum())
    return out


def occlusion(o, out, number, size, ao_size, rays, reach):
    """Few rays on a coarse grid; dth_paint.py smooths it. The ground (z = 0) shades too."""
    tree = BVHTree.FromPolygons([v.co[:] for v in o.data.vertices], [p.vertices[:] for p in o.data.polygons])
    r = np.random.default_rng(5)
    ball = r.normal(size=(rays, 3))
    ball /= np.linalg.norm(ball, axis=1)[:, None]
    step = size // ao_size
    where = np.argwhere(out["piece"][::step, ::step] == number) * step
    for y, x in where:
        n = out["nor"][y, x]
        n = n / max(np.linalg.norm(n), 1e-6)
        start = out["pos"][y, x] + n * 0.006
        hits = 0.0
        for d in ball:
            d = d + n * 1.02
            d = d / np.linalg.norm(d)
            found = tree.ray_cast(Vector(start), Vector(d), reach)
            if found[0] is not None:
                hits += 1.0 - 0.6 * found[3] / reach
            elif d[2] < 0 and start[2] > 0 and start[2] / -d[2] < reach:
                hits += .7
        out["ao"][y:y + step, x:x + step] = 1 - hits / rays


def export(path, obj, hulls=()):
    select([obj, *hulls])
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"MESH"}, global_scale=1.0, apply_unit_scale=True,
                             apply_scale_options="FBX_SCALE_ALL", axis_forward="X", axis_up="Z", mesh_smooth_type="OFF", use_tspace=False,
                             colors_type="LINEAR", add_leaf_bones=False, bake_anim=False)


def tris(obj):
    obj.data.calc_loop_triangles()
    return len(obj.data.loop_triangles)
