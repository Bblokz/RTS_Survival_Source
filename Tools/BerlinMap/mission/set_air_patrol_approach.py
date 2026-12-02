"""Berlin air patrol: cargo planes fly in from a fixed bearing so they never cross the German start base.

Run through berlin_editor_server (berlin_cmd.py this_file). Sets DA_Berlin_AirPatrols bUseFixedApproach +
ApproachFromYaw, saves only that asset, and prints a static clearance check: for every pad the edge point the C++
builds (UGA_AircraftDrop::BuildFixedApproachEdgeLocation -> UGlobalAbilitiesManager::GetStraightFlightSpawnLocation:
walk back from the pad to the fog-manager map edge + 2000 cm), and the least 2D distance from the HQ to each
edge->pad leg (in and out use the same leg). Set APPLY = False for a dry run.
"""
import math

import unreal

APPLY = globals().get("APPLY_OVERRIDE", True)
APPROACH_FROM_YAW = globals().get("YAW_OVERRIDE", 180.0)
DA_PATH = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/DA_Berlin_AirPatrols"
ARRIVAL_PATH = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/DA_Berlin_ArrivalForce"
MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin"
MARGIN_OUTSIDE_MAP = 2000.0
SPACING = 450.0  # AircraftDropSpacing, sideways per extra plane of one pad
MAX_PLANES_PER_PAD = 3


def seg_dist(p, a, b):
    ax, ay = a
    bx, by = b
    px, py = p
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(px - (ax + t * dx), py - (ay + t * dy))


def edge_point(pad, from_dir, centre, extent, index):
    flight = (-from_dir[0], -from_dir[1])
    rel = (pad[0] - centre[0], pad[1] - centre[1])
    dists = []
    for pos, back in ((rel[0], -flight[0]), (rel[1], -flight[1])):
        if abs(back) < 1e-6:
            dists.append(float("inf"))
            continue
        edge = extent if back > 0 else -extent
        dists.append(max(0.0, (edge - pos) / back))
    dist = min(dists) + MARGIN_OUTSIDE_MAP
    side = (-from_dir[1], from_dir[0])
    return (pad[0] - flight[0] * dist + side[0] * SPACING * index,
            pad[1] - flight[1] * dist + side[1] * SPACING * index)


world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if not world or "Ger_Berlin" not in world.get_path_name():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP_PATH)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
base = fow = None
for actor in eas.get_all_level_actors():
    cls = actor.get_class().get_name()
    if cls == "EnemyAirPatrolBase" and actor.get_actor_label() == "AirPatrol_South":
        base = actor
    elif "FogOfWar_Manager" in cls:
        fow = actor
centre = fow.get_actor_location()
extent = fow.get_editor_property("MapExtent")
hq = unreal.load_asset(ARRIVAL_PATH).get_editor_property("HQLocation")
origin = base.get_actor_location()
pads = [(origin.x + p.x, origin.y + p.y) for p in base.get_editor_property("LandingPoints")]

yaw = math.radians(APPROACH_FROM_YAW)
from_dir = (math.cos(yaw), math.sin(yaw))
print("approach from yaw %.1f, map centre (%.0f, %.0f) extent %.0f, HQ (%.0f, %.0f)" % (
    APPROACH_FROM_YAW, centre.x, centre.y, extent, hq.x, hq.y))
worst = float("inf")
for index, pad in enumerate(pads):
    for plane in range(MAX_PLANES_PER_PAD):
        edge = edge_point(pad, from_dir, (centre.x, centre.y), extent, plane)
        d = seg_dist((hq.x, hq.y), edge, pad)
        worst = min(worst, d)
        if plane == 0:
            print("pad %d (%.0f, %.0f): edge (%.0f, %.0f), leg %.0f m, HQ clearance %.0f m" % (
                index + 1, pad[0], pad[1], edge[0], edge[1], math.hypot(edge[0] - pad[0], edge[1] - pad[1]) / 100,
                d / 100))
print("worst HQ clearance over all legs: %.0f m" % (worst / 100))

# The old behaviour for comparison: random point on the enemy edge line beyond the enemy controller.
enemy = [a for a in eas.get_all_level_actors() if "EnemyController" in a.get_class().get_name()][0]
override = enemy.get_editor_property("OverrideEnemyStartPosition")
start = enemy.get_actor_location() if (abs(override.x) + abs(override.y)) < 1 else override
dx, dy = start.x - centre.x, start.y - centre.y
n = math.hypot(dx, dy)
dx, dy = dx / n, dy / n
edge_centre = (centre.x + dx * extent, centre.y + dy * extent)
perp = (-dy, dx)
old_worst = float("inf")
for k in range(21):
    t = -extent / 2 + extent * k / 20
    e = (edge_centre[0] + perp[0] * t, edge_centre[1] + perp[1] * t)
    for pad in pads:
        old_worst = min(old_worst, seg_dist((hq.x, hq.y), e, pad))
print("old random edge: centre (%.0f, %.0f), +/- %.0f along it; worst HQ clearance %.0f m" % (
    edge_centre[0], edge_centre[1], extent / 2, old_worst / 100))

if APPLY:
    data = unreal.load_asset(DA_PATH)
    data.set_editor_property("bUseFixedApproach", True)
    data.set_editor_property("ApproachFromYaw", APPROACH_FROM_YAW)
    print("saved", unreal.EditorAssetLibrary.save_loaded_asset(data, only_if_is_dirty=False))
    check = unreal.load_asset(DA_PATH)
    print("asset now: bUseFixedApproach=%s ApproachFromYaw=%s" % (
        check.get_editor_property("bUseFixedApproach"), check.get_editor_property("ApproachFromYaw")))
