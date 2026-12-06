"""Strike Division supply crane (concept S5c Umschlag): every Unreal asset, built headless.

Run in a throwaway Development editor on the DLL that has BTX_GerSupplyCrane (run_supply_crane_build.sh):
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -nullrhi -DisablePlugins=Fab
Steps come from SUPPLY_CRANE_STEPS (comma list, default "assets,spawner,items,training"):
  assets    meshes (main, placement preview, collision boxes = complex collision), LODs, the BXP Blueprint: a copy of
            the Requisition Office BXP (unarmed, WallHoleDamage) with the crane mesh, holes on the sandbag / camo-concrete /
            Panther-sheet slots with the pits' sandbag debris, aim points, selection box, health notify levels and the
            BP_InitBuildingExp / health-swap graph pins (expansion type included)
  spawner   RTS_BP_RTSAsyncSpawner BuildingExpansionMap + BxpPreviewMeshMap entries
  items     placard icon texture + brush, DT_Items row (selected-unit name, tooltip, description, portrait)
  training  DT_TrainingOptions row Train_BTX_GerSupplyCrane and the Strike Division HQ Economy slot in DA_TrainingLayout
  rig       the working crane (run after assets, on a DLL with UBxpCraneRigComponent, e.g. the DebugGame editor):
            the moving parts _Upper/_Rope/_Grab as tagged components, the CraneRig component with the stops from
            Validation_Report.json and SM_GerSupplyCrane_Base as its built building mesh (the BP's init pins keep the
            full mesh for construction), holes on the base slots, no health level notifies (no mesh swap)
Blender source: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/StrikeDivisionCrane/Model (cr_build.py).
Log: Saved/SupplyCrane/build.log (also RTS_SUPPLY_CRANE_BUILD lines in the editor log). Rerun-safe.
"""
import csv
import io
import json
import os

import unreal

LOG_PATH = 'D:/UE5Projects/RTS_Survival/Saved/SupplyCrane/build.log'
os.makedirs(os.path.dirname(LOG_PATH), exist_ok=True)
_LOG = open(LOG_PATH, 'a', encoding='utf-8')


def log(msg):
    unreal.log('RTS_SUPPLY_CRANE_BUILD ' + msg)
    _LOG.write(msg + '\n')
    _LOG.flush()


EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary

MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/StrikeDivisionCrane/Model/'
NAME = 'SM_GerSupplyCrane'
GERBXPS = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps'
HOME = GERBXPS + '/SupplyCrane'
MESHES = HOME + '/Meshes'
BP_NAME = 'Ger_Bxp_SupplyCrane'
BP_PATH = HOME + '/' + BP_NAME
BASE_BP = ('/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerT2/CommunicationsCenter/'
           'BXPs/RequisitionOffice/Ger_Bxp_CommRequisitionOffice')
EXPANSION_TYPE = 'BTX_GerSupplyCrane'
ENUM_ATTR = 'BTX_GER_SUPPLY_CRANE'

MED_FACTORY_MESH = ('/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerT2/GerMedFactory/'
                    'BuildingMeshes/SM_GerMedFactory_BuildingMesh')
SDKFZ9_MATERIAL = ('/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerT2/'
                   'CommunicationsCenter/Skeleton/Materials/M_Sdkfz9')
