"""Flak 88 bunker death + rubble (2026-11-29): run in a headless editor on the main checkout.

    UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi -DisablePlugins=Fab

1. Imports SM_BF_Flak88Bunker_Rubble (Blender: GerBreakthroughBuildings/Flak88Bunker/Rubble, concept C picked by the user)
   next to the bunker's meshes; concrete = MI_BF_Flak88Bunker_Rubble_Concrete (faction UV-tile concrete, no curvature map:
   the bunker's maps follow the bunker's lightmap layout), rebar and gun wreck = MI_RTS_Destroyed_Metal.
2. BP_Flak88BunkerRubble: an Actor with only the rubble mesh. No emitters (user: no smoke or fire stays). The mesh's two UCX
   hulls round the gun wreck block and affect navigation; the floor slab and wall foot have no collision.
3. Ger_BXP_Flak88Bunker gets a death (it had none: no BP_OnUnitDies, no PitDefenseComponent):
   BP_OnUnitDies -> FlakBunkerDeathEffects (weapons off, gun + rounds hidden, death transform stored, explosion and heavy
   smoke round the footprint, debris burst with ground smoke) -> 1.2 s -> StartBunkerSink (VerticalDestruction 850 cm over
   8 s in NS_DestructionSmoke_Large) -> 1.0 s -> SpawnBunkerRubble (DestroyAndSpawnActors: the rubble at the death transform;
   the sinking hull still covers it, then sinks away from it). Every smoke system is a one-shot that ends on its own.
Writes a log next to this file. Saves only after a compile with no errors.
"""
import json
import os

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
LOG = os.path.join(HERE, 'ue_flak88_bunker_death.log')
FBX = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/GerBreakthroughBuildings/Flak88Bunker/Rubble/SM_BF_Flak88Bunker_Rubble.FBX'
FOLDER = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/Flak88Bunker'
MESH_DIR = FOLDER + '/Mesh'
MESH = MESH_DIR + '/SM_BF_Flak88Bunker_Rubble'
CONCRETE_PARENT = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/MI_BF_SootedFortress_UVTile'
CONCRETE = MESH_DIR + '/MI_BF_Flak88Bunker_Rubble_Concrete'
METAL = '/Game/RTS_Survival/Materials/Destroyed/MI_RTS_Destroyed_Metal'
RUBBLE_BP = FOLDER + '/BP_Flak88BunkerRubble'
BUNKER = FOLDER + '/Ger_BXP_Flak88Bunker'

FX = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/'
ASSET_VARS = [  # name, type, default, tooltip
    ('DeathSmokeSystem', 'object:NiagaraSystem', FX + 'NS_DestructionSmoke.NS_DestructionSmoke',
     'Smoke at the four corners when the bunker dies.'),
    ('SinkSmokeSystem', 'object:NiagaraSystem', FX + 'NS_DestructionSmoke_Large.NS_DestructionSmoke_Large',
     'Smoke the bunker sinks in.'),
    ('DeathDebrisSystem', 'object:NiagaraSystem',
     '/Game/RTS_Survival/ImpactSfxVfx/4SuperHeavyCalibre/Stone/NS_RTSDebrisExplosion_Huge.NS_RTSDebrisExplosion_Huge',
     'Concrete debris burst with ground smoke at the centre.'),
    ('DeathExplosionSystem', 'object:NiagaraSystem',
     '/Game/RTS_Survival/SpecialEffects/AA_OptimExplosions/NS_RTS_Explosion_Medium_6.NS_RTS_Explosion_Medium_6',
     'The ready rounds going up on the roof.'),
    ('CollapseSound', 'object:SoundBase',
     '/Game/RTS_Survival/Sounds/Explosions/BuildingCollapse/LargeBuildingCollapse/Cue_LargeBuilding_Collapse.Cue_LargeBuilding_Collapse',
     'Collapse rumble when the bunker dies.'),
    ('CollapseAttenuation', 'object:SoundAttenuation', '/Game/RTS_Survival/Sounds/Settings/Collapse/Att_Collapse.Att_Collapse', ''),
    ('CollapseConcurrency', 'object:SoundConcurrency', '/Game/RTS_Survival/Sounds/Settings/Collapse/SC_Collapse.SC_Collapse', ''),
]
STATE_VARS = [
    ('DeathLocation', 'vector', 'Where the bunker stood when it died: the rubble spawns here.'),
    ('DeathRotation', 'rotator', 'The bunker\'s rotation when it died: the rubble spawns with it.'),
]

