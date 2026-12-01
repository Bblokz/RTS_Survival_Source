"""Throwaway full-editor job (2026-12-01 convoy reroute): re-place the six Ore convoy routes as loops A/B over the
player's ridge to Base B (place_convoy_content.run_routes_only), move convoy 1's ambush hint and the intro-tour shots
that pointed at the old valley-road route, and save the level + stage assets only when the route checks pass.

Launch from PowerShell (own editor, not the owner's):
  UnrealEditor.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/GerMissions/Ger_2ndOreMountains
    -ExecutePythonScript=<this file> -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -unattended -nosplash
Report: Saved/OreMountains/reroute/report.json (log lines, problems, drive paths, values set).
"""
import importlib
import json
import os
import sys

import unreal

HERE = 'D:/UE5Projects/RTS_Survival/Source/Tools/OreMountainsMission'
sys.path.append(HERE)
OUT_DIR = 'D:/UE5Projects/RTS_Survival/Saved/OreMountains/reroute'
STAGES = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/OreMountains/'
SAVE = '--dry' not in sys.argv

LOG = []


def log(text):
    LOG.append(str(text))
    unreal.log_warning('ORE_REROUTE ' + str(text))


def stage_values(pcc):
    """{stage short name: {property: value}}, heights traced on the landscape."""
    def vec(xy, lift=0.0):
        return unreal.Vector(xy[0], xy[1], round(pcc.ground_z(xy[0], xy[1]) + lift))
    return {
        'Convoy1_FuelRun': {'AmbushHintLocation': vec(pcc.CONVOY1_AMBUSH_HINT_XY)},
        'Convoy5_Cases': {'IntroFocus2Start': vec((-12712, 17420)), 'IntroFocus2End': vec((-13400, 3000)),
                          'IntroTitle2': 'Over our ridge', 'IntroSubtitle2': 'The armoured truck crosses the bench'},
        'Convoy6_Heavy': {'IntroFocus2Start': vec((1654, -14070)), 'IntroFocus2End': vec((14194, -7345))},
        'RecoverCases': {'IntroFocus1Start': vec((-12712, 17420)), 'IntroFocus1End': vec((-13400, 8000)),
                         'IntroSubtitle1': 'Capture it on our ridge'},
    }


def apply_stage_values(values):
    """Class defaults on the stage Blueprints, then the same values on the BP_MissionManager instances (instances
    placed earlier keep old values as overrides)."""
    assets = []
    for short, props in values.items():
        path = STAGES + 'Mission_Ore_' + short
        bp = unreal.load_asset(path)
        if bp is None:
            log('MISSING stage ' + path)
            continue
        cdo = unreal.get_default_object(bp.generated_class())
        for prop, value in props.items():
            cdo.set_editor_property(prop, value)
        assets.append(path)
        log('defaults %s: %s' % (short, sorted(props)))
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    managers = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
                if a.get_class().get_name() == 'BP_MissionManager_C']
    if not managers:
        log('PROBLEM: no BP_MissionManager in the level')
        return assets
    manager = managers[0]
    manager.modify()
    for mission in manager.get_editor_property('missions'):
        if mission is None:
            continue
        name = mission.get_class().get_name()
        for short, props in values.items():
            if name == 'Mission_Ore_%s_C' % short:
                for prop, value in props.items():
                    mission.set_editor_property(prop, value)
                log('instance %s updated' % name)
    return assets


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    report = {'log': LOG, 'problems': [], 'drive_paths': {}, 'stage_values': {}, 'saved': False}
    try:
        if world.get_name() != 'Ger_2ndOreMountains':
            log('ABORT wrong map ' + world.get_name())
            return report
        import place_convoy_content as pcc
        importlib.reload(pcc)
        problems = pcc.run_routes_only()
        report['convoy_log'] = list(pcc.REPORT)
        report['problems'] = list(problems)
        report['drive_paths'] = dict(pcc.DRIVE_PATHS)
        values = stage_values(pcc)
        report['stage_values'] = {s: {p: (str(v) if not isinstance(v, unreal.Vector) else [v.x, v.y, v.z])
                                      for p, v in props.items()} for s, props in values.items()}
        if problems:
            log('NOT SAVED: %d route problems' % len(problems))
            return report
        assets = apply_stage_values(values)
        if not SAVE:
            log('dry run: nothing saved')
            return report
        saved_level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
        saved_assets = [unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False) for path in assets]
        report['saved'] = bool(saved_level) and all(saved_assets)
        log('saved level=%s assets=%s' % (saved_level, saved_assets))
    except Exception as error:
        log('FAILED %r' % (error,))
    finally:
        with open(OUT_DIR + '/report.json', 'w') as handle:
            json.dump(report, handle, indent=1)
    return report


main()
