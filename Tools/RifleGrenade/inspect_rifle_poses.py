"""Second inspect pass for the Schiessbecher kit (headless editor, run_rifle_grenade_editor.sh):
- the Mauser rifle's muzzle sockets and an FBX + texture export for Blender;
- the rifle aim poses as full poses (the AO clips are additive: copies with additive off are sampled), with the rifle
  pitch each pose holds (hand_r -> hand_l), so the high-angle fire pose can be blended to the launch pitch.
Writes Saved/RifleGrenade/poses.json and source/."""
import json
import math
import os

import unreal

OUT_DIR = 'D:/UE5Projects/RTS_Survival/Saved/RifleGrenade'
SRC_DIR = OUT_DIR + '/source'
SQUADS = '/Game/RTS_Survival/Blueprints/Squads/'
RIFLE_MESH = SQUADS + 'InfantryWeapons/German/Mauser/Mesh/SM_Ger_InfWeapon_MAUSER'
ANIMS = SQUADS + 'SquadUnits/Anims/'
SCRATCH = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/RifleGrenade/Scratch'
POSES = {'stand_centre': 'AO_Rifle_Standing/AO_Rifle_Centre', 'stand_up': 'AO_Rifle_Standing/AO_Rifle_Up',
         'crouch_base': 'AO_Crouch_Rifle/Crouch_Rifle_Base', 'crouch_up45': 'AO_Crouch_Rifle/Crouch_Rifle_Up45',
         'crouch_idle': 'AO_Crouch_Rifle/Crouch_Rifle_Idle_Sequence', 'hip_idle': 'Idle/Idle_Rifle_Hip'}
WATCH = ('root', 'pelvis', 'spine_03', 'head', 'hand_r', 'hand_l', 'ik_hand_gun', 'foot_l', 'foot_r', 'calf_l', 'calf_r')


def export(asset, exporter, filename):
    task = unreal.AssetExportTask()
    task.object = asset
    task.filename = filename
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    task.exporter = exporter
    return bool(unreal.Exporter.run_asset_export_task(task))


def options():
    opts = unreal.AnimPoseEvaluationOptions()
    opts.set_editor_property('evaluation_type', unreal.AnimDataEvalType.RAW)
    opts.set_editor_property('should_retarget', False)
    return opts


def vec(v):
    return [round(v.x, 3), round(v.y, 3), round(v.z, 3)]


def rifle_facts(report):
    mesh = unreal.load_asset(RIFLE_MESH)
    os.makedirs(SRC_DIR, exist_ok=True)
    report['rifle_fbx'] = export(mesh, unreal.StaticMeshExporterFBX(), SRC_DIR + '/SM_Ger_InfWeapon_MAUSER.fbx')
    bounds = mesh.get_bounding_box()
    report['rifle_bounds'] = [vec(bounds.min), vec(bounds.max)]
    report['rifle_sockets'] = {}
    for name in ('BulletLaunch0', 'BulletOut0'):
        socket = mesh.find_socket(name)
        if socket:
            rot = socket.get_editor_property('relative_rotation')
            report['rifle_sockets'][name] = {'loc': vec(socket.get_editor_property('relative_location')),
                                             'rot_rpy': [rot.roll, rot.pitch, rot.yaw]}
    report['rifle_materials'] = [m.material_interface.get_path_name() if m.material_interface else None
                                 for m in mesh.get_editor_property('static_materials')]
    textures = []
    for slot in mesh.get_editor_property('static_materials'):
        material = slot.material_interface
        while isinstance(material, unreal.MaterialInstance):
            for value in material.get_editor_property('texture_parameter_values'):
                texture = value.parameter_value
                if not texture:
                    continue
                settings = texture.get_editor_property('compression_settings').name
                ok = settings in ('TC_DEFAULT', 'TC_MASKS') and export(
                    texture, unreal.TextureExporterTGA(), '%s/%s.tga' % (SRC_DIR, texture.get_name()))
                textures.append([str(value.parameter_info.name), texture.get_name(), settings, ok])
            material = material.get_editor_property('parent')
    report['rifle_textures'] = textures


def full_pose_copy(label, rel):
    source = ANIMS + rel
    copy = '%s/%s' % (SCRATCH, label)
    if unreal.EditorAssetLibrary.does_asset_exist(copy):
        unreal.EditorAssetLibrary.delete_asset(copy)
    unreal.EditorAssetLibrary.duplicate_asset(source, copy)
    anim = unreal.load_asset(copy)
    anim.set_editor_property('additive_anim_type', unreal.AdditiveAnimationType.AAT_NONE)
    return anim


def pose_facts(report):
    report['poses'] = {}
    for label, rel in POSES.items():
        anim = full_pose_copy(label, rel)
        entry = {'length': anim.get_play_length()}
        for t in (0.0,):
            pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(anim, t, options())
            world = {b: unreal.AnimPoseExtensions.get_bone_pose(pose, b, unreal.AnimPoseSpaces.WORLD)
                     for b in WATCH}
            entry['component'] = {b: vec(tr.translation) for b, tr in world.items()}
            gun = world['ik_hand_gun']
            forward = gun.rotation.get_axis_x()
            right = gun.rotation.get_axis_y()
            up = gun.rotation.get_axis_z()
            entry['ik_hand_gun_axes'] = {'x': vec(forward), 'y': vec(right), 'z': vec(up)}
            hands = world['hand_l'].translation - world['hand_r'].translation
            flat = math.hypot(hands.x, hands.y)
            entry['hands_pitch_deg'] = round(math.degrees(math.atan2(hands.z, flat)), 1)
            hand_r = world['hand_r']
            entry['hand_r_axes'] = {'x': vec(hand_r.rotation.get_axis_x()),
                                    'y': vec(hand_r.rotation.get_axis_y()),
                                    'z': vec(hand_r.rotation.get_axis_z())}
        report['poses'][label] = entry
    unreal.EditorAssetLibrary.delete_directory(SCRATCH)


def main():
    report = {}
    for step in (pose_facts,):
        try:
            step(report)
        except Exception as error:  # noqa: BLE001 - keep the other steps
            report[step.__name__ + '_error'] = repr(error)
    with open(OUT_DIR + '/poses2.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    unreal.log_warning('RIFLE_GRENADE_POSES done')


try:
    main()
finally:
    unreal.SystemLibrary.quit_editor()
