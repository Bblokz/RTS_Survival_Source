"""Pass 2 on the team weapon fire anims (after fix_fire_anims.py), from the runtime probe (fire_legs lines):

1. Every leg / trail / wheel track in a fire sequence is keyed constant at the pose the game blends it against:
   additive sequences -> their additive base (ref_pose_seq frame), so the delta is zero; non-additive -> the deployed
   sequence frame 0. (sFH 18 trail 12 deg, ZiS-3 wheel 4 deg, Maxim wheel 4 deg moved during shots.)
2. Fire / burst montages blend in over BLEND_IN s instead of 0.25 s: a 0.25 s blend-in ramped the 0.05 s kick into a
   0.27 s push in game.
TWFL_DRY=1 only logs.
"""
import json
import os

import unreal as u

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/TWFireLegs'
DRY = os.environ.get('TWFL_DRY') == '1'
BLEND_IN = 0.03
WATCHED = ['B_RightLeg', 'B_LeftLeg', 'B_Legs', 'Trail_L', 'Trail_R', 'B_TrailL', 'B_TrailR', 'B_LeftWheel',
           'B_RightWheel', 'Wheel_L', 'Wheel_R']
TW = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/'
ALL = u.EditorAssetLibrary.list_assets(TW, recursive=True)


def key(seq, bone, frame):
    return u.AnimationLibrary.get_bone_pose_for_frame(seq, bone, frame, False)


def set_blend_in(montage):
    ab = montage.get_editor_property('blend_in')
    old = ab.get_editor_property('blend_time')
    if abs(old - BLEND_IN) < 1e-4:
        return old, False
    if not DRY:
        ab.set_editor_property('blend_time', BLEND_IN)
        montage.set_editor_property('blend_in', ab)
        try:
            montage.set_editor_property('blend_in_time', BLEND_IN)
        except Exception:  # noqa: BLE001  (deprecated mirror, absent in some versions)
            pass
    return old, True


out = []
for r in json.load(open(ROOT + '/audit.json')):
    abp = r['abp']
    seq = u.load_asset(r['fire_montage']['anims'][0]['path'])
    abp_path = next(p.split('.')[0] for p in ALL if p.split('/')[-1].split('.')[0] == abp)
    cdo = u.get_default_object(u.EditorAssetLibrary.load_blueprint_class(abp_path))
    additive = seq.get_editor_property('additive_anim_type') != u.AdditiveAnimationType.AAT_NONE
    if additive:
        base = seq.get_editor_property('ref_pose_seq')
        base_frame = seq.get_editor_property('ref_frame_index')
    else:
        base = cdo.get_editor_property('sequences').get_editor_property('deployed_sequence')
        base_frame = 0
    nkeys = u.AnimationLibrary.get_num_frames(seq) + 1
    tracks = [str(t) for t in u.AnimationLibrary.get_animation_track_names(seq)]
    base_tracks = [str(t) for t in u.AnimationLibrary.get_animation_track_names(base)]
    plan = {}
    for b in WATCHED:
        if b not in tracks:
            continue
        tf = key(base, b, base_frame) if b in base_tracks else key(seq, b, 0)
        dev = max((key(seq, b, f).translation - tf.translation).length() +
                  2.0 * key(seq, b, f).rotation.angular_distance(tf.rotation) * 57.2958 for f in range(nkeys))
        if dev > 0.01:
            plan[b] = (tf, dev)
    gm = cdo.get_editor_property('gun_montages')
    montages = list({m.get_path_name(): m for m in (gm.get_editor_property('fire_montage'),
                                                gm.get_editor_property('burst_fire_montage')) if m}.values())
    blends = {m.get_name(): set_blend_in(m) for m in montages}
    for b, (tf, dev) in plan.items():
        u.log_warning('TWFL p2 %s %s dev=%.2f -> %s' % (abp, b, dev, 'additive base' if additive else 'deployed'))
    res = dict(abp=abp, seq=seq.get_name(), additive=additive, base=base.get_name(),
               bones={b: round(d, 2) for b, (t, d) in plan.items()}, blend_in={k: v[0] for k, v in blends.items()})
    if not DRY:
        if plan:
            ctrl = seq.get_editor_property('controller')
            ctrl.open_bracket(u.Text('TWFL pass2'), False)
            for b, (tf, dev) in plan.items():
                ctrl.set_bone_track_keys(b, [tf.translation] * nkeys, [tf.rotation] * nkeys, [tf.scale3d] * nkeys,
                                         False)
            ctrl.close_bracket(False)
            worst = max((key(seq, b, f).translation - tf.translation).length() +
                        key(seq, b, f).rotation.angular_distance(tf.rotation) * 57.2958
                        for b, (tf, d) in plan.items() for f in range(nkeys))
            res['readback'] = round(worst, 4)
            res['saved_seq'] = bool(worst < 0.05 and u.EditorAssetLibrary.save_loaded_asset(seq, False))
        res['saved_montages'] = {m.get_name(): bool(u.EditorAssetLibrary.save_loaded_asset(m, False))
                                 for m in montages if blends[m.get_name()][1]}
        res['blend_now'] = {m.get_name(): m.get_editor_property('blend_in').get_editor_property('blend_time')
                            for m in montages}
    out.append(res)
    u.log_warning('TWFL p2 res ' + json.dumps(res))
open(ROOT + ('/pass2_dry.json' if DRY else '/pass2.json'), 'w').write(json.dumps(out, indent=1))
u.log_warning('TWFL p2 done %d' % len(out))
u.SystemLibrary.quit_editor()
