"""Game meshes of the glass test (SM_PDG_*), made from the unit sketches in Saved/PurpleFaction/concepts.

    blender --background --factory-startup -t 3 --python generate_glass_models.py -- Crawler|CrawlerToday|Ram|Growth [--draft] [--no-preview]

The sketch scripts run unchanged; their strand / sculpt / plate calls are caught and rebuilt here as light game geometry with a fine
copy to bake from. Output in Saved/PurpleFaction/glass_test/models: FBX/, Textures/ (T_PDG_<name>_N, _M), Work/ (json, blend), Previews/.
Vertex colour: R swell weight, G vessel, B occlusion, A growth order. UV0 = one atlas for all slots except Glass; UV1, UV2 = empty second shape.
Mask: R occlusion, G vessel, B light, no alpha (so the bone instance sets BoneFromAlpha = 1).
"""
import json
import math
import os
import random
import sys
import time

sys.dont_write_bytecode = True
ROOT = "D:/UE5Projects/RTS_Survival/"
SKETCH = ROOT + "Saved/PurpleFaction/concepts/"
OUT = ROOT + "Saved/PurpleFaction/glass_test/models/"
FBX, TEX, WORK, SHOTS = (OUT + d for d in ("FBX/", "Textures/", "Work/", "Previews/"))
for folder in (FBX, TEX, WORK, SHOTS):
    os.makedirs(folder, exist_ok=True)
sys.path[:0] = [SKETCH, "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisOrganisms"]

import bmesh
import bpy
import numpy as np
from mathutils import Vector

import organism_lib as lib
from organism_lib import Noise, smoothstep

ARGS = sys.argv[sys.argv.index("--") + 1:]
NAME, DRAFT = ARGS[0], "--draft" in ARGS
SLOTS = {"Crawler": ["Flesh", "Glass", "Bone"], "CrawlerToday": ["Flesh", "Bone"], "Ram": ["Flesh", "Plate", "Bone", "Wound"], "Growth": ["Flesh"]}[NAME]
RealBody = lib.Body
HEAD = {}                                                                       # centre and half axes of the glass head, metres, Blender axes


# ------------------------------------------------------------------------------------------------ the sketches
def sketch_names(path, cut):
    """Runs a sketch script up to its render call and returns its names."""
    source = open(path, encoding="utf-8").read()
    assert cut in source, "%s has changed" % path
    sys.path.insert(0, os.path.dirname(path))
    env = {"__file__": path, "__name__": "sketch"}
    exec(compile(source.split(cut)[0], path, "exec"), env)
    return env


def catch(env, **new):
    """Puts own functions in place of the sketch's, in every module that holds the name."""
    holders = [env] + [vars(m) for m in list(sys.modules.values()) if (getattr(m, "__file__", None) or "").replace("\\", "/").startswith(SKETCH)]
    for names in holders:
        for key, value in new.items():
            if key in names:
                names[key] = value


def finer(voxel, lo=None, hi=None):
    """The sketch's sculpting grid, with my own cell size and room for the limbs."""
    lib.Body = lambda a, b, _voxel, seed=1: RealBody(lo or a, hi or b, voxel, seed)


# ------------------------------------------------------------------------------------------------ surface
def skin_detail(p, scale, seed):
    """Fine skin of the nests (detail() of generate_organisms.py): folds, vessels, nodules. Height in metres and vessel mask."""
    big, fine = Noise(seed, 0.55 / scale, 2), Noise(seed + 1, 1.15 / scale, 2)
    clump, fold, knob = Noise(seed + 2, 0.35 / scale, 1), Noise(seed + 3, 1.0 / scale, 2, stretch=(1, 1, 3.5)), Noise(seed + 4, 2.6 / scale, 1)
    keep = np.clip(0.55 + 0.6 * clump(p), 0, 1)
    main = np.clip((1 - np.abs(big(p)) - 0.86) / 0.14, 0, 1) ** 1.3
    thin = np.clip((1 - np.abs(fine(p)) - 0.88) / 0.12, 0, 1) ** 1.3 * keep
    nodules = np.clip((knob(p) - 0.75) / 0.9, 0, 1) * keep
    height = scale * (0.055 * main + 0.028 * thin + 0.045 * nodules + 0.035 * np.abs(fold(p)))
    return height, np.clip(main + 0.6 * thin, 0, 1)


def ropes(p, width, seed):
    """Winding vessels side by side, as on the ground cover: 1 on the back of a rope, 0 in the groove between two."""
    warp = np.stack([Noise(seed + k, .35 / width / 6, 1)(p) for k in range(3)], -1) * width * 1.6
    a, b = Noise(seed + 5, .16 / width, 1)(p + warp), Noise(seed + 6, .21 / width, 1)(p - warp)
    one, two = np.clip(1 - np.abs(a) / .42, 0, 1), np.clip(1 - np.abs(b) / .30, 0, 1)
    return np.maximum(np.sqrt(one * (2 - one)), .8 * np.sqrt(two * (2 - two)))


def attribute(obj, name, values):
    a = obj.data.attributes.get(name) or obj.data.attributes.new(name, "FLOAT", "POINT")
    a.data.foreach_set("value", np.broadcast_to(np.asarray(values, np.float32), len(obj.data.vertices)).copy())


def read(obj, name):
    out = np.zeros(len(obj.data.vertices), np.float32)
    if name in obj.data.attributes:
        obj.data.attributes[name].data.foreach_get("value", out)
    return out


class Piece:
    """One part: a light mesh for the game and a fine one to bake from (masks: hollow 0..1, vessel, light)."""

    def __init__(self, slot, low, high, hollow=1.0, vessel=0.0, light=0.0, vess=0.0, order=0.0, swell=0.0, unwrap=True):
        self.slot, self.low, self.high, self.unwrap = slot, low, high, unwrap
        count = len(high.data.vertices)
        rows = [np.broadcast_to(np.asarray(v, np.float32), count) for v in (hollow, vessel, light, 1.0)]
        lib.point_colour(high, "Masks", np.stack(rows, -1))
        low.data.attributes.new("slot", "INT", "FACE").data.foreach_set("value", np.full(len(low.data.polygons), SLOTS.index(slot), np.int32))
        for key, value in (("vess", vess), ("order", order), ("swell", swell)):
            attribute(low, key, value)


