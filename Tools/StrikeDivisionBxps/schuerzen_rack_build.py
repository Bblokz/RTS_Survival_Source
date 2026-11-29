"""SD Medium Tank Factory Schuerzen rack (A3b Schwenkkran): every Unreal asset, built headless.

Run in a throwaway DebugGame editor (the enum value BTX_GerMedFactorySchuerzenRack only exists in the new DLL):
  UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -nullrhi -DisablePlugins=Fab
  (run_schuerzen_build.sh). Steps come from SCHUERZEN_STEPS in the environment (comma list, default "assets"):
  assets   MF_RigidPieceVAT_Loop, the two loop masters, VAT textures, meshes, loop MIs, the BXP Blueprint (components,
           holes, aim points, graph pins incl. the expansion type)
  spawner  RTS_BP_RTSAsyncSpawner BuildingExpansionMap + BxpPreviewMeshMap entries (fails with error 32 while another
           editor holds the package)
  items    DT_Items row (name, tooltip, description, borrowed placard brush)
Log: Saved/SchuerzenRack/build.log (also RTS_SCHUERZEN_BUILD lines in the editor log). Rerun-safe.
"""
import csv
import io
import json
import os

import unreal

LOG_PATH = 'D:/UE5Projects/RTS_Survival/Saved/SchuerzenRack/build.log'
os.makedirs(os.path.dirname(LOG_PATH), exist_ok=True)
_LOG = open(LOG_PATH, 'a', encoding='utf-8')


def log(msg):
    unreal.log('RTS_SCHUERZEN_BUILD ' + msg)
    _LOG.write(msg + '\n')
    _LOG.flush()


EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary

MODEL = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/StrikeDivisionBXPs/MedFactory_SchuerzenRack/Model/'
HLSL = 'D:/UE5Projects/RTS_Survival/Source/Tools/NomadicDeploy/rigid_piece_vat_loop.hlsl'
NAME = 'SM_GerMedFactory_SchuerzenRack'
TEX = 'T_GerMedFactory_SchuerzenRack'
GERBXPS = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps'
HOME = GERBXPS + '/MedFactory/SchuerzenRack'
MESHES = HOME + '/Meshes'
MATS = HOME + '/Materials'
BP_PATH = HOME + '/Ger_Bxp_MedFactorySchuerzenRack'
BASE_BP = GERBXPS + '/MechDepot/WurfrahmenShop/Ger_Bxp_MechDepotWurfrahmenShop'
SHARED = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/NomadicDeploy/Materials'
MF_PATH = SHARED + '/MF_RigidPieceVAT_Loop'
DEFAULT_TEX = SHARED + '/T_NomadicDeploy_VatDefault'
MODULE = '/Game/RTS_Survival/Meshes/Military/MilitaryBaseScene/ModuleAtlas/M_MB_ModuleAtlas'
PROPS = '/Game/RTS_Survival/Meshes/Military/MilitaryBaseScene/Props/Atlas/M_MB_PropsAtlas'
# Loop masters: static-only copies of the atlases' _NomadicDeploy masters with MF_RigidPieceVAT_Loop behind the same
# NomadicDeploy switch (the Pantherturm crane can reuse them).
LOOP_MASTERS = {
    'M_MB_ModuleAtlas': (MODULE + '_NomadicDeploy', MODULE + '_VatLoop'),
    'M_MB_PropsAtlas': (PROPS + '_NomadicDeploy', PROPS + '_VatLoop'),
}
SLOT_MATERIALS = {'M_MB_ModuleAtlas': MODULE, 'M_MB_PropsAtlas': PROPS}
HOLES = {'M_MB_ModuleAtlas': GERBXPS + '/SharedHoles/MI_M_MB_ModuleAtlas_WallHoles',
         'M_MB_PropsAtlas': GERBXPS + '/SharedHoles/MI_M_MB_PropsAtlas_WallHoles'}