lines = []
FAILED = []


def log(*a):
    s = ' '.join(str(x) for x in a)
    lines.append(s)
    unreal.log('[F88DEATH] ' + s)
    with open(LOG, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines))


def ub(action, args, cat='blueprint'):
    try:
        r = unreal.UECPScriptBridge.dispatch(cat, action, json.dumps(args))
        try:
            return json.loads(r)
        except Exception:
            return {'raw': r}
    except Exception as e:
        return {'ok': False, 'error': str(e)}


def show(label, r):
    ok = r.get('ok') if isinstance(r, dict) else None
    log(label, ok, json.dumps(r)[:6000] if ok is not True else '')
    return r


# ------------------------------------------------------------------------------------------------- 1. mesh
def import_mesh():
    task = unreal.AssetImportTask()
    task.filename = FBX
    task.destination_path = MESH_DIR
    task.destination_name = 'SM_BF_Flak88Bunker_Rubble'
    task.automated = True
    task.replace_existing = True
    task.save = False
    ui = unreal.FbxImportUI()
    ui.import_mesh = True
    ui.import_as_skeletal = False
    ui.import_materials = False
    ui.import_textures = False
    ui.import_animations = False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    sm = ui.static_mesh_import_data
    sm.combine_meshes = True
    sm.auto_generate_collision = False
    sm.one_convex_hull_per_ucx = True
    sm.generate_lightmap_u_vs = False
    sm.import_mesh_lo_ds = False
    sm.remove_degenerates = True
    sm.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    task.options = ui
    # import into a fresh asset (reimports over a mesh have corrupted LODs here), and with the legacy FBX path:
    # Interchange drops UCX hulls and ignores FbxImportUI (ue_flak88_bunker_import.py)
    if unreal.EditorAssetLibrary.does_asset_exist(MESH):
        log('delete old mesh', unreal.EditorAssetLibrary.delete_asset(MESH))
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    try:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    mesh = unreal.load_asset(MESH)
    if mesh is None:
        raise RuntimeError('rubble mesh import failed')
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    conc = unreal.load_asset(CONCRETE)
    if conc is None:
        conc = tools.create_asset('MI_BF_Flak88Bunker_Rubble_Concrete', MESH_DIR, unreal.MaterialInstanceConstant,
                                  unreal.MaterialInstanceConstantFactoryNew())
        unreal.MaterialEditingLibrary.set_material_instance_parent(conc, unreal.load_asset(CONCRETE_PARENT))
    metal = unreal.load_asset(METAL)
    mats = list(mesh.static_materials)
    log('slots', [str(m.material_slot_name) for m in mats])
    for i in range(len(mats)):
        mesh.set_material(i, conc if i == 0 else metal)
    mesh.set_editor_property('light_map_coordinate_index', 1)
    body = mesh.get_editor_property('body_setup')
    if body:
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
    n_ucx = unreal.EditorStaticMeshLibrary.get_convex_collision_count(mesh)
    bounds = mesh.get_bounds()
    log('mesh', MESH, 'tris', unreal.EditorStaticMeshLibrary.get_number_verts(mesh, 0), 'verts lod0', 'ucx', n_ucx,
        'extent', bounds.box_extent, 'origin', bounds.origin)
    for p in (CONCRETE, MESH):
        log('save', p, unreal.EditorAssetLibrary.save_asset(p, only_if_is_dirty=False))
    return mesh


