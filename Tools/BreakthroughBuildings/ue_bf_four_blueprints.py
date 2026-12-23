"""Blueprints with procedural shell holes for the Breakthrough Communication Center, Metal Vault, Gamma Facility and Airbase.

Headless: UnrealEditor-Win64-DebugGame-Cmd <uproject> -run=pythonscript -script="<this file>" -nullrhi
(keep the BpGeneratorUltimate plugin enabled: the graph edits go through UECPScriptBridge).

Per building, in its own Breakthrough folder:
  BF_<Name>_Truck                 a copy of the Strike building's Blueprint (same unit data and subtype; the Strike one is untouched)
                                  on the Breakthrough meshes, sockets and nav boxes. bStartAsConvertedToBuilding is on: these buildings
                                  are placed on site, only the HQ is nomadic.
  Attachment_BF_<Name>_Dressing   looks-only parts on the Nav socket (the mesh origin).
  WallHoleDamage component        shell holes in the concrete, trim, team paint and solar slots, debris, and a collapse into pieces on death.
                                  Hits reach it through ANomadicVehicle::TakeDamage.
  Death                           BP_OnUnitDies plays smoke and removes the actor; no truck wreck, there was no truck.
Also: Attachment_BF_CommCenter_Array (turning antenna) and BP_BF_MetalVault_CraneStation (harvester unload crane).
Safe to rerun: assets are updated in place and added graph nodes are found again by id.
"""
import json
import unreal

exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/make_wall_holes_material.py').read())

HERE = 'D:/UE5Projects/RTS_Survival/Source/Tools/BreakthroughBuildings/'
CB = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/'
ATTACH = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/Attachments/'
BXPS = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps'
SHARED_HOLES = BXPS + '/SharedHoles'
DEBRIS = SHARED_HOLES + '/Debris/SM_BF_Flak88Bunker/SM_BF_Flak88Bunker_Debris_%d'
SMOKE = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/NS_DestructionSmoke_Large.NS_DestructionSmoke_Large'
CRYSTAL = '/Game/RTS_Survival/Blueprints/Resources/Crystals/Textures/MI_Crystal1'
STATION_JSON = HERE + 'SM_BF_MetalVault_StationDefaults.json'
SETUP = 'SetupVehicleSpecificSettings'
HOLED = ('_Concrete', 'M_BF_Trim', 'M_BF_TeamPaint', 'M_Radixite_Solar_Pannel')

EAL = unreal.EditorAssetLibrary
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary

JOBS = {
    'CommCenter': dict(source='GerT2/CommunicationsCenter/Ger_CommunicationCenter_Truck', parts=(), extra=('Array', 'BeamArray')),
    'MetalVault': dict(source='GerEco/Opel_MetalVault/Ger_MetalVault_Truck', parts=()),
    'GammaFacility': dict(source='GerEco/OpelBlitz_RadiationAbsorber/Ger_GammaFacility_Truck', parts=('Core', 'Lamps')),
    'Airbase': dict(source='GerT2/AircraftBuilding/Ger_Airbase_Truck', parts=('Bombs', 'FieldSupply', 'Lamps')),
}


def log(*what):
    unreal.log('RESULT ' + ' '.join(str(w) for w in what))


def act(action, **params):
    answer = json.loads(unreal.UECPScriptBridge.dispatch('blueprint', action, json.dumps(params)), strict=False)
    if answer.get('ok') is False or answer.get('success') is False:
        raise RuntimeError(f'{action} {json.dumps(params)[:300]}: {json.dumps(answer)[:600]}')
    return answer


def nodes(bp, graph):
    answer = act('get_blueprint_graph', blueprint_path=bp, graph_name=graph, detail='full', include_unconnected_pins=True)
    return answer.get('nodes') or answer['data']['nodes']


def pin(node, name):
    return next((p for p in node['pins'] if p['name'] == name), None)


def set_pin(bp, graph, node_id, name, value):
    act('set_pin_default', blueprint_path=bp, graph_name=graph, node_id=node_id, pin_name=name, value=value)


def connect(bp, graph, source, source_pin, target, target_pin):
    act('connect_pins', blueprint_path=bp, graph_name=graph,
        items=[{'from': source, 'from_pin': source_pin, 'to': target, 'to_pin': target_pin}])


