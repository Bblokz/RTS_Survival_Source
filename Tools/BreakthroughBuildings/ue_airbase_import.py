"""Imports the Breakthrough Airbase "Kuppelverdeck" (headless: ue_locked.sh; no GPU), 2026-12-23. Run ue_airbase_materials.py first.

Blender source and rebuild: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/GerBreakthroughBuildings/Airbase/Model/README.md
Mesh/  SM_BF_Airbase with hulls and sockets, _Bombs, _FieldSupply, _Lamps, _Preview (main + closed dome + stores as the ghost),
       and the concrete instance's curvature map and lamp pools.
Dome/  SK_BF_Airbase_Dome, its skeleton, four sequences and two montages on DefaultSlot, for UAirBaseAnimInstance.
Copy SM_BF_Airbase_Sockets.json and SM_BF_Airbase_Lamps.json next to this script after a rebuild (the editor's Python only opens files
inside the project). Safe to rerun: everything is imported over the same assets.
"""
import json

import unreal

MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/GerBreakthroughBuildings/Airbase/Model/'
TOOLS_DIR = 'D:/UE5Projects/RTS_Survival/Source/Tools/BreakthroughBuildings/'
SHARED = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared'
HOME = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/BreakthroughAirbase'
MESH, DOME = HOME + '/Mesh', HOME + '/Dome'
MAIN, SK = 'SM_BF_Airbase', 'SK_BF_Airbase_Dome'
MOVES = dict(Closed=2, Open=2, CloseToOpen=76, OpenToClose=67)
TEAM_SK = DOME + '/M_BF_TeamPaint_Skeletal'
MATERIALS = dict(M_BF_SootedFortress_Concrete=MESH + '/MI_BF_Airbase_Concrete', M_BF_Trim=SHARED + '/M_BF_Trim', M_BF_TeamPaint=SHARED + '/M_BF_TeamPaint',
                 M_BF_Airbase_Ochre=MESH + '/MI_BF_Airbase_Ochre', M_BF_Airbase_Glass=MESH + '/M_BF_Airbase_Glass', M_BF_Airbase_Steel=DOME + '/M_BF_Airbase_Steel',
                 M_BombAtlas='/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/BombMeshes/Mat/M_BombAtlas', M_BF_FieldSupply=SHARED + '/M_BF_FieldSupply',
                 M_BF_LampGlass=SHARED + '/M_BF_LampGlass', M_BF_LampBeacon=SHARED + '/M_BF_LampBeacon',
                 MI_ConstructionPrev='/Game/RTS_Survival/Blueprints/Buildings/ConstructionPreview/Materials/MI_ConstructionPrev')
TOOLS, ASSETS, MEL = unreal.AssetToolsHelpers.get_asset_tools(), unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
MESHES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)


def log(*parts):
    unreal.log('RESULT ' + ' '.join(str(p) for p in parts))


def save(obj):
    obj.modify()
    path = obj.get_path_name().split('.')[0]
    ok = unreal.EditorLoadingAndSavingUtils.save_packages([obj.get_outermost()], False)
    disk = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + path[len('/Game/'):] + '.uasset'
    if not ok or not unreal.Paths.file_exists(disk):
        raise RuntimeError('save failed ' + path)


def material(slot):
    key = next((k for k in sorted(MATERIALS, key=len, reverse=True) if slot.startswith(k)), None)
    mat = unreal.load_asset(MATERIALS[key]) if key else None
    if mat is None:
        raise RuntimeError('no material for slot ' + slot)
    return mat


def run_task(name, folder, ui, dest):
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = MODEL + name + '.FBX', folder, dest
    task.automated, task.save, task.replace_existing = True, False, True
    task.options = ui
    TOOLS.import_asset_tasks([task])


def static(name):
    ui = unreal.FbxImportUI()
    for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                           mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(key, value)
    data = ui.get_editor_property('static_mesh_import_data')
    for key, value in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False,
                           normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        data.set_editor_property(key, value)
    run_task(name, MESH, ui, name)
    mesh = unreal.load_asset(f'{MESH}/{name}')
    if mesh is None:
        raise RuntimeError('import made nothing: ' + name)
    for i, slot in enumerate(mesh.get_editor_property('static_materials')):
        mesh.set_material(i, material(str(slot.get_editor_property('material_slot_name'))))
    if MESHES.get_num_uv_channels(mesh, 0) >= 2:
        mesh.set_editor_property('light_map_coordinate_index', 1)
    return mesh


def sockets(mesh):
    rows = json.loads(open(TOOLS_DIR + MAIN + '_Sockets.json', encoding='utf-8').read())
    for name, row in rows.items():
        s = mesh.find_socket(name)
        if s is None:
            raise RuntimeError('missing socket ' + name)
        s.set_editor_property('relative_rotation', unreal.Rotator(roll=0, pitch=0, yaw=row['yaw']))    # FBX empties arrive tilted
        s.set_editor_property('relative_scale', unreal.Vector(1, 1, 1))
        at = s.get_editor_property('relative_location').to_tuple()
        off = max(abs(a - b) for a, b in zip(at, row['location_cm']))
        if off > 1.0:
            raise RuntimeError(f'socket {name} is {off:.1f} cm off the json')


