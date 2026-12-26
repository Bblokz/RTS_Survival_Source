"""Look, motion, sound and cost test of the Paris living objects in a throwaway editor (living_look_test.sh).

Opens RTS_ToCopySmall, puts one of every object on it (never saved), starts PIE and
  1. photographs groups of four from the game camera (28 m away, 50 degrees down), three frames 0.7 s apart, and all from 60 m;
  2. checks that every sound follows its mesh: playback position against the shader's clock, also after the camera went away and came back;
  3. measures frame time with all objects shown and hidden, material instructions, ticking actors.
Results: Saved/Paris/living/test/result.json and PNGs.
"""
import json
import math
import os

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/living/test/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living/"
GROUPS = [["Carousel", "TerraceCanopy", "MetroSign", "StopBell"], ["TowerGirder", "TowerCables", "Awning", "ShutterPair"],
          ["VentFan", "SedativePump", "QuarantineFlag", "PennantLine"], ["SludgeBubbles", "FireBarrel", "LampCluster", "PigeonRow"]]
SPOTS = [(-420.0, -480.0), (-420.0, 480.0), (480.0, -480.0), (480.0, 480.0)]
HANG = {"TowerGirder": 760.0, "TowerCables": 960.0, "Awning": 330.0, "ShutterPair": 250.0}
S = {"virtual": [], "phase": "load", "t": 0.0, "mark": 0.0, "result": {"log": []}, "shots": [], "bench": []}
SOUND_ONLY = os.environ.get("LIV_MODE") == "sound"      # no pictures, no frame time: runs with -nullrhi
ONLY = [] if SOUND_ONLY else [g for g in os.environ.get("LIV_GROUPS", "0,1,2,3").split(",") if g]


def log(text):
    S["result"]["log"].append("%.1f %s" % (S["t"], text))
    unreal.log("PARLIV " + str(text))


def editor_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def finish():
    json.dump(S["result"], open(OUT + ("result_sound.json" if SOUND_ONLY else "result.json"), "w"), indent=1, default=str)
    S["phase"] = "done"
    unreal.SystemLibrary.quit_editor()


def ground_z(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 20000.0), unreal.Vector(x, y, -20000.0), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                                                 False, [], unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit is not None else 0.0


def centre(group):
    return unreal.Vector(0.0, (group - 1.5) * 2600.0, 0.0)


def place():
    world = editor_world()
    log("map %s" % world.get_path_name())
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    def spawn(cls, location, rotation):
        if not SOUND_ONLY:
            return actors.spawn_actor_from_class(cls, location, rotation)
        actor = unreal.MissionMapTestLibrary.map_test_spawn_actor(world, cls, location, rotation)     # the subsystem crashes without a graphics card
        actor.set_actor_location_and_rotation(location, rotation, False, True)
        return actor
    for g, group in enumerate(GROUPS):
        for (dx, dy), kind in zip(SPOTS, group):
            c = centre(g)
            z = ground_z(world, c.x + dx, c.y + dy) + HANG.get(kind, 0.0) + (4.0 if kind == "SludgeBubbles" else 0.0)
            cls = unreal.EditorAssetLibrary.load_blueprint_class(HOME + "BP_PAR_LIV_" + kind)
            # wall things and signs show their front (+X) to the camera, which looks along +X
            yaw = 180.0 if kind in ("Awning", "ShutterPair", "MetroSign", "PigeonRow", "StopBell") else 20.0
            a = spawn(cls, unreal.Vector(c.x + dx, c.y + dy, z), unreal.Rotator(0, 0, yaw))
            a.set_actor_label("LIVTEST_" + kind)
    spawn(unreal.CameraActor, unreal.Vector(0, 0, 3000), unreal.Rotator(0, 0, 0)).set_actor_label("LIVTEST_Camera")
    if SOUND_ONLY:
        return
    stats = {}
    for name in ("Materials/MI_PAR_LIV_Solid", "Materials/MI_PAR_LIV_Cloth", "Materials/MI_PAR_LIV_Sludge"):
        st = unreal.MaterialEditingLibrary.get_statistics(unreal.load_asset(HOME + name))
        stats[name.split("/")[1]] = dict(vs=st.num_vertex_shader_instructions, ps=st.num_pixel_shader_instructions, samplers=st.num_samplers)
    S["result"]["instructions"] = stats
    log("instructions %s" % stats)


def view(target, distance, pitch=50.0):
    p = math.radians(pitch)
    return unreal.Vector(target.x - distance * math.cos(p), target.y, target.z + distance * math.sin(p)), target


def put_camera(eye, look):
    cam = S["camera"]
    cam.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    cam.set_actor_location(eye, False, True)
    cam.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, look), True)
    unreal.GameplayStatics.get_player_controller(game_world(), 0).set_view_target_with_blend(cam, 0.0)


