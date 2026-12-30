"""The Cloud Chimney (sketch C, moving version C) as game meshes and skin.
    blender.exe --background -t 5 --python build_chimney.py      after sketch/bake.py; -> Saved/PurpleFaction/base/chimney/{fbx,tex,shape.npz,manifest.json}

UV0 = skin; the seven columns share the place of the first one.  UV1 = (column of this vertex in the movement textures, how much of its light),
UV2 = (how much of the light of the foot's middle, spare).  Colour R = 1 on the threads, which glow most where one looks straight at them.
Still skin of the foot points at one of 8 lamp columns behind the moving vertices. V is written as 1 - v: Unreal's FBX import turns it round.
Coarser levels only use vertices of the finest one, so every level reads the same textures."""
import json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); sys.path.insert(0, r"D:\Blender\BlenderProjects\BlenderTanks\CustomMapItems\Environment\ParisOrganisms")
sys.dont_write_bytecode = True
import bpy, numpy as np
from mathutils.kdtree import KDTree
import organism_lib as L
import skin
OUT = r"D:\UE5Projects\RTS_Survival\Saved\PurpleFaction\base\chimney"
FBX, TEX = os.path.join(OUT, "fbx"), os.path.join(OUT, "tex")
for d in (FBX, TEX): os.makedirs(d, exist_ok=True)
TRIS, SIZE = [None, 13500, 6000, 2400], 2048
UE = np.array((1.0, -1.0, 1.0))
bpy.ops.wm.read_factory_settings(use_empty=True)
z = np.load(os.path.join(OUT, "C.npz")); REST, F, FM, KIND, COL = z["rest"].astype(float), z["faces"], z["face_mat"], z["kind"], z["col"]
MATS = [str(m) for m in z["mats"]]; N, MOVING = len(REST), z["moving"]; STILL = np.setdiff1d(np.arange(N), MOVING)
foot_faces = np.nonzero(FM == MATS.index("Foot"))[0]; per_col = foot_faces[0] // 7; nv = int(F[:per_col].max()) + 1
assert foot_faces[0] == per_col * 7 and all((F[per_col * i:per_col * (i + 1)] == F[:per_col] + nv * i).all() for i in range(7)), "columns are not alike"

# ------------------------------------------------------------------------------------------------ skin: one column and the foot side by side
first = int(F[foot_faces].min()); pick = np.concatenate([np.arange(nv), np.arange(first, N)]); back = np.full(N, -1); back[pick] = np.arange(len(pick))
faces = np.concatenate([F[:per_col], F[foot_faces]]); fm = np.concatenate([FM[:per_col], FM[foot_faces]])
o = L.new_object("Skin", REST[pick], back[faces]); me = o.data; assert len(me.polygons) == len(faces)
for m in MATS: me.materials.append(bpy.data.materials.new(m))
me.polygons.foreach_set("material_index", fm.astype(np.int32))
seam = set(); at = 0
for sides, rings, count in ((5, 19, 12), (8, 12, 1), (5, 34, 2), (5, 5, 6)):
    for _ in range(count):
        for r in range(rings - 1): seam.add((at + r * sides, at + (r + 1) * sides))
        at += rings * sides
assert at == nv, (at, nv)
for e in me.edges: e.use_seam = tuple(sorted(e.vertices)) in seam
me.uv_layers.new(name="Skin"); L.only(o); bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_mode(type="FACE")


def select(foot):
    bpy.ops.object.mode_set(mode="OBJECT"); me.polygons.foreach_set("select", (fm == MATS.index("Foot")) == foot); bpy.ops.object.mode_set(mode="EDIT")


