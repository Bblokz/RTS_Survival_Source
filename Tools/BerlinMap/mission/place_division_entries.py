"""Ger_Berlin division entry points (2026-12-08): two AMissionDivisionEntryPoint actors plus the mission manager's
DivisionEntrySettings (timing + editor test divisions).

- DIV_Entry_Reichstag: west flank of the Reichstag ruin (behind the Shield base), attack-moves round the ruin's south
  side, across the forecourt toward the Gate, where the enemy AI takes the units over.
- DIV_Entry_RailEast: beside the east rail line (RY_Rail_Main) just inside the east edge, follows the track west to
  the rail yard approach.

Run (headless, quits itself):  run_berlin_py.ps1 -Script <this file> -Tag DIVPLACE
Env DIVENTRY_DRY_RUN=1 traces every point and prints what it lands on, without placing or saving.
Idempotent: replaces actors with the same labels. Backs the umap up and refuses a save that shrinks it by >5%.
"""
import math
import os
import shutil
import time

import unreal

DRY_RUN = os.environ.get("DIVENTRY_DRY_RUN") == "1"
UMAP = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Berlin.umap"
BACKUP_DIR = "D:/UE5Projects/RTS_Survival/Saved/BerlinDivisionEntry/backup"
FOLDER = "Berlin/DivisionEntry"

# (label, entry label, order, spawn xy, yaw, waypoints xy)
ENTRIES = [
    ("DIV_Entry_Reichstag", "Reichstag", 0, (8100.0, -24000.0), 0.0,
     [(2500.0, -22500.0), (1500.0, -15500.0), (2500.0, -10500.0)]),
    ("DIV_Entry_RailEast", "East rail line", 1, (-10070.0, 46520.0), -63.4,
     [(-8796.0, 42025.0), (-5289.0, 36882.0), (-2580.0, 31282.0), (-1880.0, 25115.0)]),
]

# Seconds; the owner tunes these on BP_MissionManager (Mission|Division Entry).
FIRST_DIVISION_DELAY = 600.0
SECONDS_BETWEEN_DIVISIONS = 240.0


def out(text):
    print("DIVPLACE " + text)


def world():
    return unreal.EditorLevelLibrary.get_editor_world()


