"""Crushing, shell hits, states, sound against motion and the cap on voices, without a graphics card:  sh test.sh logic
Result: Saved/Warsaw/livingcity/shots/result_logic.json"""
import sys
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity")
from test_kit import *      # noqa: E402,F401,F403
import gh_battle_test as B      # noqa: E402  (tanks, owner, clean up; read only)

P, LOOP = "BP_WAR_LCT_", 24.0
SMALLEST = dict(SoupKitchen="light", FoodBell="light", Flywheel="heavy", SteamValve="light", WashingYard="light", StreetClock="light", TrolleyArc="heavy", TheatreCurtain="light", Scarecrow="light", WindPiano="light")
LANES = [(k, t, True) for k, t in SMALLEST.items()] + [(f, "light", True) for f in ("FieldCabbage", "FieldBean", "FieldNettle")] + [("Flywheel", "medium", False), ("TrolleyArc", "medium", False)]
SHIFT, STEP, X0, PER_BATCH = dict(Flywheel=150.0, TrolleyArc=-150.0), 1800.0, -7200.0, 8      # where the tank passes, along X from the pivot
STATED = ["FoodBell", "Flywheel", "SteamValve", "Chimney", "ChimneyBrewery", "WashingLine", "WashingYard", "ArmbandLine"]
LOOPS = ["SoupKitchen", "Flywheel", "SteamValve", "GrainHoist", "WashingLine", "ArmbandLine", "SignBoot", "StreetClock", "TrolleyArc", "TheatreCurtain", "LeafWhirl", "Scarecrow", "WindPiano", "StackWind", "Coo", "GullCall"]
S.update(batch=0, turn=0, stage=0, seen={}, keep=[]); S["out"].update(lanes=[], damage={}, states={}, sound={})


def put(w, kind, x, y, yaw=0.0, up=0.0): return u.MissionMapTestLibrary.map_test_spawn_actor(w, load(P + kind), u.Vector(x, y, ground(w, x, y) + up), u.Rotator(0, 0, yaw))
def ours(w): return [a for a in u.GameplayStatics.get_all_actors_of_class(w, u.Actor) if a.get_class().get_name().startswith(P)]
def part(a, cls, name): return next((c for c in a.get_components_by_class(cls) if c.get_name() == name), None)
def now(): return u.GameplayStatics.get_time_seconds(editor().get_game_world())


def clean(w):
    B.clear_units(w)
    for a in ours(w): a.destroy_actor()


def before_play():      # a yard may set the state before BeginPlay: Play copies the value that is set here
    a = u.MissionMapTestLibrary.map_test_spawn_actor(editor().get_editor_world(), load(P + "FoodBell"), u.Vector(0, 6000, 0), u.Rotator()); a.set_actor_label("EARLY_BELL"); a.call_method("SetWarsawState", (1, True)); log("EARLY set in the editor:", a.call_method("GetWarsawState"))


def look(a):
    mesh, sound, steam = part(a, u.StaticMeshComponent, "Mesh"), part(a, u.AudioComponent, "Sound"), part(a, u.NiagaraComponent, "Steam"); m = mesh.get_editor_property("static_mesh") if mesh else None; snd = sound.get_editor_property("sound"); sy = steam.get_asset() if steam else None
    return dict(state=a.call_method("GetWarsawState"), mesh=m.get_name()[11:] if m and mesh.is_visible() else None, sound=snd.get_name()[10:] if snd and sound.is_playing() else None, steam=sy.get_name()[12:] if sy and steam.is_active() else None, data=[round(v, 2) for v in mesh.get_custom_primitive_data().data][17:21] if hasattr(mesh, "get_custom_primitive_data") else None)


def first(w, wait, _d):
    k = put(w, "FoodBell", 3000, 6000); S["out"]["attached"] = {c.get_name(): c.get_attach_parent().get_name() if c.get_attach_parent() else "ROOT" for c in k.get_components_by_class(u.SceneComponent)}; log("ATTACHED", S["out"]["attached"])
    early = next((a for a in ours(w) if a.get_actor_label() == "EARLY_BELL"), None); S["out"]["before_begin_play"] = look(early) if early else "missing"; log("EARLY", S["out"]["before_begin_play"]); go("lanes")