def place(bp, graph, handle, tag, x, y):
    if not any(n['id'] == tag for n in nodes(bp, graph)):
        act('place_node', blueprint_path=bp, graph_name=graph, handle=handle, id=tag, x=x, y=y)
    return tag


def feeding(bp, graph, node, name):
    """The node wired into input `name` of node."""
    links = (pin(node, name) or {}).get('connected_to') or []
    return next((n for n in nodes(bp, graph) if links and n['id'] == links[0]['node_id']), None)


def entries(bp, graph, array):
    """Nodes on [0], [1], ... of a Make Array node; None where nothing is wired."""
    return [feeding(bp, graph, array, p['name']) for p in array['pins'] if p['name'].startswith('[')]


def ensure_entries(bp, graph, setup_id, setup_pin, struct, count, tag):
    """At least `count` Make <struct> nodes in the array on setup_pin; returns their ids in order."""
    setup = next(n for n in nodes(bp, graph) if n['id'] == setup_id)
    array = feeding(bp, graph, setup, setup_pin)
    if array is None:
        place(bp, graph, 'k2.MakeArray', tag + 'Array', -900, 600)
        connect(bp, graph, tag + 'Array', 'Array', setup_id, setup_pin)
        array = next(n for n in nodes(bp, graph) if n['id'] == tag + 'Array')
    ids = [n['id'] if n else None for n in entries(bp, graph, array)]
    for index in range(max(count, len(ids))):
        if index < len(ids) and ids[index]:
            continue
        node_id = place(bp, graph, 'k2.Make ' + struct, f'{tag}{index}', -1300, 600 + 160 * index)
        connect(bp, graph, node_id, struct, array['id'], f'[{index}]')
        ids[index:index + 1] = [node_id]
    return ids


def compile_save(bp_path):
    bp = unreal.load_asset(bp_path)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    bp.modify()
    if not unreal.EditorLoadingAndSavingUtils.save_packages([bp.get_outermost()], False):
        raise RuntimeError('save failed ' + bp_path)
    disk = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + bp_path[len('/Game/'):] + '.uasset'
    if not unreal.Paths.file_exists(disk):
        raise RuntimeError('not on disk ' + disk)
    return bp


def template(bp, name=None, cls=None):
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        obj = SLIB.get_object_for_blueprint(SLIB.get_data(handle), bp)
        if obj and ((name and obj.get_name().split('_GEN_VARIABLE')[0] == name) or (cls and isinstance(obj, cls))):
            return obj
    return None


def ensure_component(bp, cls, name):
    found = template(bp, name=name)
    if found:
        return found
    params = unreal.AddNewSubobjectParams(parent_handle=SDS.k2_gather_subobject_data_for_blueprint(bp)[0], new_class=cls,
                                          blueprint_context=bp)
    handle, fail = SDS.add_new_subobject(params)
    if not fail.is_empty():
        raise RuntimeError(f'add {name}: {fail}')
    SDS.rename_subobject(handle, unreal.Text(name))
    return SLIB.get_object_for_blueprint(SLIB.get_data(handle), bp)


def ensure_blueprint(path, parent):
    if EAL.does_asset_exist(path):
        return unreal.load_asset(path)
    folder, name = path.rsplit('/', 1)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property('parent_class', parent)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Blueprint, factory)


def look_only(component):
    component.set_collision_profile_name('NoCollision')
    component.set_editor_property('can_ever_affect_navigation', False)
    component.set_editor_property('generate_overlap_events', False)


def dressing(name, parts, sockets):
    path = f'{CB}Breakthrough{name}/Attachment_BF_{name}_Dressing'
    bp = ensure_blueprint(path, unreal.Actor)
    for part in parts:
        component = ensure_component(bp, unreal.StaticMeshComponent, part)
        component.set_editor_property('static_mesh', unreal.load_asset(f'{CB}Breakthrough{name}/Mesh/SM_BF_{name}_{part}'))
        if part == 'Core':
            component.set_editor_property('relative_location', unreal.Vector(*sockets['Core']['location_cm']))
            component.set_editor_property('override_materials', [unreal.load_asset(CRYSTAL)])
        look_only(component)
    compile_save(path)
    return path


