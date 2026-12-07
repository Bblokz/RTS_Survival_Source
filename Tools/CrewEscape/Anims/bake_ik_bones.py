"""Headless step 3: make the UE4-style ik_* bones of the RT_ clips follow the FK bones (the convention of the
InfantryMaster clips that key them, e.g. Canim_JumpLand): ik_foot_l/r = foot_l/r, ik_hand_gun = hand_r,
ik_hand_l = hand_l, ik_hand_r = hand_r. ik_foot_root / ik_hand_root are reset to the root (identity).
The retargeter leaves them at their reference pose (nothing maps them), which left bits of mesh skinned to them
floating at standing height. Re-runnable. Optional env CE_CLIPS = comma separated source names, as batch_retarget.py.

  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -unattended -nopause -nosplash
      -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate
"""
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_anim_common as C  # noqa: E402

ONLY = [c.strip() for c in os.environ.get('CE_CLIPS', '').split(',') if c.strip()]
CONTENT = 'D:/UE5Projects/RTS_Survival/Content/'
# ik bone -> (FK bone it copies, the ik bone's parent whose transform it is expressed in)
IK = [('ik_foot_l', 'foot_l', 'ik_foot_root'), ('ik_foot_r', 'foot_r', 'ik_foot_root'),
      ('ik_hand_gun', 'hand_r', 'ik_hand_root'), ('ik_hand_l', 'hand_l', 'ik_hand_gun'),
      ('ik_hand_r', 'hand_r', 'ik_hand_gun')]
R = {'log': [], 'clips': {}}
S = unreal.AnimPoseSpaces.WORLD


def cs(pose, bone):
    return unreal.AnimPoseExtensions.get_bone_pose(pose, bone, S)


def bake(anim):
    """Key the ik bones of one RT_ sequence onto its FK bones (no save). Returns stats incl. the max ik-FK error."""
    ctrl = anim.get_editor_property('controller')
    frames = unreal.AnimationLibrary.get_num_frames(anim)
    keys = frames + 1
    fps = frames / anim.get_play_length()
    tracks = {b: ([], [], []) for b in ['ik_foot_root', 'ik_hand_root'] + [b for b, _, _ in IK]}
    for k in range(keys):
        pose = C.pose_at(anim, min(k / fps, anim.get_play_length()))
        root = cs(pose, 'root')
        world = {}
        # The root motion op also moved the ik roots by the root motion (they are root children outside every
        # chain), so their local tracks carried it twice. Put them back on the root.
        for r in ['ik_foot_root', 'ik_hand_root']:
            tracks[r][0].append(unreal.Vector(0, 0, 0))
            tracks[r][1].append(unreal.Quat(0, 0, 0, 1))
            tracks[r][2].append(unreal.Vector(1, 1, 1))
        for ik, fk, parent in IK:
            world[ik] = cs(pose, fk)
            parent_cs = root if parent.endswith('_root') else world[parent]
            local = unreal.MathLibrary.make_relative_transform(world[ik], parent_cs)
            tracks[ik][0].append(local.translation)
            tracks[ik][1].append(local.rotation)
            tracks[ik][2].append(unreal.Vector(1, 1, 1))
    ctrl.open_bracket(unreal.Text('Bake ik bones'), False)
    ok = {}
    for ik, (pos, rot, scl) in tracks.items():
        ok[ik] = ctrl.set_bone_track_keys(ik, pos, rot, scl, False)
    ctrl.close_bracket(False)
    # Verify on keys: ik bones now sit on their FK bones (between keys the two interpolate differently).
    err = 0.0
    for t in [0.0, (keys // 2) / fps, anim.get_play_length()]:
        pose = C.pose_at(anim, t)
        for ik, fk, _ in IK:
            err = max(err, (cs(pose, ik).translation - cs(pose, fk).translation).length())
    return {'keys': keys, 'fps': round(fps, 3), 'set_ok': all(ok.values()), 'max_ik_fk_error_cm': round(err, 3)}


if __name__ == '__main__' or 'bake_ik_bones.py' in unreal.SystemLibrary.get_command_line():
    for info in C.PACKS.values():
        for clip in info['clips']:
            if ONLY and C.asset_name(clip) not in ONLY:
                continue
            path = C.rt_path(clip)
            anim = unreal.load_asset(path)
            if anim is None:
                R['clips'][clip] = 'missing'
                continue
            res = bake(anim)
            res['saved'] = unreal.EditorAssetLibrary.save_loaded_asset(anim, only_if_is_dirty=False)
            res['mtime'] = os.path.getmtime(CONTENT + path[len('/Game/'):] + '.uasset')
            R['clips'][clip] = res
    C.dump('bake_ik_bones.json', R)
    print('CE_BAKE_IK_DONE')
