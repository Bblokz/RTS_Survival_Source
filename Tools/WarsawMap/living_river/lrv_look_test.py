"""Pictures and cost of the riverside objects (lrv_test.sh look, holds the graphics slot). Never saves.

1. RTS_ToCopySmall in play: three frames per object of ONCE from the game camera's angle, at chosen moments of its loop; ticking.
2. A private copy of the newest Ger_Warschau, this package placed by its own rules, in play for 20 s or more:
   view_<name>_a|b.png  terrain's river pictures, twice, 1 s apart (lrv_sheet.py measures what moved, and where our pieces are);
   near_<Object>_a|b.png  the newer objects where they stand;
   fog_<usual|widest>_<n>_with|without.png  a rifle squad and a Panzer IV in a fog patch, with and without the fog;
   frame time at 05 and 30 with the package shown and hidden in turn.
Results: Saved/Warsaw/living_river/test/, result_look.json"""
import json
import math
import os
import shutil
import time
import traceback

import sys

import unreal as u

sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/living_river/", "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/"]
from lrv_look_shots import SHOTS    # noqa: E402

OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/living_river/test/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingRiver/"
ONCE = ("HatchCover", "PragaShrine", "BathingCabins", "GrainConveyor", "ChaffCyclone", "DustStreak", "SteamerAwning", "SandBoat", "FairwayWisps", "MarshFog")
MAP_ONLY = os.environ.get("LRV_MAP_ONLY") == "1"        # part 2 only, starts on an empty map
LIMIT = float(os.environ.get("LRV_LIMIT", "1000"))         # seconds; then it saves what it has and leaves
DRY = os.environ.get("LRV_DRY") == "1"        # rehearsal without a graphics card: everything but the pictures
KINDS = [k for k in SHOTS if k in ONCE and not DRY and not MAP_ONLY and u.EditorAssetLibrary.does_asset_exist(HOME + "BP_WAR_LRV_" + k)]
S = dict(started=time.time(), t=0.0, mark=0.0, step="load", queue=[], bench=[], out=dict(log=[]))


def log(text):
    S["out"]["log"].append(str(text))
    u.log("WARLRV " + str(text))


def editor():
    return u.get_editor_subsystem(u.UnrealEditorSubsystem)


def go(step):
    S["step"], S["mark"] = step, S["t"]


def ground(w, x, y):
    h = u.SystemLibrary.line_trace_single(w, u.Vector(x, y, 20000), u.Vector(x, y, -20000), u.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], u.DrawDebugTrace.NONE, True)
    return h.to_tuple()[4].z if h and h.to_tuple()[0] else 0.0


