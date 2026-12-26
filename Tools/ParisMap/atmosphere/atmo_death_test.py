"""Play test on the private copy (never saves): a burning house is shot down; its flames must be gone 0.5 s later, its smoke column, light and sound 10 s later,
and every other fire must still be there.  Pictures before, 0.7 s, 3 s and 12 s after, and of ground that nobody sees, with and without the litter of the first package.
Before that: real units in the ground fog (own squad, Soviet squad, Panther) in the river bed, in a court and in the thickest smoke, at the lowest and at normal settings.   Started by run_death_test.sh; result: PARATMO DEATH lines."""
import json
import math
import os
import traceback

import unreal

COPY = "/Game/RTS_Survival/Maps/COOP/TMP_ParisAtmo"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/death/"
LOG = os.environ.get("ATMO_LOG", "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/logs/death.log")      # a dry run without the graphics card (-nullrhi) has its own log
KILL = ("GermainWest",)
SEEN, UNSEEN = "InvNorth", "ChampsWest"
# ground that nobody sees, with the fog of war on: the river bed, a burning house with its court, open ground with smoke; then the house again without the litter of the
# first package.  "game": the player's camera over a place, "house": the test camera of look()
UNSEEN_SHOTS = [("bed", ("game", -3850, -20600, -460), False), ("court", ("house", UNSEEN), False), ("smoke", ("game", -21116, -29778, 350), False), ("court_nolitter", ("house", UNSEEN), True)]
SQUADS = "/Game/RTS_Survival/Blueprints/Squads/"
PANTHER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/PantherG/Ger_Vehicle_PantherG"
# picture, middle on the ground, then own squad, Soviet squad and tank as steps from the middle (cm).  The smoke comes first: it must not stand still when the game is paused
UNITS = [("smoke", (-19792, -16052), (0, 0), (1000, -800), (-1000, -800)), ("bed", (1080, 7900), (-60, 0), (900, -700), (-1000, -500)), ("court", (-15800, 11900), (0, 0), (650, -450), (-700, -300))]
LOOKS = [(size, "sg.EffectsQuality %d|sg.ShadowQuality %d|sg.PostProcessQuality %d|sg.TextureQuality %d" % ((q,) * 4)) for size, q in (("low", 0), ("normal", 3))]
TAG = "SpotOf_PARATMO_"
DRY = "-nullrhi" in unreal.SystemLibrary.get_command_line().lower()       # a dry run: no units, no pictures
S = {"step": "wait", "mark": 0.0, "t": 0.0, "fails": [], "shots": []}
os.makedirs(OUT, exist_ok=True)


def say(*a):
    unreal.log_warning("PARATMO DEATH " + " ".join(str(x) for x in a))


def ues():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def spots():
    found = {}
    for a in unreal.GameplayStatics.get_all_actors_of_class(ues().get_game_world(), unreal.Actor):
        for t in a.tags:
            if str(t).startswith(TAG):
                found.setdefault(str(t)[len(TAG):], []).append(a)
    return found


def host_of(key):
    r = unreal.GameplayStatics.get_all_actors_with_tag(ues().get_game_world(), "SpotHost_PARATMO_" + key)
    return r[0] if r else None


def go(step):
    S["step"], S["mark"] = step, S["t"]


def look(key):
    x, y, z, yaw = S["place"][key]
    a, b = math.radians(38), math.radians(yaw + 180 - 38)
    cam = S["cam"]
    cam.set_actor_location_and_rotation(unreal.Vector(x - 3000 * math.cos(a) * math.cos(b), y - 3000 * math.cos(a) * math.sin(b), z + 900 + 3000 * math.sin(a)),
                                        unreal.Rotator(roll=0, pitch=-38, yaw=yaw + 180 - 38), False, True)
    unreal.GameplayStatics.get_player_controller(ues().get_game_world(), 0).set_view_target_with_blend(cam, 0.0)


def audible():
    """The sound devices of this run that are real ones.  -deterministicaudio runs every sound, but into a renderer without a device ("Non-realtime Renderer")."""
    lines = [q for q in open(LOG, errors="ignore") if "Using Audio Hardware Device" in q]
    return [q.strip()[-120:] for q in lines if "Non-realtime Renderer" not in q] or ([] if lines else ["no sound device line in the log"])


def flames(key):
    return [a.get_actor_label() for a in spots().get(key, []) for c in a.get_components_by_class(unreal.NiagaraComponent) if "Flames" in c.get_editor_property("asset").get_name() and c.is_active()]