PREVIEW_MATERIAL = '/Game/RTS_Survival/Blueprints/Buildings/ConstructionPreview/Materials/MI_ConstructionPrev'
GRID = '/Engine/EngineMaterials/WorldGridMaterial'
SOCKETS = ('Roof', 'Davit', 'Crate', 'Hood')
LOOP_SECONDS = 20.0
LOOP_FRAMES = 181.0
CLOCK_INDEX = 35
BOUNDS_EXTENSION = 320.0          # cm: the sling and plate travel 3.9 m from their modelled pose (radius 2.6 m)
EXPANSION_TYPE = 'BTX_GerMedFactorySchuerzenRack'
SPAWNER = '/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner'
DT = '/Game/RTS_Survival/Blueprints/GameUI/BuildingUI/ExpansionItems/DT_Items'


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


# ------------------------------------------------------------------------------------------------- material function
def build_loop_mf():
    if EAL.does_asset_exist(MF_PATH):
        log('MF exists ' + MF_PATH)
        return load(MF_PATH)
    mf = TOOLS.create_asset('MF_RigidPieceVAT_Loop', SHARED, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    mf.set_editor_property('description', 'Looping rigid-piece VAT offset (UV4-5, CPD 35 clock, VatLoop* params; '
                                          'Tools/NomadicDeploy/rigid_piece_vat_loop.hlsl)')

    def node(cls, x, y):
        return MEL.create_material_expression_in_function(mf, cls, x, y)
    custom = node(unreal.MaterialExpressionCustom, 0, 0)
    custom.set_editor_property('code', open(HLSL, encoding='utf-8').read())
    custom.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property('description', 'RigidPieceVatLoopOffsetLocal')
    inputs = []
    for n in ('LP', 'U4', 'U5', 'Clock', 'T', 'Seconds', 'Frames', 'OffsetTex', 'RotTex'):
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', n)
        inputs.append(ci)
    custom.set_editor_property('inputs', inputs)
    MEL.connect_material_expressions(node(unreal.MaterialExpressionPreSkinnedPosition, -700, -360), '', custom, 'LP')
    for k, uv in enumerate((4, 5)):
        tc = node(unreal.MaterialExpressionTextureCoordinate, -700, -260 + 80 * k)
        tc.set_editor_property('coordinate_index', uv)
        MEL.connect_material_expressions(tc, '', custom, 'U%d' % uv)
    clock = node(unreal.MaterialExpressionScalarParameter, -700, -80)
    clock.set_editor_property('parameter_name', 'VatLoopClock')
    clock.set_editor_property('use_custom_primitive_data', True)
    clock.set_editor_property('primitive_data_index', CLOCK_INDEX)
    MEL.connect_material_expressions(clock, '', custom, 'Clock')
    time = node(unreal.MaterialExpressionTime, -700, 0)
    time.set_editor_property('ignore_pause', False)
    MEL.connect_material_expressions(time, '', custom, 'T')
    for k, (pname, default, pin) in enumerate((('VatLoopSeconds', LOOP_SECONDS, 'Seconds'),
                                               ('VatLoopFrames', LOOP_FRAMES, 'Frames'))):
        p = node(unreal.MaterialExpressionScalarParameter, -700, 80 + 80 * k)
        p.set_editor_property('parameter_name', pname)
        p.set_editor_property('default_value', default)
        MEL.connect_material_expressions(p, '', custom, pin)
    default_tex = load(DEFAULT_TEX)
    for k, (pin, pname) in enumerate((('OffsetTex', 'VatLoopOffset'), ('RotTex', 'VatLoopRot'))):
        t = node(unreal.MaterialExpressionTextureObjectParameter, -700, 260 + 160 * k)
        t.set_editor_property('parameter_name', pname)
        t.set_editor_property('texture', default_tex)
        t.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        MEL.connect_material_expressions(t, '', custom, pin)
    to_world = node(unreal.MaterialExpressionTransform, 300, 0)
    to_world.set_editor_property('transform_source_type', unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
    to_world.set_editor_property('transform_type', unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    MEL.connect_material_expressions(custom, '', to_world, '')
    out = node(unreal.MaterialExpressionFunctionOutput, 600, 0)
    out.set_editor_property('output_name', 'WorldPositionOffset')
    MEL.connect_material_expressions(to_world, '', out, '')
    MEL.update_material_function(mf)
    log('MF built ' + MF_PATH + ' saved=%s' % save(mf))
    return mf


def build_loop_master(source, target, mf):
    if EAL.does_asset_exist(target):
        log('master exists ' + target)
        return load(target)
    EAL.duplicate_asset(source, target)
    material = load(target)
    lib = unreal.NomadicDeployEditorLibrary
    switch, _ = lib.get_world_position_offset_input(material)
    if switch is None:
        raise RuntimeError('no WPO input on ' + target)
    calls = [e for e in MEL.get_inputs_for_material_expression(material, switch)
             if isinstance(e, unreal.MaterialExpressionMaterialFunctionCall)]
    if len(calls) != 1:
        raise RuntimeError('expected one function call behind the WPO switch of %s, got %s' % (target, calls))
    calls[0].set_material_function(mf)
    lib.refresh_material(material)
    log('master %s from %s: %s saved=%s' % (target, source, lib.describe_world_position_offset(material), save(material)))
    return material


# ------------------------------------------------------------------------------------------------- textures + meshes
def import_vat_textures():
    out = {}
    for suffix in ('VatLoopOffset', 'VatLoopRot'):
        name = TEX + '_' + suffix
        task = unreal.AssetImportTask()
        task.filename = MODEL + name + '.exr'
        task.destination_path = HOME + '/Textures'
        task.destination_name = name
        task.replace_existing = True
        task.automated = True
        task.save = False
        TOOLS.import_asset_tasks([task])
        tex = load(HOME + '/Textures/' + name)
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_HDR)
        tex.set_editor_property('srgb', False)
        tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property('never_stream', True)
        tex.set_editor_property('filter', unreal.TextureFilter.TF_BILINEAR)
        tex.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_16_BIT_DATA)
        log('texture %s %dx%d saved=%s' % (name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y(), save(tex)))
        out[suffix] = tex
    return out


def import_fbx(filename, destination, name, lightmap=True):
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
    task.filename = filename
    task.destination_path = destination
    task.destination_name = name
    task.automated = True
    task.save = False
    task.replace_existing = True
    task.options = ui
    TOOLS.import_asset_tasks([task])
    return load(destination + '/' + name)


def slot_names(mesh):
    return [str(m.get_editor_property('material_slot_name')) for m in mesh.get_editor_property('static_materials')]


def finish_mesh(mesh, material_for_slot, collision=None, sockets=()):
    for index, slot in enumerate(slot_names(mesh)):
        path = material_for_slot(slot)
        if path is None:
            log('  UNMAPPED SLOT %s %d %s' % (mesh.get_name(), index, slot))
            continue
        mesh.set_material(index, load(path) if isinstance(path, str) else path)
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)
    for socket_name in sockets:
        socket = mesh.find_socket(socket_name)
        if socket:
            socket.set_editor_property('relative_rotation', unreal.Rotator(0, 0, 0))
            socket.set_editor_property('relative_scale', unreal.Vector(1, 1, 1))
    if collision is not None:
        mesh.set_editor_property('complex_collision_mesh', collision)
        body = mesh.get_editor_property('body_setup')
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    save(mesh)


