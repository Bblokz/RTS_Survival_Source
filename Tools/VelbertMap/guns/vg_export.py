"""Puts the modules together and writes FBX for Unreal (Blender 5, headless, no render).

    blender -b --factory-startup -P vg_export.py -- [name ...]      -> V:/RR_Velbert/guns/fbx/SM_VEL_GUN_<name>.fbx + kit.json
Vertex colour. Atlas slot: red = tint x occlusion of the whole, green = lamp. Bank slot: red = fresh spoil, green = blend at the foot.
"""
import json
import math
import os
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vg_places as PL  # noqa: E402
import vg_soft  # noqa: E402

WORK, OUT = "V:/RR_Velbert/blender/guns/", "V:/RR_Velbert/guns/fbx/"
ATLAS = ("Bunker", "Tower", "Works", "Machines")
SLOTS = {**{a: "M_VEL_GUN_" + a for a in ATLAS + ("Duds",)}, "Bank": "M_VEL_GUN_Bank", "Net": "M_VEL_GUN_Net", "Earth": "M_VEL_GUN_Earth"}
EXTRA = {a: json.load(open(WORK + "atlas_%s.json" % a))["extra"] for a in ATLAS + ("Duds",)}
MAX_NAV = 48


def recipes():
    out = {}

    def one(atlas, name, short=None):
        s = PL.Set()
        s.put(name, (0, 0, 0), 0, 1.0, atlas)
        out[short or name] = s
    for a in ATLAS:
        for n in EXTRA[a]:
            one(a, n)
    out["BunkerBanks"], out["PostBanks"] = PL.bunker_banks(), PL.post_banks()
    for n in PL.PLACES:
        sets = PL.PLACES[n]()
        banks = PL.Set()
        banks.banks, sets["base"].banks = sets["base"].banks, []
        banks.ruts, sets["base"].ruts = sets["base"].ruts, []
        out["Place%d_Banks" % n] = banks
        for key, short in (("base", "Base"), ("sound", "Sound"), ("idle", "Empty"), ("use", "InUse"), ("ruin", "Destroyed")):
            out["Place%d_%s" % (n, short)] = sets[key]
    out.update(PL.graves())
    return out


MESH = {}


def module(atlas, name):
    if (atlas, name) not in MESH:
        with bpy.data.libraries.load(WORK + "atlas_%s.blend" % atlas) as (_src, dst):
            dst.meshes = ["MOD_" + name.rstrip("!")]
        me = dst.meshes[0]
        tags = [str(t) for t in np.load(WORK + "atlas_%s.npz" % atlas)["tags"]]
        tag = np.zeros(len(me.polygons), np.int32)
        me.attributes["tag"].data.foreach_get("value", tag)
        if name.endswith("!"):
            vg_soft.bare_dud(me, tag, tags)
            tag = np.zeros(len(me.polygons), np.int32)
            me.attributes["tag"].data.foreach_get("value", tag)
        dim = np.zeros(len(me.polygons), np.float32)                                         # a lamp part's number takes glow away: panes are dimmer than bulbs
        me.attributes["arg"].data.foreach_get("value", dim)
        lamp = np.repeat(np.isin(tag, [tags.index(t) for t in ("LAMP", "PANE") if t in tags]) * (1 - np.clip(dim, 0, 1)), 3).astype(np.float32)
        for a in ("tag", "part", "own", "seed", "arg", "L", "LN"):
            me.attributes.remove(me.attributes[a])
        MESH[atlas, name] = (me, lamp)
    return MESH[atlas, name]


def colour(me, values):
    c = me.color_attributes.new("Col", "BYTE_COLOR", "CORNER")
    c.data.foreach_set("color", np.clip(values, 0, 1).astype(np.float32).ravel())