# ------------------------------------------------------------------------------------------------- 2. rubble actor
def rubble_actor(mesh):
    bp = unreal.load_asset(RUBBLE_BP)
    if bp is None:
        f = unreal.BlueprintFactory()
        f.set_editor_property('parent_class', unreal.Actor)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset('BP_Flak88BunkerRubble', FOLDER, unreal.Blueprint, f)
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = sub.k2_gather_subobject_data_for_blueprint(bp)
    comp = None
    for h in handles:
        o = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h))
        if isinstance(o, unreal.StaticMeshComponent):
            comp = o
    if comp is None:
        params = unreal.AddNewSubobjectParams(parent_handle=handles[0], new_class=unreal.StaticMeshComponent, blueprint_context=bp)
        new_handle, fail = sub.add_new_subobject(params)
        sub.rename_subobject(new_handle, unreal.Text('RubbleMesh'))
        comp = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(new_handle))
    comp.set_editor_property('static_mesh', mesh)
    comp.set_collision_profile_name('BlockAll')
    comp.set_editor_property('can_ever_affect_navigation', True)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    log('rubble bp', RUBBLE_BP, 'component', comp.get_name(), 'mesh', comp.get_editor_property('static_mesh'))
    log('save', RUBBLE_BP, unreal.EditorAssetLibrary.save_asset(RUBBLE_BP, only_if_is_dirty=False))


# ------------------------------------------------------------------------------------------------- 3. bunker death
def corner(name, x, y):
    return [
        {'op': 'call', 'func': 'KismetMathLibrary.TransformLocation',
         'args': {'T': '$BunkerTransform', 'Location': f'=MakeVector({x}, {y}, 150)'}, 'as': name},
        {'op': 'call', 'func': 'NiagaraFunctionLibrary.SpawnSystemAtLocation',
         'args': {'SystemTemplate': '$DeathSmokeSystem', 'Location': f'${name}',
                  'Scale': '=MakeVector(1.6, 1.6, 1.6)'}},
    ]


DEATH_EFFECTS = {
    'function': 'FlakBunkerDeathEffects',
    'body': [
        {'op': 'call', 'func': 'Self.DisableAllWeapons'},
        {'op': 'prop_get', 'object': '$Howitzer', 'property': 'ChildActor', 'as': 'Gun'},
        {'op': 'is_valid', 'value': '$Gun', 'then': [
            {'op': 'call', 'func': 'Actor.SetActorHiddenInGame', 'target': '$Gun', 'args': {'bNewHidden': True}},
            {'op': 'call', 'func': 'Actor.SetActorEnableCollision', 'target': '$Gun', 'args': {'bNewActorEnableCollision': False}}]},
        {'op': 'call', 'func': 'SceneComponent.SetVisibility', 'target': '$Rounds', 'args': {'bNewVisibility': False}},
        {'op': 'call', 'func': 'Actor.GetTransform', 'as': 'BunkerTransform'},
        {'op': 'call', 'func': 'Actor.K2_GetActorLocation', 'as': 'Here'},
        {'op': 'call', 'func': 'Actor.K2_GetActorRotation', 'as': 'Facing'},
        {'op': 'set_var', 'var': 'DeathLocation', 'value': '$Here'},
        {'op': 'set_var', 'var': 'DeathRotation', 'value': '$Facing'},
        # the ready rounds go up on the roof, then the hull fills with smoke round the whole footprint
        {'op': 'call', 'func': 'KismetMathLibrary.TransformLocation',
         'args': {'T': '$BunkerTransform', 'Location': '=MakeVector(-100, 185, 420)'}, 'as': 'PitTop'},
        {'op': 'call', 'func': 'NiagaraFunctionLibrary.SpawnSystemAtLocation',
         'args': {'SystemTemplate': '$DeathExplosionSystem', 'Location': '$PitTop',
                  'Scale': '=MakeVector(1.5, 1.5, 1.5)'}},
        {'op': 'call', 'func': 'GameplayStatics.PlaySoundAtLocation',
         'args': {'Sound': '$CollapseSound', 'Location': '$Here',
                  'AttenuationSettings': '$CollapseAttenuation', 'ConcurrencySettings': '$CollapseConcurrency'}},
    ] + corner('SmokeFrontLeft', 550, 520) + corner('SmokeFrontRight', 550, -520) + corner('SmokeRearLeft', -550, 520)
      + corner('SmokeRearRight', -550, -520) + [
        {'op': 'call', 'func': 'KismetMathLibrary.TransformLocation',
         'args': {'T': '$BunkerTransform', 'Location': '=MakeVector(0, 0, 200)'}, 'as': 'Centre'},
        {'op': 'call', 'func': 'NiagaraFunctionLibrary.SpawnSystemAtLocation',
         'args': {'SystemTemplate': '$DeathDebrisSystem', 'Location': '$Centre'}, 'as': 'Debris'},
        {'op': 'is_valid', 'value': '$Debris', 'then': [
            {'op': 'call', 'func': 'NiagaraComponent.SetVariableBool', 'target': '$Debris', 'args': {'InVariableName': 'UseGroundSmoke', 'InValue': True}},
            {'op': 'call', 'func': 'NiagaraComponent.SetVariableBool', 'target': '$Debris', 'args': {'InVariableName': 'UseMuzzleSmoke', 'InValue': False}},
            {'op': 'call', 'func': 'NiagaraComponent.SetVariableFloat', 'target': '$Debris', 'args': {'InVariableName': 'SizeMlt', 'InValue': 2.8}},
            {'op': 'call', 'func': 'NiagaraComponent.SetVariableFloat', 'target': '$Debris', 'args': {'InVariableName': 'LifetimeMlt', 'InValue': 2.5}},
            {'op': 'call', 'func': 'NiagaraComponent.SetVariableFloat', 'target': '$Debris', 'args': {'InVariableName': 'NormalizedWeaponCalibre', 'InValue': 1.0}},
            {'op': 'call', 'func': 'NiagaraComponent.SetVariableVec3', 'target': '$Debris', 'args': {'InVariableName': 'GroundZOffset', 'InValue': '=MakeVector(0, 0, 200)'}}]},
    ],
}

