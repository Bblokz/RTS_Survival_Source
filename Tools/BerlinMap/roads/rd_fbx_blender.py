"""Blender 5 (headless): plan_<TAG>/meshes/*.npz -> fbx/*.fbx. Verts in UE cm (left-handed); Blender gets (x, -y, z)/100.
    Blender5.0.exe -b --factory-startup --python rd_fbx_blender.py -- <plan dir> [name filter]
Material slots: 0 MI_BerlinRoad_<key> (road surface, slab tops), 1 MI_BerlinRoad_Parts (kerbs, rails, rubble).
npz material 2 = kerb stones: welded per stone, then exported in slot 1."""
import os
import sys

import bmesh
import bpy
import numpy as np

argv = sys.argv[sys.argv.index("--") + 1:]
PLAN = argv[0]
FILT = argv[1] if len(argv) > 1 else ""
SRC = os.path.join(PLAN, "meshes")
DST = os.path.join(PLAN, "fbx")
os.makedirs(DST, exist_ok=True)


def mat(name):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    return m


def build(name, path):
    z = np.load(path)
    v = z["v"].astype(np.float64)
    v = np.stack([v[:, 0], -v[:, 1], v[:, 2]], 1) / 100.0
    f = z["f"]
    uv = z["uv"]
    mi = z["m"]
    me = bpy.data.meshes.new(name)
    me.vertices.add(len(v))
    me.vertices.foreach_set("co", v.ravel())
    me.loops.add(len(f) * 3)
    me.polygons.add(len(f))
    me.loops.foreach_set("vertex_index", f[:, ::-1].ravel())          # mirrored Y flips the winding back
    me.polygons.foreach_set("loop_start", np.arange(0, len(f) * 3, 3))
    me.polygons.foreach_set("loop_total", np.full(len(f), 3))
    me.polygons.foreach_set("material_index", mi)
    lay = me.uv_layers.new(name="UVMap")
    luv = uv[f[:, ::-1].ravel()]
    lay.data.foreach_set("uv", np.stack([luv[:, 0], 1.0 - luv[:, 1]], 1).ravel())
    if "c" in z.files:                       # rd_edge.py: red = distance to the road edge
        col = np.ones((len(f) * 3, 4), np.float32)
        col[:, 0] = z["c"][f[:, ::-1].ravel()]
        me.color_attributes.new(name="Edge", type="FLOAT_COLOR", domain="CORNER").data.foreach_set("color", col.ravel())
    me.update(calc_edges=True)
    me.validate()
    if "slots" in z.files:
        slots = [str(s) for s in z["slots"]]
    else:
        parts = name.split("_")
        slots = ["MI_BerlinRoad_%s_%s" % (parts[2], parts[3]), "MI_BerlinRoad_Parts"]
    for s in slots:
        me.materials.append(mat(s))
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    # mat 2 = kerb stones (rd_plan MeshBuf.kerb): weld each stone's per-face corners into one closed solid so the
    # island pass below gives outward normals; loop UVs keep their seams. Then they use the Parts slot.
    kf = [q for q in bm.faces if q.material_index == 2]
    if kf:
        bmesh.ops.remove_doubles(bm, verts=list({v for q in kf for v in q.verts}), dist=0.0005)
        for q in bm.faces:
            if q.material_index == 2:
                q.material_index = 1
        bm.faces.ensure_lookup_table()
    for q in bm.faces:                       # npz 3, 4 -> slots 2, 3 (kerb index 2 folded away)
        if q.material_index >= 3:
            q.material_index -= 1
    seen = set()
    for face in bm.faces:
        if face.index in seen:
            continue
        isl, stack = [], [face]
        seen.add(face.index)
        while stack:
            q = stack.pop()
            isl.append(q)
            for e in q.edges:
                for g in e.link_faces:
                    if g.index not in seen:
                        seen.add(g.index)
                        stack.append(g)
        bmesh.ops.recalc_face_normals(bm, faces=isl)
        openi = any(not e.is_manifold for q in isl for e in q.edges)
        if openi and sum(q.calc_area() * q.normal.z for q in isl) < 0:
            bmesh.ops.reverse_faces(bm, faces=isl)
    bm.to_mesh(me)
    bm.free()
    me.shade_smooth()
    me.set_sharp_from_angle(angle=0.6)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


bpy.ops.wm.read_factory_settings(use_empty=True)
count = 0
for fn in sorted(os.listdir(SRC)):
    if not fn.endswith(".npz") or FILT not in fn:
        continue
    name = fn[:-4]
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    ob = build(name, os.path.join(SRC, fn))
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=os.path.join(DST, name + ".fbx"), use_selection=True, apply_unit_scale=True,
                             mesh_smooth_type="FACE", colors_type="LINEAR", add_leaf_bones=False, bake_anim=False,
                             axis_forward="-Z", axis_up="Y")
    count += 1
print("FBX_DONE", count)
