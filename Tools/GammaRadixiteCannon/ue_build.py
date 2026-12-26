"""Gamma Facility Radixite cannon ("Little Wespe"): every Unreal asset, built headless. Safe to run again.

Run with run_build.sh on the DebugGame editor (it needs BTX_GerGammaRadixiteCannon and Radixite_150MM_GammaCannon).
Steps from GC_STEPS (comma list, default "mesh,anim,turret,bxp" = own assets only):
  mesh     static meshes and the skeletal gun from gc_build.py's FBX files, on the Wespe's own materials
  anim     fire montage and the gun's anim Blueprint (parent GunPitAnimInstance): elevation, fire kick, traverse
  turret   a copy of the leFH 18 pit turret with this gun, one loader and a fixed arc of 60 degrees to either side
  bxp      a copy of the refinery flak stand expansion with the mount and the turret on its deck
Shared assets, only after status.ps1 and when nobody holds the files:
  spawner  RTS_BP_RTSAsyncSpawner: expansion class and preview mesh
  items    DT_Items row (name, tooltip, description, icon)
  weapon   WeaponUI_Data row (the Radixite Wespe's weapon icon)
"""
import csv
import io
import json
import os
import traceback

import unreal

B = '/Game/RTS_Survival/Blueprints/'
X = B + 'Buildings/BuildingExpansions/'
HOME = X + 'GerBxps/Gamma/RadixiteCannon'
MESHES = HOME + '/Meshes'
ANIMS = HOME + '/Anims'
SRC = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/StrikeDivisionBXPs/Gamma_RadixiteCannon/Model/'
NAME = 'SM_GerGamma_RadixiteCannon'
GUN = MESHES + '/SK_Ger_GammaRadixiteCannon'
FIRE = ANIMS + '/Anim_GammaRadixiteCannon_Fire'
MONTAGE = ANIMS + '/Montage_GammaRadixiteCannon_Fire'
ABP = ANIMS + '/AnimBp_GammaRadixiteCannon'
TURRET = HOME + '/Ger_EmbTurret_GammaRadixiteCannon'
BXP = HOME + '/Ger_Bxp_GammaRadixiteCannon'
PIT_TURRET = X + 'GerPits/Turrets/RTS_BP_EmbTurret_GerPit_LeFH18'
STAND_BXP = X + 'GerBxps/Refinery/FlakStand/Ger_Bxp_RefineryFlakStand'
WESPE = B + 'GroundVehicles/TrackBasedVehicle/Ger_Light/Wespe/'
SLOTS = {'M_Wespe': WESPE + 'Materials/MI_Hull_Wespe',
         'M_RadixiteGlow': WESPE + 'Materials/MI_Wespe_RadixiteGlow',
         'M_MB_ModuleAtlas': '/Game/RTS_Survival/Meshes/Military/MilitaryBaseScene/ModuleAtlas/M_MB_ModuleAtlas',
         'M_Preview': B + 'Buildings/ConstructionPreview/Materials/MI_ConstructionPrev',
         'Collision': '/Engine/EngineMaterials/WorldGridMaterial'}
SOLDIER = B + 'Squads/SquadUnits/Skeletons/PostApocalyptic/Mesh/SK_PostApoSoldier'
LOADER_IDLE = B + 'Squads/SquadUnits/Anims/TeamWeaponAnims/LargeMortar/AN_Infantry_MortarCrew_Crouched'
LOADER_RELOAD = X + 'GerPits/Crew/Montage_GerPit_LoadHowitzer'
LOADER_PLACE = (-66.0, 42.0, 28.0)      # gun space: on the crew box floor, left of the breech, facing the muzzle
TRUNNION = 70.0
MUZZLE = (189.6, 0.0, TRUNNION)         # gun space, from gc_build.py
BREECH = (-45.0, 0.0, TRUNNION)
TURRET_PLACE = (60.0, -12.0, 284.0)     # turntable centre in the building's frame, from gc_info.json
YAW_LIMIT = 60.0
MAX_PITCH, MIN_PITCH, TURN_SPEED = 40.0, 0.0, 15.0
KICK = ('(KickBone="B_Turret",GunFrameSocket="PitOrigin",JoltCentimetres=3.5,RockDegrees=0.5,'
        'RockPivotBackCentimetres=60.0,MuzzleJumpDegrees=2.0,FrequencyHz=4.0,DampingRatio=0.38)')