def flesh_body(body, tris, scale, seed, order, swell=0.0, keep=None, detail=1.0, soft=None, rope=(.05, .012), stretch=1.0):
    """A sculpted body: the same grid gives the game mesh (reduced) and the fine one (with the skin of the nests)."""
    body.flush_vessels()
    body.keep_share = 0.004
    points, quads = body.mesh(keep)
    low = lib.new_object("low", points, quads)
    lib.reduce_to(low, tris)
    points, quads = body.mesh()
    high = lib.new_object("high", points, quads)
    lib.subdivide(high)
    p, n = lib.coords(high), lib.normals(high)
    laid = np.clip(body.sample(body.vess, p), 0, 1)
    height, skin = skin_detail(p, scale, seed)
    laid_rope = ropes(p, rope[0], seed + 70) * (1 - .7 * laid)
    height, skin = height + rope[1] * laid_rope, np.maximum(skin, .7 * smoothstep(.55, .95, laid_rope))
    if soft is not None:
        height = height * soft(p)
    lib.set_coords(high, p + n * (height * (1 - 0.6 * laid) * detail)[:, None])
    q = lib.coords(low)
    piece = Piece("Flesh", low, high, .60 + .40 * np.maximum(smoothstep(0, .6, laid_rope), laid), np.maximum(laid, skin * .75), 0.0,
                  np.clip(body.sample(body.vess, q), 0, 1), order(q), swell(q) if callable(swell) else swell)
    if stretch != 1.0:
        for o in (low, high):
            lib.set_coords(o, lib.coords(o) * stretch)
    return piece


# ------------------------------------------------------------------------------------------------ tubes
def spread(points, radii, count):
    """Smooth path (Catmull-Rom) through the points with count stations, evenly spaced along the length."""
    p = [np.asarray(q, float) for q in points]
    p = [2 * p[0] - p[1]] + p + [2 * p[-1] - p[-2]]
    fine = []
    for i in range(len(p) - 3):
        a, b, c, d = p[i:i + 4]
        for t in np.linspace(0, 1, 24, endpoint=False):
            fine.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    fine.append(p[-2])
    fine = np.array(fine)
    along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(fine, axis=0), axis=1))])
    r = np.interp(np.arange(len(fine)) / 24.0, np.arange(len(radii)), np.asarray(radii, float))
    at = np.linspace(0, along[-1], count)
    return np.stack([np.interp(at, along, fine[:, k]) for k in range(3)], -1), np.interp(at, along, r), along[-1]


def loft(path, radius, sides, length, turn=0.0):
    """Tube with a strip of UV space of its own true size. Returns object, share along (per vertex), angle round (per vertex)."""
    count = len(path)
    tangent = np.gradient(path, axis=0)
    tangent /= np.linalg.norm(tangent, axis=1)[:, None]
    side = np.cross(tangent[0], [0, 0, 1.0] if abs(tangent[0][2]) < .9 else [1.0, 0, 0])
    points = []
    angles = np.arange(sides) / sides * math.tau + turn
    for k in range(count):
        side = side - tangent[k] * np.dot(side, tangent[k])
        side /= np.linalg.norm(side)
        up = np.cross(tangent[k], side)
        points.append(path[k] + (np.cos(angles)[:, None] * side + np.sin(angles)[:, None] * up) * radius[k])
    points = np.concatenate(points)
    j, k = np.meshgrid(np.arange(sides), np.arange(count - 1))
    j, k = j.ravel(), k.ravel()
    faces = np.stack([k * sides + j, k * sides + (j + 1) % sides, (k + 1) * sides + (j + 1) % sides, (k + 1) * sides + j], -1)
    obj = lib.new_object("tube", points, faces)
    wide = math.tau * float(np.mean(radius))
    uv = np.stack([np.stack([j, j + 1, j + 1, j], -1) / sides * wide, np.stack([k, k, k + 1, k + 1], -1) / (count - 1) * length], -1)
    obj.data.uv_layers.new(name="UVMap").data.foreach_set("uv", uv.astype(np.float32).ravel())
    return obj, np.repeat(np.linspace(0, 1, count), sides), np.tile(angles, count)


def tube(slot, points, radii, rings, sides, relief, order=(0, 1), light=0.0, seed=1):
    """relief(p, share, angle, radius) -> height (m), hollow, vessel of the fine copy."""
    path, r, length = spread(points, radii, rings)
    low, share, _ = loft(path, r, sides, length)
    path, r, length = spread(points, radii, max(40, int(length / .012)))
    high, s, a = loft(path, r, 40, length)
    p, n = lib.coords(high), lib.normals(high)
    height, hollow, vessel = relief(p, s, a, np.repeat(r, 40))
    lib.set_coords(high, p + n * np.asarray(height, np.float32)[:, None])
    return Piece(slot, low, high, hollow, vessel, light(s) if callable(light) else light, 0.0, order[0] + (order[1] - order[0]) * share, 0.0, unwrap=False)


def horn_relief(dark=0.18, seed=1, grooves=5):
    """Horn: black root, long grooves, growth rings; pale where it is worn."""
    grain = Noise(seed, 9.0, 2)

    def relief(p, s, a, r):
        g = np.sin(grooves * a + 1.3 * np.sin(s * 5 + seed)) * .5 + .5
        ring = np.abs(np.sin(s * 17 + .6 * np.sin(a * 2 + seed) + grain(p) * .7)) ** 3
        height = r * (-.10 * g ** 4 - .03 * ring)
        pale = smoothstep(dark * .25, dark + .12, s + .05 * grain(p) + .03 * np.sin(a * 3))
        return height, np.clip((.36 + .64 * pale) * (1 - .22 * g ** 4) * (1 - .06 * ring), 0, 1), 0 * s
    return relief


def skin_relief(scale, seed):
    def relief(p, s, a, r):
        height, vessel = skin_detail(p, scale, seed)
        return np.minimum(height, r * .2), 1 + 0 * s, vessel * .75
    return relief


