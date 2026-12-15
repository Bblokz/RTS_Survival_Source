"""Wall gun platforms: imports SM_RusWallPlatform_A..E (wp_bxp_mesh.py) with their UCX hulls, sets the slot materials
(the Soviet buildings' own), and makes the shell-hole instances + debris (WallChunks holes library, no new shaders:
the _WallHoles masters of these materials already exist).

Headless:  run_wp.sh ue_wp_import.py [WP_ONLY=A,B]   -> WP_IMPORT lines; Saved/SkirmishAI/WallPlatform/import.json
Content:   /Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusWallPlatform/Meshes (+ /Holes)
Holes: slot 0 concrete, 1 atlas (pale panels, hazard, dark steel), 4 sandbags; steel bars, emblem and crates none.
"""
import json
import os

import unreal

exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/make_wall_holes_material.py', encoding='utf-8').read())

ROOT = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusWallPlatform'
MESH_DIR = ROOT + '/Meshes'
HOLES_DIR = ROOT + '/Holes'   # not HOLES: the library uses HOLES = 6
SOURCE = 'D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/WallPlatform/bxp'
ONLY = [s for s in os.environ.get('WP_ONLY', '').split(',') if s]
DESIGNS = [d for d in 'ABCDE' if not ONLY or d in ONLY]
SLOT_MATERIALS = [
    '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Materials/MI_SovietConcrete',
    '/Game/RTS_Survival/Meshes/Industrial/Zone/Textures/Atlas/M_ZoneIndustry_Atlas2',
    '/Game/RTS_Survival/Meshes/Buildings/Industrial/Textures/M_Nuclear_Tower_Soviet',
    '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietFlags/Mat/Emblems/MI_Emblem_DirectorOfShield',
    '/Game/SandBagPack/Materials/MI_Rus_SandBag_01',
    '/Game/MillitaryBase/Materials/MI_TankAmmoCrates',
]
HOLE_SLOTS = {0: 'MI_RusWallPlatform_SovietConcrete_WallHoles', 1: 'MI_RusWallPlatform_ZoneIndustryAtlas2_WallHoles',
              4: 'MI_RusWallPlatform_RusSandBag01_WallHoles'}
eal = unreal.EditorAssetLibrary
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
REPORT = {'meshes': {}, 'holes': {}, 'debris': []}


def log(*parts):
    unreal.log('WP_IMPORT ' + ' '.join(str(p) for p in parts))


def import_mesh(design):
    name = 'SM_RusWallPlatform_' + design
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
    data.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_COMPUTE_NORMALS)
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', f'{SOURCE}/{name}.fbx')
    task.set_editor_property('destination_path', MESH_DIR)
    task.set_editor_property('destination_name', name)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('automated', True)
    task.set_editor_property('save', False)
    task.set_editor_property('options', options)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    path = f'{MESH_DIR}/{name}'
    mesh = unreal.load_asset(path)
    slots = [str(s.material_slot_name) for s in mesh.static_materials]
    for index, slot_name in enumerate(slots):
        match = [m for m in SLOT_MATERIALS if m.split('/')[-1] in slot_name]
        if match:
            mesh.set_material(index, unreal.load_asset(match[0]))
    mesh.set_editor_property('allow_cpu_access', True)      # field defense nav footprint reads the triangles
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)
    body = mesh.get_editor_property('body_setup')
    body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
    geom = body.get_editor_property('agg_geom')
    convex = len(geom.get_editor_property('convex_elems'))
    box = mesh.get_bounding_box()
    REPORT['meshes'][name] = {'slots': slots, 'materials': [m.material_interface.get_name() if m.material_interface
                                                            else None for m in mesh.static_materials],
                              'tris': mesh.get_num_triangles(0), 'convex': convex,
                              'min': [box.min.x, box.min.y, box.min.z], 'max': [box.max.x, box.max.y, box.max.z],
                              'saved': eal.save_asset(path, only_if_is_dirty=False)}
    log(name, json.dumps(REPORT['meshes'][name]))
    return mesh


meshes = [import_mesh(d) for d in DESIGNS]
if meshes:
    reference = meshes[0]
    for slot, name in HOLE_SLOTS.items():
        try:
            mi = make_holes_instance(SLOT_MATERIALS[slot], HOLES_DIR, reference, grid_axis=None, cell_size=150.0,
                                     two_sided=True, name=name)
            REPORT['holes'][slot] = {'mi': mi.get_path_name(), 'master': mi.get_base_material().get_path_name(),
                                     'ps': check_mask_live(mi.get_base_material())}
        except Exception as error:
            REPORT['holes'][slot] = 'FAILED ' + str(error)
        log('holes', slot, REPORT['holes'][slot])
    concrete = unreal.load_asset(HOLES_DIR + '/' + HOLE_SLOTS[0])
    if concrete:
        REPORT['debris'] = [p.get_path_name() for p in make_debris_pieces(HOLES_DIR, 'SM_RusWallPlatform', concrete)]
json.dump(REPORT, open('D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/WallPlatform/import.json', 'w'), indent=1,
          default=str)
log('done', len(REPORT['meshes']), 'debris', len(REPORT['debris']))
