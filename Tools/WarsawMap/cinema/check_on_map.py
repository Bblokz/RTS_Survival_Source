"""Runs inside Unreal: measures every camera pose of the films on the real map. Read only.

    bash run_ue.sh check_on_map.py

Needs Saved/Warsaw/cinema/poses.json from check_cinema.py. Another map for a dry run: WARSAW_CINEMA_MAP=/Game/... .
Problems: no ground under the camera, camera less than 15 m above the ground, closer than 3 m to a building, focus more than 3 m off the ground,
view of the focus blocked, an anchor of the lines or stages missing. Report: Saved/Warsaw/cinema/on_map.json.
It also writes surface.json: what lies on top every 2 m of the play area. preview.py and check_surface.py work on that without Unreal.
"""
import json
import os

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/cinema/"
MAP = os.environ.get("WARSAW_CINEMA_MAP", "/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau")
LOWEST, CLEAR, FOCUS_OFF, NEAR_FOCUS = 1500.0, 300.0, 300.0, 1500.0
SYSTEM = unreal.SystemLibrary
STEP, HALF = 200, (31000, 37500)
IGNORED = (unreal.Volume, unreal.LandscapeProxy, unreal.Info)


def trace(world, start, end, ignore=()):
    hit = SYSTEM.line_trace_single(world, start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, list(ignore),
                                   unreal.DrawDebugTrace.NONE, True)
    row = hit.to_tuple() if hit else None
    return (row[4], row[9]) if row and row[0] else (None, None)


def ground_height(world, x, y):
    """Height of the landscape, looking through everything that stands on it."""
    ignore, start = [], unreal.Vector(x, y, 60000)
    for _ in range(12):
        place, actor = trace(world, start, unreal.Vector(x, y, -20000), ignore)
        if place is None or isinstance(actor, unreal.LandscapeProxy):
            return place.z if place else None
        ignore.append(actor)
    return None


def surface(world):
    """Height and actor on top of every grid point; rows go from south to north, each from west to east."""
    names, heights, owners = {}, [], []
    for x in range(-HALF[0], HALF[0] + 1, STEP):
        for y in range(-HALF[1], HALF[1] + 1, STEP):
            place, actor = trace(world, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -5000))
            heights.append(round(place.z) if place else -9999)
            owners.append(names.setdefault(actor.get_actor_label() if actor else "", len(names)))
    with open(OUT + "surface.json", "w", encoding="utf-8") as file:
        json.dump({"map": MAP, "step": STEP, "half": HALF, "names": list(names), "heights": heights, "owners": owners}, file)


def anchors():
    with open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/cinema/lines.json", encoding="utf-8") as file:
        wanted = {row["definition"]["MapAnchor"] for row in json.load(file)["entries"]} - {None}
    found, places = {}, {}
    for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        at = [round(v) for v in actor.get_actor_location().to_tuple()]
        for tag in actor.tags:
            if str(tag).startswith("WAR_"):
                found.setdefault(str(tag), []).append([actor.get_actor_label(), at])
        if actor.get_actor_label().startswith("MARK_"):
            places[actor.get_actor_label()] = at
    return sorted(wanted - set(found)), found, places


def main():
    with open(OUT + "poses.json", encoding="utf-8") as file:
        poses = json.load(file)
    report = {"map": MAP, "poses": len(poses), "problems": [], "measured": 0}
    if not unreal.EditorLoadingAndSavingUtils.load_map(MAP):
        report["problems"].append("the map does not load")
        poses = []
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if poses:
        report["anchors_missing"], report["anchors"], report["marks"] = anchors()
        surface(world)
    for row in poses:
        eye, focus = unreal.Vector(*row["eye"]), unreal.Vector(*row["focus"])
        low, aim = ground_height(world, eye.x, eye.y), ground_height(world, focus.x, focus.y)
        if low is None or aim is None:
            report["problems"].append(row["at"] + ": no ground under the camera or the focus")
            continue
        report["measured"] += 1
        if eye.z - low < LOWEST:
            report["problems"].append(f"{row['at']}: camera {eye.z - low:.0f} cm above the ground")
        if abs(focus.z - aim) > FOCUS_OFF:
            report["problems"].append(f"{row['at']}: focus {focus.z - aim:.0f} cm off the ground")
        near = SYSTEM.sphere_overlap_actors(world, eye, CLEAR, [], unreal.Actor, []) or []
        solid = [actor.get_actor_label() for actor in near if not isinstance(actor, IGNORED)]
        if solid:
            report["problems"].append(f"{row['at']}: camera inside or beside {solid[:3]}")
        place, actor = trace(world, eye, focus)
        if place and (place - focus).length() > NEAR_FOCUS:
            report["problems"].append(f"{row['at']}: view blocked by {actor.get_actor_label() if actor else '?'}"
                                      f" at {[round(v) for v in place.to_tuple()]}")
    with open(OUT + "on_map.json", "w", encoding="utf-8") as file:
        json.dump(report, file, indent=1)
    unreal.log_warning(f"[WarsawCinema] {report['measured']}/{report['poses']} poses measured, {len(report['problems'])} problems")


main()
