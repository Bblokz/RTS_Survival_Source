"""Side/Door clip agent: measures candidate source clips (root track with yaw, body points in root-relative and
component space, facing) so the splices can be planned. Headless (-nullrhi). Writes Saved/CrewEscape/Anims/side_door/probe.json.
"""
import json
import math
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_clip_tools as T  # noqa: E402

OUT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/side_door/'
NATIVE = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimLibrary/StarterAimingAnimations/'
CLIPS = ['RT_anim_LedgeClimbing_Down', 'RT_anim_Climb_Down', 'RT_anim_GrabWall_From_Top', 'RT_anim_Wall_Jump_Out',
         'RT_AS_Car_Driver_GetIn', 'RT_anim_Run_To_Prone_02_R', 'RT_AS_Grappel_Land', 'RT_AS_Hit', 'RT_AS_Hit2',
         'RT_anim_Stand_To_Prone', 'RT_anim_LandRoll_R', 'RT_anim_Slide_L', 'RT_AS_Grappel_Jump', 'RT_anim_Vault',
         'RT_anim_Prone_Fwd_Loop_R', 'RT_anim_Crouch_Idle', 'RT_MM_Land', 'RT_anim_Knocked_Reviving',
         'RT_anim_Downed_Idle_R', 'RT_anim_Mantle_1M_R',
         NATIVE + 'Hit_React_1', NATIVE + 'Hit_React_2', NATIVE + 'Hit_React_3', NATIVE + 'Hit_React_4',
         '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/AimPosMontages/BaseAnimations/Stand_To_Prone',
         '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimLibrary/CoverAnimations/Cover2CoverTransitions/Anim_RTS_RollToCover',
         '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimLibrary/DeathAnimations/Prone_Death_1']
POINTS = ['pelvis', 'head', 'hand_l', 'hand_r', 'foot_l', 'foot_r', 'ball_l', 'ball_r', 'thigh_l', 'thigh_r']


def comp(pose, bone):
    return unreal.AnimPoseExtensions.get_bone_pose(pose, bone, T.COMPONENT)


def r1(v):
    return [round(v.x, 1), round(v.y, 1), round(v.z, 1)]


def facing(pose):
    """Yaw (deg) the body faces in component space: perpendicular to thigh_r -> thigh_l. +Y = 90."""
    l = comp(pose, 'thigh_l').translation
    r = comp(pose, 'thigh_r').translation
    side = l - r
    # Character facing +Y has thigh_l at -X?  Report both the raw side vector yaw and a derived facing.
    return round(math.degrees(math.atan2(side.y, side.x)), 1)


def probe(name, samples=12):
    anim = T.load(name)
    length = anim.get_play_length()
    rows = []
    for i in range(samples + 1):
        t = length * i / samples
        pose = T.pose_at(anim, t)
        root = comp(pose, 'root')
        row = {'t': round(t, 2), 'root': r1(root.translation),
               'root_yaw': round(root.rotation.rotator().yaw, 1), 'side_yaw': facing(pose)}
        for b in POINTS:
            try:
                row[b] = r1(comp(pose, b).translation)
            except Exception:  # noqa: BLE001
                pass
        rows.append(row)
    return {'length': round(length, 3), 'frames': int(round(length * T.FPS)), 'rows': rows}


result = {}
for clip in CLIPS:
    try:
        result[clip.split('/')[-1]] = probe(clip)
    except Exception as exc:  # noqa: BLE001
        result[clip.split('/')[-1]] = {'error': str(exc)}
os.makedirs(OUT, exist_ok=True)
with open(OUT + 'probe.json', 'w') as handle:
    json.dump(result, handle, indent=1)
print('[CE_PROBE] done', len(result))