# ------------------------------------------------------------------------------------------------ glass head
def icosahedron(centre, half):
    """Corners and faces, outward winding. Same corners as Blender's icosphere, which the sketch uses."""
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=1, radius=1)
    bm.verts.ensure_lookup_table()
    v = np.array([q.co for q in bm.verts]) * half + centre
    f = np.array([[q.index for q in t.verts] for t in bm.faces])
    e = [(v[a.verts[0].index], v[a.verts[1].index]) for a in bm.edges]
    bm.free()
    a, b, c = v[f[:, 0]], v[f[:, 1]], v[f[:, 2]]
    n = np.cross(b - a, c - a)
    n /= np.linalg.norm(n, axis=1)[:, None]
    assert np.all(np.einsum("ij,ij->i", n, a - centre) > 0)
    return v, f, e, n, np.einsum("ij,ij->i", n, a)


def inside_depth(p, planes):
    """Distance under the flat faces: positive = inside the glass."""
    n, d = planes
    out = np.full(len(p), -1e9)
    for k in range(len(n)):
        out = np.maximum(out, p @ n[k] - d[k])
    return -out


def glass_shell(centre, half, soft):
    """The closed head: twenty flat panes with rounded edges. Every pane has one normal, only the edge strips bend."""
    v, f, _e, _n, _d = icosahedron(centre, half)
    bm = bmesh.new()
    corners = [bm.verts.new(q) for q in v]
    for t in f:
        bm.faces.new([corners[i] for i in t])
    bmesh.ops.bevel(bm, geom=bm.edges[:] + bm.verts[:], offset=soft, offset_type="OFFSET", segments=2, profile=0.5, affect="EDGES", clamp_overlap=True)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    assert all(len(e.link_faces) == 2 for e in bm.edges), "the glass is not closed"
    mesh = bpy.data.meshes.new("glass")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("glass", mesh)
    bpy.context.collection.objects.link(obj)
    p = lib.coords(obj)
    worst = 0.0
    for t in mesh.polygons:
        worst = max(worst, float(((p - np.array(t.center)) @ np.array(t.normal)).max()))
    print("GLASS verts %d tris %d, bulge over a face plane %.2f mm" % (len(p), len(mesh.polygons), worst * 1000))
    assert worst < .002, "the glass is not convex"
    lib.unwrap(obj, margin=.01, angle=20)
    return obj


def pane_normals(obj, slot):
    """Corner normals: a pane keeps its own direction, everything else stays smooth."""
    mesh = obj.data
    slots = np.zeros(len(mesh.polygons), np.int32)
    mesh.attributes["slot"].data.foreach_get("value", slots)
    wanted = np.zeros((len(mesh.vertices), 3))
    panes = 0
    for t in mesh.polygons:
        if slots[t.index] == slot and t.area > .03:
            panes += 1
            for i in t.vertices:
                wanted[i] = t.normal
    assert panes == 20, "%d panes" % panes
    for t in mesh.polygons:
        t.use_smooth = True
    mesh.use_auto_smooth, mesh.auto_smooth_angle = True, math.pi
    mesh.normals_split_custom_set_from_vertices([tuple(q) for q in wanted])       # a zero vector means: keep the smooth one


# ------------------------------------------------------------------------------------------------ bake, join, export
def join(objects):
    lib.only(objects[0], *objects[1:])
    if len(objects) > 1:
        bpy.ops.object.join()
    return bpy.context.view_layer.objects.active


def heal(normal, masks):
    """In deep creases a ray can meet the far wall and give a normal that points inward. Those points take the mean of their good neighbours."""
    wrong = normal[..., 2] < .56
    print("HEAL %.2f %% of the texture" % (wrong.mean() * 100))
    for data in (normal, masks):
        left = wrong.copy()
        for _ in range(200):
            if not left.any():
                break
            total, count = np.zeros_like(data), np.zeros(left.shape, np.float32)
            for axis, step in ((0, 1), (0, -1), (1, 1), (1, -1)):
                good = np.roll(~left, step, axis)
                total += np.roll(data, step, axis) * good[..., None]
                count += good
            ready = left & (count > 0)
            data[ready] = total[ready] / count[ready][:, None]
            left &= ~ready
    v = normal * 2 - 1
    normal[wrong] = (v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-6) * .5 + .5)[wrong]


