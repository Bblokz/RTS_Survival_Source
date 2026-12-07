"""Roof emerge clips (roof emerge agent). Headless (DebugGame commandlet, behind memgate):
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi ...

Writes, in CLIP_DIR:
  AN_CrewEscape_Emerge_TurretTop  RT_anim_LedgeClimb_ClimbUp from the hang (hands on the rim, feet ~137 cm below it),
                                  forward root travel compressed so he rises through the hatch, cut while the first
                                  foot is on the roof, tail blended into P_Crouch.
  AN_CrewEscape_Emerge_HullTop    the same climb cut in later (feet ~120 cm below, head at the rim), quicker.
  AN_CrewEscape_Emerge_OpenTop    RT_anim_Mantle_1M_R (stand inside, hands on the wall top, leg up), depth scaled to
                                  ~110 cm, cut with one foot on the wall, tail into P_Crouch on the wall top.
  AN_CrewEscape_Emerge_TurretRear crouch-walk legs (Crouch_Walk_Fwd_Rifle_Hip, one step, root follows the planted
                                  foot) with a ducked upper body (Mantle_1M lean) that rises into P_Crouch at the sill.
Every clip ends exactly in P_Crouch with the last key's root at the origin (rebase_root 'end'); ik bones are baked
onto the FK bones afterwards. Then a per-frame component-space table of each written clip, seams and root tracks
go to Saved/CrewEscape/Anims/author_roof.json.
Optional parameter overrides: Saved/CrewEscape/Anims/roof_params.json ({clip: {param: value}}).
"""
import json
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_clip_tools as T  # noqa: E402

OUT_DIR = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/'
CROUCH_WALK = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimLibrary/StarterAimingAnimations/' \
              'Crouch_Walk_Fwd_Rifle_Hip'
PARAMS = {
    # t0/t1: source window (s); rate: playback speed; y_scale: forward root travel kept (1 = source);
    # z_scale: up travel; tail: frames blending into P_Crouch; hold: frames of P_Crouch at the end;
    # tail_dy: extra forward root travel during the tail (cm).
    'TurretTop': {'source': 'RT_anim_LedgeClimb_ClimbUp', 't0': 0.0, 't1': 1.07, 'rate': 1.0, 'y_scale': 0.3,
                  'z_scale': 1.0, 'tail': 11, 'hold': 5, 'tail_dy': 6.0, 'head_hold': 0},
    'HullTop': {'source': 'RT_anim_LedgeClimb_ClimbUp', 't0': 0.33, 't1': 1.07, 'rate': 0.8, 'y_scale': 0.3,
                'z_scale': 1.0, 'tail': 11, 'hold': 5, 'tail_dy': 6.0, 'head_hold': 0},
    'OpenTop': {'source': 'RT_anim_Mantle_1M_R', 't0': 0.0, 't1': 1.5, 'rate': 1.15, 'y_scale': 1.0,
                'z_scale': 1.2, 'tail': 11, 'hold': 4, 'tail_dy': None, 'end_y': 52.0, 'head_hold': 0},
    'TurretRear': {'t0': 1.2, 't1': 1.6, 'rate': 0.6, 'tail': 12, 'hold': 4, 'head_hold': 5,
                   'lean_source': 'RT_anim_Mantle_1M_R', 'lean_time': 0.87, 'lean_weight': 0.0,
                   'duck_deg': 75.0, 'duck_until': 0.85, 'pelvis_drop': 16.0, 'drop_until': 0.55},
}
PARAM_FILE = OUT_DIR + 'roof_params.json'
if os.path.exists(PARAM_FILE):
    for clip_kind, overrides in json.load(open(PARAM_FILE)).items():
        PARAMS.setdefault(clip_kind, {}).update(overrides)