def litter():
    return [a for a in unreal.GameplayStatics.get_all_actors_of_class(ues().get_game_world(), unreal.NiagaraActor) if a.get_actor_label().startswith("PAR_LIVING_Litter")]


def unseen_view():
    name, view, without = S["fogs"][0]
    if without:
        for a in litter():
            a.set_actor_hidden_in_game(True)
        say("litter hidden:", len(litter()))
    look(view[1]) if view[0] == "house" else game_view(*view[1:])


def check_sounds():
    """What every fire really uses in the running game, against the plan of the placement."""
    plan = {f["key"]: f for f in json.load(open("D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/placed.json"))["fires"]}
    want = {"big": "Att_BerlinSpot", "mid": "Att_ParisAtmo_Fire", "small": "Att_ParisAtmo_FireSmall"}
    for key, actors in sorted(spots().items()):
        for a in actors:
            for c in a.get_components_by_class(unreal.AudioComponent):
                reach, voices, pitch = c.get_editor_property("attenuation_settings").get_name(), c.get_editor_property("concurrency_set"), c.get_editor_property("pitch_multiplier")
                limit = [(v.get_name(), v.get_editor_property("concurrency").get_editor_property("max_count")) for v in voices]
                flicker = a.get_component_by_class(unreal.PointLightComponent).get_editor_property("light_function_material").get_name()
                good = reach == want[plan[key]["size"]] and abs(pitch - plan[key]["pitch"]) < 0.005 and limit == [("SC_ParisAtmo_Fire", 3)] and a.get_attach_parent_actor() is not None
                say("sound in the game", "ok" if good else "WRONG", key, plan[key]["size"], reach, "pitch %.2f (plan %.2f)" % (pitch, plan[key]["pitch"]), "voices", limit, "flicker", flicker)
                if not good:
                    S["fails"].append("sound of %s is not as planned" % key)


