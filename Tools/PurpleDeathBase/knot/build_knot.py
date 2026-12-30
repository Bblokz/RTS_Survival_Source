"""The Nerve Knot (sketch A, moving version C) as game meshes and skin.
    blender.exe --background -t 5 --python build_knot.py [-- nobake]      after sketch/bake.py; -> Saved/PurpleFaction/base/knot/{fbx,tex,mesh.json}

UV0 = skin.  UV1.x = number of this vertex in the finest mesh, which is its column in the movement textures. V is written as 1 - v: Unreal's FBX import turns
it round.  Colour R = pale heads of the feelers, B = red thread. Slot 0 is the flesh, slot 1 the glass of the knot. Coarser levels only use vertices of the
finest one, so every level reads the same textures."""
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); sys.path.insert(0, r"D:\Blender\BlenderProjects\BlenderTanks\CustomMapItems\Environment\ParisOrganisms")
sys.dont_write_bytecode = True
import bpy, numpy as np
from mathutils.kdtree import KDTree
import organism_lib as L
import skin
OUT = r"D:\UE5Projects\RTS_Survival\Saved\PurpleFaction\base\knot"; FBX, TEX = os.path.join(OUT, "fbx"), os.path.join(OUT, "tex")
TRIS, SIZE, NAMES = [None, 11000, 5200, 2400], 2048, ["Flesh", "Horn", "Glass", "Thread"]; GLASS = 2
bpy.ops.wm.read_factory_settings(use_empty=True)
z = np.load(os.path.join(HERE, "sketch", "C.npz")); REST, F, FM, KIND = z["rest"].astype(float), z["faces"], z["face_mat"].astype(int), z["zone_name"]; N = len(REST)

o = L.new_object("Skin", REST, F); me = o.data; assert len(me.polygons) == len(F)
for m in NAMES: me.materials.append(bpy.data.materials.new(m))
me.polygons.foreach_set("material_index", FM.astype(np.int32)); me.polygons.foreach_set("use_smooth", np.ones(len(F), bool)); me.uv_layers.new(name="Skin")
L.only(o); bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_mode(type="FACE"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.uv.smart_project(angle_limit=1.25, island_margin=0.0, area_weight=0.0)
bpy.ops.uv.select_all(action="SELECT"); bpy.ops.uv.average_islands_scale(); bpy.ops.uv.pack_islands(udim_source="CLOSEST_UDIM", rotate=True, rotate_method="ANY", shape_method="CONCAVE", margin_method="ADD", margin=0.0008); bpy.ops.object.mode_set(mode="OBJECT")
order = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", order); assert (order.reshape(-1, 3) == F).all()
UV0 = np.empty(len(me.loops) * 2, np.float32); me.uv_layers["Skin"].data.foreach_get("uv", UV0); UV0 = UV0.reshape(-1, 3, 2)
a, b = UV0[:, 1] - UV0[:, 0], UV0[:, 2] - UV0[:, 0]; p = REST[F]; world = np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1).sum(); flat = np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]).sum(); PX = SIZE * (flat / world) ** .5
print("UV used %.2f, pixels a metre %.0f, range %.3f..%.3f" % (flat / 2, PX, UV0.min(), UV0.max()), flush=True)
me.attributes.new("rest", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", REST.astype(np.float32).ravel())
for k, v in (("outer", z["outer"]), ("single", z["single"]), ("occ", z["occ"]), ("tx", z["theta"][:, 0]), ("ty", z["theta"][:, 1])): me.attributes.new(k, "FLOAT", "POINT").data.foreach_set("value", v.astype(np.float32))
if "nobake" not in sys.argv: skin.bake(o, NAMES, SIZE, TEX)
bpy.data.objects.remove(o)

# ------------------------------------------------------------------------------------------------ meshes
ASLEEP = REST.copy(); ASLEEP[z["moving"]] += z["offset"][-1, :, :3].astype(float); ASLEEP[z["still"]] = REST[z["still"]]
colour = np.zeros((N, 4)); colour[KIND == "ball", 0] = 1; colour[KIND == "thread", 2] = 1; colour[:, 3] = 1


def coarser(target):
    """Reduced mesh, every corner then moved to the nearest vertex of the same part of the finest one."""
    o = L.new_object("Work", REST, F); o.data.uv_layers.new(name="Skin", do_init=False).data.foreach_set("uv", UV0.ravel()); trees = []
    for m in NAMES: o.data.materials.append(bpy.data.materials[m])
    o.data.polygons.foreach_set("material_index", FM.astype(np.int32))
    for q in range(4):
        i = np.unique(F[FM == q]); t = KDTree(len(i))
        for k in i: t.insert(REST[k], int(k))
        t.balance(); trees.append(t)
    L.reduce_to(o, target); me = o.data; p = L.coords(o); f = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", f); f = f.reshape(-1, 3); fm = np.empty(len(f), np.int32); me.polygons.foreach_get("material_index", fm)
    q = np.zeros(len(p), np.int32); q[f.ravel()] = np.repeat(fm, 3); near = np.array([trees[k].find(c)[1] for k, c in zip(q, p)]); uv = np.empty(len(f) * 6, np.float32); me.uv_layers[0].data.foreach_get("uv", uv); uv = uv.reshape(-1, 3, 2)
    f = near[f]; ok = (f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 2] != f[:, 0]); f, uv, fm = f[ok], uv[ok], fm[ok]; _, once = np.unique(np.sort(f, 1), axis=0, return_index=True); f, uv, fm = f[once], uv[once], fm[once]
    print("LEVEL", target, "->", len(f), "farthest snap %.3f m" % np.linalg.norm(REST[near] - p, axis=1).max(), flush=True); bpy.data.objects.remove(o); return f, uv, fm


