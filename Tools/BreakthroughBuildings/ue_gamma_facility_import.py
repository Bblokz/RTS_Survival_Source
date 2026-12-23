"""Imports the Breakthrough Gamma Facility, design D Statorring (headless commandlet with -nullrhi, or UECP execute_python).

Blender source and rebuild steps: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/GerBreakthroughBuildings/GammaFacility/
Model/README.md. Makes, all in HOME and safe to rerun after a Blender rebuild:
- T_BF_GammaElectric_*, M_BF_GammaElectric: worn copper and glazed porcelain;
- SM_BF_GammaFacility (16 UCX hulls, 10 sockets), _Core (crystals on socket Core), _Lamps (at the actor origin), _Preview (placement ghost);
- MI_BF_GammaFacility_Concrete with the baked curvature and lamp-light maps.
Only read here, never changed: the shared concrete instance, M_BF_Trim, M_BF_TeamPaint, the lamp materials, M_Radixite_Solar_Pannel (the
Strike Gamma Facility's own solar panel) and MI_Crystal1.
The jsons are copies of Model/*.json next to this script (the editor's Python only opens files inside the project).
"""
import json
import sys

import unreal

TOOLS = 'D:/UE5Projects/RTS_Survival/Source/Tools/BreakthroughBuildings/'
sys.path.insert(0, TOOLS)
import bf_ue_lamps  # noqa: E402

MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/GerBreakthroughBuildings/GammaFacility/Model/'
SHARED = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared'
CHILD = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints'
HOME = CHILD + '/BreakthroughGammaFacility/Mesh'
MAIN = 'SM_BF_GammaFacility'
PREVIEW_MATERIAL = '/Game/RTS_Survival/Blueprints/Buildings/ConstructionPreview/Materials/MI_ConstructionPrev'
CONCRETE = HOME + '/MI_BF_GammaFacility_Concrete'
ELECTRIC = HOME + '/M_BF_GammaElectric'
MATERIALS = dict(
    M_BF_SootedFortress_Concrete=CONCRETE, M_BF_Trim=SHARED + '/M_BF_Trim', M_BF_TeamPaint=SHARED + '/M_BF_TeamPaint',
    M_Radixite_Solar_Pannel=CHILD + '/GerEco/OpelBlitz_RadiationAbsorber/RadAbs_Meshes/FlatSolar_ElecPack/M_Radixite_Solar_Pannel',
    M_BF_GammaElectric=ELECTRIC, MI_Crystal1='/Game/RTS_Survival/Blueprints/Resources/Crystals/Textures/MI_Crystal1',
    **bf_ue_lamps.MATERIALS)
EXPECT = json.loads(open(f'{TOOLS}{MAIN}_Expect.json', encoding='utf-8').read())     # triangles, hulls, slots per mesh, from the Blender build
ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
ASSETS = unreal.EditorAssetLibrary
EDIT = unreal.MaterialEditingLibrary
MESHES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)


def load(path):
    obj = unreal.load_asset(path)
    if obj is None:
        raise RuntimeError('missing ' + path)
    return obj


def save(obj):
    path = obj.get_path_name().split('.')[0]
    if not path.startswith(HOME + '/'):
        raise RuntimeError('refusing to save outside this building: ' + path)
    obj.modify()
    if not unreal.EditorLoadingAndSavingUtils.save_packages([obj.get_outermost()], False):
        raise RuntimeError('save failed ' + path)
    disk = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + path[len('/Game/'):] + '.uasset'
    if not unreal.Paths.file_exists(disk):    # a save can report success and still miss the disk
        raise RuntimeError('not on disk ' + disk)


def run_import(filename, name, options=None):
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path = HOME
    task.destination_name = name
    task.automated = True
    task.save = False    # AssetImportTask(save=True) silently misses the disk here
    task.replace_existing = True
    if options:
        task.options = options
    ASSET_TOOLS.import_asset_tasks([task])
    return load(f'{HOME}/{name}')


# ---------------------------------------------------------------------------------------------- textures and materials
def texture(name, kind):
    tex = run_import(f'{MODEL}Textures/{name}.png', name)
    settings = unreal.TextureCompressionSettings
    if kind == 'map':               # LightMapUV data: exact 8-bit values, no mips (they would average neighbouring charts), clamped
        rows = dict(srgb=False, compression_settings=settings.TC_VECTOR_DISPLACEMENTMAP, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS,
                    address_x=unreal.TextureAddress.TA_CLAMP, address_y=unreal.TextureAddress.TA_CLAMP, filter=unreal.TextureFilter.TF_BILINEAR,
                    lod_group=unreal.TextureGroup.TEXTUREGROUP_WORLD, never_stream=True)
    else:
        rows = dict(color=dict(srgb=True, compression_settings=settings.TC_DEFAULT), masks=dict(srgb=False, compression_settings=settings.TC_MASKS),
                    normal=dict(srgb=False, compression_settings=settings.TC_NORMALMAP, lod_group=unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP))[kind]
    for key, value in rows.items():
        tex.set_editor_property(key, value)
    save(tex)
    return tex


