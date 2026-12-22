"""Imports the Nebelwerfer launcher, rocket, wreck, textures and clips; builds materials, sockets, aim offset, montages
and AnimBp_TW_Nebelwerfer (copy of the ML-20's: same bone names, 'Gun' slot for the fire clip). Idempotent.
Source: nw_rig.py / nw_bake.py in Blender, Scritps/AnimTeamWeapons/Nebelwerfer41. Run: ue.sh nw_import_art.py
"""
import json
import os
import sys

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/Nebelwerfer')
import unreal
from nw_common import *  # noqa: E402,F403

INFO = json.load(open(EXPORT + '/nw_rig_info.json'))
SFH_MATERIAL = TW + '/LFH18/Materials/MI_SFH18_Gun'
AIM = [(y, p, (('' if y == 0 else ('Left12' if y < 0 else 'Right12')) + ('' if p == 0 else ('Up45' if p > 0 else 'Down3'))) or 'Base')
       for y in (0, -12, 12) for p in (0, 45, -3)]
FOLDERS = {'Deployed': 'PackDeploy', 'Packed': 'PackDeploy', 'DeployedToPacked': 'PackDeploy', 'WheelsFWD': 'WheelAnims'}
MEL = unreal.MaterialEditingLibrary


def clip(name):
    return '%s/%s/Anim_NbW_%s' % (ROOT, FOLDERS.get(name, 'WeaponAnims'), name)


def run_import(filename, path, options=None):
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path, task.destination_name = path.rsplit('/', 1)
    task.automated = task.replace_existing = True
    task.save = False
    if options is not None:
        task.options = options
    AT.import_asset_tasks([task])
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError('import failed ' + filename)
    return asset


def textures():
    for name, kind in [('T_Nebelwerfer_BaseColor', 'c'), ('T_Nebelwerfer_Normal', 'n'), ('T_Nebelwerfer_RAOM', 'm'),
                       ('T_Nebelwerfer_Burnt_BaseColor', 'c'), ('T_Nebelwerfer_Burnt_RAOM', 'm'), ('T_NebelwerferRocket_BaseColor', 'c'),
                       ('T_NebelwerferRocket_Normal', 'n'), ('T_NebelwerferRocket_RAOM', 'm')]:
        path = MATERIALS + '/' + name
        tex = run_import('%s/Textures/%s.png' % (EXPORT, name), path)
        if kind == 'n':
            tex.set_editor_property('srgb', False)
            tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP)
            tex.set_editor_property('flip_green_channel', True)  # Blender bakes OpenGL normals
        else:
            twin = unreal.load_asset(TW + '/LFH18/Materials/T_SFH18_Gun_' + ('BaseColor' if kind == 'c' else 'RAOM'))
            for prop in ('srgb', 'compression_settings', 'lod_group'):
                tex.set_editor_property(prop, twin.get_editor_property(prop))
        save(path)


def materials():
    for name, prefix, burnt, team in (('MI_Nebelwerfer', 'T_Nebelwerfer', '', None), ('MI_Nebelwerfer_Burnt', 'T_Nebelwerfer', 'Burnt_', 0.0),
                                      ('MI_Nebelwerfer_Rocket', 'T_NebelwerferRocket', '', 0.0)):
        path = MATERIALS + '/' + name
        inst = duplicate(SFH_MATERIAL, path)
        for param, suffix in (('Diffuse', burnt + 'BaseColor'), ('NormalMap', 'Normal'), ('R_AO_M', burnt + 'RAOM')):
            tex = unreal.load_asset('%s/%s_%s' % (MATERIALS, prefix, suffix))
            MEL.set_material_instance_texture_parameter_value(inst, param, tex)  # returns False even when it worked
            if MEL.get_material_instance_texture_parameter_value(inst, param) != tex:
                fail('texture param', name, param)
        if team is not None:
            MEL.set_material_instance_scalar_parameter_value(inst, 'TC_Strength', team)
        MEL.update_material_instance(inst)
        save(path)


