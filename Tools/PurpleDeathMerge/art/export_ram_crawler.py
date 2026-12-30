"""Export the approved Ram graft with Blender 4.0 in background mode. No render or asset import."""
import gzip
import hashlib
import importlib.util
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector
from mathutils.kdtree import KDTree

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "RTS_Survival.uproject").is_file())
MERGE = ROOT / "Saved/PurpleFaction/merge"
APPROVED = MERGE / "art/graft_r03_blender.py"
MEASUREMENTS = MERGE / "art/graft_r03_measurements.json"
OUTPUT = HERE / "ram_crawler_geometry.json.gz"
TIERS = ("near", "mid", "far")
SLOTS = ("CollarAndFrame", "Glass", "Bone")
MIRROR = Matrix.Diagonal(Vector((1, -1, 1)))


def load_approved():
    spec = importlib.util.spec_from_file_location("approved_ram_r03", APPROVED)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def coordinates(vector, digits=5):
    return [round(float(value), digits) for value in vector]


def ue_cm(blender_metres):
    # R03's -90-degree board rotation is actor yaw for review, outside the mesh reference frame.
    return MIRROR @ blender_metres * 100


def verify_reference_frame(approved, source, record):
    root, body = record["bones"][:2]
    assert root["name"] == "root" and root["parent"] == "" and root["at"] == [0, 0, 0]
    assert body["name"] == "body" and body["parent"] == "root" and body["at"] == [0, 0, 72]
    assert "leader" not in record and not any("turn" in bone for bone in (root, body))
    tree = KDTree(len(record["lods"][0]["p"]))
    for index, position in enumerate(record["lods"][0]["p"]):
        tree.insert(Vector(position), index)
    tree.balance()
    errors = [tree.find(ue_cm(vertex.co))[2] for part in source.values() for vertex in part.data.vertices]
    assert errors and max(errors) < .02, max(errors)
    return Vector(body["at"]), dict(samples=len(errors), max_error_cm=round(max(errors), 6))


def embedded_points(approved, config, support, full, quality):
    """Same embed used by the R03 knuckle. Each ivory claw and its knuckle share that anchor."""
    roots = {}
    horn_tone = {}
    kept = set()
    cursor = 0
    cx, cy = config["root"]
    lx, ly, _ = config["cage"]
    collar = Vector((cx, cy, approved.crown_height(support, cx, cy, 1.0) - .12))
    cage = Vector((lx, ly, approved.crown_height(support, lx, ly, 1.0) - .12))
    bone_count, bone_sides = quality["claw"]
    knuckle_sides = 5 if quality["edges"] else (4 if bone_count > 4 else 3)
    knuckle_count = knuckle_sides * (3 if quality["edges"] else 2)
    for face, part in zip(full.faces, full.parts):
        if part == "interior":
            continue
        kept.update(face)
        if part in ("root", "glass", "cage_frame"):
            roots.update((vertex, collar if part == "root" else cage) for vertex in face)
    claw_start = next(min(face) for face, part in zip(full.faces, full.parts) if part == "knuckles")
    cursor += claw_start
    for _ in config["claws"]:
        for _side in (-1, 1):
            anchor = sum(full.points[cursor:cursor + knuckle_sides], Vector()) / knuckle_sides
            for index in range(cursor, cursor + knuckle_count + bone_count * bone_sides):
                roots[index] = anchor
            cursor += knuckle_count
            for ring in range(bone_count):
                t = ring / (bone_count - 1)
                for side in range(bone_sides):
                    # Ram's material uses pow(Open, 3) between its two native horn colours.
                    index = cursor + ring * bone_sides + side
                    horn_tone[index] = min(1.0, .66 + .33 * t + .055 * math.cos(side * math.tau / bone_sides))
            cursor += bone_count * bone_sides
    assert cursor == len(full.points) and set(roots) == kept
    return roots, horn_tone


def key_positions(stages, anchors):
    full = stages[-1]
    return [[full.points[index] if index not in anchors else (
        stage.points[index] if index < len(stage.points) else anchors[index])
        for index in range(len(full.points))] for stage in stages]


def shape_at(keys, growth):
    step = min(3, int(4 * growth))
    blend = 4 * growth - step
    blend = blend * blend * (3 - 2 * blend)
    return [a.lerp(b, blend) for a, b in zip(keys[step], keys[step + 1])]


def verify_motion(approved, source, full, keys):
    probe = approved.Mesh()
    probe.faces = [face for face, part in zip(full.faces, full.parts) if part != "interior"]
    probe.parts = [part for part in full.parts if part != "interior"]
    hard = soft = 0
    for tick in range(1, 33):
        probe.points = shape_at(keys, tick / 32)
        motion = approved.motion_check("Ram", source, probe, None)
        hard += sum(motion["hard_overlap_totals_by_part"].values())
        soft += sum(motion["soft_overlap_totals_by_part"].values())
    assert hard == 0, f"Approved exposed shape met jaws between stages: {hard} overlaps"
    return dict(growth_samples=32, jaw_poses_per_sample=20, hard_overlap_pairs=hard, soft_overlap_pairs=soft)