TYPE = 'BTX_GerGammaRadixiteCannon'
WEAPON = 'Radixite_150MM_GammaCannon'
# The Wespe's fire and impact set, in the pit turret's nodes.
SOUND = '/Game/RTS_Survival/Sounds/'
IMPACT = '/Game/RTS_Survival/ImpactSfxVfx/4SuperHeavyCalibre/'
WESPE_VFX = {'LaunchSound': SOUND + 'WeaponSounds/HeavyCaliber/Brummbar/S_BrummbarFire',
             'BounceSound': IMPACT + 'Bounce/Brummbar/Cue_BrummbarBounce',
             'BounceEffect': IMPACT + 'Bounce/NS_SuperHeavyCalibreBounce',
             'ImpactAttenuation': SOUND + 'Settings/SuperHeavyCaliber/Att_SuperHeavyCaliber_WeaponImpact',
             'ImpactConcurrency': SOUND + 'Settings/SuperHeavyCaliber/SC_SuperHeavyCaliber_Impact',
             'LaunchAttenuation': SOUND + 'Settings/SuperHeavyCaliber/Att_SuperHeavyCaliber_Launch',
             'LaunchConcurrency': SOUND + 'Settings/SuperHeavyCaliber/SC_SuperHeavyCaliber_Launch'}
# A little under the Wespe's 1.4 / 1.0 / 2.0: the shell is smaller.
VFX_SCALES = dict(LaunchScale='1.15,1.15,1.15', ImpactScale='0.8,0.8,0.8', BounceScale='1.6,1.6,1.6')
IMPACT_SOUND = SOUND + 'WeaponSounds/HeavyCaliber/Brummbar/S_BrummbarImpact'
IMPACT_SAND = IMPACT + 'Sand/NS_SuperHeavyCaliber_SandImpact'
IMPACT_OTHER = '/Game/RTS_Survival/SpecialEffects/AA_OptimExplosions/NS_RTS_Explosion_Medium_5'

EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
LIB = unreal.SubobjectDataBlueprintFunctionLibrary
V = unreal.Vector


def log(*a):
    unreal.log_warning('GCBUILD ' + ' '.join(str(x) for x in a))