def loop_instance(slot, master, textures):
    name = 'MI_GerMedFactory_SchuerzenRack_Loop_' + ('Module' if 'Module' in slot else 'Props')
    path = MATS + '/' + name
    if EAL.does_asset_exist(path):
        mi = load(path)
    else:
        mi = TOOLS.create_asset(name, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, master)
    MEL.set_material_instance_static_switch_parameter_value(mi, 'NomadicDeploy', True)
    MEL.set_material_instance_texture_parameter_value(mi, 'VatLoopOffset', textures['VatLoopOffset'])
    MEL.set_material_instance_texture_parameter_value(mi, 'VatLoopRot', textures['VatLoopRot'])
    MEL.set_material_instance_scalar_parameter_value(mi, 'VatLoopSeconds', LOOP_SECONDS)
    MEL.set_material_instance_scalar_parameter_value(mi, 'VatLoopFrames', LOOP_FRAMES)
    MEL.update_material_instance(mi)
    log('loop MI %s parent=%s saved=%s' % (name, master.get_name(), save(mi)))
    return mi


def import_meshes(textures):
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        collision = import_fbx(MODEL + NAME + '_Collision.FBX', MESHES, NAME + '_Collision', lightmap=False)
        main = import_fbx(MODEL + NAME + '.FBX', MESHES, NAME)
        construction = import_fbx(MODEL + NAME + '_Construction.FBX', MESHES, NAME + '_Construction')
        loop = import_fbx(MODEL + NAME + '_Loop.FBX', MESHES, NAME + '_Loop', lightmap=False)
        preview = import_fbx(MODEL + NAME + '_PreviewMesh.FBX', MESHES, NAME + '_PreviewMesh')
        debris = [import_fbx(MODEL + '%s_Debris_%d.FBX' % (NAME, i), MESHES + '/Debris', '%s_Debris_%d' % (NAME, i),
                             lightmap=False) for i in range(6)]
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    finish_mesh(collision, lambda slot: GRID)
    finish_mesh(main, lambda slot: SLOT_MATERIALS.get(slot), collision, SOCKETS)
    finish_mesh(construction, lambda slot: SLOT_MATERIALS.get(slot), collision)
    finish_mesh(preview, lambda slot: PREVIEW_MATERIAL, collision)
    for piece in debris:
        finish_mesh(piece, lambda slot: SLOT_MATERIALS.get(slot))
    # loop mesh: VAT data in UV4-5 needs full precision; no lightmap channel generated over it; bounds cover the travel
    mis = {slot: loop_instance(slot, load(LOOP_MASTERS[slot][1]), textures) for slot in LOOP_MASTERS}
    build = SMS.get_lod_build_settings(loop, 0)
    build.use_full_precision_u_vs = True
    build.generate_lightmap_u_vs = False
    build.recompute_normals = False
    build.recompute_tangents = False
    SMS.set_lod_build_settings(loop, 0, build)
    loop.set_editor_property('light_map_coordinate_index', 1)
    loop.set_editor_property('positive_bounds_extension', unreal.Vector(BOUNDS_EXTENSION, BOUNDS_EXTENSION, BOUNDS_EXTENSION))
    loop.set_editor_property('negative_bounds_extension', unreal.Vector(BOUNDS_EXTENSION, BOUNDS_EXTENSION, BOUNDS_EXTENSION))
    finish_mesh(loop, lambda slot: mis.get(slot))
    for m in (main, construction, loop, collision, preview):
        box = m.get_bounding_box()
        log('MESH %s tris=%d uv=%d slots=%s bounds=%s..%s' % (m.get_name(), m.get_num_triangles(0),
                                                           SMS.get_num_uv_channels(m, 0), slot_names(m), box.min, box.max))
    for s in SOCKETS:
        sock = main.find_socket(s)
        log('  socket %s %s' % (s, sock.get_editor_property('relative_location') if sock else 'MISSING'))
    return main, construction, loop, debris, mis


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


