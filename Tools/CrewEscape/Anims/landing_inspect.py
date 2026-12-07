"""Landing/jump agent: dumps root track and key bone positions (relative to the root) of candidate source clips.
Headless: UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi
Env CE_INSPECT=clip1,clip2 (bare names or /Game paths) overrides the list. Output: Saved/CrewEscape/Anims/landing/inspect.json
"""
import json
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_clip_tools as T  # noqa: E402

LIB = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimLibrary/'
DEFAULT = [
    'RT_anim_Crouch_Idle', 'RT_MM_Fall_Loop', 'RT_anim_Prone_Fwd_Loop_R',
    'RT_MM_Jump', 'RT_anim_InPlace_Jump_L', 'RT_MM_Land', 'RT_anim_LandRoll_R', 'RT_AS_Hit', 'RT_AS_Hit2',
    'RT_anim_Run_To_Prone_02_R', 'RT_anim_Stand_To_Prone', 'RT_anim_Prone_Idle', 'RT_AS_Grappel_Land',
    'RT_anim_Slide_L', 'RT_anim_jog_jump_R',
    LIB + 'CoverAnimations/Canim_JumpUp', LIB + 'CoverAnimations/Canim_JumpFall', LIB + 'CoverAnimations/Canim_JumpLand',
    LIB + 'CoverAnimations/Cover2CoverTransitions/Anim_RTS_RollToCover',
    LIB + 'StarterAimingAnimations/Jump_From_Stand', LIB + 'StarterAimingAnimations/Hit_React_1',
    LIB + 'StarterAimingAnimations/Hit_React_2', LIB + 'StarterAimingAnimations/Hit_React_3',
    LIB + 'StarterAimingAnimations/Hit_React_4', LIB + 'StarterAimingAnimations/Prone_Idle',
    '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/AimPosMontages/BaseAnimations/Stand_To_Prone',
]
BONES = ['pelvis', 'spine_03', 'head', 'hand_l', 'hand_r', 'lowerarm_l', 'lowerarm_r', 'foot_l', 'foot_r', 'ball_l',
         'ball_r', 'calf_l', 'calf_r']
STEP = 1.0 / 15.0


def rel(pose):
    root = unreal.AnimPoseExtensions.get_bone_pose(pose, 'root', T.COMPONENT)
    out = {}
    for b in BONES:
        w = unreal.AnimPoseExtensions.get_bone_pose(pose, b, T.COMPONENT)
        v = unreal.MathLibrary.make_relative_transform(w, root).translation
        out[b] = [round(v.x, 1), round(v.y, 1), round(v.z, 1)]
    return out


def inspect(name):
    anim = T.load(name)
    length = anim.get_play_length()
    rows = []
    t = 0.0
    while t <= length + 1e-4:
        pose = T.pose_at(anim, t)
        r = unreal.AnimPoseExtensions.get_bone_pose(pose, 'root', T.LOCAL)
        rot = r.rotation.rotator()
        rows.append({'t': round(t, 3), 'root': [round(r.translation.x, 1), round(r.translation.y, 1),
                                                 round(r.translation.z, 1)],
                     'root_ypr': [round(rot.yaw, 1), round(rot.pitch, 1), round(rot.roll, 1)], 'bones': rel(pose)})
        t += STEP
    return {'length': round(length, 3), 'skeleton': str(anim.get_editor_property('skeleton').get_path_name()),
            'root_motion': anim.get_editor_property('enable_root_motion'), 'rows': rows}


names = os.environ.get('CE_INSPECT', '').split(',') if os.environ.get('CE_INSPECT') else DEFAULT
out = {}
for n in names:
    try:
        out[n.split('/')[-1]] = inspect(n)
    except Exception as e:  # noqa: BLE001
        out[n.split('/')[-1]] = {'error': str(e)}
os.makedirs('D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/landing', exist_ok=True)
with open('D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/landing/inspect.json', 'w') as h:
    json.dump(out, h, indent=0)
print('[CE_LAND_INSPECT] done', len(out))
