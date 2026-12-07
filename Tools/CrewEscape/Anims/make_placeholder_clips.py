"""Placeholder AN_CrewEscape_* clips for the first in-game slice: each contract name gets a copy of one retargeted RT_
clip, NOT pose-matched. Roof emerges (TurretTop, TurretRear, HullTop, OpenTop) get their root track shifted so the clip
ENDS with the root at the origin (the hatch socket: the rim). The C++ places an emerge clip's root relative to the socket,
so the man starts below the rim (inside the vehicle) and ends standing at it. Other clips are copied as they are: C++
only uses their root motion relative to their first frame. The real clips replace these (same names, same folder).

  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -unattended -nopause -nosplash
      -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate
Env CE_PLACEHOLDER_OVERWRITE=1 replaces clips that already exist (default: keep them, they may be the real ones).
"""
import json
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal  # noqa: E402
import ce_anim_common as C  # noqa: E402

DEST = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/CrewEscape'
SRC = C.OUT_PATH + '/'
OVERWRITE = os.environ.get('CE_PLACEHOLDER_OVERWRITE') == '1'
# Contract name -> (RT_ source, rebase the root so the clip ends at the origin)
PLACEHOLDERS = {
    'AN_CrewEscape_Emerge_TurretTop': ('RT_anim_LedgeClimb_ClimbUp', True),
    'AN_CrewEscape_Emerge_TurretRear': ('RT_anim_Mantle_1M_R', True),
    'AN_CrewEscape_Emerge_HullTop': ('RT_anim_LedgeClimb_ClimbUp', True),
    'AN_CrewEscape_Emerge_OpenTop': ('RT_anim_Mantle_2M_R', True),
    'AN_CrewEscape_Emerge_Side': ('RT_anim_LedgeClimbing_Down', False),
    'AN_CrewEscape_Emerge_Door': ('RT_anim_Run_To_Prone_02_R', False),
    'AN_CrewEscape_Emerge_Crawl': ('RT_anim_Prone_Fwd_Loop_R', False),
    'AN_CrewEscape_JumpOff': ('RT_MM_Jump', False),
    'AN_CrewEscape_FallLoop': ('RT_MM_Fall_Loop', False),
    'AN_CrewEscape_Land_Roll': ('RT_anim_LandRoll_R', False),
    'AN_CrewEscape_Land_Hard': ('RT_MM_Land', False),
    'AN_CrewEscape_CrawlLoop': ('RT_anim_Prone_Fwd_Loop_R', False),
}
LOCAL = unreal.AnimPoseSpaces.LOCAL
REPORT = {}


def root_local(anim, t):
    return unreal.AnimPoseExtensions.get_bone_pose(C.pose_at(anim, t), 'root', LOCAL)


def rebase_root_to_end(anim):
    """Shift the whole root track so its last key sits at the origin; returns the shift (cm)."""
    frames = unreal.AnimationLibrary.get_num_frames(anim)
    length = anim.get_play_length()
    fps = frames / length
    end = root_local(anim, length).translation
    positions, rotations, scales = [], [], []
    for k in range(frames + 1):
        local = root_local(anim, min(k / fps, length))
        positions.append(local.translation - end)
        rotations.append(local.rotation)
        scales.append(unreal.Vector(1, 1, 1))
    ctrl = anim.get_editor_property('controller')
    ctrl.open_bracket(unreal.Text('Rebase crew escape root'), False)
    ok = ctrl.set_bone_track_keys('root', positions, rotations, scales, False)
    ctrl.close_bracket(False)
    return ok, C.vec(end)


def make(name, source, rebase):
    target = f'{DEST}/{name}'
    if unreal.EditorAssetLibrary.does_asset_exist(target):
        if not OVERWRITE:
            return {'kept': True}
        unreal.EditorAssetLibrary.delete_asset(target)
    if not unreal.EditorAssetLibrary.duplicate_asset(SRC + source, target):
        return {'error': 'duplicate failed'}
    anim = unreal.load_asset(target)
    res = {'source': source, 'length': round(anim.get_play_length(), 3)}
    if rebase:
        res['rebase_ok'], res['shift'] = rebase_root_to_end(anim)
    length = anim.get_play_length()
    res['root_start'] = C.vec(root_local(anim, 0.0).translation)
    res['root_end'] = C.vec(root_local(anim, length).translation)
    res['saved'] = unreal.EditorAssetLibrary.save_loaded_asset(anim, only_if_is_dirty=False)
    return res


for clip_name, (source_name, should_rebase) in PLACEHOLDERS.items():
    try:
        REPORT[clip_name] = make(clip_name, source_name, should_rebase)
    except Exception as error:  # keep going: one bad clip must not stop the rest
        REPORT[clip_name] = {'error': repr(error)}
    print('[CE_PLACEHOLDER]', clip_name, json.dumps(REPORT[clip_name]))
with open(C.ROOT_DIR + 'placeholders.json', 'w') as handle:
    json.dump(REPORT, handle, indent=1)
print('[CE_PLACEHOLDER] DONE', sum(1 for r in REPORT.values() if r.get('saved') or r.get('kept')), '/', len(REPORT))