def spot(i):
    return (i % 4 - 1.5) * 1900.0, (i // 4 - 1.5) * 3600.0


def place():
    w = editor().get_editor_world()
    for i, kind in enumerate(KINDS):
        x, y = spot(i)
        a = u.MissionMapTestLibrary.map_test_spawn_actor(w, u.EditorAssetLibrary.load_blueprint_class(HOME + "BP_WAR_LRV_" + kind), u.Vector(x, y, ground(w, x, y) + {"Gangway": 335, "SteamerAwning": 420, "MarshFog": 40}.get(kind, 2)),
                                       u.Rotator(0, 0, {"FerryCable": 90.0, "Gangway": 150.0, "WagonTarp": 70.0, "GrainConveyor": 110.0, "DustStreak": 80.0, "ChaffCyclone": 100.0}.get(kind, 200.0)))
        a.set_actor_label("LRVTEST_" + kind)
    u.MissionMapTestLibrary.map_test_spawn_actor(w, u.CameraActor, u.Vector(0, 0, 3000), u.Rotator(0, 0, 0)).set_actor_label("LRVTEST_Camera")
    stats = {}
    for name in ("MI_WAR_LRV_Solid", "MI_WAR_LRV_Turn", "MI_WAR_LRV_Cloth", "MI_WAR_LRV_Sludge", "M_WAR_LRV_DustStreak", "M_WAR_LRV_MarshFog"):
        if not u.EditorAssetLibrary.does_asset_exist(HOME + "Materials/" + name):
            continue
        s = u.MaterialEditingLibrary.get_statistics(u.load_asset(HOME + "Materials/" + name))
        stats[name] = dict(vs=s.num_vertex_shader_instructions, ps=s.num_pixel_shader_instructions, samplers=s.num_samplers)
    S["out"]["instructions"] = stats
    log("instructions %s" % stats)


def aim(look, distance, pitch=50.0):
    p = math.radians(pitch)
    cam, eye = S["camera"], u.Vector(look.x - distance * math.cos(p), look.y, look.z + distance * math.sin(p))
    cam.set_actor_location(eye, False, True)
    cam.set_actor_rotation(u.MathLibrary.find_look_at_rotation(eye, look), True)
    u.GameplayStatics.get_player_controller(editor().get_game_world(), 0).set_view_target_with_blend(cam, 0.0)


def mesh_of(a):
    return next((c for c in a.get_components_by_class(u.StaticMeshComponent) if c.get_name() in ("MainMesh", "Mesh")), None)


def start(w):
    actors = u.GameplayStatics.get_all_actors_of_class(w, u.Actor)
    S["things"] = {a.get_class().get_name()[len("BP_WAR_LRV_"):-2]: a for a in actors if a.get_class().get_name().startswith("BP_WAR_LRV_")}
    S["camera"] = next(a for a in actors if a.get_actor_label() == "LRVTEST_Camera")
    S["camera"].root_component.set_mobility(u.ComponentMobility.MOVABLE)
    S["camera"].camera_component.set_editor_property("constrain_aspect_ratio", False)
    S["camera"].camera_component.set_field_of_view(60.0)
    S["out"]["ticking"] = {k: [a.is_actor_tick_enabled()] + [c.get_name() for c in a.get_components_by_class(u.ActorComponent) if c.is_component_tick_enabled()] for k, a in S["things"].items()}
    log("ticking %s" % S["out"]["ticking"])
    for kind in KINDS:
        for f, second in zip("abc", SHOTS[kind][2]):
            S["queue"].append((kind, f, second))


def shoot(w):
    wait = S["t"] - S["mark"]
    if not S["queue"] and not S.get("task"):
        if wait > 2.0:
            save()
            u.get_editor_subsystem(u.LevelEditorSubsystem).editor_request_end_play()
            go("ended")
        return
    if S.get("task"):                               # a picture is taken some frames later: wait for it before the camera or the phase moves
        if not S["task"].is_task_done():
            return
        S["task"], S["mark"] = None, S["t"]
        return
    kind, f, second = S["queue"][0]
    if S.get("seen") != kind:                       # a new view: move, let the picture settle
        if wait < 0.8:
            return
        if kind == "all":
            aim(u.Vector(0, 0, ground(w, 0, 0)), 9000.0)
        else:
            a = S["things"][kind].get_actor_location()
            d, h, _s = SHOTS[kind]
            z = ground(w, a.x, a.y)
            aim(u.Vector(a.x, a.y, a.z + h - (335 if kind == "Gangway" else 0)), float(d))
        S["seen"], S["mark"], S["posed"] = kind, S["t"], False
        return
    if not S.get("posed"):
        if wait < (2.2 if f in ("a", "") else 0.6):
            return
        mesh = mesh_of(S["things"][kind]) if kind != "all" else None
        if mesh and kind not in ("DustStreak", "MarshFog"):      # hold the asked moment under the camera: the phase is moved, the clock runs on
            mesh.set_custom_primitive_data_float(17, second - 0.10 - u.GameplayStatics.get_time_seconds(w))
        S["posed"], S["mark"] = True, S["t"]
        return
    if wait < 0.10:
        return
    S["queue"].pop(0)
    S["posed"], S["mark"] = False, S["t"]
    S["task"] = u.AutomationLibrary.take_high_res_screenshot(1280, 720, OUT + (kind + "_" + f if f else kind) + ".png", camera=S["camera"])


COPY = HOME + "TMP_WarsawLook"
COPY_FILE = COPY.replace("/Game/", "D:/UE5Projects/RTS_Survival/Content/") + ".umap"
MAP_FILE = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Warschau.umap"
NEAR = dict(MarshFog=4200, SteamerAwning=3000, SandBoat=2800, FairwayWisps=3000, DustStreak=3400, Smoulder=2800, HatchCover=2400, HarvestBanner=2400)
UNITS = ("Ger_Inf_Mauser", "Ger_Vehicle_PanzerIV")


def save():
    with open(OUT + "result_look.json", "w") as f:
        json.dump(S["out"], f, indent=1, default=str)


def map_open():
    """A copy of the map as it is saved now, not when this job was queued. Working on a copy keeps the real file free for terrain."""
    import lrv_place
    S.pop("things", None)
    S.pop("camera", None)
    for _ in range(30):
        before = os.stat(MAP_FILE)
        shutil.copyfile(MAP_FILE, COPY_FILE)
        after = os.stat(MAP_FILE)
        if (before.st_size, before.st_mtime) == (after.st_size, after.st_mtime) and time.time() - after.st_mtime > 20:
            break
        time.sleep(5)
    S["out"]["map_saved_at"] = time.strftime("%m-%d %H:%M:%S", time.localtime(after.st_mtime))
    log("map of %s" % S["out"]["map_saved_at"])
    u.EditorLoadingAndSavingUtils.load_map(COPY)
    world = editor().get_editor_world()
    assert world.get_path_name().startswith(COPY), world.get_path_name()
    r = lrv_place.run(world, lambda c, at, rot: u.MissionMapTestLibrary.map_test_spawn_actor(world, c, at, rot), lrv_place.SAVED + "dry_run.json")
    log("placed %d, coverage %s" % (r["total"], json.dumps(r["coverage"])))
    S["placed"] = r["placed"]
    S["terrain_views"] = [(v[0], v[1], v[2]) for v in lrv_place.coverage.views() if "@" not in v[0]]
    u.MissionMapTestLibrary.map_test_spawn_actor(world, u.CameraActor, u.Vector(*S["terrain_views"][0][1]), u.Rotator(0, 0, 0)).set_actor_label("LRVTEST_Camera")


def on_map(prefix):
    return [a for a in u.GameplayStatics.get_all_actors_of_class(editor().get_game_world(), u.Actor) if a.get_actor_label().startswith(prefix)]


def look(eye, pitch):
    S["camera"].set_actor_location(u.Vector(*eye), False, True)
    S["camera"].set_actor_rotation(u.Rotator(0, -pitch, -90), True)
    u.GameplayStatics.get_player_controller(editor().get_game_world(), 0).set_view_target_with_blend(S["camera"], 0.0)


def over(at, arm, pitch=58.0, up=0.0):
    p = math.radians(pitch)
    return (at[0], at[1] + arm * math.cos(p), at[2] + up + arm * math.sin(p))


def show_ours(on, only=None):
    for a in S["ours"]:
        if only is None or a in only:
            a.set_actor_hidden_in_game(not on)
            for c in a.get_components_by_class(u.NiagaraComponent):
                c.set_paused(not on)


def seconds():
    return u.GameplayStatics.get_time_seconds(editor().get_game_world())


def picture(name):
    """Waits until the picture is really taken: otherwise the camera has moved on."""
    if DRY:
        S["out"].setdefault("taken", {})[name] = round(seconds() - S["play_from"], 2)
        return
    file, taken = OUT + name + ".png", S["out"].setdefault("taken", {})
    if os.path.exists(file):
        os.remove(file)
    until = time.time() + (25 if taken else 60)     # the first one may wait for shaders
    task = u.AutomationLibrary.take_high_res_screenshot(1600, 900, file, camera=S["camera"])
    taken[name] = round(seconds() - S["play_from"], 2)
    while not task.is_task_done() or not os.path.exists(file) or os.path.getsize(file) < 50000:
        if time.time() > until:                     # give the graphics card back at once
            raise RuntimeError("picture %s was not taken (task done: %s, file: %s)" % (name, task.is_task_done(), os.path.exists(file)))
        yield 0.0


def boxes(eye, pitch):
    """Where our pieces are in a picture of 1600 x 900: label, x, y, half size in pixels."""
    import lrv_coverage as cov
    sizes, rows = cov.load_sizes(), []
    for p in S["placed"]:
        kind = cov.kind_of(p["label"])
        q = cov.centre(kind, sizes, p["at"], p["yaw"])
        c, s_ = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
        dx, dy, dz = q[0] - eye[0], q[1] - eye[1], q[2] - eye[2]
        depth = -dy * c - dz * s_
        if depth <= 0:
            continue
        x, y = 800 + 800 * dx / depth, 450 - 800 * (-dy * s_ + dz * c) / depth
        half = 800 * (cov.SOFT[kind][0] if kind in cov.SOFT else max([v[1] for v in sizes.get(kind, dict(parts=[(0, 300)]))["parts"]] + [200]) / 2) / depth
        if -half < x < 1600 + half and -half < y < 900 + half:
            rows.append((p["label"], round(x), round(y), round(half)))
    return rows


def session():
    """The whole visit to the running map as one story; every yield waits that many seconds."""
    w = editor().get_game_world()
    u.GameplayStatics.set_game_paused(w, False)
    for c in ("scalability 3", "ShowFlag.PostProcessMaterial 0", "t.MaxFPS 0", "r.VSync 0", "r.VSyncEditor 0"):
        u.SystemLibrary.execute_console_command(w, c)
    S["camera"] = on_map("LRVTEST_Camera")[0]
    S["camera"].root_component.set_mobility(u.ComponentMobility.MOVABLE)
    S["camera"].camera_component.set_editor_property("constrain_aspect_ratio", False)
    S["camera"].camera_component.set_field_of_view(90.0)
    S["ours"], S["play_from"] = on_map("WAR_LRV_"), seconds()
    log("in play: %d of our pieces" % len(S["ours"]))
    look(*S["terrain_views"][1][1:])
    until = S["t"] + 200
    while seconds() - S["play_from"] < 22 and S["t"] < until:
        yield 0.5
    S["out"]["boxes"] = {}
    for name, eye, pitch in S["terrain_views"]:
        look(eye, pitch)
        S["out"]["boxes"][name] = boxes(eye, pitch)
        yield 3.0
        yield from picture("view_%s_a" % name)
        from_ = S["out"]["taken"]["view_%s_a" % name] + S["play_from"]
        while seconds() - from_ < 1.0:
            yield 0.0
        yield from picture("view_%s_b" % name)
    save()
    seen = set()
    for p in S["placed"]:
        kind = p["label"].split("_")[2]
        if kind in seen or kind not in NEAR:
            continue
        seen.add(kind)
        look(over(p["at"], NEAR[kind], 52.0, 560.0 if kind == "HarvestBanner" else 150.0), 52.0)
        for f, pause in (("a", 2.5), ("b", 1.0)):
            yield pause
            yield from picture("near_%s_%s" % (kind, f))
    save()
    yield from fog()
    yield from cost()


def cost():
    S["out"]["cost_ms"] = {}
    for name, eye, pitch in S["terrain_views"]:
        if name not in ("05_island", "30_riverbed_wide"):
            continue
        look(eye, pitch)
        yield 3.0
        rows = {True: [], False: []}
        for k in range(20):
            on = k % 2 == 0
            show_ours(on)
            yield 0.4
            frames = []
            while len(frames) < 50:
                yield 0.0
                frames.append(S["delta"])
            rows[on].append(sorted(frames)[25] * 1000)
        show_ours(True)
        d = sorted(a - b for a, b in zip(rows[True], rows[False]))
        S["out"]["cost_ms"][name] = dict(shown=round(sorted(rows[True])[5], 3), hidden=round(sorted(rows[False])[5], 3), median_difference=round((d[4] + d[5]) / 2, 3), middle_half=[round(d[2], 3), round(d[7], 3)], pairs=len(d))
        log("cost %s %s" % (name, S["out"]["cost_ms"][name]))
    save()


def fog():
    """A rifle squad and a Panzer IV side by side in a fog patch; four moments at the usual zoom, two at the widest, each with and without the fog."""
    import gh_battle_test as B
    w = editor().get_game_world()
    patch = next(a for a in S["ours"] if "_MarshFog_" in a.get_actor_label())
    q = patch.get_actor_location()
    bed = B.ground(w, q.x, q.y)
    before = set(u.GameplayStatics.get_all_actors_of_class(w, u.Actor))
    for cls, x, up in ((B.FACTION["ger"]["infantry"], q.x + 330, 110), (B.FACTION["ger"]["medium"], q.x - 330, 110)):
        u.MissionMapTestLibrary.map_test_spawn_actor(w, u.load_class(None, cls), u.Vector(x, q.y, B.ground(w, x, q.y) + up), u.Rotator(0, 0, 60))
    look(over((q.x, q.y, q.z), 3000.0), 58.0)
    yield 6.0
    new = [a for a in u.GameplayStatics.get_all_actors_of_class(w, u.Actor) if a not in before]
    men = [a for a in new if a.get_class().get_name().startswith(UNITS[0])]
    for k, a in enumerate(men):                                  # the squad spawns where its rules say: bring the men into the patch
        a.set_actor_location(u.Vector(q.x + 200 + 130 * (k % 4), q.y - 110 + 220 * (k // 4), bed + 95), False, True)
    yield 3.0
    tank = [a for a in new if a.get_class().get_name().startswith(UNITS[1])]
    at = lambda a: [round(v) for v in (a.get_actor_location().x, a.get_actor_location().y, a.get_actor_location().z)]   # noqa: E731
    S["out"]["fog"] = dict(patch=patch.get_actor_label(), at=[round(q.x), round(q.y), round(q.z)], bed=round(bed), men=[at(a) for a in men], tank=[at(a) for a in tank], new=sorted({a.get_class().get_name() for a in new})[:20])
    log("fog %s" % S["out"]["fog"])
    for zoom, arm, moments in (("usual", 3000.0, 4), ("widest", 5200.0, 2)):
        look(over((q.x, q.y, q.z), arm), 58.0)
        yield 2.0
        for n in range(moments):
            patch.set_actor_hidden_in_game(False)
            yield 5.0
            yield from picture("fog_%s_%d_with" % (zoom, n))
            patch.set_actor_hidden_in_game(True)
            yield 0.3
            yield from picture("fog_%s_%d_without" % (zoom, n))
    patch.set_actor_hidden_in_game(False)
    save()


def finish():
    S["step"] = "done"
    log("FINISHED")
    save()
    u.SystemLibrary.quit_editor()


def tick(delta):
    S["t"] += delta
    wait, step = S["t"] - S["mark"], S["step"]
    if step in ("busy", "done"):
        return
    try:
        w = editor().get_game_world()
        if step != "load" and time.time() - S["started"] > LIMIT:
            log("time is up in step %s, last picture %s" % (step, list(S["out"].get("taken", {}))[-1:]))
            finish()
        elif step == "load" and S["t"] > 6 and MAP_ONLY:
            go("ended")
        elif step == "load" and S["t"] > 12:
            S["step"] = "busy"
            place()
            go("placed")
        elif step == "placed" and wait > 6:
            u.get_editor_subsystem(u.LevelEditorSubsystem).editor_request_begin_play()
            go("pie")
        elif step == "pie" and wait > 14 and w:
            u.GameplayStatics.set_game_paused(w, False)
            for c in ("scalability 3", "ShowFlag.PostProcessMaterial 0", "t.MaxFPS 0", "r.VSync 0", "r.VSyncEditor 0", "r.GTSyncType 0"):
                u.SystemLibrary.execute_console_command(w, c)
            start(w)
            go("shoot")
        elif step == "pie" and wait > 240:
            log("ERROR play never started")
            finish()
        elif step == "shoot":
            shoot(w)
        elif step == "ended" and wait > (1 if MAP_ONLY else 8) and not w:
            S["step"] = "busy"
            map_open()
            go("opened")
        elif step == "opened" and wait > 10:
            u.get_editor_subsystem(u.LevelEditorSubsystem).editor_request_begin_play()
            go("map_pie")
        elif step == "map_pie" and wait > 25 and w:
            S["story"], S["next"] = session(), 0.0
            go("map")
        elif step == "map_pie" and wait > 280:
            log("ERROR play never started on the map")
            finish()
        elif step == "map" and S["t"] >= S["next"]:
            if S.get("inside"):                     # taking a picture lets the editor tick once more from inside
                return
            S["delta"], S["inside"] = delta, True
            pause = next(S["story"], None)
            S["inside"] = False
            if pause is None:
                finish()
            else:
                S["next"] = S["t"] + pause
    except Exception:  # noqa: BLE001
        log("ERROR %s %s" % (step, traceback.format_exc()))
        finish()


u.register_slate_post_tick_callback(tick)
