"""Imports the Steppe field trench kit of SK_Kursk (woven willow walls, turf parapet; 2026-12-22) and makes its spline tool.

Fork of FieldTrenches/ue_sov_field_trench_import.py: same pieces, ports, cargo_N sockets and mesh settings
(FieldTrenchLayout::GetPieceMeshPath(Piece, EFieldTrenchKit::Steppe)). steppe_field_trench_kit.json is a copy of the Blender
Exports manifest: copy it again after regenerating the kit. A mesh that exists is deleted and imported fresh, because an
import over a mesh that has an LOD group saves empty LODs. Run in the editor through ku_cmd.py.
"""
import json

import unreal

BLENDER_ROOT = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Kursk/FieldTrenches'
BLENDER_EXPORTS = BLENDER_ROOT + '/Exports'
MANIFEST = 'D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/Kursk/Trench/steppe_field_trench_kit.json'
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Trenches/SteppeFieldTrench'
MESH_DIR = ROOT + '/Meshes'
TEXTURE_DIR = ROOT + '/Textures'
MATERIAL_DIR = ROOT + '/Materials'
WOOD_MATERIAL = MATERIAL_DIR + '/M_SteppeFieldTrench'
SANDBAG_MATERIAL = '/Game/SandBagPack/Materials/MI_Rus_SandBag_01'
# 2026-11-12: the earth bank slot shares the German kit's material (landscape RVT colour).
BANK_MATERIAL = '/Game/RTS_Survival/Blueprints/Environment/Trenches/FieldTrench/Materials/M_FieldTrench_Bank'
MATERIALS = {'SteppeTrench_Wood': WOOD_MATERIAL, 'RL_Sandbag': SANDBAG_MATERIAL, 'FieldTrench_Bank': BANK_MATERIAL}
WOOD_ROUGHNESS = 0.85
WOOD_BRIGHTNESS = 1.25
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary

try:
    STEPS
except NameError:
    STEPS = ['textures', 'material', 'meshes', 'ramps', 'report', 'blueprint']


def import_textures():
    for name, is_normal in (('T_SteppeFieldTrench_D', False), ('T_SteppeFieldTrench_N', True)):
        task = unreal.AssetImportTask()
        task.filename = f'{BLENDER_ROOT}/Textures/{name}.png'
        task.destination_path = TEXTURE_DIR
        task.destination_name = name
        task.automated = True
        task.replace_existing = True
        task.save = False
        asset_tools.import_asset_tasks([task])
        texture = unreal.load_asset(f'{TEXTURE_DIR}/{name}')
        if is_normal:
            texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
            texture.set_editor_property('srgb', False)
            texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP)
        else:
            texture.set_editor_property('srgb', True)
            texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
        print('STEPPETRENCH_TEXTURE', name, 'saved', eal.save_loaded_asset(texture, False))


