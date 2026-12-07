# Headless: per-frame heights (cm, hatch frame: the clip origin is the rim) of root, pelvis, head, hands and feet for
# the roof emerge and landing clips. Lines start with "CEP". Used to fix the TurretTop pop-in, HullTop depth and the
# landing pause.
import sys
sys.path.append('D:/UE5Projects/RTS_Survival/Source/Tools/CrewEscape/Anims')
import unreal
import ce_clip_tools as t

BONES = ['root', 'pelvis', 'head', 'hand_l', 'hand_r', 'foot_l', 'foot_r']
for name in ['AN_CrewEscape_Emerge_TurretTop', 'AN_CrewEscape_Emerge_HullTop', 'AN_CrewEscape_Land_Roll',
             'AN_CrewEscape_Land_Hard']:
    anim = t.load(name)
    length = anim.get_play_length()
    steps = int(round(length * 30))
    for i in range(0, steps + 1):
        tm = length * i / steps
        pose = t.pose_at(anim, tm)
        vals = []
        for b in BONES:
            v = unreal.AnimPoseExtensions.get_bone_pose(pose, b, t.COMPONENT).translation
            vals.append('%s=%.0f,%.0f,%.0f' % (b, v.x, v.y, v.z))
        unreal.log('CEP %s t=%.3f %s' % (name, tm, ' '.join(vals)))
unreal.log('CEP done')
