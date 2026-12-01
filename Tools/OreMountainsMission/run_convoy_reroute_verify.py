"""Throwaway full-editor job after run_convoy_reroute.py: on a fresh load of Ger_2ndOreMountains, re-read the six routes,
re-build their drive paths, read the moved stage values (class defaults and BP_MissionManager instances), run the map's
nav check (OreMountainsMap/ore_nav_check.run), then move convoy 1's ambush hint to CONVOY1_AMBUSH_HINT_XY and save.
Report: Saved/OreMountains/reroute/verify.json. Launch like run_convoy_reroute.py.
"""
import importlib
import json
import sys

import unreal

sys.path.append('D:/UE5Projects/RTS_Survival/Source/Tools/OreMountainsMission')
sys.path.append('D:/UE5Projects/RTS_Survival/Source/Tools/OreMountainsMap')
OUT = 'D:/UE5Projects/RTS_Survival/Saved/OreMountains/reroute/verify.json'
STAGES = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/OreMountains/'
READ = {'Convoy1_FuelRun': ['AmbushHintLocation'],
        'Convoy5_Cases': ['IntroFocus2Start', 'IntroFocus2End', 'IntroTitle2', 'IntroSubtitle2'],
        'Convoy6_Heavy': ['IntroFocus2Start', 'IntroFocus2End'],
        'RecoverCases': ['IntroFocus1Start', 'IntroFocus1End', 'IntroSubtitle1']}


def text(value):
    if isinstance(value, unreal.Vector):
        return [round(value.x), round(value.y), round(value.z)]
    return str(value)


def mission_instances(world):
    managers = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
                if a.get_class().get_name() == 'BP_MissionManager_C']
    return managers[0] if managers else None, (managers[0].get_editor_property('missions') if managers else [])


def main():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    report = {'map': world.get_name(), 'routes': {}, 'stages': {}, 'instances': {}, 'nav_problems': None, 'saved': False}
    try:
        import place_convoy_content as pcc
        importlib.reload(pcc)
        pcc.nav_ready()
        for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.EnemyConvoyRoute):
            origin = actor.get_actor_location()
            points = [unreal.Vector(origin.x + p.x, origin.y + p.y, origin.z + p.z)
                      for p in actor.get_editor_property('route_points')]
            route, reached = unreal.ConvoyRouteLibrary.build_navigable_route(actor, points, 800.0, 'verify')
            report['routes'][actor.get_actor_label()] = {
                'points': len(points), 'reached': reached,
                'drive_m': round(unreal.ConvoyRouteLibrary.get_route_length(route) / 100.0),
                'end': text(points[-1]) if points else None,
                'ambush_zones': len(actor.get_editor_property('ambush_zone_points'))}
        for short, props in READ.items():
            cdo = unreal.get_default_object(unreal.load_asset(STAGES + 'Mission_Ore_' + short).generated_class())
            report['stages'][short] = {p: text(cdo.get_editor_property(p)) for p in props}
        manager, missions = mission_instances(world)
        for mission in missions:
            if mission is None:
                continue
            for short, props in READ.items():
                if mission.get_class().get_name() == 'Mission_Ore_%s_C' % short:
                    report['instances'][short] = {p: text(mission.get_editor_property(p)) for p in props}
        import ore_nav_check
        importlib.reload(ore_nav_check)
        report['nav_problems'] = ore_nav_check.run()
        # convoy 1's hint moved further along route A after the first job
        hint_xy = pcc.CONVOY1_AMBUSH_HINT_XY
        hint = unreal.Vector(hint_xy[0], hint_xy[1], round(pcc.ground_z(hint_xy[0], hint_xy[1])))
        path = STAGES + 'Mission_Ore_Convoy1_FuelRun'
        unreal.get_default_object(unreal.load_asset(path).generated_class()).set_editor_property('AmbushHintLocation', hint)
        manager.modify()
        for mission in missions:
            if mission is not None and mission.get_class().get_name() == 'Mission_Ore_Convoy1_FuelRun_C':
                mission.set_editor_property('AmbushHintLocation', hint)
        report['new_hint'] = text(hint)
        saved_level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
        saved_asset = unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
        report['saved'] = bool(saved_level) and bool(saved_asset)
    except Exception as error:
        report['error'] = repr(error)
    finally:
        with open(OUT, 'w') as handle:
            json.dump(report, handle, indent=1)


main()
