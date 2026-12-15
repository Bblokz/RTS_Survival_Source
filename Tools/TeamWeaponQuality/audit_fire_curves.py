"""Per team weapon fire sequence: keyed bone tracks and the motion of every moving bone over time (30 Hz), relative to
the deployed base pose (non-additive) or to identity (additive). Writes Saved/TWFireLegs/curves.json."""
import json
import math

import unreal as u

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/TWFireLegs'
AUD = json.load(open(ROOT + '/audit.json'))
APE = u.AnimPoseExtensions
LOCAL = u.AnimPoseSpaces.LOCAL
TW = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/'


def find(name):
    hits = u.AssetRegistryHelpers.get_asset_registry().get_assets_by_package_name  # noqa: F841
    res = u.EditorAssetLibrary.list_assets(TW, recursive=True)
    for p in res:
        if p.split('/')[-1].split('.')[0] == name:
            return u.load_asset(p.split('.')[0])
    return None


ALL = u.EditorAssetLibrary.list_assets(TW, recursive=True)


def load(name):
    for p in ALL:
        if p.split('/')[-1].split('.')[0] == name:
            return u.load_asset(p.split('.')[0])
    return None


def ang(qa, qb):
    dot = abs(qa.x * qb.x + qa.y * qb.y + qa.z * qb.z + qa.w * qb.w)
    return 2.0 * math.degrees(math.acos(min(1.0, dot)))


out = []
for r in AUD:
    fm = r.get('fire_montage')
    if not fm or not fm.get('anims') or not r.get('deployed'):
        continue
    seq = u.load_asset(fm['anims'][0]['path'])
    abp_path = next(p.split('.')[0] for p in ALL if p.split('/')[-1].split('.')[0] == r['abp'])
    cdo = u.get_default_object(u.EditorAssetLibrary.load_blueprint_class(abp_path))
    dep = cdo.get_editor_property('sequences').get_editor_property('deployed_sequence')
    additive = 'NONE' not in fm['anims'][0]['additive']
    tracks = [str(t) for t in u.AnimationLibrary.get_animation_track_names(seq)]
    opts = u.AnimPoseEvaluationOptions()
    pd = APE.get_anim_pose_at_time(dep, 0.0, opts)
    length = seq.get_play_length()
    n = max(2, int(length * 30) + 1)
    poses = [APE.get_anim_pose_at_time(seq, length * k / (n - 1), opts) for k in range(n)]
    bones = [str(b) for b in APE.get_bone_names(poses[0])]
    moving = {}
    off_dep = {}
    for b in bones:
        f0 = APE.get_bone_pose(poses[0], b, LOCAL)
        if not additive:
            bd = APE.get_bone_pose(pd, b, LOCAL)
            o = (f0.translation - bd.translation).length() + 2.0 * ang(f0.rotation, bd.rotation)
            if o > 1.0:
                off_dep[b] = round(o, 1)
        series = []
        for p in poses:
            t = APE.get_bone_pose(p, b, LOCAL)
            d = t.translation - f0.translation
            series.append((round(d.length(), 2), round(ang(t.rotation, f0.rotation), 2),
                           [round(d.x, 2), round(d.y, 2), round(d.z, 2)]))
        peak = max(s_[0] + s_[1] for s_ in series)
        if peak > 0.3:
            moving[b] = series
    out.append(dict(abp=r['abp'], seq=seq.get_name(), additive=additive, length=round(length, 3), frames=n,
                    rate=str(u.AnimationLibrary.get_frame_rate(seq)) if hasattr(u.AnimationLibrary, 'get_frame_rate') else '',
                    tracks=tracks, moving=moving, off_dep=off_dep))
    u.log_warning('TWFL curve %s %s tracks=%s moving=%s offdep=%s' % (r['abp'], seq.get_name(), len(tracks), list(moving), off_dep))
open(ROOT + '/curves.json', 'w').write(json.dumps(out, indent=0))
u.log_warning('TWFL done curves %d' % len(out))
u.SystemLibrary.quit_editor()
