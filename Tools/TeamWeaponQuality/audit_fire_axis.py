"""Per team weapon: barrel length (B_Gun to muzzle, component space, deployed pose), the recoil translation of the
moving gun bone in component space and its alignment with the barrel. Also the actor's mesh scale from the gun BP.
Writes Saved/TWFireLegs/axis.json."""
import json
import math

import unreal as u

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/TWFireLegs'
AUD = json.load(open(ROOT + '/audit.json'))
CUR = {c['abp']: c for c in json.load(open(ROOT + '/curves.json'))}
TW = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/'
ALL = u.EditorAssetLibrary.list_assets(TW, recursive=True)
APE = u.AnimPoseExtensions
WORLD = u.AnimPoseSpaces.WORLD
OPTS = u.AnimPoseEvaluationOptions()


def vec(v):
    return [round(v.x, 2), round(v.y, 2), round(v.z, 2)]


out = []
for r in AUD:
    c = CUR.get(r['abp'])
    if not c:
        continue
    abp = next(p.split('.')[0] for p in ALL if p.split('/')[-1].split('.')[0] == r['abp'])
    cdo = u.get_default_object(u.EditorAssetLibrary.load_blueprint_class(abp))
    dep = cdo.get_editor_property('sequences').get_editor_property('deployed_sequence')
    seq = u.load_asset(r['fire_montage']['anims'][0]['path'])
    pd = APE.get_anim_pose_at_time(dep, 0.0, OPTS)
    bones = [str(b) for b in APE.get_bone_names(pd)]
    socks = [str(s) for s in APE.get_socket_names(pd)]
    gun = 'B_Gun' if 'B_Gun' in bones else ('Cannon_Fire' if 'Cannon_Fire' in bones else None)
    row = dict(abp=r['abp'], gun_bone=gun, sockets=socks)
    if gun:
        g = APE.get_bone_pose(pd, gun, WORLD).translation
        tips = []
        for s in socks:
            try:
                tips.append((s, APE.get_socket_pose(pd, s, WORLD).translation))
            except Exception:  # noqa: BLE001
                pass
        for b in bones:
            if 'uzzle' in b or 'Fire' in b:
                tips.append((b, APE.get_bone_pose(pd, b, WORLD).translation))
        if tips:
            name, tip = max(tips, key=lambda t: (t[1] - g).length())
            axis = tip - g
            row['muzzle'] = name
            row['barrel_len'] = round(axis.length(), 1)
            row['barrel_dir'] = vec(axis.normal())
            # recoil in component space at the curve's peak frame
            ser = c['moving'].get(gun)
            if ser:
                v = [s[0] + 2 * s[1] for s in ser]
                pk = max(range(len(v)), key=lambda i: v[i])
                t = seq.get_play_length() * pk / (len(ser) - 1)
                p0 = APE.get_anim_pose_at_time(seq, 0.0, OPTS)
                pp = APE.get_anim_pose_at_time(seq, t, OPTS)
                d = APE.get_bone_pose(pp, gun, WORLD).translation - APE.get_bone_pose(p0, gun, WORLD).translation
                row['recoil_cs'] = vec(d)
                row['recoil_len'] = round(d.length(), 2)
                row['align'] = round(-(d.normal().dot(axis.normal())), 3) if d.length() > 0.01 else None
                row['recoil_over_barrel'] = round(d.length() / max(axis.length(), 1e-3), 3)
    out.append(row)
    u.log_warning('TWFL axis ' + json.dumps(row))
open(ROOT + '/axis.json', 'w').write(json.dumps(out, indent=1))
u.log_warning('TWFL done axis %d' % len(out))
u.SystemLibrary.quit_editor()