METAL_SET = '/Game/RTS_Survival/Blueprints/Resources/Metal/Meshes/SM_MetalResource_BarrelSet1'
SLOT_MATERIALS = {
    'M_GerSandBagScaffold_Atlas': '/Game/RTS_Survival/Meshes/Props/SandBags/Textures/M_GerSandBagScaffold_Atlas',
    'M_TowerFrame_MetalVault': '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerEco/'
                               'Opel_MetalVault/Materials/M_TowerFrame_MetalVault',
    'M_PantherII_Sheets': '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/PantherII/Textures/'
                          'M_PantherII_Sheets',
    'M_GerCamoConcretePalet_Atlas': '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/'
                                    'GerBuildingAtlassing/M_GerCamoConcretePalet_Atlas',
    'M_RTS_MetalResource': '/Game/RTS_Survival/Blueprints/Resources/Metal/Meshes/Materials/M_RTS_MetalResource',
    'MI_BarrelCollection1_Cloth': '/Game/RTS_Survival/Meshes/Props/Barrels/BarrelCollection/MI_BarrelCollection1_Cloth',
    'M_BarrelCollection1': '/Game/RTS_Survival/Meshes/Props/Barrels/BarrelCollection/M_BarrelCollection1',
    'MI_Tire': '/Game/RTS_Survival/Meshes/Props/Construction/Tires/Textures/MI_Tire',
    'MI_PROXY_SM_Sdkfz9': '/Game/MI_PROXY_SM_Sdkfz9',
}
HOLE_HOME = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Meshes/Holes'
# Holes only where a shared NoGrid hole instance exists and the surface reads as a wall: the rim / deck, the cribs and
# the slewing house. Not on the lattice, ropes and outriggers (M_TowerFrame_MetalVault), the truck or the barrels.
HOLES = {
    'M_GerSandBagScaffold_Atlas': HOLE_HOME + '/MI_GerPit_GerSandBag_WallHoles',
    'M_GerCamoConcretePalet_Atlas': HOLE_HOME + '/MI_GerPit_GerCamoConcrete_WallHoles',
    'M_PantherII_Sheets': GERBXPS + '/SharedHoles/MI_M_PantherII_Sheets_WallHoles',
}
DEBRIS_PREFIX = HOLE_HOME + '/SM_GerPit_Debris_'
PREVIEW_MATERIAL = '/Game/RTS_Survival/Blueprints/Buildings/ConstructionPreview/Materials/MI_ConstructionPrev'
GRID = '/Engine/EngineMaterials/WorldGridMaterial'
SPAWNER = '/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner'
DT_ITEMS = '/Game/RTS_Survival/Blueprints/GameUI/BuildingUI/ExpansionItems/DT_Items'
DT_TRAINING = '/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DT_TrainingOptions'
LAYOUT = '/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DA_TrainingLayout'

# Kit metres (x right, y back, z up, gate -y) -> UE cm: (-y, -x, z) * 100 (cr_build.py's export frame).


def kit_to_ue(x, y, z):
    return unreal.Vector(-y * 100.0, -x * 100.0, z * 100.0)


# Aim points on surfaces that take holes: slewing house, the rim at the arm ends and the gate, the cribs.
AIM_POINTS_KIT = [(0.0, -2.4, 3.3), (0.0, 7.5, 0.4), (7.5, 0.0, 0.4), (-7.5, 0.0, 0.4), (2.6, -7.5, 0.4),
                  (-2.6, -7.5, 0.4), (2.7, -1.7, 0.25)]
# Selection, decal and progress bar over the whole 15.6 m yard; the boom top is at 9 m.
SELECTION_MIN = unreal.Vector(-790.0, -790.0, 0.0)
SELECTION_MAX = unreal.Vector(790.0, 790.0, 450.0)
LOD_SCREEN_SIZES = (1.0, 0.45, 0.22)
LOD_PERCENT = (1.0, 0.5, 0.25)


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError('missing ' + path)
    return asset


def save(asset):
    ok = EAL.save_loaded_asset(asset, False)
    if not ok:
        log('SAVE FAILED ' + asset.get_path_name())
    return ok


def ref(path):
    return '%s.%s' % (path, path.split('/')[-1])


