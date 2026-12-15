"""Rewrites the team weapon fire sequences (owner QA 2026-12-15):

1. Legs/trails/wheels: bones a non-additive fire sequence keyed away from the deployed pose (PaK 38, PaK 40, Flak 88
   legs went to the packed pose while firing) are keyed constant at the deployed sequence's pose. Additive sequences
   whose wheels did not return to rest (sFH 18, ZiS-3) get those tracks held at their first key.
2. Recoil: every recoiling bone gets one profile along its authored direction: eased kick (ease-out), short dwell at
   full recoil, smoothstep counter-recoil back to battery, then rest. Peak travel per gun in RECOIL below (component cm;
   bones keep their authored ratio when several recoil).

Run in a throwaway editor via run_editor_py.sh. TWFL_DRY=1 only logs. Backups: Saved/TWFireLegs/backup_fire_anims.
"""
import json
import os

import unreal as u

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/TWFireLegs'
DRY = os.environ.get('TWFL_DRY') == '1'
AUD = {r['abp']: r for r in json.load(open(ROOT + '/audit_before.json'))}
AX = {r['abp']: r for r in json.load(open(ROOT + '/axis_before.json'))}
CUR = {c['abp']: c for c in json.load(open(ROOT + '/curves_before.json'))}
TW = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/'
ALL = u.EditorAssetLibrary.list_assets(TW, recursive=True)

HEAVY = (0.06, 0.10, 0.80)
FIELD = (0.05, 0.06, 0.65)
LIGHT = (0.04, 0.04, 0.45)
AUTO = (0.03, 0.02, 0.16)
MORTAR = (0.03, 0.02, 0.22)
MG = (0.02, 0.0, 0.06)
# abp: (recoil bones, target peak in component cm for the first bone, timing)
RECOIL = {
    'AnimBp_TW_Flak37MM': (['B_Gun', 'B_Muzzle'], 18.0, AUTO),
    'AnimBp_TWFlak88': (['B_Gun'], 95.0, FIELD),
    'AnimBp_TW_Lefh': (['B_Gun'], 85.0, FIELD),
    'AnimBp_Sfh18': (['Cannon_Fire'], 146.0, HEAVY),
    'AnimBp_Morser': (['B_Gun'], 100.0, HEAVY),
    'AnimBp_TW_Pak': (['B_Gun'], 85.0, FIELD),
    'AnimBp_TWPak40': (['B_Gun'], 87.5, FIELD),
    'AnimBp_120RusMortar': (['B_Gun'], 6.0, MORTAR),
    'AnimBp_TW_53K': (['B_Gun'], 35.0, LIGHT),
    'AnimBp_TW_B4': (['B_Gun'], 105.0, HEAVY),
    'AnimBp_TW_Bofors': (['B_Gun'], 20.0, AUTO),
    'AnimBp_TW_BS3': (['B_Gun'], 90.0, FIELD),
    'AnimBp_Maxim': (['B_Gun'], 2.5, MG),
    'AnimBp_TW_ML20': (['B_Gun'], 110.0, HEAVY),
    'SK_TW_SovietHowitzer_Skeleton_AnimBlueprint': (['B_Gun'], 90.0, FIELD),
    'SK_TW_Zis3_Skeleton_AnimBlueprint': (['B_Gun'], 80.0, FIELD),
    'AnimBp_GerMortar': (['B_Gun'], 6.0, MORTAR),
}
HOLD_AT_FIRST_KEY = {'AnimBp_Sfh18': ['Wheel_L', 'Wheel_R'],
                     'SK_TW_Zis3_Skeleton_AnimBlueprint': ['B_RightWheel', 'B_LeftWheel']}


def smoothstep(x):
    return x * x * (3.0 - 2.0 * x)


def profile(t, kick, hold, ret):
    if t <= 0.0:
        return 0.0
    if t < kick:
        x = t / kick
        return 1.0 - (1.0 - x) * (1.0 - x)
    t -= kick
    if t < hold:
        return 1.0
    t -= hold
    if t < ret:
        return 1.0 - smoothstep(t / ret)
    return 0.0


def key(seq, bone, frame):
    return u.AnimationLibrary.get_bone_pose_for_frame(seq, bone, frame, False)


