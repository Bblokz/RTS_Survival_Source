"""Throwaway DebugGame-editor job (2026-12-01): re-place the Ore convoy routes with loop A's bench points kept out of the
HQ build radius (place_convoy_content.BENCH_A), move convoy 1's ambush hint onto A's first bench point, and prove a
walled base no longer stops A: with a 100 x 100 m ring of walls round the HQ, A's MAIN points must still reach Base B
(a detour, no fallback). The walls are removed and the navmesh rebuilt before the save.
Report: Saved/OreMountains/reroute/hq_ring.json. Launch like run_convoy_fallback_job.py (DebugGame editor, -nullrhi).
"""
import importlib
import json
import math
import sys

import unreal

sys.path.append('D:/UE5Projects/RTS_Survival/Source/Tools/OreMountainsMission')
OUT = 'D:/UE5Projects/RTS_Survival/Saved/OreMountains/reroute/hq_ring.json'
STAGE = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/OreMountains/Mission_Ore_Convoy1_FuelRun'
WALL_LABEL = 'ORE_TEST_WalledBase'
HQ_BUILD_RADIUS = 5695.0
RING_HALF = 5000.0                   # 100 x 100 m walled base round the HQ (its north wall stands on the rim)
WALL_THICK = 300.0
# Centred on the HQ's ground (z ~18 m), so it reaches from -17 m to +53 m: the north wall stands over the escarpment,
# and a 20 m wall there floated above the ramp and left a gap under it (first run, 2026-12-01).
WALL_HEIGHT = 7000.0


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def rebuild_nav():
    unreal.SystemLibrary.execute_console_command(world(), 'RebuildNavigation')


def world_points(route, prop):
    origin = route.get_actor_location()
    return [unreal.Vector(origin.x + p.x, origin.y + p.y, origin.z + p.z) for p in route.get_editor_property(prop)]


def reach(route, prop):
    built, reached = unreal.ConvoyRouteLibrary.build_navigable_route(route, world_points(route, prop), 800.0, 'test')
    points = built.get_editor_property('points')
    return {'reached': bool(reached), 'drive_m': round(unreal.ConvoyRouteLibrary.get_route_length(built) / 100.0),
            'path': [(round(p.x), round(p.y), round(p.z)) for p in points]}


def make_wall(actors, centre, side):
    """spawn_actor_from_class crashes under -nullrhi; duplicate an existing static mesh actor into one ring side."""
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


def find(label):
    for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        if actor.get_actor_label() == label:
            return actor
    return None


def set_hint(pcc):
    hint_xy = pcc.CONVOY1_AMBUSH_HINT_XY
    hint = unreal.Vector(hint_xy[0], hint_xy[1], round(pcc.ground_z(hint_xy[0], hint_xy[1])))
    unreal.get_default_object(unreal.load_asset(STAGE).generated_class()).set_editor_property('AmbushHintLocation', hint)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    manager = next(a for a in actors if a.get_class().get_name() == 'BP_MissionManager_C')
    manager.modify()
    for mission in manager.get_editor_property('missions'):
        if mission is not None and mission.get_class().get_name() == 'Mission_Ore_Convoy1_FuelRun_C':
            mission.set_editor_property('AmbushHintLocation', hint)
    return [hint.x, hint.y, hint.z]


def main():
    report = {'saved': False}
    try:
        import place_convoy_content as pcc
        importlib.reload(pcc)
        problems = pcc.run_routes_only()
        report['problems'] = problems
        report['log'] = list(pcc.REPORT)
        report['drive_paths'] = dict(pcc.DRIVE_PATHS)
        if problems:
            return report
        a_route, b_route = find('ORE_Convoy1'), find('ORE_Convoy2')
        hq = unreal.Vector(pcc.HQ_XY[0], pcc.HQ_XY[1], pcc.ground_z(*pcc.HQ_XY))
        a_points = world_points(a_route, 'route_points')
        report['a_points_in_hq_radius'] = sum(1 for p in a_points
                                              if math.hypot(p.x - hq.x, p.y - hq.y) < HQ_BUILD_RADIUS)
        report['a_closest_point_to_hq_m'] = round(min(math.hypot(p.x - hq.x, p.y - hq.y) for p in a_points) / 100.0)
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        walls = [make_wall(actors, hq, side) for side in range(4)]
        rebuild_nav()
        report['walled'] = {'A main': reach(a_route, 'route_points'), 'B main': reach(b_route, 'route_points'),
                            'fallback': reach(a_route, 'fallback_route_points')}
        for wall in walls:
            actors.destroy_actor(wall)
        rebuild_nav()
        report['open'] = {'A main': reach(a_route, 'route_points'), 'B main': reach(b_route, 'route_points'),
                          'fallback': reach(a_route, 'fallback_route_points')}
        walled, opened = report['walled'], report['open']
        report['test_passed'] = (report['a_points_in_hq_radius'] == 0 and walled['A main']['reached']
                                 and walled['B main']['reached'] and all(v['reached'] for v in opened.values())
                                 and not any(find('%s_%d' % (WALL_LABEL, side)) for side in range(4)))
        if not report['test_passed']:
            return report
        report['hint'] = set_hint(pcc)
        saved_level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
        saved_stage = unreal.EditorAssetLibrary.save_asset(STAGE, only_if_is_dirty=False)
        report['saved'] = bool(saved_level) and bool(saved_stage)
    except Exception as error:
        report['error'] = repr(error)
    finally:
        with open(OUT, 'w') as handle:
            json.dump(report, handle, indent=1)


main()