def uecp(action, category='blueprint', **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        return json.loads(raw, strict=False)
    except ValueError:
        return {'raw': raw}


# ------------------------------------------------------------------------------------------------- meshes
def import_fbx(name, lightmap=True, dest=None):
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', False)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    ui.set_editor_property('import_animations', False)
    data = ui.get_editor_property('static_mesh_import_data')
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    data.set_editor_property('generate_lightmap_u_vs', lightmap)
    data.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task = unreal.AssetImportTask()
    task.filename = MODEL + name + '.FBX'
    task.destination_path = MESHES
    task.destination_name = dest or name
    task.automated = True
    task.save = False
    task.replace_existing = True
    task.options = ui
    TOOLS.import_asset_tasks([task])
    return load(MESHES + '/' + (dest or name))


def slot_names(mesh):
    return [str(m.get_editor_property('material_slot_name')) for m in mesh.get_editor_property('static_materials')]


def material_from_mesh(mesh_path, slot):
    mesh = load(mesh_path)
    for m in mesh.get_editor_property('static_materials'):
        if str(m.get_editor_property('material_slot_name')) == slot:
            return m.get_editor_property('material_interface')
    return None


def slot_material(slot):
    if slot in ('Sdkfz 9', 'Sdkfz_9'):
        # the truck body material of the SD building meshes (the Medium Factory's slot Sdkfz_9)
        return load(SDKFZ9_MATERIAL)
    if slot == 'M_RTS_MetalResource':
        # the metal resource barrel set's own material, so the heap looks like the metal fields
        mesh = load(METAL_SET)
        return mesh.get_editor_property('static_materials')[0].get_editor_property('material_interface')
    path = SLOT_MATERIALS.get(slot)
    return load(path) if path else None


def finish_mesh(mesh, material_for_slot, collision=None):
    for index, slot in enumerate(slot_names(mesh)):
        material = material_for_slot(slot)
        if material is None:
            log('  UNMAPPED SLOT %s %d %s' % (mesh.get_name(), index, slot))
            continue
        mesh.set_material(index, material)
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)
    if collision is not None:
        mesh.set_editor_property('complex_collision_mesh', collision)
        body = mesh.get_editor_property('body_setup')
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    save(mesh)


def add_lods(mesh):
    options = unreal.StaticMeshReductionOptions()
    options.set_editor_property('auto_compute_lod_screen_size', False)
    settings = []
    for size, pct in zip(LOD_SCREEN_SIZES, LOD_PERCENT):
        s = unreal.StaticMeshReductionSettings()
        s.set_editor_property('percent_triangles', pct)
        s.set_editor_property('screen_size', size)
        settings.append(s)
    options.set_editor_property('reduction_settings', settings)
    count = SMS.set_lods(mesh, options)
    log('LODs %s -> %d %s' % (mesh.get_name(), count, [mesh.get_num_triangles(i) for i in range(max(count, 0))]))
    save(mesh)


def import_meshes():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        collision = import_fbx(NAME + '_Collision', lightmap=False)
        main = import_fbx(NAME)
        preview = import_fbx(NAME + '_PreviewMesh')
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    finish_mesh(collision, lambda slot: load(GRID))
    finish_mesh(main, slot_material, collision)
    finish_mesh(preview, lambda slot: load(PREVIEW_MATERIAL), collision)
    add_lods(main)
    for m in (main, collision, preview):
        box = m.get_bounding_box()
        log('MESH %s tris=%d uv=%d slots=%s bounds=%s..%s' % (m.get_name(), m.get_num_triangles(0),
                                                           SMS.get_num_uv_channels(m, 0), slot_names(m), box.min, box.max))
    return main, preview


# ------------------------------------------------------------------------------------------------- blueprint
def bp_component(bp, name_prefix):
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), bp)
        if obj is not None and obj.get_name().split('_GEN_VARIABLE')[0] == name_prefix:
            return obj, handle
    return None, None


def bp_component_of_class(bp, cls):
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), bp)
        if obj is not None and isinstance(obj, cls):
            return obj
    return None


def debris_meshes():
    out = []
    i = 0
    while EAL.does_asset_exist(DEBRIS_PREFIX + str(i)):
        out.append(load(DEBRIS_PREFIX + str(i)))
        i += 1
    return out


