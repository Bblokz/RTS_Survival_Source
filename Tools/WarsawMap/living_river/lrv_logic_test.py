"""Crush, damage and sound test of the riverside objects on RTS_ToCopySmall, without a graphics card (lrv_test.sh logic). Never saves.

  1 every object is driven at by the lightest tank that must crush it, three also by one that must not; the reed bed counts its plants
  2 every object is destroyed by damage: it must be gone after its sink time and its sound must stop
  3 every loop is compared with its mesh, near, 400 m away and near again (method of living_sound_test.py: the objects move, not the ear)
Result: Saved/Warsaw/living_river/test/result_logic.json"""
import json
import os
import math
import sys
import traceback

import unreal as u

sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/", "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/living_river/"]
import gh_battle_test as B      # noqa: E402  (unit classes, owner, clean up)

OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/living_river/test/result_logic.json"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingRiver/BP_WAR_LRV_"
NEED = dict(HatchCover="medium", Gangway="light", FerryCable="light", BellBuoy="medium", RiverGauge="light", SludgeHeave="light", SignalArm="light", WagonTarp="heavy",
            ApeCage="medium", PragaShrine="medium", BathingCabins="light", GrainConveyor="medium", ChaffCyclone="medium", HarvestBanner="light", SandBoat="medium", FairwayWisps="light", SteamerAwning="light")
ONLY = [k for k in os.environ.get("LRV_KEYS", "").split(",") if k]          # test only these objects (own result file)
# lane = where the tank passes, measured from the pivot along X; height of the pivot
SHIFT, UP = dict(Gangway=430.0, FerryCable=-1300.0, GrainConveyor=-240.0), dict(Gangway=335.0)
LANES = [(k, v, True) for k, v in NEED.items() if k != "FerryCable"] + [("ReedBed", "light", True), ("HatchCover", "light", False), ("ApeCage", "light", False), ("WagonTarp", "medium", False), ("FerryCable", "light", True), ("SandBoat", "light", False)]
if ONLY:
    NEED, LANES = {k: v for k, v in NEED.items() if k in ONLY}, [q for q in LANES if q[0] in ONLY]
    OUT = OUT.replace("result_logic", "result_logic_new")
PER_BATCH, STEP, X0 = 9, 1700.0, -7000.0
KINDS = list(NEED)
TURNS = [KINDS[i:i + 4] for i in range(0, len(KINDS), 4)]
S = dict(t=0.0, mark=0.0, step="load", batch=0, turn=0, seen={}, keep=[], out=dict(lanes=[], damage={}, sound={}))


def log(*a):
    u.log("WARLRV " + " ".join(str(x) for x in a))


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


def put(w, cls, x, y, yaw=0.0, up=0.0):
    return u.MissionMapTestLibrary.map_test_spawn_actor(w, cls, u.Vector(x, y, ground(w, x, y) + up), u.Rotator(0, 0, yaw))


def cls(kind):
    c = u.load_class(None, "%s%s.BP_WAR_LRV_%s_C" % (HOME, kind, kind))
    if c is None:
        raise RuntimeError("no Blueprint " + kind)
    return c


def ours(w):
    return [a for a in u.GameplayStatics.get_all_actors_of_class(w, u.Actor) if alive(a) and a.get_class().get_name().startswith("BP_WAR_LRV_")]


def clean(w):
    B.clear_units(w)
    for a in ours(w):
        a.destroy_actor()


def lanes_start(w):
    clean(w)
    S["rows"] = []
    for k, (kind, tank, must) in enumerate(LANES[S["batch"] * PER_BATCH:(S["batch"] + 1) * PER_BATCH]):
        x = X0 + k * STEP
        a = put(w, cls(kind), x - SHIFT.get(kind, 0.0), 0.0, 0.0, UP.get(kind, 0.0))
        t = put(w, u.load_class(None, B.FACTION["ger"][tank]), x, -1900.0, 90.0, 110.0)
        S["rows"].append(dict(kind=kind, tank=tank, must=must, a=a, t=t, x=x, at=None, near=1e9, plants=a.get_num_standing_plants() if kind == "ReedBed" else None))
    go("lanes_order")


def lanes_drive(w):
    for r in S["rows"]:
        if not alive(r["a"]):
            r["at"] = r["at"] or round(S["t"] - S["mark"], 1)
        elif alive(r["t"]):
            p, q = r["t"].get_actor_location(), r["a"].get_actor_location()
            r["near"] = min(r["near"], abs(p.y - q.y))
            if r["kind"] == "ReedBed":
                r["left"] = r["a"].get_num_standing_plants()
    if S["t"] - S["mark"] < 34:
        return
    for r in S["rows"]:
        end = r["t"].get_actor_location() if alive(r["t"]) else None
        hit = r["left"] < r["plants"] if r["kind"] == "ReedBed" else r["at"] is not None
        row = dict(kind=r["kind"], tank=r["tank"], crushed=hit, gone_after_s=r["at"], expected=r["must"], nearest_y_cm=round(r["near"]), tank_end_y=round(end.y) if end else None, ok=hit == r["must"])
        if r["kind"] == "ReedBed":
            row.update(plants=r["plants"], standing_after=r["left"])
        S["out"]["lanes"].append(row)
        log("LANE", row)
    S["batch"] += 1
    go("lanes" if S["batch"] * PER_BATCH < len(LANES) else "damage")


