"""Loads the meshes of the glass test in a process of their own, measures the vertices Unreal really has, and writes models/mesh_table.json."""
import json
import math

import unreal

SRC = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/glass_test/models/"
ROOT = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/Glass"
SLOTS = {"Crawler": ["Flesh", "Glass", "Bone"], "CrawlerToday": ["Flesh", "Bone"], "Ram": ["Flesh", "Plate", "Bone", "Wound"], "Growth": ["Flesh"]}
sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
mel = unreal.MaterialEditingLibrary
table, bad = {}, []
r1 = lambda v: [round(float(a), 2) for a in v]


def box(points):
    return [min(p[k] for p in points) for k in range(3)], [max(p[k] for p in points) for k in range(3)]


def close(a, b, by):
    return max(abs(x - y) for x, y in zip(a, b)) <= by


for name, want in SLOTS.items():
    path = "%s/Meshes/SM_PDG_%s" % (ROOT, name)
    mesh, blender, notes = unreal.load_asset(path), json.load(open(SRC + "Work/SM_PDG_%s.json" % name)), []
    if not mesh:
        bad.append(name + " does not load")
        continue
    slots = [str(m.material_slot_name) for m in mesh.static_materials]
    if slots != want:
        notes.append("slots %s" % slots)
    sections, whole, glass = {}, [], None
    for index, slot in enumerate(slots):
        points, triangles, normals, uvs, _tangents = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, index)
        points, normals = [(p.x, p.y, p.z) for p in points], [(n.x, n.y, n.z) for n in normals]
        lo, hi = box(points)
        b = blender["parts"][slot]
        blo, bhi = [b["min_cm"][0], -b["max_cm"][1], b["min_cm"][2]], [b["max_cm"][0], -b["min_cm"][1], b["max_cm"][2]]      # Unreal's Y is Blender's -Y
        if not close(lo + hi, blo + bhi, .5):
            notes.append("%s box %s %s, Blender %s %s" % (slot, r1(lo), r1(hi), blo, bhi))
        if len(triangles) // 3 != b["triangles"]:
            notes.append("%s has %d triangles, Blender %d" % (slot, len(triangles) // 3, b["triangles"]))
        out = 0                                                                   # faces and stored normals must agree (Unreal winds the other way round)
        for t in range(0, len(triangles), 3):
            i, j, k = triangles[t:t + 3]
            a, c, d = points[i], points[j], points[k]
            e, f = [c[q] - a[q] for q in range(3)], [d[q] - a[q] for q in range(3)]
            n = [e[2] * f[1] - e[1] * f[2], e[0] * f[2] - e[2] * f[0], e[1] * f[0] - e[0] * f[1]]
            out += sum(n[q] * (normals[i][q] + normals[j][q] + normals[k][q]) for q in range(3)) > 0
        share = out / max(len(triangles) // 3, 1)
        if share < .97:
            notes.append("%s: only %.2f of the faces agree with their normals" % (slot, share))
        material = mesh.get_material(index)
        row = dict(triangles=len(triangles) // 3, min_cm=r1(lo), max_cm=r1(hi), material=material.get_path_name() if material else None, normals_agree=round(share, 3),
                   uv0=[round(min(min(u.x, u.y) for u in uvs), 3), round(max(max(u.x, u.y) for u in uvs), 3)])
        if slot in ("Flesh", "Bone", "Wound"):
            if not material or material.get_name() != "MI_PDG_%s_%s" % (name, slot):
                notes.append("%s wears %s" % (slot, material))
            else:
                row["parent"] = material.get_editor_property("parent").get_name()
                for key, kind in (("NormalMap", "N"), ("MaskMap", "M")):
                    texture = mel.get_material_instance_texture_parameter_value(material, key)
                    row[key] = texture.get_path_name() if texture else None
                    size = [texture.blueprint_get_size_x(), texture.blueprint_get_size_y()] if texture else []
                    if not texture or texture.get_name() != "T_PDG_%s_%s" % (name, kind) or size != [blender["texture"]] * 2:
                        notes.append("%s %s = %s %s" % (slot, key, texture, size))
        sections[slot] = row
        whole += points
        if slot == "Glass":
            glass = points, triangles, normals
    lo, hi = box(whole)
    raw = mesh.get_bounding_box()
    if not close([raw.min.x, raw.min.y, raw.min.z, raw.max.x, raw.max.y, raw.max.z], lo + hi, .5):
        notes.append("mesh bounds differ from its vertices")
    floor = -3.0 if name == "Growth" else 0.0
    if abs(lo[2] - floor) > .3:
        notes.append("stands at z %.2f" % lo[2])
    if sms.get_num_uv_channels(mesh, 0) != 3 or not sms.has_vertex_colors(mesh) or sms.get_nanite_settings(mesh).enabled:
        notes.append("uv channels %d, colours %s" % (sms.get_num_uv_channels(mesh, 0), sms.has_vertex_colors(mesh)))
    entry = dict(path=path, triangles=mesh.get_num_triangles(0), slots=slots, min_cm=r1(lo), max_cm=r1(hi), sections=sections, uv=blender["uv"], texture=blender["texture"])
    if glass:
        points, triangles, normals = glass
        glo, ghi = box(points)
        centre = [(a + b) / 2 for a, b in zip(glo, ghi)]
        head = blender["head"]
        expected = [head["centre_cm"][0], -head["centre_cm"][1], head["centre_cm"][2]]
        half = head["radii_cm"]
        size = [math.sqrt(sum(((p[k] - expected[k]) / half[k]) ** 2 for k in range(3))) for p in points]
        depth, flat, worst = [], 0, 0.0                                                       # the flat panes: distance of their plane, and one normal for all three corners
        for t in range(0, len(triangles), 3):
            i, j, k = triangles[t:t + 3]
            a, c, d = points[i], points[j], points[k]
            e, f = [c[q] - a[q] for q in range(3)], [d[q] - a[q] for q in range(3)]
            n = [e[2] * f[1] - e[1] * f[2], e[0] * f[2] - e[2] * f[0], e[1] * f[0] - e[0] * f[1]]
            long = math.sqrt(sum(v * v for v in n))
            if long / 2 > 300:
                n = [v / long for v in n]
                depth.append(sum(n[q] * (a[q] - expected[q]) for q in range(3)))
                turn = 0.0
                for v in (i, j, k):                                               # Unreal stores normals in 8 bits, so their length is not exactly 1
                    size_n = math.sqrt(sum(q * q for q in normals[v]))
                    turn = max(turn, math.degrees(math.acos(min(1.0, sum(n[q] * normals[v][q] for q in range(3)) / size_n))))
                worst = max(worst, turn)
                flat += turn < 1.0
        if not close(centre, expected, .3):
            notes.append("glass centre %s, expected %s" % (r1(centre), r1(expected)))
        if not .93 < max(size) <= 1.001 or len(depth) != 20 or flat != 20:
            notes.append("glass reaches %.3f of the ellipsoid, panes %d, flat %d" % (max(size), len(depth), flat))
        print("PDG glass: %d panes, %d flat, corner normals at most %.2f degrees off the pane" % (len(depth), flat, worst))
        entry.update(HeadCentre=r1(expected), HeadRadii=r1(half),
                     HeadNotes="HeadRadii are the half axes of the ellipsoid through the 12 sharp corners of the icosahedron; the rounded glass reaches %.3f of it, its flat panes lie at %.1f to %.1f cm "
                               "from the centre." % (max(size), min(depth), max(depth)), GlassMeasuredCentre=r1(centre), GlassMeasuredHalfSize=r1([(b - a) / 2 for a, b in zip(glo, ghi)]))
    table["SM_PDG_" + name] = entry
    bad += [name + ": " + n for n in notes]
    print("PDG check %s tris %d slots %s box %s %s %s" % (name, entry["triangles"], slots, r1(lo), r1(hi), "ok" if not notes else "BAD"))
    if name == "Ram":                                                             # the drill tip must point to +X
        tip = max((s for s in sections), key=lambda s: sections[s]["max_cm"][0])
        print("PDG ram front is", tip, sections[tip]["max_cm"], "rear", min(sections, key=lambda s: sections[s]["min_cm"][0]))
        if tip != "Bone":
            bad.append("Ram: front is " + tip)
json.dump(table, open(SRC + "mesh_table.json", "w"), indent=1)
print("PDG_DONE bad=%d %s" % (len(bad), bad))