START_SINK = {
    'function': 'StartBunkerSink',
    'body': [
        {'op': 'make_struct', 'struct': 'RTSVerticalCollapseSettings', 'as': 'Sink',
         'fields': {'DeltaZ': 850.0, 'CollapseTime': 8.0, 'MinRandomYaw': 2.0, 'MaxRandomYaw': 6.0,
                    'MinPitchRoll': 2.0, 'MaxPitchRoll': 5.0, 'bDestroyPostVerticalCollapse': True}},
        {'op': 'make_struct', 'struct': 'CollapseFX', 'as': 'SinkFX',
         'fields': {'CollapseVfx': '$SinkSmokeSystem', 'VfxScale': '=MakeVector(1.8, 1.8, 1.8)'}},
        {'op': 'call', 'func': 'Self.VerticalDestruction', 'args': {'CollapseSettings': '$Sink', 'CollapseFX': '$SinkFX'}},
    ],
}

SPAWN_RUBBLE = {
    'function': 'SpawnBunkerRubble',
    'body': [
        # DestroyAndSpawnActors adds the offset to the actor's current (sinking) location and uses the rotation as is
        {'op': 'call', 'func': 'Actor.K2_GetActorLocation', 'as': 'Now'},
        {'op': 'make_struct', 'struct': 'Transform', 'as': 'RubbleTransform',
         'fields': {'Location': '=$DeathLocation - $Now', 'Rotation': '$DeathRotation', 'Scale3D': '=MakeVector(1, 1, 1)'}},
        {'op': 'make_struct', 'struct': 'DestroySpawnActor', 'as': 'Rubble',
         'fields': {'ActorToSpawn': RUBBLE_BP + '.BP_Flak88BunkerRubble_C', 'SpawnTransform': '$RubbleTransform'}},
        {'op': 'make_array', 'as': 'ToSpawn', 'items': ['$Rubble']},
        # the sink (8 s, started 1 s ago) destroys the bunker first; this delay is only the fallback
        {'op': 'make_struct', 'struct': 'DestroySpawnActorsParameters', 'as': 'SpawnParams',
         'fields': {'ActorsToSpawn': '$ToSpawn', 'DelayTillDestroyActor': 8.0}},
        {'op': 'make_struct', 'struct': 'CollapseFX', 'as': 'NoFX', 'fields': {}},
        {'op': 'call', 'func': 'Self.DestroyAndSpawnActors', 'args': {'SpawnParams': '$SpawnParams', 'CollapseFX': '$NoFX'}},
    ],
}