def electric_material():
    """Copper and porcelain share one sheet: base colour, normal, ORM. Made once; a rerun only refreshes the textures."""
    maps = {suffix: texture('T_BF_GammaElectric_' + suffix, kind) for suffix, kind in (('BaseColor', 'color'), ('ORM', 'masks'), ('NormalDX', 'normal'))}
    if ASSETS.does_asset_exist(ELECTRIC):
        return load(ELECTRIC)
    mat = ASSET_TOOLS.create_asset(ELECTRIC.rsplit('/', 1)[1], HOME, unreal.Material, unreal.MaterialFactoryNew())
    sampler, prop = unreal.MaterialSamplerType, unreal.MaterialProperty
    for row, (suffix, kind, links) in enumerate((
            ('BaseColor', sampler.SAMPLERTYPE_COLOR, (('RGB', prop.MP_BASE_COLOR),)),
            ('ORM', sampler.SAMPLERTYPE_MASKS, (('R', prop.MP_AMBIENT_OCCLUSION), ('G', prop.MP_ROUGHNESS), ('B', prop.MP_METALLIC))),
            ('NormalDX', sampler.SAMPLERTYPE_NORMAL, (('RGB', prop.MP_NORMAL),)))):
        node = EDIT.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -500, -300 + 300 * row)
        node.set_editor_property('texture', maps[suffix])
        node.set_editor_property('sampler_type', kind)
        for output, target in links:
            if not EDIT.connect_material_property(node, output, target):
                raise RuntimeError(f'link failed {suffix} {output}')
    EDIT.recompile_material(mat)
    save(mat)
    return mat