def configure_holes(component, main):
    """The pits' sandbag hole settings (hole size 0.85 per mm calibre, NoGrid), one hole MI per holeable slot."""
    materials = [load(HOLES[s]) if s in HOLES else None for s in slot_names(main)]
    component.set_editor_property('WallMeshComponentName', 'BuildingMeshComponent')
    component.set_editor_property('DamagedMaterials', materials)
    component.set_editor_property('DebrisMeshes', debris_meshes())
    hole = unreal.WallChunkHoleSettings()
    hole.import_text('(MinCalibreMm=20,HoleRadiusPerCalibreMm=0.850000,HoleRadiusPerSqrtDamage=5.000000,'
                     'GuaranteedChunkRadius=45.000000,MaxHoleRadius=220.000000,MaxHiddenShareWhileAlive=0.650000)')
    component.set_editor_property('HoleSettings', hole)
    grid = unreal.WallHoleGridSettings()
    grid.import_text('(GridAxis=NoGrid,CellSize=150.000000,CellBreakRadiusShare=0.750000,BakeReachShare=0.350000,'
                     'GrowRadiusShare=0.700000,MinHoleRadius=12.000000,HoleCentreOutsetShare=0.000000,'
                     'AreaPerDebrisPiece=3600.000000,MaxPiecesPerHit=5,CollapsePieceSpacing=110.000000,'
                     'MaxCollapsePieces=120)')
    component.set_editor_property('GridSettings', grid)
    log('holes on slots %s, %d debris pieces' % ([s for s in slot_names(main) if s in HOLES],
                                                  len(component.get_editor_property('DebrisMeshes'))))


def place_helpers(bp):
    centre = (SELECTION_MIN + SELECTION_MAX) * 0.5
    half = (SELECTION_MAX - SELECTION_MIN) * 0.5
    selection, _ = bp_component(bp, 'bpSelectionArea')
    if selection:
        selection.set_editor_property('relative_location', centre)
        selection.set_editor_property('box_extent', half)
    decal, _ = bp_component(bp, 'SelectedDecal')
    if decal:
        decal.set_editor_property('relative_location', unreal.Vector(centre.x, centre.y, 0))
    bar, _ = bp_component(bp, 'ProgressBarWidget')
    if bar:
        bar.set_editor_property('relative_location', unreal.Vector(240.0, 0.0, 1050.0))
    nav, _ = bp_component(bp, 'NavModifier')
    if nav:
        nav.set_editor_property('failsafe_extent', half)
    return centre, half


def set_graph_pins(main, construction=None):
    """Building mesh pins -> `main`; the construction mesh pin -> `construction` (default: the same mesh)."""
    construction = construction or main
    snap = uecp('get_blueprint_graph', blueprint_path=BP_PATH, graph_name='EventGraph', detail='full',
                include_unconnected_pins=True)
    nodes = snap.get('nodes', [])
    init = [n for n in nodes if any(p.get('name') == 'NewBuildingExpansionType' for p in n.get('pins', []))]
    log('init nodes %d (graph nodes %d)' % (len(init), len(nodes)))
    if len(init) != 1:
        log('graph keys ' + json.dumps(snap)[:800])
        raise RuntimeError('BP_InitBuildingExp node not found')
    for pin, value in (('NewBuildingMesh', main.get_path_name()), ('NewConstructionMesh', construction.get_path_name()),
                       ('NewBuildingExpansionType', EXPANSION_TYPE)):
        r = uecp('set_pin_default', blueprint_path=BP_PATH, graph_name='EventGraph', node_id=init[0]['id'],
                 pin_name=pin, value=value)
        log('pin %s -> %s' % (pin, json.dumps(r)[:200]))
    health = uecp('get_blueprint_graph', blueprint_path=BP_PATH, graph_name='Bp_OnHealthChanged', detail='full',
                  include_unconnected_pins=True)
    for n in health.get('nodes', []):
        if any(p.get('name') == 'NewMesh' for p in n.get('pins', [])):
            r = uecp('set_pin_default', blueprint_path=BP_PATH, graph_name='Bp_OnHealthChanged', node_id=n['id'],
                     pin_name='NewMesh', value=main.get_path_name())
            log('health SetStaticMesh pin -> %s' % json.dumps(r)[:200])