LOWER = ('root', 'pelvis', 'thigh_', 'calf_', 'foot_', 'ball_', 'ik_foot')
IK = [('ik_foot_l', 'foot_l', 'ik_foot_root'), ('ik_foot_r', 'foot_r', 'ik_foot_root'),
      ('ik_hand_gun', 'hand_r', 'ik_hand_root'), ('ik_hand_l', 'hand_l', 'ik_hand_gun'),
      ('ik_hand_r', 'hand_r', 'ik_hand_gun')]
TABLE_BONES = ['root', 'pelvis', 'head', 'hand_l', 'hand_r', 'foot_l', 'foot_r', 'ball_l', 'ball_r', 'calf_l',
               'calf_r', 'spine_03']


def vec(x, y, z):
    return unreal.Vector(x, y, z)


def set_root(key, translation):
    out = dict(key)
    root = key[T.ROOT]
    out[T.ROOT] = T._make(translation, root.rotation, root.scale3d)
    return out


def scale_root_axes(keys, x=1.0, y=1.0, z=1.0):
    """scale_root with separate X (sideways), Y (forward), Z factors, relative to the first key."""
    origin = keys[0][T.ROOT].translation
    out = []
    for key in keys:
        d = key[T.ROOT].translation - origin
        out.append(set_root(key, origin + vec(d.x * x, d.y * y, d.z * z)))
    return out


def smooth(x):
    return T._smooth(x)


def crouch_tail(keys, frames, hold_frames, end_root):
    """Appends `frames` keys that blend the last key into P_Crouch while the root eases to end_root, then
    `hold_frames` keys of P_Crouch at end_root."""
    crouch = T.boundary_key('P_Crouch')
    last = keys[-1]
    start_root = last[T.ROOT].translation
    tail = []
    for i in range(1, frames + 1):
        w = smooth(i / float(frames))
        key = {}
        for bone, value in last.items():
            if bone == T.ROOT or bone not in crouch:
                key[bone] = value
            else:
                key[bone] = T._blend(value, crouch[bone], w)
        key = set_root(key, start_root + (end_root - start_root) * w)
        tail.append(key)
    end_key = set_root(dict(crouch), end_root)
    end_key[T.ROOT] = T._make(end_root, last[T.ROOT].rotation, last[T.ROOT].scale3d)
    tail[-1] = end_key
    for _ in range(hold_frames):
        tail.append(dict(end_key))
    return keys + tail


def head_hold(keys, frames):
    return [dict(keys[0]) for _ in range(frames)] + keys


def climb_clip(p):
    """Climb sources (LedgeClimb, Mantle): window, rate, root scaling, tail into P_Crouch."""
    anim = T.load(p['source'])
    keys = T.sample(anim, p['t0'], p['t1'], p['rate'])
    keys = scale_root_axes(keys, 1.0, p['y_scale'], p['z_scale'])
    last = keys[-1][T.ROOT].translation
    first = keys[0][T.ROOT].translation
    src_t0 = T.local_key(anim, p['t0'], [T.ROOT])[T.ROOT].translation
    src_end = T.local_key(anim, anim.get_play_length(), [T.ROOT])[T.ROOT].translation
    # Up: the ledge top is the source's final root height (z_scale applied to the travel from the first key).
    top_z = first.z + (src_end.z - src_t0.z) * p['z_scale']
    if p.get('end_y') is not None:
        # end_y is given in source coordinates (where the ledge edge is in the source).
        end_y = first.y + (p['end_y'] - src_t0.y) * p['y_scale']
    else:
        end_y = last.y + p['tail_dy']
    keys = crouch_tail(keys, p['tail'], p['hold'], vec(last.x, end_y, top_z))
    keys = head_hold(keys, p.get('head_hold', 0))
    return T.rebase_root(keys, 'end')


SPINE = ['spine_01', 'spine_02', 'spine_03']
HEAD_CHAIN = ['root', 'pelvis', 'spine_01', 'spine_02', 'spine_03', 'neck_01', 'head']
DUCK_AXIS = []


def chain_point(key, chain):
    cs = key[chain[0]]
    for bone in chain[1:]:
        cs = key[bone] * cs
    return cs.translation


