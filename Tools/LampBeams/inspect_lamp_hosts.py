"""Reports the exported lamp host meshes (see ue_export_lamp_hosts.py): bounds, bones, the highest points (cupola) and,
for the searchlight, the lens section (centre, facing, radius, skinning bone). Blender5.0.exe -b --factory-startup -P <this>
"""
import json
from collections import defaultdict

import bpy
from mathutils import Vector

SOURCE = "D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/LampBeams/source/"
MESHES = ["SK_PantherD_Turret", "SM_PantherG_Turret", "SK_PantherII_Turret_SD", "SK_Sdkfz7Flak_SearchlightTurret"]
report = {}


def v(p):
    return [round(p.x, 2), round(p.y, 2), round(p.z, 2)]


for name in MESHES:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=SOURCE + name + ".fbx")
    arm = next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    entry = {"objects": [(o.name, o.type, v(o.location), [round(a, 3) for a in o.rotation_euler], v(o.scale))
                         for o in bpy.data.objects]}
    if arm:
        entry["bones"] = {b.name: {"head": v(arm.matrix_world @ b.head_local), "tail": v(arm.matrix_world @ b.tail_local)}
                          for b in arm.data.bones}
    pts = []
    for o in meshes:
        dg = o.evaluated_get(bpy.context.evaluated_depsgraph_get())
        m = dg.to_mesh()
        groups = {g.index: g.name for g in o.vertex_groups}
        world = [o.matrix_world @ vx.co for vx in m.vertices]
        pts += world
        lo = Vector((min(p.x for p in world), min(p.y for p in world), min(p.z for p in world)))
        hi = Vector((max(p.x for p in world), max(p.y for p in world), max(p.z for p in world)))
        entry.setdefault("mesh_bounds", []).append((o.name, v(lo), v(hi), len(world)))
        mats = [s.material.name if s.material else "-" for s in o.material_slots]
        entry.setdefault("materials", []).append(mats)
        per_mat = defaultdict(list)
        for poly in m.polygons:
            per_mat[poly.material_index].append(poly)
        for index, polys in per_mat.items():
            mat_name = mats[index] if index < len(mats) else "?"
            if "Lens" not in mat_name:
                continue
            verts = sorted({i for p in polys for i in p.vertices})
            centre = sum((world[i] for i in verts), Vector()) / len(verts)
            normal = sum((o.matrix_world.to_3x3() @ p.normal * p.area for p in polys), Vector()).normalized()
            radius = max((world[i] - centre).length for i in verts)
            weights = defaultdict(float)
            for i in verts:
                for g in m.vertices[i].groups:
                    weights[groups.get(g.group, "?")] += g.weight
            entry["lens"] = {"material": mat_name, "centre": v(centre), "normal": v(normal), "radius": round(radius, 3),
                             "verts": len(verts), "bones": dict(sorted(weights.items(), key=lambda kv: -kv[1])[:4])}
        dg.to_mesh_clear()
    top = sorted(pts, key=lambda p: -p.z)[:40]
    entry["top_points"] = [v(p) for p in top[:12]]
    report[name] = entry

open("D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/LampBeams/source/inspect.json", "w").write(json.dumps(report, indent=1))
print("INSPECT done")
