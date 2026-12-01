"""Imports the Soviet air control tower E 'Shukhov' meshes (run in the editor with UECP execute_python:
exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/SovietAirControlTower/ue_act_import.py').read())).

Blender source + rebuild: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/SovietsStuff/AirControlTower
(generate_soviet_air_control_tower.py, validate_soviet_air_control_tower.py, act_stats.json).
Concept round: _AssetSource/SovietAirControlTower/Concepts (sheet v01/ACT_concepts_v01.png, owner picked E 2026-12-01).

  AirControlTower/SM_Rus_AirControlTower        tower; 4 UCX hulls (drum, lattice frustum, cab, radio hut); one LOD
                                                (thin lattice bars: no auto-LOD reduction); lightmap = UV channel 1
  AirControlTower/SM_Rus_AirControlTower_Radar  the turning radar; pivot = turning-axis foot; sits at (0, 0, 1940) cm
                                                on the tower; no collision
Materials are the existing Soviet ones (no new materials or textures), bound by slot name.
Safe to rerun: reimports in place.
"""
import unreal

MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/SovietsStuff/AirControlTower/'
HOME = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/AirControlTower'
MATERIALS = {
    'MI_SovietConcrete': '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Materials/MI_SovietConcrete',
    'M_ZoneIndustry_Atlas2': '/Game/RTS_Survival/Meshes/Industrial/Zone/Textures/Atlas/M_ZoneIndustry_Atlas2',
    'M_Nuclear_Tower_Soviet': '/Game/RTS_Survival/Meshes/Buildings/Industrial/Textures/M_Nuclear_Tower_Soviet',
    'MI_Glass_1': '/Game/RTS_Survival/Meshes/Industrial/Zone/Materials/BasicMaterials/MI_Glass_1',
}
MESHES = [('SM_Rus_AirControlTower', True), ('SM_Rus_AirControlTower_Radar', False)]
ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
RESULT = {}


def save(path):
    obj = unreal.load_asset(path)
    obj.modify()
    if not unreal.EditorLoadingAndSavingUtils.save_packages([obj.get_outermost()], False):
        raise RuntimeError('save failed ' + path)
    disk = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + path[len('/Game/'):] + '.uasset'
    if not unreal.Paths.file_exists(disk):
        raise RuntimeError('not on disk ' + disk)


def legacy_import(task):
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        ASSET_TOOLS.import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')


def import_static(name, collision):
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', False)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    ui.set_editor_property('import_animations', False)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_STATIC_MESH)
    data = ui.get_editor_property('static_mesh_import_data')
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)   # UCX_ hulls come with the FBX
    data.set_editor_property('generate_lightmap_u_vs', False)
    data.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task = unreal.AssetImportTask()
    task.filename = MODEL + name + '.FBX'
    task.destination_path = HOME
    task.destination_name = name
    task.automated = True
    task.save = False
    task.replace_existing = True
    task.options = ui
    legacy_import(task)
    path = f'{HOME}/{name}'
    mesh = unreal.load_asset(path)
    if mesh is None:
        raise RuntimeError('import made nothing at ' + path)
    for index, slot in enumerate(mesh.get_editor_property('static_materials')):
        slot_name = str(slot.get_editor_property('material_slot_name'))
        key = next((k for k in MATERIALS if slot_name.startswith(k)), None)
        if key is None:
            raise RuntimeError(f'no material for slot {slot_name}')
        mesh.set_material(index, unreal.load_asset(MATERIALS[key]))
    mesh.set_editor_property('light_map_coordinate_index', 1)
    body = mesh.get_editor_property('body_setup')
    if not collision:
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
    save(path)
    box = mesh.get_bounding_box()
    agg = body.get_editor_property('agg_geom')
    RESULT[name] = {
        'tris': mesh.get_num_triangles(0), 'lods': mesh.get_num_lods(),
        'bounds_cm': [round(v) for v in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)],
        'materials': [mesh.get_material(i).get_name() for i in range(len(mesh.get_editor_property('static_materials')))],
        'convex_hulls': len(agg.get_editor_property('convex_elems')),
    }


for mesh_name, with_collision in MESHES:
    import_static(mesh_name, with_collision)
print('ACT_IMPORT', RESULT)
