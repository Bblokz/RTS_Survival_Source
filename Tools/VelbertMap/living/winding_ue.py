"""Which way do the faces of our imported meshes look, as Unreal draws them? Every LOD, every one-sided section: signed volume per connected part, with the sign of the engine's
own cube as the measure. Two-sided materials (Cloth, Light) are left out. Pure Python: Unreal's has no numpy."""
import os

import unreal

MESHES = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Living/Meshes"
if os.environ.get("VEL_LIV_TRIAL"):
    MESHES = MESHES.replace("/Living/", "/Living_Work/")


def parts(mesh, lod, section):
    """[(volume, area, border edges, net normal, middle)] of the connected parts of one section."""
    verts, tris, *_rest = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, lod, section)
    points, index, where = [], [], {}
    for v in verts:                                                               # hard edges and UV seams split points: join them again
        p = (v.x, v.y, v.z)
        key = tuple(round(c, 1) for c in p)
        if key not in where:
            where[key] = len(points)
            points.append(p)
        index.append(where[key])
    parent = list(range(len(points)))

    def root(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i
    faces = [(index[tris[k]], index[tris[k + 1]], index[tris[k + 2]]) for k in range(0, len(tris), 3)]
    faces = [f for f in faces if len(set(f)) == 3]
    for a, b, c in faces:
        parent[root(b)] = root(a)
        parent[root(c)] = root(a)
    groups = {}
    for f in faces:
        groups.setdefault(root(f[0]), []).append(f)
    out = []
    for group in groups.values():
        used = {i for f in group for i in f}
        mid = [sum(points[i][k] for i in used) / len(used) for k in range(3)]
        volume, area, net, edges = 0.0, 0.0, [0.0, 0.0, 0.0], {}
        for f in group:
            a, b, c = ([points[i][k] - mid[k] for k in range(3)] for i in f)
            e, g = [b[k] - a[k] for k in range(3)], [c[k] - a[k] for k in range(3)]
            n = (e[1] * g[2] - e[2] * g[1], e[2] * g[0] - e[0] * g[2], e[0] * g[1] - e[1] * g[0])
            volume += sum(a[k] * n[k] for k in range(3)) / 6
            area += sum(x * x for x in n) ** 0.5 / 2
            net = [net[k] + n[k] / 2 for k in range(3)]
            for u, v in ((f[0], f[1]), (f[1], f[2]), (f[2], f[0])):
                edges[min(u, v), max(u, v)] = edges.get((min(u, v), max(u, v)), 0) + 1
        out.append((volume, area, sum(1 for n in edges.values() if n % 2), [x / max(area, 1e-6) for x in net], [round(x) for x in mid]))
    return out


def check():
    cube = parts(unreal.load_asset("/Engine/BasicShapes/Cube"), 0, 0)
    sign = 1.0 if cube[0][0] > 0 else -1.0
    report = {"cube": [round(v[0]) for v in cube], "meshes": 0, "parts": 0, "wrong": [], "open_sheets": []}
    for path in unreal.EditorAssetLibrary.list_assets(MESHES, False):
        mesh = unreal.load_asset(path)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        report["meshes"] += 1
        slots = mesh.get_editor_property("static_materials")
        for lod in range(mesh.get_num_lods()):
            for section in range(mesh.get_num_sections(lod)):
                material = slots[section].get_editor_property("material_interface").get_name() if section < len(slots) else "?"
                if material.endswith(("_Cloth", "_Light")):
                    continue
                for volume, area, border, net, mid in parts(mesh, lod, section):
                    report["parts"] += 1
                    facing = max(abs(x) for x in net)
                    row = (mesh.get_name(), lod, material, "volume %d" % (volume * sign), "area %d" % area, "border %d" % border, "faces (%.2f %.2f %.2f)" % tuple(sign * x for x in net), mid)
                    if facing < 0.5 and volume * sign < -1.0:
                        report["wrong"].append(row)
                    elif facing >= 0.5 and lod == 0 and area > 100:                 # a bowl, a dish, an inside: a person looks at the list
                        report["open_sheets"].append(row)
    return report
