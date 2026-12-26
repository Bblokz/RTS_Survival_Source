"""Saves a copy of Coop_Paris as UnitTests/UT_CoopParis with the mission's own actors in it. Coop_Paris is only read.

    bash test_map.sh

PARIS_SKIP=Manager leaves an actor out; the match makes its own manager when the map has none.
Play it with run_case.sh <case> test. Run it again whenever the real map or placement.json has changed.
"""
import json
import os

import unreal

SOURCE = "/Game/RTS_Survival/Maps/COOP/Coop_Paris"
STREETS = "D:/UE5Projects/RTS_Survival/Saved/Paris/streets/placement.json"
COPY = "/Game/RTS_Survival/Maps/UnitTests/UT_CoopParis"
PLACEMENT = "D:/UE5Projects/RTS_Survival/Saved/Paris/mission/placement.json"
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
E = unreal.EditorAssetLibrary
L = unreal.EditorLoadingAndSavingUtils


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def log(text):
    unreal.log_warning("PARIS_TESTMAP " + str(text))


def ground(x, y):
    height = unreal.CoopBerlinAuthoring.ground_height(world(), unreal.Vector2D(x, y))
    return height[0] if isinstance(height, tuple) else height


def load_kind(path):
    return unreal.load_class(None, path)


def place(data):
    for actor in ACTORS.get_all_level_actors():
        if actor.get_actor_label().startswith(data["prefix"]):
            ACTORS.destroy_actor(actor)
    placed = 0
    for row in data["actors"]:
        if os.environ.get("PARIS_SKIP") and row["label"].endswith(os.environ["PARIS_SKIP"]):
            continue
        kind = load_kind(row["class"])
        if kind is None:
            log("problem: no class " + row["class"])
            continue
        x, y, z = row["at"]
        if row["ground"]:
            # The same rule as the importer of the real map: a deep height is the river bed's own.
            z = ground(x, y) + (z if z > -100.0 else 0.0)
        actor = ACTORS.spawn_actor_from_class(kind, unreal.Vector(x, y, z), unreal.Rotator(0, 0, row["yaw"]))
        actor.set_actor_label(row["label"])
        for name, value in row["props"].items():
            actor.set_editor_property(name, value)
        placed += 1
        log("%s at %.0f %.0f %.0f tags=%s" % (row["label"], x, y, z, [str(t) for t in actor.tags]))
    return placed


def main():
    if E.does_asset_exist(COPY):
        # Loading the old copy first would keep the name in memory; the new save simply replaces the file.
        log("replacing the old copy")
    L.load_map(SOURCE)
    if world().get_path_name().split(".")[0] != SOURCE:
        log("FAILED: Coop_Paris did not open")
        return
    kinds = {}
    for actor in ACTORS.get_all_level_actors():
        name = actor.get_class().get_name()
        kinds[name] = kinds.get(name, 0) + 1
    log("actors %d, starts %d, navmesh %d, resources %d" % (
        sum(kinds.values()), kinds.get("PlayerStart", 0), kinds.get("RecastNavMesh", 0),
        sum(n for k, n in kinds.items() if "Resource_" in k)))
    with open(PLACEMENT, encoding="utf-8") as handle:
        placed = place(json.load(handle))
    if not any(isinstance(actor, unreal.ParisMetroStation) for actor in ACTORS.get_all_level_actors()):
        with open(STREETS, encoding="utf-8") as handle:
            station = [row for row in json.load(handle)["actors"] if row["label"] == "MetroStation"]
        placed += place({"prefix": "PAR_STREETS_", "actors": station})
    saved = L.save_map(world(), COPY)
    log("%s placed %d, open map is now %s" % ("ok" if saved else "FAILED to save", placed, world().get_path_name()))


main()