def lanes(w, wait, _d):
    clean(w); S["rows"] = []
    for k, (kind, tank, must) in enumerate(LANES[S["batch"] * PER_BATCH:(S["batch"] + 1) * PER_BATCH]):
        x = X0 + k * STEP; a = put(w, kind, x - SHIFT.get(kind, 0.0), 0.0); field = kind.startswith("Field")
        S["rows"].append(dict(kind=kind, tank=tank, must=must, a=a, t=u.MissionMapTestLibrary.map_test_spawn_actor(w, u.load_class(None, B.FACTION["ger"][tank]), u.Vector(x, -1900, ground(w, x, -1900) + 110), u.Rotator(0, 0, 90)), x=x, at=None, plants=a.get_num_standing_plants() if field else None))
    go("order")


def order(w, wait, _d):
    if wait < 6: return
    for r in S["rows"]: B.set_owner(r["t"], 1); r["t"].move_to_location(u.Vector(r["x"], 2000, ground(w, r["x"], 2000)), True, u.Rotator(0, 0, 90), False)
    go("run")


def run(w, wait, _d):
    for r in S["rows"]:
        if not alive(r["a"]): r["at"] = r["at"] or round(wait, 1)
        elif r["plants"]: r["left"] = r["a"].get_num_standing_plants()
    if wait < 34: return
    for r in S["rows"]:
        hit = r["left"] < r["plants"] if r["plants"] else r["at"] is not None; row = dict(kind=r["kind"], tank=r["tank"], crushed=hit, gone_after_s=r["at"], expected=r["must"], plants=[r["plants"], r.get("left")], tank_y=round(r["t"].get_actor_location().y) if alive(r["t"]) else None, ok=hit == r["must"]); S["out"]["lanes"].append(row); log("LANE", row)
    S["batch"] += 1; go("lanes" if S["batch"] * PER_BATCH < len(LANES) else "hit_start")


def hit_start(w, wait, _d):
    clean(w); S["hit"] = {k: dict(a=put(w, k, -7000 + 1500 * i, 3000)) for i, k in enumerate(list(SMALLEST) + ["GrainHoist", "SignBoot"])}; go("hit")


def hit(w, wait, _d):
    if wait < 2: return
    for r in S["hit"].values():
        r["health"] = r["a"].get_editor_property("health"); u.GameplayStatics.apply_damage(r["a"], r["health"] * 0.4, None, None, u.DamageType); r["stood"] = alive(r["a"]); u.GameplayStatics.apply_damage(r["a"], r["health"] * 3, None, None, u.DamageType)
    go("hit_wait")


def hit_wait(w, wait, _d):
    for r in S["hit"].values():
        if "gone" not in r and not alive(r["a"]): r["gone"] = round(wait, 1)
    if wait < 8: return
    for k, r in S["hit"].items(): S["out"]["damage"][k] = dict(health=r["health"], stood_40_percent=r["stood"], gone_after_s=r.get("gone")); log("HIT", k, S["out"]["damage"][k])
    clean(w); S["st"] = {k: put(w, k, -7000 + 1500 * i, 0) for i, k in enumerate(STATED)}; go("states")


ORDER = [(None, None), (1, False), (1, False), (2, False), (0, True), (2, True), (1, True)]


def states_(w, wait, _d):
    if wait < 3: return
    n = S["stage"]
    for k, a in S["st"].items(): S["out"]["states"].setdefault(k, []).append(dict(set=ORDER[n], **look(a)))
    n += 1
    if n == len(ORDER):
        for k, rows in S["out"]["states"].items(): log("STATE", k, json.dumps(rows))
        clean(w); S["things"] = {k: put(w, k, 40000, 1000 * i) for i, k in enumerate(LOOPS)}; go("arrive"); return
    for a in S["st"].values(): a.call_method("SetWarsawState", ORDER[n])
    S["stage"] = n; go("states")