select(False); bpy.ops.uv.unwrap(method="ANGLE_BASED", margin=0.002)
select(True); bpy.ops.uv.smart_project(angle_limit=1.25, island_margin=0.002, area_weight=0.3)
bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.uv.select_all(action="SELECT"); bpy.ops.uv.average_islands_scale(); bpy.ops.uv.pack_islands(rotate=True, margin_method="ADD", margin=0.0022)
bpy.ops.object.mode_set(mode="OBJECT")
uv = np.empty(len(me.loops) * 2, np.float32); me.uv_layers["Skin"].data.foreach_get("uv", uv); uv = uv.reshape(-1, 3, 2)
order = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", order); assert (order.reshape(-1, 3) == back[faces]).all()
a, b = uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]; p = REST[faces]; world = np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1).sum(); flat = np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]).sum()
print("UV used %.2f, pixels a metre %.0f, range %.3f..%.3f" % (flat / 2, SIZE * (flat / world) ** .5, uv.min(), uv.max()), flush=True)
UV0 = np.concatenate([np.tile(uv[:per_col], (7, 1, 1)), uv[per_col:]])
me.attributes.new("rest", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", REST[pick].astype(np.float32).ravel())
for k, v in (("mask", z["mask"]), ("outer", z["out"]), ("occ", z["occ"])): me.attributes.new(k, "FLOAT", "POINT").data.foreach_set("value", v[pick].astype(np.float32))
if "nobake" not in sys.argv: skin.bake(o, MATS, SIZE, TEX)
bpy.data.objects.remove(o)

# ------------------------------------------------------------------------------------------------ meshes
column, weight, middle = np.zeros(N), np.ones(N), np.zeros(N)
column[MOVING] = np.arange(len(MOVING)); column[STILL] = len(MOVING) + z["still_lamp"]; weight[STILL] = z["still_mask"]; middle[STILL] = z["still_deep"]
ASLEEP = REST.copy(); ASLEEP[MOVING] += z["offset_cm"][-1].astype(float) / 100
colour = np.zeros((N, 4)); colour[KIND == 2, 0] = 1; colour[:, 3] = 1


def level(name, points, faces, uv0, husk):
    o = L.new_object(name, points, faces); assert len(o.data.polygons) == len(faces), name
    o.data.uv_layers.new(name="Skin", do_init=False).data.foreach_set("uv", uv0.astype(np.float32).ravel()); o.data.uv_layers["Skin"].active_render = True
    return o


def store(o, ids):
    L.vertex_uv(o, "Place", np.stack([column[ids], 1 - weight[ids]], 1)); L.vertex_uv(o, "Middle", np.stack([middle[ids], np.ones(len(ids))], 1)); L.point_colour(o, "Parts", colour[ids])
    o.data.materials.append(bpy.data.materials.get("Chimney") or bpy.data.materials.new("Chimney"))


def snap(trees, part, place):
    """Its own part, unless that has gone from here."""
    own = trees[part].find(place)
    return own[1] if own[2] < .4 else min((t.find(place) for t in trees), key=lambda x: x[2])[1]


def coarser(target):
    """Reduced mesh, every corner then moved to the nearest vertex of the same part of the finest one."""
    o = level("Work", REST, F, UV0, False); trees = []
    for m in MATS: o.data.materials.append(bpy.data.materials.get(m) or bpy.data.materials.new(m))
    o.data.polygons.foreach_set("material_index", FM.astype(np.int32))
    for q in range(len(MATS)):
        i = np.unique(F[FM == q]); t = KDTree(len(i))
        for k in i: t.insert(REST[k], int(k))
        t.balance(); trees.append(t)
    L.reduce_to(o, target); me = o.data; p = L.coords(o); f = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", f); f = f.reshape(-1, 3)
    of = np.empty(len(f), np.int32); me.polygons.foreach_get("material_index", of); q = np.zeros(len(p), np.int32); q[f.ravel()] = np.repeat(of, 3)      # faces keep their part, corners do not
    near = np.array([snap(trees, k, c) for k, c in zip(q, p)]); uv = np.empty(len(f) * 6, np.float32); me.uv_layers[0].data.foreach_get("uv", uv); uv = uv.reshape(-1, 3, 2)
    f = near[f]; ok = (f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 2] != f[:, 0]); f, uv = f[ok], uv[ok]; _, once = np.unique(np.sort(f, 1), axis=0, return_index=True); f, uv = f[once], uv[once]
    far = np.linalg.norm(REST[near] - p, axis=1).max(); print("LEVEL", target, "->", len(f), "farthest snap %.3f m" % far, flush=True); bpy.data.objects.remove(o)
    return f, uv


info = dict(levels=[]); hulls = []


def hull_of(points):
    k = len(hulls); o = L.hull("UCX_SM_PD_CloudChimney_%02d" % k, points, 20); o.name = "UCX_SM_PD_CloudChimney_%02d" % k; hulls.append(o)


foot_v = REST[KIND == 3]; hull_of(foot_v[np.hypot(foot_v[:, 0], foot_v[:, 1]) < 4.2])
for i in range(7):
    s = z["s"]; c = (COL == i) & (KIND != 3); hull_of(REST[c & (s < .58)]); hull_of(REST[c & (s > .54)])
for k, target in enumerate(TRIS):
    f, uv = (F, UV0) if target is None else coarser(target); ids = np.unique(f); m = np.full(N, -1); m[ids] = np.arange(len(ids)); end = "" if k == 0 else "_LOD%d" % k
    for name, P in (("SM_PD_CloudChimney", REST), ("SM_PD_CloudChimney_Husk", ASLEEP)):
        o = level(name + end, P[ids], m[f], uv, "Husk" in name); store(o, ids)
        L.export_fbx(os.path.join(FBX, name + end + ".fbx"), [o] + (hulls if k == 0 and "Husk" not in name else [])); bpy.data.objects.remove(o)
    info["levels"].append(len(f))
json.dump(dict(info, hulls=len(hulls), pixels_a_metre=round(SIZE * (flat / world) ** .5)), open(os.path.join(OUT, "mesh.json"), "w"), indent=1)
print("CHIMNEY_DONE", info, flush=True)
