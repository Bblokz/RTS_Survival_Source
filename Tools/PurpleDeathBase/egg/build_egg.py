"""Egg B ("something stirs inside") as a game mesh and its two animation textures.
    blender.exe --background --python build_egg.py     ->  Saved/PurpleFaction/base/egg/{SM_PD_Egg.fbx, *.npy, manifest.json}, then python write_textures.py
The shapes come from the sketch's B.npz (bake.py there), one row of the texture per frame. Unreal's axes: Y turned round, centimetres.
    UV0.x = column of the vertex     vertex colour = square root of the colour (8 bits are too coarse for the dark skin)
"""
import json, os, sys
import bpy, numpy as np
sys.path.insert(0, r"D:\Blender\BlenderProjects\BlenderTanks\CustomMapItems\Environment\ParisOrganisms")
import organism_lib as L
R = r"D:\UE5Projects\RTS_Survival\Saved\PurpleFaction"
OUT = os.path.join(R, "base", "egg"); os.makedirs(OUT, exist_ok=True)
Z = np.load(os.path.join(R, r"concepts\buildings\09_eggs\B.npz"))
UE = np.array((1, -1, 1), np.float32)
rest, pos, nor = Z["rest"], Z["positions"], Z["normals"]; rows, n = pos.shape[:2]
manifest = dict(rows=rows, vertices=n, clips={str(k): [int(v) for v in r] for k, r in zip(Z["clip_names"], Z["clip_ranges"])}, cups={})


def cup(name):
    """Movement of a cup of the Heart: every vertex of its old egg carries the same numbers in UV1 to UV7."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=os.path.join(R, r"base\heart\fbx\SM_PD_HeartEgg_%s.fbx" % name))
    m = next(o for o in bpy.data.objects if o.type == "MESH").data; v = []
    for i in range(1, 8):
        a = np.empty(len(m.loops) * 2, np.float32); m.uv_layers["Beat%d" % i].data.foreach_get("uv", a); a = a.reshape(-1, 2)
        assert np.ptp(a, 0).max() < 1e-4, (name, i, np.ptp(a, 0)); v += [float(a[0, 0]), float(1 - a[0, 1])]
    c = np.empty(len(m.loops) * 4, np.float32); m.color_attributes[0].data.foreach_get("color", c); c = c.reshape(-1, 4).mean(0)
    return dict(Fore=v[0:3], Main=v[3:6], Wave=v[6:9] + [v[9]], Sag=v[10:13], Blood=[float(x) for x in c[:3]])


for k in "ABC": manifest["cups"][k] = cup(k)
offset = np.concatenate([(pos - rest) * UE * 100, Z["ripe"].astype(np.float32)[..., None]], 2)
np.save(os.path.join(OUT, "offset.npy"), offset.astype(np.float32))
np.save(os.path.join(OUT, "normal.npy"), np.concatenate([nor * UE, np.ones((rows, n, 1))], 2).astype(np.float32))

bpy.ops.wm.read_factory_settings(use_empty=True)
me = bpy.data.meshes.new("SM_PD_Egg"); me.from_pydata(rest.tolist(), [], Z["faces"].tolist()); me.update()
o = bpy.data.objects.new("SM_PD_Egg", me); bpy.context.collection.objects.link(o)
me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), bool)); me.use_auto_smooth, me.auto_smooth_angle = True, np.pi
me.normals_split_custom_set_from_vertices(nor[manifest["clips"]["idle"][0]].tolist())
L.vertex_uv(o, "Column", np.stack([(np.arange(n) + 0.5) / n, np.full(n, 0.5)], 1))
L.point_colour(o, "Colour", np.c_[np.sqrt(np.clip(Z["colour"], 0, 1)), np.ones(n)])
me.materials.append(bpy.data.materials.new("Egg")); L.export_fbx(os.path.join(OUT, "SM_PD_Egg.fbx"), [o])
full = pos * UE * 100
manifest.update(triangles=len(me.polygons), rest=[(rest * UE * 100).min(0).tolist(), (rest * UE * 100).max(0).tolist()], reach=[full.min((0, 1)).tolist(), full.max((0, 1)).tolist()])
json.dump((rest * UE * 100).round(4).tolist(), open(os.path.join(OUT, "check.json"), "w"))
json.dump(manifest, open(os.path.join(OUT, "manifest.json"), "w"), indent=1); print("EGG_DONE", json.dumps(manifest))
