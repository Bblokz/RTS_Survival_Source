"""Blender 4.0: blender -b -t 4 -P export_live.py -- <asset> [<asset> ...]."""
from array import array
import json
from pathlib import Path
import sys

import bpy
import numpy as np
from io_scene_fbx import import_fbx

ROOT = Path(__file__).resolve().parent
ASSETS = ("gate", "column", "flak_damaged", "flak_light", "hall", "vaults", "reichstag")
LIVE = {
    path.rsplit("/", 1)[-1]: facts
    for path, facts in json.loads((ROOT / "dump.json").read_text())["mesh"].items()
}


def pieces(asset):
    info = ROOT / "work" / asset / "geo" / "info.json"
    return json.loads(info.read_text())["pieces"]


def fbx_path(asset, name):
    return ROOT / "ue_live" / (f"{asset}/{name}.fbx" if asset == "reichstag" else f"{asset}.fbx")


def uv_values(layer):
    values = np.empty((len(layer.data), 2), dtype=np.float32)
    layer.data.foreach_get("uv", values.ravel())
    return values


def vertices(mesh):
    coords = np.empty((len(mesh.vertices), 3), dtype=np.float32)
    mesh.vertices.foreach_get("co", coords.ravel())
    return coords


def polygon_vertices(mesh):
    indices = np.empty(len(mesh.loops), dtype=np.int32)
    mesh.loops.foreach_get("vertex_index", indices)
    assert len(indices) == len(mesh.polygons) * 3 and all(p.loop_total == 3 for p in mesh.polygons)
    return indices.reshape(-1, 3)


def corner_order(triangles):
    return np.argsort(triangles, axis=1)


def import_live_with_split_faces(name):
    """Split the back of each coincident face pair before Blender validates the FBX mesh."""
    split_vertices = []
    read_geom = import_fbx.blen_read_geom

    def read_split_geometry(template, geometry, settings):
        coords = import_fbx.elem_find_first(geometry, b"Vertices").props[0]
        polygon_element = import_fbx.elem_find_first(geometry, b"PolygonVertexIndex")
        indices = np.asarray(polygon_element.props[0]).copy().reshape(-1, 3)
        assert np.all(indices[:, :2] >= 0) and np.all(indices[:, 2] < 0), name
        indices[:, 2] = -indices[:, 2] - 1
        seen = {}
        for face, triangle in enumerate(indices):
            a, b, c = map(int, triangle)
            key = tuple(sorted((a, b, c)))
            forward = (b - a) * (c - b) * (a - c) > 0
            if key not in seen:
                # With distinct vertices, the permutation parity identifies the winding.
                seen[key] = forward
                continue
            assert seen[key] != forward, (name, face)
            start = len(coords) // 3
            for vertex in (a, b, c):
                coords.extend(coords[3 * vertex:3 * vertex + 3])
                split_vertices.append(vertex)
            indices[face] = (start, start + 1, start + 2)
        indices[:, 2] = -indices[:, 2] - 1
        polygon_element.props[0] = array(polygon_element.props[0].typecode, indices.ravel())
        return read_geom(template, geometry, settings)

    existing = set(bpy.data.objects)
    import_fbx.blen_read_geom = read_split_geometry
    try:
        bpy.ops.import_scene.fbx(filepath=str(ROOT / "fbx" / f"{name}.fbx"), use_image_search=False)
    finally:
        import_fbx.blen_read_geom = read_geom
    imported = set(bpy.data.objects) - existing
    obj, = [obj for obj in imported if obj.type == "MESH"]
    return obj, split_vertices, imported