def bake(high, low, size, moves, extrusion, reach, ao_distance, blockers):
    """Normal and masks with the pieces moved apart, so no ray meets a neighbour; the occlusion with everything in its place."""
    from PIL import Image
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device, scene.cycles.use_denoising = "CPU", False
    scene.world = scene.world or bpy.data.worlds.new("World")
    scene.world.light_settings.distance = ao_distance
    s = scene.render.bake
    s.use_selected_to_active, s.cage_extrusion, s.max_ray_distance = True, extrusion, reach
    s.margin, s.margin_type = max(6, size // 128), "EXTEND"
    target = bpy.data.materials.new("BakeTarget")
    target.use_nodes = True
    low.data.materials.clear()
    low.data.materials.append(target)
    high.data.materials.clear()
    high.data.materials.append(lib.emission_material("Source", "Masks"))
    out = {}
    home = {o: lib.coords(o).copy() for o in (low, high)}
    for kind, samples in (("NORMAL", 1), ("EMIT", 1), ("AO", 48)):
        for o in (low, high):
            lib.set_coords(o, home[o] + (moves[o] if kind != "AO" else 0))
        for o in blockers:
            o.hide_render = kind != "AO"
        image = bpy.data.images.new(kind, size, size, alpha=False, float_buffer=True)
        image.colorspace_settings.name = "Non-Color"
        node = target.node_tree.nodes.new("ShaderNodeTexImage")
        node.image = image
        target.node_tree.nodes.active = node
        scene.cycles.samples = samples
        lib.only(low, high)
        bpy.ops.object.bake(type=kind)
        data = np.empty(size * size * 4, np.float32)
        image.pixels.foreach_get(data)
        out[kind] = np.clip(data.reshape(size, size, 4)[::-1, :, :3], 0, 1)
        target.node_tree.nodes.remove(node)
        bpy.data.images.remove(image)
    normal = out["NORMAL"].copy()
    normal[..., 1] = 1 - normal[..., 1]                                          # Unreal's green points down
    masks = np.stack([out["AO"][..., 0] * out["EMIT"][..., 0], out["EMIT"][..., 1], out["EMIT"][..., 2]], -1)
    heal(normal, masks)
    for tag, data in (("N", normal), ("M", masks)):
        Image.fromarray((data * 255 + .5).astype(np.uint8), "RGB").save(TEX + "T_PDG_%s_%s.png" % (NAME, tag))
    low.data.materials.clear()
    print("BAKE normal blue %.0f, masks %s" % (normal[..., 2].mean() * 255, np.round(masks.mean((0, 1)), 2)))


def unwrap_charts(obj, cone=64, least=24):
    """Cuts a body into few large charts (faces that look about the same way) and unfolds each. Blender's own smart project leaves
    thousands of single triangles on reduced thin limbs."""
    import heapq
    mesh = obj.data
    normal = np.array([f.normal[:] for f in mesh.polygons])
    area = np.array([f.area for f in mesh.polygons])
    pairs = {}
    for f in mesh.polygons:
        for key in f.edge_keys:
            pairs.setdefault(key, []).append(f.index)
    near = [[] for _ in area]
    p = lib.coords(obj)
    for (a, b), fs in pairs.items():
        if len(fs) == 2:
            long = float(np.linalg.norm(p[a] - p[b]))
            near[fs[0]].append((fs[1], long))
            near[fs[1]].append((fs[0], long))
    chart = np.full(len(area), -1)
    limit, count = math.cos(math.radians(cone)), 0
    for seed in np.argsort(-area):
        if chart[seed] >= 0:
            continue
        mean, heap = normal[seed] * area[seed], [(0.0, int(seed))]
        while heap:
            _, f = heapq.heappop(heap)
            unit = mean / max(np.linalg.norm(mean), 1e-12)
            if chart[f] >= 0 or normal[f] @ unit < limit:
                continue
            chart[f] = count
            mean = mean + normal[f] * area[f]
            for g, _long in near[f]:
                if chart[g] < 0:
                    heapq.heappush(heap, (1 - normal[g] @ unit, g))
        count += 1
    for _ in range(60):                                                           # crumbs join the neighbour with the longest common border
        sizes = np.bincount(chart, minlength=count)
        small = [c for c in np.nonzero((sizes > 0) & (sizes < least))[0]]
        small.sort(key=lambda c: sizes[c])
        moved = 0
        members = {}
        for f, c in enumerate(chart):
            members.setdefault(c, []).append(f)
        for c in small:
            border = {}
            for f in members.get(c, []):
                for g, long in near[f]:
                    if chart[g] != c:
                        border[chart[g]] = border.get(chart[g], 0) + long
            if border:
                to = max(border, key=border.get)
                chart[members[c]] = to
                members.setdefault(to, []).extend(members.pop(c))
                moved += 1
        if not moved:
            break
    cut = {key for key, fs in pairs.items() if len(fs) == 2 and chart[fs[0]] != chart[fs[1]]}
    for e in mesh.edges:
        e.use_seam = tuple(e.key) in cut
    lib.only(obj)
    if not mesh.uv_layers:
        mesh.uv_layers.new(name="UVMap")
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.unwrap(method="ANGLE_BASED", fill_holes=True, margin=.001)
    bpy.ops.object.mode_set(mode="OBJECT")
    print("CHARTS", len(np.unique(chart)), "for", len(area), "triangles")


def overlap_share(obj):
    """Share of the used texture space that two triangles claim."""
    mesh = obj.data
    uv = np.empty(len(mesh.loops) * 2, np.float32)
    mesh.uv_layers[0].data.foreach_get("uv", uv)
    from PIL import Image, ImageDraw
    size, total = 2048, np.zeros((2048, 2048), np.uint8)
    uv = uv.reshape(-1, 2) * size
    for f in mesh.polygons:
        t = uv[f.loop_indices[:]]
        t = t.mean(0) + (t - t.mean(0)) * .92
        lo, hi = np.floor(t.min(0)).astype(int), np.ceil(t.max(0)).astype(int) + 1
        tile = Image.new("L", tuple(int(v) for v in np.maximum(hi - lo, 1)))
        ImageDraw.Draw(tile).polygon([tuple(q) for q in (t - lo).tolist()], fill=1)
        block = total[max(lo[1], 0):hi[1], max(lo[0], 0):hi[0]]
        block += np.asarray(tile)[:block.shape[0], :block.shape[1]]
    return float((total > 1).sum() / max((total > 0).sum(), 1))


def uv_report(obj, faces):
    """Metres that one UV unit covers, share of the square in use, and the worst stretch (ratio of the two directions)."""
    mesh = obj.data
    p = lib.coords(obj)
    uv = np.empty(len(mesh.loops) * 2, np.float32)
    mesh.uv_layers[0].data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2)
    corner = np.array([t.loop_indices[:] for t in mesh.polygons])[faces]
    index = np.array([t.vertices[:] for t in mesh.polygons])[faces]
    e1, e2 = p[index[:, 1]] - p[index[:, 0]], p[index[:, 2]] - p[index[:, 0]]
    u1, u2 = uv[corner[:, 1]] - uv[corner[:, 0]], uv[corner[:, 2]] - uv[corner[:, 0]]
    area, flat = np.linalg.norm(np.cross(e1, e2), axis=1) / 2, (u1[:, 0] * u2[:, 1] - u1[:, 1] * u2[:, 0]) / 2
    det = np.where(np.abs(flat) < 1e-12, 1e-12, flat * 2)[:, None]
    du, dv = (e1 * u2[:, 1:] - e2 * u1[:, 1:]) / det, (e2 * u1[:, :1] - e1 * u2[:, :1]) / det
    a, b, c = (du * du).sum(1), (du * dv).sum(1), (dv * dv).sum(1)
    root = np.sqrt(np.maximum((a - c) ** 2 + 4 * b * b, 0))
    ratio = np.sqrt((a + c + root) / np.maximum(a + c - root, 1e-9))
    order = np.argsort(ratio)
    heavy = np.cumsum(area[order]) / area.sum()
    return dict(metres_per_uv=float(math.sqrt(area.sum() / np.abs(flat).sum())), used=float(np.abs(flat).sum()), stretch_mid=float(ratio[order][np.searchsorted(heavy, .5)]),
                stretch_95=float(ratio[order][np.searchsorted(heavy, .95)]), area_m2=float(area.sum()), flipped=int((flat < 0).sum()))


