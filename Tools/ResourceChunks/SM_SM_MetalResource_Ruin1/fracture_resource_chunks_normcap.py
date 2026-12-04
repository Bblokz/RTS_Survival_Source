"""Cuts a resource mesh (radixite crystals, metal ore and scrap) into Voronoi chunks for UResourceDepletionComponent.

Variant of WallChunks/fracture_concrete_chunks.py (2026-12-04). Differences:
  - '*' as the material list cuts every slot (resources are all material).
  - layer_z=<k> (default 2.0) flattens the Voronoi cells in Z by k: the cut runs in a space stretched k times in Z, so
    the cells come out k times flatter than wide and the resource peels off in rough layers from the top.
  - The cap slot is called "Fracture" (closed cuts get faces there; give it the fresh-break material in Unreal).
  - solidify_cm=0 (default) keeps debris pieces as cut: resource chunks are closed solids, not shells.

Run headless:
  D:/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup -P fracture_resource_chunks.py --       <in.fbx> <out folder> <name> <material names or *> [chunks=40] [seed=1] [cap=1] [layer_z=2.0]
      [solidify_cm=0] [debris=8]

LOCAL COPY (2026-12-04, water tank / Ruin1 agent): identical cuts to the shared script, plus transfer_normals():
bmesh drops the source's custom split normals, so chunk normals were recomputed per chunk (auto smooth 30 deg) and the
intact mesh shaded differently from the source (median 11-14 deg off, faceted bands). Every non-Fracture loop now gets
the source's split normal at the nearest source point; Fracture caps stay flat. Debris pieces get the same normals.

Also takes the rails agent's capfix (SM_MetalResource_rails/fracture_resource_chunks_capfix.py, cut_cell): each cut is
capped right after its bisect, so later cuts no longer leave earlier loops open.
Cap filter (local): capfix also fills cut loops that run around a hollow (an open tank end, a hollow drum in the
ruin), giving metre-wide orange discs over empty space. drop_hollow_caps() deletes each connected cap region whose area lies
mostly outside the source solid (14-ray first-hit vote, see inside_source), leaving that cut open as the stock script did.
Debris pick (local): among the mid-sized chunks, prefer few loose islands and a low bounding-box aspect, so a thrown
piece is one compact plate, not a bag of loose rubble or a long sliver.

Output as the concrete tool: <name>.fbx (ChunkId UV layer, chunk index in U), <name>_Debris_<n>.fbx, <name>_report.json.
"""
import json
import math
import os
import random
import re
import sys

import bmesh
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform
from mathutils.kdtree import KDTree

OUTSIDE_CHUNK = 127.0
NEIGHBOURS = 20
CANDIDATES_PER_CHUNK = 30


def parse_arguments():
    arguments = sys.argv[sys.argv.index('--') + 1:]
    options = {'chunks': 40, 'seed': 1, 'cap': 1, 'solidify_cm': 0.0, 'debris': 8, 'layer_z': 2.0}
    for extra in arguments[4:]:
        key, value = extra.split('=')
        options[key] = float(value) if key in ('solidify_cm', 'layer_z') else int(value)
    return arguments[0], arguments[1], arguments[2], [n.strip() for n in arguments[3].split(',')], options