def uecp(action, category='blueprint', **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        return json.loads(raw, strict=False)
    except ValueError:
        return {'raw': raw}


def configure_holes(component, materials, debris):
    component.set_editor_property('WallMeshComponentName', 'BuildingMeshComponent')
    component.set_editor_property('DamagedMaterials', materials)
    component.set_editor_property('DebrisMeshes', debris)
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


def place_helpers(bp, mesh):
    box = mesh.get_bounding_box()
    centre = (box.min + box.max) * 0.5
    half = (box.max - box.min) * 0.5
    selection, _ = bp_component(bp, 'bpSelectionArea')
    if selection:
        # The rack stands on the 4-5 m hall roof: the box covers it from the roof up, not the factory below.
        selection.set_editor_property('relative_location', unreal.Vector(centre.x, centre.y, centre.z))
        selection.set_editor_property('box_extent', unreal.Vector(half.x, half.y, half.z))
    decal, _ = bp_component(bp, 'SelectedDecal')
    if decal:
        decal.set_editor_property('relative_location', unreal.Vector(centre.x, centre.y, 0))
    bar, _ = bp_component(bp, 'ProgressBarWidget')
    if bar:
        bar.set_editor_property('relative_location', unreal.Vector(centre.x, centre.y, box.max.z + 150))
    nav, _ = bp_component(bp, 'NavModifier')
    if nav:
        nav.set_editor_property('failsafe_extent', unreal.Vector(half.x, half.y, half.z))
    return centre, half


def ensure_loop_component(bp, loop_mesh, mis):
    comp, handle = bp_component(bp, 'VatLoopMesh')
    if comp is None:
        _, parent = bp_component(bp, 'BuildingMeshComponent')
        params = unreal.AddNewSubobjectParams(parent_handle=parent, new_class=unreal.StaticMeshComponent,
                                              blueprint_context=bp)
        handle, fail = SDS.add_new_subobject(params)
        if not fail.is_empty():
            raise RuntimeError('add VatLoopMesh failed: %s' % fail)
        SDS.rename_subobject(handle, unreal.Text('VatLoopMesh'))
        comp = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), bp)
    comp.set_editor_property('static_mesh', loop_mesh)
    comp.set_editor_property('override_materials', [mis[s] for s in slot_names(loop_mesh)])
    comp.set_editor_property('component_tags', ['VatLoop'])
    comp.set_collision_profile_name('NoCollision')
    comp.set_editor_property('can_character_step_up_on', unreal.CanBeCharacterBase.ECB_NO)
    comp.set_editor_property('generate_overlap_events', False)
    comp.set_editor_property('cast_shadow', True)
    comp.set_editor_property('relative_location', unreal.Vector(0, 0, 0))
    log('loop component %s mesh=%s tags=%s' % (comp.get_name(), loop_mesh.get_name(), comp.get_editor_property('component_tags')))
    return comp