def finish(pieces, size, extrusion, reach, ao, glass=None, ground=0.0, middle=False, cone=64):
    started = time.time()
    lows, highs = [q.low for q in pieces], [q.high for q in pieces]
    for q in pieces:
        lib.apply_modifier(q.low, "TRIANGULATE")
        if q.unwrap:
            unwrap_charts(q.low, cone)
    away = {o: np.zeros((len(o.data.vertices), 3), np.float32) + np.array([k * 9.0, 0, 0], np.float32) for group in (lows, highs) for k, o in enumerate(group)}
    # join() keeps the order of the selection only by name, so the move is kept as an attribute
    for o, m in away.items():
        attribute(o, "away", m[:, 0])
    low, high = join(lows), join(highs)
    lib.only(low)
    low.data.uv_layers.active_index = 0
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.average_islands_scale()
    bpy.ops.uv.pack_islands(rotate=True, margin_method="FRACTION", margin=.004 if size <= 1024 else .002, shape_method="CONCAVE")
    bpy.ops.object.mode_set(mode="OBJECT")
    for f in low.data.polygons:
        f.use_smooth = True
    moves = {o: np.stack([read(o, "away")] + [np.zeros(len(o.data.vertices), np.float32)] * 2, -1) for o in (low, high)}
    occlusion = np.ones(len(low.data.vertices), np.float32)
    report = uv_report(low, np.arange(len(low.data.polygons)))
    report["overlap"] = overlap_share(low)
    print("UV", {k: round(v, 2) for k, v in report.items()})
    high_count = lib.triangles(high)
    if not DRAFT:
        bake(high, low, size, moves, extrusion, reach, ao, [glass] if glass else [])
        occlusion = lib.sample_vertices(low, TEX + "T_PDG_%s_M.png" % NAME, 0)
    bpy.data.objects.remove(high)
    attribute(low, "ao", occlusion)
    if glass:
        glass.hide_render = False
        glass.data.attributes.new("slot", "INT", "FACE").data.foreach_set("value", np.full(len(glass.data.polygons), SLOTS.index("Glass"), np.int32))
        for key, value in (("ao", 1), ("order", .5), ("vess", 0), ("swell", 0)):
            attribute(glass, key, value)
        glass.data.uv_layers[0].name = low.data.uv_layers[0].name
        low = join([low, glass])
    low.name = low.data.name = "SM_PDG_" + NAME
    p = lib.coords(low)
    shift = np.array([-(p[:, 0].min() + p[:, 0].max()) / 2 if middle else 0, 0, ground - p[:, 2].min()], np.float32)
    lib.set_coords(low, p + shift)
    p = lib.coords(low)
    colour = np.clip(np.stack([read(low, "swell"), read(low, "vess"), read(low, "ao"), read(low, "order")], -1), 0, 1)
    lib.vertex_uv(low, "MorphXY", np.zeros((len(p), 2)))
    lib.vertex_uv(low, "MorphZ", np.zeros((len(p), 2)))
    lib.point_colour(low, "Weights", colour)
    for layer in [a.name for a in low.data.color_attributes if a.name != "Weights"]:
        low.data.color_attributes.remove(low.data.color_attributes[layer])
    low.data.uv_layers.active_index = 0
    slots = np.zeros(len(low.data.polygons), np.int32)
    low.data.attributes["slot"].data.foreach_get("value", slots)
    for m in list(bpy.data.materials):
        bpy.data.materials.remove(m)
    low.data.materials.clear()
    for slot in SLOTS:
        low.data.materials.append(bpy.data.materials.new(slot))
    low.data.polygons.foreach_set("material_index", slots)
    if glass:
        pane_normals(low, SLOTS.index("Glass"))
    low.data.update()
    lib.export_fbx(FBX + "SM_PDG_%s.FBX" % NAME, [low])
    cm = lambda v: [round(float(a) * 100, 2) for a in v]
    index = np.array([t.vertices[:] for t in low.data.polygons])
    parts = {}
    for k, slot in enumerate(SLOTS):
        q = p[np.unique(index[slots == k])]
        parts[slot] = dict(triangles=int((slots == k).sum()), min_cm=cm(q.min(0)), max_cm=cm(q.max(0)))
    record = dict(name="SM_PDG_" + NAME, triangles=len(index), vertices=len(p), high_triangles=high_count, slots=SLOTS, parts=parts, min_cm=cm(p.min(0)), max_cm=cm(p.max(0)),
                  texture=size, uv=report)
    if HEAD:
        c = np.array(HEAD["centre"]) + shift
        record["head"] = dict(centre_cm=cm(c), radii_cm=cm(HEAD["half"]), pane_share=round(HEAD["pane"], 4))     # Blender axes
    json.dump(record, open(WORK + "SM_PDG_%s.json" % NAME, "w"), indent=1)
    bpy.ops.wm.save_as_mainfile(filepath=WORK + "SM_PDG_%s.blend" % NAME, compress=True)
    print("BUILT %s: %d tris %s, high %d, size cm %s, z %.1f..%.1f, %.0f s" % (NAME, len(index), {k: v["triangles"] for k, v in parts.items()}, high_count,
          np.round((p.max(0) - p.min(0)) * 100), p[:, 2].min() * 100, p[:, 2].max() * 100, time.time() - started), flush=True)
    return low