ON_DIES = {
    'function': 'BP_OnUnitDies',
    'body': [
        {'op': 'call', 'func': 'Self.FlakBunkerDeathEffects'},
        {'op': 'call', 'func': 'KismetSystemLibrary.K2_SetTimer',
         'args': {'FunctionName': 'StartBunkerSink', 'Time': 1.2, 'bLooping': False}},
        {'op': 'call', 'func': 'KismetSystemLibrary.K2_SetTimer',
         'args': {'FunctionName': 'SpawnBunkerRubble', 'Time': 2.2, 'bLooping': False}},
    ],
}


def bunker_death():
    for name, typ, tip in STATE_VARS:
        show('var ' + name, ub('add_variable', {'blueprint_path': BUNKER, 'variable_name': name, 'variable_type': typ,
                                                'category': 'Death', 'tooltip': tip}))
    for name, typ, default, tip in ASSET_VARS:
        show('var ' + name, ub('add_variable', {'blueprint_path': BUNKER, 'variable_name': name, 'variable_type': typ,
                                                'category': 'Death', 'tooltip': tip, 'instance_editable': False}))
    show('compile vars', ub('compile_blueprint', {'blueprint_path': BUNKER}))
    for name, typ, default, tip in ASSET_VARS:
        show('default ' + name, ub('set_blueprint_variable_default', {'blueprint_path': BUNKER, 'variable_name': name,
                                                                       'default_value': default}))
    for spec in (DEATH_EFFECTS, START_SINK, SPAWN_RUBBLE):
        if show(spec['function'], ub('synthesize_graph', dict(spec, blueprint=BUNKER))).get('ok') is not True:
            FAILED.append(spec['function'])
    show('compile funcs', ub('compile_blueprint', {'blueprint_path': BUNKER}))

    # BP_OnUnitDies as an override function (the graph builder's placed event node comes out of date): effects now,
    # then one-shot timers start the sink and spawn the rubble (functions cannot hold Delay nodes)
    show('override BP_OnUnitDies', ub('override_function', {'blueprint_path': BUNKER, 'function_name': 'BP_OnUnitDies'}))
    if show('BP_OnUnitDies body', ub('synthesize_graph', dict(ON_DIES, blueprint=BUNKER))).get('ok') is not True:
        FAILED.append('BP_OnUnitDies')
    log('graphs', ub('get_blueprint_graph', {'blueprint_path': BUNKER, 'graph_name': 'EventGraph', 'detail': 'summary'}).get('graphs_available'))
    log('BP_OnUnitDies graph', json.dumps(ub('get_blueprint_graph', {'blueprint_path': BUNKER, 'graph_name': 'BP_OnUnitDies', 'detail': 'summary'}))[:3000])
    c = show('compile', ub('compile_blueprint', {'blueprint_path': BUNKER}))
    errors = c.get('error_count', c.get('errors_count', -1)) if isinstance(c, dict) else -1
    log('compile errors', errors, json.dumps(c)[:2000])
    if errors == 0 and c.get('ok') is True and not c.get('action_required') and not FAILED:
        log('save', BUNKER, unreal.EditorAssetLibrary.save_asset(BUNKER, only_if_is_dirty=False))
    else:
        log('NOT SAVED: compile errors')


def main():
    log('start')
    stage = os.environ.get('F88_STAGE', 'all')
    mesh = import_mesh() if stage in ('all', 'mesh') else unreal.load_asset(MESH)
    if stage in ('all', 'mesh'):
        rubble_actor(mesh)
    if stage in ('all', 'death'):
        bunker_death()
    log('done')


main()
