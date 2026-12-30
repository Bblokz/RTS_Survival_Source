"""The Worm Well (sketch F, moving version B "Swallowing") as game meshes and skin.
    blender.exe --background -t 6 --python build_well.py [-- nobake]     ->  Saved/PurpleFaction/base/well/{fbx,tex,shape.npz,mesh.json}

Shape, materials and movement are those of the sketch: 05_worm_well_motion/B.npz and lib.py of 04_host_womb.
UV0 = skin.  UV1.x = column of the vertex in the movement textures; still vertices share the column behind the moving ones, which never moves.
Coarser levels only use vertices of the finest one, so every level reads the same textures. The faces of the loose slabs are flat, all else is smooth."""
import json, math, os, sys
sys.dont_write_bytecode = True
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
sys.argv = ["blender", "--"]
ROOT = r"D:\UE5Projects\RTS_Survival\Saved\PurpleFaction"; SKETCH = os.path.join(ROOT, r"concepts\buildings"); OUT = os.path.join(ROOT, r"base\well")
sys.path.insert(0, os.path.join(SKETCH, "04_host_womb"))
import lib
from lib import *
from mathutils.kdtree import KDTree
FBX, TEX = os.path.join(OUT, "fbx"), os.path.join(OUT, "tex")
TRIS, SIZE, NAME = [None, 6600, 3200, 1500], 2048, "SM_PD_WormWell"
z, base = np.load(os.path.join(SKETCH, r"05_worm_well_motion\B.npz")), np.load(os.path.join(SKETCH, r"05_worm_well_motion\base.npz"))
yaw = math.radians(-20); TURN = np.array([[math.cos(yaw), -math.sin(yaw), 0], [math.sin(yaw), math.cos(yaw), 0], [0, 0, 1.0]])      # as it stood in the pictures
REST, F, FM, MATS = z["rest"].astype(float) @ TURN.T, z["faces"], z["face_mat"], [str(m) for m in z["mats"]]
MOVING, N = z["moving"], len(z["rest"]); OFFSET = z["offset_cm"].astype(float) @ TURN.T / 100
STONE = FM == MATS.index("Stone"); STONE_V = np.zeros(N, bool); STONE_V[np.unique(F[STONE])] = True
assert not STONE_V[np.unique(F[~STONE])].any()
column = np.full(N, len(MOVING)); column[MOVING] = np.arange(len(MOVING))
ASLEEP = REST.copy(); ASLEEP[MOVING] += OFFSET[-1]
MOUTHS = [dict(place=(base["axis_c"][i][np.abs(base["axis_s"][i] - 1).argmin()] @ TURN.T).tolist(), start=s) for i, s in enumerate((0.0, 6.0, 3.0))]
np.savez(os.path.join(OUT, "shape.npz"), rest=REST, faces=F, moving=MOVING, offset=OFFSET, stretch=z["stretch"], stone=STONE_V, rows=[int(z["clip_loop"][1]), int(z["clip_sleep"][1])], rate=float(z["rate"]))
bpy.ops.wm.read_factory_settings(use_empty=True)

# ------------------------------------------------------------------------------------------------ skin
o = L.new_object("Skin", REST, F); me = o.data; assert len(me.polygons) == len(F)
me.polygons.foreach_set("material_index", FM.astype(np.int32)); me.polygons.foreach_set("use_smooth", ~STONE)
me.attributes.new("rest", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", REST.astype(np.float32).ravel())
for m in MATS: me.materials.append(bpy.data.materials.new("Slot" + m))
me.uv_layers.new(name="Skin"); L.only(o); bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_mode(type="FACE"); bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=1.2, island_margin=0.0015, area_weight=0.3); bpy.ops.uv.select_all(action="SELECT"); bpy.ops.uv.average_islands_scale(); bpy.ops.uv.pack_islands(rotate=True, margin_method="ADD", margin=0.0018)
bpy.ops.object.mode_set(mode="OBJECT")
uv = np.empty(len(me.loops) * 2, np.float32); me.uv_layers["Skin"].data.foreach_get("uv", uv); UV0 = uv.reshape(-1, 3, 2)
order = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", order); assert (order.reshape(-1, 3) == F).all()
a, b = UV0[:, 1] - UV0[:, 0], UV0[:, 2] - UV0[:, 0]; p = REST[F]; world = np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1).sum(); flat = np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]).sum()
pixels = SIZE * (flat / world) ** .5; print("UV used %.2f, pixels a metre %.0f, range %.3f..%.3f" % (flat / 2, pixels, UV0.min(), UV0.max()), flush=True)


