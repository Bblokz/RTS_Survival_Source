"""In the running game, for cost.sh: `py cost_game.py 1` sets all living things as placed.json has them, `py cost_game.py 0` takes them away.
Everything lit and running, trains on their rings: the dearest case. Without the hosts (their Blueprints are not in the map yet)."""
import json
import math
import sys
import time

import unreal as u

HOME = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Living/BP_VEL_LIV_"
STORE = sys.modules.setdefault("vel_cost_store", type(sys)("vel_cost_store"))


def world():
    ed = u.get_editor_subsystem(u.UnrealEditorSubsystem) if hasattr(u, "UnrealEditorSubsystem") else None
    w = ed.get_game_world() if ed else None
    if w:
        return w
    return next(x for x in u.ObjectIterator(u.PlayerController) if x.get_world() and not x.get_name().startswith("Default__")).get_world()


def put(w):
    placed = json.load(open("V:/RR_Velbert/living/placed.json"))["placed"]
    rings = {i["label"]: i for i in json.load(open("V:/RR_Velbert/living/plan.json"))["items"] if i["kind"] == "Train"}
    out, classes = [], getattr(STORE, "classes", {})
    for p in placed:
        kind = p["label"].split("_")[2]
        if kind not in classes:
            classes[kind] = u.load_object(None, HOME + kind + ".BP_VEL_LIV_%s_C" % kind)
        t = u.Transform(u.Vector(*p["at"]), u.Rotator(0, 0, p["yaw"]), u.Vector(1, 1, 1))
        a = u.GameplayStatics.begin_deferred_actor_spawn_from_class(w, classes[kind], t, u.SpawnActorCollisionHandlingMethod.ALWAYS_SPAWN)
        if kind == "Train":
            i = rings[p["label"]]
            a.set_editor_property("ring_points", [u.Vector(q[0], q[1], 0.0) for q in i["ring"]])
            a.set_editor_property("start_distance", float(i["start"]))
            a.set_editor_property("derail_distance", 1.0e9)
        u.GameplayStatics.finish_spawning_actor(a, t)
        if kind == "Train":
            a.set_velbert_state(1, True)
        out.append(a)
    STORE.classes = classes
    return out


def main(on):
    have, t0 = getattr(STORE, "actors", []), time.time()
    if on and not have:
        STORE.actors = put(world())
    elif not on and have:
        for a in have:
            if u.SystemLibrary.is_valid(a):
                a.destroy_actor()
        STORE.actors = []
    u.log("VELLIV COST on=%d actors=%d %.2f s" % (on, len(STORE.actors if hasattr(STORE, "actors") else []), time.time() - t0))


try:
    main(int(sys.argv[1]))
except Exception:  # noqa: BLE001
    import traceback
    u.log("VELLIV COST ERROR " + traceback.format_exc())
