"""Unwraps modules into one atlas and writes what the painter needs (Blender 5, headless).

build(name, modules, size) -> V:/RR_Velbert/blender/guns/atlas_<name>.npz + atlas_<name>.blend with one object MOD_<module> each.
"""
import json
import math
import os
import random
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vg_geo as G  # noqa: E402
import vg_raster as R  # noqa: E402

WORK = "V:/RR_Velbert/blender/guns/"


def _frame(part):
    g = part.grain
    ref = Vector((0, 0, 1)) if abs(g.z) < 0.9 else Vector((1, 0, 0))
    b = (ref - g * ref.dot(g)).normalized()
    return g, b, g.cross(b)


def _module_mesh(mod, mi, seen):
    """One bmesh with every part. Returns it and per part (first loop, loops, share key)."""
    bm = bmesh.new()
    lt, lp, lu = bm.faces.layers.int.new("tag"), bm.faces.layers.int.new("part"), bm.faces.layers.int.new("own")
    ls, la = bm.faces.layers.float.new("seed"), bm.faces.layers.float.new("arg")
    ll, ln = bm.loops.layers.float_vector.new("L"), bm.loops.layers.float_vector.new("LN")
    for pi, p in enumerate(mod.parts):
        p.bm.normal_update()
        cos = [v.co for v in p.bm.verts]
        g, b, c = _frame(p)
        mid, half = [], []
        for ax in (g, b, c):
            d = [q.dot(ax) for q in cos]
            mid.append((min(d) + max(d)) / 2)
            half.append(max((max(d) - min(d)) / 2, 1e-4))
        own = p.share is None or p.share not in seen
        if p.share is not None and own:
            seen[p.share] = (mi, pi)
        vm = {v: bm.verts.new(v.co) for v in p.bm.verts}
        cid = p.bm.faces.layers.int.get("cutid")
        for f in p.bm.faces:
            try:
                nf = bm.faces.new([vm[v] for v in f.verts])
            except ValueError:
                continue
            nf[lt] = f[cid] - 1 if cid is not None and f[cid] > 0 else G.T[p.tag]
            nf[lp], nf[lu], nf[ls], nf[la] = pi, int(own), p.seed, p.arg
            nf.smooth = True
            for l in nf.loops:
                q = l.vert.co
                loc = [q.dot(ax) - m for ax, m in zip((g, b, c), mid)]
                l[ll] = Vector(loc)
                l[ln] = Vector([a / h for a, h in zip(loc, half)])
        p.bm.free()
        p.bm = None
    bmesh.ops.triangulate(bm, faces=bm.faces, quad_method="BEAUTY", ngon_method="EAR_CLIP")
    bad = [f for f in bm.faces if f.calc_area() < 1e-8]
    if bad:
        bmesh.ops.delete(bm, geom=bad, context="FACES")
    return bm


def _cull(bm, shared, ground=True, rays=22, need=0.004):
    """Removes the triangles that no camera above the ground can see. Shared parts stay whole."""
    tree = BVHTree.FromBMesh(bm)
    rng = random.Random(9)
    dirs = []
    while len(dirs) < rays:
        d = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-0.05, 1)))
        if 0.2 < d.length < 1:
            dirs.append(d.normalized())
    lp = bm.faces.layers.int["part"]
    gone, before = [], 0
    for f in bm.faces:
        if f[lp] in shared:
            continue
        a, b, c = [l.vert.co for l in f.loops]
        n = f.normal
        k = max(6, min(60, int(f.calc_area() * 25)))
        seen = tot = 0
        for _ in range(k):
            u, v = rng.random(), rng.random()
            if u + v > 1:
                u, v = 1 - u, 1 - v
            p = a + (b - a) * u + (c - a) * v
            for d in dirs:
                if d.dot(n) <= 0.02:
                    tot += 1
                    continue
                tot += 1
                if ground and p.z < -0.03:
                    continue
                if tree.ray_cast(p + n * 0.004, d, 60)[0] is None:
                    seen += 1
        if seen < need * tot:
            gone.append(f)
    bmesh.ops.delete(bm, geom=gone, context="FACES")
    return len(gone)


