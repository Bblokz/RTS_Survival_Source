"""Which of our loops play while the camera flies over the map? Runs inside the game (flight.sh). Nothing is saved.

Moves the player's camera pawn over the 12 places, then flies in a straight line between them. Every half second it writes down how many of our
voices are really heard (playing and not parked by distance), and every start and stop with its time and distance to the ear's ground point."""
import json, math, os, traceback
import unreal
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/flight.json"
STOPS = [("base 1", -12800, 27500), ("St-Germain", -13800, 18500), ("Invalides", -14000, 8000), ("Champ de Mars", -15500, -5500), ("Tower", -8300, -4700), ("Bir-Hakeim", -3850, -20000), ("Harvest base", 8500, -26500), ("Kleber", 11000, -11000), ("Arc", 13800, 3500), ("Champs", 13500, 14500), ("base 2", 13000, 22800), ("Metro", -800, 14000), ("wreck bridge", 600, -4400)]
FLY, STAY = 3.0, 7.0
S = {"t": 0.0, "comps": {}, "events": [], "samples": [], "keep": [], "state": "wait", "last": 0.0, "starts": {}}


def log(*a): unreal.log("PARLIV2 " + " ".join(str(x) for x in a))


def find_world():
    for w in unreal.ObjectIterator(unreal.World):
        if ("Coop_Paris" in w.get_name() or "TMP_Paris" in w.get_name()) and unreal.GameplayStatics.get_player_controller(w, 0): return w


def bind():
    for a in unreal.GameplayStatics.get_all_actors_of_class(S["world"], unreal.Actor):
        n = a.get_class().get_name()
        if not n.startswith("BP_PAR_LIV2_"): continue
        c = a.get_component_by_class(unreal.AudioComponent)
        if c is None or c.get_editor_property("sound") is None: continue
        key = a.get_name(); S["comps"][key] = dict(actor=a, comp=c, kind=n[12:-2], parked=True, since=None)


def look():
    """Every frame: which loops have a voice? A loop that asks for a voice and is refused shows up for a frame or two; only 0.3 s and more counts as heard."""
    p = S["ear"]
    for key, e in S["comps"].items():
        c = e["comp"]; on = c.is_playing() and not c.is_virtualized()
        if on and e["since"] is None: e["since"] = S["t"]
        if e["since"] is None: continue
        q = c.get_world_location(); far = round(math.hypot(q.x - p[0], q.y - p[1]) / 100)
        if on and e["parked"] and S["t"] - e["since"] >= 0.3: e["parked"] = False; S["starts"][key] = S["starts"].get(key, 0) + 1; S["events"].append((round(e["since"], 2), e["kind"], "heard", far))
        if not on:
            if e["parked"]: S["refused"] = S.get("refused", 0) + 1
            else: S["events"].append((round(S["t"], 2), e["kind"], "silent", far, round(S["t"] - e["since"], 1)))
            e["since"], e["parked"] = None, True


def tick(dt):
    S["t"] += dt
    try:
        if S["state"] == "wait":
            if S["t"] < 5: return
            if S["t"] > 420: log("ERROR no player pawn after 420 s"); S["state"] = "done"; return finish()
            S["world"] = find_world(); pc = S["world"] and unreal.GameplayStatics.get_player_controller(S["world"], 0); pawn = pc and pc.get_controlled_pawn()
            if not pawn: return
            if unreal.GameplayStatics.is_game_paused(S["world"]): unreal.GameplayStatics.set_game_paused(S["world"], False)      # the game starts paused, so its clock stands still
            if unreal.GameplayStatics.get_time_seconds(S["world"]) < 25: return
            S["pawn"], S["pc"] = pawn, pc; p = pawn.get_actor_location(); S["ear"] = (p.x, p.y, p.z)
            bind(); log("loops", len(S["comps"]), "pawn", pawn.get_class().get_name(), "view target", pc.get_view_target().get_name(), "at", p); S["state"], S["t0"], S["t"] = "fly", 0.0, 0.0; S["from"] = (p.x, p.y)
        elif S["state"] == "fly":
            k, q = divmod(S["t"], FLY + STAY); k = int(k)
            if k >= len(STOPS): S["state"] = "done"; return finish()
            a = STOPS[k - 1][1:] if k else S["from"]; b = STOPS[k][1:]; f = min(1.0, q / FLY); x, y = a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f
            z = S["pawn"].get_actor_location().z; S["pawn"].set_actor_location(unreal.Vector(x, y, z), False, True); S["ear"] = (x, y, z); look()
            if S["t"] - S["last"] > 0.5:
                S["last"] = S["t"]; heard = []
                for key, e in S["comps"].items():
                    if not e["parked"] and e["comp"].is_playing():
                        c = e["comp"].get_world_location(); heard.append((e["kind"], round(math.hypot(c.x - x, c.y - y) / 100)))
                S["samples"].append(dict(t=round(S["t"], 1), place=STOPS[k][0], staying=q > FLY, heard=sorted(heard)))
    except Exception:       # noqa: BLE001
        log("ERROR", traceback.format_exc()); S["state"] = "done"; finish()


def finish():
    json.dump(dict(loops=len(S["comps"]), samples=S["samples"], events=S["events"], starts=S["starts"]), open(OUT, "w"), indent=0)
    top = max((len(s["heard"]) for s in S["samples"]), default=0); log("most voices at once", top, "| starts per loop, most", max(S["starts"].values(), default=0), "| events", len(S["events"]), "| asked and refused", S.get("refused", 0), "| shortest time heard", min((e[4] for e in S["events"] if len(e) > 4), default=0))
    for name, _x, _y in STOPS:
        r = [s["heard"] for s in S["samples"] if s["place"] == name and s["staying"]]; kinds = sorted({h[0] for x in r for h in x}); log("%-14s voices %s  %s" % (name, sorted({len(x) for x in r}), kinds))
    unreal.SystemLibrary.execute_console_command(S.get("world") or next(iter(unreal.ObjectIterator(unreal.World))), "quit")


unreal.register_slate_post_tick_callback(tick)