def set_graph_pins(main, construction):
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
        r = uecp('set_pin_default', blueprint_path=BP_PATH, graph_name='EventGraph', node_id=init[0]['id'], pin_name=pin,
                 value=value)
        log('pin %s -> %s' % (pin, json.dumps(r)[:200]))
    health = uecp('get_blueprint_graph', blueprint_path=BP_PATH, graph_name='Bp_OnHealthChanged', detail='full',
                  include_unconnected_pins=True)
    for n in health.get('nodes', []):
        if any(p.get('name') == 'NewMesh' for p in n.get('pins', [])):
            r = uecp('set_pin_default', blueprint_path=BP_PATH, graph_name='Bp_OnHealthChanged', node_id=n['id'],
                     pin_name='NewMesh', value=main.get_path_name())
            log('health SetStaticMesh pin -> %s' % json.dumps(r)[:200])


def build_bp(main, construction, loop, debris, mis):
    if not EAL.does_asset_exist(BP_PATH):
        EAL.duplicate_asset(BASE_BP, BP_PATH)
    bp = load(BP_PATH)
    building, _ = bp_component(bp, 'BuildingMeshComponent')
    building.set_editor_property('static_mesh', main)
    centre, half = place_helpers(bp, construction)
    health, _ = bp_component(bp, 'Health')
    if health:
        health.set_editor_property('HealthLevelsToNotifyOn', [])
    holes = bp_component_of_class(bp, unreal.WallHoleDamageComponent)
    if holes is None:
        raise RuntimeError('copied BXP has no WallHoleDamage component')
    configure_holes(holes, [load(HOLES.get(s)) if HOLES.get(s) else None for s in slot_names(main)], debris)
    ensure_loop_component(bp, loop, mis)
    cdo = unreal.get_default_object(bp.generated_class())
    bp.modify()
    aims = [main.find_socket(n).get_editor_property('relative_location') for n in SOCKETS]
    cdo.set_editor_property('AimOffsetPoints', aims)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    set_graph_pins(main, construction)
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
                extra = 'mesh=%s tags=%s' % (sm.get_name() if sm else None, list(obj.get_editor_property('component_tags')))
            log('  comp %s %s %s' % (obj.get_name(), obj.get_class().get_name(), extra))