# ------------------------------------------------------------------------------------------------ crawler (a T4 phage on legs)
def crawler(glass_head):
    env = sketch_names(SKETCH + "04_crawlers/crawlers.py", "\nwhich = sys.argv")
    strands, balls, bodies = [], [], []
    catch(env, strand=lambda pts, radii, mat, name="": strands.append((pts, radii, mat.name)), sculpt=lambda name, body, mat: bodies.append(body))
    real_solid = env["solid"]
    catch(env, solid=lambda kind, at, size, mat, rot=(0, 0, 0): balls.append((at, size)))
    finer(.0125, (-1.15, -1.15, .15), (1.15, 1.15, 3.15))
    env["phage"](0.0, 0, 1)
    lib.Body = RealBody
    for o in list(bpy.data.objects):                                              # the sketch's own head: built again below
        bpy.data.objects.remove(o)
    b = bodies[0]
    neck = 0.62 + 0.66
    size = 1.3 if glass_head else 1.0
    old = np.array([0, 0, neck + .5])
    half = np.array([.44, .44, .56]) * size
    centre = np.array([0, 0, neck - .06 + half[2]])                               # the lower corner stays where it was, in the neck
    _v, _f, edges, normals, offsets = icosahedron(centre, half)
    planes = (normals, offsets)
    if glass_head:
        HEAD.update(centre=centre, half=half, pane=float(np.mean(offsets - normals @ centre) / np.mean(half)))
    else:                                                                         # today's head: the same body in flesh, with its lumps and bumps
        s, g = b._box(centre - half - .1, centre + half + .1)
        d = np.full(np.broadcast_shapes(*(q.shape for q in g)), -10.0, np.float32)
        for n, o in zip(normals, offsets):
            d = -b._smin(-d, -(g[0] * n[0] + g[1] * n[1] + g[2] * n[2] - o), .05)
        b._put(s, d.astype(np.float32), .04, False)
    bone, pins = [], []
    for pts, radii, _mat in strands:
        pts = [np.array(q) for q in pts]
        if len(radii) == 3 and abs(radii[0] - .06) < 1e-6 and abs(radii[2] - .06) < 1e-6:      # a seam rib of the head
            pts = [centre + (q - old) * size for q in pts]
            path, r, _l = spread(pts, [q * size for q in ((.046, .023, .046) if glass_head else radii)], 9)
            b.tube(path, r, k=.026 if glass_head else .045, vess=.5)
        elif abs(radii[0] - .085) < 1e-6:                                         # upper leg
            path, r, _l = spread(pts, radii, 7)
            b.tube(path, r, k=.06, vess=.25)
        elif abs(radii[0] - .022) < 1e-6:                                         # whisker of the collar
            pins.append(("Flesh", pts, [q * 1.15 for q in radii], 5, 4, skin_relief(.12, 40)))
        elif abs(radii[0] - .055) < 1e-6:                                         # claw
            bone.append((pts, radii))
        else:                                                                     # injector pin
            pins.append(("Bone", pts, radii, 3, 5, horn_relief(.3, 3)))
    for at, extent in balls:
        at, r = np.array(at), np.array(extent) / 2
        knee = abs(extent[0] - .19) < 1e-6
        if knee:
            b.ellipsoid(at, r, k=.05)
        elif not glass_head:
            b.ellipsoid(centre + (at - old) * size, r, k=.03)
    for i in range(9):                                                            # a few vessels climb the tail
        a = i / 9 * math.tau
        b.vessel((.3 * math.cos(a), .3 * math.sin(a), .66), lambda p: (0, 0, 1), .55, .026, k=.03, branches=1, step=.05, wander=.35)
    reach = lambda p: np.clip(np.hypot(p[:, 0], p[:, 1]) / 1.3, 0, 1)
    keep = (lambda c: inside_depth(c, planes) < .012) if glass_head else None     # what lies inside the glass is never seen
    head_soft = lambda p: np.where(p[:, 2] > neck + .1, .55 if glass_head else 1.0, .8)
    pieces = [flesh_body(b, 6000 if glass_head else 6700, .26, 11, reach, keep=keep, soft=head_soft, rope=(.055, .013))]
    for n, (pts, radii) in enumerate(bone):
        pieces.append(tube("Bone", pts, radii, 10, 8, horn_relief(.10, n + 1), order=(.6, 1)))
    for slot, pts, radii, rings, sides, relief in pins:
        pieces.append(tube(slot, pts, radii, rings, sides, relief, order=(.1, .4)))
    glass = glass_shell(centre, half, .034) if glass_head else None
    return finish(pieces, 1024, .032, .10, .7, glass)


# ------------------------------------------------------------------------------------------------ ram (a Coleps in plates)
def plate(barrel, x0, x1, cols, c, twist, gap=.07, thick=.15):
    """One shield as a closed pillow: flat border low at the front, a rolled lip at the rear, the rim turned down into the skin."""
    a0 = c / cols * math.tau + math.pi / 2 - math.pi / cols
    da = gap / ((barrel.ry + barrel.rz) / 2)
    wide = .55                                                                    # metres across

    def surface(u, t, sink):
        corner = abs(2 * u - 1) ** 5 * .09
        x = x0 + gap / 2 + corner * (x1 - x0) + (x1 - x0 - gap - 2 * corner * (x1 - x0)) * t
        a = a0 + da / 2 + (math.tau / cols - da) * u + twist * x
        round_ = lambda s, w: math.sqrt(max(0.0, 1 - (1 - min(1.0, s / w)) ** 2))
        edge = round_(min(u, 1 - u) * wide, .10) * round_(t * (x1 - x0), .06) * round_((1 - t) * (x1 - x0), .13)
        lip = .022 * math.exp(-((t * (x1 - x0) - .055) / .045) ** 2)
        lift = .02 + (thick * (1 - .45 * t) + lip + .04 * math.sin(math.pi * u)) * edge
        return np.array(barrel.at(x, a, lift - sink))

    def grid(us, ts):
        """Top as a grid, then two rings that go down into the skin."""
        nu, nt = len(us), len(ts)
        points = [surface(u, t, 0) for t in ts for u in us]
        faces = [(i * nu + j, (i + 1) * nu + j, (i + 1) * nu + j + 1, i * nu + j + 1) for i in range(nt - 1) for j in range(nu - 1)]
        border = [(j, 0) for j in range(nu - 1)] + [(nu - 1, i) for i in range(nt - 1)] + [(j, nt - 1) for j in range(nu - 1, 0, -1)] + [(0, i) for i in range(nt - 1, 0, -1)]
        ring = [i * nu + j for j, i in border]
        new = len(points)
        points += [surface(us[j], ts[i], .085) for j, i in border]
        m = len(ring)
        faces += [(ring[k], ring[(k + 1) % m], new + (k + 1) % m, new + k) for k in range(m)]
        obj = lib.new_object("plate", np.array(points), np.array(faces))
        q = lib.coords(obj)                                                       # outward: away from the barrel's axis
        out = np.array([(np.array(f.normal) * (np.array(f.center) - [f.center[0], 0, barrel.zc])).sum() * f.area for f in obj.data.polygons]).sum()
        if out < 0:
            obj.data.flip_normals()
        return obj, np.array([(u, t) for t in ts for u in us] + [(us[j], ts[i]) for j, i in border])
    low, share = grid([0, .03, .09, .2, .5, .8, .91, .97, 1], [0, .015, .05, .13, .32, .6, .83, .93, .98, 1])
    fine = lambda n: list(.5 - .5 * np.cos(np.linspace(0, math.pi, n)))
    high, s = grid(fine(56), fine(72))
    p, n = lib.coords(high), lib.normals(high)
    seed = int(x0 * 10) + c + 50
    rings = np.abs(np.sin((s[:, 1] * 4 + .35 * Noise(seed, 1.2)(p)) * math.pi)) ** 8      # growth lines, as on a mussel shell
    grain = Noise(seed + 1, 2.2)(p)
    lib.set_coords(high, p + n * (.004 * grain - .002 * rings)[:, None])
    middle = np.array(barrel.at((x0 + x1) / 2, a0 + math.pi / cols + twist * (x0 + x1) / 2))
    return Piece("Plate", low, high, 1 - .10 * rings, .05 * np.clip(rings, 0, 1), 0, 0, .3 + .2 * share[:, 1]), middle