def build(name, s):
    """One object in the Unreal frame, metres; hulls and navigation boxes beside it."""
    obs, hulls, nav = [], [], []
    coll = bpy.context.scene.collection
    for atlas, mod, p, yaw, tint in s.items:
        src, lamp = module(atlas, mod)
        me = src.copy()
        M = Matrix.Translation(p) @ Matrix.Rotation(math.radians(yaw), 4, "Z") @ Matrix.Diagonal((PL.WIDE.get(mod, 1), PL.WIDE.get(mod, 1), 1, 1))
        me.transform(M)
        c = np.ones((len(me.loops), 4), np.float32)
        c[:, 0], c[:, 1], c[:, 2] = tint, lamp, 0
        colour(me, c)
        me.materials.clear()
        me.materials.append(slot(SLOTS[atlas]))
        ob = bpy.data.objects.new(name, me)
        obs.append(ob)
        x = EXTRA[atlas][mod.rstrip("!")]
        for h in x["hulls"]:
            hulls.append([M @ Vector(q) for q in h])
        for cx, cy, z0, z1, hx, hy, w in x["nav"]:
            q = M @ Vector((cx, cy, 0))
            nav.append([q.x, q.y, z0 + p[2], z1 + p[2], hx, hy, w + yaw])
    for bm, sl in [(vg_soft.bank(**b), "Bank") for b in s.banks] + [(vg_soft.ruts(**r), "Bank") for r in s.ruts] + [(vg_soft.mound(**q), "Bank") for q in s.mounds] + [(vg_soft.bowl(**q), "Bank") for q in s.bowls] + [(vg_soft.dud_pit(**q), "Earth") for q in s.pits] + [(vg_soft.net(**n), "Net") for n in s.nets]:
        me = bpy.data.meshes.new("soft")
        bm.to_mesh(me)
        bm.free()
        me.materials.append(slot(SLOTS[sl]))
        obs.append(bpy.data.objects.new(name, me))
    for ob in obs:
        coll.objects.link(ob)
    bpy.ops.object.select_all(action="DESELECT")
    for ob in obs:
        ob.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    if len(obs) > 1:
        bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    ob.name = "SM_VEL_GUN_" + name
    ob.data.name = ob.name
    occlusion(ob.data, name)
    return ob, hulls, nav


_SLOT = {}


def slot(name):
    if name not in _SLOT:
        _SLOT[name] = bpy.data.materials.new(name)
    return _SLOT[name]


def occlusion(me, name, reach=1.3, rays=14):
    """Things that stand together darken each other and the foot of everything: into vertex red of the atlas slots."""
    if not len(me.polygons):
        return
    atlas_slots = {i for i, m in enumerate(me.materials) if m and m.name.split(".")[0] not in (SLOTS["Bank"], SLOTS["Net"], SLOTS["Earth"])}
    bm = bmesh.new()
    bm.from_mesh(me)
    tree = BVHTree.FromBMesh(bm)
    bm.free()
    g = np.random.default_rng(5)
    dirs = []
    while len(dirs) < rays:
        d = Vector(g.uniform(-1, 1, 3))
        if 0.1 < d.length < 1 and d.z > -0.2:
            dirs.append(d.normalized())
    ground = not name.startswith(("Locator", "Searchlight", "Wire"))
    n = len(me.loops)
    vi, no, col = np.zeros(n, np.int32), np.zeros(n * 3, np.float32), np.zeros(n * 4, np.float32)
    me.loops.foreach_get("vertex_index", vi)
    me.corner_normals.foreach_get("vector", no)
    att = me.color_attributes["Col"]
    att.data.foreach_get("color", col)
    no, col = no.reshape(-1, 3), col.reshape(-1, 4)
    cache = {}
    for p in me.polygons:
        if p.material_index not in atlas_slots:
            continue
        for li in p.loop_indices:
            k = (vi[li], *(int(q * 3) for q in no[li]))
            if k not in cache:
                nn = Vector(no[li])
                o = me.vertices[vi[li]].co + nn * 0.05
                tot = hit = 0.0
                for d in dirs:
                    c = d.dot(nn)
                    if c < 0:
                        continue
                    tot += c
                    _q, _n, _i, dist = tree.ray_cast(o, d, reach)
                    if dist is None and ground and d.z < -0.03 and o.z > 0 and -o.z / d.z < reach:
                        dist = -o.z / d.z
                    if dist is not None:
                        hit += c * (1 - dist / reach)
                cache[k] = 1 - 0.42 * hit / tot if tot > 0 else 0.8
            col[li, 0] *= cache[k]
    att.data.foreach_set("color", col.ravel())