def damage_start(w):
    clean(w)
    S["hit"] = {}
    for k, kind in enumerate(KINDS):
        a = put(w, cls(kind), -7000.0 + 1000.0 * k, 3000.0 * (k % 2), 0.0, UP.get(kind, 0.0))
        S["hit"][kind] = dict(a=a, health=a.get_editor_property("health"), gone=None)
    go("damage_hit")


def damage_hit(w):
    for kind, r in S["hit"].items():
        u.GameplayStatics.apply_damage(r["a"], r["health"] * 0.4, None, None, u.DamageType)
        r["after_40"] = round(r["a"].get_editor_property("health"))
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
        S["out"]["damage"][kind] = dict(health=r["health"], after_40_percent=r["after_40"], stood=r["stands"], gone_after_s=r["gone"], ok=r["stands"] and r["gone"] is not None)
        log("DAMAGE", kind, S["out"]["damage"][kind])
    clean(w)
    S["things"] = {k: put(w, cls(k), 40000.0, 1000.0 * i) for i, k in enumerate(KINDS)}
    go("arrive")


# ---- sound against motion ------------------------------------------------------------------------------------------------
def now():
    return u.GameplayStatics.get_time_seconds(editor().get_game_world())


def near(yes):
    for i, kind in enumerate(TURNS[S["turn"]]):
        S["things"][kind].set_actor_location(u.Vector(300.0 + 150.0 * i, 0, 0) if yes else u.Vector(40000.0, 1000.0 * i, 0), False, True)


def bind():
    S["seen"].clear()
    for kind in TURNS[S["turn"]]:
        audio = S["things"][kind].get_component_by_class(u.AudioComponent)
        audio.on_audio_playback_percent.clear()
        call = (lambda name: lambda _wave, percent: S["seen"].setdefault(name, []).append((percent * 24.0, now())))(kind)
        S["keep"].append(call)
        audio.on_audio_playback_percent.add_callable(call)


def compare(label):
    for kind in TURNS[S["turn"]]:
        seen, phase = S["seen"].get(kind, []), S["things"][kind].get_editor_property("PhaseSeconds")
        steps = [b[0] - a[0] for a, b in zip(seen, seen[1:])]
        usual = sorted(steps)[len(steps) // 2] if steps else 0.0
        starts = [i for i in range(len(seen)) if i == 0 or abs((steps[i - 1] - usual + 12.0) % 24.0 - 12.0) > 1.0]
        off = [round((seen[i][0] - (seen[i][1] + phase) % 24.0 + 12.0) % 24.0 - 12.0, 3) for i in starts]
        S["out"]["sound"].setdefault(kind, {})[label] = dict(starts=len(starts), offset_s=off[-1] if off else None, reports=len(seen), last_ago=round(now() - seen[-1][1], 2) if seen else None)
        log("SOUND", label, kind, S["out"]["sound"][kind][label])


def finish():
    with open(OUT, "w") as f:
        json.dump(S["out"], f, indent=1, default=str)
    S["step"] = "done"
    log("FINISHED lanes ok %d of %d, damage ok %d of %d" % (sum(r["ok"] for r in S["out"]["lanes"]), len(LANES), sum(r["ok"] for r in S["out"]["damage"].values()), len(KINDS)))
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
            sms = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
            S["out"]["screens"] = {p.split(".")[-1]: [round(v, 3) for v in sms.get_lod_screen_sizes(u.load_asset(p))] for p in u.EditorAssetLibrary.list_assets(HOME.rsplit("/", 1)[0] + "/Meshes")}
            log("SCREENS", S["out"]["screens"])
            u.get_editor_subsystem(u.LevelEditorSubsystem).editor_request_begin_play()
            go("pie")
        elif step == "pie" and wait > 14 and w:
            u.GameplayStatics.set_game_paused(w, False)
            go("lanes")
        elif step == "lanes":
            lanes_start(w)
        elif step == "lanes_order" and wait > 6:
            for r in S["rows"]:
                B.set_owner(r["t"], 1)
                r["t"].move_to_location(u.Vector(r["x"], 2000.0, ground(w, r["x"], 2000.0)), True, u.Rotator(0, 0, 90), False)
            go("lanes_drive")
        elif step == "lanes_drive":
            lanes_drive(w)
        elif step == "damage":
            damage_start(w)
        elif step == "damage_hit" and wait > 2:
            damage_hit(w)
        elif step == "damage_wait":
            damage_wait(w)
        elif step == "arrive" and wait > 1.5:
            bind()
            for kind in TURNS[S["turn"]]:
                S["things"][kind].call_method("PlayInStep")
            go("in")
        elif step == "in" and wait > 1.5:
            near(True)
            go("near")
        elif step == "near" and wait > 6:
            compare("first")
            near(False)
            go("away")
        elif step == "away" and wait > 7.3:
            compare("away")
            bind()
            near(True)
            go("back")
        elif step == "back" and wait > 6:
            compare("back")
            near(False)
            S["turn"] += 1
            go("arrive" if S["turn"] < len(TURNS) else "end")
        elif step == "end" and wait > 1:
            finish()
    except Exception:  # noqa: BLE001
        log("ERROR", step, traceback.format_exc())
        finish()


u.register_slate_post_tick_callback(tick)
