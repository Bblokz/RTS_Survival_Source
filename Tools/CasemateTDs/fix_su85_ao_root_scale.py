"""2026-11-30: the SU-85 / SU-100 gun shrank to about half size once AO_Su85 was wired into the AnimBP.

Cause: the aim offset samples (Up10, Up20, Down10, Left15, 15Right) are mesh-space rotation-offset additives based on
Anim_Su85_TPose, but they key the root bone "Turret" at scale 10 while the T-pose keys 20.0723. The additive delta
therefore carries a 10 / 20.07 ~ 0.5 root scale that the aim offset applies on top of the T-pose (there is no (0,0)
sample, so even at rest). Fix: key every sample's Turret scale to the T-pose's, other bones untouched.

Also probes (read-only) the SU-122's AO_Su122 samples against Anim_SU122_TPose for the same mismatch.

Run headless: UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script="<this> [fix|verify]" -nullrhi
  -DisablePlugins=Fab
"""
import sys

import unreal

R = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/"
SU85 = R + "SU85/Meshes/WeaponAnims/"
SU85_TPOSE = SU85 + "Anim_Su85_TPose"
SU85_AO = SU85 + "AO_Su85"
SU122_TPOSE = R + "Su122/Anims/Anim_SU122_TPose"
SU122_AO = R + "Su122/Anims/AO_Su122"
ROOT = "Turret"
AL = unreal.AnimationLibrary
APE = unreal.AnimPoseExtensions
EAL = unreal.EditorAssetLibrary


OUT = unreal.Paths.project_saved_dir() + "SuGunAnims/ao_root_scale_log.txt"
LINES = []


def log(msg):
    LINES.append(msg)
    unreal.log_warning("SU85_SCALE " + msg)


def raw(anim, bone):
    return AL.get_bone_pose_for_frame(anim, bone, 0, False)


def compressed_scale(anim, bone):
    options = unreal.AnimPoseEvaluationOptions()
    options.set_editor_property("evaluation_type", unreal.AnimDataEvalType.COMPRESSED)
    pose = APE.get_anim_pose_at_frame(anim, 0, options)
    return APE.get_bone_pose(pose, bone, unreal.AnimPoseSpaces.LOCAL).scale3d


def samples(ao_path):
    ao = unreal.load_asset(ao_path)
    return [s.get_editor_property("animation") for s in ao.get_editor_property("sample_data")]


def report(ao_path, tpose_path):
    tpose = unreal.load_asset(tpose_path)
    root = str(AL.get_animation_track_names(tpose)[0])
    log("%s base %s root %s raw scale %s" % (ao_path.split("/")[-1], tpose.get_name(), root, raw(tpose, root).scale3d))
    for anim in samples(ao_path):
        tracks = [str(t) for t in AL.get_animation_track_names(anim)]
        bone = root if root in tracks else tracks[0]
        log("  %s %s raw %s compressed %s" % (anim.get_name(), bone, raw(anim, bone).scale3d,
                                              compressed_scale(anim, bone)))


def fix():
    target = raw(unreal.load_asset(SU85_TPOSE), ROOT).scale3d
    for anim in samples(SU85_AO):
        path = anim.get_path_name().split(".")[0]
        num_frames = AL.get_num_frames(anim)
        keys = num_frames + 1
        rest = {str(b): raw(anim, b) for b in AL.get_animation_track_names(anim)}
        controller = anim.get_editor_property("controller")
        controller.open_bracket(unreal.Text("SU85 AO root scale"), False)
        controller.set_number_of_frames(unreal.FrameNumber(num_frames), False)
        for bone, t in rest.items():
            scale = target if bone == ROOT else t.scale3d
            controller.set_bone_track_keys(bone, [t.translation] * keys, [t.rotation] * keys, [scale] * keys, False)
        controller.close_bracket(False)
        log("%s Turret %s -> %s saved=%s" % (anim.get_name(), rest[ROOT].scale3d, raw(anim, ROOT).scale3d,
                                             EAL.save_asset(path, False)))


mode = (sys.argv[1:] or ["verify"])[0]
try:
    if mode == "fix":
        fix()
    report(SU85_AO, SU85_TPOSE)
    report(SU122_AO, SU122_TPOSE)
except Exception as error:
    log("FAILED %s" % error)
import os
os.makedirs(os.path.dirname(OUT), exist_ok=True)
open(OUT, "w").write("\n".join(LINES))
unreal.SystemLibrary.quit_editor()