def ram():
    env = sketch_names(SKETCH + "round2/12_ram/b1.py", "\nshot(")
    strands, bodies, stars, plates, girdle = [], [], [], [], []
    catch(env, strand=lambda pts, radii, mat, name="": strands.append((pts, radii, mat.name)), sculpt=lambda name, body, mat: bodies.append(body),
          shoot_here=lambda at, r, normal=(0, 0, 1): stars.append((at, r, normal)), gap_wall=lambda *a, **k: None, measure=lambda: None,
          girdles=lambda b, rows, cols, m, **k: girdle.append((b, rows, cols, k)))
    finer(.028)
    env["build"]()
    lib.Body = RealBody
    barrel, rows, cols, k = girdle[0]
    wound = k["wound"]
    pieces, covers = [], []
    for ri, (x0, x1) in enumerate(zip(rows[:-1], rows[1:])):
        for c in range(cols):
            if (ri, c) == wound:
                xm = (x0 + x1) / 2
                a = c / cols * math.tau + math.pi / 2 + barrel.twist * xm
                star_at, star_out = np.array(barrel.at(xm, a, .0)), np.array(barrel.out(xm, a))
                continue
            piece, middle = plate(barrel, x0, x1, cols, c, barrel.twist)
            if middle[2] < .22:                                                   # right under the belly: never seen
                bpy.data.objects.remove(piece.low), bpy.data.objects.remove(piece.high)
                continue
            pieces.append(piece)
            covers.append((x0, x1, c))
    b = bodies[0]
    # skin: vessels run over the bare head and along the seams; the bare place in the ring of plates is a torn swelling
    side = np.cross(star_out, [1.0, 0, 0])
    b.ellipsoid(star_at - star_out * .03, (.30, .24, .10), k=.12)
    for i in range(11):
        a = i / 11 * math.tau
        p = np.array(barrel.at(1.2, a, .0))
        b.vessel(p, lambda q: (1, 0, 0), .9, .04, k=.05, branches=2, step=.08, wander=.45)
        p = star_at + (np.array([1.0, 0, 0]) * math.cos(a) * .3 + side * math.sin(a) * .22)
        b.vessel(p, lambda q, d=star_at - p: d, .22, .026, k=.03, branches=1, step=.05, wander=.4)

    def seen(c):
        """False for skin that lies well under a plate."""
        a = np.arctan2((c[:, 2] - barrel.zc) / barrel.rz, c[:, 1] / barrel.ry) - barrel.twist * c[:, 0] - math.pi / 2 + math.pi / cols
        place = np.mod(a / (math.tau / cols), cols)
        hidden = np.zeros(len(c), bool)
        for x0, x1, col in covers:
            hidden |= (c[:, 0] > x0 + .16) & (c[:, 0] < x1 - .16) & (place > col + .24) & (place < col + .76)
        return ~hidden
    order = lambda p: np.clip(np.abs(p[:, 0]) / 2.6, 0, 1)
    pieces.insert(0, flesh_body(b, 4600, .40, 23, order, keep=seen, swell=0.0, rope=(.085, .02)))
    for n, (pts, radii, mat) in enumerate(strands):
        if mat.startswith("Tooth"):
            first, inward = np.array(pts[0]), np.array([0, 0, barrel.zc]) - np.array([0, pts[0][1], pts[0][2]])      # the root closes to a point inside the skin
            pts = [first + inward * .35 - np.array([.10, 0, 0])] + [np.array(q) for q in pts]
            pieces.append(tube("Bone", pts, [.01] + list(radii), 17, 8, horn_relief(.44, n, 4), order=(.6, 1)))
        elif mat.startswith("Horn"):
            pieces.append(tube("Bone", pts, radii, 8, 8, horn_relief(.35, n, 6), order=(.5, 1)))
        elif mat.startswith("Cilia"):
            pieces.append(tube("Flesh", pts, [q * 1.06 for q in radii], 6, 6, skin_relief(.22, 60 + n % 5), order=(.5, 1)))
    # the star-shaped tear: "shoot here"
    at, r, normal = stars[0] if stars else (star_at, .21, star_out)
    at = star_at + star_out * .055
    star = RealBody(tuple(at - .36), tuple(at + .36), .008, 5)
    for i in range(6):
        t = i / 6 * math.tau + .3
        d = np.array([1.0, 0, 0]) * math.cos(t) + side * math.sin(t)
        long = .27 * (1.0 if i % 2 == 0 else .66)
        star.tube([at + star_out * .012, at + d * long * .5 + star_out * .016, at + d * long - star_out * .045], [.040, .026, .006], k=.014)
    star.keep_share = .01
    points, quads = star.mesh()
    low, high = lib.new_object("low", points, quads), lib.new_object("high", points, quads)
    lib.reduce_to(low, 420)
    p, n = lib.coords(high), lib.normals(high)
    height, vessel = skin_detail(p, .12, 9)
    lib.set_coords(high, p + n * height[:, None])
    light = np.clip(1.05 - np.linalg.norm(p - at, axis=1) / .24, .12, 1)
    pieces.append(Piece("Wound", low, high, 1.0, .5 * vessel, light, 0, .5))
    return finish(pieces, 2048, .055, .2, 1.0, middle=True)


