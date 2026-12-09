"""Berlin garden walls: low and medium courtyard walls round the ruin lots (SK_Spreeinsel round 6, 2026-12-08).

Owner: "add new low to medium cover walls around parts of the ruins to give them gardens and organize them better.
Ensure they are medium tank crushable and procedurally destructible."

- Meshes: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinGardenWalls/Model/gen_garden_walls.py
  (ruin-kit conventions: slot 0 MI_BerlinRuin_Wall, slot 1 MI_BerlinRuin_Rubble, UCX hulls, 4 m runs along X with the
  pilaster on the +X end). Heights follow the infantry cover finder: Low = crouch cover (top 1.20 m, the scan needs
  90 cm), Med = standing cover (top 1.88 m, the scan needs 144 cm). The cover is found by the cover scan (tested
  2026-12-08 on BP_CMT_11 and the PostApo fence: points on both faces outside the breach nav strip); no sockets.
- Blueprints: copies of BP_Dest_PostApo_ConcreteFence (DestructableEnvActor + WallHoleDamage + WallTankBreach +
  RTSNavCollisionEnvObstacle, death graph already crumbles in place) configured on the fence breach system
  (Docs/Environment/WallChunkDamage.md): AnySide = medium and heavy vehicles of every player cut a jagged gap where the
  hull passes; light vehicles and infantry go round (UNavArea_BreachableAnySideMediumHeavy at play,
  RTS_NavArea_BlockCharLight for the baked navmesh); field shell holes on MI_BerlinRuin_Wall_HolesField with ruin-kit
  brick debris; Crumble = the wall falls to a jagged stub with rubble when it dies (no sink, no vanish).

Run in an editor that holds no placed instance of these Blueprints (stale per-instance override trap,
postapo-fence-crumble), e.g. before the map step places them:
    import garden_walls_build as G; G.run()            # import + Blueprints + save
then garden_walls_health.py (commandlet): the copied PostApo graph sets Health at play from a data-table row, so the
health below only counts once each Blueprint reads its own row in DT_BerlinGardenWalls.
"""
import json
import os

import unreal

EAL = unreal.EditorAssetLibrary
MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinGardenWalls/Model/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/Berlin/GardenWalls'
MESH_DIR = HOME + '/Meshes'
KIT = '/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/'
WALL_MI, RUBBLE_MI = KIT + 'Materials/MI_BerlinRuin_Wall', KIT + 'Materials/MI_BerlinRuin_Rubble'
FIELD_MI = KIT + 'Materials/MI_BerlinRuin_Wall_HolesField'
SOURCE_BP = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/ConcreteWall/BP_Dest_PostApo_ConcreteFence'
DEBRIS = '|'.join(KIT + 'Debris/SM_BerlinRuin_Debris_%d' % i for i in range(6))
DUST = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/NomadicDeploy/FX/NS_Deploy_HeavyDust'
SOUND = '/Game/RTS_Survival/StarterContent/Audio/Collapse_Cue'
ATTENUATION = '/Game/RTS_Survival/Sounds/Settings/Collapse/Att_Collapse'
CONCURRENCY = '/Game/RTS_Survival/Sounds/Settings/Collapse/SC_Collapse'
NAV_AREA = '/Game/RTS_Survival/Blueprints/Nav/SpecificNavTypeBlockers/RTS_NavArea_BlockCharLight'
REPORT = 'D:/UE5Projects/RTS_Survival/Saved/Berlin/garden_walls/build_report.json'

# 45 cm plastered brick: medium and heavy tanks of every side break it (light ones and infantry go round); the gap tears
# a little wider than the hull with a brick V, crumbles to a stub with real-size brick rubble on death.
ARGS = {
    'AnySide': 1, 'Crumble': 1, 'MeshNoNav': 'StaticMesh', 'NavHalfDepth': 60, 'SideMargin': 40, 'VSlope': 0.35,
    'EdgeBand': 60, 'StubHeight': 16, 'RubblePieces': 24, 'RubbleMaxScale': 1.2,
}
# Blueprint: (mesh, health). Health in play comes from DT_BerlinGardenWalls (garden_walls_health.py writes these values).
PIECES = {
    'BP_BerlinGarden_Low_A': ('SM_BerlinGarden_Low_A', 450.0),
    'BP_BerlinGarden_Low_B': ('SM_BerlinGarden_Low_B', 380.0),
    'BP_BerlinGarden_Med_A': ('SM_BerlinGarden_Med_A', 650.0),
    'BP_BerlinGarden_Med_B': ('SM_BerlinGarden_Med_B', 560.0),
    'BP_BerlinGarden_LowLong_A': ('SM_BerlinGarden_LowLong_A', 900.0),
    'BP_BerlinGarden_MedLong_A': ('SM_BerlinGarden_MedLong_A', 1300.0),
    'BP_BerlinGarden_Pier_Low': ('SM_BerlinGarden_Pier_Low', 300.0),
    'BP_BerlinGarden_Pier_Med': ('SM_BerlinGarden_Pier_Med', 380.0),
}