def concrete_maps():
    mi = unreal.load_asset(MESH + '/MI_BF_Airbase_Concrete')
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = MODEL + 'T_BF_Airbase_Curv.png', MESH, 'T_BF_Airbase_Curv'
    task.automated, task.replace_existing, task.save = True, True, False
    TOOLS.import_asset_tasks([task])
    tex = unreal.load_asset(MESH + '/T_BF_Airbase_Curv')
    for key, value in dict(srgb=False, compression_settings=unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS,
                           address_x=unreal.TextureAddress.TA_CLAMP, address_y=unreal.TextureAddress.TA_CLAMP, filter=unreal.TextureFilter.TF_BILINEAR,
                           lod_group=unreal.TextureGroup.TEXTUREGROUP_WORLD, never_stream=True).items():
        tex.set_editor_property(key, value)
    save(tex)
    MEL.set_material_instance_static_switch_parameter_value(mi, 'BF_UseCurvatureMap', True)
    MEL.set_material_instance_texture_parameter_value(mi, 'BF_CurvatureMap', tex)
    import sys
    if TOOLS_DIR not in sys.path:
        sys.path.insert(0, TOOLS_DIR)
    import bf_ue_lamps
    count = bf_ue_lamps.apply_lamps(mi, TOOLS_DIR + MAIN + '_Lamps.json')
    MEL.update_material_instance(mi)
    save(mi)
    log('concrete instance: curvature map', tex.blueprint_get_size_x(), 'lamp pools', count)


def dome():
    # everything arrives in the Dome folder: mesh, skeleton and one sequence per take
    ui = unreal.FbxImportUI()
    for key, value in dict(import_mesh=True, import_as_skeletal=True, import_materials=False, import_textures=False, import_animations=True, create_physics_asset=False,
                           mesh_type_to_import=unreal.FBXImportType.FBXIT_SKELETAL_MESH, original_import_type=unreal.FBXImportType.FBXIT_SKELETAL_MESH).items():
        ui.set_editor_property(key, value)
    old = unreal.load_asset(f'{DOME}/{SK}_Skeleton')
    if old is not None:
        ui.set_editor_property('skeleton', old)
    data = ui.get_editor_property('skeletal_mesh_import_data')
    for key, value in dict(normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS, vertex_color_import_option=unreal.VertexColorImportOption.REPLACE,
                           use_t0_as_ref_pose=False, preserve_smoothing_groups=True).items():
        data.set_editor_property(key, value)
    anim = ui.get_editor_property('anim_sequence_import_data')
    anim.set_editor_property('animation_length', unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    anim.set_editor_property('remove_redundant_keys', False)
    run_task(SK, DOME, ui, SK)
    mesh = unreal.load_asset(f'{DOME}/{SK}')
    if not isinstance(mesh, unreal.SkeletalMesh):
        raise RuntimeError('no skeletal mesh')
    slots = []
    for s in mesh.get_editor_property('materials'):
        name = str(s.get_editor_property('material_slot_name'))
        mat = unreal.load_asset(TEAM_SK) if name.startswith('M_BF_TeamPaint') and ASSETS.does_asset_exist(TEAM_SK) else material(name)
        slots.append(unreal.SkeletalMaterial(material_interface=mat, material_slot_name=name))
    mesh.set_editor_property('materials', slots)
    skeleton = mesh.get_editor_property('skeleton')
    if skeleton.get_name() != SK + '_Skeleton':
        ASSETS.rename_asset(skeleton.get_path_name(), f'{DOME}/{SK}_Skeleton')
    save(skeleton)
    save(mesh)
    # sequences: <file>_Anim_Armature_<action> or similar -> A_AirbaseDome_*
    for path in ASSETS.list_assets(DOME, recursive=False):
        q = unreal.load_asset(path)
        if not isinstance(q, unreal.AnimSequence):
            continue
        key = next((k for k in sorted(MOVES, key=len, reverse=True) if q.get_name().endswith('A_AirbaseDome_' + k)), None)
        if key is None:
            raise RuntimeError('unknown sequence ' + q.get_name())
        target = f'{DOME}/A_AirbaseDome_{key}'
        if q.get_name() != 'A_AirbaseDome_' + key:
            if ASSETS.does_asset_exist(target):
                if not ASSETS.consolidate_assets(q, [unreal.load_asset(target)]):
                    raise RuntimeError('could not replace ' + target)
                if ASSETS.does_asset_exist(target):
                    ASSETS.delete_asset(target)
            if not ASSETS.rename_asset(q.get_path_name(), target):
                raise RuntimeError('could not rename to ' + target)
        q = unreal.load_asset(target)
        q.set_editor_property('interpolation', unreal.AnimInterpolationType.LINEAR)
        save(q)
    for key in ('CloseToOpen', 'OpenToClose'):
        path, seq = f'{DOME}/AM_AirbaseDome_{key}', unreal.load_asset(f'{DOME}/A_AirbaseDome_{key}')
        if not ASSETS.does_asset_exist(path):
            factory = unreal.AnimMontageFactory()
            factory.set_editor_property('source_animation', seq)
            factory.set_editor_property('target_skeleton', seq.get_editor_property('skeleton'))
            TOOLS.create_asset('AM_AirbaseDome_' + key, DOME, unreal.AnimMontage, factory)
        montage = unreal.load_asset(path)
        for prop in ('blend_in', 'blend_out'):  # the game has already put the hold pose of the end state under the montage: any blend would show it early
            blend = montage.get_editor_property(prop)
            blend.set_editor_property('blend_time', 0.0)
            montage.set_editor_property(prop, blend)
        save(montage)


def main():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        main_mesh = static(MAIN)
        sockets(main_mesh)
        save(main_mesh)
        for part in ('Bombs', 'FieldSupply', 'Lamps', 'Preview'):
            save(static(f'{MAIN}_{part}'))
        dome()
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    concrete_maps()
    log('IMPORT_DONE')


main()
