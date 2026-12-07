"""System python: per-clip table for RETARGET_REPORT.md from final_check.json (+ which sheets exist).
  python make_report.py > table.txt   (then splice into RETARGET_REPORT.md)
"""
import json
import os

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/'
R = json.load(open(ROOT + 'final_check.json'))
BONES = ['pelvis', 'head', 'hand_l', 'hand_r', 'foot_l', 'foot_r', 'ball_l', 'ball_r', 'calf_l', 'calf_r',
         'lowerarm_l', 'lowerarm_r', 'spine_03']
VIEWED = {'anim_LedgeClimb_ClimbUp', 'anim_LandRoll_R', 'AS_CrawlForward', 'anim_Prone_Fwd_Loop_R',
          'anim_Mantle_1M_R', 'MM_Land', 'AS_Death', 'anim_Run_To_Prone_02_R', 'anim_Downed_Idle_R',
          'anim_Crouch_Idle', 'AS_FromStandToProne', 'anim_Wall_Jump_Out'}
NOTES = {
    'AS_CrawlForward': 'in-place crawl (source root and pelvis do not travel); source hands dip ~10 cm below '
                       'ground, RT ~13 cm',
    'AS_FromStandToProne': 'no root motion in source (pelvis travels 142 cm fwd, root static)',
    'AS_Prone': 'no root motion in source', 'AS_Hit': 'in place', 'AS_Hit2': 'in place',
    'AS_Death': 'no root motion in source (pelvis travels 30 cm fwd)',
    'MM_Land': 'in place (source has force root lock)', 'MM_Jump': 'in place', 'MM_Fall_Loop': 'in place',
    'anim_Ladder_Down': 'root static, pelvis goes down 249 cm (no root motion)',
    'anim_Prone_Left_loop': 'travels -X (same direction as Prone_Right_Loop, as in the source)',
    'anim_Prone_Right_Loop': 'travels -X, same direction as Prone_Left_loop (as in the source): one of the pair moves '
                             'against its name',
    'anim_Prone_Bwd_Left_Loop': 'travels FORWARD (+42 Y) as in the source; no backward crawl exists in the pack',
    'anim_Prone_Bwd_Right_Loop': 'travels FORWARD (+42 Y) as in the source; no backward crawl exists in the pack',
    'anim_Prone_Bwd_Loop_R': 'travels FORWARD: identical data to Prone_Fwd_Loop_R in the source pack',
    'anim_Wall_Jump_Out': 'travels backward (-Y); body turns 180 (toe direction +Y to -Y, as source)',
    'anim_GrabWall_From_Top': 'goes down 223 cm; body turns 180 (toe direction +Y to -Y, as source)', 'AS_Car_Driver_GetIn': 'sideways (-X), up 68 cm',
    'anim_LandRoll_R': 'lowest point -0.2 (source 0.4)',
}
rows = ['| RT clip | pack | length s | frames | root fwd Y / side X / up Z cm (source) | lowest bone cm RT/src | '
        'verdict | sheets |', '|---|---|---|---|---|---|---|---|']
for clip, v in R['clips'].items():
    name = clip.split('/')[-1]
    d, s = v['root_disp'], v['src_root_disp']
    sheets = [f'sheets/v4/{name}_{view}.png' for view in ['side', 'front'] if os.path.exists(ROOT + f'sheets/v4/{name}_{view}.png')]
    verdict = 'OK (side+front sheets viewed)' if name in VIEWED else 'OK by numbers (not viewed)'
    notes = [NOTES[name]] if name in NOTES else []
    if abs(v['lowest'] - v['src_lowest']) > 2.0:
        rb = min(BONES, key=lambda b: v['min_z'][b])
        sb = min(BONES, key=lambda b: v['src_min_z'][b])
        word = 'LOWER' if v['lowest'] < v['src_lowest'] else 'HIGHER'
        notes.append(f'lowest point {abs(v["lowest"] - v["src_lowest"]):.1f} cm {word} than source '
                     f'(RT {rb} {v["min_z"][rb]:.1f}, src {sb} {v["src_min_z"][sb]:.1f})')
    note = '; '.join(notes)
    rows.append(f'| RT_{name} | {v["pack"]} | {v["length"]:.2f} | {v["frames"]} | {d[1]:.1f} / {d[0]:.1f} / {d[2]:.1f} '
                f'({s[1]:.1f} / {s[0]:.1f} / {s[2]:.1f}) | {v["lowest"]:.1f} / {v["src_lowest"]:.1f} | {verdict}'
                f'{"; " + note if note else ""} | {"<br>".join(sheets)} |')
print('\n'.join(rows))
