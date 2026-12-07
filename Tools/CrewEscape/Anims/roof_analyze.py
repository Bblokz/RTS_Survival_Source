"""Roof emerge agent: dumps component-space bone tracks of candidate source clips (headless, read only).
Writes Saved/CrewEscape/Anims/roof_analysis.json: per clip, every `step` frames: t, root xyz, root yaw and key bones xyz.
Env ROOF_CLIPS=a,b,c overrides the clip list.
"""
import json
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_clip_tools as T  # noqa: E402

CLIPS = os.environ.get('ROOF_CLIPS', '').split(',') if os.environ.get('ROOF_CLIPS') else [
    'RT_anim_LedgeClimb_ClimbUp', 'RT_anim_ClimbUp_At_Top', 'RT_anim_Mantle_1M_R', 'RT_anim_Mantle_2M_R',
    'RT_anim_Vault', 'RT_anim_Crouch_Idle',
    '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimLibrary/CoverAnimations/Canim_VaultJump',
    'AN_CrewEscape_Emerge_TurretTop', 'AN_CrewEscape_JumpOff']
BONES = ['root', 'pelvis', 'spine_03', 'head', 'hand_l', 'hand_r', 'foot_l', 'foot_r', 'ball_l', 'ball_r',
         'calf_l', 'calf_r']
OUT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/roof_analysis.json'


def r(v):
    return [round(v.x, 1), round(v.y, 1), round(v.z, 1)]


result = {}
for name in CLIPS:
    try:
        anim = T.load(name)
    except Exception as exc:  # noqa: BLE001
        result[name] = {'error': str(exc)}
        continue
    length = anim.get_play_length()
    frames = int(round(length * T.FPS))
    rows = []
    for f in range(0, frames + 1, 2):
        t = min(f / T.FPS, length)
        pose = T.pose_at(anim, t)
        row = {'t': round(t, 3)}
        for b in BONES:
            try:
                tr = unreal.AnimPoseExtensions.get_bone_pose(pose, b, T.COMPONENT)
            except Exception:  # noqa: BLE001
                continue
            row[b] = r(tr.translation)
        root = unreal.AnimPoseExtensions.get_bone_pose(pose, 'root', T.LOCAL)
        row['root_yaw'] = round(root.rotation.rotator().yaw, 1)
        rows.append(row)
    result[name.split('/')[-1]] = {'length': round(length, 3), 'frames': frames, 'rows': rows,
                                   'skeleton': str(anim.get_editor_property('skeleton').get_name())}
with open(OUT, 'w') as handle:
    json.dump(result, handle, indent=0)
print('[ROOF_ANALYZE] done', len(result))