def static_options():
    o = unreal.FbxImportUI()
    o.automated_import_should_detect_type = False
    o.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    o.import_mesh, o.import_as_skeletal, o.import_materials, o.import_textures = True, False, False, False
    d = o.static_mesh_import_data
    d.set_editor_property('combine_meshes', True)
    d.set_editor_property('auto_generate_collision', True)
    d.set_editor_property('generate_lightmap_u_vs', False)
    d.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    return o


def skeletal_options(skeleton, anim):
    o = unreal.FbxImportUI()
    o.automated_import_should_detect_type = False
    o.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION if anim else unreal.FBXImportType.FBXIT_SKELETAL_MESH
    o.import_mesh, o.import_animations = not anim, anim
    o.import_as_skeletal, o.import_materials, o.import_textures = True, False, False
    if skeleton is not None:
        o.skeleton = skeleton
    if anim:
        d = o.anim_sequence_import_data
        d.set_editor_property('animation_length', unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
        d.set_editor_property('remove_redundant_keys', False)
        d.set_editor_property('import_bone_tracks', True)
    else:
        o.create_physics_asset = skeleton is None
        d = o.skeletal_mesh_import_data
        d.set_editor_property('import_morph_targets', False)
        d.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    return o


def meshes():
    old = unreal.load_asset(MESH).get_editor_property('skeleton') if EAL.does_asset_exist(MESH) else None
    mesh = run_import(EXPORT + '/SK_TW_Nebelwerfer.fbx', MESH, skeletal_options(old, False))
    # Iterating the array hands out struct copies, so the slots are rebuilt and read back.
    slots = []
    for old in mesh.get_editor_property('materials'):
        slot = unreal.SkeletalMaterial()
        slot.import_text(old.export_text())
        slot.set_editor_property('material_interface', unreal.load_asset(MATERIALS + '/MI_Nebelwerfer'))
        slots.append(slot)
    mesh.set_editor_property('materials', slots)
    if any(s.get_editor_property('material_interface').get_name() != 'MI_Nebelwerfer' for s in mesh.get_editor_property('materials')):
        raise RuntimeError('launcher material not assigned')
    if not 150 < mesh.get_bounds().box_extent.x < 200:
        raise RuntimeError('launcher has the wrong size: ' + mesh.get_bounds().export_text())
    log('mesh', mesh.get_bounds().export_text(), 'slots', len(slots), 'skeleton', mesh.get_editor_property('skeleton').get_path_name())
    save(MESH)
    physics = mesh.get_editor_property('physics_asset')
    if physics:
        save(physics.get_path_name().split('.')[0])
    save(SKELETON)
    for path, name, mat in ((ROCKET, 'SM_Nebelwerfer_Rocket', 'MI_Nebelwerfer_Rocket'),
                            (WRECK_MESH, 'SM_Nebelwerfer_Destroyed', 'MI_Nebelwerfer_Burnt')):
        sm = run_import('%s/%s.fbx' % (EXPORT, name), path, static_options())
        sm.set_material(0, unreal.load_asset(MATERIALS + '/' + mat))
        log(name, sm.get_bounds().export_text(), 'tris', sm.get_num_triangles(0), 'slots', len(sm.static_materials))
        save(path)


def sockets():
    head = INFO['bones']['B_Gun']
    have = {s.get('name') or s.get('socket_name') for s in uecp('animation', 'get_skeleton_sockets', skeleton_path=SKELETON).get('sockets', [])}
    for name, bone, point in INFO['sockets']:
        offset = [point[i] - head[i] for i in range(3)]
        # Measured in Unreal: this rig's bone Y points down and bone Z to the gun's right; roll -90 faces +X, Z up.
        loc = [round(offset[0], 3), round(-offset[2], 3), round(-offset[1], 3)]
        if name not in have:
            uecp('animation', 'add_skeleton_socket', skeleton_path=SKELETON, socket_name=name, bone_name=bone)
        uecp('animation', 'set_skeleton_socket_transform', skeleton_path=SKELETON, socket_name=name, relative_location=loc,
             relative_rotation=[0.0, 0.0, -90.0], relative_scale=[1.0, 1.0, 1.0])
    save(SKELETON)
    # Where the sockets really are on the mesh in its rest pose.
    actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0))
    comp = actor.get_editor_property('skeletal_mesh_component')
    comp.set_skeletal_mesh_asset(unreal.load_asset(MESH))
    for name, _, point in INFO['sockets']:
        t = comp.get_socket_transform(name, unreal.RelativeTransformSpace.RTS_WORLD)
        want = unreal.Vector(point[0], -point[1], point[2])
        miss = (t.translation - want).length()
        fwd, up = t.rotation.rotator().get_forward_vector(), t.rotation.rotator().get_up_vector()
        if miss > 0.2 or fwd.x < 0.999 or up.z < 0.999:
            fail('socket', name, 'at', t.translation, 'want', want, 'forward', fwd, 'up', up)
    log('sockets checked', len(INFO['sockets']))
    unreal.get_editor_subsystem(unreal.EditorActorSubsystem).destroy_actor(actor)