def antenna():
    """The Strike radar attachment (it already turns its mesh) on the Breakthrough antenna, turning slowly and steadily."""
    path = CB + 'BreakthroughCommCenter/Attachment_BF_CommCenter_Array'
    if not EAL.does_asset_exist(path) and EAL.duplicate_asset(ATTACH + 'CommunicationAttachment_Radar', path) is None:
        raise RuntimeError('could not copy the radar attachment')
    bp = unreal.load_asset(path)
    mesh = template(bp, name='SM_CommunicationRadar')
    mesh.set_editor_property('static_mesh', unreal.load_asset(CB + 'BreakthroughCommCenter/Moving/SM_BF_CommCenter_Array'))
    mesh.set_editor_property('override_materials', [])
    look_only(mesh)
    settings = next(n for n in nodes(path, 'EventGraph') if n['title'].startswith('Make Static Rotation Mesh'))
    for name, value in (('MinWaitBetweenRotations', '0.0'), ('MaxWaitBetweenRotations', '0.0'), ('RotationSpeedDegPerSec', '5.0')):
        set_pin(path, 'EventGraph', settings['id'], name, value)
    deltas = feeding(path, 'EventGraph', settings, 'RotationDeltasDeg')
    for p in deltas['pins']:
        if p['name'].startswith('['):
            set_pin(path, 'EventGraph', deltas['id'], p['name'], '360.0')
    compile_save(path)
    return path


def crane_station():
    path = CB + 'BreakthroughMetalVault/BP_BF_MetalVault_CraneStation'
    bp = ensure_blueprint(path, unreal.SkeletalCraneUnloadStation)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    values = json.load(open(STATION_JSON, encoding='utf-8'))
    # The vault stores no Radixite. The base rail still wants both drops, so both point at the metal store.
    values['RadixiteDropPoint'] = values['MetalDropPoint']
    skipped = []
    for name, value in values.items():
        if name in ('note', 'VehiclePartsDropPoint', 'LoadSocket'):
            continue
        if isinstance(value, list):
            value = unreal.Vector(*value)
        try:
            cdo.set_editor_property(name, value)
        except Exception as error:
            skipped.append(f'{name}: {str(error)[:90]}')
    if skipped:
        raise RuntimeError('station values not set ' + str(skipped))
    cdo.set_editor_property('CraneSkeletalMesh', unreal.load_asset(CB + 'BreakthroughMetalVault/Crane/SK_BF_MetalVault_Crane'))
    strike = unreal.load_asset(CB + 'GerEco/Opel_MetalVault/UnloadElevator/BP_DepotElevatorStation')
    cdo.set_editor_property('bar_mesh', unreal.get_default_object(strike.generated_class()).get_editor_property('bar_mesh'))
    compile_save(path)
    return path


def hole_material(material, mesh):
    if material is None or not any(material.get_name().endswith(h) for h in HOLED):
        return None
    shared = f'{SHARED_HOLES}/MI_{material.get_name()}{SUFFIX}'
    if EAL.does_asset_exist(shared):
        # Used by other buildings too; without a grid nothing in it depends on the mesh.
        return unreal.load_asset(shared)
    return make_holes_instance(material.get_path_name().split('.')[0], SHARED_HOLES, mesh, grid_axis=None, two_sided=True)


def aim_points(mesh, materials):
    """The centre and four sides at 45 % height, each on the nearest vertex of a slot that takes holes, so shells aim at concrete."""
    box = mesh.get_bounding_box()
    centre, half = (box.min + box.max) * 0.5, (box.max - box.min) * 0.5
    z = box.max.z * 0.45
    points = []
    for index in range(mesh.get_num_sections(0)):
        if index < len(materials) and materials[index] is not None:
            points.extend(unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, index)[0])
    result = []
    for dx, dy in ((0, 0), (0.6, 0), (-0.6, 0), (0, 0.6), (0, -0.6)):
        target = unreal.Vector(centre.x + half.x * dx, centre.y + half.y * dy, z)
        near = min(points, key=lambda v: (v.x - target.x) ** 2 + (v.y - target.y) ** 2 + (v.z - target.z) ** 2) if points else target
        result.append(unreal.Vector(near.x, near.y, near.z))
    return result


