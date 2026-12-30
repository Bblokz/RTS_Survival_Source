"""Shared by build_units.py: everything between a set of sculpted pieces and the files that import_units.py reads.

The surface work (skin, tubes, plates, glass, charts, baking) is that of the glass test: ../../PurpleDeathGrowth/glass/generate_glass_models.py,
whose functions are taken over without running its last lines. New here: bones, skin weights, detail levels, bent test poses.
Blender: metres, +X forward, +Y left, Z up. Files: Unreal's own axes in cm (Y mirrored).
"""
import json
import math
import os
import sys
import time

sys.dont_write_bytecode = True
ROOT = "D:/UE5Projects/RTS_Survival/"
OUT = ROOT + "Saved/PurpleFaction/units/models/"
WORK, TEX, SHOTS, MESHES = (OUT + d for d in ("Work/", "Textures/", "Previews/", "Meshes/"))
for folder in (WORK, TEX, SHOTS, MESHES):
    os.makedirs(folder, exist_ok=True)
GLASS = ROOT + "Source/Tools/PurpleDeathGrowth/glass/generate_glass_models.py"


def surface_tools(name, slots):
    """The names of the glass test's generator, pointed at the folders of the units."""
    kept = sys.argv
    sys.argv = ["blender", "--", "Crawler"]
    env = {"__file__": GLASS, "__name__": "glass_models"}
    source = open(GLASS, encoding="utf-8").read()
    cut = "\nbpy.ops.wm.read_factory_settings(use_empty=True)\nmade ="
    assert cut in source
    exec(compile(source.split(cut)[0], GLASS, "exec"), env)
    sys.argv = kept
    env.update(NAME=name, SLOTS=slots, TEX=WORK, WORK=WORK, SHOTS=SHOTS)
    return env


import bmesh
import bpy
import numpy as np
from mathutils import Vector
from mathutils.kdtree import KDTree

from unit_common import BLACK, RED

lib = None                                                                        # organism_lib, set by start()
G = None


def start(name, slots):
    global lib, G
    G = surface_tools(name, slots)
    lib = G["lib"]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    return G


# ------------------------------------------------------------------------------------------------ bones and weights
class Rig:
    def __init__(self):
        self.bones, self.sockets, self.legs = [("root", "", np.zeros(3))], [], []

    def add(self, name, parent, at):
        assert parent in [b[0] for b in self.bones], parent
        self.bones.append((name, parent, np.asarray(at, float)))

    def leg(self, number, joints):
        """joints: hip, knee, (ankle,) claw point."""
        names = ["leg_%02d_%s" % (number, t) for t in "abc"[:len(joints) - 1]] + ["leg_%02d_tip" % number]
        for k, (n, at) in enumerate(zip(names, joints)):
            self.add(n, "body" if k == 0 else names[k - 1], at)
        self.legs.append((names, [np.asarray(j, float) for j in joints]))

    def socket(self, name, bone, at, pitch=0.0, yaw=0.0):
        """pitch, yaw: Unreal's angles of the socket's +X."""
        self.sockets.append((name, bone, np.asarray(at, float), pitch, yaw))

    def place(self, name):
        return next(b[2] for b in self.bones if b[0] == name)


def weigh(piece, weights):
    """weights: a bone name, or {bone: number or array over the vertices of the light mesh}."""
    if isinstance(weights, str):
        weights = {weights: 1.0}
    for bone, w in weights.items():
        G["attribute"](piece.low, "w:" + bone, w)
    return piece


def polyline_distance(p, points):
    best = np.full(len(p), 1e9)
    for a, b in zip(points[:-1], points[1:]):
        t = np.clip(((p - a) @ (b - a)) / ((b - a) @ (b - a)), 0, 1)
        best = np.minimum(best, np.linalg.norm(p - a - t[:, None] * (b - a), axis=1))
    return best


def joint_share(p, before, joint, after, width):
    """0 on the side of the first part, 1 on the side of the second; the change lies round the plane that halves the angle."""
    one, two = before - joint, after - joint
    axis = two / np.linalg.norm(two) - one / np.linalg.norm(one)
    return lib.smoothstep(-width, width, (p - joint) @ (axis / np.linalg.norm(axis)))


def leg_weights(p, rig, hip_fade, member, widths, rest):
    """rest: weights of the skin without legs. Every point belongs to its nearest leg at most."""
    out = {k: np.broadcast_to(np.asarray(v, float), len(p)).copy() for k, v in rest.items()}
    away = np.stack([polyline_distance(p, joints) for _n, joints in rig.legs])
    nearest = away.argmin(0)
    for k, (names, joints) in enumerate(rig.legs):
        mine = nearest == k
        thigh = joints[1] - joints[0]
        along = (p - joints[0]) @ (thigh / np.linalg.norm(thigh))
        past = lib.smoothstep(-.5, .5, (np.linalg.norm(p - joints[0], axis=1) - np.linalg.norm(p - joints[1], axis=1)) / .2)      # near the knee nothing is left of the body
        w = mine * np.maximum(lib.smoothstep(hip_fade[0], hip_fade[1], along), past) * lib.smoothstep(member[1], member[0], away[k])
        for key in rest:
            out[key] = out[key] * (1 - w)
        left = w
        for j in range(1, len(joints) - 1):
            share = joint_share(p, joints[j - 1], joints[j], joints[j + 1], widths[j - 1])
            out[names[j - 1]] = left * (1 - share)
            left = left * share
        out[names[len(joints) - 2]] = left
    return out


