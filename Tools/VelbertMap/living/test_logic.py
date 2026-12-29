"""States, train, crushing, damage, sound and ticking of the living things on RTS_ToCopySmall, without a graphics card (test.sh logic). Never saves.

  1 followers of a lie, a dummy, a mill and the evacuation (trains play them, the dummy is the real one of `decoy`), each kind that plan.json hangs on that family: every state must give the
    look of kinds.py; before a host is there the look of state 0, so nothing is lit; a wreck's fire goes out; -1 when the host is gone
  2 the train: still, running at its speed on its ring, derailed at its place; the same state twice does nothing; bInstant is the end look at once
  3 every prop that can be hit is destroyed by damage and gone after its sink time; it is driven at by a tank that must crush it, three by one that must not
  4 every loop is compared with its mesh: near, away, near again
Result: V:/RR_Velbert/living/test/result_logic.json"""
import json
import math
import os
import sys
import traceback

import unreal as u

sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/", "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/living/"]
import gh_battle_test as B      # noqa: E402  (unit classes, owner, clean up)
import kinds as K               # noqa: E402

OUT = "V:/RR_Velbert/living/test/result_logic.json"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Living/BP_VEL_LIV_"
HOST = "VEL_Lie_1"
HOSTS = {      # tag: (class, its states one after another); the last one stays until its fires are out
    "VEL_Lie_1": ("Train", (0, 1, 2, 1, 0, 1, 2)),
    "VEL_Dummy_1_1": ("/Game/RTS_Survival/Blueprints/Environment/Velbert/Decoy/BP_VEL_Dummy_1_1.BP_VEL_Dummy_1_1_C", (0, 1, 2, 3, 0, 2, 3)),
    "VEL_Mill_3": ("Train", (0, 1, 2, 0, 1, 0, 1)),
    "VEL_Evacuation": ("Train", (0, 1, 2, 1, 0, 1, 2)),
    "VEL_Lie_9": (None, ()),                                                                  # never there
}
ITEMS = json.load(open("V:/RR_Velbert/living/plan.json"))["items"]
KINDS_OF = {tag: sorted({i["kind"] for i in ITEMS if (i.get("tag") or "").startswith(tag.rstrip("0123456789").rstrip("_1") if "Dummy" in tag else tag.rstrip("0123456789"))}) for tag in HOSTS}
BURNS = 12.0
HITTABLE = [k for k, v in K.KINDS.items() if v["hit"]]
TANK = {K.ANY: "light", K.MEDIUM: "medium"}
LANES = [(k, TANK[K.KINDS[k]["hit"][0]], True) for k in HITTABLE] + [(k, "light", False) for k in ("ChainHoist", "TestEngine", "EmberStump")]
LOUD = [k for k, v in K.KINDS.items() if v["att"]]
TURNS = [LOUD[i:i + 4] for i in range(0, len(LOUD), 4)]
PER_BATCH, STEP, X0 = 9, 1700.0, -7000.0
S = dict(t=0.0, mark=0.0, step="load", batch=0, turn=0, k=0, seen={}, keep=[], out=dict(states=[], train={}, lanes=[], damage={}, sound={}, ticking={}))


def log(*a):
    u.log("VELLIV " + " ".join(str(x) for x in a))


def editor():
    return u.get_editor_subsystem(u.UnrealEditorSubsystem)


def go(step):
    S["step"], S["mark"] = step, S["t"]


def alive(a):
    try:
        return a is not None and u.SystemLibrary.is_valid(a)
    except Exception:  # noqa: BLE001
        return False


def ground(w, x, y):
    h = u.SystemLibrary.line_trace_single(w, u.Vector(x, y, 20000), u.Vector(x, y, -20000), u.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], u.DrawDebugTrace.NONE, True)
    return h.to_tuple()[4].z if h and h.to_tuple()[0] else 0.0


def cls(kind):
    c = u.load_class(None, "%s%s.BP_VEL_LIV_%s_C" % (HOME, kind, kind))
    if c is None:
        raise RuntimeError("no Blueprint " + kind)
    return c