def configure_holes(bp, mesh):
    materials = [hole_material(s.get_editor_property('material_interface'), mesh) for s in mesh.get_editor_property('static_materials')]
    if not any(materials):
        raise RuntimeError('no holeable slot on ' + mesh.get_name())
    debris = [unreal.load_asset(DEBRIS % i) for i in range(6)]
    if not all(debris):
        raise RuntimeError('debris pieces missing')
    holes = ensure_component(bp, unreal.WallHoleDamageComponent, 'WallHoleDamage')
    holes.set_editor_property('WallMeshComponentName', 'BuildingMeshComp')
    holes.set_editor_property('DamagedMaterials', materials)
    holes.set_editor_property('DebrisMeshes', debris)
    hole = unreal.WallChunkHoleSettings()
    hole.import_text('(MinCalibreMm=20,HoleRadiusPerCalibreMm=0.85,HoleRadiusPerSqrtDamage=5.0,GuaranteedChunkRadius=45.0,'
                     'MaxHoleRadius=220.0,MaxHiddenShareWhileAlive=0.65)')
    holes.set_editor_property('HoleSettings', hole)
    grid = unreal.WallHoleGridSettings()
    grid.import_text('(GridAxis=NoGrid,CellSize=150.0,CellBreakRadiusShare=0.75,BakeReachShare=0.35,GrowRadiusShare=0.7,MinHoleRadius=12.0,'
                     'HoleCentreOutsetShare=0.0,AreaPerDebrisPiece=3600.0,MaxPiecesPerHit=6,CollapsePieceSpacing=110.0,MaxCollapsePieces=120)')
    holes.set_editor_property('GridSettings', grid)
    collapse = unreal.WallChunkCollapseSettings()
    collapse.import_text('(bCollapseIntoChunksOnDeath=True,DestroyOwnerDelaySeconds=4.5,DeathSpeedScale=1.3,'
                         'CollapseSound="/Game/RTS_Survival/StarterContent/Audio/Collapse_Cue.Collapse_Cue",'
                         'CollapseAttenuation="/Game/RTS_Survival/Sounds/Settings/Collapse/Att_Collapse.Att_Collapse",'
                         'CollapseConcurrency="/Game/RTS_Survival/Sounds/Settings/Collapse/SC_Collapse.SC_Collapse")')
    holes.set_editor_property('CollapseSettings', collapse)
    return materials


def death(path):
    """BP_OnUnitDies -> DestroyAndSpawnActors with smoke and the collapse sound, and nothing to spawn."""
    graph = 'EventGraph'
    event = next(n for n in nodes(path, graph) if n['handle'] == 'ev.BP_OnUnitDies')
    x, y = event['position']['x'] + 700, event['position']['y'] + 500
    place(path, graph, 'fn.Self.DestroyAndSpawnActors', 'BfDeath', x, y)
    place(path, graph, 'k2.Make DestroySpawnActorsParameters', 'BfDeathNothing', x - 350, y + 40)
    place(path, graph, 'k2.Make CollapseFX', 'BfDeathFx', x - 350, y + 200)
    set_pin(path, graph, 'BfDeathFx', 'CollapseVfx', SMOKE)
    set_pin(path, graph, 'BfDeathFx', 'CollapseSfx', '/Game/RTS_Survival/StarterContent/Audio/Collapse_Cue.Collapse_Cue')
    set_pin(path, graph, 'BfDeathFx', 'SfxAttenuation', '/Game/RTS_Survival/Sounds/Settings/Collapse/Att_Collapse.Att_Collapse')
    set_pin(path, graph, 'BfDeathFx', 'SfxConcurrency', '/Game/RTS_Survival/Sounds/Settings/Collapse/SC_Collapse.SC_Collapse')
    connect(path, graph, 'BfDeathNothing', 'DestroySpawnActorsParameters', 'BfDeath', 'SpawnParams')
    connect(path, graph, 'BfDeathFx', 'CollapseFX', 'BfDeath', 'CollapseFX')
    # An exec pin holds one wire: free it from the Strike truck wreck first. Those nodes stay behind, unwired.
    linked = [c['node_id'] for c in pin(event, 'then').get('connected_to', [])]
    if linked and linked != ['BfDeath']:
        act('disconnect_pins', blueprint_path=path, graph_name=graph, node_id=event['id'], pin_name='then')
    connect(path, graph, event['id'], 'then', 'BfDeath', 'execute')
    after = next(n for n in nodes(path, graph) if n['handle'] == 'ev.BP_OnUnitDies')
    targets = [c['node_id'] for c in pin(after, 'then').get('connected_to', [])]
    if targets != ['BfDeath']:
        raise RuntimeError('death event runs ' + str(targets))