def ground(x, y):
    hit = unreal.SystemLibrary.line_trace_single(ues().get_editor_world(), unreal.Vector(x, y, 1500), unreal.Vector(x, y, -900), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit else 0.0


def put(path, x, y, yaw, player):
    actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(path), unreal.Vector(x, y, ground(x, y) + 90), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
    rts = actor.get_component_by_class(unreal.RTSComponent)
    if rts:
        rts.set_editor_property("owning_player", player)
    return actor


def game_view(x, y, z):
    S["cam"].set_actor_location_and_rotation(unreal.Vector(x, y + 2650, z + 4240), unreal.Rotator(roll=0, pitch=-58, yaw=-90), False, True)
    unreal.GameplayStatics.get_player_controller(ues().get_game_world(), 0).set_view_target_with_blend(S["cam"], 0.0)


def command(text):
    for part in text.split("|"):
        unreal.SystemLibrary.execute_console_command(ues().get_game_world(), part)


def shoot(name):
    if not DRY:
        unreal.AutomationLibrary.take_high_res_screenshot(1280, 720, OUT + name + ".png", camera=S["cam"])


def tick(delta):
    """A screenshot lets the editor tick again before it returns: such an inner tick must do nothing."""
    if S.get("inside"):
        return
    S["inside"] = True
    try:
        advance(delta)
    finally:
        S["inside"] = False


def advance(delta):
    S["t"] += delta
    wait, step = S["t"] - S["mark"], S["step"]
    if step in ("busy", "done"):
        return
    try:
        if step == "wait" and wait > 8:
            S["step"] = "busy"
            loud = audible()
            if loud:                                        # nothing may be heard: no map, no play
                raise RuntimeError("this run would be heard on the speakers, stopped before anything plays: %s" % loud)
            unreal.EditorLoadingAndSavingUtils.load_map(COPY)
            sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
            sub.destroy_actors([a for a in sub.get_all_level_actors() if "MissionManager" in a.get_class().get_name()])      # no film, no waves
            # a German tank on the pavement before the first house: the fog of war picture there is "seen", the last house stays unseen
            S["heights"] = {name: ground(x, y) for name, (x, y), *_ in UNITS}
            if not DRY:                                     # without a display the editor crashes when it places an actor (it asks the view where)
                h = next(a for a in sub.get_all_level_actors() if "SpotHost_PARATMO_" + SEEN in [str(t) for t in a.tags])
                p, yaw = h.get_actor_location(), math.radians(h.get_actor_rotation().yaw)
                cls = unreal.EditorAssetLibrary.load_blueprint_class("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/PantherG/Ger_Vehicle_PantherG")
                tank = sub.spawn_actor_from_class(cls, unreal.Vector(p.x + 1300 * math.cos(yaw), p.y + 1300 * math.sin(yaw), p.z + 120), unreal.Rotator(roll=0, pitch=0, yaw=90))
                tank.get_component_by_class(unreal.RTSComponent).set_editor_property("owning_player", 1)
                say("tank before", SEEN, tank.get_actor_location())
                for name, (x, y), own, soviet, tank_at in UNITS:
                    put(SQUADS + "Ger/Squad_Ger_Mauser", x + own[0], y + own[1], -90, 1)
                    put(SQUADS + "Rus/Rus_Squad_ArmoredMosin", x + soviet[0], y + soviet[1], 90, 2)
                    put(PANTHER, x + tank_at[0], y + tank_at[1], 200, 1)
            say("units placed, ground", S["heights"])
            go("start")
        elif step == "start" and wait > 20:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            go("begin")
        elif step == "begin" and wait > 25 and ues().get_game_world():
            w = ues().get_game_world()
            unreal.GameplayStatics.set_game_paused(w, False)
            unreal.SystemLibrary.execute_console_command(w, "scalability 3")
            unreal.SystemLibrary.execute_console_command(w, "ShowFlag.PostProcessMaterial 0")
            unreal.WidgetLayoutLibrary.remove_all_widgets(w)
            S["cam"] = unreal.MissionMapTestLibrary.map_test_spawn_actor(w, unreal.CameraActor, unreal.Vector(0, 0, 9000), unreal.Rotator())
            S["cam"].camera_component.set_editor_property("constrain_aspect_ratio", False)
            S["place"] = {}
            for k in KILL + (UNSEEN,):
                h = host_of(k)
                if h is None:
                    S["fails"].append("no host for " + k)
                    continue
                p = h.get_actor_location()
                S["place"][k] = (p.x, p.y, p.z, h.get_actor_rotation().yaw)
            S["before"] = {k: [a.get_actor_label() for a in v] for k, v in spots().items()}
            S["cls"] = {k: host_of(k).get_class().get_name() for k in KILL if k in S["place"]}
            mine = [a for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor) if a.get_actor_label().startswith("PAR_ATMO_")]
            bad = []
            for a in mine:
                for c in a.get_components_by_class(unreal.PrimitiveComponent):
                    if c.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION or c.get_editor_property("can_ever_affect_navigation") or c.get_editor_property("cast_shadow"):
                        bad.append("%s.%s collision %s navigation %s shadow %s" % (a.get_actor_label(), c.get_name(), c.get_collision_enabled(), c.get_editor_property("can_ever_affect_navigation"), c.get_editor_property("cast_shadow")))
                for c in a.get_components_by_class(unreal.LightComponent):
                    if c.get_editor_property("cast_shadows"):
                        bad.append("%s casts shadows" % a.get_actor_label())
                if a.is_actor_tick_enabled():
                    bad.append("%s ticks" % a.get_actor_label())
            say("quiet check: %d actors, collision/navigation/shadow/tick problems: %s" % (len(mine), bad[:12] or "none"))
            if bad:
                S["fails"].append("%d parts are not quiet" % len(bad))
            say("spots", {k: len(v) for k, v in S["before"].items()}, "hosts", S["cls"])
            S["todo"] = [k for k in KILL if k in S["place"]]
            S["fogs"] = list(UNSEEN_SHOTS)
            check_sounds()
            S["unit_shots"] = [(n, at, size, cmds) for n, at, *_ in UNITS for size, cmds in LOOKS]
            game_view(*UNITS[0][1], S["heights"][UNITS[0][0]])
            go("units run")
        elif step == "units run" and wait > 7:             # the Soviets and the Germans see each other: a short time only, then the game stands still
            w = ues().get_game_world()
            men = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.SquadUnit)
            say("soldiers standing in the game", len(men))
            unreal.GameplayStatics.set_game_paused(w, True)
            game_view(*S["unit_shots"][0][1], S["heights"][S["unit_shots"][0][0]])
            command(S["unit_shots"][0][3])
            go("unit view")
        elif step == "unit view" and wait > 5:
            name, _at, size, _c = S["unit_shots"].pop(0)
            unreal.AutomationLibrary.finish_loading_before_screenshot()
            shoot("units_%s_%s" % (name, size))
            go("unit shot")
        elif step == "unit shot" and wait > 2:
            if S["unit_shots"]:
                name, at, _size, cmds = S["unit_shots"][0]
                game_view(*at, S["heights"][name])
                command(cmds)
                go("unit view")
                return
            unreal.GameplayStatics.set_game_paused(ues().get_game_world(), False)
            unreal.SystemLibrary.execute_console_command(ues().get_game_world(), "scalability 3")
            unreal.SystemLibrary.execute_console_command(ues().get_game_world(), "ShowFlag.PostProcessMaterial 1")
            unseen_view()
            go("fog")
        elif step == "fog" and wait > 9:
            shoot("unseen_" + S["fogs"].pop(0)[0])
            go("fogged")
        elif step == "fogged" and wait > 3:
            if S["fogs"]:
                unseen_view()
                go("fog")
                return
            for a in litter():
                a.set_actor_hidden_in_game(False)
            unreal.SystemLibrary.execute_console_command(ues().get_game_world(), "ShowFlag.PostProcessMaterial 0")
            look(S["todo"][0])
            go("settle")
        elif step == "settle" and wait > 14:
            S["key"] = S["todo"].pop(0)
            for a in spots().get(S["key"], []):
                for c in a.get_components_by_class(unreal.AudioComponent):
                    say("sound", S["key"], c.get_editor_property("sound").get_name(), "playing", c.is_playing(), "pitch %.2f volume %.2f" % (
                        c.get_editor_property("pitch_multiplier"), c.get_editor_property("volume_multiplier")), c.get_editor_property("attenuation_settings").get_name(),
                        [q.get_name() for q in c.get_editor_property("concurrency_set")])
            unreal.AutomationLibrary.finish_loading_before_screenshot()
            shoot(S["key"] + "_0_before")
            go("kill")
        elif step == "kill" and wait > 3:
            unreal.GameplayStatics.set_game_paused(ues().get_game_world(), False)
            before = flames(S["key"])
            say(S["key"], "flames burning before the kill:", len(before))
            if not before and DRY:
                say("NOTE: no effect runs without a display, so this dry run does not prove that the flames end")
            elif not before:
                S["fails"].append("%s: no flame burned before the kill, so its end proves nothing" % S["key"])
            S["killed"] = unreal.GameplayStatics.get_time_seconds(ues().get_game_world())
            unreal.GameplayStatics.apply_damage(host_of(S["key"]), 1.0e9, None, None, unreal.DamageType)
            go("cut")
        elif step == "cut" and wait > 0.5:                 # stopped flames and sparks may not burn on
            now = unreal.GameplayStatics.get_time_seconds(ues().get_game_world()) - S["killed"]
            burning = flames(S["key"])
            say(S["key"], "%.2f s of game time after the kill: flames still burning %s" % (now, burning or "none"))
            if burning:
                S["fails"].append("%s: %d flames burn on after the death" % (S["key"], len(burning)))
            shoot(S["key"] + "_1_after05s")
            go("falls")
        elif step == "falls" and wait > 2.4:
            shoot(S["key"] + "_2_after3s")
            left = spots().get(S["key"], [])
            on = [c.is_playing() for a in left for c in a.get_components_by_class(unreal.AudioComponent)]
            live = [c.is_active() for a in left for c in a.get_components_by_class(unreal.NiagaraComponent)]
            say(S["key"], "3 s after: spot actors", len(left), "sound playing", on, "effects active", live)
            go("gone")
        elif step == "gone" and wait > 9:
            now = unreal.GameplayStatics.get_time_seconds(ues().get_game_world())
            shoot(S["key"] + "_3_after12s")
            left = spots().get(S["key"], [])
            say(S["key"], "%.1f s of game time after the kill: spot actors %d, host still there %s" % (now - S["killed"], len(left), host_of(S["key"]) is not None))
            if left:
                S["fails"].append("%s: %d actors left" % (S["key"], len(left)))
            go("next")
        elif step == "next" and wait > 3:
            if S["todo"]:
                look(S["todo"][0])
                go("settle")
                return
            after = spots()
            for k, v in S["before"].items():
                if k not in KILL and len(after.get(k, [])) != len(v):
                    S["fails"].append("%s changed: %d -> %d" % (k, len(v), len(after.get(k, []))))
            loud = audible()
            say("sound devices opened that can be heard:", loud or "none")
            if loud:
                S["fails"].append("a real sound device was opened")
            say("other fires untouched:", sorted(k for k in after))
            say("PASS" if not S["fails"] else "FAIL " + "; ".join(S["fails"]))
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
            go("quit")
        elif step == "quit" and wait > 6:
            S["step"] = "done"
            unreal.SystemLibrary.quit_editor()
    except Exception:  # noqa: BLE001
        say("ERROR", traceback.format_exc())
        S["step"] = "done"
        unreal.SystemLibrary.quit_editor()


unreal.register_slate_post_tick_callback(tick)
