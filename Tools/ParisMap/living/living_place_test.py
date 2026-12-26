"""Runs living_place.run on a mock of Paris in an empty, never saved world (headless editor, because a commandlet never
updates the physics scene and its rays hit nothing): slabs for the banks and the river bed,
real Berlin facades along the avenues, a ring for the Tower's first floor, a box for the Arc. Checks counts, seating and tags.

    sh living_place_test.sh
"""
import json
import math
import sys
import traceback

import unreal

TOOL = "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living"
if TOOL not in sys.path:
    sys.path.insert(0, TOOL)
import living_place as place      # noqa: E402

CUBE = unreal.load_asset("/Engine/BasicShapes/Cube")
RUIN = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_"


def log(*a):
    unreal.log("PARLIV " + " ".join(str(x) for x in a))


S = {"t": 0.0, "step": 0}


def tick(delta):
    S["t"] += delta
    try:
        if S["step"] == 0 and S["t"] > 8.0:
            S["step"] = 1
            S["spawn"], S["t"] = build(), 0.0
            S["step"] = 2
        elif S["step"] == 2 and S["t"] > 5.0:
            S["step"] = 3
            check(S["spawn"])
            unreal.SystemLibrary.quit_editor()
    except Exception:  # noqa: BLE001
        S["step"] = 9
        log("ERROR", traceback.format_exc())
        unreal.SystemLibrary.quit_editor()


def build():
    world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)

    def spawn(cls, location, rotation):
        actor = unreal.MissionMapTestLibrary.map_test_spawn_actor(world, cls, location, rotation)
        actor.set_actor_location_and_rotation(location, rotation, False, True)
        return actor

    def box(label, x0, x1, y0, y1, z0, z1):
        actor = spawn(unreal.StaticMeshActor, unreal.Vector((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), unreal.Rotator(0, 0, 0))
        actor.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        actor.static_mesh_component.set_static_mesh(CUBE)
        actor.static_mesh_component.set_collision_profile_name("BlockAll")
        actor.set_actor_scale3d(unreal.Vector((x1 - x0) / 100, (y1 - y0) / 100, (z1 - z0) / 100))
        actor.set_actor_label(label)
        return actor
    box("bank_n", 4200, 23000, -36000, 36000, -900, 0)
    box("bank_s", -23000, -3500, -36000, 36000, -900, 0)
    box("bed", -3500, 4200, -36000, 36000, -900, -480)
    for i, (x0, x1, y0, y1) in enumerate(((-11800, -10000, -8500, -1500), (-6600, -4800, -8500, -1500), (-10000, -6600, -8500, -6700), (-10000, -6600, -3300, -1500))):
        box("PAR_TOWER_Floor%d" % i, x0, x1, y0, y1, 1800, 1950)
    box("PAR_ARCINVALIDES_Arc", 14000 - 1350, 14000 + 1350, 2500 - 650, 2500 + 650, 0, 2800)
    layout = json.load(open(place.LAYOUT, encoding="utf-8"))
    paths = {p["id"]: p for p in layout["paths"]}
    pieces = ["B2_Facade2St_B", "B5_CornerL", "E1_CornerTower"]
    k = 0
    for name in ("champs", "stgermain", "kleber"):
        for x, y, heading in place.along(paths[name]["points"], 2600.0, 1800.0):
            px, py = place.side_point(x, y, heading, (1 if k % 2 else -1) * (paths[name]["width"] / 2 + 750))
            cls = unreal.EditorAssetLibrary.load_blueprint_class(RUIN + pieces[k % 3])
            a = spawn(cls, unreal.Vector(px, py, 0), unreal.Rotator(0, 0, heading + (0 if k % 4 < 2 else 90)))
            a.set_actor_label("PAR_HAUSSMANN_%02d" % k)
            k += 1
    return spawn


def check(spawn):
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    for round_ in (1, 2):
        counts = place.run(world, spawn)
        log("ROUND", round_, counts, "skipped", len(place.REPORT["skipped"]), "removed", place.REPORT["removed"])
    for line in place.REPORT["skipped"]:
        log("SKIP", line[:600])
    for p in place.REPORT["placed"]:
        if p["host"] or p["label"].split("_")[2] in ("Carousel", "MetroSign", "PigeonRow", "SludgeBubbles"):
            log("AT", p["label"], p["at"], p["yaw"], p["host"], p["why"])
    # a wall piece must touch its wall: a short ray from 60 cm out hits the host just behind the pivot
    actors = {a.get_actor_label(): a for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()}
    bad = 0
    for p in place.REPORT["placed"]:
        if p["host"] and ("Awning" in p["label"] or "Shutter" in p["label"]):
            a = actors[p["label"]]
            z = -12.0 if "Shutter" in p["label"] else 0.0
            f, at = a.get_actor_forward_vector(), a.get_actor_location()
            r = place.ray((at.x + f.x * 60, at.y + f.y * 60, at.z + z), (at.x - f.x * 60, at.y - f.y * 60, at.z + z))
            gap = None if r is None else r[3] - 60.0
            if gap is None or abs(gap) > 20:
                bad += 1
            log("WALL", p["label"], "gap cm", None if gap is None else round(gap, 1))
    hosts = sum(1 for a in actors.values() for t in a.get_editor_property("tags") if str(t).startswith("SpotHost_" + place.KEY))
    spots = sum(1 for a in actors.values() for t in a.get_editor_property("tags") if str(t).startswith("SpotOf_" + place.KEY))
    log("TAGS hosts", hosts, "spots", spots, "wall pieces off their wall", bad)


unreal.register_slate_post_tick_callback(tick)