def import_joined(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    # UE exports every LOD (<name>_LOD1..n) and the collision (UCX_); only LOD0 is cut and reimported.
    lod = re.compile(r'_LOD([1-9]\d*)$')
    meshes = [obj for obj in bpy.context.scene.objects
              if obj.type == 'MESH' and not obj.name.startswith('UCX_') and not lod.search(obj.name)]
    # Slot order of the UE asset: materials in order of first use over all LODs (LOD1+ may use extra slots).
    lod_objects = sorted([obj for obj in bpy.context.scene.objects if obj.type == 'MESH' and not obj.name.startswith('UCX_')],
                         key=lambda obj: int(lod.search(obj.name).group(1)) if lod.search(obj.name) else 0)
    slot_order = []
    for obj in lod_objects:
        for material in obj.data.materials:
            if material is not None and material not in slot_order:
                slot_order.append(material)
    # The source's simple collision (UCX_ of LOD0) goes through unchanged, so the new asset collides like the old.
    lod_in_name = re.compile(r'_LOD[1-9]')
    collision = [obj for obj in bpy.context.scene.objects
                 if obj.type == 'MESH' and obj.name.startswith('UCX_') and not lod_in_name.search(obj.name)]
    for obj in bpy.context.scene.objects:
        obj.select_set(obj in meshes or obj in collision)
    bpy.context.view_layer.objects.active = meshes[0]
    # Parents (the FBX root) carry scale; removing them later must not change the world-space geometry.
    bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    for obj in bpy.context.scene.objects:
        obj.select_set(obj in collision)
    if collision:
        bpy.context.view_layer.objects.active = collision[0]
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    for obj in bpy.context.scene.objects:
        obj.select_set(obj in meshes)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    for other in list(bpy.context.scene.objects):
        if other != obj and other not in collision:
            bpy.data.objects.remove(other, do_unlink=True)
    reorder_slots(obj, slot_order)
    return obj, collision


def reorder_slots(obj, slot_order):
    """Gives the mesh exactly the asset's slot list, in its order, remapping the faces."""
    mesh = obj.data
    old = list(mesh.materials)
    remap = [slot_order.index(material) if material in slot_order else 0 for material in old]
    indices = [polygon.material_index for polygon in mesh.polygons]
    # Clearing the slot list clamps every face's index, so rebuild the list first and remap after.
    mesh.materials.clear()
    for material in slot_order:
        mesh.materials.append(material)
    for polygon, index in zip(mesh.polygons, indices):
        polygon.material_index = remap[index] if index < len(remap) else 0


def concrete_slots(mesh, names):
    if names == ['*']:
        return set(range(len(mesh.materials)))
    lowered = [name.lower() for name in names]
    return {index for index, material in enumerate(mesh.materials)
            if material is not None and any(name in material.name.lower() for name in lowered)}


def sample_surface(faces, count, generator):
    """Area-weighted random points on the faces (fan triangles)."""
    triangles = []
    for face in faces:
        corners = [vert.co.copy() for vert in face.verts]
        for index in range(1, len(corners) - 1):
            area = (corners[index] - corners[0]).cross(corners[index + 1] - corners[0]).length * 0.5
            if area > 1e-9:
                triangles.append((area, corners[0], corners[index], corners[index + 1]))
    total = sum(triangle[0] for triangle in triangles)
    points = []
    for _ in range(count):
        pick = generator.random() * total
        for area, a, b, c in triangles:
            pick -= area
            if pick <= 0.0:
                break
        u, v = generator.random(), generator.random()
        if u + v > 1.0:
            u, v = 1.0 - u, 1.0 - v
        points.append(a + (b - a) * u + (c - a) * v)
    return points, total


def farthest_point_seeds(candidates, count, generator):
    seeds = [candidates[generator.randrange(len(candidates))]]
    distances = [(point - seeds[0]).length for point in candidates]
    while len(seeds) < count:
        best = max(range(len(candidates)), key=lambda index: distances[index])
        seeds.append(candidates[best])
        for index, point in enumerate(candidates):
            distances[index] = min(distances[index], (point - candidates[best]).length)
    return seeds


def box_distance(face, point):
    xs = [vert.co.x for vert in face.verts]
    ys = [vert.co.y for vert in face.verts]
    zs = [vert.co.z for vert in face.verts]
    dx = max(min(xs) - point.x, 0.0, point.x - max(xs))
    dy = max(min(ys) - point.y, 0.0, point.y - max(ys))
    dz = max(min(zs) - point.z, 0.0, point.z - max(zs))
    return math.sqrt(dx * dx + dy * dy + dz * dz)


def cut_cell(concrete_bm, seed, neighbours, reach, broken_slot, cap):
    """The concrete inside the seed's Voronoi cell, as its own bmesh.

    capfix (2026-12-04, rails agent): the stock version filled the cut loops once after all bisects, but a later
    bisect splits earlier cut edges into new edges that are not in the set, so many loops stayed open (about 40% of
    the rail chunks). Here every cut is capped right after its bisect; the next bisect then cuts through that cap too,
    so its own loop closes over the cap and every cut through a closed source comes out closed. Caps are triangulated
    with Blender's polyfill so concave sections (rail I-profiles) do not triangulate wrong in Unreal.
    """
    bm = concrete_bm.copy()
    far = [face for face in bm.faces if box_distance(face, seed) > reach]
    bmesh.ops.delete(bm, geom=far, context='FACES')
    for other in neighbours:
        if not bm.faces:
            break
        normal = (other - seed).normalized()
        result = bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-5,
                                        plane_co=(seed + other) * 0.5, plane_no=normal, clear_outer=True)
        if not cap:
            continue
        boundary = [element for element in result['geom_cut']
                    if isinstance(element, bmesh.types.BMEdge) and element.is_valid and element.is_boundary]
        if boundary:
            filled = bmesh.ops.holes_fill(bm, edges=boundary, sides=0)
            for face in filled['faces']:
                face.material_index = broken_slot
    loose = [vert for vert in bm.verts if not vert.link_faces]
    bmesh.ops.delete(bm, geom=loose, context='VERTS')
    caps = [face for face in bm.faces if face.material_index == broken_slot and len(face.verts) > 3]
    if caps:
        bmesh.ops.triangulate(bm, faces=caps)
    return bm