def read_weights(obj, bones):
    w = np.stack([G["read"](obj, "w:" + b) for b in bones], -1).astype(float)
    order = np.argsort(-w, axis=1)
    w[np.arange(len(w))[:, None], order[:, 4:]] = 0
    w[w < .02] = 0
    total = w.sum(1)
    assert total.min() > .5, "a vertex without a bone (%d)" % (total < .5).sum()
    return w / total[:, None]


# ------------------------------------------------------------------------------------------------ light meshes
def protect(obj, weight, target):
    """Reduces to target triangles but takes less where weight (per vertex, 0..1) is high."""
    lib.apply_modifier(obj, "TRIANGULATE")
    group = obj.vertex_groups.new(name="keep")
    p = lib.coords(obj)
    w = weight(p)
    for level in np.unique(np.round(w, 1)):
        group.add([int(i) for i in np.nonzero(np.abs(np.round(w, 1) - level) < .01)[0]], float(1 - .5 * level), "REPLACE")
    count = lib.triangles(obj)
    lib.apply_modifier(obj, "DECIMATE", ratio=target / count, use_collapse_triangulate=True, vertex_group="keep", vertex_group_factor=1.0)
    for _ in range(3):                                                            # the group makes it stop early
        now = lib.triangles(obj)
        if now < target * 1.04:
            break
        lib.apply_modifier(obj, "DECIMATE", ratio=target / now, use_collapse_triangulate=True, vertex_group="keep", vertex_group_factor=1.0)
    obj.vertex_groups.clear()
    return lib.triangles(obj)


def bars(edges, radius, slot, base, part, knots=True):
    """Three-sided sticks for the far detail levels. Each has one colour: the texture place of the nearest skin. knots: close the corners."""
    points, faces = [], []
    for a, b in edges:
        a, b = np.asarray(a, float), np.asarray(b, float)
        d = (b - a) / np.linalg.norm(b - a)
        side = np.cross(d, [0, 0, 1.0] if abs(d[2]) < .9 else [1.0, 0, 0])
        side /= np.linalg.norm(side)
        up, n = np.cross(d, side), len(points)
        for end in (a, b):
            points += [end + (side * math.cos(t) + up * math.sin(t)) * radius for t in (math.pi / 2, math.pi / 2 + 2.0944, math.pi / 2 + 4.1888)]
        for k in range(3):
            j = (k + 1) % 3
            faces += [(n + k, n + j, n + 3 + j), (n + k, n + 3 + j, n + 3 + k)]
    middle = [(np.asarray(a, float) + b) / 2 for a, b in edges for _ in range(6)]
    for q in {tuple(np.round(q, 4)): np.asarray(q, float) for e in edges for q in e}.values() if knots else ():
        n = len(points)
        points += [q + np.array(d) * radius * 1.5 for d in ((1, 0, 0), (0, 1, 0), (-1, 0, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1))]
        for k in range(4):
            j = (k + 1) % 4
            faces += [(n + k, n + j, n + 4), (n + j, n + k, n + 5)]
        middle += [q] * 8
    obj = lib.new_object("bars", np.array(points), np.array(faces))
    index = np.array([t.vertices[:] for t in base.data.polygons])[tags(base, "part") == part]
    loops = np.array([t.loop_indices[:] for t in base.data.polygons])[tags(base, "part") == part]
    centre = lib.coords(base)[index].mean(1)
    uv = np.empty(len(base.data.loops) * 2, np.float32)
    base.data.uv_layers[0].data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2)[loops].mean(1)
    own = np.array([uv[np.argmin(((centre - q) ** 2).sum(1))] for q in middle])
    obj.data.uv_layers.new(name=base.data.uv_layers[0].name).data.foreach_set("uv", np.repeat(own, 3, 0).astype(np.float32).ravel())
    tag(obj, "slot", G["SLOTS"].index(slot))
    return obj


def tag(obj, name, value):
    a = obj.data.attributes.get(name) or obj.data.attributes.new(name, "INT", "FACE")
    a.data.foreach_set("value", np.full(len(obj.data.polygons), value, np.int32))


def tags(obj, name):
    out = np.zeros(len(obj.data.polygons), np.int32)
    obj.data.attributes[name].data.foreach_get("value", out)
    return out


def only_part(obj, part):
    """Copy of obj with the faces of one part."""
    keep = tags(obj, "part") == part
    new = obj.copy()
    new.data = obj.data.copy()
    bpy.context.collection.objects.link(new)
    bm = bmesh.new()
    bm.from_mesh(new.data)
    bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if not keep[f.index]], context="FACES")
    bm.to_mesh(new.data)
    bm.free()
    return new