def restore_faces(source, expected):
    """Keep live UVs and normals on both sides. The reverse side shares the painted UVs."""
    obj, split_vertices, imported = import_live_with_split_faces(source.name)
    mesh = obj.data
    source_coords = vertices(source.data)
    vert_map = np.r_[np.arange(len(source_coords)), split_vertices]
    assert len(mesh.vertices) == len(vert_map), source.name
    assert len(mesh.polygons) == expected and expected - len(source.data.polygons) == len(split_vertices) // 3, source.name

    world = obj.matrix_world.copy()
    obj.parent = None
    mesh.transform(world)
    obj.matrix_world.identity()
    live_coords = vertices(mesh)
    scale = np.ptp(source_coords[:, 2]) / np.ptp(live_coords[:, 2])
    assert np.allclose(live_coords * scale, source_coords[vert_map], atol=2e-5, rtol=0), source.name
    mesh.vertices.foreach_set("co", source_coords[vert_map].ravel())

    source_faces = polygon_vertices(source.data)
    source_order = corner_order(source_faces)
    source_by_key = {tuple(face): i for i, face in enumerate(np.take_along_axis(source_faces, source_order, axis=1))}
    assert len(source_by_key) == len(source_faces), source.name
    faces = vert_map[polygon_vertices(mesh)]
    order = corner_order(faces)
    sorted_faces = np.take_along_axis(faces, order, axis=1)
    source_rows = [source_by_key[tuple(face)] for face in sorted_faces]
    packed_uvs = uv_values(source.data.uv_layers["Atlas"]).reshape(-1, 3, 2)
    sorted_uvs = packed_uvs[np.arange(len(source_faces))[:, None], source_order]
    atlas = np.empty((len(faces), 3, 2), dtype=np.float32)
    atlas[np.arange(len(faces))[:, None], order] = sorted_uvs[source_rows]
    mesh.uv_layers.new(name="Atlas").data.foreach_set("uv", atlas.ravel())
    mesh.update()
    print(f"LIVE {source.name}: restored {len(split_vertices) // 3} reverse faces")
    return obj, imported


def prep_uvs(mesh):
    layers = mesh.uv_layers
    if len(layers) == 2 and layers[1].name == "Atlas":
        atlas = uv_values(layers["Atlas"])
        spare = uv_values(layers[0])
        layers.remove(layers["Atlas"])
        layers.new(name="Spare").data.foreach_set("uv", spare.ravel())
        layers.new(name="Atlas").data.foreach_set("uv", atlas.ravel())
    assert len(layers) == 3 and layers[2].name == "Atlas", mesh.name
    layers.active = layers[2]
    layers[2].active_render = True


def export_piece(asset, source):
    name = source.name
    expected = LIVE[name]
    obj = source
    imported = set()
    if asset not in ("gate", "column") and len(source.data.polygons) != expected["tris"]:
        obj, imported = restore_faces(source, expected["tris"])
    obj.location = (0, 0, 0)
    prep_uvs(obj.data)

    # Give the selected object independent materials named after its live slots.
    # Reuse the export materials by exact name across pieces, without renaming model materials.
    slots = expected["slots"]
    assert len(obj.material_slots) == len(slots), name
    for slot, (live_name, material_path) in zip(obj.material_slots, slots):
        original = slot.material.name.rsplit(".", 1)[0]
        assert original == material_path.rsplit("/", 1)[-1], (name, original, live_name)
        slot.material = bpy.data.materials.get(live_name) or bpy.data.materials.new(live_name)

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    output = fbx_path(asset, name)
    output.parent.mkdir(parents=True, exist_ok=True)
    result = bpy.ops.export_scene.fbx(
        filepath=str(output), use_selection=True, object_types={"MESH"},
        mesh_smooth_type="OFF", add_leaf_bones=False, bake_anim=False,
    )
    assert result == {"FINISHED"}, output
    for temporary in imported:
        bpy.data.objects.remove(temporary, do_unlink=True)


def main(args):
    assert args and all(asset in ASSETS for asset in args), f"Choose from {ASSETS}"
    for asset in args:
        bpy.ops.wm.open_mainfile(filepath=str(ROOT / "work" / asset / "model.blend"))
        for name in pieces(asset):
            export_piece(asset, bpy.data.objects[name])


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else ["gate", "column"])