def build_bp(main):
    if not EAL.does_asset_exist(BP_PATH):
        EAL.duplicate_asset(BASE_BP, BP_PATH)
    bp = load(BP_PATH)
    building, _ = bp_component(bp, 'BuildingMeshComponent')
    building.set_editor_property('static_mesh', main)
    building.set_editor_property('relative_location', unreal.Vector(0, 0, 0))
    building.set_editor_property('relative_rotation', unreal.Rotator(0, 0, 0))
    centre, half = place_helpers(bp)
    health, _ = bp_component(bp, 'Health')
    if health:
        hl = unreal.HealthLevel
        levels = [getattr(hl, n) for n in dir(hl) if n.isupper() and ''.join(c for c in n if c.isdigit()) in ('100', '50')]
        health.set_editor_property('HealthLevelsToNotifyOn', levels)
        log('health notify levels %s' % [str(x) for x in health.get_editor_property('HealthLevelsToNotifyOn')])
    holes = bp_component_of_class(bp, unreal.WallHoleDamageComponent)
    if holes is None:
        raise RuntimeError('copied BXP has no WallHoleDamage component')
    configure_holes(holes, main)
    cdo = unreal.get_default_object(bp.generated_class())
    bp.modify()
    aims = [kit_to_ue(*p) for p in AIM_POINTS_KIT]
    cdo.set_editor_property('AimOffsetPoints', aims)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    set_graph_pins(main)
    r = uecp('compile_blueprint', blueprint_path=BP_PATH)
    log('compile ' + json.dumps(r)[:400])
    log('BP saved=%s centre=%s half=%s aims=%s' % (EAL.save_asset(BP_PATH, False), centre, half,
                                                  [(round(a.x), round(a.y), round(a.z)) for a in aims]))
    bp = load(BP_PATH)
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), bp)
        if obj is not None:
            extra = ''
            if isinstance(obj, unreal.StaticMeshComponent):
                sm = obj.get_editor_property('static_mesh')
                extra = 'mesh=%s' % (sm.get_name() if sm else None)
            log('  comp %s %s %s' % (obj.get_name(), obj.get_class().get_name(), extra))


def assets():
    log('== assets')
    main, preview = import_meshes()
    build_bp(main)


# ------------------------------------------------------------------------------------------------- working crane rig
# The crane works while its field defense queue counts down (UBxpCraneRigComponent). The built crane is the base mesh
# plus three moving parts on their own pivots; the full SM_GerSupplyCrane stays the construction mesh (and the preview).
RIG_PARTS = (('CraneUpper', '_Upper', 'CraneSlew'), ('CraneRope', '_Rope', 'CraneRope'), ('CraneGrab', '_Grab', 'CraneGrab'))
RIG_HOLD_SECONDS = (1.2, 1.6, 1.2)
REPORT = MODEL + 'Validation_Report.json'


def ue_vec(values):
    return unreal.Vector(float(values[0]), float(values[1]), float(values[2]))


def import_rig_meshes():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        # Its own asset: SM_GerSupplyCrane_Collision (boom and grab boxes at the concept pose) stays with the
        # construction mesh, which stands in that pose; the base gets the swept house block without them.
        collision = import_fbx(NAME + '_Collision', lightmap=False, dest=NAME + '_BaseCollision')
        base = import_fbx(NAME + '_Base')
        parts = {suffix: import_fbx(NAME + suffix) for _, suffix, _ in RIG_PARTS}
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    finish_mesh(collision, lambda slot: load(GRID))
    finish_mesh(base, slot_material, collision)
    add_lods(base)
    for mesh in parts.values():
        finish_mesh(mesh, slot_material)
    for m in [base, collision] + list(parts.values()):
        box = m.get_bounding_box()
        log('MESH %s tris=%d slots=%s bounds=%s..%s' % (m.get_name(), m.get_num_triangles(0), slot_names(m), box.min,
                                                     box.max))
    return base, parts


def add_component(bp, parent_handle, cls, name):
    obj, handle = bp_component(bp, name)
    if obj is not None:
        return obj
    params = unreal.AddNewSubobjectParams(parent_handle=parent_handle, new_class=cls, blueprint_context=bp)
    handle, fail = SDS.add_new_subobject(params)
    if not fail.is_empty():
        raise RuntimeError('adding %s failed: %s' % (name, fail))
    SDS.rename_subobject(handle, unreal.Text(name))
    return SLIB.get_object(SLIB.get_data(handle))


