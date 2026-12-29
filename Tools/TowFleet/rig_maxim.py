"""UE 5.5 Python commandlet. Rig the existing Maxim mesh in place.

The two wheel names and their fitted packed-space centres come from the carriage
JSON. Use new names if the requested names already belong to other bones.
The mesh and its existing Skeleton are saved after the readback checks pass.
"""

from collections import Counter, defaultdict
from dataclasses import dataclass
import json
import math
from pathlib import Path


HERE = Path(__file__).resolve().parent
MESH_NAME = "sk_TW_Maxim"
PARENT = "37mmFlak"


def connected_parts(points, triangles):
    """Find triangle islands, joining coincident vertices across source seams."""
    roots = list(range(len(points)))

    def root(index):
        while roots[index] != index:
            roots[index] = roots[roots[index]]
            index = roots[index]
        return index

    for a, b, c in triangles.values():
        roots[root(b)] = root(a)
        roots[root(c)] = root(a)

    coincident = {}
    for index, point in enumerate(points):
        key = tuple(round(value, 2) for value in point)
        roots[root(index)] = root(coincident.setdefault(key, index))

    parts = defaultdict(list)
    for index in {vertex for triangle in triangles.values() for vertex in triangle}:
        parts[root(index)].append(index)
    return list(parts.values())


def wheel_part(points, part, centre, radius):
    """Classify a whole island by radial coverage and its station on the axle."""
    cx, cy, cz = centre
    offsets = [(points[i][0] - cx, points[i][1] - cy, points[i][2] - cz) for i in part]
    reach = [math.hypot(dx, dz) / radius for dx, _, dz in offsets]
    outer = max(reach)
    axial = max(abs(dy) for _, dy, _ in offsets) / radius
    sectors = {
        int((math.atan2(dz, dx) + math.pi) * 12 / math.tau) % 12
        for (dx, _, dz), radial in zip(offsets, reach)
        if radial >= 0.65 * outer
    }
    if len(sectors) < 6:
        return None
    if 0.68 <= outer <= 1.10 and axial <= 0.25:
        return "rim or spokes"
    if 0.23 <= outer <= 0.39 and axial <= 0.39:
        return "hub"
    return None


def wheel_vertices(points, triangles, centres, radius):
    parts = connected_parts(points, triangles)
    selected = {}
    for name, centre in centres.items():
        matching = [(part, wheel_part(points, part, centre, radius)) for part in parts]
        indices = {index for part, kind in matching if kind for index in part}
        require(indices and any(kind == "rim or spokes" for _, kind in matching),
                f"Missing connected wheel rim at {name}")
        require(not indices.intersection(selected), "Wheel selections overlap")
        selected.update(dict.fromkeys(indices, name))
    return selected


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def xyz(vector):
    return vector.x, vector.y, vector.z


def transform_values(transform):
    q = transform.rotation
    return xyz(transform.translation), (q.x, q.y, q.z, q.w), xyz(transform.scale3d)


def read_mesh(asset, lod, lod_type):
    mesh = unreal.DynamicMesh()
    options = unreal.GeometryScriptCopyMeshFromAssetOptions()
    options.apply_build_settings = False
    options.request_tangents = True
    request = unreal.GeometryScriptMeshReadLOD()
    request.lod_type = lod_type
    request.lod_index = lod
    _, outcome = assets.copy_mesh_from_skeletal_mesh(asset, mesh, options, request)
    require(outcome == unreal.GeometryScriptOutcomePins.SUCCESS, f"Could not read LOD {lod}")
    unreal.GeometryScript_MeshRepair.compact_mesh(mesh)
    return mesh


def read_geometry(mesh):
    points = [xyz(queries.get_vertex_position(mesh, i)[0])
              for i in range(queries.get_num_vertex_i_ds(mesh))]
    triangles = {i: xyz(queries.get_triangle_indices(mesh, i)[0])
                 for i in range(queries.get_num_triangle_i_ds(mesh))}
    return points, triangles


def vertex_weights(mesh, count, profile):
    result = []
    for index in range(count):
        _, weights, _ = bone_weights.get_vertex_bone_weights(mesh, index, profile)
        # UE 5.5 puts empty rows in front of the real ones. A vertex without any weight hangs on the root when the mesh is built.
        used = tuple(sorted((weight.bone_index, weight.weight) for weight in weights if weight.weight > 0))
        result.append(used or ((0, 1.0),))
    return result


