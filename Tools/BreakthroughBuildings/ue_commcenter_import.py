"""Imports the Breakthrough Communication Center, design C Drehbett (a Python commandlet, or the UECP execute_python action).

Blender source, socket table and rebuild steps: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/GerBreakthroughBuildings/
CommunicationCenter/Model/README.md. Imports the main mesh (concrete, trim, team paint) into Mesh/, the turning array into Moving/,
the concrete's curvature map with the building's own instance MI_BF_CommCenter_Concrete, and makes the placement preview.
Creates only the building's own assets; the shared materials are read, never saved. Safe to rerun after a Blender rebuild.
"""
import json

import unreal

MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/GerBreakthroughBuildings/CommunicationCenter/Model/'
SHARED = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared'
HOME = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/BreakthroughCommCenter'
MAIN, ARRAY = 'SM_BF_CommCenter', 'SM_BF_CommCenter_Array'
FOLDER = {MAIN: HOME + '/Mesh', ARRAY: HOME + '/Moving'}
PREVIEW = MAIN + '_Preview'
PREVIEW_MATERIAL = '/Game/RTS_Survival/Blueprints/Buildings/ConstructionPreview/Materials/MI_ConstructionPrev'
CONCRETE = 'MI_BF_CommCenter_Concrete'
CURVATURE = 'T_BF_CommCenter_Curv'
# A copy of Model/SM_BF_CommCenter_Sockets.json: an open editor's Python may only read files inside the project.
SOCKETS = 'D:/UE5Projects/RTS_Survival/Source/Tools/BreakthroughBuildings/SM_BF_CommCenter_Sockets.json'
MATERIALS = dict(M_BF_SootedFortress_Concrete=f'{FOLDER[MAIN]}/{CONCRETE}', M_BF_Trim=SHARED + '/M_BF_Trim', M_BF_TeamPaint=SHARED + '/M_BF_TeamPaint',
                 M_BF_Crane_PaintedSteel=SHARED + '/M_BF_Crane_PaintedSteel', M_BF_Crane_WornSteel=SHARED + '/M_BF_Crane_WornSteel')
HULLS = {MAIN: 8, ARRAY: 0}
ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
ASSETS = unreal.EditorAssetLibrary
EDIT = unreal.MaterialEditingLibrary
MESHES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)


def save(obj):
    obj.modify()
    if not unreal.EditorLoadingAndSavingUtils.save_packages([obj.get_outermost()], False):
        raise RuntimeError('save failed ' + obj.get_path_name())
    package = obj.get_outermost().get_name()
    disk = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + package[len('/Game/'):] + '.uasset'
    if not unreal.Paths.file_exists(disk):    # a save can report success and still miss the disk
        raise RuntimeError('not on disk ' + disk)


def load(path):
    obj = unreal.load_asset(path)
    if obj is None:
        raise RuntimeError('missing asset ' + path)
    return obj


def run_task(filename, folder, name, options=None):
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = filename, folder, name
    task.automated, task.save, task.replace_existing = True, False, True
    if options:
        task.options = options
    ASSET_TOOLS.import_asset_tasks([task])
    return load(f'{folder}/{name}')


