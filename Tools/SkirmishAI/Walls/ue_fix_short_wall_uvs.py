"""Closes the texture break across the cut of the short Soviet wall straights (SM_RustedRefinery_WalkableWallHalf /
_Quarter), in place on their LOD 0.

Why: ue_build_short_walls.py keeps the straight's front section (Y > cut) and its rear section moved +S along Y. The rear
section kept its own UVs, so at the cut it shows the texture of a spot S further back on the straight: a hard break.
The body is unwrapped into many islands (no single projection), so each rear UV island is moved by its own jump:
pair the rear island's corners on the cut plane with the front corners at the same place facing the same way, and
translate the island by the median of front UV - rear UV. Islands that do not reach the cut stay as they are.

Run headless: UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -nullrhi
Pass -- dry (in RTS_SHORT_WALL_UV_DRY=1) to only measure. Safe to rerun: a seam that already matches moves nothing.
Sockets and simple collision are read before and checked after the write. Writes Saved/SkirmishAI/Walls/short_wall_uvs.json.
"""
import json
import os
import statistics

import unreal

GS = unreal
FOLDER = "/Game/RTS_Survival/Meshes/RustedRefinery/"
SAVED = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
OUT_JSON = os.path.join(SAVED, "SkirmishAI", "Walls", "short_wall_uvs.json")
FBX_DIR = os.path.join(SAVED, "SkirmishAI", "Walls", "fbx")
DRY = os.environ.get("RTS_SHORT_WALL_UV_DRY", "") == "1"

# Seam planes in the short piece's own frame (front plane of each cut pair, see short_walls.json).
PIECES = {
    "SM_RustedRefinery_WalkableWallHalf": {"shell": -297.55, "dressing": -297.55},
    "SM_RustedRefinery_WalkableWallQuarter": {"shell": -149.816, "dressing": -221.25},
}
WELD = 0.01
ON_PLANE = 0.05
SAME_SPOT = 0.1
SAME_UV = 1e-5
# Low on purpose: the quarter's panel closes as a V, its two ramps meet at about 65-75 degrees.
MIN_NORMAL_DOT = 0.2
ALREADY_CLOSED = 1e-4
MAX_MATERIAL_ID = 4


def log(*args):
    unreal.log("RTS_SHORT_WALL_UV " + " ".join(str(a) for a in args))


def copy_lod0(asset):
    mesh = unreal.new_object(unreal.DynamicMesh)
    mesh, outcome = GS.GeometryScript_AssetUtils.copy_mesh_from_static_mesh_v2(
        asset, mesh, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD(), True)
    if outcome != unreal.GeometryScriptOutcomePins.SUCCESS:
        raise RuntimeError("copy failed " + asset.get_name())
    return mesh


def read_triangles(mesh):
    """Per triangle: vertex ids, positions, UVs (set 0), material id."""
    _, tlist, _ = GS.GeometryScript_MeshQueries.get_all_triangle_indices(mesh, True)
    tris = [(t.x, t.y, t.z) for t in GS.GeometryScript_List.convert_triangle_list_to_array(tlist)]
    _, plist, _ = GS.GeometryScript_MeshQueries.get_all_vertex_positions(mesh, True)
    points = [(p.x, p.y, p.z) for p in GS.GeometryScript_List.convert_vector_list_to_array(plist)]
    mats = [0] * len(tris)
    for material_id in range(MAX_MATERIAL_ID):
        selection = GS.GeometryScript_MeshSelection.select_mesh_elements_by_material_id(mesh, material_id)[-1]
        for tid in GS.GeometryScript_MeshSelection.convert_mesh_selection_to_index_array(mesh, selection)[1]:
            mats[tid] = material_id
    uvs = []
    for tid in range(len(tris)):
        result = GS.GeometryScript_MeshQueries.get_triangle_u_vs(mesh, 0, tid)
        uvs.append([(result[k].x, result[k].y) for k in range(3)])
    return tris, points, mats, uvs


def shell_flags(tris, points):
    """True per triangle of the shell: the position-welded component holding the recessed panel."""
    parent = list(range(len(points)))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    seen = {}
    for i, p in enumerate(points):
        key = (round(p[0] / WELD), round(p[1] / WELD), round(p[2] / WELD))
        if key in seen:
            parent[find(i)] = find(seen[key])
        else:
            seen[key] = i
    for a, b, c in tris:
        parent[find(b)] = find(a)
        parent[find(c)] = find(a)
    # The shell is the largest welded component (the quarter's panel has no flat part left to find it by).
    sizes = {}
    for t in tris:
        sizes[find(t[0])] = sizes.get(find(t[0]), 0) + 1
    root = max(sizes, key=sizes.get)
    return [find(t[0]) == root for t in tris]


def normal(points, tri):
    a, b, c = (points[v] for v in tri)
    e1 = [b[k] - a[k] for k in range(3)]
    e2 = [c[k] - a[k] for k in range(3)]
    n = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
    length = sum(x * x for x in n) ** 0.5
    return [x / length for x in n] if length > 0 else [0.0, 0.0, 0.0]


def rear_islands(rear, tris, uvs):
    """Rear triangles grouped into UV islands: neighbours over an edge whose two corners carry the same UVs."""
    parent = {t: t for t in rear}

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    edges = {}
    for t in rear:
        for k in range(3):
            a, b = tris[t][k], tris[t][(k + 1) % 3]
            key = (min(a, b), max(a, b))
            ua = uvs[t][k]
            ub = uvs[t][(k + 1) % 3]
            corner = {a: ua, b: ub}
            for other, other_corner in edges.get(key, []):
                if all(abs(corner[v][0] - other_corner[v][0]) < SAME_UV and abs(corner[v][1] - other_corner[v][1]) < SAME_UV for v in (a, b)):
                    parent[find(t)] = find(other)
            edges.setdefault(key, []).append((t, corner))
    groups = {}
    for t in rear:
        groups.setdefault(find(t), []).append(t)
    return list(groups.values())


