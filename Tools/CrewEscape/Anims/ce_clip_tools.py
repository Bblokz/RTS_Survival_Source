"""Shared clip-authoring toolkit for the AN_CrewEscape_* clips (runs inside UnrealEditor python). FROZEN: the clip
agents call these functions and never edit this file; ask the lead for changes.

Contract (Source/Docs/Units/Vehicles/VehicleCrewEscape.md, "Animation clips"):
- Skeleton InfantryMaster_Skeleton; forward = +Y in mesh space; up = +Z; 30 fps; root motion on the root bone.
- Boundary poses are exact frames of retargeted clips (BOUNDARY): a clip that starts or ends in one must match it
  (seam error under SEAM_TOLERANCE_CM; blend_to_pose gets it to ~0).
- Emerge clips are placed by C++ with the clip ORIGIN at the hatch socket:
    roof emerges (TurretTop, TurretRear, HullTop, OpenTop): the LAST key's root is at the origin (on the roof, at the
        rim, ready to jump); earlier keys are below it (inside the vehicle) -> rebase_root(keys, 'end').
    Side, Door, Crawl: the FIRST key's root is at the origin (in the opening, on the ground for Crawl)
        -> rebase_root(keys, 'start').
  Every other clip: C++ only uses its root motion relative to its first key.
- In-place clips (JumpOff, FallLoop): the root does not move (C++ flies the arc) -> flatten_root(keys).

A clip is a list of keys; a key is {bone name: unreal.Transform in LOCAL (parent) space}. Build keys with sample(),
edit them with the helpers, write them with write_clip(), check with seam_report() / floor_report().
"""
import os

import unreal

SKELETON = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Skeletons/InfantryMaster_Skeleton'
CLIP_DIR = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/CrewEscape'
SOURCE_DIR = CLIP_DIR + '/Source'
CONTENT = 'D:/UE5Projects/RTS_Survival/Content/'
FPS = 30
SEAM_TOLERANCE_CM = 1.5
ROOT = 'root'
# Boundary pose -> (RT_ source clip, time in seconds). P_Prone is also the start/end of the crawl cycle.
BOUNDARY = {
    'P_Crouch': ('RT_anim_Crouch_Idle', 0.0),
    'P_Air': ('RT_MM_Fall_Loop', 0.0),
    'P_Prone': ('RT_anim_Prone_Fwd_Loop_R', 0.0),
}
LOCAL = unreal.AnimPoseSpaces.LOCAL
COMPONENT = unreal.AnimPoseSpaces.WORLD


def _eval_options():
    opts = unreal.AnimPoseEvaluationOptions()
    opts.set_editor_property('evaluation_type', unreal.AnimDataEvalType.RAW)
    opts.set_editor_property('should_retarget', False)
    return opts


def load(name_or_path):
    """Loads a clip by full path or by bare name (looked up in CLIP_DIR, then SOURCE_DIR)."""
    if name_or_path.startswith('/Game/'):
        return unreal.load_asset(name_or_path)
    for folder in (CLIP_DIR, SOURCE_DIR):
        path = f'{folder}/{name_or_path}'
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            return unreal.load_asset(path)
    raise RuntimeError('no clip ' + name_or_path)


def pose_at(anim, t):
    return unreal.AnimPoseExtensions.get_anim_pose_at_time(anim, min(max(t, 0.0), anim.get_play_length()),
                                                           _eval_options())


def bone_names(anim):
    return [str(n) for n in unreal.AnimPoseExtensions.get_bone_names(pose_at(anim, 0.0))]


def local_key(anim, t, bones=None):
    pose = pose_at(anim, t)
    bones = bones or [str(n) for n in unreal.AnimPoseExtensions.get_bone_names(pose)]
    return {b: unreal.AnimPoseExtensions.get_bone_pose(pose, b, LOCAL) for b in bones}


def sample(anim, t0=0.0, t1=None, rate=1.0):
    """Keys at FPS from source time t0 to t1 (default: end), played at `rate` (2 = twice as fast). Both ends included."""
    t1 = anim.get_play_length() if t1 is None else t1
    bones = bone_names(anim)
    count = max(1, int(round(abs(t1 - t0) / rate * FPS)))
    return [local_key(anim, t0 + (t1 - t0) * i / count, bones) for i in range(count + 1)]


def boundary_key(name):
    clip, t = BOUNDARY[name]
    anim = load(clip)
    return local_key(anim, t)


def hold(key, seconds):
    """A still: the same key for `seconds` (at least two keys)."""
    return [dict(key) for _ in range(max(2, int(round(seconds * FPS)) + 1))]