def assets():
    log('== assets')
    mf = build_loop_mf()
    for slot, (source, target) in LOOP_MASTERS.items():
        build_loop_master(source, target, mf)
    textures = import_vat_textures()
    main, construction, loop, debris, mis = import_meshes(textures)
    build_bp(main, construction, loop, debris, mis)


# ------------------------------------------------------------------------------------------------- registration
def spawner():
    log('== spawner')
    bp = load(SPAWNER)
    cdo = unreal.get_default_object(bp.generated_class())
    key = getattr(unreal.BuildingExpansionType, 'BTX_GER_MED_FACTORY_SCHUERZEN_RACK')
    classes = cdo.get_editor_property('BuildingExpansionMap')
    previews = cdo.get_editor_property('BxpPreviewMeshMap')
    before = (len(classes), len(previews))
    classes[key] = unreal.load_class(None, BP_PATH + '.Ger_Bxp_MedFactorySchuerzenRack_C')
    previews[key] = load(MESHES + '/' + NAME + '_PreviewMesh')
    bp.modify()
    cdo.set_editor_property('BuildingExpansionMap', classes)
    cdo.set_editor_property('BxpPreviewMeshMap', previews)
    ok = unreal.EditorLoadingAndSavingUtils.save_packages([bp.get_outermost()], False)
    cdo = unreal.get_default_object(bp.generated_class())
    log('spawner before=%s after=%s saved=%s' % (before, (len(cdo.get_editor_property('BuildingExpansionMap')),
                                                          len(cdo.get_editor_property('BxpPreviewMeshMap'))), ok))


ROW = {
    'Name': 'Schuerzen Rack',
    'Tooltip': 'Trained tanks get skirts',
    'Description': 'A Schuerzen loft and a hand-cranked davit on the hall roof. Tanks this factory trains while it '
                   'stands come out with <Text_Accent>add-on skirt armour</> (Pz III M, Hetzer).',
}
# Borrowed until a placard icon is rendered: the Pz III M spaced-armour unit's training brush if found, else the 37mm.
ICON_CANDIDATES = ('/Game/RTS_Survival/Textures/GameUI/UnitIcons/Ger/BuildingExpansions/T_Ger_Bxp_MedFactorySchuerzenRack_Brush',
                   '/Game/RTS_Survival/Blueprints/GameUI/BuildingUI/ExpansionOptions/SB_OptionImage_37mmFLak')


def items():
    log('== items')
    dt = load(DT)
    raw = unreal.DataTableFunctionLibrary.export_data_table_to_csv_string(dt)
    reader = csv.reader(io.StringIO(raw))
    header = next(reader)
    rows = [r for r in reader if r]
    index = {h: i for i, h in enumerate(header)}
    by_name = {r[0]: r for r in rows}
    row = by_name.get(EXPANSION_TYPE)
    if row is None:
        row = list(by_name['BTX_GerMechDepotWurfrahmenShop'])
        row[0] = EXPANSION_TYPE
        rows.append(row)
    for k, v in ROW.items():
        row[index[k]] = v
    brush = next((p for p in ICON_CANDIDATES if EAL.does_asset_exist(p)), None)
    if brush:
        row[index['Built_ImageBrush']] = "/Script/Engine.SlateBrushAsset'%s'" % ref(brush)
    out = io.StringIO()
    writer = csv.writer(out, lineterminator='\n')
    writer.writerow(header)
    writer.writerows(rows)
    before = len(by_name)
    dt.modify()
    problems = unreal.DataTableFunctionLibrary.fill_data_table_from_csv_string(dt, out.getvalue())
    saved = EAL.save_loaded_asset(dt, False)
    log('DT_Items rows %d -> %d problems=%s saved=%s brush=%s' % (before, len(rows), problems, saved, brush))


STEPS = os.environ.get('SCHUERZEN_STEPS', 'assets').split(',')
log('run steps=%s' % STEPS)
for step in STEPS:
    try:
        {'assets': assets, 'spawner': spawner, 'items': items}[step]()
    except Exception as error:  # report and carry on with the next step
        import traceback
        log('STEP FAILED %s: %s\n%s' % (step, error, traceback.format_exc()))
log('done')
_LOG.close()
