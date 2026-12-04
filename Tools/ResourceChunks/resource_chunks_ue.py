"""Unreal side of the resource chunk pipeline (run inside the editor's Python, 2026-12-04).

    exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/ResourceChunks/resource_chunks_ue.py', encoding='utf-8').read())
    install_chunks('/Game/.../SM_Crystals5', 'D:/.../ResourceChunks/SM_Crystals5/out', 'Crystal')

install_chunks puts the chunked geometry INTO the original mesh asset (same path), so every Blueprint, random mesh
pick, resource attachment and map placement gets the chunks without edits:
  1. fresh import of <Mesh>.fbx as <Mesh>_ChunkImport in <mesh folder>/Chunks (temporary);
  2. StaticMeshEditorSubsystem.set_lod_from_static_mesh(original, 0, import, 0, reuse slots by material): the original
     keeps its slots (matched by material), collision, sockets and settings; the cut faces get one appended slot;
  3. LOD1+ removed (chunk ids exist on LOD0 only), lightmap target kept off the chunk id channel;
  4. debris pieces imported as <Mesh>_Debris_<n> in Chunks, no collision, drawn with the masked slot materials;
  5. RTS.WallChunks.BuildLayoutFromMesh writes the UWallChunkLayout (chunk centres, areas, debris, masked materials).
The temporary import is deleted at the end. The source FBX the original was exported to sits next to the chunk FBX
(<Mesh>_Source.fbx) as the way back.
"""
import json
import unreal

EAL = unreal.EditorAssetLibrary
SMES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)

# Folder of each family's chunk materials (made by resource_chunk_materials.py): <slot material>_Chunks (masked),
# MI_<Family>_Fracture (masked cut faces) and MI_<Family>_FractureIntact (opaque cut faces while intact).
FAMILY_FOLDERS = {
    'Crystal': '/Game/RTS_Survival/Blueprints/Resources/Crystals/Chunks',
    'OreMetal': '/Game/RTS_Survival/Blueprints/Resources/Metal/OreMountains/Meshes/Chunks',
    'MetalScrap': '/Game/RTS_Survival/Blueprints/Resources/Metal/Meshes/Chunks',
}


def _masked_for(family, material):
    """Masked chunk copy of a slot material, '' when the family has none (that slot then keeps its material)."""
    if material is None:
        return ''
    path = f'{FAMILY_FOLDERS[family]}/{material.get_name()}_Chunks'
    return path if EAL.does_asset_exist(path) else ''


def _set_debris_materials(piece, family, source_materials, fracture_masked):
    for index, slot in enumerate(piece.static_materials):
        slot_name = str(slot.material_slot_name)
        masked = fracture_masked if slot_name == 'Fracture' else _masked_for(family, source_materials.get(slot_name))
        if masked:
            piece.set_material(index, unreal.load_asset(masked))


def _import_task(fbx, folder, name):
    task = unreal.AssetImportTask()
    task.filename = fbx
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    options = unreal.FbxImportUI()
    options.import_mesh = True
    options.import_materials = False
    options.import_textures = False
    options.import_as_skeletal = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    data = options.static_mesh_import_data
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    data.set_editor_property('generate_lightmap_u_vs', False)
    data.set_editor_property('build_nanite', False)
    task.options = options
    return task


def _slot_summary(mesh):
    return [(str(s.material_slot_name), s.material_interface.get_name() if s.material_interface else None)
            for s in mesh.static_materials]


def _rename_polygon_groups_to_slots(mesh):
    """The copied geometry keeps the import's polygon group names (the FBX material names); the wall chunk layout
    builder finds a triangle's slot by that name. Rename each group to the slot its render section draws with
    (section k = k-th polygon group) and rebuild, so the description matches the slots."""
    description = mesh.get_static_mesh_description(0)
    groups = description.get_polygon_group_count()
    if groups != mesh.get_num_sections(0):
        raise RuntimeError(f'{mesh.get_name()}: {groups} polygon groups vs {mesh.get_num_sections(0)} sections')
    slots = mesh.static_materials
    for group in range(groups):
        slot = SMES.get_lod_material_slot(mesh, 0, group)
        description.set_polygon_group_material_slot_name(unreal.PolygonGroupID(group),
                                                         slots[slot].get_editor_property('imported_material_slot_name'))
    mesh.build_from_static_mesh_descriptions([description], False, False)
    for group in range(groups):
        if SMES.get_lod_material_slot(mesh, 0, group) < 0:
            raise RuntimeError(f'{mesh.get_name()}: section {group} lost its slot after the rename')