def bake():
    """The painted materials of the sketch: D colour, N relief, M (R roughness, G metal, B occlusion). Each part shines by itself, so nothing around it matters."""
    from PIL import Image
    lib.start(); given = {"Skin": M["skin"], "Horn": M["horn"], "Loam": M["loam"], "Stone": M["stone"], "Bottom": plain((0.0008, 0.0004, 0.0008), 1.0, 0.0, "Bottom")}; sockets = []
    for i, name in enumerate(MATS):
        m = given[name]; me.materials[i] = m; t = m.node_tree; r = t.nodes.new("ShaderNodeAttribute"); r.attribute_name = "rest"
        for l in list(t.links):
            if l.from_node.type == "NEW_GEOMETRY" and l.from_socket.name == "Position": to = l.to_socket; t.links.remove(l); t.links.new(r.outputs["Vector"], to)
        s = t.nodes["Principled BSDF"]; out = next(n for n in t.nodes if n.type == "OUTPUT_MATERIAL"); sockets.append((t, s, out, t.nodes.new("ShaderNodeEmission"), t.nodes.new("ShaderNodeTexImage")))
    sc = bpy.context.scene; sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.use_denoising = False
    if sc.world is None: sc.world = bpy.data.worlds.new("World")
    sc.world.light_settings.distance = 2.0; s_ = sc.render.bake; s_.use_selected_to_active = False; s_.margin = 0; L.only(o); got = {}
    for what, samples in (("Base Color", 8), ("Roughness", 8), ("Metallic", 4), ("cover", 4), ("NORMAL", 8), ("AO", 64)):
        im = bpy.data.images.new(what, SIZE, SIZE, alpha=False, float_buffer=True); im.colorspace_settings.name = "Non-Color"; sc.cycles.samples = samples
        for t, s, out, e, tex in sockets:
            tex.image = im; t.nodes.active = tex; t.links.new((s if what in ("NORMAL", "AO") else e).outputs[0], out.inputs["Surface"])
            if what in ("NORMAL", "AO"): continue
            for l in list(e.inputs[0].links): t.links.remove(l)
            q = s.inputs.get(what); v = 1.0 if q is None else q.default_value
            if q is not None and q.links: t.links.new(q.links[0].from_socket, e.inputs[0])
            else: e.inputs[0].default_value = (v, v, v, 1) if isinstance(v, float) else tuple(v)
        bpy.ops.object.bake(type=what if what in ("NORMAL", "AO") else "EMIT"); d = np.empty(SIZE * SIZE * 4, np.float32); im.pixels.foreach_get(d); got[what] = d.reshape(SIZE, SIZE, 4)[::-1, :, :3].copy(); bpy.data.images.remove(im)
        print("BAKED", what, got[what].mean((0, 1)), got[what].max(), flush=True)
    n = got["NORMAL"]; n[..., 1] = 1 - n[..., 1]; c = np.clip(got["Base Color"], 0, 1); c = np.where(c <= .0031308, 12.92 * c, 1.055 * np.maximum(c, 1e-6) ** (1 / 2.4) - .055)
    m = np.stack([got["Roughness"][..., 0], got["Metallic"][..., 0], got["AO"][..., 0]], -1)
    for k, x in (("D", c), ("N", n), ("M", m)): Image.fromarray((np.clip(x, 0, 1) * 255 + .5).astype(np.uint8), "RGB").save(os.path.join(TEX, "raw_%s.png" % k))
    Image.fromarray(got["cover"][..., 0] < .99).save(os.path.join(TEX, "raw_empty.png"))


if "nobake" not in ARGS: bake()
bpy.data.objects.remove(o)


# ------------------------------------------------------------------------------------------------ meshes
def level(name, points, faces, uv0, stone):
    o = L.new_object(name, points, faces); assert len(o.data.polygons) == len(faces), name
    o.data.polygons.foreach_set("use_smooth", ~stone); o.data.uv_layers.new(name="Skin", do_init=False).data.foreach_set("uv", uv0.astype(np.float32).ravel()); o.data.uv_layers["Skin"].active_render = True
    return o