def virtual_listener(kind):
    def changed(is_virtual):
        S["virtual"].append((round(unreal.GameplayStatics.get_time_seconds(game_world()), 2), kind, bool(is_virtual)))
    return changed


def move_ear(at):
    """The game listens from above its camera pawn, not from the view target: the pawn goes along."""
    pc = unreal.GameplayStatics.get_player_controller(game_world(), 0)
    pawn = pc.get_controlled_pawn()
    if pawn:
        pawn.set_actor_location(at, False, True)
    S["ear_wanted"] = at


def log_ear(label):
    log("%s: ear wanted %s, changes of virtual state %s" % (label, S.get("ear_wanted"), S["virtual"][-24:]))
    S["virtual"].clear()


def listener(kind):
    def heard(_wave, percent):
        S["positions"][kind] = (percent * 24.0, unreal.GameplayStatics.get_time_seconds(game_world()))
    return heard


def setup_game():
    world = game_world()
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
    S["things"] = {a.get_class().get_name()[len("BP_PAR_LIV_"):-2]: a for a in actors if a.get_class().get_name().startswith("BP_PAR_LIV_")}
    S["camera"] = next(a for a in actors if a.get_actor_label() == "LIVTEST_Camera")
    S["camera"].camera_component.set_editor_property("constrain_aspect_ratio", False)
    S["camera"].camera_component.set_field_of_view(60.0)
    S["positions"] = {}
    facts = {}
    for kind, a in S["things"].items():
        mesh = a.get_component_by_class(unreal.StaticMeshComponent)
        facts[kind] = dict(tick=a.is_actor_tick_enabled(), mesh_tick=mesh.is_component_tick_enabled(), collision=str(mesh.get_collision_enabled()),
                           nav=mesh.get_editor_property("can_ever_affect_navigation"), phase=round(a.get_editor_property("PhaseSeconds"), 2),
                           slot=[round(v, 2) for v in list(mesh.get_editor_property("custom_primitive_data").get_editor_property("data"))[17:18]] if hasattr(mesh, "custom_primitive_data") else None)
        audio = a.get_component_by_class(unreal.AudioComponent)
        if audio:
            audio.on_audio_playback_percent.add_callable(listener(kind))
            audio.on_audio_virtualization_changed.add_callable(virtual_listener(kind))
            if kind != "FireBarrel":
                a.call_method("PlayInStep")       # the engine reads "report the position" only when a sound starts, so start it once more
    S["result"]["facts"] = facts
    log("objects in the game: %d %s" % (len(facts), facts))


def queue():
    for g in range(4):
        if str(g) not in ONLY:
            continue
        c = centre(g)
        c = unreal.Vector(c.x, c.y, ground_z(game_world(), c.x, c.y) + 180.0)
        for f in "0abc":
            S["shots"].append(("group%d_%s" % (g, f), view(c, 2800.0), f == "0"))
    if SOUND_ONLY:
        return
    for kind, distance in (("FireBarrel", 900.0), ("SludgeBubbles", 1100.0), ("Carousel", 1500.0)):
        at = S["things"][kind].get_actor_location()
        for f in "0ab":
            S["shots"].append(("close_%s_%s" % (kind, f), view(at + unreal.Vector(0, 0, 90.0), distance), f == "0"))
    c = unreal.Vector(0, 0, ground_z(game_world(), 0, 0))
    for f in "0a":
        S["shots"].append(("all_far_" + f, view(c, 6000.0), f == "0"))


def compare(label):
    rows, now = {}, unreal.GameplayStatics.get_time_seconds(game_world())
    S["result"][label + "_age"] = {k: round(now - when, 2) for k, (_p, when) in S["positions"].items()}
    for kind, (position, when) in S["positions"].items():
        a = S["things"][kind]
        if kind == "FireBarrel":
            continue
        want = (when + a.get_editor_property("PhaseSeconds")) % 24.0
        rows[kind] = round((position - want + 12.0) % 24.0 - 12.0, 3)
    S["result"][label] = rows
    S["result"][label + "_playing"] = {k: a.get_component_by_class(unreal.AudioComponent).is_playing() for k, a in S["things"].items() if a.get_component_by_class(unreal.AudioComponent)}
    log("%s: sound minus motion, seconds: %s; last report, seconds ago: %s" % (label, rows, S["result"][label + "_age"]))