def install_chunks(original_path, out_dir, family, chunk_folder=None):
    """family: 'Crystal', 'OreMetal' or 'MetalScrap' (picks the masked and fracture materials)."""
    fracture_material = unreal.load_asset(f'{FAMILY_FOLDERS[family]}/MI_{family}_FractureIntact')
    fracture_masked = f'{FAMILY_FOLDERS[family]}/MI_{family}_Fracture'
    original = unreal.load_asset(original_path)
    name = original.get_name()
    report = json.load(open(f'{out_dir}/{name}_report.json', encoding='utf-8'))
    uv = report['chunk_uv_channel']
    folder = chunk_folder or original_path.rsplit('/', 1)[0] + '/Chunks'
    import_name = name + '_ChunkImport'
    debris_count = len(report['debris_from_chunks'])
    tasks = [_import_task(f'{out_dir}/{name}.fbx', folder, import_name)]
    tasks += [_import_task(f'{out_dir}/{name}_Debris_{i}.fbx', folder, f'{name}_Debris_{i}') for i in range(debris_count)]
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    imported = unreal.load_asset(f'{folder}/{import_name}')
    if imported is None:
        raise RuntimeError('import failed: ' + name)
    # Slot materials: originals by name of the FBX slot (the fracture tool names slots after the source materials),
    # the cut faces get the fracture material so they map onto a slot of their own.
    source_materials = {m.material_interface.get_name(): m.material_interface for m in original.static_materials
                        if m.material_interface}
    for index, slot in enumerate(imported.static_materials):
        slot_name = str(slot.material_slot_name)
        if slot_name == 'Fracture':
            imported.set_material(index, fracture_material)
        elif slot_name in source_materials:
            imported.set_material(index, source_materials[slot_name])
    slots_before = _slot_summary(original)
    tris_before = original.get_num_triangles(0)
    lightmap_before = original.get_editor_property('light_map_coordinate_index')
    SMES.remove_lods(original)
    result = SMES.set_lod_from_static_mesh(original, 0, imported, 0, True)
    if result < 0:
        raise RuntimeError('set_lod_from_static_mesh failed for ' + name)
    # Name the appended slot Fracture (it came in under the import's slot name). A cut without caps (cap=0) has no
    # Fracture faces and so no appended slot.
    materials = list(original.static_materials)
    fracture_index = next((i for i, m in enumerate(materials) if m.material_interface == fracture_material), -1)
    if fracture_index >= 0:
        materials[fracture_index].set_editor_property('material_slot_name', 'Fracture')
        original.set_editor_property('static_materials', materials)
    _rename_polygon_groups_to_slots(original)
    # Keep generated lightmap UVs off the chunk id channel: they go one channel above it.
    build = SMES.get_lod_build_settings(original, 0)
    if build.generate_lightmap_u_vs and build.destination_lightmap_index <= uv:
        build.destination_lightmap_index = uv + 1
        SMES.set_lod_build_settings(original, 0, build)
        original.set_editor_property('light_map_coordinate_index', uv + 1)
    elif lightmap_before == uv:
        original.set_editor_property('light_map_coordinate_index', 0)
    nanite = original.get_editor_property('nanite_settings')
    if nanite.enabled:
        nanite.enabled = False
        original.set_editor_property('nanite_settings', nanite)
    EAL.save_loaded_asset(original, False)
    debris_paths = []
    for index in range(debris_count):
        path = f'{folder}/{name}_Debris_{index}'
        piece = unreal.load_asset(path)
        if piece:
            SMES.remove_collisions(piece)
            _set_debris_materials(piece, family, source_materials, fracture_masked)
            EAL.save_loaded_asset(piece, False)
            debris_paths.append(path)
    slots_after = _slot_summary(original)
    chunk_slots = list(range(len(slots_after)))
    damaged = [fracture_masked if index == fracture_index else _masked_for(family, slot.material_interface)
               for index, slot in enumerate(original.static_materials)]
    command = (f"RTS.WallChunks.BuildLayoutFromMesh Mesh={original_path} Slots={'|'.join(str(s) for s in chunk_slots)} "
               f"Debris={'|'.join(debris_paths)} Damaged={'|'.join(p or 'None' for p in damaged)} UvChannel={uv}")
    unreal.SystemLibrary.execute_console_command(None, command)
    EAL.delete_asset(f'{folder}/{import_name}')
    print('RESOURCE_CHUNKS', name, 'tris', tris_before, '->', original.get_num_triangles(0), 'lods',
          original.get_num_lods(), 'uv', uv, 'lightmap', original.get_editor_property('light_map_coordinate_index'),
          'slots', slots_before, '->', slots_after, 'debris', len(debris_paths))
    return original, debris_paths, fracture_index
