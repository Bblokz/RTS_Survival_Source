"""Ger_Berlin: the burnt cars and trucks that were instanced decoration become scavengeable actors (owner 2026-12-24,
100-200 radixite each; classes from ../scavenge/berlin_scavcar_wreck_build.py, BerlinMissionScripting.md 19.1).

Every instance of the wreck meshes is replaced by an actor at exactly the instance's transform, then the instanced
actors are deleted. Two spots held two cars inside each other: only the larger one comes back (see STACKED_CM).

One-shot run (PowerShell, so /Game paths survive; the editor quits itself):
    UnrealEditor.exe RTS_Survival.uproject /Game/RTS_Survival/Maps/GerMissions/Ger_Berlin
        -ExecCmds="py <this file>" -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -unattended -nullrhi
Env CAR_WRECKS_DRY_RUN=1 swaps and probes but saves nothing. It probes every enemy route and the designed gaps before
and after, and refuses to save when a route or gap got worse, a wreck is off its place, or the counts are not the ones
below. The umap is backed up first (git does not hold the current version: skip-worktree). Prints CAR_WRECKS OK / FAIL.
"""
import contextlib
import io
import os
import shutil
import sys
import time
import traceback

import unreal

DRY_RUN = os.environ.get("CAR_WRECKS_DRY_RUN") == "1"
PROJECT = "D:/UE5Projects/RTS_Survival/"
UMAP = PROJECT + "Content/RTS_Survival/Maps/GerMissions/Ger_Berlin.umap"
BACKUP_DIR = PROJECT + "Saved/BerlinCarWrecks/backup"
TOOLS = PROJECT + "Source/Tools/BerlinMap"
CLASS_PATH = "/Game/RTS_Survival/Blueprints/Environment/Berlin/ScavengeCars/BP_Berlin_ScavCarWreck_"
TRUCK_MESH = "SM_FL_ConvoyC_Truck1"
EXPECTED_CARS, EXPECTED_TRUCKS, EXPECTED_STACKED = 45, 2, 2
STACKED_CM = 100.0
MAX_OFFSET_CM = 0.5
MIN_SIZE_FACTOR = 0.95
NAV_QUIET_SECONDS = 20.0
NAV_TIMEOUT_SECONDS = 1500.0

EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def editor_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def wreck_type(mesh):
    name = mesh.get_name() if mesh else ""
    if name == TRUCK_MESH:
        return "Truck"
    if name.startswith("SM_OldCar_") and name.endswith("_Wreck"):
        return name[len("SM_OldCar_"):-len("_Wreck")]
    return None


def read_instances():
    """[(type, transform, folder)], and the instanced actors they come from."""
    found, sources = [], []
    for actor in EAS.get_all_level_actors():
        components = actor.get_components_by_class(unreal.InstancedStaticMeshComponent)
        kinds = [wreck_type(c.get_editor_property("static_mesh")) for c in components]
        if not any(kinds):
            continue
        if len(components) != 1:
            raise RuntimeError("%s has %d instanced components" % (actor.get_actor_label(), len(components)))
        sources.append(actor)
        for index in range(components[0].get_instance_count()):
            transform = components[0].get_instance_transform(index, True)
            found.append((kinds[0], transform, actor.get_folder_path()))
    return found, sources


def volume(kind):
    box = CLASSES[kind][1].get_bounding_box()
    size = box.max - box.min
    return size.x * size.y * size.z


def drop_stacked(found):
    kept = []
    for item in sorted(found, key=lambda entry: -volume(entry[0])):
        twin = next((k for k in kept if (k[1].translation - item[1].translation).length() < STACKED_CM), None)
        if twin:
            print("stacked: %s inside %s at %s, not brought back" % (item[0], twin[0], item[1].translation.to_tuple()))
            continue
        kept.append(item)
    return kept


CLASSES = {}


def load_classes(kinds):
    for kind in kinds:
        cls = unreal.EditorAssetLibrary.load_blueprint_class(CLASS_PATH + kind)
        mesh = unreal.load_asset(("/Game/RTS_Survival/Blueprints/Environment/FrozenLake/BurntConvoy/Meshes/" + TRUCK_MESH)
                                 if kind == "Truck" else
                                 "/Game/RTS_Survival/Blueprints/Environment/Props/OldCars/Meshes/SM_OldCar_%s_Wreck" % kind)
        if cls is None or mesh is None:
            raise RuntimeError("missing class or mesh for " + kind)
        CLASSES[kind] = (cls, mesh)


def swap():
    found, sources = read_instances()
    load_classes({kind for kind, _, _ in found})
    trucks = sum(1 for kind, _, _ in found if kind == "Truck")
    print("instances: %d cars, %d trucks in %d actors" % (len(found) - trucks, trucks, len(sources)))
    if (len(found) - trucks, trucks) != (EXPECTED_CARS, EXPECTED_TRUCKS):
        raise RuntimeError("the map is not the one this script was written for")
    kept = drop_stacked(found)
    if len(found) - len(kept) != EXPECTED_STACKED:
        raise RuntimeError("%d stacked wrecks" % (len(found) - len(kept)))
    counters, worst = {}, 0.0
    for kind, transform, folder in kept:
        # EditorActorSubsystem spawns crash a -nullrhi editor.
        actor = unreal.MissionMapTestLibrary.map_test_spawn_actor(
            editor_world(), CLASSES[kind][0], transform.translation, transform.rotation.rotator())
        if actor is None:
            raise RuntimeError("spawn failed: " + kind)
        actor.set_actor_transform(transform, False, True)
        counters[kind] = counters.get(kind, 0) + 1
        actor.set_actor_label("ScavWreck_%s_%02d" % (kind, counters[kind]))
        actor.set_folder_path(folder)
        body = next(c for c in actor.get_components_by_class(unreal.StaticMeshComponent)
                    if c.get_editor_property("static_mesh") == CLASSES[kind][1])
        world_transform = body.get_world_transform()
        for corner in (unreal.Vector(0, 0, 0), unreal.Vector(250, 0, 0), unreal.Vector(0, 100, 150)):
            offset = (world_transform.transform_location(corner) - transform.transform_location(corner)).length()
            worst = max(worst, offset)
        if kind != "Truck":
            data = list(body.get_editor_property("custom_primitive_data").get_editor_property("data"))
            if len(data) < 13 or data[12] != 1.0 or data[11] != 1.0:
                raise RuntimeError("%s is not burnt: %s" % (actor.get_actor_label(), data))
    for source in sources:
        EAS.destroy_actor(source)
    left, _ = read_instances()
    print("placed %s, worst offset %.3f cm, instances left %d" % (counters, worst, len(left)))
    if worst > MAX_OFFSET_CM or left:
        raise RuntimeError("wrecks are not where the instances were")