def concat(*segments):
    """Joins segments end to start: each next segment's root track is moved so it starts where the previous ended
    (translation only), and its first key is dropped (it is the previous segment's last key)."""
    out = [dict(k) for k in segments[0]]
    for segment in segments[1:]:
        end = out[-1][ROOT].translation
        start = segment[0][ROOT].translation
        delta = end - start
        for key in segment[1:]:
            moved = dict(key)
            root = key[ROOT]
            moved[ROOT] = _make(root.translation + delta, root.rotation, root.scale3d)
            out.append(moved)
    return out


def _make(translation, rotation, scale):
    """A transform with an exact quaternion (no rotator round trip)."""
    out = unreal.Transform()
    out.translation = translation
    out.rotation = rotation
    out.scale3d = scale
    return out


def _smooth(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3.0 - 2.0 * x)


def _blend(a, b, w):
    """Local transform blend: lerp translation and scale, slerp rotation."""
    qa, qb = a.rotation, b.rotation
    # Shortest way round, then normalised lerp (close enough to slerp for the small blends used here).
    sign = 1.0 if qa.x * qb.x + qa.y * qb.y + qa.z * qb.z + qa.w * qb.w >= 0.0 else -1.0
    x, y, z, q_w = (qa.x + (sign * qb.x - qa.x) * w, qa.y + (sign * qb.y - qa.y) * w,
                    qa.z + (sign * qb.z - qa.z) * w, qa.w + (sign * qb.w - qa.w) * w)
    norm = (x * x + y * y + z * z + q_w * q_w) ** 0.5 or 1.0
    rotation = unreal.Quat(x / norm, y / norm, z / norm, q_w / norm)
    translation = a.translation + (b.translation - a.translation) * w
    scale = a.scale3d + (b.scale3d - a.scale3d) * w
    return _make(translation, rotation, scale)


def blend_to_pose(keys, pose, frames, at='tail', include_root=False):
    """Blends the first ('head') or last ('tail') `frames` keys towards a pose (a key, e.g. boundary_key('P_Air')), so
    the clip starts or ends exactly in it. The root is left alone unless include_root."""
    frames = min(frames, len(keys) - 1)
    out = [dict(k) for k in keys]
    for i in range(frames + 1):
        index = i if at == 'head' else len(keys) - 1 - i
        weight = _smooth(1.0 - i / float(frames)) if frames > 0 else 1.0
        for bone, target in pose.items():
            if bone == ROOT and not include_root or bone not in out[index]:
                continue
            out[index][bone] = _blend(out[index][bone], target, weight)
    return out


def crossfade(keys_a, keys_b, frames):
    """Joins two segments, blending the last `frames` keys of A into B's first pose (root continuity as concat)."""
    return concat(blend_to_pose(keys_a, keys_b[0], frames, 'tail'), keys_b)


def rebase_root(keys, at='start'):
    """Moves the whole root track so the first ('start') or last ('end') key's root is at the origin."""
    origin = keys[0 if at == 'start' else -1][ROOT].translation
    out = []
    for key in keys:
        moved = dict(key)
        root = key[ROOT]
        moved[ROOT] = _make(root.translation - origin, root.rotation, root.scale3d)
        out.append(moved)
    return out


def flatten_root(keys):
    """In-place clip: every key gets the first key's root."""
    return [dict(k, **{ROOT: keys[0][ROOT]}) for k in keys]


def scale_root(keys, xy=1.0, z=1.0):
    """Scales the root motion (relative to the first key) horizontally and vertically."""
    origin = keys[0][ROOT].translation
    out = []
    for key in keys:
        moved = dict(key)
        root = key[ROOT]
        d = root.translation - origin
        moved[ROOT] = _make(origin + unreal.Vector(d.x * xy, d.y * xy, d.z * z), root.rotation, root.scale3d)
        out.append(moved)
    return out


def offset_bone(keys, bone, translation):
    """Adds a local translation to one bone on every key (e.g. lift the pelvis to fix a prone sink)."""
    out = []
    for key in keys:
        moved = dict(key)
        t = key[bone]
        moved[bone] = _make(t.translation + translation, t.rotation, t.scale3d)
        out.append(moved)
    return out


def _disk_path(path):
    return CONTENT + path[len('/Game/'):] + '.uasset'


