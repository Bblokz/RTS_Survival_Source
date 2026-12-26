"""On this package's map copy (dry_run.sh), without a graphics card, never saved:  sh test.sh map
  1 each pocket yard gets state 1 and 2: every object with its parts tag must follow, all others must not
  2 houses that carry a fire, sign or line are destroyed: what hangs on them must go, what hangs elsewhere must stay
Result: Saved/Warsaw/livingcity/shots/result_map.json"""
import sys
sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity", "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain"]
from test_kit import *      # noqa: E402,F401,F403
YARDS = ("OldTown", "Brewery", "Power"); S.update(stage=0); S["out"].update(states=[], hosts={})


def before_play():
    u.EditorLoadingAndSavingUtils.load_map(HOME + "TMP_WarsawCity"); world = editor().get_editor_world(); log("MAP", world.get_path_name()); assert "TMP_WarsawCity" in world.get_path_name()


def ours(w): return [a for a in u.GameplayStatics.get_all_actors_of_class(w, u.Actor) if a.get_actor_label().startswith(("WAR_LCT_", "WAR_ATM_"))]
def tags(a): return [str(t) for t in a.tags]


def first(w, wait, _d):
    if wait < 4: return
    all_actors = u.GameplayStatics.get_all_actors_of_class(w, u.Actor); S["yard"] = {y: next((a for a in all_actors if "WAR_Pocket_" + y in tags(a)), None) for y in YARDS}; S["parts"] = {y: [a for a in ours(w) if "WAR_Parts_" + y in tags(a)] for y in YARDS}
    S["out"]["yards"] = {y: [a.get_class().get_name() if a else None, [p.get_actor_label() for p in S["parts"][y]]] for y, a in S["yard"].items()}; log("YARDS", S["out"]["yards"]); go("push")


def push(w, wait, _d):
    n = S["stage"]; y, state = YARDS[n // 2], 1 + n % 2
    if S["yard"][y]: S["yard"][y].call_method("SetWarsawState", (state, False))
    go("read")


def read(w, wait, _d):
    if wait < 2: return
    n = S["stage"]; row = dict(yard=YARDS[n // 2], state=1 + n % 2, parts={y: {p.get_actor_label()[8:]: p.call_method("GetWarsawState") for p in S["parts"][y] if alive(p)} for y in YARDS}); S["out"]["states"].append(row); log("STATE", row); S["stage"] += 1
    go("push" if S["stage"] < 6 else "kill")


def kill(w, wait, _d):
    S["hosts"] = {}; actors = u.GameplayStatics.get_all_actors_of_class(w, u.Actor); mine = ours(w)
    for a in actors:
        for t in tags(a):
            if t.startswith("SpotHost_WARATM_"): S["hosts"].setdefault(t[9:], dict(host=a, spots=[m for m in mine if "SpotOf_" + t[9:] in tags(m)]))
    S["hung"] = {k: [(m, m.get_actor_label(), m.get_actor_location().z) for m in h["spots"] if m.get_actor_label().startswith("WAR_LCT_")] for k, h in S["hosts"].items()}
    keys = sorted(S["hosts"]); hanging = [k for k in keys if S["hung"][k]]; rest = [k for k in keys if not S["hung"][k]]; S["dead"] = hanging[::2] + rest[::2]; log("HOSTS", len(keys), "to destroy", len(S["dead"]))
    S["slope"] = [k for k in keys if S["hosts"][k]["host"].get_actor_label().startswith(("WAR_ESC_Slope", "WAR_ESC_Goods"))]      # plain actors without health: hit like the others, but they and their smoke must stay
    for k in S["dead"] + S["slope"]:
        h = S["hosts"][k]["host"]; S["hosts"][k]["name"] = h.get_actor_label(); u.GameplayStatics.apply_damage(h, 1e7, None, None, u.DamageType)
    go("after")


def after(w, wait, _d):
    S.setdefault("drop", {}); S.setdefault("gone", {})
    for k in S["dead"]:
        for a, label, z in S["hung"].get(k, ()):
            if alive(a): S["drop"][label] = round(max(S["drop"].get(label, 0.0), z - a.get_actor_location().z), 1)
            else: S["gone"].setdefault(label, round(wait, 1))
    if wait < 10: return
    S["out"].update(hanging_drop_cm=S["drop"], hanging_gone_after_s=S["gone"]); log("HANGING", S["drop"], S["gone"])
    def shown(a): return alive(a) and not a.get_editor_property("hidden") and any(c.is_active() for c in a.get_components_by_class(u.ActorComponent) if isinstance(c, (u.NiagaraComponent, u.AudioComponent))) if alive(a) and "Flame" not in a.get_actor_label() and "Column" not in a.get_actor_label() and "Smoke" not in a.get_actor_label() else alive(a)      # noqa: E731
    for k, r in S["hosts"].items(): S["out"]["hosts"][k] = dict(destroyed=k in S["dead"] and k not in S["slope"], slope_hit=k in S["slope"], host_alive=alive(r["host"]), spots=len(r["spots"]), left=sum(alive(a) for a in r["spots"]), still_active=sum(bool(shown(a)) for a in r["spots"]))
    dead = [v for v in S["out"]["hosts"].values() if v["destroyed"]]; live = [v for v in S["out"]["hosts"].values() if not v["destroyed"]]
    log("DEAD HOSTS", dead); log("LIVE HOSTS", live); finish("result_map")


drive("result_map", before_play, dict(first=first, push=push, read=read, kill=kill, after=after))