def stock_levels(path):
    folder = CB + 'BreakthroughMetalVault/Fills/SM_BF_MetalVault_'
    levels = (100, 75, 50, 25, 10)
    maps = next(n for n in nodes(path, SETUP) if n['title'].startswith('Make Map') and pin(n, 'Value 0')
                and 'ResourceStorageLevels' in pin(n, 'Value 0')['type'])
    for value, good in (('Value 0', 'Metal'), ('Value 1', 'VehicleParts')):
        holder = feeding(path, SETUP, maps, value)
        ids = ensure_entries(path, SETUP, holder['id'], 'StorageLevels', 'StorageMeshLevel', len(levels), 'BfLevel' + good)
        for node_id, level in zip(ids, levels):
            set_pin(path, SETUP, node_id, 'Level', str(level))
            set_pin(path, SETUP, node_id, 'Mesh', f'{folder}{good}At{level}.SM_BF_MetalVault_{good}At{level}')


def gamma_ground(path, mesh):
    """The Strike Gamma Facility keeps its selection sizes in function-local variables; ours are typed into the pins."""
    box = mesh.get_bounding_box()
    centre, half = (box.min + box.max) * 0.5, (box.max - box.min) * 0.5
    side = max(half.x, half.y) * 1.15
    node = next(n for n in nodes(path, SETUP) if n['handle'] == 'k2.Make SelectionDecalSettings')
    for name, value in (('State2_SelectionDecalSize', (50, side, side)), ('State2_DecalPosition', (centre.x, centre.y, 1)),
                        ('State2_AreaSize', (half.x / 32, half.y / 32, 3.75)), ('State2_AreaPosition', (centre.x, centre.y, 1.4))):
        if pin(node, name).get('connected_to'):
            act('disconnect_pins', blueprint_path=path, graph_name=SETUP, node_id=node['id'], pin_name=name)
        set_pin(path, SETUP, node['id'], name, ','.join(f'{v:.4f}' for v in value))


