"""Builds the Soviet Bofors 40 mm team weapon: a gun its crew lifts and carries (no wheels), its squad and spawner row.

Run headless (Development editor with the carry C++, UECP plugin enabled for the graph and montage-slot actions):
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<this file> -unattended -nullrhi -DisablePlugins=Fab
Steps by name as script args (default: all, in order):
  montages  Montage_TW_Bofors_Settle (deploy/pack placeholder from the base pose) and Montage_TW_Bofors_CarryWalk
            (FullBody, from AN_AirSupply_CarryBucket: arms down at the sides, the inner hand holds the gun)
  animbp    AnimBp_TW_Bofors: a copy of the embedded Bofors anim BP reparented to UTeamWeaponAnimationInstance
  wreck     SM_Bofors_Wreck (static copy of the gun mesh, Geometry Script) and DestroyedTW_Bofors
  gun       Rus_TW_Bofors: copy of the Flak 37 team weapon (pushed, 360 traverse) with the Bofors mesh, weapon
            Bofors_40MM_TW, carry settings, crew posts and the Flak 37 dig-in pit
  squad     Rus_TWSquad_Bofors: copy of the 53-K squad (Soviet crew) with five riflemen
  spawner   RTS_BP_RTSAsyncSpawner SetupRusSquads row Squad_Rus_Bofors -> Rus_TWSquad_Bofors
Existing copies are reused (a windowless editor dies on the delete-loaded-Blueprint dialog); every step sets its
values again. Blueprints are saved only when their compile reports no errors. Log: Saved/BoforsTW/build_log.txt.
"""
import json
import sys
import traceback
import unreal

ROOT = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/Bofors40MM'
BOF = '/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/Bofors'
FLAK = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Flak37mm'
S53K = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/53K_45MM'
INFANTRY_SKELETON = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Skeletons/InfantryMaster_Skeleton'
CARRY_SOURCE = '/Game/RTS_Survival/Blueprints/Environment/SovietAirSupply/Anims/AN_AirSupply_CarryBucket'
MOSIN = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Rus/RusBasic/Rus_Inf_Mosin.Rus_Inf_Mosin_C'
SPAWNER = '/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner'
DIG_IN_PIT = '/Game/RTS_Survival/Meshes/Props/TeamWeaponDigIn/SM_TWDigIn_Ger_TW_Flak37MM.SM_TWDigIn_Ger_TW_Flak37MM'

ANIMBP = ROOT + '/AnimBp_TW_Bofors'
SETTLE = ROOT + '/Montage_TW_Bofors_Settle'
CARRY = ROOT + '/Montage_TW_Bofors_CarryWalk'
WRECK_MESH = ROOT + '/SM_Bofors_Wreck'
WRECK = ROOT + '/DestroyedTW_Bofors'
GUN = ROOT + '/Rus_TW_Bofors'
SQUAD = ROOT + '/Rus_TWSquad_Bofors'

LAUNCH_SOUND = '/Game/RTS_Survival/Sounds/WeaponSounds/SmallCaliber/37mmAuto/S_FireWeapon_37MMAuto.S_FireWeapon_37MMAuto'
# Gun frame: x forward (barrel to +243), the body spans about x -97..+100 and y -90..+90; 140 cm high.
# Carriers stand beside the body, arms hanging (hands 40 cm out from the pelvis at hip height), so the inner hand is
# on the gun's side at about 60 cm above its base once it is lifted 35 cm.
CARRIER_POSTS = [(55.0, -122.0, 0.0), (55.0, 122.0, 0.0), (-55.0, -122.0, 0.0), (-55.0, 122.0, 0.0)]
CREW_SPOTS = {'Loader': (-120.0, 95.0), 'Spotter': (-125.0, -110.0), 'Commander': (-320.0, -100.0)}
CREW_SPOT_HEIGHT = 21.165
BORE_HEIGHT = 110.0
CARRY_SPEED = 90.0
LIFT_HEIGHT = 35.0
LIFT_SPEED = 60.0
DEPLOY_TIME = 2.5
SQUAD_SIZE = 5

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
APE = unreal.AnimPoseExtensions
LOG = []


