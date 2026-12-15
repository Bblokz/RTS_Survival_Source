"""Static audit: do team weapon fire montages put the legs/trails into the packed pose?

Run in a throwaway editor (see run_audit_fire_legs.sh). For every team weapon AnimBP (parent UTeamWeaponAnimationInstance):
- the "deploy bones": bones whose local transform differs between Sequences.PackedSequence and DeployedSequence;
- for FireMontage / BurstFireMontage: slots, additive type, and per sampled time how far each deploy bone is from the
  deployed pose vs the packed pose. A fire montage that is not additive and leaves deploy bones at (or near) packed
  makes the legs snap to packed while firing.
Writes Saved/TWFireLegs/audit.json and logs TWFL lines.
"""
import json
import os

import unreal as u

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/TWFireLegs'
os.makedirs(ROOT, exist_ok=True)
ABPS = [
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Flak37mm/AnimBp_TW_Flak37MM',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Flak88Wheels/AnimBp_TWFlak88',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LefhHowitzer/AnimBp_TW_Lefh',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LFH18/AnimBp_Sfh18',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Morser210MM/AnimBp_Morser',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak38_50mm/AnimBp_TW_Pak',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Pak40_75MM/AnimBp_TWPak40',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/120Mortar/AnimBp_120RusMortar',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/53K_45MM/AnimBp_TW_53K',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/AnimBp_TW_B4',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/Bofors40MM/AnimBp_TW_Bofors',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/BS3_100MM/AnimBp_TW_BS3',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/MaximMG/AnimBp_Maxim',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/ML20_152MM/AnimBp_TW_ML20',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/SovietHowitzer/Mesh/SK_TW_SovietHowitzer_Skeleton_AnimBlueprint',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/Zis_76MM/SK_TW_Zis3_Skeleton_AnimBlueprint',
    '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/WheeledMortar/AnimBp_GerMortar',
]
APE = u.AnimPoseExtensions
LOCAL = u.AnimPoseSpaces.LOCAL


def pose(seq, t):
    opts = u.AnimPoseEvaluationOptions()
    return APE.get_anim_pose_at_time(seq, t, opts)


def bone_tf(p, bone):
    return APE.get_bone_pose(p, bone, LOCAL)


def tf_dist(a, b):
    """cm + 2 cm per degree, so a 10 deg leg swing counts like 20 cm"""
    d = (a.translation - b.translation).length()
    qa, qb = a.rotation, b.rotation
    dot = abs(qa.x * qb.x + qa.y * qb.y + qa.z * qb.z + qa.w * qb.w)
    ang = 2.0 * __import__('math').degrees(__import__('math').acos(min(1.0, dot)))
    return d + 2.0 * ang, d, ang


def montage_info(m):
    info = dict(name=m.get_name(), length=round(m.get_play_length(), 3),
                slots=[str(x) for x in u.AnimationLibrary.get_montage_slot_names(m)], anims=[])
    a = m.get_first_anim_reference()
    if a:
        info['anims'].append(dict(path=a.get_path_name().split('.')[0],
                                  additive=str(u.AnimationLibrary.get_additive_animation_type(a)),
                                  start=0.0, end=a.get_play_length()))
    return info


def audit(path):
    bp = u.load_asset(path)
    cls = u.EditorAssetLibrary.load_blueprint_class(path)
    cdo = u.get_default_object(cls)
    seqs = cdo.get_editor_property('sequences')
    gun = cdo.get_editor_property('gun_montages')
    dep = cdo.get_editor_property('deploy_and_mvt_montages')
    packed, deployed = seqs.get_editor_property('packed_sequence'), seqs.get_editor_property('deployed_sequence')
    row = dict(abp=path.split('/')[-1], packed=packed.get_name() if packed else None,
               deployed=deployed.get_name() if deployed else None,
               deploy_to_packed=dep.get_editor_property('deploy_to_packed').get_name()
               if dep.get_editor_property('deploy_to_packed') else None)
    if not (packed and deployed):
        row['error'] = 'missing base sequence'
        return row
    pp, pd = pose(packed, 0.0), pose(deployed, 0.0)
    bones = [str(b) for b in APE.get_bone_names(pd)]
    pr = None
    for getter in (lambda: deployed.get_skeleton().get_preview_mesh(), lambda: bp.get_preview_mesh(),
                   lambda: deployed.get_preview_skeletal_mesh() if hasattr(deployed, 'get_preview_skeletal_mesh') else None):
        try:
            mesh = getter()
        except Exception:  # noqa: BLE001
            mesh = None
        if mesh:
            pr = APE.get_reference_pose(mesh)
            row['mesh'] = mesh.get_name()
            break
    deploy_bones = []
    for b in bones:
        score, d, ang = tf_dist(bone_tf(pp, b), bone_tf(pd, b))
        if score > 4.0:
            deploy_bones.append((b, round(score, 1)))
    row['deploy_bones'] = deploy_bones
    if pr is not None:
        near = []
        for b, _ in deploy_bones:
            try:
                tr = bone_tf(pr, b)
            except Exception:  # noqa: BLE001
                continue
            near.append((b, round(tf_dist(tr, bone_tf(pd, b))[0], 1), round(tf_dist(tr, bone_tf(pp, b))[0], 1)))
        row['ref_pose_to_dep_to_pack'] = near
    for key in ('fire_montage', 'burst_fire_montage'):
        m = gun.get_editor_property(key)
        if not m:
            row[key] = None
            continue
        mi = montage_info(m)
        worst = []
        for an in mi['anims']:
            seq = u.load_asset(an['path'])
            if not isinstance(seq, u.AnimSequence):
                continue
            n = 8
            for k in range(n + 1):
                t = an['start'] + (an['end'] - an['start']) * k / n
                pf = pose(seq, t)
                for b, _ in deploy_bones:
                    tb = bone_tf(pf, b)
                    to_dep = tf_dist(tb, bone_tf(pd, b))[0]
                    to_pack = tf_dist(tb, bone_tf(pp, b))[0]
                    worst.append((round(to_dep, 1), round(to_pack, 1), b, round(t, 2), an['path'].split('/')[-1]))
        worst.sort(reverse=True)
        mi['worst_off_deployed'] = worst[:6]
        mi['n_bones_nearer_packed'] = len({w[2] for w in worst if w[1] < w[0] and w[0] > 4.0})
        row[key] = mi
    return row


out = []
for p in ABPS:
    try:
        r = audit(p)
    except Exception as ex:  # noqa: BLE001
        r = dict(abp=p.split('/')[-1], error=repr(ex))
    out.append(r)
    u.log_warning('TWFL ' + json.dumps(r)[:1500])
open(ROOT + '/audit.json', 'w').write(json.dumps(out, indent=1))
u.log_warning('TWFL done %d' % len(out))
u.SystemLibrary.quit_editor()