def truck(name, job):
    folder = f'{CB}Breakthrough{name}'
    path = f'{folder}/BF_{name}_Truck'
    mesh_path = f'{folder}/Mesh/SM_BF_{name}'
    mesh = unreal.load_asset(mesh_path)
    sockets = json.load(open(f'{HERE}SM_BF_{name}_Sockets.json', encoding='utf-8'))
    boxes = json.load(open(f'{HERE}SM_BF_{name}_NavBoxes.json', encoding='utf-8'))
    if not EAL.does_asset_exist(path) and EAL.duplicate_asset(CB + job['source'], path) is None:
        raise RuntimeError('could not copy ' + job['source'])

    wanted = []
    if name == 'CommCenter':
        wanted.append((antenna(), 'BeamArray', '1.0,1.0,1.0'))
    if job['parts']:
        wanted.append((dressing(name, job['parts'], sockets), 'Nav', '1.0,1.0,1.0'))
    if name == 'Airbase':
        wanted += [(ATTACH + 'CommunicationAttachment_Radar', 'Radar', '1.0,1.0,1.0'),
                   (ATTACH + 'Attachment_Banner', 'Banner1', '0.33,0.33,0.33'), (ATTACH + 'Attachment_Banner', 'Banner2', '0.33,0.33,0.33')]

    setup = next(n for n in nodes(path, SETUP) if n['title'].startswith('BP_SetupNomadicVehicle'))
    set_pin(path, SETUP, setup['id'], 'NewBuildingMesh', f'{mesh_path}.SM_BF_{name}')
    set_pin(path, SETUP, setup['id'], 'NewPreviewMesh', f'{mesh_path}_Preview.SM_BF_{name}_Preview')
    if wanted:
        ids = ensure_entries(path, SETUP, setup['id'], 'NewAttachmentsToSpawn', 'BuildingAttachment', len(wanted), 'BfAttach')
        for index, node_id in enumerate(ids):
            asset, socket, scale = wanted[index] if index < len(wanted) else (None, 'None', '1.0,1.0,1.0')
            # An entry without an actor is skipped by ANomadicVehicle::CreateChildActorAttachments.
            set_pin(path, SETUP, node_id, 'ActorToSpawn', f"{asset}.{asset.split('/')[-1]}_C" if asset else '')
            set_pin(path, SETUP, node_id, 'SocketName', socket)
            set_pin(path, SETUP, node_id, 'Scale', scale)
    nav = ensure_entries(path, SETUP, setup['id'], 'NewBuildingNavModifiers', 'BuildingNavModifierAttachment', len(boxes), 'BfNav')
    for node_id, (socket, box) in zip(nav, boxes.items()):
        set_pin(path, SETUP, node_id, 'SocketName', socket)
        set_pin(path, SETUP, node_id, 'Scale', ','.join(f'{v:.4f}' for v in box['scale']))
    if name == 'MetalVault':
        stock_levels(path)
    if name == 'CommCenter':
        init = next(n for n in nodes(path, SETUP) if n['title'].startswith('InitNomadicData'))
        for p in ('Spawn Socket Name', 'Default Way Point Socket Name'):
            set_pin(path, SETUP, init['id'], p, 'Entrance')
    death(path)
    if name == 'GammaFacility':
        gamma_ground(path, mesh)

    bp = unreal.load_asset(path)
    materials = configure_holes(bp, mesh)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('bStartAsConvertedToBuilding', True)
    cdo.set_editor_property('bKeepPlacedRotationAsBuilding', True)
    # The baked deploys belong to the Strike meshes.
    cdo.set_editor_property('DeployAnimationData', None)
    cdo.set_editor_property('AimOffsetPoints', aim_points(mesh, materials))
    box = mesh.get_bounding_box()
    centre, half = (box.min + box.max) * 0.5, (box.max - box.min) * 0.5
    side = max(half.x, half.y) * 1.15
    # Decal: a square on the ground (X is its depth). Area: the selection box, a 32 cm half extent scaled up.
    ground = (('Building Decal Size', (50, side, side)),
              ('Building Decal Pos', (centre.x, centre.y, 1)),
              ('Building Area Size', (half.x / 32, half.y / 32, 3.75)),
              ('Building Area Pos', (centre.x, centre.y, 1.4)))
    if name != 'GammaFacility':
        for variable, value in ground:
            cdo.set_editor_property(variable, unreal.Vector(*value))
    if name == 'MetalVault':
        station = unreal.load_asset(crane_station())
        cdo.set_editor_property('M_UnloadStationClass', station.generated_class())
    if name == 'Airbase':
        owner = template(bp, cls=unreal.AircraftOwnerComp)
        settings = owner.get_editor_property('M_Settings')
        settings.set_editor_property('OpenAircraftSocketAnimTime', 1.25)
        settings.set_editor_property('CloseAircraftSocketAnimTime', 1.1)
        settings.set_editor_property('AircraftRoofMesh', unreal.load_asset(folder + '/Dome/SK_BF_Airbase_Dome'))
        settings.set_editor_property('AircraftRoofAnimBPClass', unreal.load_asset(folder + '/Dome/ABP_BF_AirbaseDome').generated_class())
        settings.set_editor_property('AircraftRoofMeshRelativeLocation', unreal.Vector(0, 0, 0))
        owner.set_editor_property('M_Settings', settings)
    compile_save(path)
    log('made', path, 'holes on', [m.get_name() if m else None for m in materials])


failed = 0
for job_name, job_data in JOBS.items():
    try:
        truck(job_name, job_data)
    except Exception as error:
        import traceback
        failed += 1
        log(job_name, 'FAILED', repr(error)[:700])
        unreal.log_error(traceback.format_exc())
log('BF BLUEPRINTS', 'FAIL' if failed else 'DONE', len(JOBS) - failed, 'of', len(JOBS))
