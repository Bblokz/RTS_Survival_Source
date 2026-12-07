"""Side/Door clip agent: dumps candidate source clips (root yaw baked so the turn shows in the body) for stick sheets.
Headless. Output: Saved/CrewEscape/Anims/side_door/src_<clip>.json
"""
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_clip_tools as T  # noqa: E402
import sd_common as S  # noqa: E402

OUT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/side_door/'
CLIPS = ['RT_anim_GrabWall_From_Top', 'RT_anim_Wall_Jump_Out', 'RT_anim_Run_To_Prone_02_R', 'RT_AS_Grappel_Land',
         'RT_AS_Hit', 'RT_AS_Hit2', 'RT_anim_Stand_To_Prone', 'RT_anim_LandRoll_R', 'RT_AS_Grappel_Jump', 'RT_MM_Land',
         'RT_anim_LedgeClimbing_Down', 'RT_AS_Car_Driver_GetIn', 'RT_anim_Slide_L', 'RT_anim_Prone_Fwd_Loop_R',
         'RT_anim_Crouch_Idle', 'RT_anim_Knocked_Reviving']
print('[CE_SD] root children', S.root_children())
for clip in CLIPS:
    keys = S.bake_root_yaw(T.sample(T.load(clip)))
    S.dump(keys, OUT + 'src_' + clip + '.json')
print('[CE_SD] dumped', len(CLIPS))
