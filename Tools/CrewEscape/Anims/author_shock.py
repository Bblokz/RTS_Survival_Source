"""Authors the two clips the real soldier plays on his FullBody slot around the shock (C++ PlayShockLying/BeginStandUp):
  AN_CrewEscape_ShockLying  = RT_anim_Prone_Idle, head blended from P_Prone (the crawl ends there), looped
  AN_CrewEscape_ShockStandUp = RT_anim_Prone_To_Stand
Both with root motion OFF: a montage with root motion locks the root to the ref pose, and the soldier must keep the
clip's root (the probe below prints it). Also probes the RT sources' root and flags.
Headless: UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi ...
"""
import json
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_clip_tools as T  # noqa: E402

result = {}
for name in ('RT_anim_Prone_Idle', 'RT_anim_Prone_To_Stand', 'AN_CrewEscape_CrawlLoop'):
    anim = T.load(name)
    pose = T.pose_at(anim, 0.0)
    root = unreal.AnimPoseExtensions.get_bone_pose(pose, T.ROOT, T.LOCAL)
    result['probe_' + name] = {
        'enable_root_motion': anim.get_editor_property('enable_root_motion'),
        'root_lock': str(anim.get_editor_property('root_motion_root_lock')),
        'force_root_lock': anim.get_editor_property('force_root_lock'),
        'root_t': str(root.translation), 'root_r': str(root.rotation.rotator()),
        'length': anim.get_play_length(),
    }

lying = T.blend_to_pose(T.sample(T.load('RT_anim_Prone_Idle')), T.boundary_key('P_Prone'), 6, 'head')
lying = T.blend_to_pose(lying, lying[0], 6, 'tail')
result['ShockLying'] = T.write_clip('AN_CrewEscape_ShockLying', lying, template='RT_anim_Prone_Idle')
stand = T.blend_to_pose(T.sample(T.load('RT_anim_Prone_To_Stand')), T.boundary_key('P_Prone'), 6, 'head')
result['ShockStandUp'] = T.write_clip('AN_CrewEscape_ShockStandUp', stand, template='RT_anim_Prone_To_Stand')
for name in ('AN_CrewEscape_ShockLying', 'AN_CrewEscape_ShockStandUp'):
    anim = T.load(name)
    anim.set_editor_property('enable_root_motion', False)
    anim.set_editor_property('force_root_lock', False)
    unreal.EditorAssetLibrary.save_loaded_asset(anim, only_if_is_dirty=False)
    result['flags_' + name] = anim.get_editor_property('enable_root_motion')
result['seams'] = T.seam_report([
    ('AN_CrewEscape_ShockLying', 'start', 'P_Prone'), ('AN_CrewEscape_ShockStandUp', 'start', 'P_Prone'),
])
result['root_ShockStandUp'] = T.root_track('AN_CrewEscape_ShockStandUp', 4)
text = json.dumps(result, indent=1, default=str)
print('[CE_SHOCK]', text)
with open('D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/author_shock.json', 'w') as handle:
    handle.write(text)
