"""Headless: do existing InfantryMaster clips drive the ik_* bones (follow hands/feet)? And what do RT_ clips do?
Also: which bones of the crew meshes skin vertices to ik_* bones (the floating speck on the Soviet mesh)."""
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_anim_common as C  # noqa: E402

R = {}
PAIRS = [('ik_hand_gun', 'hand_r'), ('ik_hand_r', 'hand_r'), ('ik_hand_l', 'hand_l'), ('ik_foot_l', 'foot_l'),
         ('ik_foot_r', 'foot_r')]
CLIPS = ['/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/Movement/Anim_SquadUnit_Jog',
         '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimLibrary/StarterAimingAnimations/Prone_Idle',
         '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/AimPosMontages/BaseAnimations/Stand_To_Prone',
         '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimLibrary/CoverAnimations/Canim_JumpLand',
         C.OUT_PATH + '/RT_anim_LandRoll_R']
for clip in CLIPS:
    anim = unreal.load_asset(clip)
    if anim is None:
        R[clip] = 'missing'
        continue
    out = {}
    for t in [0.0, anim.get_play_length() * 0.5]:
        pose = C.pose_at(anim, t)
        row = {}
        for ik, fk in PAIRS:
            a = unreal.AnimPoseExtensions.get_bone_pose(pose, ik, unreal.AnimPoseSpaces.WORLD).translation
            b = unreal.AnimPoseExtensions.get_bone_pose(pose, fk, unreal.AnimPoseSpaces.WORLD).translation
            row[ik] = [C.vec(a), C.vec(b), round((a - b).length(), 1)]
        out[f't{t:.2f}'] = row
    tracks = None
    try:
        tracks = [str(n) for n in unreal.AnimationLibrary.get_animation_track_names(anim)]
    except Exception as e:  # noqa: BLE001
        tracks = repr(e)
    out['ik_tracks'] = [n for n in tracks if n.startswith('ik_')] if isinstance(tracks, list) else tracks
    out['num_tracks'] = len(tracks) if isinstance(tracks, list) else None
    R[clip] = out

# Skin weights on ik bones (LOD0) per crew mesh.
for key, path in list(C.CREW_MESHES.items()) + [('master', C.TARGET_MESH)]:
    mesh = unreal.load_asset(path)
    try:
        sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
        R['mesh_' + key] = {'lods': sub.get_lod_count(mesh)}
    except Exception as e:  # noqa: BLE001
        R['mesh_' + key] = repr(e)
C.dump('check_ik_bones.json', R)
print('CHECK_IK_DONE')
