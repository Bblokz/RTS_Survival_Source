"""Shared data and helpers for the crew escape retarget scripts (Manny -> InfantryMaster).
Imported by build_retarget.py, measure_clips.py and render_contact_sheets.py (all run inside UnrealEditor python).
"""
import json
import unreal

ROOT_DIR = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/'
RET_PATH = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/CrewEscape/Retarget'
OUT_PATH = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/CrewEscape/Source'
STAGE_PATH = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/CrewEscape/Source/_Staging'
PREFIX = 'RT_'

TARGET_MESH = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Skeletons/SK_InfantryMaster'
CREW_MESHES = {
    'scavenger': '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Skeletons/PostApocalyptic/Mesh/SK_PostApoSoldier',
    'soviet': '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/SkeletonsRus/RusSoldier/SK_RussianSoldier',
}

FAL = '/Game/FreeAnimationLibrary/Animations/'
AR = '/Game/AssaultRifleAnims/Animations/'
HB = '/Game/RTS_HB/DEMO/Topdown_template/Characters/Mannequins/Animations/Manny/'

# Pack -> (source mesh used to play the clips, IK rig + retargeter suffix, clips).
PACKS = {
    'FAL': {
        'mesh': '/Game/FreeAnimationLibrary/Demo/Characters/Mannequins/Meshes/SKM_Manny_Simple',
        'clips': [FAL + p for p in [
            'LedgeClimb/anim_LedgeClimb_ClimbUp', 'LedgeClimb/anim_LedgeClimbing_Down',
            'Climbing_Animations/WallGrab_unGrab/anim_ClimbUp_At_Top',
            'Climbing_Animations/WallGrab_unGrab/anim_GrabWall_From_Top',
            'Climbing_Animations/Climbing/anim_Climb_Down', 'Climbing_Animations/WallChange/anim_Wall_Jump_Out',
            'Vault/anim_Vault', 'Ladder/anim_Ladder_Down', 'Jump/anim_InPlace_Jump_L', 'Jump/anim_jog_jump_R',
            'FallLoop/anim_FallLoop_01_L', 'FallLoop/anim_FallLoop_02_L', 'LandingRoll/anim_LandRoll_R',
            'UnarmedProne/anim_Stand_To_Prone', 'UnarmedProne/anim_Run_To_Prone_02_R',
            'UnarmedProne/anim_Prone_Fwd_Loop_R', 'UnarmedProne/anim_Prone_Idle', 'UnarmedProne/anim_Prone_To_Stand',
            'UnarmedProne/anim_Prone_Fwd_Left_Loop', 'UnarmedProne/anim_Prone_Fwd_Right_Loop',
            'UnarmedProne/anim_Prone_Bwd_Loop_R', 'UnarmedProne/anim_Prone_Bwd_Left_Loop',
            'UnarmedProne/anim_Prone_Bwd_Right_Loop', 'UnarmedProne/anim_Prone_Left_loop',
            'UnarmedProne/anim_Prone_Right_Loop',
            'Update_2/Grappel/AS_Grappel_Jump', 'Update_2/Grappel/AS_Grappel_Land',
            # Extras found in the pack.
            'Mantle/anim_Mantle_1M_R', 'Mantle/anim_Mantle_2M_R', 'Revive/anim_Downed_Idle_R',
            'Revive/anim_Self_Revive_F_R', 'Revive/anim_Knocked_Reviving', 'Slide/anim_Slide_L',
            'Crouch/anim_Crouch_Idle', 'Update_2/Car/AS_Car_Driver_GetIn', 'Update_2/Sleep/AS_Sleep_01',
            'Update_2/Sleep/AS_Sleep_02', 'Update_2/Sleep/AS_Sleep_03', 'Update_2/Sleep/AS_Sleep_04',
        ]],
    },
    'AR': {
        'mesh': '/Game/AssaultRifleAnims/Demo/Characters/Mannequins/Meshes/SKM_Manny',
        'clips': [AR + p for p in ['AS_CrawlForward', 'AS_FromStandToProne', 'AS_Prone', 'AS_Hit', 'AS_Hit2',
                                   'AS_Death']],
    },
    'HB': {
        'mesh': '/Game/RTS_HB/DEMO/Topdown_template/Characters/Mannequins/Meshes/SKM_Manny',
        'clips': [HB + p for p in ['MM_Land', 'MM_Jump', 'MM_Fall_Loop']],
    },
}

