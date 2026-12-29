"""Re-import the live FBXs in Blender 4.0 and verify their mesh data."""
from pathlib import Path
import sys

import bpy
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from export_live import (LIVE, ROOT, fbx_path, import_live_with_split_faces, pieces,
                         polygon_vertices, uv_values, vertices)

ASSETS = ("flak_damaged", "flak_light", "hall", "vaults", "reichstag")
UV_TOLERANCE = 2e-6


def face_keys(triangles):
    """Canonical cyclic order preserves winding, even when the first corner moves."""
    starts = np.argmin(triangles, axis=1)
    order = (starts[:, None] + np.arange(3)) % 3
    return [tuple(tri) for tri in np.take_along_axis(triangles, order, axis=1)], order


def face_data(mesh, vertex_ids, layers, slot_names):
    keys, order = face_keys(vertex_ids[polygon_vertices(mesh)])
    rows = np.arange(len(keys))[:, None]
    uvs = [uv_values(mesh.uv_layers[layer]).reshape(-1, 3, 2)[rows, order] for layer in layers]
    assert len(set(keys)) == len(keys), mesh.name
    return {
        key: (slot_names[p.material_index], tuple(uv[i] for uv in uvs))
        for i, (key, p) in enumerate(zip(keys, mesh.polygons))
    }


def references(name):
    source = bpy.data.objects[name].data
    slots = [slot for slot, _ in LIVE[name]["slots"]]
    source_coords = vertices(source)
    live_ids = np.arange(len(source_coords))
    paint = face_data(source, live_ids, (0, 1, "Atlas"), slots)
    live = paint
    if len(paint) != LIVE[name]["tris"]:
        # The original Unreal FBX is the reference for UVs on faces absent from model.blend.
        original, split, temporary = import_live_with_split_faces(name)
        live = face_data(original.data, np.r_[live_ids, split], (0, 1), slots)
        for obj in temporary:
            bpy.data.objects.remove(obj, do_unlink=True)
    return source_coords, paint, live


def verify(asset, name, reference):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(fbx_path(asset, name)), use_image_search=False)
    obj, = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    mesh = obj.data
    expected = LIVE[name]
    slots = [slot.material.name for slot in obj.material_slots]
    assert slots == [slot for slot, _ in expected["slots"]], f"{name}: slots {slots}"
    mesh.calc_loop_triangles()
    assert len(mesh.loop_triangles) == expected["tris"], f"{name}: triangles {len(mesh.loop_triangles)}"
    assert mesh.polygons and len(mesh.uv_layers) == 3 and mesh.uv_layers[2].name == "Atlas", name
    atlas = uv_values(mesh.uv_layers[2])
    assert np.isfinite(atlas).all() and atlas.min() >= 0 and atlas.max() <= 1, f"{name}: Atlas range"

    world = np.asarray(obj.matrix_world)
    coords = vertices(mesh) @ world[:3, :3].T + world[:3, 3]
    unreal_cm = coords * np.array([100, -100, 100])
    error = np.max(np.abs([unreal_cm.min(axis=0) - expected["min"], unreal_cm.max(axis=0) - expected["max"]]))
    assert error <= 1, f"{name}: bounds error {error:.3f} cm"
    assert np.max(np.abs(world[:3, 3])) < 1e-6, f"{name}: nonzero origin"

    source_coords, paint, live = reference
    base = coords[:len(source_coords)]
    assert base.shape == source_coords.shape and np.allclose(base, source_coords, atol=1e-5, rtol=0), f"{name}: vertex positions"
    vertex_ids = list(range(len(base)))
    if len(coords) > len(base):
        bases_by_position = {tuple(co): i for i, co in enumerate(base)}
        vertex_ids.extend(bases_by_position[tuple(co)] for co in coords[len(base):])
    actual = face_data(mesh, np.array(vertex_ids), (0, 1, "Atlas"), slots)
    assert actual.keys() == live.keys(), f"{name}: live face set"

    for key, (slot, (uv0, uv1, uv_atlas)) in actual.items():
        authored = paint.get(key)
        live_face = live[key]
        assert slot == live_face[0], f"{name}: face {key} material slot"
        assert np.allclose([uv0, uv1], live_face[1][:2], atol=UV_TOLERANCE, rtol=0), f"{name}: face {key} UV0/1"
        if authored is None:
            opposite = paint[(key[0], key[2], key[1])]
            expected_atlas = opposite[1][2][[0, 2, 1]]
        else:
            expected_atlas = authored[1][2]
        assert np.allclose(uv_atlas, expected_atlas, atol=UV_TOLERANCE, rtol=0), f"{name}: face {key} Atlas"
    print(f"VERIFY ok {asset}/{name}: {len(slots)} slots, {expected['tris']} triangles, bounds error {error:.3f} cm, UV0/1 + Atlas")
    return expected["tris"], error


def main(args):
    assert all(asset in ASSETS for asset in args), f"Choose from {ASSETS}"
    failures = []
    for asset in args:
        bpy.ops.wm.open_mainfile(filepath=str(ROOT / "work" / asset / "model.blend"))
        names = pieces(asset)
        reference = {name: references(name) for name in names}
        results = []
        for name in names:
            try:
                results.append(verify(asset, name, reference[name]))
            except Exception as error:
                failures.append(f"{asset}/{name}: {error}")
                print(f"VERIFY FAILED {failures[-1]}")
        if len(results) == len(names):
            print(f"VERIFY SUMMARY {asset}: {len(results)} mesh(es), "
                  f"{sum(tris for tris, _ in results)} triangles, "
                  f"max bounds error {max(error for _, error in results):.3f} cm", flush=True)
    assert not failures, "\n".join(failures)


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else ASSETS)