def living_of(w):
    """The library that gives world subsystems is not exposed to Python; the subsystem lies directly below its world."""
    return next(o for o in u.ObjectIterator(u.VelbertLivingSubsystem) if o.get_outer() == w)


def put(w, c, x, y, yaw=0.0, up=0.0):
    return u.MissionMapTestLibrary.map_test_spawn_actor(w, c, u.Vector(x, y, ground(w, x, y) + up), u.Rotator(0, 0, yaw))


def ours(w):
    return [a for a in u.GameplayStatics.get_all_actors_of_class(w, u.Actor) if alive(a) and a.get_class().get_name().startswith("BP_VEL_LIV_")]


def clean(w):
    B.clear_units(w)
    for a in ours(w):
        a.destroy_actor()


def look_of(values):
    s = u.VelbertLivingLook()
    for key, value in zip(("is_visible", "runs", "sounds", "has_effects", "glow", "soot"), values):
        s.set_editor_property(key, value)
    return s


def look_read(a):
    s = a.get_look()
    return tuple(round(v, 2) if isinstance(v, float) else v for v in (s.get_editor_property(k) for k in ("is_visible", "runs", "sounds", "has_effects", "glow", "soot")))


def prepare(w):
    """In the editor world, before play: tags and looks count from BeginPlay."""
    import vel_living_place as place
    for n, (tag, (host_class, _states)) in enumerate(HOSTS.items()):
        if host_class:
            host = put(w, cls("Train") if host_class == "Train" else u.load_class(None, host_class), 30000 + 15000 * n, 30000)
            host.tags = [u.Name(tag)]
        for i, kind in enumerate(KINDS_OF[tag]):
            a = put(w, cls(kind), 12000 + 900 * i, 12000 + 1500 * n)
            a.set_editor_property("follow_tag", u.Name(tag))
            a.set_editor_property("look_per_host_state", {k: look_of(v) for k, v in K.looks(kind, tag).items()})
            a.set_editor_property("default_look", look_of(K.looks(kind, tag)[0]))
            a.set_editor_property("burn_down_seconds", BURNS)
            place.dress(a, K.looks(kind, tag)[0])
    train = put(w, cls("Train"), 0, 0, 0, 20)
    train.tags = [u.Name("VEL_Train_1")]


def tagged(w, tag):
    return next((a for a in ours(w) if u.Name(tag) in list(a.tags)), None)


def start(w):
    everybody = u.GameplayStatics.get_all_actors_of_class(w, u.Actor)
    S["hosts"], S["train"] = {t: next(a for a in everybody if u.Name(t) in list(a.tags)) for t, (c, _s) in HOSTS.items() if c}, tagged(w, "VEL_Train_1")
    S["followers"] = [(str(a.get_editor_property("follow_tag")), a.get_class().get_name()[11:-2], a) for a in ours(w) if isinstance(a, u.VelbertLivingProp) and str(a.get_editor_property("follow_tag")) in HOSTS]
    log("followers", len(S["followers"]), KINDS_OF)
    for a in ours(w):
        S["out"]["ticking"][a.get_class().get_name()[11:-2]] = [a.is_actor_tick_enabled()] + [c.get_name() for c in a.get_components_by_class(u.ActorComponent) if c.is_component_tick_enabled()]
    log("ticking", S["out"]["ticking"])


STATES = 7


def lit(a):
    """What shines or smokes on this actor right now: read from its parts, not from its look."""
    lamps = [c.get_name() for c in a.get_components_by_class(u.LightComponent) if c.is_visible()]
    smoke = [c.get_name() for c in a.get_components_by_class(u.NiagaraComponent) if c.is_active()]
    return lamps + smoke