def anims():
    skeleton = unreal.load_asset(SKELETON)
    names = [c.replace('Anim_NbW_', '') for c in INFO['clips']]
    for name in names:
        path = clip(name)
        seq = run_import('%s/Anims/Anim_NbW_%s.fbx' % (EXPORT, name), path, skeletal_options(skeleton, True))
        log('clip', name, round(seq.get_play_length(), 3))
        save(path)
    deployed = unreal.load_asset(clip('Deployed'))
    for _, _, pose in AIM:
        seq = unreal.load_asset(clip(pose))
        seq.set_editor_property('additive_anim_type', unreal.AdditiveAnimationType.AAT_ROTATION_OFFSET_MESH_SPACE)
        seq.set_editor_property('ref_pose_type', unreal.AdditiveBasePoseType.ABPT_ANIM_FRAME)
        seq.set_editor_property('ref_pose_seq', deployed)
        seq.set_editor_property('ref_frame_index', 0)
        save(clip(pose))


def aim_offset():
    if EAL.does_asset_exist(AO):
        log('aim offset exists')
    else:
        factory = unreal.AimOffsetBlendSpaceFactoryNew()
        factory.set_editor_property('target_skeleton', unreal.load_asset(SKELETON))
        if AT.create_asset(AO.split('/')[-1], AO.rsplit('/', 1)[0], unreal.AimOffsetBlendSpace, factory) is None:
            raise RuntimeError('aim offset not created')
        uecp('animation', 'set_blendspace_axis', blendspace_path=AO, axis_index=0, axis_min=-12, axis_max=12, axis_name='Yaw', grid_divisions=2)
        uecp('animation', 'set_blendspace_axis', blendspace_path=AO, axis_index=1, axis_min=-3, axis_max=45, axis_name='Pitch', grid_divisions=2)
        for y, p, pose in AIM:
            uecp('animation', 'add_blendspace_sample', blendspace_path=AO, animation_path=clip(pose), sample_x=y, sample_y=p)
        save(AO)
    info = uecp('animation', 'get_blendspace_info', blendspace_path=AO)
    got = sorted((s['sample_x'], s['sample_y'], s['animation'].split('.')[-1]) for s in info['samples'])
    want = sorted((y, p, 'Anim_NbW_' + n) for y, p, n in AIM)
    if got != want:
        fail('aim offset samples', got)
    ref = uecp('animation', 'get_blendspace_info', blendspace_path=ML20 + '/WeaponAnims/AO_ML20')
    log('aim offset keys', sorted(info), sorted(ref))
    log('aim offset', info['axis_x'], info['axis_y'], len(got))