def write_object(name, bm, template_mesh, chunk_value):
    mesh = template_mesh.copy()
    mesh.name = name
    bm.to_mesh(mesh)
    layer = mesh.uv_layers.get('ChunkId') or mesh.uv_layers.new(name='ChunkId')
    for loop_uv in layer.data:
        loop_uv.uv = (chunk_value, 0.0)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


class SourceNormals:
    """Split normals of the source mesh, looked up at the nearest source point."""

    def __init__(self, mesh):
        mesh.calc_normals_split()
        mesh.calc_loop_triangles()
        self.triangles = []
        for triangle in mesh.loop_triangles:
            self.triangles.append(([mesh.vertices[i].co.copy() for i in triangle.vertices],
                                   [Vector(n).normalized() for n in triangle.split_normals]))
        points = [v for corners, _ in self.triangles for v in corners]
        self.tree = BVHTree.FromPolygons(points, [(3 * i, 3 * i + 1, 3 * i + 2) for i in range(len(self.triangles))])

    def at(self, point):
        location, _, index, _ = self.tree.find_nearest(point)
        corners, normals = self.triangles[index]
        weights = barycentric_transform(location, corners[0], corners[1], corners[2],
                                        Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)))
        normal = normals[0] * weights[0] + normals[1] * weights[1] + normals[2] * weights[2]
        return normal.normalized() if normal.length > 1e-8 else normals[0]


VOTE_DIRECTIONS = [Vector(d).normalized() for d in (
    (1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1),
    (1, 1, 1), (1, 1, -1), (1, -1, 1), (1, -1, -1), (-1, 1, 1), (-1, 1, -1), (-1, -1, 1), (-1, -1, -1))]


def inside_source(tree, point):
    """Majority vote over 14 rays: a ray whose first hit is a back face started inside a solid. Misses count outside.
    Nearest-face tests are unreliable in piles of overlapping loose pieces; the vote is not."""
    inside = 0
    for direction in VOTE_DIRECTIONS:
        location, normal, _, _ = tree.ray_cast(point, direction)
        if location is not None and normal.dot(direction) > 0.0:
            inside += 1
    return inside * 2 > len(VOTE_DIRECTIONS)


def drop_hollow_caps(cell, source_normals, broken_slot):
    """Deletes whole connected cap regions that mostly (by area) lie outside the source solid."""
    caps = {face for face in cell.faces if face.material_index == broken_slot}
    seen, hollow = set(), []
    for start in caps:
        if start in seen:
            continue
        region, stack = [], [start]
        seen.add(start)
        while stack:
            face = stack.pop()
            region.append(face)
            for edge in face.edges:
                for other in edge.link_faces:
                    if other in caps and other not in seen:
                        seen.add(other)
                        stack.append(other)
        outside_area, total_area = 0.0, 0.0
        for face in region:
            area = face.calc_area()
            centre = face.calc_center_median()
            total_area += area
            if not inside_source(source_normals.tree, centre):
                outside_area += area
        if outside_area > 0.5 * total_area:
            hollow.extend(region)
    if hollow:
        bmesh.ops.delete(cell, geom=hollow, context='FACES')
        loose = [vert for vert in cell.verts if not vert.link_faces]
        bmesh.ops.delete(cell, geom=loose, context='VERTS')