def build(name, modules, size=2048, ground=True, ao_step=4, ao_rays=28, reach=2.5, margin_px=3, north=0.0):
    """north: bearing of map north in the frame of the modules (degrees), for the moss."""
    objs, seen = [], {}
    for mi, mod in enumerate(modules):
        bm = _module_mesh(mod, mi, seen)
        gone = _cull(bm, {i for i, p in enumerate(mod.parts) if p.share is not None}, getattr(mod, 'ground', True)) if mod.cull else 0
        print("  %s: %d hidden triangles removed" % (mod.name, gone), flush=True)
        me = bpy.data.meshes.new("MOD_" + mod.name)
        bm.to_mesh(me)
        bm.free()
        me.uv_layers.new(name="UVMap")
        me.set_sharp_from_angle(angle=math.radians(35))
        ob = bpy.data.objects.new("MOD_" + mod.name, me)
        bpy.context.scene.collection.objects.link(ob)
        objs.append(ob)
    bpy.ops.object.select_all(action="DESELECT")
    for ob in objs:
        ob.select_set(True)
        own = ob.data.attributes["own"].data
        for p in ob.data.polygons:
            p.select = own[p.index].value == 1
    bpy.context.view_layer.objects.active = objs[0]
    bpy.context.scene.tool_settings.mesh_select_mode = (False, False, True)
    bpy.context.scene.tool_settings.use_uv_select_sync = False
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.0, area_weight=0.0, correct_aspect=True, scale_to_bounds=False)
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.average_islands_scale()
    bpy.ops.object.mode_set(mode="OBJECT")
    for mod, ob in zip(modules, objs):                      # texture space per module
        uv = ob.data.uv_layers["UVMap"].data
        a = np.zeros(len(uv) * 2, np.float32)
        uv.foreach_get("uv", a)
        uv.foreach_set("uv", a * mod.density)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.pack_islands(rotate=True, rotate_method="CARDINAL", scale=True, margin_method="FRACTION", margin=margin_px / size, shape_method="CONCAVE")
    bpy.ops.object.mode_set(mode="OBJECT")
    # replicas take the texture space of the first of their kind
    table = {}
    for mi, (mod, ob) in enumerate(zip(modules, objs)):
        me = ob.data
        part, own = [np.zeros(len(me.polygons), np.int32) for _ in range(2)]
        me.attributes["part"].data.foreach_get("value", part)
        me.attributes["own"].data.foreach_get("value", own)
        uv = np.zeros(len(me.loops) * 2, np.float32)
        me.uv_layers["UVMap"].data.foreach_get("uv", uv)
        table[mi] = [part, own, uv.reshape(-1, 2)]
    for mi, mod in enumerate(modules):
        part, own, uv = table[mi]
        for pi, p in enumerate(mod.parts):
            if p.share is None or seen[p.share] == (mi, pi):
                continue
            sm, sp = seen[p.share]
            src = np.nonzero(table[sm][0] == sp)[0]
            dst = np.nonzero(part == pi)[0]
            if len(src) != len(dst):
                raise RuntimeError("shared part differs: %s in %s (%d and %d faces)" % (p.share, mod.name, len(src), len(dst)))
            for k in range(3):
                uv[dst * 3 + k] = table[sm][2][src * 3 + k]
        objs[mi].data.uv_layers["UVMap"].data.foreach_set("uv", uv.ravel())
    out = {k: [] for k in ("uv", "P", "N", "L", "LN", "tag", "seed", "arg", "mod", "part")}
    edges = []
    report = {}
    for mi, (mod, ob) in enumerate(zip(modules, objs)):
        me = ob.data
        n = len(me.polygons)
        vi = np.zeros(n * 3, np.int32)
        me.loops.foreach_get("vertex_index", vi)
        co = np.zeros(len(me.vertices) * 3, np.float32)
        me.vertices.foreach_get("co", co)
        co = co.reshape(-1, 3)
        cn = np.zeros(n * 9, np.float32)
        me.corner_normals.foreach_get("vector", cn)

        def vec(key):
            a = np.zeros(n * 9, np.float32)
            me.attributes[key].data.foreach_get("vector", a)
            return a.reshape(-1, 3, 3)

        def val(key, kind):
            a = np.zeros(n, kind)
            me.attributes[key].data.foreach_get("value", a)
            return a
        part, own, uv = table[mi]
        keep = own == 1
        out["uv"].append(uv.reshape(-1, 3, 2)[keep])
        out["P"].append(co[vi].reshape(-1, 3, 3)[keep])
        out["N"].append(cn.reshape(-1, 3, 3)[keep])
        out["L"].append(vec("L")[keep])
        out["LN"].append(vec("LN")[keep])
        out["tag"].append(val("tag", np.int32)[keep])
        out["seed"].append(val("seed", np.float32)[keep])
        out["arg"].append(val("arg", np.float32)[keep])
        out["mod"].append(np.full(keep.sum(), mi, np.int32))
        out["part"].append(part[keep])
        report[mod.name] = dict(tris=n, own=int(keep.sum()))
        bm = bmesh.new()
        bm.from_mesh(me)
        l_uv, l_own = bm.loops.layers.uv["UVMap"], bm.faces.layers.int["own"]
        for e in bm.edges:
            if len(e.link_faces) != 2 or not e.link_faces[0][l_own]:
                continue
            a = e.calc_face_angle_signed(0)
            if abs(a) < math.radians(24):
                continue
            for l in e.link_loops:
                p, q = l[l_uv].uv, l.link_loop_next[l_uv].uv
                edges.append((p.x, p.y, q.x, q.y, 1.0 if a > 0 else -1.0))
        bm.free()
    out = {k: np.concatenate(v) for k, v in out.items()}
    out["edges"] = np.array(edges, np.float32).reshape(-1, 5)
    # occlusion on a coarse grid
    small = size // ao_step
    idx, bary = R.rasterize(out["uv"], small)
    P, N = R.interp(out["P"], idx, bary), R.interp(out["N"], idx, bary)
    where = np.stack(np.nonzero(idx >= 0), 1)
    owner = out["mod"][idx[idx >= 0]]
    rng = random.Random(3)
    dirs = []
    while len(dirs) < ao_rays:
        d = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1)))
        if 0.1 < d.length < 1:
            dirs.append(d.normalized())
    big, near = np.ones((small, small), np.float32), np.ones((small, small), np.float32)
    for mi, ob in enumerate(objs):
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        tree = BVHTree.FromBMesh(bm)
        bm.free()
        for k in np.nonzero(owner == mi)[0]:
            n = Vector(N[k])
            o = Vector(P[k]) + n * 0.012
            tot = hit = hit2 = 0.0
            for d in dirs:
                c = d.dot(n)
                if c < 0:
                    d, c = -d, -c
                tot += c
                q, _n, _i, dist = tree.ray_cast(o, d, reach)
                if q is None and ground and d.z < -0.02 and o.z > 0:
                    dist = -o.z / d.z
                    q = dist if dist < reach else None
                if q is not None:
                    hit += c * (1 - 0.6 * dist / reach)
                    if dist < 0.16:
                        hit2 += c
            big[where[k, 0], where[k, 1]] = 1 - hit / max(tot, 1e-6)
            near[where[k, 0], where[k, 1]] = 1 - hit2 / max(tot, 1e-6)
    out["ao"], out["ao_near"], out["ao_mask"] = big, near, (idx >= 0)
    areas = np.linalg.norm(np.cross(out["P"][:, 1] - out["P"][:, 0], out["P"][:, 2] - out["P"][:, 0]), axis=1) / 2
    uva = np.abs((out["uv"][:, 1, 0] - out["uv"][:, 0, 0]) * (out["uv"][:, 2, 1] - out["uv"][:, 0, 1]) -
                 (out["uv"][:, 2, 0] - out["uv"][:, 0, 0]) * (out["uv"][:, 1, 1] - out["uv"][:, 0, 1])) / 2
    for mi, mod in enumerate(modules):
        k = out["mod"] == mi
        report[mod.name].update(area=round(float(areas[k].sum()), 1), px_per_m=round(float(math.sqrt(uva[k].sum() / max(areas[k].sum(), 1e-6)) * size), 1))
    out["density"] = np.array([report[m.name]["px_per_m"] for m in modules], np.float32)
    out["tags"], out["mods"] = np.array(G.TAGS), np.array([m.name for m in modules])
    np.savez(WORK + "atlas_%s.npz" % name, size=size, north=np.float32([math.cos(math.radians(north)), math.sin(math.radians(north)), 0]), **out)
    extra = {m.name: dict(hulls=[[list(p) for p in h] for h in m.hulls], nav=m.nav, sockets={k: list(v) for k, v in m.sockets.items()}) for m in modules}
    json.dump(dict(report=report, extra=extra, filled=float((idx >= 0).mean())), open(WORK + "atlas_%s.json" % name, "w"), indent=1)
    bpy.ops.wm.save_as_mainfile(filepath=WORK + "atlas_%s.blend" % name)
    print("ATLAS %s: %d tris own %d, filled %.0f %%" % (name, sum(r["tris"] for r in report.values()), len(out["tag"]), 100 * (idx >= 0).mean()))
    for k, r in report.items():
        print("  %-22s tris %5d own %5d area %6.1f m2 %5.0f px/m" % (k, r["tris"], r["own"], r["area"], r["px_per_m"]))