def buffers(approved, full, keys, body, panes, horn_tone):
    glass_face = next(face for face, part in zip(full.faces, full.parts) if part == "glass")
    first_pane = min(vertex for face, part in zip(full.faces, full.parts) if part == "glass" for vertex in face)
    assert min(glass_face) >= first_pane
    donor = [ue_cm(vertex.co) for vertex in panes.data.vertices]
    keep = [i for i, part in enumerate(full.parts) if part != "interior"]
    mesh = bpy.data.meshes.new("Ram approved graft export only")
    try:
        # Points use Blender metre coordinates so its split normals match the approved smoothed/flat faces.
        mesh.from_pydata(full.points, [], [full.faces[i] for i in keep])
        mesh.update()
        for poly, source_index in zip(mesh.polygons, keep):
            poly.use_smooth = full.slots[source_index][1]
        mesh.calc_normals_split()
        mesh.calc_loop_triangles()
        result = dict(p=[], n=[], uv=[], c=[], t=[], s=[])
        indices = {}
        for tri in mesh.loop_triangles:
            part = full.parts[keep[tri.polygon_index]]
            slot = 1 if part == "glass" else 2 if part.startswith("pair") else 0
            triangle = []
            for loop_index, vertex in zip(tri.loops, tri.vertices):
                normal = coordinates((MIRROR @ mesh.loops[loop_index].normal).normalized(), 6)
                index = indices.setdefault((slot, vertex, *normal), len(indices))
                triangle.append(index)
                if index != len(result["p"]):
                    continue
                position = full.points[vertex]
                result["p"].append(coordinates(ue_cm(position) - body))
                result["n"].append(normal)
                key_data = [value for key in keys[:4] for value in coordinates(ue_cm(key[vertex] - position))]
                rest = donor[vertex - first_pane] if slot == 1 else Vector()
                # UV0..5 store four body-space delta vectors. UV6..7 store the unposed donor XYZ in cm.
                result["uv"].append(key_data + coordinates(rest) + [0.0])
                result["c"].append(coordinates((*full.colors[vertex][:3], horn_tone.get(vertex, 1.0))))
            result["t"].append(triangle)
            result["s"].append(slot)
        return result, donor, first_pane
    finally:
        bpy.data.meshes.remove(mesh)


def bounds(positions):
    return [[round(min(axis), 5), round(max(axis), 5)] for axis in zip(*positions)]


def make_lod(approved, source, support, profiles, panes, body, detail, reference, head_centre):
    config = approved.PROFILE["Ram"]
    stages = [approved.graft(panes, config, support, profiles, stage, detail) for stage in range(5)]
    full = stages[-1]
    assert [stage.counts() for stage in stages] == reference
    anchors, tone = embedded_points(approved, config, support, full, approved.QUALITY[detail])
    keys = key_positions(stages, anchors)
    data, donor, first_pane = buffers(approved, full, keys, body, panes, tone)
    measured = [sum(count for part, count in key["parts"].items() if part != "interior") for key in reference]
    assert len(data["t"]) == measured[-1] and set(data["s"]) == {0, 1, 2}
    for stage_index, stage in enumerate(stages):
        keyed = shape_at(keys, stage_index / 4)
        assert all((keyed[v] - stage.points[v]).length < .000001 for v in anchors if v < len(stage.points))
        assert sum(len(face) - 2 for face, part in zip(full.faces, full.parts)
                   if part != "interior" and any((keyed[v] - keyed[face[0]]).length > .000001
                                                  for v in face[1:])) == measured[stage_index]
    donor_to_body = MIRROR @ Matrix.Rotation(math.radians(config["tilt"]), 3, "Y") @ (
        Matrix.Diagonal(Vector(config["cage_scale"])) @ MIRROR)
    cage_translation = ue_cm(Vector(config["cage"])) - body
    glass_error = max((ue_cm(full.points[first_pane + index]) - body -
                       (cage_translation + donor_to_body @ (v - head_centre))).length
                      for index, v in enumerate(donor))
    assert glass_error < .001, glass_error
    keys_cm = [ue_cm(key[v]) - body for key in keys for v in anchors]
    proof = dict(triangles=measured, sections=[data["s"].count(i) for i in range(3)],
                 rest_bounds_cm=bounds(data["p"]), animated_bounds_cm=bounds(keys_cm),
                 donor_round_trip_error_cm=round(glass_error, 7), **verify_motion(approved, source, full, keys))
    return data, proof, donor_to_body


def main():
    approved = load_approved()
    measured = json.loads(MEASUREMENTS.read_text(encoding="utf-8"))["hosts"]["Ram"]
    source = approved.append_model("Ram", lambda name: name.startswith("LOD0_"))
    crawler = approved.append_model("Crawler", lambda name: name.startswith("LOD0_") or name == "LOD3_glass3")
    record = approved.record("Crawler")
    head = record["head"]
    profiles = {side: approved.bone_sections(crawler, {b["name"]: b["at"] for b in record["bones"]}, side)
                for side in (-1, 1)}
    body, frame_proof = verify_reference_frame(approved, source, approved.record("Ram"))
    support = approved.support("Ram", source)
    output = dict(format=1, approved_sha256=hashlib.sha256(APPROVED.read_bytes()).hexdigest(),
                  bone="body", origin_cm=coordinates(body), slots=SLOTS, screen_sizes=[1.0, .14, .055],
                  donor_head=head, source_match=frame_proof, lods=[], proof=[])
    for detail in TIERS:
        data, proof, mapping = make_lod(approved, source, support, profiles, crawler["LOD3_glass3"],
                                       body, detail, measured["counts"][detail], Vector(head["centre_cm"]))
        output["lods"].append(data)
        output["proof"].append(proof)
        print(f"RAM CRAWLER {detail}: {json.dumps(proof)}", flush=True)
    assert output["proof"][-1]["triangles"][-1] < 400
    output["direction_to_donor"] = [coordinates(row, 8) for row in mapping.inverted()]
    output["normal_to_donor"] = [coordinates(row, 8) for row in mapping.transposed()]
    # mtime=0 keeps reproducible bytes. Only this compact file is written.
    payload = json.dumps(output, separators=(",", ":"), allow_nan=False).encode("utf-8")
    OUTPUT.write_bytes(gzip.compress(payload, mtime=0))
    print(f"RAM CRAWLER {OUTPUT} ({OUTPUT.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