def transfer_normals(obj, source_normals, broken_slot):
    mesh = obj.data
    mesh.use_auto_smooth = True
    loop_normals = [None] * len(mesh.loops)
    for polygon in mesh.polygons:
        polygon.use_smooth = True
        centre = polygon.center
        for loop_index in polygon.loop_indices:
            if polygon.material_index == broken_slot:
                loop_normals[loop_index] = polygon.normal.copy()
                continue
            corner = mesh.vertices[mesh.loops[loop_index].vertex_index].co
            # Nudge toward the face's own centre so a vertex on a hard edge reads the normal of its own side.
            loop_normals[loop_index] = source_normals.at(corner + (centre - corner) * 0.02)
    mesh.normals_split_custom_set(loop_normals)


def debris_badness(obj):
    """Loose islands first, then bounding-box aspect (long / short side): compact single pieces rank best."""
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    seen, islands = set(), 0
    for face in bm.faces:
        if face.index in seen:
            continue
        islands += 1
        stack = [face]
        seen.add(face.index)
        while stack:
            current = stack.pop()
            for edge in current.edges:
                for other in edge.link_faces:
                    if other.index not in seen:
                        seen.add(other.index)
                        stack.append(other)
    xs = [v.co for v in bm.verts]
    size = sorted(max(c[i] for c in xs) - min(c[i] for c in xs) for i in range(3))
    bm.free()
    aspect = size[2] / max(size[1], 1e-6)
    return islands + aspect


EXPORT_SCALE = [1.0]


def export(objects, path):
    bpy.ops.object.select_all(action='DESELECT')
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    # A centimetre scene would export as metres (100x too big in Unreal); EXPORT_SCALE brings it back.
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_unit_scale=True, global_scale=EXPORT_SCALE[0],
                             apply_scale_options='FBX_SCALE_NONE', mesh_smooth_type='FACE', axis_forward='-Z',
                             axis_up='Y', use_mesh_modifiers=True, add_leaf_bones=False, bake_anim=False)


