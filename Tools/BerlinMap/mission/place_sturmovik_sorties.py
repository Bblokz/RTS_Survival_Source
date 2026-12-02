"""Berlin boulevard Sturmovik sorties (2026-12-01): data asset + placed AEnemyRunwaySortieBase on Ger_Berlin.

One-shot run (from PowerShell, so /Game paths survive; -ExecCmds keeps the editor ticking, it quits itself):
    UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/GerMissions/Ger_Berlin
        -ExecCmds="py <this file>" -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -unattended -nullrhi
Env STURMOVIK_DRY_RUN=1 only measures and prints. Before saving it backs the umap up, rebuilds the navmesh
(saving mid-build drops the tiles) and refuses a save that shrinks the map by more than 5%.
Idempotent: reuses the asset and replaces an actor labelled BLV_SturmovikSorties.
"""
import os
import shutil
import time

import unreal

DRY_RUN = os.environ.get("STURMOVIK_DRY_RUN") == "1"
UMAP = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Berlin.umap"
BACKUP_DIR = "D:/UE5Projects/RTS_Survival/Saved/BerlinSturmovik/backup"

DA_DIR = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets"
DA_NAME = "DA_Berlin_SturmovikSorties"
LABEL = "BLV_SturmovikSorties"
FOLDER = "Berlin/POI_Boulevard"
IL2_CLASS = "/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/Sturmovic/Rus_Aircraft_Sturmovic.Rus_Aircraft_Sturmovic_C"

ROLL_START = unreal.Vector(-2210.0, -30170.0, -10.0)
LIFT_OFF = unreal.Vector(-2360.0, -14740.0, -60.0)
# The Gate centre (detail_gen GATE_C); the strip passes its west half.
GATE_Y = -8262.6
# Clearance over the highest obstacle on the climb (cm) and the cruise height above the ground at the end.
GATE_CLEARANCE = 1200.0
# The strafe aircraft cruise 26 m over their target (AircraftStrafeHeights::MinCruiseClearanceAboveTarget); higher, the
# hunt after the first run never found units in gun range (PIE 2026-12-01: 45 m, no hunting dives).
CRUISE_ABOVE_GROUND = 2600.0
# Level-off point this far past the Gate along the runway heading.
LEVEL_OFF_PAST_GATE = 9000.0


def trace_top_z(x, y):
    start = unreal.Vector(x, y, 60000.0)
    end = unreal.Vector(x, y, -20000.0)
    world = unreal.EditorLevelLibrary.get_editor_world()
    hit = unreal.SystemLibrary.line_trace_single(world, start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True,
                                                 [], unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return None
    blocking = hit.to_tuple()
    return blocking[4].z if blocking[0] else None


def heading():
    d = LIFT_OFF - ROLL_START
    d.z = 0.0
    return d.normal()


def point_on_heading(y_target):
    """World XY on the runway line at a given Y."""
    h = heading()
    t = (y_target - LIFT_OFF.y) / h.y
    return unreal.Vector(LIFT_OFF.x + h.x * t, LIFT_OFF.y + h.y * t, 0.0)


def gate_bounds_top():
    """Top of the Gate ruin's visible bounds: its collision hulls sit lower than the mesh."""
    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for actor in subsystem.get_all_level_actors():
        if actor.get_actor_label() == "POI_BrandenburgGateRuin":
            origin, extent = actor.get_actor_bounds(False)
            print("gate bounds origin %s extent %s" % (origin, extent))
            return origin.z + extent.z
    return -1e9


def highest_obstacle_on_climb():
    h = heading()
    best = -1e9
    best_at = None
    # Sample a 12 m wide band (wingspan ~14.6 m) from lift-off to 40 m past the Gate.
    y = LIFT_OFF.y
    while y <= GATE_Y + 4000.0:
        centre = point_on_heading(y)
        for side in (-750.0, -375.0, 0.0, 375.0, 750.0):
            px = centre.x + (-h.y) * side
            py = centre.y + h.x * side
            z = trace_top_z(px, py)
            if z is not None and z > best:
                best, best_at = z, (px, py)
        y += 200.0
    return best, best_at


def spawn(actor_class, location):
    """EditorActorSubsystem spawns crash a -nullrhi editor (viewport placement divides by zero)."""
    world = unreal.EditorLevelLibrary.get_editor_world()
    return unreal.MissionMapTestLibrary.map_test_spawn_actor(world, actor_class, location, unreal.Rotator(0, 0, 0))


def il2_pivot_height():
    cls = unreal.load_class(None, IL2_CLASS)
    actor = spawn(cls, unreal.Vector(0, 0, 50000))
    try:
        origin, extent = actor.get_actor_bounds(True)
        bottom = origin.z - extent.z
        return actor.get_actor_location().z - bottom
    finally:
        actor.destroy_actor()


def ensure_asset():
    path = DA_DIR + "/" + DA_NAME
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.EnemyRunwaySortieData)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(DA_NAME, DA_DIR, unreal.EnemyRunwaySortieData,
                                                                    factory)