def section_signature(mesh, points, triangles):
    """Compare oriented triangle corners by section, independent of vertex IDs."""
    signature = Counter()
    uv_count = queries.get_num_uv_sets(mesh)
    for index, triangle in triangles.items():
        section, valid = unreal.GeometryScript_Materials.get_triangle_material_id(mesh, index)
        require(valid, f"No material ID for triangle {index}")
        *normals, valid = queries.get_triangle_normals(mesh, index)
        normals = normals[-3:]
        require(valid, f"No normals for triangle {index}")
        channels = []
        for channel in range(uv_count):
            *uv, valid = queries.get_triangle_u_vs(mesh, channel, index)
            uv = uv[-3:]
            require(valid, f"No UV channel {channel} for triangle {index}")
            channels.append(uv)
        corners = [
            (points[vertex], xyz(normals[corner]),
             tuple((channel[corner].x, channel[corner].y) for channel in channels))
            for corner, vertex in enumerate(triangle)
        ]
        oriented = tuple(corners)
        signature[section, min(oriented, oriented[1:] + oriented[:1],
                               oriented[2:] + oriented[:2])] += 1
    return signature


def section_slots(editor, asset, lod):
    return tuple(editor.get_lod_material_slot(asset, lod, section)
                 for section in range(editor.get_num_sections(asset, lod)))


def rig_snapshot(modifier):
    names = [str(name) for name in modifier.get_all_bone_names()]
    return [(name, str(modifier.get_parent_name(name)),
             transform_values(modifier.get_bone_transform(name))) for name in names]


def skeleton_snapshot(skeleton):
    staging = unreal.DynamicMesh()
    bone_weights.copy_bones_from_skeleton(skeleton, staging)
    _, rows = bone_weights.get_all_bones_info(staging)
    return [(str(row.name), row.parent_index, transform_values(row.local_transform)) for row in rows]


def verify_wheel_bones(modifier, skeleton_rows, centres):
    for name, centre in centres.items():
        require(str(modifier.get_parent_name(name)) == PARENT, f"{name} has the wrong mesh parent")
        actual = xyz(modifier.get_bone_transform(name, True).translation)
        require(math.dist(actual, centre) < 0.00001, f"{name} has the wrong reference pivot")
        require(any(row[0] == name and row[1] >= 0 and skeleton_rows[row[1]][0] == PARENT
                    for row in skeleton_rows), f"Assigned Skeleton is missing {name} under {PARENT}")


def add_wheel_bones(asset, modifier, skeleton, centres, before, skeleton_before):
    # Stay on SkeletonModifier's compatible, append-only SimpleMerge path.
    # In 5.5 this calls USkeleton::MergeAllBonesToBoneTree on the assigned asset.
    parents = {name: parent_name for name, parent_name, _ in before}
    parents.update(dict.fromkeys(centres, PARENT))
    shared = {name: ("None" if index == -1 else skeleton_before[index][0])
              for name, index, _ in skeleton_before}
    require(PARENT in shared and all(shared[name] == parents[name]
                                    for name in shared.keys() & parents.keys()),
            "Assigned Skeleton has a different parent chain")
    parent = modifier.get_bone_transform(PARENT, True)
    for bone, centre in centres.items():
        local = unreal.Transform(location=parent.inverse_transform_location(unreal.Vector(*centre)))
        require(modifier.add_bone(bone, PARENT, local), f"Could not append {bone}")
    require(modifier.commit_skeleton_to_skeletal_mesh(), "SkeletonModifier commit failed")

    current = unreal.SkeletonModifier()
    require(current.set_skeletal_mesh(asset), "Could not read back the mesh reference skeleton")
    after = rig_snapshot(current)
    require(after[:len(before)] == before and [row[0] for row in after[len(before):]] == list(centres),
            "The original mesh bone transforms or indices changed")
    skeleton_after = skeleton_snapshot(skeleton)
    require(skeleton_after[:len(skeleton_before)] == skeleton_before, "Existing Skeleton bones changed")
    verify_wheel_bones(current, skeleton_after, centres)
    return after


@dataclass
class Lod:
    index: int
    mesh: object
    points: list
    corners: Counter
    slots: tuple
    selected: dict
    weights: dict


