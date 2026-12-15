"""MG tower (replaces the Twin MG 42 pit; design A Schraegmast): imports the tower mesh and the triple MG 42 gun.

Sources (Blender 5, D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/GerDefenses/MGTower/Model/) are copied to
Saved/MGTower/ first, because the editor's Python only reads project files:
  SM_GerMGTower.fbx              tower, 3 slots = the HQ flak position's (M_GerRadar, M_PantherII_Sheets,
                                 M_GerSandBagScaffold_Atlas), UCX collision; socket MG on the deck (gun stands there)
  SK_GerMGTower_TripleMG42.fbx   gun on the DShK pit skeleton (AnimBp_DShKPit and the DShK crew animations drive it);
                                 sockets Muzzle_L / Muzzle_R are added to the mesh (Muzzle and PitOrigin come from the
                                 skeleton)

Run headless: run_mgtower.sh import  (UnrealEditor-Cmd -run=pythonscript). Prints MGTOWER_IMPORT lines.
"""
import json
import os

import unreal

ROOT = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/MGTower'
MESH_DIR = ROOT + '/Meshes'
SOURCE = 'D:/UE5Projects/RTS_Survival/Saved/MGTower'
TOWER = 'SM_GerMGTower'
GUN = 'SK_GerMGTower_TripleMG42'
FLAK_POSITION = ('/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/HQ/HQFlakDefense/BM/'
                 'SM_Ger_Bxp_HQFlakPosition_BuildingMesh')
DSHK_GUN = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit/Meshes/SK_DShKPit_Gun'
DSHK_BASE_ANIM = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusDShKPit/Anims/Anim_DShKPit_Base'
WEAPON_MATERIAL = '/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/MMaterial/MM_Ger_Infantry_Weapons_Inst'

eal = unreal.EditorAssetLibrary
# The legacy FBX importer honours FbxImportUI (skeleton, UCX_ hulls); Interchange ignores those options.
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')


def log(*parts):
    unreal.log('MGTOWER_IMPORT ' + ' '.join(str(p) for p in parts))


def _task(filename, name, options):
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', filename)
    task.set_editor_property('destination_path', MESH_DIR)
    task.set_editor_property('destination_name', name)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('automated', True)
    task.set_editor_property('save', False)
    task.set_editor_property('options', options)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])


def _static_options():
    options = unreal.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    options.import_mesh = True
    options.import_as_skeletal = False
    options.import_materials = False
    options.import_textures = False
    data = options.static_mesh_import_data
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    data.set_editor_property('generate_lightmap_u_vs', True)
    data.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    return options


def _skeletal_options(skeleton):
    options = unreal.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    options.import_mesh = True
    options.import_as_skeletal = True
    options.import_animations = False
    options.import_materials = False
    options.import_textures = False
    options.skeleton = skeleton
    options.create_physics_asset = False
    data = options.skeletal_mesh_import_data
    data.set_editor_property('import_morph_targets', False)
    data.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    return options


def flak_materials():
    flak = unreal.load_asset(FLAK_POSITION)
    return [s.material_interface for s in flak.static_materials]


def _master(material):
    while isinstance(material, unreal.MaterialInstance):
        material = material.get_editor_property('parent')
    return material


def import_tower():
    _task(f'{SOURCE}/{TOWER}.fbx', TOWER, _static_options())
    path = f'{MESH_DIR}/{TOWER}'
    mesh = unreal.load_asset(path)
    materials = flak_materials()
    for index in range(len(mesh.static_materials)):
        mesh.set_material(index, materials[index])
    mesh.set_editor_property('allow_cpu_access', True)      # field defense footprint reads the triangles
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)
    info = json.load(open(f'{SOURCE}/mgtower_info.json'))
    for name, location in info['sockets'].items():
        socket = mesh.find_socket(name)
        if not socket:
            socket = unreal.StaticMeshSocket(mesh)
            mesh.add_socket(socket)
        socket.set_editor_property('socket_name', name)
        socket.set_editor_property('relative_location', unreal.Vector(location[0], -location[1], location[2]))
        socket.set_editor_property('relative_rotation', unreal.Rotator(0.0, 0.0, 0.0))
    body = mesh.get_editor_property('body_setup')
    geom = body.get_editor_property('agg_geom')
    convex = [len(geom.get_editor_property(k)) for k in ('convex_elems', 'box_elems', 'sphyl_elems', 'sphere_elems')]
    log('tower slots', [str(s.material_slot_name) for s in mesh.static_materials],
        [m.get_name() for m in materials], 'tris', mesh.get_num_triangles(0), 'convex', convex,
        'bounds', mesh.get_bounding_box(), 'saved', eal.save_asset(path, only_if_is_dirty=False))