def main():
    ground_end_xy = point_on_heading(GATE_Y + LEVEL_OFF_PAST_GATE)
    ground_end = trace_top_z(ground_end_xy.x, ground_end_xy.y) or 0.0
    top, top_at = highest_obstacle_on_climb()
    # Info only: the bounds top is the quadriga at the Gate's centre, ~24 m beside the strip; the band trace above
    # covers the wingspan along the real flight line.
    gate_bounds_top()
    gate_xy = point_on_heading(GATE_Y)
    gate_point = unreal.Vector(gate_xy.x, gate_xy.y, top + GATE_CLEARANCE)
    end_point = unreal.Vector(ground_end_xy.x, ground_end_xy.y,
                              max(ground_end + CRUISE_ABOVE_GROUND, gate_point.z + 600.0))
    pivot = il2_pivot_height()
    print("highest obstacle %.0f at %s; gate point %s; end %s; il2 pivot height %.1f" % (
        top, top_at, gate_point, end_point, pivot))
    if DRY_RUN:
        return

    data = ensure_asset()
    tuning = data.get_editor_property("take_off_tuning")
    tuning.set_editor_property("ground_pivot_height", round(pivot, 1))
    data.set_editor_property("take_off_tuning", tuning)
    unreal.EditorAssetLibrary.save_loaded_asset(data, False)

    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for actor in subsystem.get_all_level_actors():
        if actor.get_actor_label() == LABEL:
            subsystem.destroy_actor(actor)
    base = spawn(unreal.EnemyRunwaySortieBase, ROLL_START)
    base.set_actor_label(LABEL)
    base.set_folder_path(FOLDER)
    base.set_editor_property("sortie_id", "BoulevardSturmoviks")
    base.set_editor_property("sortie_data", data)
    base.set_editor_property("lift_off_point", LIFT_OFF - ROLL_START)
    base.set_editor_property("climb_out_points", [gate_point - ROLL_START, end_point - ROLL_START])
    print("placed %s at %s" % (LABEL, base.get_actor_location()))
    world = unreal.EditorLevelLibrary.get_editor_world()
    os.makedirs(BACKUP_DIR, exist_ok=True)
    size_before = os.path.getsize(UMAP)
    shutil.copy2(UMAP, os.path.join(BACKUP_DIR, "Ger_Berlin_%s.umap" % time.strftime("%Y%m%d_%H%M%S")))
    unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")
    unreal.EditorLoadingAndSavingUtils.save_map(world, world.get_path_name().split(".")[0])
    size_after = os.path.getsize(UMAP)
    print("map saved: %d -> %d bytes" % (size_before, size_after))
    if size_after < 0.95 * size_before:
        print("STURMOVIK_PLACE FAIL: map shrank, restore the backup in " + BACKUP_DIR)
        return
    print("STURMOVIK_PLACE OK")


# Spawning through the editor actor subsystem needs a viewport that has ticked (it divides by its size), so the
# work waits for some editor ticks, then quits the editor.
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
        print("STURMOVIK_PLACE FAIL: %s %s" % (error, traceback.format_exc()))
    unreal.SystemLibrary.quit_editor()


_STATE["handle"] = unreal.register_slate_post_tick_callback(_on_tick)
