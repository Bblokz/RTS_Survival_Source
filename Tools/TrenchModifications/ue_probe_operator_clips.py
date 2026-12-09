"""Prints where the body stands and which way it faces in the clips the trench position operators play.

The gun pit crew clips are authored in the pit's frame (the crew mesh sits on the pit origin, unrotated), the squad
unit clips in the character mesh's frame (forward is +Y). This dump shows the difference in numbers: root, pelvis,
head, hands and feet in component space at the start, the middle and the end of every clip.

Run headless: UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file> -nullrhi
Writes Saved/TrenchPositionTests/ClipProbe/operator_clips.txt.
"""
import math
import os
import unreal

CREW = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/'
TEAM = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/TeamWeaponAnims/'
SQUAD = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/'
TRENCH = '/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/Anims/'
CLIPS = [
    CREW + 'RusDShKPit/Crew/Anim_DShKPit_Gunner_Idle',
    CREW + 'RusDShKPit/Crew/Anim_DShKPit_Gunner_Fire',
    CREW + 'RusDShKPit/Crew/Anim_DShKPit_Gunner_Reload',
    CREW + 'GerPits/Crew/Anim_GerPanzerschreckPit_Gunner_Idle',
    CREW + 'GerPits/Crew/Anim_GerPanzerschreckPit_Gunner_Fire',
    CREW + 'GerPits/Crew/Anim_GerPanzerschreckPit_Gunner_Reload',
    TEAM + 'Mortar/AN_Infantry_SpotMortar_Crouched',
    TEAM + 'Mortar/AN_Infantry_LoadMortar',
    TEAM + 'Howitzer/AN_Infantry_SpotHowitzer_Standing',
    TEAM + 'Idle/Anim_TW_StandingIdle',
    TRENCH + 'Anim_TrenchGunner_Idle',
    SQUAD + 'AnimLibrary/StarterAimingAnimations/Idle_Rifle_Ironsights',
    SQUAD + 'Anims/WeaponMontages/FireRifle/BaseAnim/Base_Fire_Rifle_Ironsights',
    SQUAD + 'Anims/ReloadAnimations/Reload_Rifle_Ironsights',
]
WANTED = ['root', 'pelvis', 'head', 'clavicle_r', 'upperarm_r', 'hand_l', 'hand_r', 'foot_l', 'foot_r', 'ball_l', 'ball_r']
lines = []


def find_bone(names, wanted):
    lowered = {str(name).lower(): name for name in names}
    if wanted in lowered:
        return lowered[wanted]
    for key, name in lowered.items():
        if key.endswith(wanted) or wanted.replace('_', '') in key.replace('_', '').replace('.', ''):
            return name
    return None


for path in CLIPS:
    clip = unreal.load_asset(path)
    if clip is None:
        lines.append('MISSING ' + path)
        continue
    length = clip.get_play_length()
    lines.append('%s length=%.2fs root_motion=%s' % (path.split('/')[-1], length,
                                                    clip.get_editor_property('enable_root_motion')))
    options = unreal.AnimPoseEvaluationOptions()
    for fraction in (0.0, 0.5, 0.98):
        pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(clip, length * fraction, options)
        names = unreal.AnimPoseExtensions.get_bone_names(pose)
        found = {}
        for wanted in WANTED:
            bone = find_bone(names, wanted)
            if bone is None:
                continue
            transform = unreal.AnimPoseExtensions.get_bone_pose(pose, bone, unreal.AnimPoseSpaces.WORLD)
            found[wanted] = transform
        parts = []
        for wanted, transform in found.items():
            t = transform.translation
            parts.append('%s=(%.0f,%.0f,%.0f)' % (wanted, t.x, t.y, t.z))
        if 'root' in found:
            parts.append('root_yaw=%.0f' % found['root'].rotation.rotator().yaw)
        if 'foot_l' in found and 'ball_l' in found and 'foot_r' in found and 'ball_r' in found:
            dx = (found['ball_l'].translation.x - found['foot_l'].translation.x +
                  found['ball_r'].translation.x - found['foot_r'].translation.x)
            dy = (found['ball_l'].translation.y - found['foot_l'].translation.y +
                  found['ball_r'].translation.y - found['foot_r'].translation.y)
            parts.append('toes_point_yaw=%.0f' % math.degrees(math.atan2(dy, dx)))
        lines.append('  t=%.0f%% %s' % (fraction * 100, ' '.join(parts)))
    if not lines[-1].count('root='):
        lines.append('  bones: ' + ', '.join(str(name) for name in list(names)[:40]))

out = os.path.join(unreal.Paths.project_saved_dir(), 'TrenchPositionTests', 'ClipProbe', 'operator_clips.txt')
with open(out, 'w') as handle:
    handle.write('\n'.join(lines))
unreal.log('RTS_OPERATOR_CLIP_PROBE wrote ' + out)
