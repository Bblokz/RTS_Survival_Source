"""Part 4: play in the editor on the trial copy; one CITY_ house with a banner or curtain and one with an awning of the first set are destroyed. Does the piece go down with its house?"""
_ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem); _sub = unreal._paris_real_subsystem(unreal.EditorActorSubsystem)
_gone = [a for a in _sub.get_all_level_actors() if "MissionManager" in a.get_class().get_name()]
for a in _gone: _sub.destroy_actor(a)
_tied = L.P.REPORT["tied"]
F = {"pick": [next(n for n in _tied if n.startswith(s)) for s in ("PAR_LIV2_", "PAR_LIVING_Awning", "PAR_LIVING_Shutter")], "t0": time.time(), "step": "start", "rows": []}
print("tied pieces", len(_tied), "test", {n: _tied[n] for n in F["pick"]}, "| mission manager left out:", len(_gone))
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
def _acts(w): return {a.get_actor_label(): a for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor)}
def _fall():
    w = _ues.get_game_world(); t = time.time()
    if t - F["t0"] > 400: print("FALL PROBLEM: too slow, step", F["step"]); return True
    if F["step"] == "start":
        if w is None or t - F["t0"] < 60: return False
        unreal.GameplayStatics.set_game_paused(w, False); all_ = _acts(w)
        F["on"] = {n: (all_[n], all_[_tied[n]]) for n in F["pick"]}
        F["z"] = {n: (p.get_actor_location().z, h.get_actor_location().z) for n, (p, h) in F["on"].items()}; F["k"] = unreal.GameplayStatics.get_time_seconds(w); F["next"] = 0.0
        print("in the game attached:", {n: p.get_attach_parent_actor() == h for n, (p, h) in F["on"].items()})
        for n, (p, h) in F["on"].items(): unreal.GameplayStatics.apply_damage(h, 1.0e9, None, None, unreal.DamageType)
        F["step"] = "falls"; return False
    if F["step"] == "falls":
        now = unreal.GameplayStatics.get_time_seconds(w) - F["k"]
        if now < F["next"]: return False
        F["next"] += 1.0; row = []
        for n, (p, h) in F["on"].items():
            ok, hk = unreal.SystemLibrary.is_valid(p), unreal.SystemLibrary.is_valid(h)
            row.append("%s piece %s house %s" % (n[4:], "%d" % (p.get_actor_location().z - F["z"][n][0]) if ok else "gone", "%d tilt %.1f" % (h.get_actor_location().z - F["z"][n][1], abs(h.get_actor_rotation().roll) + abs(h.get_actor_rotation().pitch)) if hk else "gone"))
        print("%5.1f s" % now, " | ".join(row))
        if now > 11.0: unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play(); F["step"], F["t1"] = "end", t
        return False
    return t - F["t1"] > 10.0
_defer = _fall