def make_material():
    if eal.does_asset_exist(WOOD_MATERIAL):
        material = unreal.load_asset(WOOD_MATERIAL)
        mel.delete_all_material_expressions(material)
    else:
        material = asset_tools.create_asset('M_SteppeFieldTrench', MATERIAL_DIR, unreal.Material,
                                            unreal.MaterialFactoryNew())
    diffuse = mel.create_material_expression(material, unreal.MaterialExpressionTextureSample, -500, -100)
    diffuse.set_editor_property('texture', unreal.load_asset(TEXTURE_DIR + '/T_SteppeFieldTrench_D'))
    normal = mel.create_material_expression(material, unreal.MaterialExpressionTextureSample, -500, 250)
    normal.set_editor_property('texture', unreal.load_asset(TEXTURE_DIR + '/T_SteppeFieldTrench_N'))
    normal.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    roughness = mel.create_material_expression(material, unreal.MaterialExpressionConstant, -250, 120)
    roughness.set_editor_property('r', WOOD_ROUGHNESS)
    # Brightness lifts the silvered logs against the dark Soviet bags; tune it per map in a material instance.
    brightness = mel.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -500, -250)
    brightness.set_editor_property('parameter_name', 'Brightness')
    brightness.set_editor_property('default_value', WOOD_BRIGHTNESS)
    lifted = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -250, -100)
    mel.connect_material_expressions(diffuse, 'RGB', lifted, 'A')
    mel.connect_material_expressions(brightness, '', lifted, 'B')
    mel.connect_material_property(lifted, '', unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(normal, 'RGB', unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(roughness, '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(material)
    print('STEPPETRENCH_MATERIAL saved', eal.save_loaded_asset(material, False))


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
    # The bank's fresh-spoil (R) and foot-blend (G) masks are vertex colours.
    data.set_editor_property('vertex_color_import_option', unreal.VertexColorImportOption.REPLACE)
    return options


def fix_sockets(mesh, record):
    """Pure-yaw socket rotations from the manifest; raises when a socket is missing or misplaced."""
    for entry in record['sockets']:
        socket = mesh.find_socket(entry['name'])
        if socket is None:
            raise RuntimeError(f"{record['name']}: socket {entry['name']} missing after import")
        x, y, z = entry['location']
        location = socket.relative_location
        error = max(abs(location.x - x), abs(location.y + y), abs(location.z - z))
        if error > 0.05:
            raise RuntimeError(f"{record['name']} {entry['name']}: at {location}, expected ({x}, {-y}, {z})")
        socket.set_editor_property('relative_rotation', unreal.Rotator(roll=0.0, pitch=0.0, yaw=-entry['yaw']))
        socket.set_editor_property('relative_scale', unreal.Vector(1.0, 1.0, 1.0))
    mesh.modify()


def import_meshes():
    with open(MANIFEST) as handle:
        records = json.load(handle)['pieces']
    for record in records:
        name = record['name']
        if eal.does_asset_exist(f'{MESH_DIR}/{name}'):
            eal.delete_asset(f'{MESH_DIR}/{name}')
        task = unreal.AssetImportTask()
        task.filename = f'{BLENDER_EXPORTS}/{name}.fbx'
        task.destination_path = MESH_DIR
        task.destination_name = name
        task.automated = True
        task.replace_existing = True
        task.save = False
        task.options = _static_options()
        asset_tools.import_asset_tasks([task])
        mesh = unreal.load_asset(f'{MESH_DIR}/{name}')
        if mesh is None:
            raise RuntimeError('Import produced nothing for ' + name)
        for index, slot in enumerate(mesh.static_materials):
            target = MATERIALS.get(str(slot.material_slot_name))
            if target:
                mesh.set_material(index, unreal.load_asset(target))
        body = mesh.get_editor_property('body_setup')
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        mesh.set_editor_property('lod_group', 'LargeProp')
        fix_sockets(mesh, record)
        import sys
        sys.path.append('D:/UE5Projects/RTS_Survival/Source/Tools/FieldTrenches')
        import ue_field_trench_ramps
        ue_field_trench_ramps.disable_bank_collision(mesh)
        unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(
            mesh, unreal.MeshNaniteSettings(enabled=False), apply_changes=True)
        print('STEPPETRENCH_IMPORT', name, 'tris', mesh.get_num_triangles(0), 'manifest', record['triangles'],
              'saved', eal.save_loaded_asset(mesh, False))


def report():
    with open(MANIFEST) as handle:
        records = json.load(handle)['pieces']
    for record in records:
        mesh = unreal.load_asset(f"{MESH_DIR}/{record['name']}")
        slots = [(str(s.material_slot_name), s.material_interface.get_name() if s.material_interface else None)
                 for s in mesh.static_materials]
        sockets = mesh.get_sockets_by_tag('')
        print('STEPPETRENCH_REPORT', record['name'], 'tris', mesh.get_num_triangles(0), 'sockets', len(sockets),
              '/', len(record['sockets']), slots, 'lod verts', [mesh.get_num_vertices(k) if hasattr(mesh, 'get_num_vertices') else unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).get_number_verts(mesh, k) for k in range(mesh.get_num_lods())])


def import_ramps():
    import sys
    sys.path.append('D:/UE5Projects/RTS_Survival/Source/Tools/FieldTrenches')
    import ue_field_trench_ramps
    ue_field_trench_ramps.import_ramps(BLENDER_EXPORTS, MANIFEST, MESH_DIR)


def make_blueprint():
    """BP_SteppeFieldTrenchSpline: child of BP_FieldTrenchSpline with the Steppe kit on its defaults."""
    path = ROOT + '/BP_SteppeFieldTrenchSpline'
    if eal.does_asset_exist(path):
        blueprint = unreal.load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        parent = unreal.load_asset('/Game/RTS_Survival/Blueprints/Environment/Trenches/FieldTrench/BP_FieldTrenchSpline')
        factory.set_editor_property('parent_class', parent.generated_class())
        blueprint = asset_tools.create_asset('BP_SteppeFieldTrenchSpline', ROOT, unreal.Blueprint, factory)
    unreal.get_default_object(blueprint.generated_class()).set_editor_property('kit', unreal.FieldTrenchKit.STEPPE)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    saved = eal.save_loaded_asset(blueprint, False)
    print('STEPPETRENCH_BP kit', unreal.get_default_object(blueprint.generated_class()).get_editor_property('kit'), 'saved', saved)


STEP_FUNCTIONS = {'blueprint': make_blueprint, 'textures': import_textures, 'material': make_material, 'meshes': import_meshes, 'ramps': import_ramps,
                  'report': report}
for step in STEPS:
    STEP_FUNCTIONS[step]()