def check_state(k, label):
    """k: which of the host's states; None = no host was ever there; -1 = the host is gone; "out" = the fires had time to go out."""
    for tag, kind, a in S["followers"]:
        states = HOSTS[tag][1]
        state = 0 if not states else (-1 if k == -1 else states[-1 if k == "out" else k])
        want = tuple(round(v, 2) if isinstance(v, float) else v for v in K.looks(kind, tag)[state])
        wreck_fire = want[0] and want[3] and want[5] > 0
        if k == "out" and wreck_fire:
            want = (True, False, False, False, 0.0, want[5])
        got = look_read(a)
        shown, on = a.get_editor_property("main_mesh").is_visible(), lit(a)
        dark = not want[3] or not want[0]
        fading = k not in ("out", -1) and dark and [n for n in on if n.startswith("Fx")]                       # smoke that is already in the air may thin out
        ok = got == want and shown == want[0] and (not dark or not on or bool(fading and len(fading) == len(on)))
        S["out"]["states"].append(dict(host=tag, kind=kind, state=state, when=label, ok=ok, got=got, want=want, lit=on))
        if not ok:
            log("STATE WRONG", tag, kind, label, state, got, want, shown, on)


def train_read(label):
    t = S["train"]
    p = t.get_car_transform(0).translation
    S["out"]["train"][label] = dict(state=t.get_velbert_state(), on_ring=round(t.get_distance_on_ring()), wrecked=t.get_is_wrecked(), car0=[round(p.x), round(p.y), round(p.z)], at=round(u.GameplayStatics.get_time_seconds(editor().get_game_world()), 2), tick=t.is_actor_tick_enabled())
    log("TRAIN", label, S["out"]["train"][label])
    return S["out"]["train"][label]


# ---- crushing ---------------------------------------------------------------------------------------------------------------
def lanes_start(w):
    clean(w)
    S["rows"] = []
    for k, (kind, tank, must) in enumerate(LANES[S["batch"] * PER_BATCH:(S["batch"] + 1) * PER_BATCH]):
        x = X0 + k * STEP
        a = put(w, cls(kind), x, 0.0)
        t = put(w, u.load_class(None, B.FACTION["ger"][tank]), x, -1900.0, 90.0, 110.0)
        S["rows"].append(dict(kind=kind, tank=tank, must=must, a=a, t=t, x=x, at=None, near=1e9))
    go("lanes_order")


def lanes_drive():
    for r in S["rows"]:
        if not alive(r["a"]):
            r["at"] = r["at"] or round(S["t"] - S["mark"], 1)
        elif alive(r["t"]):
            r["near"] = min(r["near"], abs(r["t"].get_actor_location().y - r["a"].get_actor_location().y))
    if S["t"] - S["mark"] < 32:
        return
    for r in S["rows"]:
        end = r["t"].get_actor_location() if alive(r["t"]) else None
        row = dict(kind=r["kind"], tank=r["tank"], crushed=r["at"] is not None, gone_after_s=r["at"], expected=r["must"], nearest_y_cm=round(r["near"]), tank_end_y=round(end.y) if end else None, ok=(r["at"] is not None) == r["must"])
        S["out"]["lanes"].append(row)
        log("LANE", row)
    S["batch"] += 1
    go("lanes" if S["batch"] * PER_BATCH < len(LANES) else "damage")


def damage_start(w):
    clean(w)
    S["hit"] = {}
    for k, kind in enumerate(HITTABLE):
        a = put(w, cls(kind), -7000.0 + 1000.0 * k, 3000.0 * (k % 2))
        S["hit"][kind] = dict(a=a, health=a.get_editor_property("health"), gone=None)
    go("damage_hit")


def damage_hit():
    for r in S["hit"].values():
        u.GameplayStatics.apply_damage(r["a"], r["health"] * 0.4, None, None, u.DamageType)
        r["stands"] = alive(r["a"])
        u.GameplayStatics.apply_damage(r["a"], r["health"] * 3, None, None, u.DamageType)
    go("damage_wait")


def damage_wait(w):
    for r in S["hit"].values():
        if r["gone"] is None and not alive(r["a"]):
            r["gone"] = round(S["t"] - S["mark"], 1)
    if S["t"] - S["mark"] < 8:
        return
    for kind, r in S["hit"].items():
        S["out"]["damage"][kind] = dict(health=r["health"], stood=r["stands"], gone_after_s=r["gone"], ok=bool(r["stands"] and r["gone"] is not None))
    log("DAMAGE", S["out"]["damage"])
    things_start(w)