def concrete_instance():
    """The building's own child of the shared concrete, reading its curvature from the bake (SharedParts/bf_fields.py)."""
    tex = run_task(MODEL + CURVATURE + '.png', FOLDER[MAIN], CURVATURE)
    for key, value in dict(srgb=False, compression_settings=unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP,
                           mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, address_x=unreal.TextureAddress.TA_CLAMP,
                           address_y=unreal.TextureAddress.TA_CLAMP, filter=unreal.TextureFilter.TF_BILINEAR,
                           lod_group=unreal.TextureGroup.TEXTUREGROUP_WORLD, never_stream=True).items():
        tex.set_editor_property(key, value)
    save(tex)
    path = f'{FOLDER[MAIN]}/{CONCRETE}'
    if not ASSETS.does_asset_exist(path):
        ASSET_TOOLS.create_asset(CONCRETE, FOLDER[MAIN], unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi = load(path)
    EDIT.set_material_instance_parent(mi, load(SHARED + '/MI_BF_SootedFortress_UVTile'))
    EDIT.set_material_instance_static_switch_parameter_value(mi, 'BF_UseCurvatureMap', True)
    EDIT.set_material_instance_texture_parameter_value(mi, 'BF_CurvatureMap', tex)
    EDIT.update_material_instance(mi)
    save(mi)


def import_mesh(name):
    """Legacy FBX: Interchange drops UCX hulls and ignores FbxImportUI."""
    ui = unreal.FbxImportUI()
    for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                           mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(key, value)
    data = ui.get_editor_property('static_mesh_import_data')
    for key, value in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False,
                           normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        data.set_editor_property(key, value)
    return run_task(MODEL + name + '.FBX', FOLDER[name], name, ui)


def dress(mesh):
    for index, slot in enumerate(mesh.get_editor_property('static_materials')):
        slot_name = str(slot.get_editor_property('material_slot_name'))
        if slot_name not in MATERIALS:
            raise RuntimeError(f'no material for slot {slot_name} on {mesh.get_name()}')
        mesh.set_material(index, load(MATERIALS[slot_name]))    # setting it on the struct only changes a copy
    if MESHES.get_num_uv_channels(mesh, 0) != 2:
        raise RuntimeError(f'{mesh.get_name()} needs UVMap and LightMapUV')
    mesh.set_editor_property('light_map_coordinate_index', 1)


def set_sockets(mesh):
    """FBX empties arrive tilted by 90 degrees; the positions are right, the yaws come from the json."""
    rows = json.loads(open(SOCKETS, encoding='utf-8').read())
    for name, row in rows.items():
        socket = mesh.find_socket(name)
        if socket is None:
            raise RuntimeError('missing socket ' + name)
        socket.set_editor_property('relative_rotation', unreal.Rotator(roll=0, pitch=0, yaw=row['yaw']))
        socket.set_editor_property('relative_scale', unreal.Vector(1, 1, 1))
        where = socket.get_editor_property('relative_location')
        off = max(abs(where.x - row['location_cm'][0]), abs(where.y - row['location_cm'][1]), abs(where.z - row['location_cm'][2]))
        if off > 1.0:
            raise RuntimeError(f'socket {name} is {off:.1f} cm off the json')
    return rows


def make_preview():
    """Placement ghost for the truck: the main mesh with every slot on the construction preview material."""
    path = f'{FOLDER[MAIN]}/{PREVIEW}'
    if ASSETS.does_asset_exist(path):
        ASSETS.delete_asset(path)
    if ASSETS.duplicate_asset(f'{FOLDER[MAIN]}/{MAIN}', path) is None:
        raise RuntimeError('preview copy failed')
    mesh = load(path)
    for index in range(len(mesh.get_editor_property('static_materials'))):
        mesh.set_material(index, load(PREVIEW_MATERIAL))
    save(mesh)
    return mesh


def report(mesh, hulls):
    box = mesh.get_bounding_box()
    found = len(mesh.get_editor_property('body_setup').get_editor_property('agg_geom').get_editor_property('convex_elems'))
    slots = [(str(s.get_editor_property('material_slot_name')), mesh.get_material(i).get_name())
             for i, s in enumerate(mesh.get_editor_property('static_materials'))]
    print('RESULT', 'ok' if found == hulls else 'BAD HULLS', mesh.get_name(), 'tris', mesh.get_num_triangles(0), 'convex', found,
          'uv', MESHES.get_num_uv_channels(mesh, 0), 'bounds', [round(v) for v in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)], slots)


def main():
    concrete_instance()
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        meshes = {name: import_mesh(name) for name in (MAIN, ARRAY)}
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    for mesh in meshes.values():
        dress(mesh)
    rows = set_sockets(meshes[MAIN])
    for name, mesh in meshes.items():       # saved only once everything on it is right
        save(mesh)
        report(mesh, HULLS[name])
    report(make_preview(), HULLS[MAIN])
    for name in rows:
        s = meshes[MAIN].find_socket(name)
        p, r = s.get_editor_property('relative_location'), s.get_editor_property('relative_rotation')
        print('RESULT socket', name, [round(v, 1) for v in (p.x, p.y, p.z)], 'yaw', round(r.yaw, 1), 'tilt', round(abs(r.pitch) + abs(r.roll), 2))
    print('RESULT commcenter import done')


try:
    main()
except Exception as error:
    print('RESULT FAIL', repr(error))
    raise
