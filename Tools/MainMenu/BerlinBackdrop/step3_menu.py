"""Step 3: the menu battles on the Berlin copy (open map). Re-runnable: replaces the arenas, vistas and director.

Arenas: chosen with arena_search.py (every slot on the heavy tank navmesh with nothing built on it, the lines joined
by a medium tank path); two per region, each region equally likely for the next battle.
Vistas: landmark camera moves searched here: arcs round each landmark and dollies along the streets, kept when the
camera stands free and sees its aim at every sample (the battle camera's own test), outer side preferred so the city
and not the map's edge lies behind the landmark."""
import math
import os
import random

import unreal

import sys

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/MainMenu/BerlinBackdrop")
import menu_pools  # noqa: E402
from menu_pools import get_prop, log, quiet_enemy_controller, set_prop, spawn_director  # noqa: E402,F401


SUBSYSTEM = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
WORLD = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
LABEL_PREFIXES = ("MenuArena_", "MenuVista_", "MenuBattleDirector")

STREET = dict(line_separation=5500.0, slot_spacing=1700.0, rank_spacing=1100.0, approach_distance=2400.0,
              reinforcement_depth=1800.0, max_ground_units_per_side=12, wave_vehicles_max=2,
              camera_distance=3600.0, camera_height=2300.0)
SQUARE = dict(line_separation=7000.0, slot_spacing=2300.0, rank_spacing=1300.0, approach_distance=2800.0,
              reinforcement_depth=2200.0, max_ground_units_per_side=14, camera_distance=4300.0, camera_height=2600.0)
# label, (x, y), yaw (German -> Soviet), settings, region
ARENAS = [
    ("MenuArena_ReichstagForecourt", (-2250, -16000), 90.0, STREET, "Reichstag"),
    ("MenuArena_ReichstagGate", (8000, -4750), 0.0, SQUARE, "Reichstag"),
    ("MenuArena_TiergartenColumn", (1000, -31500), 135.0, SQUARE, "Tiergarten"),
    ("MenuArena_TiergartenWoods", (-7500, -25000), 0.0, SQUARE, "Tiergarten"),
    ("MenuArena_FriedrichshainCrater", (15000, 42500), 0.0, SQUARE, "Friedrichshain"),
    ("MenuArena_FriedrichshainRuins", (9000, 39000), 30.0, STREET, "Friedrichshain"),
    ("MenuArena_StreetsAlexanderplatz", (11500, 28000), 165.0, SQUARE, "Streets"),
    ("MenuArena_StreetsCentralLane", (5000, 6000), 30.0, STREET, "Streets"),
    ("MenuArena_StreetsSouthLane", (-9000, 18000), 105.0, STREET, "Streets"),
]
OPENING_ARENA = "MenuArena_ReichstagForecourt"

# Landmarks: (region, name, centre, aim height, radii, heights). Arcs round them.
LANDMARKS = [
    ("Reichstag", "Reichstag", (8100, -15500), 1800.0, (16000.0, 20000.0), (2500.0, 4500.0)),
    ("Reichstag", "Gate", (0, -8300), 900.0, (7000.0, 9000.0), (900.0, 2000.0)),
    ("Tiergarten", "VictoryColumn", (-2200, -32000), 2600.0, (6500.0, 8500.0), (1200.0, 2600.0)),
    ("Tiergarten", "ZooTower", (-14625, -43889), 1500.0, (11000.0, 14000.0), (1800.0, 3400.0)),
    ("Friedrichshain", "FlakTower", (24430, 47082), 1500.0, (10000.0, 13000.0), (1800.0, 3400.0)),
    ("Friedrichshain", "StartCrater", (17340, 46585), 300.0, (5000.0, 7000.0), (1200.0, 2200.0)),
]
# Street dollies: (region, name, from, to) along a lane, camera low, looking down the street.
STREET_DOLLIES = [
    ("Streets", "Alexanderplatz", (9750, 37778), (11194, 26528)),
    ("Streets", "CentralLane", (7583, 13333), (3250, 5556)),
    ("Streets", "NorthLane", (18092, 23333), (16792, 10000)),
    ("Streets", "SouthLane", (-3792, 34444), (-2708, 24444)),
]
VISTAS_PER_LANDMARK = 1
VISTAS_PER_REGION_STREETS = 3