def set_part(comp, mesh, tag, location, scale=None):
    comp.set_editor_property('static_mesh', mesh)
    comp.set_editor_property('relative_location', location)
    comp.set_editor_property('relative_rotation', unreal.Rotator(0, 0, 0))
    comp.set_editor_property('relative_scale3d', scale or unreal.Vector(1, 1, 1))
    comp.set_editor_property('component_tags', [tag])
    comp.set_editor_property('can_ever_affect_navigation', False)
    comp.set_collision_profile_name('NoCollision')


def stop_health_swap(bp):
    """The copied office's Bp_OnHealthChanged swaps BuildingMeshComponent's mesh at 100 % / 50 % health. The crane has no
    damaged mesh, and that swap would put the whole crane back over the rig: notify on no health level at all. (A
    component property, so no graph edit: the UECP graph bridge is not in a DebugGame editor.)"""
    health, _ = bp_component(bp, 'Health')
    if health is None:
        raise RuntimeError('crane BP has no Health component')
    health.set_editor_property('HealthLevelsToNotifyOn', [])
    log('health notify levels -> %s' % list(health.get_editor_property('HealthLevelsToNotifyOn')))


def rig():
    log('== rig')
    with open(REPORT, encoding='utf-8') as f:
        report = json.load(f)['rig']
    base, parts = import_rig_meshes()
    bp = load(BP_PATH)
    building, building_handle = bp_component(bp, 'BuildingMeshComponent')
    building.set_editor_property('static_mesh', base)
    upper = add_component(bp, building_handle, unreal.StaticMeshComponent, 'CraneUpper')
    _, upper_handle = bp_component(bp, 'CraneUpper')
    rope = add_component(bp, upper_handle, unreal.StaticMeshComponent, 'CraneRope')
    grab = add_component(bp, upper_handle, unreal.StaticMeshComponent, 'CraneGrab')
    set_part(upper, parts['_Upper'], 'CraneSlew', ue_vec(report['slew_pivot_ue_cm']))
    set_part(rope, parts['_Rope'], 'CraneRope', ue_vec(report['rope_rel_to_upper_ue_cm']),
             unreal.Vector(1, 1, report['rope_length_cm'] / report['rope_mesh_length_cm']))
    set_part(grab, parts['_Grab'], 'CraneGrab', ue_vec(report['grab_rel_to_upper_ue_cm']))
    crane = add_component(bp, bp_component(bp, 'BuildingMeshComponent')[1], unreal.BxpCraneRigComponent, 'CraneRig')
    stops = []
    for stop, hold in zip(report['stops'], RIG_HOLD_SECONDS):
        item = unreal.BxpCraneRigStop()
        item.set_editor_property('slew_yaw_offset_deg', stop['ue_yaw_offset_deg'])
        item.set_editor_property('drop_cm', stop['drop_cm'])
        item.set_editor_property('hold_seconds', hold)
        stops.append(item)
    crane.set_editor_property('m_stops', stops)
    crane.set_editor_property('m_rope_mesh_length_cm', report['rope_mesh_length_cm'])
    # BP_InitBuildingExp keeps the whole crane as construction and building mesh; the rig swaps the building mesh
    crane.set_editor_property('m_built_building_mesh', base)
    holes = bp_component_of_class(bp, unreal.WallHoleDamageComponent)
    configure_holes(holes, base)
    stop_health_swap(bp)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    log('rig BP saved=%s stops=%s' % (EAL.save_asset(BP_PATH, False),
                                      [(x['name'], x['ue_yaw_offset_deg'], x['drop_cm']) for x in report['stops']]))


# ------------------------------------------------------------------------------------------------- registration
def spawner():
    log('== spawner')
    bp = load(SPAWNER)
    cdo = unreal.get_default_object(bp.generated_class())
    key = getattr(unreal.BuildingExpansionType, ENUM_ATTR)
    classes = cdo.get_editor_property('BuildingExpansionMap')
    previews = cdo.get_editor_property('BxpPreviewMeshMap')
    before = (len(classes), len(previews))
    classes[key] = unreal.load_class(None, BP_PATH + '.' + BP_NAME + '_C')
    previews[key] = load(MESHES + '/' + NAME + '_PreviewMesh')
    bp.modify()
    cdo.set_editor_property('BuildingExpansionMap', classes)
    cdo.set_editor_property('BxpPreviewMeshMap', previews)
    ok = unreal.EditorLoadingAndSavingUtils.save_packages([bp.get_outermost()], False)
    cdo = unreal.get_default_object(bp.generated_class())
    log('spawner before=%s after=%s saved=%s' % (before, (len(cdo.get_editor_property('BuildingExpansionMap')),
                                                          len(cdo.get_editor_property('BxpPreviewMeshMap'))), ok))


