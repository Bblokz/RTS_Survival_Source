"""Pictures of every object, smoke, fire and bird from the game camera's angle at chosen moments of the loop, then the placed city and its frame time on this package's map copy:  sh test.sh look
Light and air as on Ger_Warschau (terrain/warsaw_map_build.py step_light). Results: Saved/Warsaw/livingcity/shots/<Name>_a|b.jpg, result_look.json"""
import math

import sys
sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity", "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain"]
from test_kit import *      # noqa: E402,F401,F403

P, A = "BP_WAR_LCT_", "Atmosphere/"
# name: Blueprint or system, camera distance, height of the picture's middle, two moments of the loop, yaw, height above the ground
SHOTS = {k: (P + b, *rest) for k, b, *rest in (
    ("SoupKitchen", "SoupKitchen", 1700, 110, (2.0, 3.2), 80, 0), ("FoodBell", "FoodBell", 1300, 130, (0.6, 1.6), 80, 0), ("Flywheel", "Flywheel", 1700, 130, (0.3, 0.9), 90, 0), ("SteamValve", "SteamValve", 1500, 110, (1.0, 4.0), 90, 0), ("GrainHoist", "GrainHoist", 2000, -300, (3.0, 9.0), 90, 800),
    ("WashingLine", "WashingLine", 1700, -20, (1.0, 2.2), 80, 520), ("WashingYard", "WashingYard", 1700, 150, (1.0, 2.2), 75, 0), ("ArmbandLine", "ArmbandLine", 1900, -20, (1.0, 1.8), 85, 640), ("SignBoot", "SignBoot", 1100, 0, (0.6, 1.8), 60, 345), ("SignKey", "SignKey", 1100, 0, (0.6, 1.8), 60, 345),
    ("StreetClock", "StreetClock", 1700, 260, (1.0, 1.6), 85, 0), ("TrolleyArc", "TrolleyArc", 2400, 250, (1.0, 2.2), 85, 0), ("TheatreCurtain", "TheatreCurtain", 2400, 330, (1.0, 2.6), 62, 0), ("LeafWhirl", "LeafWhirl", 1500, 40, (1.0, 2.0), 0, 0), ("Scarecrow", "Scarecrow", 1200, 130, (0.6, 1.4), 85, 0),
    ("WindPiano", "WindPiano", 1300, 60, (1.0, 1.6), 50, 0), ("FieldCabbage", "FieldCabbage", 1700, 20, (0, 1), 10, 0), ("FieldBean", "FieldBean", 1900, 90, (0, 1), 12, 0), ("FieldNettle", "FieldNettle", 1700, 50, (0, 1), 0, 0), ("RoostPigeon", "RoostPigeon", 1300, 10, (0, 1), 0, 0), ("RoostGull", "RoostGull", 1300, 10, (0, 1), 0, 0))}
SMOKES = {k: (A + b, d, up, (0, 2.5), 0, z) for k, b, d, up, z in (("Fire", "BP_WAR_ATM_Fire", 1800, 60, 300), ("Column_Big", "Threads/NS_WAR_ATM_Column_Big", 4200, 600, 1000), ("Column_Thin", "Threads/NS_WAR_ATM_Column_Thin", 3000, 300, 700), ("Smoulder_Heavy", "Threads/NS_WAR_ATM_Smoulder_Heavy", 3500, 300, 0), ("Smoulder_Shell", "Threads/NS_WAR_ATM_Smoulder_Shell", 3000, 200, 0),
          ("Smoulder_Wisp", "Threads/NS_WAR_ATM_Smoulder_Wisp", 2400, 120, 0), ("Chimney_Grey", "Threads/NS_WAR_ATM_Chimney_Grey", 3000, 300, 1200), ("Steam_Full", "NS_WAR_ATM_Steam_Full", 1700, 100, 100), ("Steam_Leak", "NS_WAR_ATM_Steam_Leak", 1400, 80, 100))}