def main():
    in_path, out_folder, name, concrete_names, options = parse_arguments()
    os.makedirs(out_folder, exist_ok=True)
    generator = random.Random(options['seed'])
    source, collision = import_joined(in_path)
    mesh = source.data
    slots = concrete_slots(mesh, concrete_names)
    if not slots:
        raise RuntimeError(f'no material matches {concrete_names}: {[m.name for m in mesh.materials if m]}')
    broken = bpy.data.materials.get('Fracture') or bpy.data.materials.new('Fracture')
    mesh.materials.append(broken)
    broken_slot = len(mesh.materials) - 1
    triangles_before = sum(len(polygon.vertices) - 2 for polygon in mesh.polygons)
    source_normals = SourceNormals(mesh)
    # UE exports come in either in centimetres or in metres depending on the exporter's scale; buildings are metres
    # across, so a size over 50 units means the scene is in centimetres.
    centimetre = 1.0 if max(source.dimensions) > 50.0 else 0.01
    EXPORT_SCALE[0] = 0.01 if centimetre == 1.0 else 1.0

    full = bmesh.new()
    full.from_mesh(mesh)
    concrete = full.copy()
    bmesh.ops.delete(concrete, geom=[f for f in concrete.faces if f.material_index not in slots], context='FACES')
    bmesh.ops.delete(full, geom=[f for f in full.faces if f.material_index in slots], context='FACES')
    rest = write_object(name + '_Rest', full, mesh, OUTSIDE_CHUNK)
    if rest.data.polygons:
        transfer_normals(rest, source_normals, broken_slot)

    layer_z = max(options['layer_z'], 0.1)
    bmesh.ops.scale(concrete, vec=(1.0, 1.0, layer_z), verts=concrete.verts)
    count = min(options['chunks'], 100)
    candidates, concrete_area = sample_surface(concrete.faces, count * CANDIDATES_PER_CHUNK, generator)
    seeds = farthest_point_seeds(candidates, count, generator)
    tree = KDTree(len(seeds))
    for index, seed in enumerate(seeds):
        tree.insert(seed, index)
    tree.balance()
    chunks = []
    for index, seed in enumerate(seeds):
        found = tree.find_n(seed, NEIGHBOURS + 1)[1:]
        neighbours = [seeds[found_index] for _, found_index, _ in found]
        reach = 1.6 * found[min(7, len(found) - 1)][2]
        cell = cut_cell(concrete, seed, neighbours, reach, broken_slot, options['cap'])
        bmesh.ops.scale(cell, vec=(1.0, 1.0, 1.0 / layer_z), verts=cell.verts)
        drop_hollow_caps(cell, source_normals, broken_slot)
        if cell.faces:
            area = sum(face.calc_area() for face in cell.faces if face.material_index != broken_slot)
            chunk_obj = write_object(f'{name}_Chunk_{len(chunks)}', cell, mesh, float(len(chunks)))
            transfer_normals(chunk_obj, source_normals, broken_slot)
            chunks.append((len(chunks), chunk_obj, area))
        cell.free()
    # Chunk ids are written per object above; renumber densely in case cells came out empty.
    debris_count = min(options['debris'], len(chunks))
    by_area = sorted(chunks, key=lambda chunk: chunk[2])
    middle = by_area[len(by_area) // 4: len(by_area) * 3 // 4] or by_area
    ranked = sorted(middle, key=lambda chunk: debris_badness(chunk[1]))
    picks = ranked[:debris_count]
    for piece_index, (_, chunk_obj, _) in enumerate(picks):
        piece = chunk_obj.copy()
        piece.data = chunk_obj.data.copy()
        bpy.context.scene.collection.objects.link(piece)
        if options['solidify_cm'] > 0.0:
            modifier = piece.modifiers.new('Solidify', 'SOLIDIFY')
            modifier.thickness = options['solidify_cm'] * centimetre
            modifier.offset = -1.0
        bpy.ops.object.select_all(action='DESELECT')
        piece.select_set(True)
        bpy.context.view_layer.objects.active = piece
        bpy.ops.object.origin_set(type='ORIGIN_GEOMETRY', center='BOUNDS')
        piece.location = (0.0, 0.0, 0.0)
        export([piece], os.path.join(out_folder, f'{name}_Debris_{piece_index}.fbx'))
        bpy.data.objects.remove(piece, do_unlink=True)

    all_objects = [rest] + [chunk_obj for _, chunk_obj, _ in chunks]
    bpy.ops.object.select_all(action='DESELECT')
    for obj in all_objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = rest
    bpy.ops.object.join()
    joined = bpy.context.view_layer.objects.active
    joined.name = name
    joined.data.name = name
    uv_index = [layer.name for layer in joined.data.uv_layers].index('ChunkId')
    triangles_after = sum(len(polygon.vertices) - 2 for polygon in joined.data.polygons)
    for index, hull in enumerate(collision):
        hull.name = f'UCX_{name}_{index:02d}'
    export([joined] + collision, os.path.join(out_folder, name + '.fbx'))
    report = {'name': name, 'chunks': len(chunks), 'chunk_uv_channel': uv_index,
              'uv_layers': [layer.name for layer in joined.data.uv_layers],
              'slots': [m.name if m else None for m in joined.data.materials],
              'cut_slots': sorted(slots), 'fracture_slot': broken_slot, 'layer_z': layer_z, 'collision_hulls': len(collision),
              'triangles_before': triangles_before, 'triangles_after': triangles_after,
              'surface_area_m2': round(concrete_area * (0.01 if centimetre == 1.0 else 1.0) ** 2, 2),
              'debris_from_chunks': [chunk[0] for chunk in picks]}
    with open(os.path.join(out_folder, name + '_report.json'), 'w', encoding='utf-8') as handle:
        json.dump(report, handle, indent=1)
    print('FRACTURE_RESOURCE done', json.dumps(report))


main()
