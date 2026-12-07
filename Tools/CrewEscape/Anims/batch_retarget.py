"""Headless step 2: retarget the source clips (ce_anim_common.PACKS) with RTG_CE_Manny_To_Infantry into
CrewEscape/Source as RT_<name>, set root motion on them, save, and measure them against their sources.

The source packs are never written: each clip is first duplicated into CrewEscape/Source/_Staging, the batch
retarget runs on those copies (its outputs land next to its inputs), the RT_ results are moved to CrewEscape/Source
and the staging copies are deleted.

Optional: set the env var CE_CLIPS to a comma separated list of source asset names to only redo those clips.

The batch operation crashes in a -run=pythonscript commandlet (it syncs a content browser at the end), so run it
in a full editor:  bash run_full_editor.sh batch_retarget.py
"""
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_anim_common as C  # noqa: E402
import bake_ik_bones  # noqa: E402

EAL = unreal.EditorAssetLibrary
AR = unreal.AssetRegistryHelpers.get_asset_registry()
RTG = C.RET_PATH + '/RTG_CE_Manny_To_Infantry'
CONTENT = 'D:/UE5Projects/RTS_Survival/Content/'
ONLY = [c.strip() for c in os.environ.get('CE_CLIPS', '').split(',') if c.strip()]
R = {'log': [], 'clips': {}}


def log(msg):
    R['log'].append(str(msg))


def disk_file(package_path):
    return CONTENT + package_path[len('/Game/'):] + '.uasset'


FULL_EDITOR = '-run=pythonscript' not in unreal.SystemLibrary.get_command_line().lower()


def run():
    rtg = unreal.load_asset(RTG)
    target_mesh = unreal.load_asset(C.TARGET_MESH)

    if EAL.does_directory_exist(C.STAGE_PATH):
        EAL.delete_directory(C.STAGE_PATH)

    for pack, info in C.PACKS.items():
        clips = [c for c in info['clips'] if not ONLY or C.asset_name(c) in ONLY]
        if not clips:
            continue
        staged = []
        for clip in clips:
            name = C.asset_name(clip)
            for old in [C.STAGE_PATH + '/' + name, C.rt_path(clip)]:
                if EAL.does_asset_exist(old):
                    EAL.delete_asset(old)
            dup = EAL.duplicate_asset(clip, C.STAGE_PATH + '/' + name)
            if dup is None:
                log(f'stage FAILED {clip}')
                continue
            staged.append(AR.get_asset_by_object_path(C.STAGE_PATH + '/' + name + '.' + name))
        source_mesh = unreal.load_asset(info['mesh'])
        out = unreal.IKRetargetBatchOperation.duplicate_and_retarget(staged, source_mesh, target_mesh, rtg, '', '',
                                                                     C.PREFIX, '', False)
        out_paths = [str(a.package_name) for a in out]
        log(f'{pack}: batch returned {len(out_paths)}: {out_paths}')
        for p in out_paths:
            name = p.split('/')[-1]
            dest = C.OUT_PATH + '/' + name
            if p != dest:
                ok = EAL.rename_asset(p, dest)
                log(f'move {p} -> {dest}: {ok}')

    if EAL.does_directory_exist(C.STAGE_PATH):
        EAL.delete_directory(C.STAGE_PATH)
        log(f'deleted staging dir, still exists: {EAL.does_directory_exist(C.STAGE_PATH)}')

    for pack, info in C.PACKS.items():
        for clip in info['clips']:
            if ONLY and C.asset_name(clip) not in ONLY:
                continue
            path = C.rt_path(clip)
            anim = unreal.load_asset(path)
            if anim is None:
                R['clips'][clip] = 'NO RESULT'
                continue
            anim.set_editor_property('enable_root_motion', True)
            anim.set_editor_property('root_motion_root_lock', unreal.RootMotionRootLock.REF_POSE)
            anim.set_editor_property('force_root_lock', False)
            notifies = len(unreal.AnimationLibrary.get_animation_notify_events(anim))
            if notifies:
                unreal.AnimationLibrary.remove_all_animation_notify_tracks(anim)
            m_ik = bake_ik_bones.bake(anim)
            before = os.path.getmtime(disk_file(path)) if os.path.exists(disk_file(path)) else 0
            saved = EAL.save_loaded_asset(anim, only_if_is_dirty=False)
            after = os.path.getmtime(disk_file(path)) if os.path.exists(disk_file(path)) else 0
            src = unreal.load_asset(clip)
            m = C.measure(anim)
            m['skeleton'] = anim.get_editor_property('skeleton').get_path_name()
            m['saved'] = bool(saved and after > 0 and after >= before)
            m['notifies_stripped'] = notifies
            m['ik_bake'] = m_ik
            m['source'] = C.measure(src)
            R['clips'][clip] = m


try:
    run()
except Exception as error:  # noqa: BLE001 - always write the log and quit the throwaway editor
    import traceback
    log('ERROR ' + traceback.format_exc())
finally:
    C.dump('batch_retarget.json', R)
    print('CE_BATCH_DONE')
    if FULL_EDITOR:
        unreal.SystemLibrary.quit_editor()