def read_lod(asset, editor, index, centres, radius, profiles):
    mesh = read_mesh(asset, index, unreal.GeometryScriptLODType.SOURCE_MODEL)
    points, triangles = read_geometry(mesh)
    selected = wheel_vertices(points, triangles, centres, radius)
    weights = {name: vertex_weights(mesh, len(points), profile) for name, profile in profiles.items()
               if bone_weights.mesh_has_bone_weights(mesh, profile)[1]}
    require("default" in weights, f"LOD {index} has no default skin weights")
    return Lod(index, mesh, points, section_signature(mesh, points, triangles),
               section_slots(editor, asset, index), selected, weights)


def set_weights(lod, indices, profiles):
    expected = {name: list(weights) for name, weights in lod.weights.items()}
    for name, weights in expected.items():
        root = unreal.GeometryScriptBoneWeight(bone_index=0, weight=1.0)
        for vertex, old in enumerate(weights):
            if old == ((0, 1.0),) and vertex not in lod.selected:
                bone_weights.set_vertex_bone_weights(lod.mesh, vertex, [root], profiles[name])
        for vertex, bone in lod.selected.items():
            weight = unreal.GeometryScriptBoneWeight(bone_index=indices[bone], weight=1.0)
            _, valid = bone_weights.set_vertex_bone_weights(lod.mesh, vertex, [weight], profiles[name])
            require(valid, f"Could not set LOD {lod.index} profile {name} weights at vertex {vertex}")
            weights[vertex] = ((indices[bone], 1.0),)
    return expected


def write_lod(asset, lod, rig_mesh):
    # Use the post-commit LOD0 bone table for every LOD. Existing weight indices
    # already match the original prefix, so no weight remap is needed.
    bone_weights.copy_bones_from_mesh(rig_mesh, lod.mesh)
    options = unreal.GeometryScriptCopyMeshToAssetOptions()
    options.use_original_vertex_order = True
    options.replace_materials = False
    options.enable_recompute_normals = False
    options.enable_recompute_tangents = False
    # UE 5.5 verifies that Modify stored a transaction during this copy.
    options.emit_transaction = True
    target = unreal.GeometryScriptMeshWriteLOD()
    target.lod_index = lod.index
    _, outcome = assets.copy_mesh_to_skeletal_mesh(lod.mesh, asset, options, target)
    require(outcome == unreal.GeometryScriptOutcomePins.SUCCESS, f"Could not write LOD {lod.index}")


def log_counts(lod, weights, names, movement):
    counts = Counter(index for influences in weights for index, _ in influences)
    report = " ".join(f"{name}={counts[index]}" for index, name in enumerate(names))
    unreal.log(f"ZZ LOD {lod} {report} max_vertex_movement_cm={movement:g}")


def verify_lod(asset, editor, lod, expected, names, profiles):
    mesh = read_mesh(asset, lod.index, unreal.GeometryScriptLODType.SOURCE_MODEL)
    points, triangles = read_geometry(mesh)
    same_positions = Counter(points) == Counter(lod.points)
    movement = 0.0 if same_positions else max(
        max(min(math.dist(a, b) for b in other) for a in this)
        for this, other in ((points, lod.points), (lod.points, points))
    )
    log_counts(lod.index, vertex_weights(mesh, len(points), profiles["default"]), names, movement)
    require(same_positions, f"LOD {lod.index} vertex positions or multiplicities changed")
    for name, expected_weights in expected.items():
        weights = vertex_weights(mesh, len(points), profiles[name])
        require(Counter(zip(points, weights)) == Counter(zip(lod.points, expected_weights)),
                f"LOD {lod.index} profile {name} differs from the intended wheel assignment")
    require(section_signature(mesh, points, triangles) == lod.corners
            and section_slots(editor, asset, lod.index) == lod.slots,
            f"LOD {lod.index} section order, materials, normals, or UVs changed")