def rotate_local(key, bone, axis, degrees):
    out = dict(key)
    t = key[bone]
    delta = unreal.Quat()
    delta.set_from_euler(unreal.Vector(*[degrees if a == axis else 0.0 for a in range(3)]))
    out[bone] = T._make(t.translation, t.rotation * delta, t.scale3d)
    return out


def find_duck_axis(key):
    """The spine-local axis (and sign) that bends him forward: the head moves in the Y-Z plane (no sideways part,
    which would be a twist), forward (+Y) and down. Returns (score, axis, sign, candidates)."""
    base = chain_point(key, HEAD_CHAIN)
    candidates = []
    for axis in range(3):
        for sign in (1.0, -1.0):
            test = key
            for bone in SPINE:
                test = rotate_local(test, bone, axis, sign * 10.0)
            moved = chain_point(test, HEAD_CHAIN) - base
            size = max(moved.length(), 0.01)
            score = (moved.y - moved.z - 3.0 * abs(moved.x)) / size
            candidates.append((round(score, 2), axis, sign, [round(moved.x, 1), round(moved.y, 1), round(moved.z, 1)]))
    best = max(candidates)
    return (best[0], best[1], best[2], candidates)


def duck(key, degrees):
    if abs(degrees) < 0.01:
        return key
    if not DUCK_AXIS:
        DUCK_AXIS.append(find_duck_axis(key))
    _, axis, sign, _ = DUCK_AXIS[0]
    for bone in SPINE:
        key = rotate_local(key, bone, axis, sign * degrees / len(SPINE))
    # Keep looking ahead a little: counter part of the bend on the neck.
    return rotate_local(key, 'neck_01', axis, -sign * degrees * 0.35)


def turret_rear_clip(p):
    """One crouch-walk step with the root following the planted right foot, ducked upper body easing up."""
    walk = T.load(CROUCH_WALK)
    walk_keys = T.sample(walk, p['t0'], p['t1'], p['rate'])
    count = len(walk_keys) - 1
    times = [p['t0'] + (p['t1'] - p['t0']) * i / count for i in range(count + 1)]
    foot_y = [unreal.AnimPoseExtensions.get_bone_pose(T.pose_at(walk, t), 'foot_r', T.COMPONENT).translation.y
              for t in times]
    crouch = T.boundary_key('P_Crouch')
    lean = T.local_key(T.load(p['lean_source']), p['lean_time'])
    keys = []
    for i, key in enumerate(walk_keys):
        # Ducked (lean pose blended over P_Crouch) at the start, P_Crouch upper body by the end of the step.
        lean_w = p['lean_weight'] * (1.0 - smooth(i / float(count)))
        out = {}
        for bone, value in key.items():
            if bone.startswith(LOWER) or bone not in crouch:
                out[bone] = value
            else:
                upper = T._blend(crouch[bone], lean[bone], lean_w) if bone in lean else crouch[bone]
                out[bone] = upper
        out = set_root(out, vec(0.0, foot_y[0] - foot_y[i], 0.0))
        # Duck under the door top: extra forward bend on the spine, easing out over the step.
        out = duck(out, p.get('duck_deg', 0.0) * (1.0 - smooth(min(1.0, i / float(count) / p.get('duck_until', 1.0)))))
        # Lower the whole body while still inside the turret (feet under the sill are hidden), up by the front plant.
        drop = p.get('pelvis_drop', 0.0) * (1.0 - smooth(min(1.0, i / float(count) / p.get('drop_until', 0.5))))
        pelvis = out['pelvis']
        out['pelvis'] = T._make(pelvis.translation - vec(0.0, 0.0, drop), pelvis.rotation, pelvis.scale3d)
        keys.append(out)
    # Tail: keep the left (front) foot planted: crouch's front foot is 41.8 cm ahead of its root.
    front_foot = unreal.AnimPoseExtensions.get_bone_pose(T.pose_at(walk, p['t1']), 'foot_l', T.COMPONENT).translation.y
    last = keys[-1][T.ROOT].translation
    end_root = vec(0.0, last.y + front_foot - 41.8, 0.0)
    keys = crouch_tail(keys, p['tail'], p['hold'], end_root)
    keys = head_hold(keys, p.get('head_hold', 0))
    return T.rebase_root(keys, 'end')