FLOCKS = {k: (P + k, d, h, (0, 2.0), 0, 0) for k, d, h in (("FlockSwifts", 4200, 1700), ("FlockGulls", 4200, 1200), ("FlockPigeons", 4200, 1300))}
ALL = {**SHOTS, **SMOKES, **FLOCKS}
S.update(queue=[])


def spot(i): return (i % 6 - 2.5) * 2300.0, (i // 6 - 2.5) * 2500.0


def before_play():
    w, sub = editor().get_editor_world(), u.get_editor_subsystem(u.EditorActorSubsystem)
    for a in sub.get_all_level_actors():
        n = a.get_class().get_name()
        if n == "DirectionalLight": c = a.light_component; c.set_mobility(u.ComponentMobility.MOVABLE); c.set_intensity(5.0); c.set_light_color(u.LinearColor(1, 0.955, 0.875, 1)); a.set_actor_rotation(u.Rotator(roll=0, pitch=-40, yaw=38), False)
        elif n == "SkyLight": c = a.light_component; c.set_mobility(u.ComponentMobility.MOVABLE); c.set_editor_property("source_type", u.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP); c.set_editor_property("cubemap", u.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap")); c.set_intensity(1.45); c.set_light_color(u.LinearColor(0.86, 0.93, 1, 1)); c.recapture_sky()
        elif n == "ExponentialHeightFog": sub.destroy_actor(a)
    for i, (name, (bp, _d, _h, _m, yaw, up)) in enumerate(ALL.items()):
        x, y = (0.0, 0.0) if name in FLOCKS else spot(i); at = u.Vector(x, y, ground(w, x, y) + up); system = u.load_asset(HOME + bp) if "/NS_" in bp else None
        a = sub.spawn_actor_from_class(u.NiagaraActor if system else u.EditorAssetLibrary.load_blueprint_class(HOME + bp), at, u.Rotator(roll=0, pitch=0, yaw=yaw)); a.set_actor_label("LCT_" + name)
        if system: a.get_component_by_class(u.NiagaraComponent).set_asset(system)
    sub.spawn_actor_from_class(u.CameraActor, u.Vector(0, 0, 3000)).set_actor_label("LCT_Camera"); stats = {}
    for name in [p.split(".")[-1] for p in u.EditorAssetLibrary.list_assets(HOME + "Materials") if "/MI_" in p] + ["../Atmosphere/Threads/M_WAR_ATM_Thread", "../Atmosphere/Threads/M_WAR_ATM_Dark", "../Atmosphere/M_WAR_ATM_Steam"]:
        m = u.load_asset(HOME + ("Materials/" + name).replace("Materials/../", "")); s = u.MaterialEditingLibrary.get_statistics(m) if m else None; stats[name] = [s.num_vertex_shader_instructions, s.num_pixel_shader_instructions, s.num_samplers] if s else None
    S["out"]["instructions_vs_ps_samplers"] = stats; log("instructions", stats)


def aim(look, distance, pitch=52.0):
    p, cam = math.radians(pitch), S["camera"]; eye = u.Vector(look.x, look.y + distance * math.cos(p), look.z + distance * math.sin(p)); cam.set_actor_location(eye, False, True); cam.set_actor_rotation(u.MathLibrary.find_look_at_rotation(eye, look), True)


def first(w, wait, _d):
    if wait < 3: return
    for c in ("scalability 3", "ShowFlag.PostProcessMaterial 0", "t.MaxFPS 0", "r.VSync 0", "r.VSyncEditor 0"): u.SystemLibrary.execute_console_command(w, c)
    S["things"] = {a.get_actor_label()[4:]: a for a in u.GameplayStatics.get_all_actors_of_class(w, u.Actor) if a.get_actor_label().startswith("LCT_")}; cam = S["camera"] = S["things"].pop("Camera"); cam.root_component.set_mobility(u.ComponentMobility.MOVABLE); cam.camera_component.set_editor_property("constrain_aspect_ratio", False); cam.camera_component.set_field_of_view(60.0)
    u.GameplayStatics.get_player_controller(w, 0).set_view_target_with_blend(cam, 0.0)
    alive_parts("placed_before_play")
    for n, a in S["things"].items():
        if n in FLOCKS or n not in SHOTS: continue
        try: a.call_method("SetWarsawState", (1, True))
        except Exception: pass      # noqa: BLE001  (birds and crops have no state)
    S["queue"] = [(n, f, m) for n in ALL for f, m in zip("ab", ALL[n][3])] + [("all", "", 0)]; go("shoot")


def alive_parts(when):
    row = {}
    for n, a in S["things"].items():
        c = {x.get_name(): x for x in a.get_components_by_class(u.SceneComponent)}; snd, st = c.get("Sound"), c.get("Steam"); row[n] = [snd.is_playing() if isinstance(snd, u.AudioComponent) else None, (st.get_asset().get_name() if st.get_asset() else None, st.is_active()) if isinstance(st, u.NiagaraComponent) else None]
    S["out"]["sound_and_steam_" + when] = row; log("SOUND STEAM", when, row)


def shoot(w, wait, _d):
    if not S["queue"]:
        if "sound_and_steam_joined" not in S["out"]: alive_parts("joined")
        if wait > 2: json.dump(S["out"], open(OUT + "result_look.json", "w"), indent=1, default=str); go("leave")
        return
    name, f, second = S["queue"][0]
    if S.get("at") != name:
        if wait < 0.8: return
        if name == "all": aim(u.Vector(0, 0, ground(w, 0, 0)), 9500.0)
        else:
            a, (_bp, distance, h, _m, _y, up) = S["things"][name], ALL[name]; p = a.get_actor_location()
            if name in SHOTS and name not in ("FieldCabbage", "FieldBean", "FieldNettle", "RoostPigeon", "RoostGull"):
                lo = u.SystemLibrary.get_component_bounds(next(c for c in a.get_components_by_class(u.StaticMeshComponent) if c.get_name() == "Mesh"))[0]; p = u.Vector(lo.x, lo.y, p.z)
            aim(u.Vector(p.x, p.y, p.z + h), float(distance), 52.0 if name not in FLOCKS else 62.0)
        S["at"], S["mark"], S["posed"] = name, S["t"], False; return
    if not S.get("posed"):
        if wait < (2.4 if f in ("a", "") else 0.7 if name in SHOTS else second): return
        for c in S["things"][name].get_components_by_class(u.StaticMeshComponent) if name in SHOTS else ():
            if c.get_name() == "Mesh": c.set_custom_primitive_data_float(17, (second - 0.10 - u.GameplayStatics.get_time_seconds(w)) % 24.0)
        S["posed"], S["mark"] = True, S["t"]; return
    if wait < 0.10: return
    S["queue"].pop(0); S["posed"], S["mark"] = False, S["t"]; u.AutomationLibrary.take_high_res_screenshot(960, 540, OUT + (name + "_" + f if f else name) + ".png", camera=S["camera"])


# ---- the same editor then opens this package's copy of the map, places the newest plan there without saving, and looks at it ----
COPY = HOME + "TMP_WarsawCity"
def level(): return u.get_editor_subsystem(u.LevelEditorSubsystem)


def fresh_copy():
    """The newest saved Ger_Warschau, taken now and not when this job was queued. Working on a copy keeps the real file free for terrain."""
    import os, shutil, time
    R = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/"; real, copy = R + "Maps/GerMissions/Ger_Warschau.umap", R + "Blueprints/Environment/Warsaw/LivingCity/TMP_WarsawCity.umap"
    for _ in range(30):
        try:
            before = os.stat(real); shutil.copyfile(real, copy); after = os.stat(real)
            if (before.st_size, before.st_mtime) == (after.st_size, after.st_mtime) and time.time() - after.st_mtime > 20: return time.strftime("%H:%M:%S", time.localtime(after.st_mtime))
        except OSError as problem: log("copy", problem)
        time.sleep(5)
    raise RuntimeError("no quiet moment to copy the map")


def leave(w, wait, _d):
    if w: 
        if not S.get("ending"): S["ending"] = True; level().editor_request_end_play()
        return
    if wait < 8: return
    S["step"] = "busy"; S["out"]["map_saved_at"] = fresh_copy(); log("MAP OF", S["out"]["map_saved_at"]); u.EditorLoadingAndSavingUtils.load_map(COPY); go("map_open")


def map_open(w, wait, _d):
    if wait < 8: return
    S["step"] = "busy"; import warsaw_common as pc, place, map_views; world = editor().get_editor_world()
    assert world.get_path_name().startswith(COPY), world.get_path_name()
    pc.load_layout(); log("MAP", place.run(world)); map_views.read(); S["views"] = map_views.named() + map_views.cameras("all"); S["wide"] = len(map_views.named()) + len(map_views.WIDE); S["plan"] = [dict(o) for o in map_views.P]
    u.get_editor_subsystem(u.EditorActorSubsystem).spawn_actor_from_class(u.CameraActor, u.Vector(*S["views"][0][1])).set_actor_label("LCT_Camera"); go("map_settle")


def map_settle(w, wait, _d):
    if wait > 10: level().editor_request_begin_play(); go("map_play")


def map_play(w, wait, _d):
    if wait > 280: log("ERROR play never started on the map"); finish("result_look")
    if wait < 25 or not w: return
    u.GameplayStatics.set_game_paused(w, False)
    for c in ("scalability 3", "ShowFlag.PostProcessMaterial 0", "t.MaxFPS 0", "r.VSync 0", "r.VSyncEditor 0"): u.SystemLibrary.execute_console_command(w, c)
    actors = u.GameplayStatics.get_all_actors_of_class(w, u.Actor); cam = S["camera"] = next(a for a in actors if a.get_actor_label() == "LCT_Camera"); cam.root_component.set_mobility(u.ComponentMobility.MOVABLE); cam.camera_component.set_editor_property("constrain_aspect_ratio", False); cam.camera_component.set_field_of_view(90.0)
    S["set"] = {k: [a for a in actors if a.get_actor_label().startswith(k)] for k in ("WAR_LCT_", "WAR_ATM_")}; log("ON MAP", {k: len(v) for k, v in S["set"].items()}); S["shots"] = [(i, f) for i in range(S["wide"]) for f in "abc"]; S["view"] = None; S["cost_views"] = [next(k for k, v in enumerate(S["views"]) if v[0] == n) for n in ("theatre", "oldtown", "saxon", "power")]
    S["fx"] = [(a.get_actor_label()[8:], c, a) for a in S["set"]["WAR_ATM_"] + S["set"]["WAR_LCT_"] for c in a.get_components_by_class(u.NiagaraComponent)]; S["play_from"] = u.GameplayStatics.get_time_seconds(w); S["out"]["pictures"] = []; go("map_grow")


def map_grow(w, wait, _d):
    """At least 20 s of running game before the first picture: a column needs 8 s to stand."""
    if wait > 300: log("ERROR the game clock does not run"); finish("result_look")
    if u.GameplayStatics.get_time_seconds(w) - S["play_from"] >= 22.0: go("map_shoot")


def count_effects(w, i, f):
    """Which of our effects are in this picture and run. Active alone says little: a system beyond its reach is active and paused."""
    import sites
    n, at, pitch, *yaw = S["views"][i]; view = (at, pitch, yaw[0] if yaw else -90); row = dict(picture="%02d_%s_%s" % (i, n, f), game_seconds=round(u.GameplayStatics.get_time_seconds(w) - S["play_from"], 1), all=len(S["fx"]), active=0, running=0, in_picture=0, in_picture_running=0, not_running=[], seen=[])
    kinds = {("WAR_ATM_" if o["bp"].startswith("ATM:") else "WAR_LCT_") + o["label"]: o["bp"][4:] for o in S["plan"]}
    for label, c, a in S["fx"]:
        p = c.get_world_location(); on = c.is_active(); runs = on and not c.is_paused(); row["active"] += on; row["running"] += runs
        if c.get_asset() is None or not any(sites.on_screen(view, q) for q in sites.leaning(kinds.get(a.get_actor_label(), ""), p.x, p.y, p.z)): continue
        row["in_picture"] += 1; row["in_picture_running"] += runs; row["seen" if runs else "not_running"].append(label)
    S["out"]["pictures"].append(row); log("PICTURE", row)


def show(on_objects, on_smoke):
    for key, on in (("WAR_LCT_", on_objects), ("WAR_ATM_", on_smoke)):
        for a in S["set"][key]:
            a.set_actor_hidden_in_game(not on)
            if "Flock" in a.get_class().get_name(): a.set_actor_tick_enabled(on)
            for x in a.get_components_by_class(u.NiagaraComponent): x.set_paused(not on)


def map_camera(w, i):
    _n, at, pitch, *yaw = S["views"][i]; S["camera"].set_actor_location(u.Vector(*at), False, True); S["camera"].set_actor_rotation(u.Rotator(roll=0, pitch=pitch, yaw=yaw[0] if yaw else -90), True); u.GameplayStatics.get_player_controller(w, 0).set_view_target_with_blend(S["camera"], 0.0)


def map_shoot(w, wait, _d):
    if not S["shots"]:
        if wait > 2 and "cost" in S: finish("result_look")
        elif wait > 2: S["cost"], S["c"] = {}, dict(n=0, frames=[], mark=S["t"]); map_camera(w, S["cost_views"][0]); go("map_cost")
        return
    i, f = S["shots"][0]
    if S["view"] != i:
        if wait < 0.6: return
        map_camera(w, i); S["view"], S["mark"] = i, S["t"]; return
    if wait < ((5.0 if i == 0 else 2.6) if f == "a" else 2.0 if f == "b" else 0.8): return      # c: the same without smoke, 0.8 s after b, to measure what the smoke hides
    if f == "c" and S.get("off") != "yes": show(True, False); S["off"] = "yes"; S["mark"] = S["t"]; return
    if f == "a" and S.get("off") == "yes": show(True, True); S["off"] = None; S["mark"] = S["t"]; return
    if f != "c": count_effects(w, i, f)
    S["shots"].pop(0); S["mark"] = S["t"]; u.AutomationLibrary.take_high_res_screenshot(1280, 720, OUT + "map/%02d_%s_%s.png" % (i, S["views"][i][0], f), camera=S["camera"])


MODES = [(True, True), (True, False), (False, False)]      # theatre, old town, garden, power station; shown: objects, smoke
def map_cost(w, wait, delta):
    c = S["c"]; rounds = 8; v, k = divmod(c["n"], 3 * rounds)
    if S["t"] - c["mark"] < 0.5: return
    c["frames"].append(delta)
    if len(c["frames"]) < 50: return
    S["cost"].setdefault("%s %d" % (S["views"][S["cost_views"][v]][0], k % 3), []).append(sorted(c["frames"])[25] * 1000); c["n"] += 1; v2, k2 = divmod(c["n"], 3 * rounds)
    if v2 == len(S["cost_views"]):
        for i in S["cost_views"]:
            n = S["views"][i][0]; full, no_smoke, none = (S["cost"]["%s %d" % (n, m)] for m in range(3)); med = lambda q: round(sorted(q)[len(q) // 2], 3)      # noqa: E731
            S["out"].setdefault("map_cost_ms", {})[n] = dict(shown=med(full), hidden=med(none), whole_set=med([a - b for a, b in zip(full, none)]), smoke_and_fire=med([a - b for a, b in zip(full, no_smoke)]), whole_set_all=[round(a - b, 2) for a, b in zip(full, none)])
        log("COST", S["out"]["map_cost_ms"]); show(True, True); json.dump(S["out"], open(OUT + "result_look_part.json", "w"), indent=1, default=str); S["shots"] = [(i, f) for i in range(S["wide"], len(S["views"])) for f in "ab"]; S["view"], S["off"] = None, None; go("map_shoot"); return
    if v2 != v: map_camera(w, S["cost_views"][v2])
    show(*MODES[k2 % 3])
    c["frames"], c["mark"] = [], S["t"]


drive("result_look", before_play, dict(first=first, shoot=shoot, leave=leave, map_open=map_open, map_settle=map_settle, map_play=map_play, map_grow=map_grow, map_shoot=map_shoot, map_cost=map_cost))
