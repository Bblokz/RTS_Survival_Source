"""Commandlet twin of build_flak88pit.py's step runner_round: sets RunnerRound's offset from the runner's shell bone.

UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script=<this file> -unattended -nullrhi
RUNNER_ROUND_REFERENCE = <Anim_GerFlak88Pit_Runner.json> ("runner" block of the bake; run after every import of the loop).
Every Blueprint in the turret folders that has both a RunnerRound and this runner loop is set. All reference moments must
agree: a difference means that the clip and the json are from different bakes, and nothing is saved.
"""
import json
import os
import unreal as u

LOOP = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Crew/Anim_GerFlak88Pit_Runner_Loop'
BUILDINGS = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions'
MAXIMUM_SPREAD_CM = 1.5
SYSTEM = u.get_engine_subsystem(u.SubobjectDataSubsystem)
LIB = u.SubobjectDataBlueprintFunctionLibrary


def log(text):
    u.log_warning('TWCREW_RUNNER ' + text)


def offset(sequence, bone_name, moment):
    pose = lambda bone: u.AnimationLibrary.get_bone_pose_for_time(sequence, bone, moment['time'], False)  # noqa: E731
    component = pose(bone_name).multiply(pose('root'))
    rotation = u.MathLibrary.make_rot_from_xz(u.Vector(*moment['axis']), u.Vector(0.0, 0.0, 1.0))
    wanted = u.Transform(u.Vector(*moment['centre']), rotation, u.Vector(1.0, 1.0, 1.0))
    return wanted.multiply(component.inverse())


def main():
    with open(os.environ['RUNNER_ROUND_REFERENCE']) as handle:
        runner = json.load(handle)['runner']
    sequence = u.load_asset(LOOP)
    offsets = [offset(sequence, runner['bone'], moment) for moment in runner['reference'] if moment['shown']]
    spread = max((o.translation - offsets[0].translation).length() for o in offsets)
    log('length %.3f (bake %.3f), %d moments, spread %.2f cm' % (
        sequence.get_play_length(), runner['seconds'], len(offsets), spread))
    if spread > MAXIMUM_SPREAD_CM or abs(sequence.get_play_length() - runner['seconds']) > 0.05:
        raise RuntimeError('the clip and the reference do not belong together')
    relative = offsets[0]
    registry = u.AssetRegistryHelpers.get_asset_registry()
    registry.search_all_assets(True)
    options = u.AssetRegistryDependencyOptions(include_hard_package_references=True, include_soft_package_references=True)
    users = [str(p) for p in registry.get_referencers(LOOP, options) or [] if str(p).startswith(BUILDINGS)]
    count = 0
    for path in users:
        blueprint = u.load_asset(path)
        if not isinstance(blueprint, u.Blueprint):
            continue
        templates = [LIB.get_object_for_blueprint(LIB.get_data(h), blueprint)
                     for h in SYSTEM.k2_gather_subobject_data_for_blueprint(blueprint)]
        rounds = [t for t in templates if isinstance(t, u.StaticMeshComponent)
                  and t.get_name().replace('_GEN_VARIABLE', '') == 'RunnerRound']
        for part in rounds[:1]:
            blueprint.modify()
            part.modify()
            old = part.get_editor_property('relative_location')
            part.set_editor_property('relative_location', relative.translation)
            part.set_editor_property('relative_rotation', relative.rotation.rotator())
            u.BlueprintEditorLibrary.compile_blueprint(blueprint)
            saved = u.EditorAssetLibrary.save_loaded_asset(blueprint, False)
            log('%s saved=%s %s -> %s' % (blueprint.get_name(), saved, old, relative.translation))
            if not saved:
                raise RuntimeError('not saved: ' + path)
            count += 1
    if not count:
        raise RuntimeError('no Blueprint with a RunnerRound uses ' + LOOP)
    log('DONE %d' % count)


main()