def checked_existing(lods, names, centres, skeleton_before):
    """Recognize a finished rig, and stop on a conflicting pre-existing name."""
    existing = set(names) & centres.keys()
    if not existing:
        return False
    skeleton_names = {row[0] for row in skeleton_before}
    require(existing == centres.keys() and existing <= skeleton_names,
            "Only part of the intended rig is present")
    indices = {name: names.index(name) for name in centres}
    used = set(indices.values())
    for lod in lods:
        for weights in lod.weights.values():
            selected_indices = {index for index, influences in enumerate(weights)
                                if any(bone in used for bone, _ in influences)}
            require(selected_indices == lod.selected.keys()
                    and all(weights[i] == ((indices[bone], 1.0),) for i, bone in lod.selected.items()),
                    "Wheel name collision or incomplete weighting. Existing bones require separate names.")
        log_counts(lod.index, lod.weights["default"], names, 0)
    return True


def run():
    pose_path = HERE.parents[2] / "Saved" / "TowFleet" / "poses.json"
    pose = json.loads(pose_path.read_text(encoding="utf-8"))[MESH_NAME]
    spec = json.loads((HERE / "guns" / f"{MESH_NAME}.json").read_text(encoding="utf-8"))
    axle, = spec["axles"]
    centres = {axle[f"{side}_bone"]: axle[f"{side}_centre"] for side in ("left", "right")}
    require(len(centres) == 2, "Two different wheel bone names are required")
    require(pose["bones"][PARENT]["ref"] == pose["bones"][PARENT]["packed"],
            "Packed and reference wheel centres must be converted through the animated parent")

    asset = unreal.load_asset(pose["mesh"])
    require(isinstance(asset, unreal.SkeletalMesh), f"Expected a skeletal mesh at {pose['mesh']}")
    skeleton = asset.get_editor_property("skeleton")
    require(skeleton is not None, "Maxim has no assigned Skeleton")
    modifier = unreal.SkeletonModifier()
    require(modifier.set_skeletal_mesh(asset), "Could not open the Maxim reference skeleton")
    before = rig_snapshot(modifier)
    names = [row[0] for row in before]
    skeleton_before = skeleton_snapshot(skeleton)
    editor = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    profiles = {"default": unreal.GeometryScriptBoneWeightProfile()}
    for entry in asset.get_editor_property("skin_weight_profiles"):
        name = str(entry.get_editor_property("name"))
        profiles[name] = unreal.GeometryScriptBoneWeightProfile(profile_name=name)
    lod_count = editor.get_lod_count(asset)
    require(lod_count > 0, "Maxim has no LODs")
    lods = [read_lod(asset, editor, index, centres, axle["radius"], profiles) for index in range(lod_count)]
    require(set(profiles) == {name for lod in lods for name in lod.weights}, "Skin weight profile readback is incomplete")
    if checked_existing(lods, names, centres, skeleton_before):
        verify_wheel_bones(modifier, skeleton_before, centres)
        unreal.log("ZZ Maxim already rigged. No assets saved.")
        return

    parent_index = names.index(PARENT)
    for lod in lods:
        require(all(lod.weights["default"][i] == ((parent_index, 1.0),) for i in lod.selected),
                f"LOD {lod.index} wheel selection includes vertices outside the original parent")
    material_slots = [material.export_text() for material in asset.get_editor_property("materials")]
    after = add_wheel_bones(asset, modifier, skeleton, centres, before, skeleton_before)
    names = [row[0] for row in after]
    indices = {name: names.index(name) for name in centres}
    rig_mesh = read_mesh(asset, 0, unreal.GeometryScriptLODType.SOURCE_MODEL)
    expected = [set_weights(lod, indices, profiles) for lod in lods]
    with unreal.ScopedEditorTransaction("Maxim wheels"):
        for lod in lods:
            write_lod(asset, lod, rig_mesh)
    for lod, weights in zip(lods, expected):
        verify_lod(asset, editor, lod, weights, names, profiles)
    require(editor.get_lod_count(asset) == lod_count, "LOD count changed")
    require([material.export_text() for material in asset.get_editor_property("materials")] == material_slots,
            "Maxim material slots changed")
    for target in (skeleton, asset):
        path = target.get_path_name()
        require(unreal.EditorAssetLibrary.save_loaded_asset(target, only_if_is_dirty=False),
                f"Could not save {path}")
        unreal.log(f"ZZ saved {path}")


if __name__ == "__main__":
    import unreal

    assets = unreal.GeometryScript_AssetUtils
    bone_weights = unreal.GeometryScript_BoneWeights
    queries = unreal.GeometryScript_MeshQueries
    run()