def route_problems():
    """{key: text} of alarm_route_probe.py (its own json is left alone) and berlin_nav_check.py."""
    problems = {}
    with open(TOOLS + "/mission/alarm_route_probe.py", encoding="utf-8") as handle:
        source = handle.read().replace("Saved/BerlinAlarm/route_probe.json", "Saved/BerlinCarWrecks/route_probe.json")
    namespace = {"__name__": "route_probe"}
    with contextlib.redirect_stdout(io.StringIO()):
        exec(compile(source, "alarm_route_probe", "exec"), namespace)
    for line in namespace["PROBLEMS"]:
        head, _, status = line.rpartition(": ")
        problems[head + (" detour" if status.startswith("detour") else "")] = line
    for path in (TOOLS, TOOLS + "/mission"):
        if path not in sys.path:
            sys.path.append(path)
    import berlin_nav_check
    with contextlib.redirect_stdout(io.StringIO()):
        nav = berlin_nav_check.run()
    for line in nav or []:
        problems["nav " + line] = line
    print("routes: %d legs, %d problems; nav check: %s problems" % (
        len(namespace["RESULTS"]), len(namespace["PROBLEMS"]), "?" if nav is None else len(nav)))
    return problems


def save():
    os.makedirs(BACKUP_DIR, exist_ok=True)
    before = os.path.getsize(UMAP)
    backup = os.path.join(BACKUP_DIR, "Ger_Berlin_%s.umap" % time.strftime("%Y%m%d_%H%M%S"))
    shutil.copy2(UMAP, backup)
    world = editor_world()
    saved = unreal.EditorLoadingAndSavingUtils.save_map(world, world.get_path_name().split(".")[0])
    after = os.path.getsize(UMAP)
    print("map saved=%s %d -> %d bytes, backup %s" % (saved, before, after, backup))
    if not saved or after < MIN_SIZE_FACTOR * before:
        raise RuntimeError("bad save, restore the backup")


STATE = {"handle": None, "t0": time.time(), "quiet_since": None, "ticks": 0, "stage": "load", "before": None, "busy": False}


def nav_ready():
    now = time.time()
    if unreal.NavigationSystemV1.is_navigation_being_built(editor_world()):
        STATE["quiet_since"] = None
    elif STATE["quiet_since"] is None:
        STATE["quiet_since"] = now
    if now - STATE["t0"] > NAV_TIMEOUT_SECONDS:
        raise RuntimeError("nav never finished")
    return STATE["quiet_since"] is not None and now - STATE["quiet_since"] > NAV_QUIET_SECONDS


def step():
    """True when done. load -> (nav quiet) probe, swap, rebuild -> (nav quiet) probe, save."""
    if not nav_ready():
        return False
    print("%s: nav quiet after %.0f s" % (STATE["stage"], time.time() - STATE["t0"]))
    if STATE["stage"] == "load":
        if editor_world().get_name() != "Ger_Berlin":
            raise RuntimeError("wrong map: " + editor_world().get_name())
        os.makedirs(PROJECT + "Saved/BerlinCarWrecks", exist_ok=True)
        STATE["before"] = route_problems()
        swap()
        unreal.SystemLibrary.execute_console_command(editor_world(), "RebuildNavigation")
        STATE.update(stage="swapped", t0=time.time(), quiet_since=None)
        return False
    after = route_problems()
    worse = [text for key, text in after.items() if key not in STATE["before"]]
    gone = [text for key, text in STATE["before"].items() if key not in after]
    for text in worse:
        print("  NEW PROBLEM " + text)
    for text in gone:
        print("  solved " + text)
    if worse:
        raise RuntimeError("%d routes or gaps changed, nothing saved" % len(worse))
    if DRY_RUN:
        print("dry run, nothing saved")
    else:
        save()
    print("CAR_WRECKS OK")
    return True


def on_tick(_delta):
    STATE["ticks"] += 1
    # Saving a map ticks Slate: without the busy flag the last step starts a second time inside its own save.
    if STATE["ticks"] < 60 or STATE["busy"]:
        return
    STATE["busy"] = True
    try:
        if not step():
            STATE["busy"] = False
            return
    except Exception as error:  # noqa: BLE001 - report and still quit the throwaway editor
        print("CAR_WRECKS FAIL: %s %s" % (error, traceback.format_exc()))
    unreal.unregister_slate_post_tick_callback(STATE["handle"])
    unreal.SystemLibrary.quit_editor()


STATE["handle"] = unreal.register_slate_post_tick_callback(on_tick)
