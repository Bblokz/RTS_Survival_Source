"""Dry run of living_place.run on a private copy of Coop_Paris (made and deleted by living_dry_run.sh). Never saves anything."""
import collections
import json
import sys
import traceback

import unreal

TOOL = "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living"
for folder in (TOOL, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain"):
    if folder not in sys.path:
        sys.path.insert(0, folder)
import living_place as place      # noqa: E402

COPY = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living/TMP_ParisCopy"
place.OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living/dry_run.json"
S = {"t": 0.0, "step": 0}


def log(*a):
    unreal.log("PARLIV " + " ".join(str(x) for x in a))


def tick(delta):
    S["t"] += delta
    try:
        if S["step"] == 0 and S["t"] > 6.0:
            S["step"] = 1
            unreal.EditorLoadingAndSavingUtils.load_map(COPY)
            S["t"], S["step"] = 0.0, 2
        elif S["step"] == 2 and S["t"] > 8.0:
            S["step"] = 3
            world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
            log("map", world.get_path_name(), "actors", len(actors))
            log("prefixes", dict(collections.Counter("_".join(a.get_actor_label().split("_")[:2]) for a in actors).most_common(40)))
            try:
                import paris_common as pc
                pc.load_layout()
            except Exception as error:  # noqa: BLE001
                log("no terrain layout:", error)

            def spawn(cls, location, rotation):
                return unreal.MissionMapTestLibrary.map_test_spawn_actor(world, cls, location, rotation)
            log("COUNTS", place.run(world, spawn), "sludge", place.REPORT.get("sludge"), "obstacles", place.REPORT.get("obstacles"))
            for line in place.REPORT["skipped"]:
                log("SKIP", line[:500])
            for p in place.REPORT["placed"]:
                log("AT", p["label"], p["at"], p["yaw"], p["host"] or "", p["why"], p["nearest"] or "")
            unreal.SystemLibrary.quit_editor()
    except Exception:  # noqa: BLE001
        S["step"] = 9
        log("ERROR", traceback.format_exc())
        unreal.SystemLibrary.quit_editor()


unreal.register_slate_post_tick_callback(tick)
