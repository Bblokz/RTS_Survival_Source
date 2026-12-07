"""Checks landing_kin: parents, FK against AnimPose component space, two-bone IK, ik bone rebake. Headless."""
import json
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_clip_tools as T  # noqa: E402
import landing_kin as K  # noqa: E402

out = {}
anim = T.load('RT_anim_LandRoll_R')
parents = K.derive_parents(anim, T)
out['parents'] = parents
kin = K.Kin(parents)
worst = 0.0
for t in (0.1, 0.5, 0.9, 1.5):
    key = T.local_key(anim, t)
    comp = kin.fk(key)
    pose = T.pose_at(anim, t)
    for b in comp:
        ref = unreal.AnimPoseExtensions.get_bone_pose(pose, b, T.COMPONENT).translation
        worst = max(worst, K.v_len(K.v_sub(comp[b][0], (ref.x, ref.y, ref.z))))
    scales = [abs(key[b].scale3d.x - 1) + abs(key[b].scale3d.y - 1) + abs(key[b].scale3d.z - 1) for b in key]
    out.setdefault('max_scale_dev', []).append(max(scales))
out['fk_worst_cm'] = round(worst, 4)
# IK: move the left foot 15 cm forward and 10 up, keep its rotation.
key = T.local_key(anim, 0.3)
comp = kin.fk(key)
target = K.v_add(comp['foot_l'][0], (0.0, 15.0, 10.0))
rot0 = comp['foot_l'][1]
err = kin.two_bone_ik(key, comp, 'thigh_l', 'calf_l', 'foot_l', target)
comp2 = kin.fk(key)
out['ik_err'] = round(err, 4)
out['ik_err_fk'] = round(K.v_len(K.v_sub(comp2['foot_l'][0], target)), 4)
out['ik_rot_err_deg'] = round(K.q_angle_deg(comp2['foot_l'][1], rot0), 4)
# Rebake: ik bones of a source frame should already match.
key = T.local_key(anim, 0.7)
re = K.rebake_ik_bones(kin, key)
diff = {}
for b in ('ik_foot_root', 'ik_foot_l', 'ik_foot_r', 'ik_hand_root', 'ik_hand_gun', 'ik_hand_l', 'ik_hand_r'):
    if b in key:
        a, c = K.to_tq(key[b]), K.to_tq(re[b])
        diff[b] = [round(K.v_len(K.v_sub(a[0], c[0])), 3), round(K.q_angle_deg(a[1], c[1]), 3)]
out['rebake_diff'] = diff
text = json.dumps(out, indent=1)
print('[CE_KIN]', text)
with open('D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/landing/kin_test.json', 'w') as h:
    h.write(text)
