"""Do the landmarks still open the same holes with the new health, and do they live on far beyond the old zero? Throwaway editor, PIE on RTS_ToCopySmall, nothing is saved.
Round 1 with the saved Blueprints, round 2 after landmark_health.apply() in memory: the same 60 hits of 1,000 at the same places, then in round 2 another 200 hits. LM_SAVED=1: only one round, with the values on disk."""
import json, os, random, sys, traceback
import unreal
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2"); sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain")
import landmark_health as LH, paris_common as pc      # noqa: E402
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/landmark_test%s.json" % ("_saved" if os.environ.get("LM_SAVED") else "")
S = {"t": 0.0, "mark": 0.0, "phase": "load", "round": 2 if os.environ.get("LM_SAVED") else 1, "n": 0, "rows": {}, "log": []}
SUB = unreal.get_editor_subsystem


def say(x): S["log"].append(str(x)); unreal.log("LMTEST " + str(x))
def game(): return SUB(unreal.UnrealEditorSubsystem).get_game_world()


def refs():
    r = unreal.AssetRegistryHelpers.get_asset_registry()
    for k in LH.TABLE:
        say("REFERENCED %s by %s" % (k[1], [str(x) for x in r.get_referencers(LH.path(k), unreal.AssetRegistryDependencyOptions())]))


def place():
    sp = pc._NullSpawner(SUB(unreal.EditorActorSubsystem))
    for i, k in enumerate(LH.TABLE):
        a = sp.spawn_actor_from_class(unreal.load_asset(LH.path(k)).generated_class(), unreal.Vector(-30000 + 20000 * (i % 4), 40000 + 20000 * (i // 4), 0), unreal.Rotator())
        a.set_editor_property("tags", ["LM_" + k[1]]); say("placed %s health %s" % (k[1], a.get_editor_property("Health")))


def rest(a):
    h = a.get_components_by_class(unreal.WallHoleDamageComponent)
    return dict(health=a.get_editor_property("Health"), holes=[c.get_hole_count() for c in h], share=[round(c.get_removed_face_share(), 4) for c in h], hidden=a.get_editor_property("hidden"), solid=a.get_actor_enable_collision(),
                breach=len(a.get_components_by_class(unreal.WallTankBreachComponent)), sections=len(a.get_components_by_class(unreal.RuinSectionComponent)) if hasattr(unreal, "RuinSectionComponent") else None)


def hit(a, rnd, damage=1000.0):
    c, e = a.get_actor_bounds(True)
    for _ in range(40):
        side = rnd.choice(((1, 0), (-1, 0), (0, 1), (0, -1))); w = rnd.uniform(-.8, .8); z = c.z + e.z * rnd.uniform(-.8, .6)
        s = unreal.Vector(c.x + side[0] * (e.x + 800) + abs(side[1]) * w * e.x, c.y + side[1] * (e.y + 800) + abs(side[0]) * w * e.y, z); d = unreal.Vector(-side[0], -side[1], 0)
        best = None
        for m in a.get_components_by_class(unreal.StaticMeshComponent):
            r = m.line_trace_component(s, s + d * (2 * max(e.x, e.y) + 2000), False, False, False)
            if r and (best is None or (r[0] - s).length() < (best[0] - s).length()): best = r
        if best: break
    else: return "no wall hit"
    HR = unreal.HitResult(blocking_hit=True, location=best[0], impact_point=best[0], trace_start=s, trace_end=best[0] + d * 100)
    unreal.GameplayStatics.apply_point_damage(a, damage, d, HR, None, None, unreal.DamageType); return ""


def tick(dt):
    S["t"] += dt
    if S.get("busy"): return
    S["busy"] = True
    try: step()
    except Exception: say("FAULT " + traceback.format_exc()); end()
    S["busy"] = False


def end():
    json.dump(dict(rows=S["rows"], log=S["log"]), open(OUT, "w"), indent=1); S["phase"] = "done"; say("TEST DONE"); unreal.SystemLibrary.quit_editor()


def step():
    ph = S["phase"]
    if ph == "load" and S["t"] > 15:
        refs()
        if S["round"] == 2 and not os.environ.get("LM_SAVED"): LH.apply(say=say)
        place(); S["phase"] = "play"
    elif ph == "play":
        SUB(unreal.LevelEditorSubsystem).editor_request_begin_play(); S["phase"], S["mark"], S["n"] = "wait", S["t"], 0
    elif ph == "wait" and game() is not None and S["t"] - S["mark"] > 12:
        unreal.GameplayStatics.set_game_paused(game(), False)
        S["a"] = {k[1]: unreal.GameplayStatics.get_all_actors_with_tag(game(), "LM_" + k[1])[0] for k in LH.TABLE}; S["rnd"] = {k: random.Random(7) for k in S["a"]}; S["phase"] = "hits"
    elif ph == "hits":
        total = 260 if S["round"] == 2 else 60
        for k, a in S["a"].items():
            bad = hit(a, S["rnd"][k]); S["n"] += 0
            if bad: say("%s: %s" % (k, bad))
            if (S["i"] if "i" in S else 0) % 10 == 9: S["rows"].setdefault("round%d" % S["round"], {}).setdefault(k, {})[S["i"] + 1] = rest(a)
        S["i"] = S.get("i", 0) + 1
        if S["i"] >= total: S["i"], S["phase"], S["mark"] = 0, "settle", S["t"]
    elif ph == "settle" and S["t"] - S["mark"] > 12:
        for k, a in S["a"].items(): say("END round %d %s %s" % (S["round"], k, rest(a) if unreal.SystemLibrary.is_valid(a) else "GONE"))
        S.pop("a"); SUB(unreal.LevelEditorSubsystem).editor_request_end_play(); S["phase"], S["mark"] = "stop", S["t"]
    elif ph == "stop" and S["t"] - S["mark"] > 6 and game() is None:
        if S["round"] == 2: return end()
        S["round"] = 2
        for a in SUB(unreal.EditorActorSubsystem).get_all_level_actors():
            if any(str(t).startswith("LM_") for t in a.get_editor_property("tags")): a.destroy_actor()
        LH.apply(say=say); place(); S["phase"] = "play"


unreal.register_slate_post_tick_callback(tick)