def _component_transform(sequence, bone, parents):
    transform = unreal.AnimationLibrary.get_bone_pose_for_time(sequence, bone, 0.0, False)
    parent = parents.get(bone)
    while parent:
        transform = transform.multiply(unreal.AnimationLibrary.get_bone_pose_for_time(sequence, parent, 0.0, False))
        parent = parents.get(parent)
    return transform


def import_gun():
    skeleton = unreal.load_asset(DSHK_GUN).get_editor_property('skeleton')
    _task(f'{SOURCE}/{GUN}.fbx', GUN, _skeletal_options(skeleton))
    path = f'{MESH_DIR}/{GUN}'
    mesh = unreal.load_asset(path)
    flak = flak_materials()
    wanted = [unreal.load_asset(WEAPON_MATERIAL), flak[0], flak[1]]
    materials = mesh.get_editor_property('materials')
    for entry, material in zip(materials, wanted):
        entry.set_editor_property('material_interface', material)
    mesh.set_editor_property('materials', materials)
    for material in wanted:
        master = _master(material)
        if not master.get_editor_property('used_with_skeletal_mesh'):
            # Usage flag only (no shader change): lets the existing material render on the skinned gun in cooked builds.
            needs_recompile = unreal.MaterialEditingLibrary.set_material_usage(
                master, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
            eal.save_asset(master.get_path_name().split('.')[0], only_if_is_dirty=False)
        log('gun material', material.get_name(), 'master', master.get_name(), 'skeletal usage',
            master.get_editor_property('used_with_skeletal_mesh'))
    # Muzzle_L / Muzzle_R on the Gun bone, bone-relative (as ue_dshkpit_import.print_socket_transforms).
    info = json.load(open(f'{SOURCE}/mgtower_gun_info.json'))
    sequence = unreal.load_asset(DSHK_BASE_ANIM)
    gun_component = _component_transform(sequence, 'Gun', {'Traverse': 'Root', 'Elevation': 'Traverse',
                                                            'Gun': 'Elevation'})
    for name in ('Muzzle_L', 'Muzzle_R'):
        x, y, z = info['muzzles_on_Gun'][name]
        desired = unreal.Transform(unreal.Vector(x, -y, z), unreal.Rotator(0.0, 0.0, 0.0), unreal.Vector(1, 1, 1))
        relative = desired.multiply(gun_component.inverse())
        # SkeletalMeshSocket.socket_name is read-only from Python; the project's editor helper sets it.
        ok = unreal.AircraftCannonPodsEditorLibrary.set_skeletal_mesh_socket(
            mesh, name, 'Gun', relative.translation, relative.rotation.rotator())
        log('socket', name, ok, relative.translation, relative.rotation.rotator())
    muzzle = mesh.find_socket('Muzzle')
    log('skeleton Muzzle', muzzle.get_editor_property('relative_location') if muzzle else None,
        muzzle.get_editor_property('relative_rotation') if muzzle else None)
    log('gun skeleton', mesh.get_editor_property('skeleton').get_path_name(), 'saved',
        eal.save_asset(path, only_if_is_dirty=False))


STEPS = os.environ.get('MGTOWER_STEPS', 'tower,gun').split(',')
if 'tower' in STEPS:
    import_tower()
if 'gun' in STEPS:
    import_gun()
log('done')