KEY_BONES = ['root', 'pelvis', 'head', 'hand_l', 'hand_r', 'foot_l', 'foot_r', 'ball_l', 'ball_r', 'calf_l',
             'calf_r', 'lowerarm_l', 'lowerarm_r', 'spine_03']


def asset_name(path):
    return path.split('/')[-1]


def rt_path(source_clip_path):
    return f'{OUT_PATH}/{PREFIX}{asset_name(source_clip_path)}'


def eval_options():
    opts = unreal.AnimPoseEvaluationOptions()
    opts.set_editor_property('evaluation_type', unreal.AnimDataEvalType.RAW)
    opts.set_editor_property('should_retarget', False)
    return opts


def pose_at(anim, t):
    return unreal.AnimPoseExtensions.get_anim_pose_at_time(anim, t, eval_options())


def vec(v):
    return [round(v.x, 1), round(v.y, 1), round(v.z, 1)]


def measure(anim, samples=24):
    """Root/pelvis travel and per-bone min height in component space (which includes the root track)."""
    length = anim.get_play_length()
    frames = unreal.AnimationLibrary.get_num_frames(anim) if hasattr(unreal.AnimationLibrary, 'get_num_frames') else None
    res = {'length': round(length, 3), 'frames': frames,
           'enable_root_motion': anim.get_editor_property('enable_root_motion'),
           'force_root_lock': anim.get_editor_property('force_root_lock'),
           'root_lock': str(anim.get_editor_property('root_motion_root_lock'))}
    times = [length * i / samples for i in range(samples + 1)]
    track = {b: [] for b in KEY_BONES}
    for t in times:
        pose = pose_at(anim, t)
        names = [str(n) for n in unreal.AnimPoseExtensions.get_bone_names(pose)]
        for b in KEY_BONES:
            if b in names:
                track[b].append(unreal.AnimPoseExtensions.get_bone_pose(pose, b, unreal.AnimPoseSpaces.WORLD).translation)
    root = track['root']
    pelvis = track['pelvis']
    res['root_start'], res['root_end'] = vec(root[0]), vec(root[-1])
    res['root_disp'] = vec(root[-1] - root[0])
    res['pelvis_start'], res['pelvis_end'] = vec(pelvis[0]), vec(pelvis[-1])
    res['pelvis_disp'] = vec(pelvis[-1] - pelvis[0])
    # Pelvis relative to root at start and end (in-place clips: pelvis travels, root stays).
    res['pelvis_rel_root_start'] = vec(pelvis[0] - root[0])
    res['pelvis_rel_root_end'] = vec(pelvis[-1] - root[-1])
    res['min_z'] = {b: round(min(p.z for p in track[b]), 1) for b in KEY_BONES if track[b] and b != 'root'}
    res['lowest_point_per_sample'] = [round(min(track[b][i].z for b in KEY_BONES if track[b] and b != 'root'), 1)
                                      for i in range(len(times))]
    res['pelvis_z'] = [round(p.z, 1) for p in pelvis]
    # Facing: head minus pelvis horizontal direction is noisy; use foot balls vs feet (toes point forward).
    fwd = []
    for i in range(len(times)):
        if track['ball_l'] and track['foot_l']:
            d = (track['ball_l'][i] - track['foot_l'][i]) + (track['ball_r'][i] - track['foot_r'][i])
            fwd.append([round(d.x, 1), round(d.y, 1)])
    res['toe_dir_start'] = fwd[0] if fwd else None
    res['toe_dir_end'] = fwd[-1] if fwd else None
    return res


def dump(name, data):
    json.dump(data, open(ROOT_DIR + name, 'w'), indent=1)