# ------------------------------------------------------------------------------------------------ growth (a patch on the ground)
def growth():
    env = sketch_names(SKETCH + "round2/05_burster/burster2.py", "\ndef run(")
    bodies = []
    catch(env, sculpt=lambda name, body, mat: bodies.append(body))
    finer(.02)
    env["growth"](2.6, 5, 14, .4)
    lib.Body = RealBody
    b = bodies[0]
    rng = np.random.default_rng(3)
    for i in range(15):                                                           # few thick vessels from the middle to the rim, readable from the game camera
        a = i / 15 * math.tau + rng.uniform(-.15, .15)
        start = rng.uniform(.25, 1.0)
        b.vessel((start * math.cos(a), start * math.sin(a), .3), lambda p: (p[0], p[1], 0), 2.6 - start * .6, rng.uniform(.045, .085), k=.07, branches=2, step=.1, wander=.55, floor=.0)
    radius = lambda p: np.hypot(p[:, 0], p[:, 1])
    piece = flesh_body(b, 10000, .5, 31, lambda p: np.clip(radius(p) / 3.6, 0, 1), swell=lambda p: smoothstep(.05, .3, p[:, 2]) * smoothstep(2.7, 1.8, radius(p)),
                       keep=lambda c: (c[:, 2] > -.02) & ~((c[:, 2] < .08) & (b.normal(c)[:, 2] < -.2)), rope=(.13, .03), stretch=1.5)
    return finish([piece], 2048, .16, .5, 1.4, ground=-.03, cone=80)


# ------------------------------------------------------------------------------------------------ preview of the game mesh with its baked textures
def preview(obj):
    """A stand-in for the wet skin, seen close and from the game camera (30 m, 56 degrees)."""
    def picture(t, path):
        node = t.nodes.new("ShaderNodeTexImage")
        node.image = bpy.data.images.load(path, check_existing=True)
        node.image.colorspace_settings.name = "Non-Color"
        return node

    def material(m, kind):
        m.use_nodes = True
        t = m.node_tree
        N, K = t.nodes.new, t.links.new
        s = t.nodes["Principled BSDF"]
        if kind == "Glass":
            s.inputs["Base Color"].default_value, s.inputs["Roughness"].default_value = (.03, .02, .035, 1), .05
            return
        nm, mk = picture(t, TEX + "T_PDG_%s_N.png" % NAME), picture(t, TEX + "T_PDG_%s_M.png" % NAME)
        sep, sep2, inv, com, bump = N("ShaderNodeSeparateColor"), N("ShaderNodeSeparateColor"), N("ShaderNodeMath"), N("ShaderNodeCombineColor"), N("ShaderNodeNormalMap")
        inv.operation = "SUBTRACT"
        inv.inputs[0].default_value = 1
        K(mk.outputs[0], sep.inputs[0]), K(nm.outputs[0], sep2.inputs[0]), K(sep2.outputs[1], inv.inputs[1])
        K(sep2.outputs[0], com.inputs[0]), K(inv.outputs[0], com.inputs[1]), K(sep2.outputs[2], com.inputs[2]), K(com.outputs[0], bump.inputs["Color"])
        K(bump.outputs[0], s.inputs["Normal"])
        power, tone = N("ShaderNodeMath"), N("ShaderNodeMix")
        power.operation, tone.data_type = "POWER", "RGBA"
        power.inputs[1].default_value = 3 if kind == "Bone" else 1
        lo, hi, rough = {"Flesh": ((.002, .001, .003), (.030, .009, .036), .30), "Bone": ((.02, .015, .018), (.33, .27, .20), .4),
                         "Plate": ((.001, .001, .001), (.006, .004, .008), .1), "Wound": ((.02, .002, .02), (.10, .01, .10), .3)}[kind]
        tone.inputs[6].default_value, tone.inputs[7].default_value = (*lo, 1), (*hi, 1)
        K(sep.outputs[0], power.inputs[0]), K(power.outputs[0], tone.inputs[0]), K(tone.outputs[2], s.inputs["Base Color"])
        s.inputs["Roughness"].default_value = rough
        if kind == "Wound":
            s.inputs["Emission Color"].default_value = (.25, .019, .225, 1)
            K(sep.outputs[2], s.inputs["Emission Strength"])
    for m in obj.data.materials:
        material(m, m.name)
    bpy.ops.mesh.primitive_plane_add(size=200, location=(0, 0, 0))
    street = bpy.data.materials.new("Street")
    street.use_nodes = True
    street.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.11, .10, .09, 1)
    street.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = .9
    bpy.context.object.data.materials.append(street)
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    sun.data.energy, sun.data.angle, sun.rotation_euler = 4.0, .02, (math.radians(48), 0, math.radians(35))
    bpy.context.collection.objects.link(sun)
    scene = bpy.context.scene
    scene.world = bpy.data.worlds.new("Sky")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (.5, .58, .7, 1)
    scene.world.node_tree.nodes["Background"].inputs[1].default_value = .7
    scene.render.engine, scene.cycles.device, scene.cycles.use_denoising, scene.cycles.samples = "CYCLES", "CPU", True, 24
    scene.view_settings.view_transform, scene.view_settings.exposure = "Filmic", .9
    cam = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    bpy.context.collection.objects.link(cam)
    scene.camera = cam
    height = max(v.co.z for v in obj.data.vertices)
    big = max(obj.dimensions)
    for tag, dist, pitch, yaw, lens, aim, w, h in (("close", big * 1.75, 34, -50, 50, height * .5, 1100, 850), ("back", big * 1.75, 40, 140, 50, height * .45, 1100, 850), ("game", 30, 56, -90, 130, .6, 960, 600)):
        cam.data.lens = lens
        a, e = math.radians(yaw), math.radians(pitch)
        cam.location = Vector((0, 0, aim)) + Vector((math.cos(a) * math.cos(e), math.sin(a) * math.cos(e), math.sin(e))) * dist
        cam.rotation_euler = (Vector((0, 0, aim)) - cam.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.resolution_x, scene.render.resolution_y, scene.render.filepath = w, h, SHOTS + "%s_%s.png" % (NAME, tag)
        bpy.ops.render.render(write_still=True)
    print("PREVIEW", NAME)


bpy.ops.wm.read_factory_settings(use_empty=True)
made = {"Crawler": lambda: crawler(True), "CrawlerToday": lambda: crawler(False), "Ram": ram, "Growth": growth}[NAME]()
if not DRAFT and "--no-preview" not in ARGS:
    preview(made)
print("PDG_DONE", NAME)