def bake_ik(name):
    """ik bones onto their FK bones (some mesh bits are skinned to them); saves the clip again."""
    anim = T.load(name)
    ctrl = anim.get_editor_property('controller')
    frames = unreal.AnimationLibrary.get_num_frames(anim)
    length = anim.get_play_length()
    tracks = {b: ([], [], []) for b in ['ik_foot_root', 'ik_hand_root'] + [b for b, _, _ in IK]}
    for k in range(frames + 1):
        pose = T.pose_at(anim, min(k * length / frames, length))
        root = unreal.AnimPoseExtensions.get_bone_pose(pose, 'root', T.COMPONENT)
        world = {}
        for r in ['ik_foot_root', 'ik_hand_root']:
            tracks[r][0].append(vec(0, 0, 0))
            tracks[r][1].append(unreal.Quat(0, 0, 0, 1))
            tracks[r][2].append(vec(1, 1, 1))
        for ik, fk, parent in IK:
            world[ik] = unreal.AnimPoseExtensions.get_bone_pose(pose, fk, T.COMPONENT)
            parent_cs = root if parent.endswith('_root') else world[parent]
            local = unreal.MathLibrary.make_relative_transform(world[ik], parent_cs)
            tracks[ik][0].append(local.translation)
            tracks[ik][1].append(local.rotation)
            tracks[ik][2].append(vec(1, 1, 1))
    ctrl.open_bracket(unreal.Text('Bake ik bones'), False)
    ok = all(ctrl.set_bone_track_keys(ik, *tracks[ik], False) for ik in tracks)
    ctrl.close_bracket(False)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(anim, only_if_is_dirty=False)
    return {'ik_ok': ok, 'saved': saved}


def table(name, step=1):
    anim = T.load(name)
    length = anim.get_play_length()
    frames = int(round(length * T.FPS))
    rows = []
    for f in range(0, frames + 1, step):
        t = min(f / T.FPS, length)
        pose = T.pose_at(anim, t)
        row = {'f': f}
        for b in TABLE_BONES:
            v = unreal.AnimPoseExtensions.get_bone_pose(pose, b, T.COMPONENT).translation
            row[b] = [round(v.x, 1), round(v.y, 1), round(v.z, 1)]
        rows.append(row)
    return rows


result = {'params': PARAMS, 'clips': {}}
ONLY = [c for c in os.environ.get('ROOF_ONLY', '').split(',') if c]
if os.path.exists(OUT_DIR + 'author_roof.json') and ONLY:
    result['clips'] = json.load(open(OUT_DIR + 'author_roof.json')).get('clips', {})
for kind, p in PARAMS.items():
    if ONLY and kind not in ONLY:
        continue
    name = 'AN_CrewEscape_Emerge_' + kind
    keys = turret_rear_clip(p) if kind == 'TurretRear' else climb_clip(p)
    info = T.write_clip(name, keys)
    info.update(bake_ik(name))
    info['seams'] = T.seam_report([(name, 'end', 'P_Crouch')])
    info['seam_to_jumpoff'] = T.seam_error(name, -1, 'AN_CrewEscape_JumpOff', 0.0)
    info['root_track'] = T.root_track(name, 10)
    info['table'] = table(name)
    result['clips'][kind] = info
    print('[ROOF]', kind, info['saved'], info['frames'], info['length'], info['seams'], DUCK_AXIS)
with open(OUT_DIR + 'author_roof.json', 'w') as handle:
    json.dump(result, handle, indent=0, default=str)
print('[ROOF] done')
