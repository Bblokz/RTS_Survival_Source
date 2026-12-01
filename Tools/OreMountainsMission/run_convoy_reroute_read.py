"""Read-only fresh-load check of Ger_2ndOreMountains after the convoy reroute + fallback jobs (DebugGame editor, it
needs FallbackRoutePoints): route and fallback point counts, drive paths, no leftover test walls, convoy 1's ambush
hint on the stage class default and the map instance. Never saves. Report: Saved/OreMountains/reroute/read.json.
"""
import json

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/OreMountains/reroute/read.json'
STAGE = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/OreMountains/Mission_Ore_Convoy1_FuelRun'


def vec(value):
    return [round(value.x), round(value.y), round(value.z)]


def drive_m(route, prop):
    origin = route.get_actor_location()
    points = [unreal.Vector(origin.x + p.x, origin.y + p.y, origin.z + p.z) for p in route.get_editor_property(prop)]
    built, reached = unreal.ConvoyRouteLibrary.build_navigable_route(route, points, 800.0, 'read')
    return {'points': len(points), 'reached': bool(reached),
            'drive_m': round(unreal.ConvoyRouteLibrary.get_route_length(built) / 100.0)}


def main():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    report = {'map': world.get_name()}
    try:
        # the map's navmesh is rebuilt after a load; drive paths read empty until it is (blocking in the editor)
        unreal.SystemLibrary.execute_console_command(world, 'RebuildNavigation')
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
        report['test_walls_left'] = [a.get_actor_label() for a in actors if 'ORE_TEST_' in a.get_actor_label()]
        report['routes'] = {a.get_actor_label(): {'main': drive_m(a, 'route_points'),
                                                  'fallback': drive_m(a, 'fallback_route_points')}
                            for a in actors if isinstance(a, unreal.EnemyConvoyRoute)}
        cdo = unreal.get_default_object(unreal.load_asset(STAGE).generated_class())
        report['hint_default'] = vec(cdo.get_editor_property('AmbushHintLocation'))
        manager = next(a for a in actors if a.get_class().get_name() == 'BP_MissionManager_C')
        for mission in manager.get_editor_property('missions'):
            if mission is not None and mission.get_class().get_name() == 'Mission_Ore_Convoy1_FuelRun_C':
                report['hint_instance'] = vec(mission.get_editor_property('AmbushHintLocation'))
    except Exception as error:
        report['error'] = repr(error)
    with open(OUT, 'w') as handle:
        json.dump(report, handle, indent=1)


main()