def things_start(w):
    clean(w)
    S["things"] = {k: put(w, cls(k), 40000.0, 1000.0 * i) for i, k in enumerate(LOUD)}
    go("arrive")


# ---- sound against motion -----------------------------------------------------------------------------------------------------
def ear(w):
    """The game hears from the camera pawn (URTSAudioMixSubsystem)."""
    return u.GameplayStatics.get_player_pawn(w, 0).get_actor_location()


def near(yes):
    p = ear(editor().get_game_world())
    S["out"]["ear"] = [round(p.x), round(p.y), round(p.z)]
    for i, kind in enumerate(TURNS[S["turn"]]):
        S["things"][kind].set_actor_location(u.Vector(p.x + 200.0 + 100.0 * i, p.y, p.z) if yes else u.Vector(p.x + 40000.0, p.y + 1000.0 * i, p.z), False, True)


def bind():
    S["seen"].clear()
    for kind in TURNS[S["turn"]]:
        thing = S["things"][kind]
        audio = thing.get_editor_property("sound")
        audio.on_audio_playback_percent.clear()
        call = (lambda name, a: lambda _wave, percent: S["seen"].setdefault(name, []).append((percent * 24.0, a.get_loop_second())))(kind, thing)
        S["keep"].append(call)
        audio.on_audio_playback_percent.add_callable(call)


def compare(label):
    """-deterministicaudio renders sound at its own pace, so all loops of a turn drift from game time by the same amount. What counts is how
    far a thing differs from the others of its turn (apart) although their loops stand at different seconds (second). The first report (start)
    says nothing: FMixerSource::GetPlaybackPercent gives the value of the voice's last sound until the voice is ready."""
    for kind in TURNS[S["turn"]]:
        seen, thing = S["seen"].get(kind, []), S["things"][kind]
        off = [round((a - b + 12.0) % 24.0 - 12.0, 3) for a, b in seen]
        S["out"]["sound"].setdefault(kind, {})[label] = dict(sounding=thing.get_is_sounding(), reports=len(seen), start=off[0] if off else None, offset_s=off[-1] if off else None, second=round(seen[-1][1], 2) if seen else None)
    rows = [S["out"]["sound"][k][label] for k in TURNS[S["turn"]]]
    ends = [r["offset_s"] for r in rows if r["offset_s"] is not None]
    for kind, r in zip(TURNS[S["turn"]], rows):
        r["apart"] = None if r["offset_s"] is None else round(max(abs((r["offset_s"] - e + 12.0) % 24.0 - 12.0) for e in ends), 3)
        log("SOUND", label, kind, r)


def finish():
    o = S["out"]
    o["summary"] = dict(states="%d of %d" % (sum(r["ok"] for r in o["states"]), len(o["states"])), lanes="%d of %d" % (sum(r["ok"] for r in o["lanes"]), len(LANES)), damage="%d of %d" % (sum(r["ok"] for r in o["damage"].values()), len(HITTABLE)),
                        sound="%d of %d keep the second of their own motion, stop when away and come back" % (sum(1 for r in o["sound"].values() if all(r.get(k, {}).get("sounding") and r[k]["apart"] is not None and r[k]["apart"] < 0.1 for k in ("near", "back")) and not r.get("away", {}).get("sounding", True)), len(LOUD)))
    with open(OUT, "w") as f:
        json.dump(o, f, indent=1, default=str)
    S["step"] = "done"
    log("FINISHED", o["summary"])
    u.SystemLibrary.quit_editor()