def export(name, ob, hulls, nav):
    me = ob.data
    for a in [a.name for a in me.color_attributes if a.name != "Col"]:
        me.color_attributes.remove(me.color_attributes[a])
    me.color_attributes.active_color = me.color_attributes["Col"]
    me.transform(Matrix.Diagonal((100, -100, 100, 1)))
    me.flip_normals()
    co = np.zeros(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3) * np.float32([1, -1, 1])
    parts = [ob]
    for i, pts in enumerate(hulls):
        hb = bmesh.new()
        for q in pts:
            hb.verts.new((q.x * 100, -q.y * 100, q.z * 100))
        r = bmesh.ops.convex_hull(hb, input=hb.verts)
        bmesh.ops.triangulate(hb, faces=hb.faces)
        bmesh.ops.recalc_face_normals(hb, faces=hb.faces)
        assert hb.calc_volume() > 1000, "hull %d of %s is flat" % (i, name)                  # cubic cm: a flat hull imports without collision
        hm = bpy.data.meshes.new("UCX_%s_%02d" % (ob.name, i))
        hb.to_mesh(hm)
        hb.free()
        ho = bpy.data.objects.new(hm.name, hm)
        bpy.context.scene.collection.objects.link(ho)
        parts.append(ho)
    bpy.ops.object.select_all(action="DESELECT")
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = ob
    os.makedirs(OUT, exist_ok=True)
    bpy.ops.export_scene.fbx(filepath=OUT + ob.name + ".fbx", use_selection=True, object_types={"MESH"}, global_scale=1.0, apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE",
                             axis_forward="X", axis_up="Z", mesh_smooth_type="FACE", use_tspace=True, bake_anim=False, add_leaf_bones=False, use_custom_props=False,
                             colors_type="LINEAR", prioritize_active_color=True)
    per = np.bincount(np.array([p.material_index for p in me.polygons]), minlength=len(me.materials))
    used = [m.name for m, k in zip(me.materials, per) if k]
    info = dict(tris=int(per.sum()), slots=used, hulls=len(hulls), nav=nav, bounds=[co.min(0).round(1).tolist(), co.max(0).round(1).tolist()])
    for o in parts:
        bpy.data.objects.remove(o)
    return info


if __name__ == "__main__":
    only = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    bpy.ops.wm.read_factory_settings(use_empty=True)
    us = bpy.context.scene.unit_settings
    us.system, us.scale_length, us.length_unit = "METRIC", 0.01, "CENTIMETERS"
    path = "V:/RR_Velbert/guns/kit.json"
    kit = json.load(open(path)) if os.path.exists(path) else dict(meshes={}, sockets={}, place_nav={})
    kit["sockets"] = {n: x["sockets"] for a in ATLAS for n, x in EXTRA[a].items() if x["sockets"]}
    recipe = recipes()
    tot = 0
    for name, s in recipe.items():
        if only and not any(name.startswith(o) for o in only):
            continue
        ob, hulls, nav = build(name, s)
        info = export(name, ob, hulls, nav)
        kit["meshes"][name] = info
        tot += info["tris"]
        print("MESH %-20s tris %6d slots %s hulls %d nav %d" % (name, info["tris"], [q[10:] for q in info["slots"]], info["hulls"], len(nav)), flush=True)
    for n in PL.PLACES:                                                                      # the same boxes in every state: walls and stores, big ones first
        boxes = kit["meshes"]["Place%d_Base" % n]["nav"] + kit["meshes"]["Place%d_Sound" % n]["nav"]
        boxes.sort(key=lambda b: -b[4] * b[5])
        kit["place_nav"][str(n)] = boxes[:MAX_NAV]
        print("PLACE %d: %d navigation boxes%s" % (n, len(boxes), "" if len(boxes) <= MAX_NAV else ", CUT to %d" % MAX_NAV))
    kit["lamps"] = {str(n): [list(q) for q in PL.PLACES[n]()["use"].lamps] for n in PL.PLACES}
    json.dump(kit, open(path, "w"), indent=1)
    print("EXPORTED %d triangles" % tot)
