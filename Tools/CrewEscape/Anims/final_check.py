"""Headless: final state of every RT_ clip (root motion flags, compression, length, frames, root displacement,
lowest bone vs source, file size) -> Saved/CrewEscape/Anims/final_check.json. Read-only (saves nothing)."""
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_anim_common as C  # noqa: E402

CONTENT = 'D:/UE5Projects/RTS_Survival/Content/'
R = {'clips': {}, 'retarget_assets': {}}
for name in ['IK_CE_Manny', 'IK_CE_Infantry', 'RTG_CE_Manny_To_Infantry']:
    a = unreal.load_asset(C.RET_PATH + '/' + name)
    R['retarget_assets'][name] = a.get_class().get_name() if a else 'MISSING'
for pack, info in C.PACKS.items():
    for clip in info['clips']:
        path = C.rt_path(clip)
        anim = unreal.load_asset(path)
        if anim is None:
            R['clips'][clip] = 'MISSING'
            continue
        m = C.measure(anim)
        src = C.measure(unreal.load_asset(clip))
        bcs = anim.get_editor_property('bone_compression_settings')
        f = CONTENT + path[len('/Game/'):] + '.uasset'
        R['clips'][clip] = {
            'rt': path, 'pack': pack, 'length': m['length'], 'frames': m['frames'],
            'enable_root_motion': m['enable_root_motion'], 'force_root_lock': m['force_root_lock'],
            'root_lock': m['root_lock'], 'compression': bcs.get_path_name() if bcs else None,
            'notifies': len(unreal.AnimationLibrary.get_animation_notify_events(anim)),
            'skeleton': anim.get_editor_property('skeleton').get_path_name(),
            'root_disp': m['root_disp'], 'src_root_disp': src['root_disp'], 'pelvis_disp': m['pelvis_disp'],
            'lowest': min(m['lowest_point_per_sample']), 'src_lowest': min(src['lowest_point_per_sample']),
            'min_z': m['min_z'], 'src_min_z': src['min_z'], 'kb': round(os.path.getsize(f) / 1024.0, 1),
            'pelvis_rel_root_start': m['pelvis_rel_root_start'], 'pelvis_rel_root_end': m['pelvis_rel_root_end']}
C.dump('final_check.json', R)
print('CE_FINAL_DONE')