def obj(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError('missing ' + path)
    return asset


def ref(path):
    return '%s.%s' % (path, path.split('/')[-1])


def save(path):
    if not EAL.save_asset(path, only_if_is_dirty=False):
        raise RuntimeError('not saved (held by another process?): ' + path)
    log('saved', path.split('/')[-1])


def act(action, domain='blueprint', **p):
    r = json.loads(unreal.UECPScriptBridge.dispatch(domain, action, json.dumps(p)), strict=False)
    if not r.get('ok', True) or r.get('success') is False:
        raise RuntimeError('%s %s -> %s' % (action, json.dumps(p)[:200], str(r)[:900]))
    return r


def components(bp):
    out = {}
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        o = LIB.get_object_for_blueprint(LIB.get_data(h), bp)
        if o:
            out[o.get_name().replace('_GEN_VARIABLE', '')] = (h, o)
    return out


def fresh_copy(source, target):
    if EAL.does_asset_exist(target):
        EAL.delete_asset(target)
    EAL.duplicate_asset(source, target)
    return obj(target)


def finish(path):
    r = act('compile_blueprint', blueprint_path=path)
    log('compile', path.split('/')[-1], 'errors', r.get('error_count'), r.get('errors'), 'warnings', r.get('warning_count'), r.get('warnings'))
    if r.get('error_count'):
        raise RuntimeError('compile errors')
    save(path)


# ------------------------------------------------------------------------------------------------- meshes
def fbx(name, folder, kind, skeleton=None):
    path = folder + '/' + name
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    ui = unreal.FbxImportUI()
    for k, v in dict(automated_import_should_detect_type=False, mesh_type_to_import=kind, original_import_type=kind,
                     import_mesh=kind != unreal.FBXImportType.FBXIT_ANIMATION, import_materials=False, import_textures=False,
                     import_animations=kind == unreal.FBXImportType.FBXIT_ANIMATION, create_physics_asset=False,
                     import_as_skeletal=kind == unreal.FBXImportType.FBXIT_SKELETAL_MESH).items():
        ui.set_editor_property(k, v)
    if skeleton:
        ui.set_editor_property('skeleton', skeleton)
    data = ui.static_mesh_import_data
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False,
                     normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        data.set_editor_property(k, v)
    ui.skeletal_mesh_import_data.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    if kind == unreal.FBXImportType.FBXIT_ANIMATION:
        ui.anim_sequence_import_data.set_editor_property('animation_length', unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    task = unreal.AssetImportTask()
    for k, v in dict(filename=SRC + name + '.fbx', destination_path=folder, destination_name=name, automated=True,
                     save=False, replace_existing=True, options=ui).items():
        task.set_editor_property(k, v)
    TOOLS.import_asset_tasks([task])
    return obj(path)


def static_mesh(suffix, collision=None):
    mesh = fbx(NAME + suffix, MESHES, unreal.FBXImportType.FBXIT_STATIC_MESH)
    slots = [str(m.material_slot_name) for m in mesh.get_editor_property('static_materials')]
    for i, slot in enumerate(slots):
        mesh.set_material(i, obj(SLOTS[slot]))
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)
    if collision:
        mesh.set_editor_property('complex_collision_mesh', collision)
        mesh.get_editor_property('body_setup').set_editor_property(
            'collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    b, build = mesh.get_bounding_box(), SMS.get_lod_build_settings(mesh, 0)
    log('mesh', mesh.get_name(), 'tris', mesh.get_num_triangles(0), 'slots', slots, 'box',
        [round(v, 1) for v in b.min.to_tuple() + b.max.to_tuple()], 'build scale', build.build_scale3d.to_tuple())
    save(mesh.get_path_name().split('.')[0])
    return mesh


def mesh():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    collision = static_mesh('_Collision')
    static_mesh('', collision)
    static_mesh('_Construction', collision)
    static_mesh('_PreviewMesh', collision)
    for old in (GUN, GUN + '_Skeleton'):
        if EAL.does_asset_exist(old):
            EAL.delete_asset(old)
    gun = fbx(GUN.split('/')[-1], MESHES, unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    materials = gun.get_editor_property('materials')
    for m in materials:
        m.set_editor_property('material_interface', obj(SLOTS[str(m.get_editor_property('material_slot_name'))]))
    gun.set_editor_property('materials', materials)
    skeleton = gun.get_editor_property('skeleton')
    b = gun.get_bounds()
    log('gun slots', [str(m.get_editor_property('material_slot_name')) for m in materials], 'skeleton',
        skeleton.get_path_name(), 'centre', b.origin.to_tuple(), 'half', b.box_extent.to_tuple())
    skeleton_path = skeleton.get_path_name().split('.')[0]
    pose = unreal.AnimPoseExtensions.get_reference_pose(skeleton)
    for name, bone, place in (('PitOrigin', 'Root', (0, 0, 0)), ('BulletLaunch0', 'B_Gun', MUZZLE), ('BulletOut0', 'B_Gun', BREECH)):
        world = unreal.AnimPoseExtensions.get_bone_pose(pose, bone, unreal.AnimPoseSpaces.WORLD)
        act('add_skeleton_socket', 'animation', skeleton_path=skeleton_path, socket_name=name, bone_name=bone)
        socket = gun.find_socket(name)
        # unrotated in gun space, whatever the bone's own rest rotation is
        want = unreal.Transform(V(*place), unreal.Rotator(0, 0, 0), V(1, 1, 1))
        local = unreal.MathLibrary.make_relative_transform(want, world)
        socket.set_editor_property('relative_location', local.translation)
        socket.set_editor_property('relative_rotation', local.rotation.rotator())
        socket.set_editor_property('relative_scale', local.scale3d)
        back = unreal.MathLibrary.compose_transforms(unreal.Transform(socket.relative_location, socket.relative_rotation, socket.relative_scale), world)
        log('socket', name, 'bone at', [round(v, 1) for v in world.translation.to_tuple()], 'bone scale', world.scale3d.to_tuple(),
            'gun space', [round(v, 1) for v in back.translation.to_tuple()], [round(v, 1) for v in back.rotation.rotator().to_tuple()], back.scale3d.to_tuple())
    save(skeleton_path)
    save(GUN)


# ------------------------------------------------------------------------------------------------- animation
def modify_bone(bone, x, rotation, translation=None, alpha=None):
    node = act('add_modify_bone', 'animation', anim_blueprint_path=ABP, position_x=x, position_y=0)['node_guid']
    settings = dict(BoneToModify=bone, RotationMode='BMM_Additive', RotationSpace='BCS_ComponentSpace', ScaleMode='BMM_Ignore',
                    TranslationMode='BMM_Additive' if translation else 'BMM_Ignore')
    if translation:
        settings['TranslationSpace'] = 'BCS_ComponentSpace'
    for k, v in settings.items():
        act('set_anim_node_property', 'animation', anim_blueprint_path=ABP, node_guid=node, property_name=k, property_value=v)
    for pin, prop in (('Rotation', rotation), ('Translation', translation), ('Alpha', alpha)):
        if prop:
            act('bind_anim_pin', 'animation', anim_blueprint_path=ABP, node_guid=node, pin=pin, property_path=prop)
    return node


def anim():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    skeleton = obj(GUN).get_editor_property('skeleton')
    for old in (ABP, MONTAGE):
        if EAL.does_asset_exist(old):
            EAL.delete_asset(old)
    seq = fbx(FIRE.split('/')[-1], ANIMS, unreal.FBXImportType.FBXIT_ANIMATION, skeleton)
    log('fire clip', round(seq.get_play_length(), 2), 's')
    save(FIRE)
    act('create_montage', 'animation', source_animation=FIRE, name=MONTAGE.split('/')[-1], save_path=ANIMS)
    save(MONTAGE)
    factory = unreal.AnimBlueprintFactory()
    factory.set_editor_property('target_skeleton', skeleton)
    factory.set_editor_property('parent_class', unreal.GunPitAnimInstance)
    TOOLS.create_asset(ABP.split('/')[-1], ANIMS, unreal.AnimBlueprint, factory)
    for node in act('get_anim_graph_nodes', 'animation', anim_blueprint_path=ABP)['nodes']:
        if node['node_class'] == 'AnimGraphNode_StateMachine':
            act('delete_anim_node', 'animation', anim_blueprint_path=ABP, node_guid=node['node_guid'])
    rest = act('add_anim_node', 'animation', anim_blueprint_path=ABP, node_class='AnimGraphNode_LocalRefPose', position_x=-1700, position_y=0)['node_guid']
    slot = act('add_slot_node', 'animation', anim_blueprint_path=ABP, slot_name='DefaultSlot', position_x=-1450, position_y=0)['node_guid']
    to_cs = act('add_local_to_component_space', 'animation', anim_blueprint_path=ABP, position_x=-1200, position_y=0)['node_guid']
    pitch = modify_bone('B_Mantlet', -1000, 'CradlePitchRotation', alpha='AimPitchAlpha')
    kick = modify_bone('B_Turret', -740, 'FireKickRotation', translation='FireKickTranslation')
    yaw = modify_bone('Root', -480, 'TurntableYawRotation')
    to_ls = act('add_component_to_local_space', 'animation', anim_blueprint_path=ABP, position_x=-220, position_y=0)['node_guid']
    link = lambda a, b, **pin: act('connect_anim_nodes', 'animation', anim_blueprint_path=ABP, source_node_guid=a, target_node_guid=b, **pin)
    link(rest, slot, target_pin='Source')
    link(slot, to_cs)
    link(to_cs, pitch, target_pin='ComponentPose')
    link(pitch, kick, target_pin='ComponentPose')
    link(kick, yaw, target_pin='ComponentPose')
    link(yaw, to_ls)
    act('wire_anim_node_to_output', 'animation', anim_blueprint_path=ABP, node_name='Component To Local')
    finish(ABP)
    bp = obj(ABP)
    cdo = unreal.get_default_object(bp.generated_class())
    bp.modify()
    settings = cdo.get_editor_property('fire_kick')
    settings.import_text(KICK)
    cdo.set_editor_property('fire_kick', settings)
    save(ABP)
    log('kick', cdo.get_editor_property('fire_kick').export_text())


# ------------------------------------------------------------------------------------------------- turret
def full_graph(path, graph):
    return act('get_blueprint_graph', blueprint_path=path, graph_name=graph, detail='full', include_unconnected_pins=True)['nodes']


def pins_of(node):
    return {p['name']: p for p in node.get('pins', [])}


def set_pin(path, graph, node, pin, value):
    act('set_pin_default', blueprint_path=path, graph_name=graph, node_id=node['id'], pin_name=pin, value=value)


def turret():
    bp = fresh_copy(PIT_TURRET, TURRET)
    found = components(bp)
    doomed = [n for n in found if n in ('Crew2', 'Crew3', 'Crew4', 'ReadyCrate', 'Round1', 'Round2') or n.startswith('CrateStill')]
    root = SDS.k2_gather_subobject_data_for_blueprint(bp)[0]
    log('removed', SDS.delete_subobjects(root, [found[n][0] for n in doomed], bp), doomed)
    found = components(bp)
    gun = found['Turret'][1]
    gun.set_editor_property('skeletal_mesh_asset', obj(GUN))
    gun.set_editor_property('anim_class', EAL.load_blueprint_class(ABP))
    man = found['Crew1'][1]
    man.set_editor_property('skeletal_mesh_asset', obj(SOLDIER))
    man.set_editor_property('relative_location', V(*LOADER_PLACE))
    crew = found['PitCrew'][1]
    settings = crew.get_editor_property('ReloadSettings')
    settings.import_text('(GunReloadMontage=None,GunFireMontage="%s",CrewAnimations=((IdleAnimation="%s",ReloadMontage="%s")),'
                         'MinReloadTimeForLoadingSequence=3.0,bHoldLoadingPitch=False,LoadingPitchDegrees=0.0)' % (ref(MONTAGE), ref(LOADER_IDLE), ref(LOADER_RELOAD)))
    crew.set_editor_property('ReloadSettings', settings)
    carry = crew.get_editor_property('ShellCarry')
    carry.import_text('(RoundTag="",HandlerCrewIndex=-1,LoaderCrewIndex=-1)')
    crew.set_editor_property('ShellCarry', carry)
    nodes = full_graph(TURRET, 'EventGraph')
    wanted = {'NewRotationSpeed': dict(NewRotationSpeed=TURN_SPEED, NewMaxPitch=MAX_PITCH, NewMinPitch=MIN_PITCH),
              'TurretHeight': dict(TurretHeight=TRUNNION, bIsAssaultTurret='true', MinTurretYaw=-YAW_LIMIT, MaxTurretYaw=YAW_LIMIT),
              'FireSocketName': dict(WeaponName=WEAPON), 'LaunchSound': dict({k: ref(v) for k, v in WESPE_VFX.items()}, **VFX_SCALES)}
    seen = set()
    for node in nodes:
        pins = pins_of(node)
        for marker, values in wanted.items():
            if marker in pins and pins[marker].get('direction') == 'input':
                seen.add(marker)
                for pin, value in values.items():
                    set_pin(TURRET, 'EventGraph', node, pin, str(value))
        if 'ImpactEffect' in pins and pins['ImpactEffect'].get('direction') == 'input':
            sand = 'Impact_Sand' in str(pins['ImpactEffect'].get('default'))
            set_pin(TURRET, 'EventGraph', node, 'ImpactEffect', ref(IMPACT_SAND if sand else IMPACT_OTHER))
            set_pin(TURRET, 'EventGraph', node, 'ImpactSound', ref(IMPACT_SOUND))
            seen.add('impact')
    if len(seen) != len(wanted) + 1:
        raise RuntimeError('graph nodes not found, only %s' % seen)
    finish(TURRET)
    bp = obj(TURRET)
    cdo = unreal.get_default_object(bp.generated_class())
    bp.modify()
    cdo.set_editor_property('is_fixed_emplacement', True)
    save(TURRET)
    for node in full_graph(TURRET, 'EventGraph'):
        pins = pins_of(node)
        if any(m in pins and pins[m].get('direction') == 'input' for m in ('NewRotationSpeed', 'TurretHeight', 'FireSocketName', 'LaunchSound', 'ImpactEffect')):
            log('turret node', node.get('title'), {k: str(p.get('default'))[-60:] for k, p in pins.items() if p.get('direction') == 'input' and p.get('default')})
    log('crew', crew.get_editor_property('ReloadSettings').export_text(), 'fixed arc', cdo.get_editor_property('is_fixed_emplacement'))


# ------------------------------------------------------------------------------------------------- expansion
def bxp():
    bp = fresh_copy(STAND_BXP, BXP)
    found = components(bp)
    put = lambda n, **kw: [found[n][1].set_editor_property(k, v) for k, v in kw.items()]
    # Emptied first: a class swap copies the old turret's settings into the stored template (bIsFixedEmplacement off).
    put('Flak', child_actor_class=None)
    put('Flak', child_actor_class=EAL.load_blueprint_class(TURRET), relative_location=V(*TURRET_PLACE), relative_rotation=unreal.Rotator(0, 0, 0))
    put('BuildingMeshComponent', static_mesh=obj(MESHES + '/' + NAME), override_materials=[])
    # Only the deck and the gun: clicks on the truck below still select the Gamma Facility.
    b = obj(MESHES + '/' + NAME + '_Construction').get_bounding_box()
    low = V(b.min.x, b.min.y, 235.0)
    centre, half = (low + b.max) * 0.5, (b.max - low) * 0.5
    put('bpSelectionArea', relative_location=centre, relative_scale3d=V(1, 1, 1), box_extent=half)
    put('SelectedDecal', relative_location=V(centre.x, centre.y, -11.0), relative_scale3d=V(30, half.x + 90, half.y + 60))
    put('ProgressBarWidget', relative_location=V(centre.x, centre.y, b.max.z + 130))
    # The Wespe's paint has no shell-hole version, so this expansion shows no holes.
    root = SDS.k2_gather_subobject_data_for_blueprint(bp)[0]
    log('removed WallHoleDamage', SDS.delete_subobjects(root, [found['WallHoleDamage'][0]], bp))
    SDS.rename_subobject(found['Flak'][0], unreal.Text('Cannon'))
    main, building = ref(MESHES + '/' + NAME), ref(MESHES + '/' + NAME + '_Construction')
    done = []
    for node in full_graph(BXP, 'EventGraph'):
        pins = pins_of(node)
        if 'NewBuildingExpansionType' in pins:
            for pin, value in (('NewBuildingMesh', main), ('NewConstructionMesh', building), ('NewBuildingExpansionType', TYPE), ('NewSmokeRadius', '170.0')):
                set_pin(BXP, 'EventGraph', node, pin, value)
            done.append('init')
        if 'NewBxpSubType' in pins:
            set_pin(BXP, 'EventGraph', node, 'NewBxpSubType', TYPE)
            done.append('subtype')
        if 'NewMesh' in pins and pins['NewMesh'].get('direction') == 'input':
            set_pin(BXP, 'EventGraph', node, 'NewMesh', main)
            done.append('damage mesh')
    log('graph', done)
    if 'init' not in done or 'subtype' not in done:
        raise RuntimeError('expansion type pins not found')
    finish(BXP)
    bp = obj(BXP)
    cdo = unreal.get_default_object(bp.generated_class())
    bp.modify()
    x, y, z = TURRET_PLACE
    cdo.set_editor_property('AimOffsetPoints', [V(x, y, z + 60), V(x - 50, y, z + 60), V(x, y + 70, z + 15), V(x, y - 70, z + 15)])
    save(BXP)
    cannon = components(bp)['Cannon'][1]
    templates = [t for t in unreal.ObjectIterator(unreal.EmbeddedTurretsMaster) if t.get_outer() == cannon]
    log('stored turret', [(t.get_name(), t.get_class().get_name(), t.get_editor_property('is_fixed_emplacement')) for t in templates])
    if any(not t.get_editor_property('is_fixed_emplacement') for t in templates):
        raise RuntimeError('the stored turret has no fixed arc')
    left = [(n.get('title'), k, p.get('default')) for n in full_graph(BXP, 'EventGraph') for k, p in pins_of(n).items() if 'FlakStand' in str(p.get('default'))]
    log('leftover flak stand references', left, 'components', sorted(components(bp)), 'box', centre.to_tuple(), half.to_tuple())


# ------------------------------------------------------------------------------------------------- shared assets
def save_shared(asset):
    if not unreal.EditorLoadingAndSavingUtils.save_packages([asset.get_outermost()], False):
        raise RuntimeError('not saved (held by another process?): ' + asset.get_path_name())


def spawner():
    bp = obj(B + 'Player/RTS_BP_RTSAsyncSpawner')
    cdo = unreal.get_default_object(bp.generated_class())
    key = next(k for k in unreal.BuildingExpansionType if k.name.replace('_', '').upper() == TYPE.replace('_', '').upper())
    classes, previews = cdo.get_editor_property('BuildingExpansionMap'), cdo.get_editor_property('BxpPreviewMeshMap')
    before = len(classes), len(previews)
    classes[key] = EAL.load_blueprint_class(BXP)
    previews[key] = obj(MESHES + '/' + NAME + '_PreviewMesh')
    bp.modify()
    cdo.set_editor_property('BuildingExpansionMap', classes)
    cdo.set_editor_property('BxpPreviewMeshMap', previews)
    save_shared(bp)
    log('spawner', key, before, '->', (len(cdo.get_editor_property('BuildingExpansionMap')), len(cdo.get_editor_property('BxpPreviewMeshMap'))))


def table_row(path, name, template, values):
    """Adds or updates one row; every other row goes back exactly as it was exported."""
    table = obj(path)
    lib = unreal.DataTableFunctionLibrary
    rows = [r for r in csv.reader(io.StringIO(lib.export_data_table_to_csv_string(table))) if r]
    header, rows = rows[0], rows[1:]
    before = {r[0]: r for r in rows}
    row = before.get(name)
    if row is None:
        row = [name] + list(before[template])[1:]
        rows.append(row)
    for k, v in values.items():
        row[header.index(k)] = v
    out = io.StringIO()
    writer = csv.writer(out, lineterminator='\n')
    writer.writerow(header)
    writer.writerows(rows)
    others = {k: list(v) for k, v in before.items() if k != name}
    table.modify()
    lib.fill_data_table_from_csv_string(table, out.getvalue())
    after = {r[0]: r for r in csv.reader(io.StringIO(lib.export_data_table_to_csv_string(table))) if r}
    changed = [k for k, v in others.items() if after.get(k) != v]
    log(path.split('/')[-1], len(before), '->', len(after) - 1, 'other rows changed', changed)
    if changed:
        raise RuntimeError('other rows would change, not saved')
    save_shared(table)


ICONS = '/Game/RTS_Survival/Textures/GameUI/UnitIcons/Ger/BuildingExpansions'
ICON = 'T_Ger_Bxp_GammaRadixiteCannon'


def icon_brush():
    task = unreal.AssetImportTask()
    for k, v in dict(filename='D:/UE_Assets/Icons/TrainingUI/Expansions/Ger/%s.png' % ICON, destination_path=ICONS, destination_name=ICON,
                     automated=True, replace_existing=True, save=False).items():
        task.set_editor_property(k, v)
    TOOLS.import_asset_tasks([task])
    texture = obj(ICONS + '/' + ICON)
    for k, v in dict(lod_group=unreal.TextureGroup.TEXTUREGROUP_UI, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS,
                     compression_settings=unreal.TextureCompressionSettings.TC_EDITOR_ICON, srgb=True).items():
        texture.set_editor_property(k, v)
    save(ICONS + '/' + ICON)
    path = ICONS + '/' + ICON + '_Brush'
    if not EAL.does_asset_exist(path):
        EAL.duplicate_asset(B + 'GameUI/BuildingUI/ExpansionOptions/SB_OptionImage_37mmFLak', path)
    asset = obj(path)
    brush = asset.get_editor_property('brush')
    brush.set_editor_property('resource_object', texture)
    asset.set_editor_property('brush', brush)
    save(path)
    return path


def items():
    table_row(B + 'GameUI/BuildingUI/ExpansionItems/DT_Items', TYPE, 'BTX_GerExperimentalPantherturm', {
        'Name': 'Radixite Cannon', 'Tooltip': 'Small Radixite howitzer on the Gamma Facility',
        'Description': 'A small Wespe gun on a deck over the Gamma Facility. Its <Text_Weapon>15 cm Radixite shells</> burn the '
                       'ground they hit. It only covers <Text_Accent>60 degrees to either side</> of the front.',
        'Built_ImageBrush': "/Script/Engine.SlateBrushAsset'%s'" % ref(icon_brush())})


def weapon():
    icon = B + 'GameUI/WeaponUI/WeaponIcons/Rendered/SB_WeaponUI_LeFH_Radixite_200MM'
    table_row(B + 'GameUI/WeaponUI/WeaponUI_Data', WEAPON, 'LeFH_Radixite_200MM', {'Slate': "/Script/Engine.SlateBrushAsset'%s'" % ref(icon)})


STEPS = dict(mesh=mesh, anim=anim, turret=turret, bxp=bxp, spawner=spawner, items=items, weapon=weapon)
for step in os.environ.get('GC_STEPS', 'mesh,anim,turret,bxp').split(','):
    log('== ' + step)
    try:
        STEPS[step]()
    except Exception as error:
        log('STEP FAILED', step, error, traceback.format_exc())
        break
else:
    log('ALL DONE')