hulls, info = [], dict(levels=[]); r = np.hypot(REST[:, 0], REST[:, 1]); h = REST[:, 2]; net = np.isin(KIND, ("helix", "ring", "tie", "stalk"))
for pick in (np.isin(KIND, ("cord", "helix")) & (r < 4.7) & (h < .7), net & (h > .4) & (h < 2.3), net & (h > 2.1) & (h < 4.5), net & (h > 4.3)):
    n = "UCX_SM_PD_NerveKnot_%02d" % len(hulls); x = L.hull(n, REST[pick], 20); x.name = n; hulls.append(x)
SLOTS = [bpy.data.materials.new("Knot"), bpy.data.materials.new("KnotGlass")]
for k, target in enumerate(TRIS):
    f, uv, fm = (F, UV0, FM) if target is None else coarser(target); ids = np.unique(f); m = np.full(N, -1); m[ids] = np.arange(len(ids)); end = "" if k == 0 else "_LOD%d" % k
    for name, P in (("SM_PD_NerveKnot", REST), ("SM_PD_NerveKnot_Husk", ASLEEP)):
        husk = "Husk" in name; o = L.new_object(name + end, P[ids], m[f]); assert len(o.data.polygons) == len(f), name
        o.data.uv_layers.new(name="Skin", do_init=False).data.foreach_set("uv", uv.astype(np.float32).ravel()); o.data.uv_layers["Skin"].active_render = True
        L.vertex_uv(o, "Place", np.stack([ids.astype(float), np.zeros(len(ids))], 1)); L.point_colour(o, "Parts", colour[ids])
        for s in SLOTS[:1 if husk else 2]: o.data.materials.append(s)
        if not husk: o.data.polygons.foreach_set("material_index", (fm == GLASS).astype(np.int32))
        o.data.polygons.foreach_set("use_smooth", np.ones(len(f), bool)); L.export_fbx(os.path.join(FBX, name + end + ".fbx"), [o] + (hulls if k == 0 and not husk else [])); bpy.data.objects.remove(o)
    info["levels"].append(len(f))
json.dump(dict(info, hulls=len(hulls), pixels_a_metre=round(PX)), open(os.path.join(OUT, "mesh.json"), "w"), indent=1); print("KNOT_DONE", info, flush=True)
