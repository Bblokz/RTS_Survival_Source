"""Loads every spine mesh in a process of its own and compares it with mesh_table.json and the reports of Blender: box, hulls, LODs, colours, material, textures."""
import json

import unreal

SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisDeathSpines/Work/%s.json"
TABLE = json.load(open("D:/UE5Projects/RTS_Survival/Saved/Paris/death2/models/mesh_table.json"))
sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
mel = unreal.MaterialEditingLibrary
bad = 0
for name, row in sorted(TABLE.items()):
    mesh, r, notes = unreal.load_asset(row["path"]), json.load(open(SRC % name)), []
    if not mesh:
        print("SP_FAIL %s does not load" % name)
        bad += 1
        continue
    box, up, down = mesh.get_bounding_box(), mesh.get_editor_property("positive_bounds_extension"), mesh.get_editor_property("negative_bounds_extension")
    lo = [box.min.x + down.x, box.min.y + down.y, box.min.z + down.z]                 # the raw box again, without the room for the poses
    hi = [box.max.x - up.x, box.max.y - up.y, box.max.z - up.z]
    want_lo, want_hi = [r["min_cm"][0], -r["max_cm"][1], r["min_cm"][2]], [r["max_cm"][0], -r["min_cm"][1], r["max_cm"][2]]
    if max(abs(a - b) for a, b in zip(lo + hi, want_lo + want_hi)) > 2:
        notes.append("box %s %s, Blender %s %s" % ([round(v) for v in lo], [round(v) for v in hi], [round(v) for v in want_lo], [round(v) for v in want_hi]))
    if sms.get_convex_collision_count(mesh) != len(r["hulls"]):
        notes.append("hulls %d" % sms.get_convex_collision_count(mesh))
    if not sms.has_vertex_colors(mesh) or sms.get_nanite_settings(mesh).enabled:
        notes.append("colours or Nanite")
    tris = [mesh.get_num_triangles(n) for n in range(sms.get_lod_count(mesh))]
    if tris != row["triangles_per_lod"]:
        notes.append("LODs %s" % tris)
    material = mesh.get_material(0)
    if not material or not material.get_name().startswith("MI_PD_"):
        notes.append("material %s" % material)
    else:
        for key in ("NormalMap", "MaskMap") + (("PoseMap",) if row["frames"] > 1 else ()):
            texture = mel.get_material_instance_texture_parameter_value(material, key)
            if not texture or name[6:].replace("Stump", "").replace("Stuck", "").split("_")[0] not in texture.get_name() and "Needle" not in name:
                notes.append("%s = %s" % (key, texture and texture.get_name()))
    bad += bool(notes)
    print("SP check %-22s %s %s" % (name, tris, "ok" if not notes else "BAD " + "; ".join(notes)))
print("SP_DONE bad=%d of %d" % (bad, len(TABLE)))