def montages():
    uecp('animation', 'create_anim_slot', must=False, skeleton_path=SKELETON, slot_name='Gun')
    save(SKELETON)
    for name, source, slot, twin in (('WeaponAnims/Montage_NbW_Fire', 'Fire', 'Gun', 'WeaponAnims/Montage_ML20_Fire'),
                                     ('PackDeploy/Montage_NbW_DeployToPacked', 'DeployedToPacked', 'DefaultSlot', 'PackDeploy/Montage_ML20_DeployToPacked'),
                                     ('WheelAnims/Montage_NbW_WheelsFWD', 'WheelsFWD', 'DefaultSlot', 'WheelAnims/Montage_ML20_WheelsFWD')):
        path = ROOT + '/' + name
        if not EAL.does_asset_exist(path):
            uecp('animation', 'create_montage', source_animation=clip(source), name=path.rsplit('/', 1)[1], save_path=path.rsplit('/', 1)[0])
        if slot != 'DefaultSlot':
            uecp('animation', 'set_montage_slot_name', montage_path=path, new_slot_name=slot)
        montage, ref = unreal.load_asset(path), unreal.load_asset(ML20 + '/' + twin)
        for prop in ('blend_in', 'blend_out', 'blend_out_trigger_time', 'enable_auto_blend_out'):
            montage.set_editor_property(prop, ref.get_editor_property(prop))
        save(path)
        summary = uecp('animation', 'get_montage_summary', montage_path=path)
        log('montage', name, round(montage.get_play_length(), 3), summary.get('slot_tracks'), 'blend in',
            montage.get_editor_property('blend_in').get_editor_property('blend_time'), 'out',
            montage.get_editor_property('blend_out').get_editor_property('blend_time'))


def anim_blueprint():
    bp = duplicate(ML20 + '/AnimBp_TW_ML20', ANIM_BP)
    bp.set_editor_property('target_skeleton', unreal.load_asset(SKELETON))
    for node in uecp('animation', 'get_anim_graph_nodes', anim_blueprint_path=ANIM_BP)['nodes']:
        if node['node_class'] == 'AnimGraphNode_RotationOffsetBlendSpace':
            uecp('animation', 'set_anim_node_property', anim_blueprint_path=ANIM_BP, node_guid=node['node_guid'], property_name='BlendSpace',
                 property_value=AO, value=AO)
    compile_bp(ANIM_BP)

    def apply():
        cdo = cdo_of(bp)
        seq = cdo.get_editor_property('Sequences')
        seq.set_editor_property('packed_sequence', unreal.load_asset(clip('Packed')))
        seq.set_editor_property('deployed_sequence', unreal.load_asset(clip('Deployed')))
        cdo.set_editor_property('Sequences', seq)
        gun = cdo.get_editor_property('GunMontages')
        fire = unreal.load_asset(ROOT + '/WeaponAnims/Montage_NbW_Fire')
        gun.set_editor_property('fire_montage', fire)
        gun.set_editor_property('burst_fire_montage', fire)
        cdo.set_editor_property('GunMontages', gun)
        moves = cdo.get_editor_property('DeployAndMvtMontages')
        moves.set_editor_property('deploy_to_packed', unreal.load_asset(ROOT + '/PackDeploy/Montage_NbW_DeployToPacked'))
        moves.set_editor_property('move_fwd_montage', unreal.load_asset(ROOT + '/WheelAnims/Montage_NbW_WheelsFWD'))
        cdo.set_editor_property('DeployAndMvtMontages', moves)
    apply()
    compile_bp(ANIM_BP)
    apply()
    save(ANIM_BP)
    nodes = uecp('animation', 'get_anim_graph_nodes', anim_blueprint_path=ANIM_BP)['nodes']
    used = sorted({n.get('current_asset', '').split('/')[-1] for n in nodes if n.get('current_asset')})
    log('anim graph assets', used)
    if any('ML20' in u or 'B4' in u for u in used):
        fail('anim graph still uses', used)
    text = ' '.join(str(cdo_of(bp).get_editor_property(p).export_text()) for p in ('Sequences', 'GunMontages', 'DeployAndMvtMontages'))
    if 'ML20' in text or text.count('NbW') < 6:
        fail('anim defaults', text)


STEPS = [textures, materials, meshes, sockets, anims, aim_offset, montages, anim_blueprint]
only = os.environ.get('NW_STEPS')
for step in STEPS:
    if only and step.__name__ not in only.split(','):
        continue
    try:
        step()
    except Exception as error:
        fail(step.__name__, error)
        break
finish('ART')