def tree(ids):
    t = KDTree(len(ids))
    for k in ids: t.insert(REST[k], int(k))
    t.balance(); return t


TREES = [tree(np.unique(F[FM == q])) for q in range(len(MATS))]


def coarser(target):
    """Reduced mesh, every corner then moved to the nearest vertex of the same part of the finest one."""
    o = level("Work", REST, F, UV0, STONE)
    for m in MATS: o.data.materials.append(bpy.data.materials.get("Part" + m) or bpy.data.materials.new("Part" + m))
    o.data.polygons.foreach_set("material_index", FM.astype(np.int32)); L.reduce_to(o, target); me = o.data; p = L.coords(o)
    f = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", f); f = f.reshape(-1, 3); of = np.empty(len(f), np.int32); me.polygons.foreach_get("material_index", of)
    q = np.zeros(len(p), np.int32); q[f.ravel()] = np.repeat(of, 3); near = np.array([TREES[k].find(c)[1] for k, c in zip(q, p)]); uv = np.empty(len(f) * 6, np.float32); me.uv_layers[0].data.foreach_get("uv", uv); uv = uv.reshape(-1, 3, 2)
    f = near[f]; ok = (f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 2] != f[:, 0]); f, uv, of = f[ok], uv[ok], of[ok]; _, once = np.unique(np.sort(f, 1), axis=0, return_index=True); once.sort()
    far = np.linalg.norm(REST[near] - p, axis=1).max(); print("LEVEL", target, "->", len(once), "farthest snap %.3f m" % far, flush=True); bpy.data.objects.remove(o)
    return f[once], uv[once], of[once] == MATS.index("Stone")


hulls = []


def hull_of(points):
    o = L.hull("UCX_%s_%02d" % (NAME, len(hulls)), points, 20); o.name = "UCX_%s_%02d" % (NAME, len(hulls)); hulls.append(o)


# The body under the necks, then every neck in two pieces. Roots, earth and slabs are low enough to walk and shoot over.
skin = np.unique(F[FM == MATS.index("Skin")]); P = REST[skin]; hull_of(P[(np.hypot(P[:, 0], P[:, 1]) < 3.0) & (P[:, 2] < 2.4)]); info = dict(levels=[], heights=[])
axes = [c @ TURN.T for c in base["axis_c"]]; far = np.stack([np.linalg.norm(P[:, None] - c[None], axis=2).min(1) for c in axes], 1); mine = far.argmin(1); along = np.stack([np.linalg.norm(P[:, None] - c[None], axis=2).argmin(1) for c in axes], 1)
for i in range(3):
    full = int(np.abs(base["axis_s"][i] - 1).argmin()); k = (mine == i) & (P[:, 2] > 0.7) & (far[:, i] < 2.8)
    hull_of(P[k & (along[:, i] < full * .72)]); hull_of(P[k & (along[:, i] > full * .64)])
for k, target in enumerate(TRIS):
    f, uv, stone = (F, UV0, STONE) if target is None else coarser(target); ids = np.unique(f); m = np.full(N, -1); m[ids] = np.arange(len(ids)); end = "" if k == 0 else "_LOD%d" % k
    for name, shape in ((NAME, REST), (NAME + "_Husk", ASLEEP)):
        o = level(name + end, shape[ids], m[f], uv, stone); L.vertex_uv(o, "Place", np.stack([column[ids], np.ones(len(ids))], 1)); o.data.materials.append(bpy.data.materials.get("Well") or bpy.data.materials.new("Well"))
        L.export_fbx(os.path.join(FBX, name + end + ".fbx"), [o] + (hulls if k == 0 and name == NAME else [])); bpy.data.objects.remove(o)
    info["levels"].append(len(f))
loam = REST[np.unique(F[FM == MATS.index("Loam")])]
json.dump(dict(info, hulls=len(hulls), pixels_a_metre=round(pixels), mouths=MOUTHS, loam=[loam.min(0).tolist(), loam.max(0).tolist()]), open(os.path.join(OUT, "mesh.json"), "w"), indent=1)
print("WELL_DONE", info["levels"], "hulls", len(hulls), "mouths", MOUTHS, "loam", loam.min(0), loam.max(0), "size", REST.min(0), REST.max(0), flush=True)