def seam_jumps(island, front, tris, points, mats, uvs, normals, seam_of):
    """Front UV - rear UV for each of the island's corners on its cut plane, matched to a front corner at the same spot."""
    front_corners = {}
    for t in front:
        for k, v in enumerate(tris[t]):
            p = points[v]
            if abs(p[1] - seam_of[t]) < ON_PLANE:
                key = (round(p[0] / SAME_SPOT), round(p[2] / SAME_SPOT))
                front_corners.setdefault(key, []).append((t, k))
    jumps = []
    for t in island:
        for k, v in enumerate(tris[t]):
            p = points[v]
            if abs(p[1] - seam_of[t]) >= ON_PLANE:
                continue
            best = None
            for ft, fk in front_corners.get((round(p[0] / SAME_SPOT), round(p[2] / SAME_SPOT)), []):
                if mats[ft] != mats[t]:
                    continue
                dot = sum(normals[ft][i] * normals[t][i] for i in range(3))
                if dot >= MIN_NORMAL_DOT and (best is None or dot > best[0]):
                    best = (dot, ft, fk)
            if best:
                fu = uvs[best[1]][best[2]]
                ru = uvs[t][k]
                jumps.append((fu[0] - ru[0], fu[1] - ru[1]))
    return jumps


def translate(mesh, island, jump):
    ids = unreal.GeometryScript_List.convert_array_to_index_list(island, unreal.GeometryScriptIndexType.TRIANGLE)
    selection = GS.GeometryScript_MeshSelection.convert_index_list_to_mesh_selection(
        mesh, ids, unreal.GeometryScriptMeshSelectionType.TRIANGLES)
    if isinstance(selection, tuple):
        selection = selection[-1]
    GS.GeometryScript_UVs.translate_mesh_u_vs(mesh, 0, unreal.Vector2D(jump[0], jump[1]), selection)


def fix_mesh(mesh, planes):
    tris, points, mats, uvs = read_triangles(mesh)
    shell = shell_flags(tris, points)
    seam_of = [planes["shell"] if shell[t] else planes["dressing"] for t in range(len(tris))]
    centre_y = [sum(points[v][1] for v in tri) / 3.0 for tri in tris]
    rear = [t for t in range(len(tris)) if centre_y[t] < seam_of[t]]
    front = [t for t in range(len(tris)) if centre_y[t] >= seam_of[t]]
    normals = [normal(points, tri) for tri in tris]
    report = {"triangles": len(tris), "rear": len(rear), "islands": []}
    for island in rear_islands(rear, tris, uvs):
        jumps = seam_jumps(island, front, tris, points, mats, uvs, normals, seam_of)
        if not jumps:
            continue
        jump = (statistics.median(j[0] for j in jumps), statistics.median(j[1] for j in jumps))
        spread = max(max(abs(j[0] - jump[0]), abs(j[1] - jump[1])) for j in jumps)
        moved = abs(jump[0]) > ALREADY_CLOSED or abs(jump[1]) > ALREADY_CLOSED
        report["islands"].append({"triangles": len(island), "corners": len(jumps), "jump": jump, "spread": spread,
                                  "material": mats[island[0]], "shell": shell[island[0]], "moved": moved and not DRY})
        if moved and not DRY:
            translate(mesh, island, jump)
    return report


def sockets_of(asset):
    out = {}
    for socket in asset.get_sockets_by_tag(""):
        loc = socket.relative_location
        out[str(socket.socket_name)] = [round(loc.x, 3), round(loc.y, 3), round(loc.z, 3)]
    return out


def hull_count(asset):
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    return sub.get_convex_collision_count(asset)


def export_fbx(asset):
    task = unreal.AssetExportTask()
    task.object = asset
    task.filename = os.path.join(FBX_DIR, asset.get_name() + ".fbx")
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    task.exporter = unreal.StaticMeshExporterFBX()
    return unreal.Exporter.run_asset_export_task(task)


def run_piece(name, planes):
    asset = unreal.load_asset(FOLDER + name)
    sockets_before, hulls_before = sockets_of(asset), hull_count(asset)
    mesh = copy_lod0(asset)
    report = fix_mesh(mesh, planes)
    moved = sum(1 for i in report["islands"] if i["moved"])
    if moved:
        options = unreal.GeometryScriptCopyMeshToAssetOptions()
        options.set_editor_property("emit_transaction", False)
        _, outcome = GS.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(mesh, asset, options, unreal.GeometryScriptMeshWriteLOD(), True)
        report["written"] = str(outcome)
    report["check"] = fix_mesh(copy_lod0(asset), planes) if moved else None
    report["sockets_same"] = sockets_of(asset) == sockets_before
    report["hulls"] = [hulls_before, hull_count(asset)]
    if moved and report["sockets_same"] and report["hulls"][0] == report["hulls"][1]:
        report["saved"] = unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
        report["fbx"] = export_fbx(asset)
    log(name, "islands", len(report["islands"]), "moved", moved, "sockets_same", report["sockets_same"], "hulls", report["hulls"],
        "saved", report.get("saved"))
    return report


def main():
    report = {"dry": DRY, "pieces": {name: run_piece(name, planes) for name, planes in PIECES.items()}}
    with open(OUT_JSON, "w") as handle:
        json.dump(report, handle, indent=1)
    log("all done", OUT_JSON)


main()