def trace(x, y):
    start = unreal.Vector(x, y, 60000.0)
    end = unreal.Vector(x, y, -20000.0)
    hit = unreal.SystemLibrary.line_trace_single(world(), start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True,
                                                 [], unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return None, "nothing"
    t = hit.to_tuple()
    if not t[0]:
        return None, "nothing"
    actor = t[9] if len(t) > 9 else None
    label = actor.get_actor_label() if actor else "?"
    return t[4].z, label


def report_points():
    ok = True
    for label, _, _, spawn, _, waypoints in ENTRIES:
        for name, (x, y) in [("spawn", spawn)] + [("wp%d" % i, p) for i, p in enumerate(waypoints)]:
            z, hit_label = trace(x, y)
            ground = "landscape" in hit_label.lower()
            ok = ok and z is not None
            out("%s %s (%.0f,%.0f) z=%s on %s%s" % (label, name, x, y, "none" if z is None else "%.0f" % z, hit_label,
                                                    "" if ground else "  <-- not landscape"))
    return ok


def make_division(division_type, vehicles, squads, name):
    army = unreal.WorldMissionEnemyArmy()
    army.set_editor_property("division_type", division_type)
    army.set_editor_property("vehicles", vehicles)
    army.set_editor_property("squads", squads)
    division = unreal.WorldMissionEnteringDivision()
    division.set_editor_property("display_name", name)
    division.set_editor_property("army", army)
    return division


def test_divisions():
    tank = unreal.TankSubtype
    squad = unreal.SquadSubtype
    return [
        make_division(unreal.WorldFieldDivisions.SOVIET_MEDIUM_ARMOR_DIVISION,
                      [tank.TANK_T34_76, tank.TANK_T34_76, tank.TANK_T34_85],
                      [squad.SQUAD_RUS_MOSIN, squad.SQUAD_RUS_MOSIN], "Test medium armour division"),
        make_division(unreal.WorldFieldDivisions.SOVIET_INFANTRY_DIVISION,
                      [tank.TANK_T26],
                      [squad.SQUAD_RUS_MOSIN, squad.SQUAD_RUS_MOSIN, squad.SQUAD_RUS_MOSIN], "Test infantry division"),
    ]


def spawn(actor_class, location, yaw):
    return unreal.MissionMapTestLibrary.map_test_spawn_actor(world(), actor_class, location, unreal.Rotator(0, 0, yaw))


def place_entries():
    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    labels = {entry[0] for entry in ENTRIES}
    for actor in subsystem.get_all_level_actors():
        if actor.get_actor_label() in labels:
            subsystem.destroy_actor(actor)
    for label, entry_label, order, (x, y), yaw, waypoints in ENTRIES:
        z, _ = trace(x, y)
        origin = unreal.Vector(x, y, (z or 0.0) + 20.0)
        actor = spawn(unreal.MissionDivisionEntryPoint, origin, yaw)
        actor.set_actor_label(label)
        actor.set_folder_path(FOLDER)
        actor.set_editor_property("entry_label", entry_label)
        actor.set_editor_property("entry_order", order)
        # Waypoints are local to the actor: undo its yaw.
        cos_yaw = math.cos(math.radians(-yaw))
        sin_yaw = math.sin(math.radians(-yaw))
        local = []
        for wx, wy in waypoints:
            wz, _ = trace(wx, wy)
            dx, dy, dz = wx - origin.x, wy - origin.y, (wz or 0.0) + 20.0 - origin.z
            local.append(unreal.Vector(cos_yaw * dx - sin_yaw * dy, sin_yaw * dx + cos_yaw * dy, dz))
        world_check = actor.get_actor_transform().transform_location(local[-1])
        out("%s last waypoint back to world: %.0f %.0f (want %.0f %.0f)" % (label, world_check.x, world_check.y,
                                                                            waypoints[-1][0], waypoints[-1][1]))
        actor.set_editor_property("waypoints", local)
        out("placed %s at %s waypoints=%d" % (label, actor.get_actor_location(), len(local)))


def set_manager_settings():
    managers = unreal.GameplayStatics.get_all_actors_of_class(world(), unreal.MissionManager)
    if len(managers) != 1:
        out("FAIL expected one mission manager, found %d" % len(managers))
        return False
    manager = managers[0]
    settings = manager.get_editor_property("division_entry_settings")
    settings.set_editor_property("enable_division_entries", True)
    settings.set_editor_property("first_division_delay_seconds", FIRST_DIVISION_DELAY)
    settings.set_editor_property("seconds_between_divisions", SECONDS_BETWEEN_DIVISIONS)
    settings.set_editor_property("editor_test_divisions", test_divisions())
    manager.set_editor_property("division_entry_settings", settings)
    out("manager %s settings set" % manager.get_actor_label())
    return True


def main():
    points_ok = report_points()
    if DRY_RUN:
        out("dry run, points_ok=%s" % points_ok)
        return
    place_entries()
    if not set_manager_settings():
        return
    os.makedirs(BACKUP_DIR, exist_ok=True)
    size_before = os.path.getsize(UMAP)
    shutil.copy2(UMAP, os.path.join(BACKUP_DIR, "Ger_Berlin_%s.umap" % time.strftime("%Y%m%d_%H%M%S")))
    # Opening the map starts a navmesh build; saving mid-build drops the tiles (73.6 -> 50.7 MB on 2026-12-08).
    # RebuildNavigation is the blocking build.
    unreal.SystemLibrary.execute_console_command(world(), "RebuildNavigation")
    unreal.EditorLoadingAndSavingUtils.save_map(world(), world().get_path_name().split(".")[0])
    size_after = os.path.getsize(UMAP)
    out("map saved: %d -> %d bytes" % (size_before, size_after))
    if size_after < 0.95 * size_before:
        out("FAIL map shrank, restore the backup in " + BACKUP_DIR)
        return
    out("OK")


WAIT_TICKS = 120
_STATE = {"ticks": 0, "handle": None}


def _on_tick(delta_seconds):
    _STATE["ticks"] += 1
    if _STATE["ticks"] < WAIT_TICKS:
        return
    unreal.unregister_slate_post_tick_callback(_STATE["handle"])
    try:
        main()
    except Exception as error:  # noqa: BLE001 - report and still quit the throwaway editor
        import traceback
        out("FAIL %s %s" % (error, traceback.format_exc()))
    out("DONE")
    unreal.SystemLibrary.quit_editor()


_STATE["handle"] = unreal.register_slate_post_tick_callback(_on_tick)