def bench(delta):
    b = S.setdefault("b", {"i": 0, "frames": [], "mark": S["t"]})
    shown = b["i"] % 2 == 1
    if S["t"] - b["mark"] < 0.4:
        return True
    b["frames"].append(delta)
    if len(b["frames"]) >= 60:
        f = sorted(b["frames"])
        S["bench"].append((shown, round(f[len(f) // 2] * 1000, 3)))
        b["i"] += 1
        b["frames"], b["mark"] = [], S["t"]
        for a in S["things"].values():
            a.set_actor_hidden_in_game(b["i"] % 2 == 0)
    return b["i"] < 60


def tick(delta):
    S["t"] += delta
    if S.get("busy") or S["phase"] == "done":
        return
    wait = S["t"] - S["mark"]
    phase = S["phase"]
    try:
        if phase == "load" and S["t"] > 12.0:
            S["busy"] = True
            try:
                place()
            finally:
                S["busy"] = False
            S["phase"], S["mark"] = "placed", S["t"]
        elif phase == "placed" and wait > 5.0:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S["phase"], S["mark"] = "pie", S["t"]
        elif phase == "pie":
            if game_world() is not None and wait > 14.0:
                unreal.GameplayStatics.set_game_paused(game_world(), False)
                for c in ("ShowFlag.PostProcessMaterial 0", "t.MaxFPS 0", "r.VSync 0", "r.VSyncEditor 0", "r.GTSyncType 0"):
                    unreal.SystemLibrary.execute_console_command(game_world(), c)
                setup_game()
                queue()
                S["phase"], S["mark"] = "shoot", S["t"]
            elif wait > 180.0:
                log("PIE never started")
                finish()
        elif phase == "shoot":
            if not S["shots"]:
                S["phase"], S["mark"] = "sound_near", S["t"]
                c = centre(0)
                put_camera(*view(unreal.Vector(c.x, c.y, ground_z(game_world(), c.x, c.y)), 1500.0))
                move_ear(unreal.Vector(c.x, c.y, ground_z(game_world(), c.x, c.y)))
                S["positions"].clear()
                return
            name, pose, move = S["shots"][0]
            if move and not S.get("moved"):
                if wait < 2.0:                    # the last picture of the view before lands a moment after it is asked for
                    return
                put_camera(*pose)
                S["moved"], S["mark"] = True, S["t"]
                return
            if wait < (2.0 if move else 0.7):
                return
            S["shots"].pop(0)
            S["moved"], S["mark"] = False, S["t"]
            S["busy"] = True
            try:
                unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, OUT + name + ".png", camera=S["camera"])
            finally:
                S["busy"] = False
        elif phase == "sound_near" and wait > 8.0:
            log_ear("first visit")
            compare("sync_first_visit")
            move_ear(unreal.Vector(40000.0, 0.0, 0.0))
            put_camera(unreal.Vector(40000.0, 0.0, 3000.0), unreal.Vector(41000.0, 0.0, 0.0))
            S["phase"], S["mark"] = "sound_away", S["t"]
        elif phase == "sound_away" and wait > 7.3:
            log_ear("away")
            compare("away")
            S["positions"].clear()
            c = centre(0)
            move_ear(unreal.Vector(c.x, c.y, ground_z(game_world(), c.x, c.y)))
            put_camera(*view(unreal.Vector(c.x, c.y, ground_z(game_world(), c.x, c.y)), 1500.0))
            S["phase"], S["mark"] = "sound_back", S["t"]
        elif phase == "sound_back" and wait > 8.0:
            log_ear("back")
            compare("sync_after_coming_back")
            put_camera(*view(unreal.Vector(0, 0, ground_z(game_world(), 0, 0)), 6000.0))
            for a in S["things"].values():
                a.set_actor_hidden_in_game(True)
            S["phase"], S["mark"] = ("end" if SOUND_ONLY else "bench"), S["t"]
        elif phase == "bench":
            if not bench(delta):
                on = [v for shown, v in S["bench"] if shown]
                off = [v for shown, v in S["bench"] if not shown]
                pairs = sorted(a - b for a, b in zip(on, off))
                S["result"]["bench_ms"] = dict(shown=sorted(on)[len(on) // 2], hidden=sorted(off)[len(off) // 2], median_difference=round(pairs[len(pairs) // 2], 3),
                                               middle_half=[round(pairs[len(pairs) // 4], 3), round(pairs[3 * len(pairs) // 4], 3)], pairs=len(pairs))
                log("bench %s" % S["result"]["bench_ms"])
                S["phase"], S["mark"] = "end", S["t"]
        elif phase == "end" and wait > 1.0:
            finish()
    except Exception as error:  # noqa: BLE001
        import traceback
        log("ERROR in %s: %s %s" % (phase, error, traceback.format_exc()))
        finish()


os.makedirs(OUT, exist_ok=True)
unreal.register_slate_post_tick_callback(tick)
