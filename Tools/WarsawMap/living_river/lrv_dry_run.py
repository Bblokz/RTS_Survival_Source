"""Dry run of lrv_place.run on a private copy of Ger_Warschau (made and deleted by lrv_dry_run.sh). Never saves anything."""
import collections
import json
import sys
import traceback

import unreal

sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/living_river", "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain"]
import lrv_place as place      # noqa: E402

COPY = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingRiver/TMP_WarsawCopy"
S = {"t": 0.0, "step": 0}


def log(*a):
    unreal.log("WARLRV " + " ".join(str(x) for x in a))


def others(world):
    """Stands up the other packages from their placement.json (not their place.py: those may write their own reports), and River's quay."""
    import glob
    import warsaw_common as pc
    pc.without_graphics()
    pc.load_layout()
    done = {}
    here = {a.get_actor_label() for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()}
    for path in sorted(glob.glob("D:/UE5Projects/RTS_Survival/Saved/Warsaw/*/placement.json")):
        name, n, bad, classes = path.replace("\\", "/").split("/")[-2], 0, 0, {}
        data = json.load(open(path, encoding="utf-8-sig"))
        if any(q.startswith(data["prefix"]) for q in here):
            continue                                             # terrain has already put this package on the map
        for e in data.get("actors", []):
            try:
                base = e["class"].rsplit(".", 1)[0]
                if base not in classes:
                    classes[base] = unreal.EditorAssetLibrary.load_blueprint_class(base) if unreal.EditorAssetLibrary.does_asset_exist(base) else None
                x, y, z = (list(e["at"]) + [0.0])[:3]
                if e.get("ground"):
                    z = pc.ground_z(x, y) + float(e.get("dz", 0.0))
                pc.spawn(classes[base], x, y, z, e.get("yaw", 0.0), "OTHER_%s_%s" % (name, e["label"]), "Other", e.get("scale", 1.0))
                n += 1
            except Exception as error:  # noqa: BLE001
                bad += 1
                if bad == 1:
                    log("OTHER", name, e["label"], str(error)[:200])
        done[name] = (n, bad)
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        if any(a.get_actor_label().startswith("STAND_%s_" % k) for k in done):
            a.destroy_actor()
    return done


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

            log("others", others(world))

            def spawn(cls, at, rot):
                return unreal.MissionMapTestLibrary.map_test_spawn_actor(world, cls, at, rot)
            for turn in (1, 2):                                  # twice: the second run must remove what the first one made
                r = place.run(world, spawn, place.SAVED + "dry_run.json")
                log("RUN", turn, r["total"], json.dumps(r["counts"]), "removed", r["removed"], "things", r["things_seen"])
            for p in r["placed"]:
                if p["host"]:
                    log("HOST", p["label"], p["at"], p["yaw"], p["pitch"], p["host"])
            log("EMPTY before fill", r.get("empty_before_fill"), "after", r.get("empty_after_fill"))
            for k, v in r["coverage"].items():
                log("COVERAGE", k, json.dumps(v))
            for line in r["skipped"]:
                log("LEFT OUT", line[:400])
            unreal.SystemLibrary.quit_editor()
    except Exception:  # noqa: BLE001
        S["step"] = 9
        log("ERROR", traceback.format_exc())
        unreal.SystemLibrary.quit_editor()


unreal.register_slate_post_tick_callback(tick)
