"""Makes the clips the soldiers at the trench machine guns and Panzerschreck play, from the gun pit crew clips.

The pit crew clips are authored in the pit's frame: the crew mesh sits unrotated on the pit origin, so the clip's
root bone carries where the man stands (30 cm in front of a Panzerschreck's pivot) and turns him to face +X. A squad
unit's mesh faces +Y and stands on its own capsule, so the same clip turns a soldier a quarter turn off his gun and
sets him beside it. This script copies each pit clip into TrenchPositions/Anims and puts the root bone back on the
origin, unturned: the copy then faces and stands like every other infantry clip, and the trench position places the
soldier (FTrenchModificationDefinition: OperatorDistance, OperatorSideOffset, OperatorStepHeight).

All three guns use the Panzerschreck pit gunner's shouldered stance: his right hand lies 148 cm above his feet, 19 cm
forward and 25 cm right of them. The DShK pit gunner's own stance needs his feet at the height of the gun's foot,
which a trench gun raised over its bag walls cannot give him.

Run again after a pit crew clip changes:
  UnrealEditor-Cmd.exe <project> -run=pythonscript -script=<this file> -nullrhi
"""
import unreal

CREW = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/'
DESTINATION = '/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/Anims/'
CLIPS = {
    'Anim_TrenchGunner_Idle': CREW + 'GerPits/Crew/Anim_GerPanzerschreckPit_Gunner_Idle',
    'Anim_TrenchGunner_Fire': CREW + 'GerPits/Crew/Anim_GerPanzerschreckPit_Gunner_Fire',
    'Anim_TrenchGunner_Reload': CREW + 'GerPits/Crew/Anim_GerPanzerschreckPit_Gunner_Reload',
}
# Copies of earlier attempts: one set per gun, the machine gun's from the DShK pit gunner.
RETIRED = (
    'Anim_TrenchMachineGun_Gunner_Idle', 'Anim_TrenchMachineGun_Gunner_Fire', 'Anim_TrenchMachineGun_Gunner_Reload',
    'Anim_TrenchPanzerschreck_Gunner_Idle', 'Anim_TrenchPanzerschreck_Gunner_Fire',
    'Anim_TrenchPanzerschreck_Gunner_Reload',
)
ROOT_BONE = 'root'


def describe(clip):
    pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(clip, 0.0, unreal.AnimPoseEvaluationOptions())
    parts = []
    for bone in (ROOT_BONE, 'pelvis', 'hand_l', 'hand_r'):
        transform = unreal.AnimPoseExtensions.get_bone_pose(pose, bone, unreal.AnimPoseSpaces.WORLD)
        location = transform.translation
        parts.append('%s=(%.0f,%.0f,%.0f)' % (bone, location.x, location.y, location.z))
    return ' '.join(parts)


for name in RETIRED:
    if unreal.EditorAssetLibrary.does_asset_exist(DESTINATION + name):
        removed = unreal.EditorAssetLibrary.delete_asset(DESTINATION + name)
        unreal.log('RTS_TRENCH_OPERATOR_CLIPS retired %s removed=%s' % (name, removed))

for name, source_path in CLIPS.items():
    destination_path = DESTINATION + name
    if unreal.EditorAssetLibrary.does_asset_exist(destination_path):
        unreal.EditorAssetLibrary.delete_asset(destination_path)
    clip = unreal.EditorAssetLibrary.duplicate_asset(source_path, destination_path)
    if clip is None:
        unreal.log_error('RTS_TRENCH_OPERATOR_CLIPS could not copy ' + source_path)
        continue
    before = describe(clip)
    key_count = unreal.AnimationLibrary.get_num_keys(clip)
    controller = clip.controller
    controller.open_bracket(unreal.Text('Root bone back on the origin'), False)
    controller.set_bone_track_keys(
        ROOT_BONE,
        [unreal.Vector(0.0, 0.0, 0.0)] * key_count,
        [unreal.Quat(0.0, 0.0, 0.0, 1.0)] * key_count,
        [unreal.Vector(1.0, 1.0, 1.0)] * key_count,
        False)
    controller.close_bracket(False)
    saved = unreal.EditorAssetLibrary.save_asset(destination_path, False)
    unreal.log('RTS_TRENCH_OPERATOR_CLIPS %s keys=%d saved=%s before[%s] after[%s]' % (
        name, key_count, saved, before, describe(clip)))