def clear_previous():
    for actor in SUBSYSTEM.get_all_level_actors():
        label = actor.get_actor_label()
        if label.startswith(LABEL_PREFIXES) or actor.get_class().get_name() in (
                "RTSMenuBattleArena", "RTSMenuBattleVista", "RTSMenuBattleDirector"):
            SUBSYSTEM.destroy_actor(actor)


def ground(x, y):
    hit = unreal.SystemLibrary.line_trace_single(WORLD, unreal.Vector(x, y, 1500), unreal.Vector(x, y, -3000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit is not None else 0.0


def ground_high(x, y):
    """Highest thing under a point (roofs count): the camera must stay above it."""
    hit = unreal.SystemLibrary.line_trace_single(WORLD, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -3000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit is not None else 0.0


OBJECTS = [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2]


def view_clear(cam, aim):
    """Stricter than the battle camera's test (ARTSMenuBattleCamera::GetIsViewClear): the camera stands 4 m free of
    anything, and a 2.5 m sphere swept 85 % of the way to the aim hits nothing, so no wreck or wall fills the frame."""
    if unreal.SystemLibrary.sphere_overlap_actors(WORLD, cam, 400.0, OBJECTS, None, []):
        return False
    end = unreal.Vector(cam.x + (aim.x - cam.x) * 0.85, cam.y + (aim.y - cam.y) * 0.85,
                        cam.z + (aim.z + 250.0 - cam.z) * 0.85)
    hit = unreal.SystemLibrary.sphere_trace_single_for_objects(WORLD, cam, end, 250.0, OBJECTS, False, [],
                                                               unreal.DrawDebugTrace.NONE, True)
    if hit is not None:
        return False
    # Wrecks and props that only block the visibility channel.
    hit = unreal.SystemLibrary.sphere_trace_single(WORLD, cam, end, 250.0, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                   False, [], unreal.DrawDebugTrace.NONE, True)
    return hit is None


def move_clear(cam_a, cam_b, aim_a, aim_b, samples=7):
    for i in range(samples):
        t = i / float(samples - 1)
        cam = unreal.Vector(cam_a.x + (cam_b.x - cam_a.x) * t, cam_a.y + (cam_b.y - cam_a.y) * t,
                            cam_a.z + (cam_b.z - cam_a.z) * t)
        aim = unreal.Vector(aim_a.x + (aim_b.x - aim_a.x) * t, aim_a.y + (aim_b.y - aim_a.y) * t,
                            aim_a.z + (aim_b.z - aim_a.z) * t)
        if abs(cam.x) > 30000 or abs(cam.y) > 56000 or cam.z < ground_high(cam.x, cam.y) + 300.0:
            return False
        if not view_clear(cam, aim):
            return False
    return True


def landmark_moves(centre, aim_height, radii, heights):
    gz = ground(*centre)
    aim = unreal.Vector(centre[0], centre[1], gz + aim_height)
    out_dir = (centre[0], centre[1])
    norm = math.hypot(*out_dir) or 1.0
    out_dir = (out_dir[0] / norm, out_dir[1] / norm)
    moves = []
    for start_deg in range(0, 360, 20):
        for radius in radii:
            for sweep in (28.0, -28.0):
                for h0, h1 in ((heights[0], heights[1]), (heights[1], heights[0] * 1.2)):
                    a0, a1 = math.radians(start_deg), math.radians(start_deg + sweep)
                    cam_a = unreal.Vector(centre[0] + math.cos(a0) * radius, centre[1] + math.sin(a0) * radius, gz + h0)
                    cam_b = unreal.Vector(centre[0] + math.cos(a1) * radius * 0.9,
                                          centre[1] + math.sin(a1) * radius * 0.9, gz + h1)
                    if not move_clear(cam_a, cam_b, aim, aim):
                        continue
                    mid = math.radians(start_deg + sweep * 0.5)
                    outward = math.cos(mid) * out_dir[0] + math.sin(mid) * out_dir[1]
                    moves.append((outward + random.random() * 0.3, cam_a, cam_b, aim, aim))
    moves.sort(key=lambda m: -m[0])
    return moves


def dolly_moves(p_from, p_to):
    dx, dy = p_to[0] - p_from[0], p_to[1] - p_from[1]
    length = math.hypot(dx, dy)
    d = (dx / length, dy / length)
    side = (-d[1], d[0])
    moves = []
    for offset in (0.0, 600.0, -600.0, 1200.0, -1200.0):
        for start in (0.0, 0.2, 0.4):
            for height in (700.0, 1100.0, 1600.0):
                a = (p_from[0] + dx * start + side[0] * offset, p_from[1] + dy * start + side[1] * offset)
                b = (a[0] + d[0] * 4500.0, a[1] + d[1] * 4500.0)
                cam_a = unreal.Vector(a[0], a[1], ground(*a) + height)
                cam_b = unreal.Vector(b[0], b[1], ground(*b) + height + 300.0)
                aim_a = unreal.Vector(a[0] + d[0] * 7000.0, a[1] + d[1] * 7000.0, ground(*a) + 300.0)
                aim_b = unreal.Vector(b[0] + d[0] * 7000.0, b[1] + d[1] * 7000.0, ground(*b) + 300.0)
                if move_clear(cam_a, cam_b, aim_a, aim_b):
                    moves.append((-abs(offset) / 1000.0 - height / 4000.0, cam_a, cam_b, aim_a, aim_b))
    moves.sort(key=lambda m: -m[0])
    return moves


def spawn_vista(label, region, move, fov, duration):
    _, cam_a, cam_b, aim_a, aim_b = move
    origin = unreal.Vector((aim_a.x + aim_b.x) * 0.5, (aim_a.y + aim_b.y) * 0.5, (aim_a.z + aim_b.z) * 0.5)
    vista = SUBSYSTEM.spawn_actor_from_class(unreal.RTSMenuBattleVista, origin, unreal.Rotator(0, 0, 0))
    vista.set_actor_label(label)
    rel = lambda v: unreal.Vector(v.x - origin.x, v.y - origin.y, v.z - origin.z)
    vista.set_editor_property("m_region", region)
    vista.set_editor_property("m_camera_start", rel(cam_a))
    vista.set_editor_property("m_camera_end", rel(cam_b))
    vista.set_editor_property("m_look_start", rel(aim_a))
    vista.set_editor_property("m_look_end", rel(aim_b))
    vista.set_editor_property("m_field_of_view", fov)
    vista.set_editor_property("m_duration_seconds", duration)
    log("vista %s region %s cam %s -> %s" % (label, region, cam_a, cam_b))
    return vista


def spawn_vistas():
    random.seed(7)
    count = 0
    for region, name, centre, aim_height, radii, heights in LANDMARKS:
        moves = landmark_moves(centre, aim_height, radii, heights)
        log("landmark %s: %d clear moves" % (name, len(moves)))
        for index, move in enumerate(moves[:VISTAS_PER_LANDMARK]):
            spawn_vista("MenuVista_%s_%d" % (name, index), region, move, 50.0, 7.5)
            count += 1
    for region, name, p_from, p_to in STREET_DOLLIES:
        moves = dolly_moves(p_from, p_to)
        log("street %s: %d clear moves" % (name, len(moves)))
        if moves:
            spawn_vista("MenuVista_Street%s" % name, region, moves[0], 60.0, 7.0)
            count += 1
    log("vistas placed %d" % count)


def spawn_berlin_arenas():
    arenas = {}
    for label, (x, y), yaw, overrides, region in ARENAS:
        arena = SUBSYSTEM.spawn_actor_from_class(unreal.RTSMenuBattleArena, unreal.Vector(x, y, ground(x, y)),
                                                 unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
        arena.set_actor_label(label)
        settings, name = get_prop(arena, ["m_settings", "M_Settings"])
        settings.set_editor_property("region", region)
        for key, value in overrides.items():
            settings.set_editor_property(key, value)
        set_prop(arena, [name], settings)
        arenas[label] = arena
        log("arena %s (%d, %d) yaw %.0f region %s" % (label, x, y, yaw, region))
    return arenas


def run():
    clear_previous()
    arenas = spawn_berlin_arenas()
    spawn_vistas()
    spawn_director(SUBSYSTEM, arenas[OPENING_ARENA])
    for actor in SUBSYSTEM.get_all_level_actors():
        if actor.get_class().get_name() == "RTSMenuBattleDirector":
            actor.set_actor_location(unreal.Vector(0, 0, 500), False, False)


run()