def turn(): return LOOPS[4 * S["turn"]:4 * S["turn"] + 4]
def near(kinds, yes):
    for i, k in enumerate(kinds): S["things"][k].set_actor_location(u.Vector(250 + 60 * i, 0, 0) if yes else u.Vector(40000, 1000 * i, 0), False, True)


def bind(kinds):
    S["seen"].clear()
    for k in kinds:
        audio = part(S["things"][k], u.AudioComponent, "Sound"); audio.on_audio_playback_percent.clear(); call = (lambda name: lambda _wave, p: S["seen"].setdefault(name, []).append((p * LOOP, now())))(k); S["keep"].append(call); audio.on_audio_playback_percent.add_callable(call)


def compare(label):
    for k in turn():
        seen, phase = S["seen"].get(k, []), S["things"][k].get_editor_property("PhaseSeconds"); off = round((seen[-1][0] - (seen[-1][1] + phase) % LOOP + LOOP / 2) % LOOP - LOOP / 2, 3) if seen else None
        S["out"]["sound"].setdefault(k, {})[label] = dict(offset_s=off, reports=len(seen), last_ago=round(now() - seen[-1][1], 2) if seen else None); log("SOUND", label, k, S["out"]["sound"][k][label])


def arrive(w, wait, _d):
    if wait > 1.5: bind(turn()); near(turn(), True); go("near")


def near_(w, wait, _d):
    if wait > 6: compare("first"); near(turn(), False); go("away")


def away(w, wait, _d):
    if wait > 7.3: compare("away"); bind(turn()); near(turn(), True); go("back")


def back(w, wait, _d):
    if wait < 6: return
    compare("back"); near(turn(), False); S["turn"] += 1
    if S["turn"] * 4 < len(LOOPS): go("arrive"); return
    bind(LOOPS); near(LOOPS, True); go("voices")


def voices(w, wait, _d):
    if wait < 7: return
    heard = sorted(k for k, v in S["seen"].items() if now() - v[-1][1] < 0.6); S["out"]["voices"] = dict(objects_in_reach=len(LOOPS), sounding=len(heard), which=heard); log("VOICES", S["out"]["voices"])
    clean(w); S["birds"] = [put(w, k, 0, 0) for k in ("FlockSwifts", "FlockPigeons", "FlockGulls", "RoostPigeon", "RoostGull")]; go("birds")


def birds(w, wait, _d):
    if wait < 5: return
    S["out"]["birds"] = {a.get_class().get_name()[11:-2]: dict(instances=sum(c.get_instance_count() for c in a.get_components_by_class(u.InstancedStaticMeshComponent)), tick=a.is_actor_tick_enabled(), sound=[c.is_playing() for c in a.get_components_by_class(u.AudioComponent)]) for a in S["birds"]}; log("BIRDS", S["out"]["birds"])
    clean(w); S["out"]["ticking"] = {}; S["all"] = [put(w, k, -7000 + 900 * i, 0) for i, k in enumerate(LOOPS + ["FoodBell", "Chimney", "WashingYard", "SignKey"])]; go("ticks")


def ticks(w, wait, _d):
    if wait < 3: return
    for a in S["all"]:
        t = ([a.get_class().get_name()] if a.is_actor_tick_enabled() else []) + [c.get_name() for c in a.get_components_by_class(u.ActorComponent) if c.is_component_tick_enabled() and not isinstance(c, u.NiagaraComponent)]
        if t: S["out"]["ticking"][a.get_class().get_name()] = t
    log("TICKING", S["out"]["ticking"]); lanes_ok = sum(r["ok"] for r in S["out"]["lanes"]); log("SUMMARY lanes ok %d of %d, gone after a hit %d of %d" % (lanes_ok, len(LANES), sum(r["gone_after_s"] is not None for r in S["out"]["damage"].values()), len(S["out"]["damage"]))); finish("result_logic")


drive("result_logic", before_play, dict(first=first, lanes=lanes, order=order, run=run, hit_start=hit_start, hit=hit, hit_wait=hit_wait, states=states_, arrive=arrive, near=near_, away=away, back=back, voices=voices, birds=birds, ticks=ticks))
