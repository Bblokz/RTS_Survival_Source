"""Throwaway DebugGame-editor job (2026-12-01): give the six Ore convoy routes their FallbackRoutePoints
(place_convoy_content.run_routes_only), then test a walled-in route point: a temporary ring of four walls round loop
A's bench point by the HQ must make A's main points unreachable while B's main points and the fallback still reach.
The walls are removed and the navmesh rebuilt before the save. Needs the DebugGame DLL with AEnemyConvoyRoute::
FallbackRoutePoints. Report: Saved/OreMountains/reroute/fallback.json.
"""
import importlib
import json
import sys

import unreal

sys.path.append('D:/UE5Projects/RTS_Survival/Source/Tools/OreMountainsMission')
OUT = 'D:/UE5Projects/RTS_Survival/Saved/OreMountains/reroute/fallback.json'
WALL_LABEL = 'ORE_TEST_SealedBenchWall'
RING_NEAR_XY = (-13900.0, 8000.0)   # A's bench point by the HQ and the main ramp top
RING_HALF = 2500.0                   # ring of four walls, 50 x 50 m, 3 m thick, 20 m tall (1 m engine cube scaled)
WALL_THICK = 300.0
WALL_HEIGHT = 2000.0


def make_wall(actors, centre, side):
    """spawn_actor_from_class crashes under -nullrhi (viewport placement transform divides by zero): duplicate an
    existing static mesh actor instead and turn it into one side of the ring."""
    template = next(a for a in actors.get_all_level_actors() if isinstance(a, unreal.StaticMeshActor))
    wall = actors.duplicate_actor(template, world(), unreal.Vector(0.0, 0.0, 0.0))
    wall.set_actor_label('%s_%d' % (WALL_LABEL, side))
    component = wall.static_mesh_component
    component.set_mobility(unreal.ComponentMobility.STATIC)
    component.set_static_mesh(unreal.load_asset('/Engine/BasicShapes/Cube'))
    component.set_collision_profile_name('BlockAll')
    component.set_editor_property('can_ever_affect_navigation', True)
    dx, dy = [(RING_HALF, 0.0), (-RING_HALF, 0.0), (0.0, RING_HALF), (0.0, -RING_HALF)][side]
    length = 2.0 * RING_HALF + WALL_THICK
    scale = (WALL_THICK / 100.0, length / 100.0, WALL_HEIGHT / 100.0) if dx else \
        (length / 100.0, WALL_THICK / 100.0, WALL_HEIGHT / 100.0)
    wall.set_actor_location_and_rotation(unreal.Vector(centre.x + dx, centre.y + dy, centre.z),
                                         unreal.Rotator(0.0, 0.0, 0.0), False, True)
    wall.set_actor_scale3d(unreal.Vector(*scale))
    return wall


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def rebuild_nav():
    unreal.SystemLibrary.execute_console_command(world(), 'RebuildNavigation')


def world_points(route, prop):
    origin = route.get_actor_location()
    return [unreal.Vector(origin.x + p.x, origin.y + p.y, origin.z + p.z) for p in route.get_editor_property(prop)]


def reach(route, prop):
    built, reached = unreal.ConvoyRouteLibrary.build_navigable_route(route, world_points(route, prop), 800.0, 'test')
    return {'reached': bool(reached), 'drive_m': round(unreal.ConvoyRouteLibrary.get_route_length(built) / 100.0)}


def find(label):
    for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        if actor.get_actor_label() == label:
            return actor
    return None


def main():
    report = {'saved': False}
    try:
        import place_convoy_content as pcc
        importlib.reload(pcc)
        problems = pcc.run_routes_only()
        report['problems'] = problems
        report['log'] = list(pcc.REPORT)
        if problems:
            return report
        a_route, b_route = find('ORE_Convoy1'), find('ORE_Convoy2')
        report['fallback_points'] = len(a_route.get_editor_property('fallback_route_points'))
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        # A single wall across the bench only makes A detour (down the main ramp, up the prow). A launch fails when a
        # route point stands inside a closed ring of player walls, so ring A's bench point next to the HQ.
        a_points = world_points(a_route, 'route_points')
        ringed = min(a_points, key=lambda p: (p.x - RING_NEAR_XY[0]) ** 2 + (p.y - RING_NEAR_XY[1]) ** 2)
        report['ringed_point'] = [round(ringed.x), round(ringed.y), round(ringed.z)]
        walls = [make_wall(actors, ringed, side) for side in range(4)]
        rebuild_nav()
        report['sealed'] = {'A main': reach(a_route, 'route_points'), 'B main': reach(b_route, 'route_points'),
                            'fallback': reach(a_route, 'fallback_route_points')}
        for wall in walls:
            actors.destroy_actor(wall)
        rebuild_nav()
        report['open_again'] = {'A main': reach(a_route, 'route_points'), 'B main': reach(b_route, 'route_points'),
                                'fallback': reach(a_route, 'fallback_route_points')}
        sealed, open_again = report['sealed'], report['open_again']
        expected = (not sealed['A main']['reached'] and sealed['B main']['reached'] and sealed['fallback']['reached']
                    and all(v['reached'] for v in open_again.values())
                    and not any(find('%s_%d' % (WALL_LABEL, side)) for side in range(4)))
        report['test_passed'] = expected
        if not expected:
            return report
        report['saved'] = bool(unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level())
    except Exception as error:
        report['error'] = repr(error)
    finally:
        with open(OUT, 'w') as handle:
            json.dump(report, handle, indent=1)


main()