def log(*parts):
    line = ' '.join(str(p) for p in parts)
    LOG.append(line)
    unreal.log('BOFORS_TW ' + line)


def uecp(category, action, **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        return json.loads(raw, strict=False)
    except ValueError:
        return {'raw': raw}


def duplicate(source, target):
    if not EAL.does_asset_exist(target):
        log('duplicate', source.split('/')[-1], '->', target.split('/')[-1], EAL.duplicate_asset(source, target) is not None)
    return unreal.load_asset(target)


def compile_and_save(path):
    bp = unreal.load_asset(path)
    result = uecp('blueprint', 'compile_blueprint', blueprint_path=path)
    errors = result.get('error_count', 0)
    log('compile', path.split('/')[-1], 'errors', errors, json.dumps(result.get('errors', ''))[:600])
    if errors not in (0, None):
        log('NOT SAVED', path)
        return False
    saved = unreal.EditorLoadingAndSavingUtils.save_packages([bp.get_outermost()], False)
    log('saved', path.split('/')[-1], saved)
    return saved


def graph_nodes(path, graph):
    result = uecp('blueprint', 'get_blueprint_graph', blueprint_path=path, graph_name=graph, detail='full',
                  include_unconnected_pins=True)
    return result.get('nodes', [])


def set_pin(path, graph, node_id, pin, value):
    result = uecp('blueprint', 'set_pin_default', blueprint_path=path, graph_name=graph, node_id=node_id,
                  pin_name=pin, value=value)
    log('pin', path.split('/')[-1], pin, '=', value[-60:], 'ok' if result.get('ok', True) else json.dumps(result)[:300])


def node_with(nodes, title, pin=None):
    for node in nodes:
        if node.get('title') != title:
            continue
        if pin is None or any(p.get('name') == pin for p in node.get('pins', [])):
            return node['id']
    raise RuntimeError('no node %s with pin %s' % (title, pin))


def components(path):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    found = {}
    bp = unreal.load_asset(path)
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        data = sds.k2_find_subobject_data_from_handle(handle)
        # Inherited components: get_object returns the PARENT's template; edits must go to this blueprint's
        # override template (inheritable component handler), which get_object_for_blueprint returns.
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(data, bp)
        if obj is not None:
            found[obj.get_name().replace('_GEN_VARIABLE', '')] = obj
    return found


# ------------------------------------------------------------------------------------------------ montages
def stance_speed(sequence):
    """Ground speed of an in-place walk: how fast the planted (lower) foot slides back along +Y (forward)."""
    length = sequence.get_play_length()
    samples = 80
    speeds = []
    previous = None
    for i in range(samples + 1):
        pose = APE.get_anim_pose_at_time(sequence, length * i / samples, unreal.AnimPoseEvaluationOptions())
        feet = [APE.get_bone_pose(pose, bone, unreal.AnimPoseSpaces.WORLD).translation for bone in ('foot_l', 'foot_r')]
        if previous is not None:
            planted = 0 if feet[0].z < feet[1].z else 1
            speeds.append(-(feet[planted].y - previous[planted].y) / (length / samples))
        previous = feet
    speeds.sort()
    return speeds[len(speeds) // 2]


def build_montages():
    if not EAL.does_asset_exist(SETTLE):
        base = unreal.load_asset(BOF + '/Animations/Anim_Bofors_Base')
        factory = unreal.AnimMontageFactory()
        factory.set_editor_property('source_animation', base)
        factory.set_editor_property('target_skeleton', base.get_editor_property('skeleton'))
        AT.create_asset(SETTLE.split('/')[-1], ROOT, unreal.AnimMontage, factory)
    log('settle montage saved', EAL.save_asset(SETTLE, False))

    source = unreal.load_asset(CARRY_SOURCE)
    if not EAL.does_asset_exist(CARRY):
        factory = unreal.AnimMontageFactory()
        factory.set_editor_property('source_animation', source)
        factory.set_editor_property('target_skeleton', unreal.load_asset(INFANTRY_SKELETON))
        AT.create_asset(CARRY.split('/')[-1], ROOT, unreal.AnimMontage, factory)
    montage = unreal.load_asset(CARRY)
    reply = unreal.UECPScriptBridge.dispatch('animation', 'set_montage_slot_name',
                                             json.dumps({'montage_path': CARRY, 'new_slot_name': 'FullBody'}))
    for blend_name in ('blend_in', 'blend_out'):
        blend = montage.get_editor_property(blend_name)
        blend.set_editor_property('blend_time', 0.25)
        montage.set_editor_property(blend_name, blend)
    log('carry montage slot', str(reply)[:160], 'saved', EAL.save_asset(CARRY, False))
    natural = stance_speed(source)
    log('carry walk natural speed', round(natural, 1))
    return natural


# ------------------------------------------------------------------------------------------------ anim bp
def build_animbp():
    duplicate(BOF + '/AnimBp_Bofors', ANIMBP)
    bp = unreal.load_asset(ANIMBP)
    cdo = unreal.get_default_object(bp.generated_class())
    if not isinstance(cdo, unreal.TeamWeaponAnimationInstance):
        log('reparent', unreal.BlueprintEditorLibrary.reparent_blueprint(bp, unreal.TeamWeaponAnimationInstance.static_class()))
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
    bp.modify()
    base = unreal.load_asset(BOF + '/Animations/Anim_Bofors_Base')
    sequences = cdo.get_editor_property('sequences')
    sequences.set_editor_property('packed_sequence', base)
    sequences.set_editor_property('deployed_sequence', base)
    cdo.set_editor_property('sequences', sequences)
    gun = cdo.get_editor_property('gun_montages')
    gun.set_editor_property('fire_montage', unreal.load_asset(BOF + '/Animations/Montage_Bofors_Fire'))
    cdo.set_editor_property('gun_montages', gun)
    legs = cdo.get_editor_property('deploy_and_mvt_montages')
    legs.set_editor_property('deploy_to_packed', unreal.load_asset(SETTLE))
    legs.set_editor_property('move_fwd_montage', None)
    cdo.set_editor_property('deploy_and_mvt_montages', legs)
    unreal.EditorLoadingAndSavingUtils.save_packages([bp.get_outermost()], False)
    compile_and_save(ANIMBP)
    cdo = unreal.get_default_object(unreal.load_asset(ANIMBP).generated_class())
    log('animbp parent ok', isinstance(cdo, unreal.TeamWeaponAnimationInstance),
        'fire', cdo.get_editor_property('gun_montages').get_editor_property('fire_montage'))


# ------------------------------------------------------------------------------------------------ wreck
def build_wreck():
    if not EAL.does_asset_exist(WRECK_MESH):
        try:
            gs = unreal.GeometryScript_AssetUtils
            mesh = unreal.DynamicMesh()
            sk = unreal.load_asset(BOF + '/Meshes/SK_Bofors_WeaponSystem')
            options = unreal.GeometryScriptCopyMeshFromAssetOptions()
            lod = unreal.GeometryScriptMeshReadLOD()
            mesh, outcome = gs.copy_mesh_from_skeletal_mesh(sk, mesh, options, lod)
            log('wreck copy from skeletal', outcome, mesh.get_triangle_count() if hasattr(mesh, 'get_triangle_count') else '')
            create = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
            create.set_editor_property('enable_recompute_normals', False)
            create.set_editor_property('enable_recompute_tangents', False)
            result = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, WRECK_MESH, create)
            parts = result if isinstance(result, tuple) else (result,)
            static_mesh = next((part for part in parts if isinstance(part, unreal.StaticMesh)), None)
            outcome = [part for part in parts if not isinstance(part, unreal.StaticMesh)]
            log('wreck static mesh', outcome)
            if static_mesh is not None:
                materials = [m.get_editor_property('material_interface') for m in sk.get_editor_property('materials')]
                static_materials = static_mesh.get_editor_property('static_materials')
                for index, material in enumerate(materials[:len(static_materials)]):
                    slot = static_materials[index]
                    slot.set_editor_property('material_interface', material)
                    static_materials[index] = slot
                static_mesh.set_editor_property('static_materials', static_materials)
                EAL.save_asset(WRECK_MESH, False)
        except Exception:
            log('wreck mesh FAILED', traceback.format_exc()[-800:])
    if not EAL.does_asset_exist(WRECK_MESH):
        log('wreck: no static Bofors mesh, the gun keeps the Flak 37 wreck')
        return False
    duplicate(FLAK + '/DestroyedTW_Flak37MM', WRECK)
    found = components(WRECK)
    for name, comp in found.items():
        if isinstance(comp, unreal.StaticMeshComponent):
            comp.set_editor_property('static_mesh', unreal.load_asset(WRECK_MESH))
            log('wreck component', name, 'mesh set; override materials', comp.get_editor_property('override_materials'))
    return compile_and_save(WRECK)


# ------------------------------------------------------------------------------------------------ gun
def build_gun(natural_speed, has_wreck):
    duplicate(FLAK + '/Ger_TW_Flak37MM', GUN)
    found = components(GUN)
    mesh = found['WeaponMesh']
    mesh.set_editor_property('skeletal_mesh_asset', unreal.load_asset(BOF + '/Meshes/SK_Bofors_WeaponSystem'))
    mesh.set_editor_property('anim_class', unreal.load_asset(ANIMBP).generated_class())
    for name, (x, y) in CREW_SPOTS.items():
        found[name].set_editor_property('relative_location', unreal.Vector(x, y, CREW_SPOT_HEIGHT))
    if 'TeamWeaponDigIn' in found:
        found['TeamWeaponDigIn'].set_editor_property('wall_mesh_override', unreal.load_asset(DIG_IN_PIT))
    log('gun components', sorted(found.keys()))

    construction = graph_nodes(GUN, 'UserConstructionScript')
    set_pin(GUN, 'UserConstructionScript', node_with(construction, 'Set Squad Subtype', 'Squad Subtype'),
            'Squad Subtype', 'Squad_Rus_Bofors')
    events = graph_nodes(GUN, 'EventGraph')
    weapon = node_with(events, 'Make Init Weapon State Projectile')
    shell = node_with(events, 'Make Weapon Shell Case')
    vfx = node_with(events, 'Make Weapon VFX')
    set_pin(GUN, 'EventGraph', weapon, 'FireSocketName', 'BulletLaunch0')
    set_pin(GUN, 'EventGraph', shell, 'ShellCaseSocketName', 'BulletOut0')
    set_pin(GUN, 'EventGraph', shell, 'MeshSizeMlt', '1.33')
    set_pin(GUN, 'EventGraph', vfx, 'LaunchSound', LAUNCH_SOUND)
    if has_wreck:
        set_pin(GUN, 'EventGraph', node_with(events, 'Make Destroy Spawn Actor'), 'ActorToSpawn',
                WRECK + '.' + WRECK.split('/')[-1] + '_C')

    bp = unreal.load_asset(GUN)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    bp.modify()
    cdo.set_editor_property('Weapon Name', 'Bofors_40MM_TW')
    config = cdo.get_editor_property('M_TeamWeaponConfig')
    config.set_editor_property('m_movement_type', unreal.TeamWeaponMovementType.PUSHED_WEAPON_LEADS)
    config.set_editor_property('m_pushed_move_speed_cm_per_sec', CARRY_SPEED)
    config.set_editor_property('m_deployment_time', DEPLOY_TIME)
    pitch = config.get_editor_property('m_pitch_settings')
    pitch.set_editor_property('m_min_pitch', -10.0)
    pitch.set_editor_property('m_max_pitch', 35.0)
    config.set_editor_property('m_pitch_settings', pitch)
    embedded = config.get_editor_property('m_embedded_settings')
    embedded.set_editor_property('turret_height', BORE_HEIGHT)
    config.set_editor_property('m_embedded_settings', embedded)
    config.set_editor_property('m_deploying_animated_text', 'Setting down')
    config.set_editor_property('m_packing_animated_text', 'Lifting')
    cdo.set_editor_property('M_TeamWeaponConfig', config)
    carry = cdo.get_editor_property('M_CarrySettings')
    carry.set_editor_property('carried_by_crew', True)
    carry.set_editor_property('lift_height_cm', LIFT_HEIGHT)
    carry.set_editor_property('lift_speed_cm_per_sec', LIFT_SPEED)
    carry.set_editor_property('carrier_posts', [unreal.Vector(*p) for p in CARRIER_POSTS])
    carry.set_editor_property('carry_walk_montage', unreal.load_asset(CARRY))
    carry.set_editor_property('carry_walk_natural_speed', natural_speed)
    cdo.set_editor_property('M_CarrySettings', carry)
    unreal.EditorLoadingAndSavingUtils.save_packages([bp.get_outermost()], False)
    compile_and_save(GUN)
    cdo = unreal.get_default_object(unreal.load_asset(GUN).generated_class())
    carry = cdo.get_editor_property('M_CarrySettings')
    log('gun weapon', cdo.get_editor_property('Weapon Name'), 'carried', carry.get_editor_property('carried_by_crew'),
        'posts', len(carry.get_editor_property('carrier_posts')), 'speed',
        cdo.get_editor_property('M_TeamWeaponConfig').get_editor_property('m_pushed_move_speed_cm_per_sec'))


# ------------------------------------------------------------------------------------------------ squad
def build_squad():
    duplicate(S53K + '/Rus_TWSquad_53K_45mm', SQUAD)
    construction = graph_nodes(SQUAD, 'UserConstructionScript')
    set_pin(SQUAD, 'UserConstructionScript', node_with(construction, 'Set Squad Subtype', 'Squad Subtype'),
            'Squad Subtype', 'Squad_Rus_Bofors')
    bp = unreal.load_asset(SQUAD)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    bp.modify()
    cdo.set_editor_property('team_weapon_class', unreal.load_asset(GUN).generated_class())
    cdo.set_editor_property('squad_unit_classes', [unreal.load_class(None, MOSIN) for _ in range(SQUAD_SIZE)])
    unreal.EditorLoadingAndSavingUtils.save_packages([bp.get_outermost()], False)
    compile_and_save(SQUAD)
    cdo = unreal.get_default_object(unreal.load_asset(SQUAD).generated_class())
    log('squad gun', cdo.get_editor_property('team_weapon_class').get_name(), 'soldiers',
        len(cdo.get_editor_property('squad_unit_classes')))


def register_spawner():
    bp = unreal.load_asset(SPAWNER)
    cdo = unreal.get_default_object(bp.generated_class())
    bp.modify()
    rows = [r for r in cdo.get_editor_property('SetupRusSquads')
            if r.get_editor_property('squad_subtype') != unreal.SquadSubtype.SQUAD_RUS_BOFORS]
    row = unreal.SquadTrainingOptionSetup()
    row.set_editor_property('squad_subtype', unreal.SquadSubtype.SQUAD_RUS_BOFORS)
    row.set_editor_property('unit_class', unreal.load_asset(SQUAD).generated_class())
    rows.append(row)
    cdo.set_editor_property('SetupRusSquads', rows)
    log('spawner saved', unreal.EditorLoadingAndSavingUtils.save_packages([bp.get_outermost()], False),
        'rus squads', len(cdo.get_editor_property('SetupRusSquads')))


# Steps: BOFORS_STEPS=wreck,gun (environment) or script arguments; default all.
import os
steps = ([a for a in os.environ.get('BOFORS_STEPS', '').split(',') if a] or
         [a for a in sys.argv[1:] if not a.startswith('-')] or
         ['montages', 'animbp', 'wreck', 'gun', 'squad', 'spawner'])
try:
    natural = 120.0
    has_wreck = EAL.does_asset_exist(WRECK)
    if 'montages' in steps:
        natural = build_montages()
    else:
        natural = stance_speed(unreal.load_asset(CARRY_SOURCE))
    if 'animbp' in steps:
        build_animbp()
    if 'wreck' in steps:
        has_wreck = build_wreck()
    if 'gun' in steps:
        build_gun(natural, has_wreck)
    if 'squad' in steps:
        build_squad()
    if 'spawner' in steps:
        register_spawner()
except Exception:
    log('EXCEPTION', traceback.format_exc())
finally:
    with open(unreal.Paths.project_saved_dir() + 'BoforsTW/build_log.txt', 'w', encoding='utf-8') as handle:
        handle.write('\n'.join(LOG))