def tick(delta):
    S["t"] += delta
    wait, step = S["t"] - S["mark"], S["step"]
    if step in ("busy", "done"):
        return
    try:
        w = editor().get_game_world()
        if step == "load" and wait > 12:
            S["step"] = "busy"
            prepare(editor().get_editor_world())
            u.get_editor_subsystem(u.LevelEditorSubsystem).editor_request_begin_play()
            go("pie")
        elif step == "pie" and wait > 14 and w:
            u.GameplayStatics.set_game_paused(w, False)
            u.GameplayStatics.get_player_pawn(w, 0).set_actor_location(u.Vector(0, 0, ground(w, 0, 0) + 100), False, True)      # else nobody watches the train
            start(w)
            check_state(0, "start")
            go("states")
        elif step == "states":                                       # the lie changes, its followers must
            if S["k"] >= STATES:
                go("burning")
            else:
                for tag, host in S["hosts"].items():
                    host.call_method("SetVelbertState", args=(HOSTS[tag][1][S["k"]], False))
                go("states_wait")
        elif step == "states_wait" and wait > 2.0:
            check_state(S["k"], "step %d" % S["k"])
            S["k"] += 1
            go("states")
        elif step == "burning" and wait > BURNS + 6.0:
            check_state("out", "burnt out")
            for tag, host in S["hosts"].items():                                         # back to life, then a jump as a checkpoint does it
                host.call_method("SetVelbertState", args=(HOSTS[tag][1][-2], False))
            go("jump")
        elif step == "jump" and wait > 2.0:
            check_state(-2, "alive again")
            living = living_of(w)
            for tag, host in S["hosts"].items():
                host.call_method("SetVelbertState", args=(HOSTS[tag][1][-1], True))
                living.on_host_state_set(u.Name(tag), host, True)
            check_state("out", "checkpoint, same frame")
            go("jumped")
        elif step == "jumped" and wait > 2.0:
            check_state("out", "checkpoint, 2 s later")
            for host in S["hosts"].values():
                host.destroy_actor()
            go("host_gone")
        elif step == "host_gone" and wait > 6.0:
            check_state(-1, "host gone")
            train_read("still")
            S["train"].set_velbert_state(1, False)
            go("train_run")
        elif step == "train_run" and wait > 8.0:
            train_read("running_8s")
            S["train"].set_velbert_state(1, False)                                  # again: must do nothing
            go("train_run2")
        elif step == "train_run2" and wait > 4.0:
            a, b = S["out"]["train"]["running_8s"], train_read("running_12s")
            S["out"]["train"]["speed"] = round((b["on_ring"] - a["on_ring"]) / max(b["at"] - a["at"], 0.01))
            S["train"].set_velbert_state(2, False)
            go("train_fall")
        elif step == "train_fall" and (S["train"].get_is_wrecked() or wait > 60):
            S["out"]["train"]["seconds_to_derail"] = round(wait, 1)
            go("train_lies")
        elif step == "train_lies" and wait > 5:
            train_read("wreck")
            S["train"].set_velbert_state(0, True)
            train_read("instant_0")
            S["train"].set_velbert_state(2, True)
            train_read("instant_2")
            if os.environ.get("VEL_QUICK"):                                              # crushing and damage are proven already
                things_start(w)
            else:
                go("lanes")
        elif step == "lanes":
            lanes_start(w)
        elif step == "lanes_order" and wait > 6:
            for r in S["rows"]:
                B.set_owner(r["t"], 1)
                r["t"].move_to_location(u.Vector(r["x"], 2000.0, ground(w, r["x"], 2000.0)), True, u.Rotator(0, 0, 90), False)
            go("lanes_drive")
        elif step == "lanes_drive":
            lanes_drive()
        elif step == "damage":
            damage_start(w)
        elif step == "damage_hit" and wait > 2:
            damage_hit()
        elif step == "damage_wait":
            damage_wait(w)
        elif step == "arrive" and wait > 1.5:
            bind()
            near(True)
            go("near")
        elif step == "near" and wait > 5:
            compare("near")
            near(False)
            go("away")
        elif step == "away" and wait > 4.3:
            compare("away")
            bind()
            near(True)
            go("back")
        elif step == "back" and wait > 4:
            compare("back")
            near(False)
            S["turn"] += 1
            go("arrive" if S["turn"] < len(TURNS) else "end")
        elif step == "end" and wait > 1:
            clean(w)
            go("empty")
        elif step == "empty" and wait > 2:                                               # nothing left to follow or to hear: the timer must stand
            S["out"]["timer_stands"] = not living_of(w).get_is_beating()
            log("TIMER STANDS", S["out"]["timer_stands"])
            finish()
    except Exception:  # noqa: BLE001
        log("ERROR", step, traceback.format_exc())
        finish()


u.register_slate_post_tick_callback(tick)