TITLE = 'Supply Crane'
TOOLTIP = 'Crane yard for metal stores'
DESCRIPTION = ('A grab crane on a parked Sd.Kfz. 9 in a cross-shaped sandbag yard, swinging '
               '<Text_Accent>metal barrels</> between the stores in its three arms. Needs a Gamma Facility.')
ICON_HOME = '/Game/RTS_Survival/Textures/GameUI/UnitIcons/Ger/BuildingExpansions'
ICON_NAME = 'T_Ger_Bxp_SupplyCrane'
ICON_PNG = 'D:/UE_Assets/Icons/TrainingUI/Expansions/Ger/' + ICON_NAME + '.png'
TEMPLATE_BRUSH = '/Game/RTS_Survival/Blueprints/GameUI/BuildingUI/ExpansionOptions/SB_OptionImage_37mmFLak'
TEMPLATE_ITEM_ROW = 'BTX_GerCommRequisitionOffice'
TEMPLATE_TRAINING_ROW = 'Train_BTX_GerRailPakBunker'


def icon_brush():
    task = unreal.AssetImportTask()
    task.filename = ICON_PNG
    task.destination_path = ICON_HOME
    task.destination_name = ICON_NAME
    task.automated = True
    task.replace_existing = True
    task.save = False
    TOOLS.import_asset_tasks([task])
    texture = load(ICON_HOME + '/' + ICON_NAME)
    texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property('srgb', True)
    log('icon texture saved=%s' % save(texture))
    brush_path = ICON_HOME + '/' + ICON_NAME + '_Brush'
    brush_asset = load(brush_path) if EAL.does_asset_exist(brush_path) else TOOLS.duplicate_asset(
        ICON_NAME + '_Brush', ICON_HOME, load(TEMPLATE_BRUSH))
    brush = brush_asset.get_editor_property('brush')
    brush.set_editor_property('resource_object', texture)
    brush_asset.set_editor_property('brush', brush)
    log('icon brush saved=%s' % save(brush_asset))
    return brush_path


def items():
    log('== items')
    brush = icon_brush()
    dt = load(DT_ITEMS)
    raw = unreal.DataTableFunctionLibrary.export_data_table_to_csv_string(dt)
    reader = csv.reader(io.StringIO(raw))
    header = next(reader)
    rows = [r for r in reader if r]
    index = {h: i for i, h in enumerate(header)}
    by_name = {r[0]: r for r in rows}
    row = by_name.get(EXPANSION_TYPE)
    if row is None:
        row = list(by_name[TEMPLATE_ITEM_ROW])
        row[0] = EXPANSION_TYPE
        rows.append(row)
    for k, v in (('Name', TITLE), ('Tooltip', TOOLTIP), ('Description', DESCRIPTION)):
        if k in index:
            row[index[k]] = v
    row[index['Built_ImageBrush']] = "/Script/Engine.SlateBrushAsset'%s'" % ref(brush)
    out = io.StringIO()
    writer = csv.writer(out, lineterminator='\n')
    writer.writerow(header)
    writer.writerows(rows)
    before = len(by_name)
    dt.modify()
    problems = unreal.DataTableFunctionLibrary.fill_data_table_from_csv_string(dt, out.getvalue())
    saved = unreal.EditorLoadingAndSavingUtils.save_packages([dt.get_outermost()], False)
    log('DT_Items rows %d -> %d problems=%s saved=%s brush=%s' % (before, len(rows), problems, saved, brush))
    return brush


def localized(key, value):
    escaped = value.replace('\\', '\\\\').replace('"', '\\"')
    return 'NSLOCTEXT("FieldDefenses", "%s", "%s")' % (key, escaped)