def write_clip(name, keys, template='RT_anim_Prone_Fwd_Loop_R'):
    """Writes keys as CLIP_DIR/<name> (replacing it), with root motion on, root lock RefPose, 30 fps, no notifies.
    The template (an RT_ clip) gives the skeleton and settings. Returns {'saved', 'frames', 'length'}."""
    path = f'{CLIP_DIR}/{name}'
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    if not unreal.EditorAssetLibrary.duplicate_asset(load(template).get_path_name().split('.')[0], path):
        raise RuntimeError('duplicate failed ' + path)
    anim = unreal.load_asset(path)
    ctrl = anim.get_editor_property('controller')
    frames = len(keys) - 1
    bones = list(keys[0].keys())
    ctrl.open_bracket(unreal.Text('Write crew escape clip'), False)
    ctrl.set_frame_rate(unreal.FrameRate(FPS, 1), False)
    ctrl.set_number_of_frames(unreal.FrameNumber(frames), False)
    ctrl.remove_all_bone_tracks(False)
    for bone in bones:
        ctrl.add_bone_curve(bone, False)
        ctrl.set_bone_track_keys(bone, [k[bone].translation for k in keys], [k[bone].rotation for k in keys],
                                 [k[bone].scale3d for k in keys], False)
    ctrl.close_bracket(False)
    anim.set_editor_property('enable_root_motion', True)
    anim.set_editor_property('root_motion_root_lock', unreal.RootMotionRootLock.REF_POSE)
    anim.set_editor_property('force_root_lock', False)
    before = os.path.getmtime(_disk_path(path)) if os.path.exists(_disk_path(path)) else 0.0
    unreal.EditorAssetLibrary.save_loaded_asset(anim, only_if_is_dirty=False)
    saved = os.path.exists(_disk_path(path)) and os.path.getmtime(_disk_path(path)) > before
    return {'saved': saved, 'frames': frames, 'length': round(anim.get_play_length(), 3)}


def _relative_positions(pose):
    """Bone positions relative to the root (root translation and rotation removed), component space."""
    names = [str(n) for n in unreal.AnimPoseExtensions.get_bone_names(pose)]
    root = unreal.AnimPoseExtensions.get_bone_pose(pose, ROOT, COMPONENT)
    out = {}
    for name in names:
        world = unreal.AnimPoseExtensions.get_bone_pose(pose, name, COMPONENT)
        out[name] = unreal.MathLibrary.make_relative_transform(world, root).translation
    return out


def seam_error(clip_a, t_a, clip_b, t_b):
    """Largest bone position difference (cm, root removed) between clip A at t_a and clip B at t_b. t = -1: end."""
    a, b = load(clip_a), load(clip_b)
    pa = _relative_positions(pose_at(a, a.get_play_length() if t_a < 0 else t_a))
    pb = _relative_positions(pose_at(b, b.get_play_length() if t_b < 0 else t_b))
    worst, worst_bone = 0.0, ''
    for bone, position in pa.items():
        if bone in pb and not bone.startswith('ik_'):
            d = (position - pb[bone]).length()
            if d > worst:
                worst, worst_bone = d, bone
    return round(worst, 2), worst_bone


def boundary_error(clip, at, boundary):
    """Seam error between a clip's start (at='start') or end (at='end') and a boundary pose."""
    source, t = BOUNDARY[boundary]
    return seam_error(clip, 0.0 if at == 'start' else -1, source, t)


def seam_report(chains):
    """chains: list of (clip, 'start'|'end', boundary). Returns rows (clip, at, boundary, error cm, bone, ok)."""
    rows = []
    for clip, at, boundary in chains:
        error, bone = boundary_error(clip, at, boundary)
        rows.append((clip, at, boundary, error, bone, error <= SEAM_TOLERANCE_CM))
    return rows


def root_track(clip, samples=10):
    """Root translation (cm) at evenly spaced times: shows where an emerge clip sits relative to its origin."""
    anim = load(clip)
    length = anim.get_play_length()
    out = []
    for i in range(samples + 1):
        root = unreal.AnimPoseExtensions.get_bone_pose(pose_at(anim, length * i / samples), ROOT, LOCAL)
        v = root.translation
        out.append((round(length * i / samples, 2), round(v.x, 1), round(v.y, 1), round(v.z, 1)))
    return out


def floor_report(clip, samples=20, ground_from='end'):
    """Lowest bone height (cm) above the root, per sample, for clips that end (or start) on the ground. Negative
    numbers are limbs through the floor; the prone source pose itself sits ~2-7 cm low (retarget report)."""
    anim = load(clip)
    length = anim.get_play_length()
    worst = (1e9, '', 0.0)
    for i in range(samples + 1):
        t = length * i / samples
        pose = pose_at(anim, t)
        positions = _relative_positions(pose)
        for bone, position in positions.items():
            if bone.startswith('ik_') or bone == ROOT:
                continue
            if position.z < worst[0]:
                worst = (round(position.z, 2), bone, round(t, 2))
    return {'lowest_cm': worst[0], 'bone': worst[1], 'time': worst[2]}