def log(message):
    unreal.log_warning('GARDEN_WALLS ' + message)


def kit_json():
    return json.load(open(MODEL + 'garden_walls.json'))['meshes']


def import_mesh(name):
    """Legacy FBX: Interchange drops UCX hulls and ignores FbxImportUI (flak_tower_import recipe)."""
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', False)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    ui.set_editor_property('import_animations', False)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_STATIC_MESH)
    data = ui.get_editor_property('static_mesh_import_data')
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    data.set_editor_property('one_convex_hull_per_ucx', True)
    data.set_editor_property('generate_lightmap_u_vs', False)
    data.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task = unreal.AssetImportTask()
    task.filename = MODEL + 'FBX/' + name + '.fbx'
    task.destination_path = MESH_DIR
    task.destination_name = name
    task.automated = True
    task.save = False
    task.replace_existing = True
    task.options = ui
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])


def finish_mesh(name):
    mesh = unreal.load_asset(MESH_DIR + '/' + name)
    if mesh is None:
        raise RuntimeError('import made nothing for ' + name)
    slots = mesh.get_editor_property('static_materials')
    for index in range(len(slots)):
        mesh.set_material(index, unreal.load_asset(WALL_MI if index == 0 else RUBBLE_MI))
    mesh.set_editor_property('light_map_coordinate_index', 1)
    mesh.modify()
    unreal.EditorLoadingAndSavingUtils.save_packages([mesh.get_outermost()], False)
    box = mesh.get_bounding_box()
    body = mesh.get_editor_property('body_setup')
    hulls = len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else 0
    return {'convex': hulls, 'slots': len(slots),
            'bounds': [round(v) for v in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)]}


def _mesh_template(bp):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        data = lib.get_data(handle)
        if str(lib.get_variable_name(data)) == 'StaticMesh':
            return lib.get_object(data)
    raise RuntimeError(bp.get_name() + ': no StaticMesh component')


def ensure_blueprint(name, mesh_name, health):
    path = HOME + '/' + name
    bp = unreal.load_asset(path) if EAL.does_asset_exist(path) else EAL.duplicate_asset(SOURCE_BP, path)
    if bp is None:
        raise RuntimeError('could not create ' + path)
    comp = _mesh_template(bp)
    comp.set_editor_property('static_mesh', unreal.load_asset(MESH_DIR + '/' + mesh_name))
    comp.set_editor_property('override_materials', [])
    comp.set_editor_property('relative_location', unreal.Vector(0, 0, 0))
    comp.set_editor_property('relative_rotation', unreal.Rotator(0, 0, 0))
    comp.set_editor_property('relative_scale3d', unreal.Vector(1, 1, 1))
    comp.set_editor_property('receives_decals', False)     # like the ruin kit: ground decals stay on the ground
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.get_default_object(bp.generated_class()).set_editor_property('health', float(health))
    return bp


def configure(save=True):
    meshes = kit_json()
    extra = ' '.join('%s=%s' % kv for kv in ARGS.items())
    done = []
    for name, (mesh_name, health) in PIECES.items():
        spec = meshes[mesh_name]
        (x0, y0), (x1, y1) = spec['wall_line_cm']
        line = '%d,%d;%d,%d' % (x0, y0, x1, y1)
        thickness = 62 if spec['kind'] == 'pier' else spec['thickness_cm']
        bp = ensure_blueprint(name, mesh_name, health)
        command = ('RTS.WallBreach.ConfigureRusWall Blueprint=%s/%s Materials=%s Path=%s Thickness=%d %s SetDebris=%s '
                   'NavArea=%s Dust=%s Sound=%s Attenuation=%s Concurrency=%s%s'
                   % (HOME, name, FIELD_MI, line, thickness, extra, DEBRIS, NAV_AREA, DUST, SOUND, ATTENUATION,
                      CONCURRENCY, '' if save else ' NoSave=1'))
        log(command)
        unreal.SystemLibrary.execute_console_command(None, command)
        unreal.get_default_object(bp.generated_class()).set_editor_property('health', float(health))
        if save:
            EAL.save_loaded_asset(bp, False)
        done.append(name)
    return done


def run(save=True):
    os.makedirs(os.path.dirname(REPORT), exist_ok=True)
    names = list(kit_json())
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        for name in names:
            import_mesh(name)
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    report = {'meshes': {name: finish_mesh(name) for name in names}}
    report['blueprints'] = configure(save)
    json.dump(report, open(REPORT, 'w'), indent=1)
    log(json.dumps(report))
    return report


if __name__ == '__main__':
    run()