def concrete_instance():
    if not ASSETS.does_asset_exist(CONCRETE):
        ASSET_TOOLS.create_asset(CONCRETE.rsplit('/', 1)[1], HOME, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi = load(CONCRETE)
    EDIT.set_material_instance_parent(mi, load(SHARED + '/MI_BF_SootedFortress_UVTile'))
    pools = bf_ue_lamps.apply_lamps(mi, f'{TOOLS}{MAIN}_Lamps.json')
    lamp_scale = json.loads(open(f'{TOOLS}T_BF_GammaFacility_Fields.json', encoding='utf-8').read())['lamp_scale']
    for switch, parameter, name in (('BF_UseCurvatureMap', 'BF_CurvatureMap', 'T_BF_GammaFacility_Curv'), ('BF_UseBakedFields', 'BF_FieldsMap', 'T_BF_GammaFacility_Fields')):
        EDIT.set_material_instance_static_switch_parameter_value(mi, switch, True)
        EDIT.set_material_instance_texture_parameter_value(mi, parameter, texture(name, 'map'))
    EDIT.set_material_instance_scalar_parameter_value(mi, 'BF_FieldsLampScale', lamp_scale)
    EDIT.update_material_instance(mi)
    save(mi)
    print('RESULT concrete', mi.get_editor_property('parent').get_name(), 'lamp pools', pools, 'lamp scale', round(lamp_scale, 3), 'switches',
          {s: EDIT.get_material_instance_static_switch_parameter_value(mi, s) for s in ('BF_UseLampPools', 'BF_UseCurvatureMap', 'BF_UseBakedFields', 'BF_UseBakedSurface')},
          'maps', [EDIT.get_material_instance_texture_parameter_value(mi, p).get_name() for p in ('BF_CurvatureMap', 'BF_FieldsMap')])


# ---------------------------------------------------------------------------------------------- meshes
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
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        mesh = run_import(f'{MODEL}{name}.FBX', name, ui)
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    for index, slot in enumerate(mesh.get_editor_property('static_materials')):
        slot_name = str(slot.get_editor_property('material_slot_name'))
        key = next((k for k in sorted(MATERIALS, key=len, reverse=True) if slot_name.startswith(k)), None)
        if key is None:
            raise RuntimeError(f'no material for slot {slot_name} on {name}')
        mesh.set_material(index, load(MATERIALS[key]))    # setting it on the struct only changes a copy
    if MESHES.get_num_uv_channels(mesh, 0) < 2:
        raise RuntimeError('no LightMapUV on ' + name)
    mesh.set_editor_property('light_map_coordinate_index', 1)
    return mesh


def set_sockets(mesh):
    """FBX empties arrive tilted by 90 degrees; the positions are right, the yaws come from the json."""
    rows = json.loads(open(f'{TOOLS}{MAIN}_Sockets.json', encoding='utf-8').read())
    for name, row in rows.items():
        socket = mesh.find_socket(name)
        if socket is None:
            raise RuntimeError('missing socket ' + name)
        socket.set_editor_property('relative_rotation', unreal.Rotator(roll=0, pitch=0, yaw=row['yaw']))
        socket.set_editor_property('relative_scale', unreal.Vector(1, 1, 1))
        where = socket.get_editor_property('relative_location')
        off = max(abs(a - b) for a, b in zip((where.x, where.y, where.z), row['location_cm']))
        if off > 1.0:
            raise RuntimeError(f'socket {name} is {off:.1f} cm off the json')
    return rows


def make_preview():
    """Placement ghost: the main mesh with every slot on the construction preview material."""
    path = f'{HOME}/{MAIN}_Preview'
    if ASSETS.does_asset_exist(path):
        ASSETS.delete_asset(path)
    if ASSETS.duplicate_asset(f'{HOME}/{MAIN}', path) is None:
        raise RuntimeError('preview copy failed')
    mesh = load(path)
    for index in range(len(mesh.get_editor_property('static_materials'))):
        mesh.set_material(index, load(PREVIEW_MATERIAL))
    save(mesh)


def read_back():
    ok = True
    for name in (MAIN, MAIN + '_Core', MAIN + '_Lamps', MAIN + '_Preview'):
        mesh = load(f'{HOME}/{name}')
        body = mesh.get_editor_property('body_setup')
        hulls = len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else 0
        slots = {str(s.get_editor_property('material_slot_name')): mesh.get_material(i).get_path_name().split('.')[0]
                 for i, s in enumerate(mesh.get_editor_property('static_materials'))}
        want = EXPECT.get(name, EXPECT[MAIN])
        good = mesh.get_num_triangles(0) == want['tris'] and hulls == want['hulls'] and len(slots) in (want['slots'], 3 if name.endswith('_Lamps') else 0)     # the lamp kit's beacon slot may stay, unused
        if name in EXPECT:
            good &= all(any(s.startswith(k) and p == MATERIALS[k] for k in MATERIALS) for s, p in slots.items())
        else:
            good &= set(slots.values()) == {PREVIEW_MATERIAL}
        box = mesh.get_bounding_box()
        if name in (MAIN, MAIN + '_Preview'):       # footprint 9.2 x 9.43 m round the origin, foot 0.4 m deep, 6.94 m high
            good &= all(abs(a - b) < 1.5 for a, b in zip((box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z), (-460, -471.5, -40, 460, 471.5, 694.3)))
        ok &= good
        print('RESULT', 'ok' if good else 'BAD', name, 'tris', mesh.get_num_triangles(0), 'hulls', hulls, 'uv', MESHES.get_num_uv_channels(mesh, 0),
              'lightmap index', mesh.get_editor_property('light_map_coordinate_index'), 'bounds',
              [round(v, 1) for v in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)], 'slots', {k: v.rsplit('/', 1)[1] for k, v in slots.items()})
    rows = json.loads(open(f'{TOOLS}{MAIN}_Sockets.json', encoding='utf-8').read())
    for name in (MAIN, MAIN + '_Preview'):
        mesh = load(f'{HOME}/{name}')
        for key, row in rows.items():
            s = mesh.find_socket(key)
            at, rot = s.get_editor_property('relative_location'), s.get_editor_property('relative_rotation')
            good = max(abs(a - b) for a, b in zip((at.x, at.y, at.z), row['location_cm'])) < 1 and abs((rot.yaw - row['yaw'] + 180) % 360 - 180) < 0.1 \
                and abs(rot.pitch) < 0.1 and abs(rot.roll) < 0.1
            ok &= good
            if name == MAIN:
                print('RESULT', 'ok' if good else 'BAD', 'socket', key, [round(v, 1) for v in (at.x, at.y, at.z)], 'yaw', round(rot.yaw, 1))
    prop, mat, mi = unreal.MaterialProperty, load(ELECTRIC), load(CONCRETE)
    wired = {}
    for label, target in dict(base=prop.MP_BASE_COLOR, normal=prop.MP_NORMAL, metallic=prop.MP_METALLIC, roughness=prop.MP_ROUGHNESS, ao=prop.MP_AMBIENT_OCCLUSION).items():
        node = EDIT.get_material_property_input_node(mat, target)
        wired[label] = (node.get_editor_property('texture').get_name(), EDIT.get_material_property_input_node_output_name(mat, target)) if node else None
    good = all(wired.values())
    ok &= good
    print('RESULT', 'ok' if good else 'BAD', 'copper and porcelain material', wired)
    switches = {s: EDIT.get_material_instance_static_switch_parameter_value(mi, s) for s in ('BF_UseLampPools', 'BF_UseCurvatureMap', 'BF_UseBakedFields', 'BF_UseBakedSurface')}
    maps = [EDIT.get_material_instance_texture_parameter_value(mi, p).get_name() for p in ('BF_CurvatureMap', 'BF_FieldsMap')]
    good = all(switches.values()) and maps == ['T_BF_GammaFacility_Curv', 'T_BF_GammaFacility_Fields']
    ok &= good
    print('RESULT', 'ok' if good else 'BAD', 'concrete instance', mi.get_editor_property('parent').get_name(), switches, maps)
    print('RESULT GAMMA IMPORT', 'PASS' if ok else 'FAIL')


def main():
    electric_material()
    concrete_instance()
    mesh = import_mesh(MAIN)
    set_sockets(mesh)
    save(mesh)
    for part in ('_Core', '_Lamps'):
        save(import_mesh(MAIN + part))
    make_preview()
    read_back()


if globals().get('VERIFY_ONLY'):      # ue_gamma_facility_verify.py: a fresh process reads the saved files
    read_back()
else:
    main()
