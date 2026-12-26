"""Three pictures, one second apart, of every flock through the player's own camera at its normal zoom. Runs inside the game (birds.sh); saves nothing.

For the flocks in USUAL the camera looks at the place a player looks at (the pictures wait until the flock is there; "share" = part of 14 s in which its
middle is in the picture). For the others the camera stands still over the ground where the flock will be. "Shot" takes the real frame of the game, with the
anti-aliasing of the settings in use; HighResShot draws its own clean frame and hid a fault. birds.json holds the pixel of every bird, birds_sheet.py marks them."""
import json, math, os, traceback
import unreal
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/shots/birds%s/" % ("_low" if os.environ.get("LOW") else "")
os.makedirs(OUT, exist_ok=True)
USUAL = {"FlockPigeons": [(10800, -11500), (-3850, -20000), (-16200, -4000)], "FlockStork": [(-16200, -4000), (-800, 12600)]}
S = {"t": 0.0, "state": "wait", "k": 0, "step": 0, "rows": [], "burst": []}


def log(*a): unreal.log("PARLIV2 " + " ".join(str(x) for x in a))


def find_world():
    for w in unreal.ObjectIterator(unreal.World):
        if ("Coop_Paris" in w.get_name() or "TMP_Paris" in w.get_name()) and unreal.GameplayStatics.get_player_controller(w, 0): return w


def birds(flock):
    c = flock.get_editor_property("BirdInstances"); out = []
    for i in range(c.get_instance_count()):
        t = c.get_instance_transform(i, True); t = t[-1] if isinstance(t, tuple) else t; out.append(t.translation)
    return out


def middle(points): return [sum(getattr(p, k) for p in points) / len(points) for k in "xyz"]


def finish():
    json.dump(S["rows"], open(OUT + "birds.json", "w"), indent=0); json.dump(S["burst"], open(OUT + "row.json", "w")); log("bird pictures", len(S["rows"]))
    unreal.SystemLibrary.execute_console_command(S.get("world") or next(iter(unreal.ObjectIterator(unreal.World))), "quit")


def tick(dt):
    S["t"] += dt
    try:
        if S["state"] == "wait":
            if S["t"] < 5: return
            if S["t"] > 420: log("ERROR no player pawn after 420 s"); S["state"] = "done"; return finish()
            S["world"] = find_world(); pc = S["world"] and unreal.GameplayStatics.get_player_controller(S["world"], 0); pawn = pc and pc.get_controlled_pawn()
            if not pawn: return
            if unreal.GameplayStatics.is_game_paused(S["world"]): unreal.GameplayStatics.set_game_paused(S["world"], False)
            if unreal.GameplayStatics.get_time_seconds(S["world"]) < 25: return
            for c in ("ShowFlag.PostProcessMaterial 0", "ShowHUD"): unreal.SystemLibrary.execute_console_command(S["world"], c)
            S["pc"], S["pawn"] = pc, pawn; S["flocks"] = [a for a in unreal.GameplayStatics.get_all_actors_of_class(S["world"], unreal.BirdFlock) if a.get_class().get_name().startswith("BP_PAR_LIV2_")]
            log("flocks", len(S["flocks"])); S["state"], S["t"] = "go", 0.0
        elif S["state"] == "go":
            if S["k"] >= len(S["flocks"]): S["state"] = "done"; return finish()
            f = S["flocks"][S["k"]]; kind = f.get_class().get_name()[12:-2]
            if S["step"] == 0:
                at = f.get_actor_location(); near = [u for u in USUAL.get(kind, []) if math.hypot(u[0] - at.x, u[1] - at.y) < 1700]
                if near: S["pawn"].set_actor_location(unreal.Vector(near[0][0], near[0][1], S["pawn"].get_actor_location().z), False, True); S["ta"], S["step"], S["seen"] = S["t"], 10, []; return
                S["share"] = None
            if S["step"] in (10, 11):
                if S["t"] - S["ta"] < 1.5: return
                m = middle(birds(f)); r = unreal.GameplayStatics.project_world_to_screen(S["pc"], unreal.Vector(*m), False); r = r if isinstance(r, unreal.Vector2D) else (r[-1] if isinstance(r, tuple) else None); w, h = S["pc"].get_viewport_size()
                S["seen"].append(r is not None and 0 < r.x < w and 0 < r.y < h)
                if S["t"] - S["ta"] > 15.5 and (S["seen"][-1] and not S["seen"][-2] or S["t"] - S["ta"] > 40): S["share"] = round(sum(S["seen"]) / len(S["seen"]), 2); log("usual view", S["k"], kind, "share of time in the picture", S["share"]); S["ta"], S["step"] = S["t"] - 1.2, 2
                return
            if S["step"] == 0: S["a"], S["ta"], S["step"] = middle(birds(f)), S["t"], 1
            elif S["step"] == 1 and S["t"] - S["ta"] > 0.5:                  # where will it be in 2.5 seconds?
                m, q = middle(birds(f)), S["t"] - S["ta"]; v = [(m[k] - S["a"][k]) / q for k in range(2)]; z = S["pawn"].get_actor_location().z
                S["pawn"].set_actor_location(unreal.Vector(m[0] + v[0] * 2.5, m[1] + v[1] * 2.5 - 350.0, z), False, True); S["ta"], S["step"] = S["t"], 2      # the birds fly above the ground, so they stand higher in the picture
            elif 2 <= S["step"] <= 4 and S["t"] - S["ta"] > 1.5 + (S["step"] - 2):
                n = S["step"] - 2; spots = []
                for p in birds(f):
                    r = unreal.GameplayStatics.project_world_to_screen(S["pc"], p, False); r = r if isinstance(r, unreal.Vector2D) else (r[-1] if isinstance(r, tuple) else None)
                    if r is not None: spots.append([round(r.x), round(r.y)])
                name = "%02d_%s_%d.png" % (S["k"], kind, n); unreal.SystemLibrary.execute_console_command(S["world"], 'Shot -nosuffix filename="%s"' % (OUT + name))
                cam = S["pc"].get_editor_property("player_camera_manager").get_camera_location(); m = middle(birds(f)); S["rows"].append(dict(window=S["pc"].get_viewport_size()[0], share=S["share"], file=name, kind=kind, birds=len(birds(f)), pixels=spots, camera=[round(cam.x), round(cam.y), round(cam.z)], flock=[round(v) for v in m])); S["step"] += 1
            elif S["step"] == 5 and S["t"] - S["ta"] > 3.8:
                # first flock of each kind: three frames directly one after the other (does the material flicker or get jagged edges?)
                n = len([b for b in S["burst"] if b["kind"] == kind])
                if n < 3:
                    spots = []
                    for p in birds(f):
                        r = unreal.GameplayStatics.project_world_to_screen(S["pc"], p, False); r = r if isinstance(r, unreal.Vector2D) else (r[-1] if isinstance(r, tuple) else None)
                        if r is not None: spots.append([round(r.x), round(r.y)])
                    name = "row_%s_%d.png" % (kind, n); unreal.SystemLibrary.execute_console_command(S["world"], 'Shot -nosuffix filename="%s"' % (OUT + name))
                    S["burst"].append(dict(kind=kind, file=name, frame=unreal.SystemLibrary.get_frame_count(), window=S["pc"].get_viewport_size()[0], pixels=spots)); return
                if S["t"] - S["ta"] > 4.6: S["step"] = 0; S["k"] += 1
    except Exception:       # noqa: BLE001
        log("ERROR", traceback.format_exc()); S["state"] = "done"; finish()


unreal.register_slate_post_tick_callback(tick)