def training_row(brush):
    table = load(DT_TRAINING)
    rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    template = next(r for r in rows if r['Name'] == TEMPLATE_TRAINING_ROW)
    name = 'Train_' + EXPANSION_TYPE
    row = dict(template)
    row['Name'] = name
    row['ImageBrush'] = "/Script/Engine.SlateBrushAsset'%s'" % ref(brush)
    row['Description'] = localized(name + '_Description', DESCRIPTION)
    row['Tooltip'] = localized(name + '_Tooltip', TITLE)
    row['Title'] = localized(name + '_Title', '<Text_Title>%s</>' % TITLE)
    before = {r['Name']: r for r in rows if r['Name'] != name}
    rows = [r for r in rows if r['Name'] != name] + [row]
    unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows))
    after = {r['Name']: r for r in json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))}
    changed = [n for n, r in before.items() if after.get(n) != r]
    if changed or name not in after:
        raise RuntimeError('DT_TrainingOptions round trip changed %s, new row present %s' % (changed[:5], name in after))
    log('training row %s saved %s' % (name, EAL.save_loaded_asset(table, False)))


def layout_slot():
    layout = load(LAYOUT)
    factions = layout.get_editor_property('faction_layouts')
    keys = [k for k in factions.keys() if 'STRIKE' in str(k).upper()]
    if len(keys) != 1:
        raise RuntimeError('strike division faction key not found in %s' % [str(k) for k in factions.keys()])
    faction = factions[keys[0]]
    buildings = faction.get_editor_property('buildings')
    hq_key = next(k for k in buildings.keys() if 'NOMADIC_GER_HQ:' in str(k).upper())
    hq = buildings[hq_key]
    sections = list(hq.get_editor_property('sub_sections'))
    crane = getattr(unreal.BuildingExpansionType, ENUM_ATTR)
    done = False
    for section in sections:
        if str(section.get_editor_property('display_name')) != 'Economy':
            continue
        slots = list(section.get_editor_property('slots'))
        if any(s.get_editor_property('field_defense_type') == crane for s in slots):
            done = True
            break
        # the last empty slot of the nine (C++ default: MakeDefaultHeadquartersLayout's DoctrineEconomySlot)
        empty = [i for i, s in enumerate(slots)
                 if str(s.get_editor_property('unit_type')).endswith('NONE') or 'UN_TYPE_NONE' in str(s.get_editor_property('unit_type'))]
        if not empty:
            raise RuntimeError('Economy has no empty slot: %s' % [str(s.get_editor_property('unit_type')) for s in slots])
        new_slot = unreal.TrainingLayoutSlot()
        new_slot.set_editor_property('unit_type', unreal.AllUnitType.UN_TYPE_BUILDING_EXPANSION)
        new_slot.set_editor_property('field_defense_type', crane)
        slots[empty[-1]] = new_slot
        section.set_editor_property('slots', slots)
        log('Economy slot %d -> %s (%d slots)' % (empty[-1], EXPANSION_TYPE, len(slots)))
        done = True
    if not done:
        raise RuntimeError('no Economy section in the Strike Division HQ layout')
    hq.set_editor_property('sub_sections', sections)
    buildings[hq_key] = hq
    faction.set_editor_property('buildings', buildings)
    factions[keys[0]] = faction
    layout.modify()
    layout.set_editor_property('faction_layouts', factions)
    log('layout saved %s' % EAL.save_loaded_asset(layout, False))


def training():
    log('== training')
    brush = ICON_HOME + '/' + ICON_NAME + '_Brush'
    if not EAL.does_asset_exist(brush):
        brush = icon_brush()
    training_row(brush)
    layout_slot()


STEPS = os.environ.get('SUPPLY_CRANE_STEPS', 'assets,spawner,items,training').split(',')
log('run steps=%s' % STEPS)
for step in STEPS:
    try:
        {'assets': assets, 'spawner': spawner, 'items': items, 'training': training, 'rig': rig}[step]()
    except Exception as error:  # report and carry on with the next step
        import traceback
        log('STEP FAILED %s: %s\n%s' % (step, error, traceback.format_exc()))
log('done')
_LOG.close()