def pale_mask(low, path, pale):
    """Alpha of the mask picture: how far the skin has gone over to its second colour. 1 on horn; on flesh pale(places, vessel). BoneFromAlpha of the skin material reads it."""
    from PIL import Image
    rgb = np.asarray(Image.open(path).convert("RGB")).astype(np.float32) / 255
    size, mesh = rgb.shape[0], low.data
    uv = np.empty(len(mesh.loops) * 2, np.float32)
    mesh.uv_layers[0].data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2) * [size, -size] + [0, size]
    p, slot, place, kind = lib.coords(low), tags(low, "slot"), np.zeros((size, size, 3), np.float32), np.full((size, size), -1, np.int32)
    for f in mesh.polygons:
        a, b, c = (uv[i] for i in f.loop_indices)
        x0, y0 = np.maximum(np.floor(np.minimum(np.minimum(a, b), c)).astype(int) - 1, 0)
        x1, y1 = np.minimum(np.ceil(np.maximum(np.maximum(a, b), c)).astype(int) + 1, size - 1)
        area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if abs(area) < 1e-9 or x1 < x0 or y1 < y0:
            continue
        x, y = np.meshgrid(np.arange(x0, x1 + 1) + .5, np.arange(y0, y1 + 1) + .5)
        v = ((x - a[0]) * (c[1] - a[1]) - (y - a[1]) * (c[0] - a[0])) / area
        w = ((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])) / area
        inside = (v > -.02) & (w > -.02) & (v + w < 1.02)
        q = p[f.vertices[0]] + v[..., None] * (p[f.vertices[1]] - p[f.vertices[0]]) + w[..., None] * (p[f.vertices[2]] - p[f.vertices[0]])
        place[y0:y1 + 1, x0:x1 + 1][inside], kind[y0:y1 + 1, x0:x1 + 1][inside] = q[inside], slot[f.index]
    alpha = np.where(kind == G["SLOTS"].index("Flesh"), pale(place.reshape(-1, 3), rgb[..., 1].ravel()).reshape(size, size), 1.0).astype(np.float32)
    known = kind >= 0
    for _ in range(max(8, size // 96)):                                           # past the edges of the charts, for the smaller copies of the picture
        for axis, step in ((0, 1), (0, -1), (1, 1), (1, -1)):
            near = np.roll(known, step, axis) & ~known
            alpha[near], known = np.roll(alpha, step, axis)[near], known | near
    alpha = np.maximum(alpha, 2 / 255)                                            # never quite 0: importers may paint over the colour of such pixels
    Image.fromarray((np.concatenate([rgb, alpha[..., None]], -1) * 255 + .5).astype(np.uint8), "RGBA").save(path)
    print("PALE mean %.2f of the flesh" % alpha[kind == G["SLOTS"].index("Flesh")].mean())


def finish(name, pieces, rig, size, extrusion, reach, ao, shares, draft=False, glass=(), cone=64, pane_slots=(), after=None, split=None, pale=None, extras=(), blockers=()):
    """pieces: G.Piece with .part (name) and weights. glass: list per detail level of functions that return the shell (or one list per shell).
    shares: {part: (share at level 1, 2, 3)}; 0 drops the part. Writes Meshes/<name>.json, Textures/T_PD_<name>_N/_M.png and Work/<name>.blend."""
    started = time.time()
    slots, bones = G["SLOTS"], [b[0] for b in rig.bones]
    parts = sorted({q.part for q in pieces})
    lows, highs = [q.low for q in pieces], [q.high for q in pieces]
    for q in pieces:
        lib.apply_modifier(q.low, "TRIANGULATE")
        tag(q.low, "part", parts.index(q.part))
        if q.unwrap:
            G["unwrap_charts"](q.low, cone)
    for group in (lows, highs):
        for k, o in enumerate(group):
            G["attribute"](o, "away", np.full(len(o.data.vertices), k * 14.0, np.float32))
    low, high = G["join"](lows), G["join"](highs)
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
    moves = {o: np.stack([G["read"](o, "away")] + [np.zeros(len(o.data.vertices), np.float32)] * 2, -1) for o in (low, high)}
    report = G["uv_report"](low, np.arange(len(low.data.polygons)))
    report["overlap"] = G["overlap_share"](low)
    print("UV", {k: round(v, 3) for k, v in report.items()})
    blockers = [q[0]() for q in glass[0] if len(q) < 3] if glass else [q() for q in blockers]
    occlusion = np.ones(len(low.data.vertices), np.float32)
    if not draft:
        G["bake"](high, low, size, moves, extrusion, reach, ao, blockers)
        for kind in "NM":
            os.replace(WORK + "T_PDG_%s_%s.png" % (name, kind), TEX + "T_PD_%s_%s.png" % (name, kind))
        occlusion = lib.sample_vertices(low, TEX + "T_PD_%s_M.png" % name, 0)
        if pale:
            pale_mask(low, TEX + "T_PD_%s_M.png" % name, pale)
    for o in blockers + [high]:
        bpy.data.objects.remove(o)
    G["attribute"](low, "ao", occlusion)
    levels, base = [], low
    if split:                                                                     # (part, new part, test on the middle of a face): cut in two for the far levels
        was, new, inside = split
        parts.append(new)
        values, index = tags(base, "part"), np.array([t.vertices[:] for t in base.data.polygons])
        values[(values == parts.index(was)) & inside(lib.coords(base)[index].mean(1))] = parts.index(new)
        base.data.attributes["part"].data.foreach_set("value", values)
    wbase = read_weights(base, bones)
    cbase = np.clip(np.stack([G["read"](base, k) for k in ("swell", "vess", "ao", "order")], -1), 0, 1)
    for level in range(4):
        objects = []
        for k, part in enumerate(parts):
            share = 1.0 if level == 0 else shares[part][level - 1]
            if share <= 0:
                continue
            o = only_part(base, k)
            if share < 1:
                lib.apply_modifier(o, "DECIMATE", ratio=share, use_collapse_triangulate=True)
            used = np.unique([i for f in base.data.polygons if tags_of(base)[f.index] == k for i in f.vertices])
            tree = KDTree(len(used))
            pb = lib.coords(base)
            for n in used:
                tree.insert(pb[n], int(n))
            tree.balance()
            near = np.array([tree.find(q)[1] for q in lib.coords(o)])
            objects.append((o, wbase[near], cbase[near]))
        for make, bone, *more in (glass[level] if glass else []):
            o = make(base) if more else make()
            if "slot" not in o.data.attributes:
                tag(o, "slot", slots.index("Glass"))
            w = np.zeros((len(o.data.vertices), len(bones)))
            w[:, bones.index(bone)] = 1
            c = np.tile([0, 0, 1, .5], (len(w), 1))
            objects.append((o, w, c))
        for make, weights in extras[level] if extras else ():                    # whole surfaces of their own per level: make(first level) and weights(points), all bones
            o = make(base)
            q = lib.coords(o)
            tree, pb = KDTree(len(wbase)), lib.coords(base)
            for n, at in enumerate(pb):
                tree.insert(at, n)
            tree.balance()
            objects.append((o, weights(q), cbase[[tree.find(at)[1] for at in q]]))
        rows = [corners(o, w, c, slots, pane_slots) for o, w, c in objects]
        levels.append(merge(rows))
        for o, _w, _c in objects:
            o.name = "LOD%d_%s" % (level, o.name)
    record = dict(name=name, slots=slots, bones=[dict(name=n, parent=q, at=ue(p)) for n, q, p in rig.bones],
                  sockets=[dict(name=n, bone=b, at=ue(p), pitch=pitch, yaw=yaw) for n, b, p, pitch, yaw in rig.sockets],
                  legs=[leg_numbers(names, joints) for names, joints in rig.legs], uv=report, texture=size)
    if after:
        record.update(after)
    record["lods"] = levels
    json.dump(record, open(MESHES + name + ".json", "w"))
    bpy.ops.wm.save_as_mainfile(filepath=WORK + name + ".blend", compress=True)
    print("BUILT %s: triangles %s, corners %s, bones %d, %.0f s" % (name, [len(q["t"]) for q in levels], [len(q["p"]) for q in levels], len(bones), time.time() - started), flush=True)
    return record


_tags = {}


def tags_of(obj):
    if obj.name not in _tags:
        _tags[obj.name] = tags(obj, "part")
    return _tags[obj.name]


def ue(p):
    return [round(float(p[0]) * 100, 4), round(-float(p[1]) * 100, 4), round(float(p[2]) * 100, 4)]


def leg_numbers(names, joints):
    parts = [float(np.linalg.norm(b - a)) * 100 for a, b in zip(joints[:-1], joints[1:])]
    reach = float(np.linalg.norm(joints[-1] - joints[0])) * 100
    return dict(bones=names, parts_cm=[round(q, 2) for q in parts], rest_reach_cm=round(reach, 2), full_reach_cm=round(sum(parts), 2), spare=round(sum(parts) / reach - 1, 3))


def corners(obj, weights, colours, slots, pane_slots):
    """One row per different corner (place, normal, texture place), as Unreal wants it."""
    mesh = obj.data
    mesh.use_auto_smooth, mesh.auto_smooth_angle = True, math.pi
    slot = tags(obj, "slot")
    for f in mesh.polygons:
        f.use_smooth = slots[slot[f.index]] != "Glass" or f.area < .03 * getattr(corners, "pane", 1.0)
    mesh.calc_normals_split()
    n = np.empty(len(mesh.loops) * 3, np.float32)
    mesh.loops.foreach_get("normal", n)
    n = n.reshape(-1, 3).astype(float)
    index = np.empty(len(mesh.loops), np.int32)
    mesh.loops.foreach_get("vertex_index", index)
    uv = np.empty(len(mesh.loops) * 2, np.float32)
    mesh.uv_layers[0].data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2)
    start_ = np.array([f.loop_start for f in mesh.polygons])
    assert all(f.loop_total == 3 for f in mesh.polygons)
    # Glass: a pane has one direction; the rounded edge takes the direction of the pane where it touches one.
    glass = np.isin(slot, [slots.index(s) for s in pane_slots if s in slots])
    if glass.any():
        big = [f for f in mesh.polygons if glass[f.index] and f.area > .03 * getattr(corners, "pane", 1.0)]
        if len(big) >= 20:
            own = {}
            for f in big:
                for v in f.vertices:
                    own.setdefault(v, []).append(np.array(f.normal))
            for k in range(len(mesh.loops)):
                v = index[k]
                if v in own and glass[k // 3]:
                    n[k] = own[v][0] if len(own[v]) == 1 else np.array(mesh.polygons[k // 3].normal)
    p = lib.coords(obj)
    key = np.concatenate([index[:, None].astype(np.int64), np.round(uv * 1e5).astype(np.int64), np.round(n * 500).astype(np.int64)], 1)
    _u, first, inverse = np.unique(key, axis=0, return_index=True, return_inverse=True)
    inverse = inverse.reshape(-1)
    v = index[first]
    q = p[v].astype(float) * 100
    q[:, 1] *= -1
    m = n[first] / np.maximum(np.linalg.norm(n[first], axis=1), 1e-9)[:, None]
    m[:, 1] *= -1
    t = np.stack([inverse[start_], inverse[start_ + 1], inverse[start_ + 2]], -1)
    return dict(p=q, n=m, uv=np.stack([uv[first][:, 0], 1 - uv[first][:, 1]], -1), c=colours[v], w=weights[v], t=t, s=slot)


def merge(rows):
    out, base = {k: [] for k in ("p", "n", "uv", "c", "w", "t", "s")}, 0
    for r in rows:
        for k in out:
            out[k].append(r[k] + base if k == "t" else r[k])
        base += len(r["p"])
    out = {k: np.concatenate(v) for k, v in out.items()}
    order = np.argsort(out["s"], kind="stable")
    skin = [[[int(b), round(float(w[b]), 4)] for b in np.nonzero(w)[0]] for w in out["w"]]
    return dict(p=np.round(out["p"], 4).tolist(), n=np.round(out["n"], 5).tolist(), uv=np.round(out["uv"], 6).tolist(), c=np.round(out["c"], 4).tolist(), w=skin,
                t=out["t"][order].tolist(), s=out["s"][order].tolist())


# ------------------------------------------------------------------------------------------------ test poses and pictures
def turn(axis, degrees):
    a = np.asarray(axis, float) / np.linalg.norm(axis)
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    k = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + s * k + (1 - c) * k @ k


def bend(record, level, pose, move=None):
    """Points of a detail level with bones turned. pose: {bone: (axis in Blender's axes, degrees)}; children follow. Blender metres."""
    names = [b["name"] for b in record["bones"]]
    at = np.array([b["at"] for b in record["bones"]]) * [.01, -.01, .01]
    spin, place, given = [], [], pose.get("world", {})                            # world: {bone: (axes as columns, place)}, for the worms
    for k, b in enumerate(record["bones"]):
        if b["name"] in given:
            spin.append(given[b["name"]][0])
            place.append(given[b["name"]][1])
            continue
        own = turn(*pose[b["name"]]) if b["name"] in pose else np.eye(3)
        shift = np.asarray((move or {}).get(b["name"], (0, 0, 0)), float)
        if b["parent"]:
            j = names.index(b["parent"])
            spin.append(spin[j] @ own)
            place.append(place[j] + spin[j] @ (at[k] - at[j] + shift))
        else:
            spin.append(own)
            place.append(at[k] + shift)
    lod = record["lods"][level]
    p = np.array(lod["p"]) * [.01, -.01, .01]
    n = np.array(lod["n"]) * [1, -1, 1]
    q, m = np.zeros_like(p), np.zeros_like(n)
    w = np.zeros((len(p), len(names)))
    for i, row in enumerate(lod["w"]):
        for b, value in row:
            w[i, b] = value
    for k in range(len(names)):
        use = w[:, k] > 0
        q[use] += w[use, k, None] * ((p[use] - at[k]) @ spin[k].T + place[k])
        m[use] += w[use, k, None] * (n[use] @ spin[k].T)
    return q, m / np.maximum(np.linalg.norm(m, axis=1), 1e-9)[:, None]


TONES = {"Flesh": ((.004, .002, .006), (.055, .018, .065), .30), "Bone": ((.02, .015, .018), (.33, .27, .20), .4), "Plate": ((.001, .001, .001), (.006, .005, .009), .1),
         "Wound": ((.02, .002, .02), (.10, .01, .10), .3), "Glass": ((.06, .004, .008), (.06, .004, .008), .06), "Quill": ((.02, .008, .02), (.33, .27, .20), .45),
         "Plain": ((.08, .05, .07), (.08, .05, .07), .4)}


PALE = {"MortarBloom_Tube": ((.030, .010, .034), (.36, .235, .40))}                # second colour of the skin: in the grooves, on the backs. As HornDark and HornPale in import_units.py


def osl(name, script):
    """A Cycles material that runs one of the shader sketches."""
    import cycles.osl
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    x = m.node_tree.nodes.new("ShaderNodeScript")
    x.mode, x.filepath = "EXTERNAL", script
    cycles.osl.update_script_node(x, lambda kind, text: print("OSL", kind, text))
    assert x.outputs, script + " does not compile"
    return m, x, m.node_tree.nodes["Principled BSDF"]


VEIN = ROOT + "Source/Tools/PurpleDeathGrowth/glass/vein/"


def daylight(world):
    """Sky of the shader previews (PurpleDeathGrowth/glass/preview_glass.py): pale at the horizon, darker blue above, street below."""
    t = world.node_tree
    N, K = t.nodes.new, t.links.new
    at, cut, ramp = N("ShaderNodeTexCoord"), N("ShaderNodeSeparateXYZ"), N("ShaderNodeValToRGB")
    half, more = N("ShaderNodeMath"), N("ShaderNodeMath")
    half.operation, half.inputs[1].default_value, more.operation, more.inputs[1].default_value = "MULTIPLY", .5, "ADD", .5
    K(at.outputs["Generated"], cut.inputs[0]), K(cut.outputs[2], half.inputs[0]), K(half.outputs[0], more.inputs[0]), K(more.outputs[0], ramp.inputs[0])
    e = ramp.color_ramp.elements
    e[0].position, e[0].color, e[1].position, e[1].color = .47, (.085, .080, .070, 1), .51, (.62, .62, .66, 1)
    e.new(.70).color, e.new(.90).color = (.42, .46, .56, 1), (.22, .30, .46, 1)
    K(ramp.outputs[0], t.nodes["Background"].inputs[0])
    t.nodes["Background"].inputs[1].default_value = 1


def developed(raw, file):
    """The linear picture through the same curve as the shader previews; Filmic with +.9 stops turned black glass teal and the red pink."""
    from PIL import Image
    image = bpy.data.images.load(raw)
    image.colorspace_settings.name = "Linear Rec.709" if "Linear Rec.709" in image.colorspace_settings.bl_rna.properties["name"].enum_items else "Non-Color"
    wide, high = image.size
    p = np.empty(wide * high * 4, np.float32)
    image.pixels.foreach_get(p)
    c = np.clip(p.reshape(high, wide, 4)[::-1, :, :3], 0, 12) * .95
    c = np.clip(c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14), 0, 1) ** (1 / 2.2)
    Image.fromarray((c * 255).astype(np.uint8)).save(file)
    bpy.data.images.remove(image)
    os.remove(raw)


def worm_glass(record, slot):
    """The glass lines and the black plates as the owner saw them on the sheet of the glass lines (same scripts, same numbers)."""
    m, x, s = osl(slot, VEIN + ("vein.osl" if slot == "Vein" else "volcanic.osl"))
    N, K = m.node_tree.nodes.new, m.node_tree.links.new
    K(x.outputs["Colour"], s.inputs["Base Color"]), K(x.outputs["Nor"], s.inputs["Normal"])
    if slot == "Vein":
        uv, tan = N("ShaderNodeUVMap"), N("ShaderNodeTangent")
        uv.uv_map, tan.direction_type, tan.uv_map = "UVMap", "UV_MAP", "UVMap"
        K(uv.outputs[0], x.inputs["Uv"]), K(tan.outputs[0], x.inputs["Tan"]), K(x.outputs["Glow"], s.inputs["Emission Color"])
        x.inputs["LineRadius"].default_value = record["line_radius_cm"]
        for key, value in RED["numbers"].items():
            x.inputs[key].default_value = value
        for key, value in RED["vectors"].items():
            x.inputs[key].default_value = (*value, 1)
        for key, value in (("Emission Strength", 3.0), ("Roughness", .10), ("Metallic", .35), ("IOR", 1.33)):
            s.inputs[key].default_value = value
    else:
        place = N("ShaderNodeAttribute")
        place.attribute_name = "where"
        K(place.outputs["Vector"], x.inputs["Where"])
        x.inputs["Shimmer"].default_value, s.inputs["Roughness"].default_value, s.inputs["Metallic"].default_value = BLACK.get(record["name"], {}).get("Shimmer", .44), .13, .45
    return m


def armour():
    """Painted steel of the taken T-34, for the pictures only: the green colour picture that the game has for it, relief and roughness of the same set."""
    m = bpy.data.materials.get("Armour")
    if m:
        return m
    tex = ROOT + "Saved/ShieldRailKit/scratch_keep/plates/tex/"
    m = bpy.data.materials.new("Armour")
    m.use_nodes = True
    t = m.node_tree
    N, K, s = t.nodes.new, t.links.new, t.nodes["Principled BSDF"]
    colour, relief, bump = N("ShaderNodeTexImage"), N("ShaderNodeTexImage"), N("ShaderNodeNormalMap")
    colour.image, relief.image = (bpy.data.images.load(tex + n, check_existing=True) for n in ("T_T34_85_D.png", "T_T34_85_N_Worn.png"))
    relief.image.colorspace_settings.name = "Non-Color"
    split, back, join = N("ShaderNodeSeparateColor"), N("ShaderNodeMath"), N("ShaderNodeCombineColor")
    back.operation, back.inputs[0].default_value = "SUBTRACT", 1
    K(relief.outputs[0], split.inputs[0]), K(split.outputs[1], back.inputs[1])
    K(split.outputs[0], join.inputs[0]), K(back.outputs[0], join.inputs[1]), K(split.outputs[2], join.inputs[2]), K(join.outputs[0], bump.inputs["Color"]), K(bump.outputs[0], s.inputs["Normal"])
    K(colour.outputs[0], s.inputs["Base Color"])
    s.inputs["Roughness"].default_value, s.inputs["Metallic"].default_value = .55, .15
    return m


def pod_glass(record):
    import cycles.osl
    m = bpy.data.materials.new("Glass")
    m.use_nodes = True
    t = m.node_tree
    s, x, a = t.nodes["Principled BSDF"], t.nodes.new("ShaderNodeScript"), t.nodes.new("ShaderNodeAttribute")
    bpy.context.scene.render.engine, bpy.context.scene.cycles.device, bpy.context.scene.cycles.shading_system = "CYCLES", "CPU", True
    x.mode, x.filepath, a.attribute_name = "EXTERNAL", os.path.join(os.path.dirname(os.path.abspath(__file__)), "pods.osl"), "rest"
    cycles.osl.update_script_node(x, lambda kind, text: print("OSL", kind, text))
    assert x.outputs, "pods.osl does not compile"
    t.links.new(a.outputs["Vector"], x.inputs["Rest"]), t.links.new(x.outputs["Colour"], s.inputs["Base Color"]), t.links.new(x.outputs["Glow"], s.inputs["Emission Color"])
    s.inputs["Emission Strength"].default_value, s.inputs["Roughness"].default_value = 1, .10
    return m


def show(record, places, file, target, distance, pitch, yaw, lens=50, wide=1400, high=900, samples=24, grid=False, also=None):
    """places: list of (level, pose, offset, move). Draws them side by side with the baked textures. PDU_SHOT=attack: only the pictures with this in their name."""
    if os.environ.get("PDU_SHOT", "") not in file:
        return
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    name = record.get("texture_of", record["name"])
    materials, own, bright = [], name, "worm" in record or record.get("daylight")   # bright: light and tone curve of the shader previews
    for full in record["slots"]:
        slot, _at, other = full.partition("@")                                    # "Flesh@MortarBloom_Tube": a slot of another mesh in the same picture, with its own textures
        name = other or own
        if slot == "Glass" and "pods" in record and not other:
            materials.append(pod_glass(record))
            continue
        if slot == "Armour":
            materials.append(armour())
            continue
        if bright and slot in ("Vein", "Plate") and (not other or "line_radius_cm" in record):
            bpy.context.scene.render.engine, bpy.context.scene.cycles.device, bpy.context.scene.cycles.shading_system = "CYCLES", "CPU", True
            materials.append(worm_glass(record, slot))
            continue
        m = bpy.data.materials.new(slot)
        m.use_nodes = True
        t = m.node_tree
        N, K = t.nodes.new, t.links.new
        s = t.nodes["Principled BSDF"]
        lo, hi, rough = TONES[slot]
        s.inputs["Roughness"].default_value = rough
        if slot in ("Glass", "Plain") or not os.path.exists(TEX + "T_PD_%s_N.png" % name):
            s.inputs["Base Color"].default_value = (*hi, 1)
        else:
            nm, mk = (N("ShaderNodeTexImage") for _ in "ab")
            for node, kind in ((nm, "N"), (mk, "M")):
                node.image = bpy.data.images.load(TEX + "T_PD_%s_%s.png" % (name, kind), check_existing=True)
                if kind == "M" and PALE.get(name):                                # Cycles with OSL multiplies the colour by the alpha, so the two are taken apart
                    from PIL import Image
                    parts = Image.open(TEX + "T_PD_%s_%s.png" % (name, kind)).split()
                    Image.merge("RGB", parts[:3]).save(WORK + name + "_rgb.png"), parts[3].save(WORK + name + "_alpha.png")
                    node.image, faded = bpy.data.images.load(WORK + name + "_rgb.png"), N("ShaderNodeTexImage")
                    faded.image = bpy.data.images.load(WORK + name + "_alpha.png")
                    faded.image.colorspace_settings.name = "Non-Color"
                node.image.colorspace_settings.name, node.image.alpha_mode = "Non-Color", "CHANNEL_PACKED"
            sep, sep2, inv, com, bump = N("ShaderNodeSeparateColor"), N("ShaderNodeSeparateColor"), N("ShaderNodeMath"), N("ShaderNodeCombineColor"), N("ShaderNodeNormalMap")
            inv.operation = "SUBTRACT"
            inv.inputs[0].default_value = 1
            K(mk.outputs[0], sep.inputs[0]), K(nm.outputs[0], sep2.inputs[0]), K(sep2.outputs[1], inv.inputs[1])
            K(sep2.outputs[0], com.inputs[0]), K(inv.outputs[0], com.inputs[1]), K(sep2.outputs[2], com.inputs[2]), K(com.outputs[0], bump.inputs["Color"])
            K(bump.outputs[0], s.inputs["Normal"])
            power, tone = N("ShaderNodeMath"), N("ShaderNodeMix")
            power.operation, tone.data_type = "POWER", "RGBA"
            power.inputs[1].default_value = 3 if slot in ("Bone", "Quill") else 1
            tone.inputs[6].default_value, tone.inputs[7].default_value = (*lo, 1), (*hi, 1)
            K(sep.outputs[0], power.inputs[0]), K(power.outputs[0], tone.inputs[0]), K(tone.outputs[2], s.inputs["Base Color"])
            if slot == "Flesh" and PALE.get(name):
                worn, both = N("ShaderNodeMath"), N("ShaderNodeMix")
                worn.operation, worn.inputs[1].default_value = "POWER", 3
                second = N("ShaderNodeMix")
                second.data_type = both.data_type = "RGBA"
                second.inputs[6].default_value, second.inputs[7].default_value = (*PALE[name][0], 1), (*PALE[name][1], 1)
                K(sep.outputs[0], worn.inputs[0]), K(worn.outputs[0], second.inputs[0])
                K(faded.outputs[0], both.inputs[0]), K(tone.outputs[2], both.inputs[6]), K(second.outputs[2], both.inputs[7]), K(both.outputs[2], s.inputs["Base Color"])
            if slot == "Wound":
                s.inputs["Emission Color"].default_value = (.25, .019, .225, 1)
                K(sep.outputs[2], s.inputs["Emission Strength"])
        materials.append(m)
    for level, pose, offset, move in places:
        lod = record["lods"][level]
        q, m = bend(record, level, pose, move)
        o = lib.new_object("shown", q + np.asarray(offset, float), np.array(lod["t"]))
        uv = np.array(lod["uv"])
        uv[:, 1] = 1 - uv[:, 1]
        rest = o.data.attributes.new("rest", "FLOAT_VECTOR", "POINT")
        middle, radius = (np.array(record["head"]["centre_cm"]) * [.01, -.01, .01], record["head"]["radii_cm"][0] * .01) if "head" in record else (0, 1)
        rest.data.foreach_set("vector", ((np.array(lod["p"]) * [.01, -.01, .01] - middle) / radius).astype(np.float32).ravel())
        o.data.attributes.new("where", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", (np.array(lod["p"]) * [.01, -.01, .01]).astype(np.float32).ravel())
        o.data.uv_layers.new(name="UVMap").data.foreach_set("uv", uv[np.array(lod["t"]).ravel()].astype(np.float32).ravel())
        for k in materials:
            o.data.materials.append(k)
        o.data.polygons.foreach_set("material_index", np.array(lod["s"], np.int32))
        o.data.use_auto_smooth, o.data.auto_smooth_angle = True, math.pi
        o.data.normals_split_custom_set_from_vertices([tuple(k) for k in m])
        if grid:
            lib.only(o)
            wire = o.copy()
            wire.data = o.data.copy()
            bpy.context.collection.objects.link(wire)
            line = bpy.data.materials.new("Line")
            line.use_nodes = True
            line.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.8, .8, .8, 1)
            wire.data.materials.clear()
            wire.data.materials.append(line)
            wire.data.polygons.foreach_set("material_index", np.zeros(len(wire.data.polygons), np.int32))
            lib.apply_modifier(wire, "WIREFRAME", thickness=.004, use_even_offset=False)
    if also:                                                                      # puts more into the picture, such as the tank that the growth sits on
        also()
    bpy.ops.mesh.primitive_plane_add(size=300, location=(0, 0, 0))
    street = bpy.data.materials.new("Street")
    street.use_nodes = True
    street.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.13, .12, .10, 1)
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
    scene.cycles.shading_system = "pods" in record or bool(bright)
    scene.render.engine, scene.cycles.device, scene.cycles.use_denoising, scene.cycles.samples = "CYCLES", "CPU", True, samples
    scene.view_settings.view_transform, scene.view_settings.exposure = "Filmic", .9
    cam = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
    bpy.context.collection.objects.link(cam)
    scene.camera = cam
    cam.data.lens = lens
    a, e = math.radians(yaw), math.radians(pitch)
    cam.location = Vector(target) + Vector((math.cos(a) * math.cos(e), math.sin(a) * math.cos(e), math.sin(e))) * distance
    cam.rotation_euler = (Vector(target) - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.render.resolution_x, scene.render.resolution_y, scene.render.filepath = wide, high, SHOTS + file
    if bright:
        daylight(scene.world)
        sun.data.color = (1, .93, .81)
        scene.render.image_settings.file_format, scene.render.filepath = "OPEN_EXR", WORK + name + "_raw.exr"
        bpy.ops.render.render(write_still=True)
        developed(WORK + name + "_raw.exr", SHOTS + file)
    else:
        bpy.ops.render.render(write_still=True)
    print("SHOT", file, flush=True)