def fix(abp):
    r = AUD[abp]
    seq = u.load_asset(r['fire_montage']['anims'][0]['path'])
    abp_path = next(p.split('.')[0] for p in ALL if p.split('/')[-1].split('.')[0] == abp)
    cdo = u.get_default_object(u.EditorAssetLibrary.load_blueprint_class(abp_path))
    dep = cdo.get_editor_property('sequences').get_editor_property('deployed_sequence')
    frames = u.AnimationLibrary.get_num_frames(seq)
    nkeys = frames + 1
    length = seq.get_play_length()
    dt = length / max(frames, 1)
    tracks = [str(t) for t in u.AnimationLibrary.get_animation_track_names(seq)]
    plan = {}
    # 1. legs held at the deployed pose
    for b in CUR[abp].get('off_dep', {}):
        if b not in tracks:
            continue
        tf = key(dep, b, 0)
        plan[b] = ([tf.translation] * nkeys, [tf.rotation] * nkeys, [tf.scale3d] * nkeys, 'deployed')
    for b in HOLD_AT_FIRST_KEY.get(abp, []):
        if b in tracks:
            tf = key(seq, b, 0)
            plan[b] = ([tf.translation] * nkeys, [tf.rotation] * nkeys, [tf.scale3d] * nkeys, 'first key')
    # 2. recoil profile
    bones, target_cs, (kick, hold, ret) = RECOIL[abp]
    ret = min(ret, max(0.05, length - kick - hold - 1.5 * dt))
    first_old = None
    for b in bones:
        if b not in tracks:
            continue
        k0 = key(seq, b, 0)
        peak = max((key(seq, b, f).translation - k0.translation for f in range(nkeys)), key=lambda v: v.length())
        if peak.length() < 1e-4:
            continue
        old_local = peak.length()
        if first_old is None:
            first_old = old_local
        # component cm of the first bone -> local units via the measured comp/local ratio of the first bone
        comp_old = AX[abp].get('recoil_len') or old_local
        scale = target_cs / comp_old
        new_local = old_local * scale
        d = peak.normal()
        pos = [k0.translation + d * (new_local * profile(f * dt, kick, hold, ret)) for f in range(nkeys)]
        plan[b] = (pos, [k0.rotation] * nkeys, [k0.scale3d] * nkeys,
                   'recoil %.2f->%.2f local (%.1f->%.1f cs) kick %.2f hold %.2f ret %.2f' % (
                       old_local, new_local, comp_old * old_local / first_old, target_cs * old_local / first_old,
                       kick, hold, ret))
    # Transform curves (additive layer tracks) add on top of the bone track: bake every curved bone into its track
    # (the original evaluated motion unless planned above) and remove the curves, so the track is the whole motion.
    curved = [str(n) for n in u.AnimationLibrary.get_animation_curve_names(seq, u.RawCurveTrackTypes.RCT_TRANSFORM)]
    for b in curved:
        if b not in plan and b in tracks:
            kf = [key(seq, b, f) for f in range(nkeys)]
            plan[b] = ([k.translation for k in kf], [k.rotation for k in kf], [k.scale3d for k in kf],
                       'baked from layer curve')
    for b, (p, q, s_, why) in plan.items():
        u.log_warning('TWFL fix %s %s %s keys=%d' % (abp, b, why, nkeys))
    if DRY:
        return dict(abp=abp, seq=seq.get_name(), curved=curved, plan={b: v[3] for b, v in plan.items()})
    for b in curved:
        u.AnimationLibrary.remove_curve(seq, b, False)
    left = [str(n) for n in u.AnimationLibrary.get_animation_curve_names(seq, u.RawCurveTrackTypes.RCT_TRANSFORM)]
    ctrl = seq.get_editor_property('controller')
    ctrl.open_bracket(u.Text('TWFL fire fix'), False)
    for b, (p, q, s_, why) in plan.items():
        ctrl.set_bone_track_keys(b, p, q, s_, False)
    ctrl.close_bracket(False)
    # read back: the evaluated pose must now equal the planned keys
    worst = 0.0
    for b, (p, q, s_, why) in plan.items():
        for f in range(nkeys):
            worst = max(worst, (key(seq, b, f).translation - p[f]).length())
    if worst > 0.05 or left:
        u.log_warning('TWFL fix READBACK %s worst=%.3f curves_left=%s -> not saved' % (abp, worst, left))
        return dict(abp=abp, seq=seq.get_name(), saved=False, readback=worst, curves_left=left)
    ok = u.EditorAssetLibrary.save_loaded_asset(seq, False)
    return dict(abp=abp, seq=seq.get_name(), saved=bool(ok), readback=round(worst, 4), curves_removed=curved,
                plan={b: v[3] for b, v in plan.items()})


# Only re-run a gun whose save failed: the recoil scale is computed from the ORIGINAL keys (axis.json).
ONLY = set(filter(None, os.environ.get('TWFL_FIX_ONLY', '').split(',')))
out = []
for abp in RECOIL:
    if ONLY and abp not in ONLY:
        continue
    try:
        out.append(fix(abp))
    except Exception as ex:  # noqa: BLE001
        out.append(dict(abp=abp, error=repr(ex)))
        u.log_warning('TWFL fix ERROR %s %r' % (abp, ex))
open(ROOT + ('/fix_dry.json' if DRY else '/fix.json'), 'w').write(json.dumps(out, indent=1))
u.log_warning('TWFL fix done %d dry=%s' % (len(out), DRY))
u.SystemLibrary.quit_editor()
