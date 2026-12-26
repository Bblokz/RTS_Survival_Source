"""The placed city in a running game:  sh test.sh city      Short on purpose (one map, about 40 pictures): the graphics card is shared.
Opens a private copy of the newest saved Ger_Warschau, saves nothing, plays 31 s, counts the running systems at 10 s and 30 s, then
  1 pictures from the game camera at the widest zoom: a, b 3 s later, and _nosmoke 1 s after b with only the smoke hidden (what does the smoke hide?)
  2 a series of eight pictures, one every 3 s, in the Old Town: no gap in the smoke?
  3 the flocks: how many birds are in the picture, and a crop around them
  4 the frame time with and without this package at the widest zoom, in four fixed places and in the picture with the most smoke
Results: shots/city/*.png, shots/result_city.json;  sheets: python pics.py city"""
import math, os, shutil, sys, time
sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity", "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain"]
from test_kit import *      # noqa: E402,F401,F403
import sites      # noqa: E402

COPY = HOME + "TMP_WarsawCity"; C = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/"
WANT = ["01_hq", "03", "ford", "south", "12_main_gate", "45_vault", "08_power", "10_old_town", "15", "17", "theatre", "saxon", "11_royal_route", "21_overview_east"]
FIRES = ["Fire_NowySwiat", "Fire_Swieto", "Fire_Barrel_OldTown_1", "Fire_Barrel_Brewery_1", "Fire_Barrel_Power_1", "Fire_Barrel_Vault"]      # each in the middle of the picture, from the usual height
BARE = ("saxon", "10_old_town", "08_power", "15", "theatre")      # these also without the smoke
LIMIT = 600.0      # s after the start of the editor: write what there is and end      # start, goods yard, ford, south of Praga and the Citadel were the empty ones
MORE = [("ford", -4200, 13500, 58, -90), ("south", -22000, 20500, 58, -90), ("45_vault", 17900, -17600, 55, -90)]
COST = ["saxon", "oldtown", "theatre", "power"]
BLIND = bool(os.environ.get("WAR_LCT_BLIND"))      # without the graphics card: every step, camera check and flock numbers, but no pictures, no frame time
SHORT = ["Flock_Pigeons_3", "Flock_Pigeons_4"] if os.environ.get("WAR_LCT_SHORT") else []      # WAR_LCT_SHORT=1: only these and the falling house, no frame time
RESULT = "result_city_blind" if BLIND else "result_city_short" if SHORT else "result_city"
PICS = OUT + ("city_short/" if SHORT else "city/")
RAW = PICS + "raw/"      # the engine writes every picture twice; the first probably shows the map of the editor, which does not play: the second one counts, and the camera waits for it
S["out"].update(pictures=[], birds=[])


def fresh_copy():
    real, copy = C + "Maps/GerMissions/Ger_Warschau.umap", C + "Blueprints/Environment/Warsaw/LivingCity/TMP_WarsawCity.umap"
    for _ in range(30):
        try:
            before = os.stat(real); shutil.copyfile(real, copy); after = os.stat(real)
            if (before.st_size, before.st_mtime) == (after.st_size, after.st_mtime) and time.time() - after.st_mtime > 20: return time.strftime("%H:%M:%S", time.localtime(after.st_mtime))
        except OSError as problem: log("copy", problem)
        time.sleep(5)
    raise RuntimeError("no quiet moment to copy the map")


def before_play():
    S["out"]["map_saved_at"] = fresh_copy(); log("MAP OF", S["out"]["map_saved_at"]); u.EditorLoadingAndSavingUtils.load_map(COPY); import warsaw_common as pc, place, map_views; world = editor().get_editor_world(); assert world.get_path_name().startswith(COPY), world.get_path_name()
    pc.load_layout(); map_views.read(); S["plan"] = [dict(o) for o in map_views.P]
    if os.environ.get("WAR_LCT_PLACE"): log("MAP", place.run(world)); map_views.read(); S["plan"] = [dict(o) for o in map_views.P]      # try a new plan; without it the map is tested as it was saved
    there = {a.get_actor_label() for a in u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors()}; lost = [o["label"] for o in S["plan"] if not {"WAR_ATM_" + o["label"], "WAR_LCT_" + o["label"]} & there]; log("PLAN", len(S["plan"]), "not on the map", len(lost), lost[:9])
    views = {v[0]: v for v in map_views.cameras("wide") + [(n, *sites.camera(x, y, p, w)) for n, x, y, p, w in sites.NAMED + MORE] + [map_views.OVERVIEW]}
    smoke = [o["at"] for o in S["plan"] if o["bp"].startswith("ATM:") and o["bp"] != "ATM:Flames"]; most = max((v for v in sites.views() if "," in v[0]), key=lambda v: sum(bool(sites.on_screen(v[1], q)) for q in smoke)); views["most_smoke"] = ("most_smoke", *most[1]); log("MOST SMOKE AT", most[0])
    for o in S["plan"]:
        if o["label"] in FIRES: views[o["label"]] = (o["label"], *sites.camera(*o["at"][:2]))
        if "Flock" in o["bp"]: x, y, z = o["at"]; views[o["label"]] = (o["label"], *sites.camera(x, y))
    S["views"] = views; u.MissionMapTestLibrary.map_test_spawn_actor(world, u.CameraActor.static_class(), u.Vector(0, 0, 9000), u.Rotator()).set_actor_label("LCT_Camera")      # not the editor's own spawn: that one crashes without a viewport


def first(w, wait, _d):
    if wait < 6: return
    for c in ("scalability 3", "ShowFlag.PostProcessMaterial 0", "t.MaxFPS 0", "r.VSync 0", "r.VSyncEditor 0"): u.SystemLibrary.execute_console_command(w, c)
    actors = u.GameplayStatics.get_all_actors_of_class(w, u.Actor); cam = S["camera"] = next(a for a in actors if a.get_actor_label() == "LCT_Camera"); cam.root_component.set_mobility(u.ComponentMobility.MOVABLE); cam.camera_component.set_editor_property("constrain_aspect_ratio", False); cam.camera_component.set_field_of_view(90.0)
    S["set"] = {k: [a for a in actors if a.get_actor_label().startswith(k)] for k in ("WAR_LCT_", "WAR_ATM_")}; log("ON MAP", {k: len(v) for k, v in S["set"].items()})
    S["fx"] = [(a.get_actor_label(), c) for a in actors for c in a.get_components_by_class(u.NiagaraComponent)]; S["from"] = u.GameplayStatics.get_time_seconds(w)
    log("SMALL FLAMES", [(k, round(c.get_world_scale().x, 2), round(c.get_editor_property("relative_location").z)) for k, c in S["fx"] if "Fire_Barrel" in k])
    S["shots"] = [(n, f, d) for n in WANT for f, d in (("a", 2.5), ("b", 3.0), ("nosmoke", 1.0)) if f != "nosmoke" or n in BARE] + [(n, "a", 2.5) for n in FIRES if n in S["views"]] + [("10_old_town", "s%d" % k, 3.0) for k in range(4)] + [(n, f, d) for n in S["views"] if n.startswith("Flock_") for f, d in (("a", 0.3), ("b", 0.3))]; S["shots"] += [("most_smoke", "a", 2.5)]
    only = os.environ.get("WAR_LCT_ONLY"); S["shots"] = [q for q in S["shots"] if (not only or q[0].startswith(only)) and (not SHORT or q[0] in SHORT and q[1] == "a")]      # WAR_LCT_ONLY=Flock_: only these pictures
    log("BIRD SHADOWS", {a.get_actor_label()[8:]: bool(a.get_editor_property("bird_instances").get_editor_property("cast_shadow")) for a in S["set"]["WAR_LCT_"] if "Flock_" in a.get_actor_label()})
    S["view"] = None; shutil.rmtree(PICS, ignore_errors=True); os.makedirs(RAW, exist_ok=True); go("grow")


def grow(w, wait, _d):
    if wait > 200: log("ERROR the game clock does not run"); finish(RESULT)
    past = u.GameplayStatics.get_time_seconds(w) - S["from"]; done = S["out"].setdefault("running", {})
    for mark in (10, 30):
        if past >= mark and mark not in done:
            kinds = {("WAR_ATM_" if o["bp"].startswith("ATM:") else "WAR_LCT_") + o["label"]: o["bp"][4:] for o in S["plan"]}; ours = [(k, c) for k, c in S["fx"] if k.startswith("WAR_ATM_") and alive(c)]
            done[mark] = {}
            for k, c in ours: row = done[mark].setdefault(kinds.get(k, "?"), dict(placed=0, active=0)); row["placed"] += 1; row["active"] += bool(c.is_active() and not c.is_paused())
            log("RUNNING after", mark, "s:", sum(r["active"] for r in done[mark].values()), "of", len(ours), done[mark])
    if past >= (12.0 if SHORT else 31.0): go("shoot")


def pose(w, name):
    _n, at, pitch, *yaw = S["views"][name]; S["camera"].set_actor_location(u.Vector(*at), False, True); S["camera"].set_actor_rotation(u.Rotator(roll=0, pitch=pitch, yaw=yaw[0] if yaw else -90), True); u.GameplayStatics.get_player_controller(w, 0).set_view_target_with_blend(S["camera"], 0.0)


def flock(a): c = a.get_editor_property("bird_instances"); q = [c.get_instance_transform(k, True).translation for k in range(c.get_instance_count())]; return [sum(getattr(p, k) for p in q) / len(q) for k in "xyz"]


AHEAD, TRIES = 0.5, 12      # s from the pose to the picture; so often the camera is set again when the flock is not in the middle


def lead(w, name):
    """For the picture of a flock: the camera stands where the flock will be when the shutter goes, and stands still. True when it does."""
    a = next(a for a in S["set"]["WAR_LCT_"] if a.get_actor_label() == "WAR_LCT_" + name); now = flock(a)
    if S.get("lead_of") != S["shots"][0]: S["lead_of"], S["lead"] = S["shots"][0], (S["t"], now); return False
    past = S["t"] - S["lead"][0]
    if past < 0.4: return False
    at = [now[k] + (now[k] - S["lead"][1][k]) / past * AHEAD for k in range(3)]; p, arm = math.radians(58), 5200.0
    S["views"][name] = (name, (at[0], at[1] + (arm - at[2] / math.sin(p) + sites.level(at[0], at[1]) / math.sin(p)) * math.cos(p), sites.level(at[0], at[1]) + arm * math.sin(p)), -58, -90); return True


def off_by(w, name):
    """cm between the player's camera and the wanted place."""
    p = u.GameplayStatics.get_player_camera_manager(w, 0).get_camera_location(); return math.dist((p.x, p.y, p.z), S["views"][name][1])


def count(w, name, f):
    """Active says little: the engine also calls a system active that its distance rule has paused. So: active and nearer than its rule's distance (150 m, columns 1200 m). Other packages' effects are named."""
    _n, at, pitch, *yaw = S["views"][name]; view = (at, pitch, yaw[0] if yaw else -90); rise = {("WAR_ATM_" if o["bp"].startswith("ATM:") else "WAR_LCT_") + o["label"]: o["bp"][4:] for o in S["plan"]}
    row = dict(picture=name + "_" + f, game_seconds=round(u.GameplayStatics.get_time_seconds(w) - S["from"], 1), ours_within_reach=0, ours_in_picture=[], others_in_picture=[])
    for label, c in S["fx"]:
        if not alive(c) or not c.is_active() or c.get_asset() is None: continue
        p = c.get_world_location(); ours = label.startswith(("WAR_ATM_", "WAR_LCT_")); kind = rise.get(label, ""); near = math.dist((p.x, p.y, p.z), at) < (120000 if "Column" in kind else 15000)
        if ours: row["ours_within_reach"] += near
        if near and any(sites.on_screen(view, q) for q in sites.leaning(kind, p.x, p.y, p.z)): row["ours_in_picture" if ours else "others_in_picture"].append(label if ours else "%s:%s" % (label, c.get_asset().get_name()))
    S["out"]["pictures"].append(row); log("PICTURE", row)


def birds(w, name, f):
    _n, at, pitch, *yaw = S["views"][name]; view = (at, pitch, yaw[0] if yaw else -90)
    for a in S["set"]["WAR_LCT_"]:
        if "Flock_" not in a.get_actor_label(): continue
        c = a.get_editor_property("bird_instances"); spots = [sites.on_screen(view, (t.translation.x, t.translation.y, t.translation.z), 1.0) for t in (c.get_instance_transform(k, True) for k in range(c.get_instance_count()))]; seen = [q for q in spots if q]
        if seen: S["out"]["birds"].append(dict(picture=name + "_" + f, flock=a.get_actor_label(), birds=len(spots), in_picture=len(seen), left=min(q[0] for q in seen), right=max(q[0] for q in seen), bottom=min(q[1] for q in seen), top=max(q[1] for q in seen))); log("BIRDS", S["out"]["birds"][-1])


def show(objects, smoke):
    for key, on in (("WAR_LCT_", objects), ("WAR_ATM_", smoke)):
        for a in S["set"][key]:
            if not alive(a): continue
            a.set_actor_hidden_in_game(not on)
            if "Flock" in a.get_class().get_name(): a.set_actor_tick_enabled(on)


def shoot(w, wait, _d):
    if S["t"] > LIMIT - 200 and S["shots"] and not S.get("asked"): log("ERROR out of time, left out:", [q[:2] for q in S["shots"]]); S["shots"] = []
    if not S["shots"]: show(True, True); S["c"] = dict(n=0, frames=[]); S["cost"] = {}; S["places"] = COST + ["most_smoke"]; pose(w, S["places"][0]); json.dump(S["out"], open(OUT + RESULT + ".json", "w"), indent=1, default=str); go("cost"); return
    name, f, delay = S["shots"][0]; path = RAW + "%s_%s.png" % (name, f)
    if S.get("asked"):      # the picture is drawn some frames after the request: nothing moves until its file is there
        if os.path.exists(path) and os.path.getsize(path) > 1000 and not S.get("first"): S["first"] = (S["t"], os.path.getmtime(path)); return
        if S.get("first") and os.path.getmtime(path) == S["first"][1] and S["t"] - S["first"][0] < 2.5: return      # the camera stays until the second writing is done
        if S.get("first") and time.time() - os.path.getmtime(path) < 0.4: return
        if S.get("first"): S["first"] = None; shutil.copyfile(path, path.replace("raw/", "")); p = u.GameplayStatics.get_player_camera_manager(w, 0).get_camera_location(); log("FILE %s_%s" % (name, f), "camera", [round(v) for v in (p.x, p.y, p.z)], "off by %.0f cm" % off_by(w, name), "%.1f s after the request" % (S["t"] - S["asked"])); S["asked"] = None; S["shots"].pop(0); S["mark"] = S["t"]; S["still"] = 0
        elif S["t"] - S["asked"] > 25: log("ERROR no file", name, f); S["asked"] = None; S["shots"].pop(0); S["mark"] = S["t"]
        return
    if name.startswith("Flock_") and S["view"] != (name, f):
        if lead(w, name): pose(w, name); S["view"] = (name, f); S["mark"], S["still"] = S["t"], 0
        return
    if not name.startswith("Flock_") and S["view"] != name: pose(w, name); S["view"] = name; S["mark"], S["still"] = S["t"], 0; return
    if f == "nosmoke" and S.get("off") != name: show(True, False); S["off"] = name; S["mark"] = S["t"]; return
    if f != "nosmoke" and S.get("off"): show(True, True); S["off"] = None; S["mark"] = S["t"]; return
    S["still"] = S.get("still", 0) + 1 if off_by(w, name) < 50 else 0
    if wait > 30: log("ERROR camera does not stand", name, f, off_by(w, name)); S["shots"].pop(0); S["mark"] = S["t"]; return
    if wait < delay or S["still"] < 10: return
    if name.startswith("Flock_"):
        a = next(a for a in S["set"]["WAR_LCT_"] if a.get_actor_label() == "WAR_LCT_" + name); m = flock(a); q = sites.on_screen(S["views"][name][1:], m, 1.0); S["try"] = S.get("try", 0) + 1
        if (q is None or max(abs(q[0]), abs(q[1])) > 0.3) and S["try"] < TRIES: S["view"], S["lead_of"] = None, None; return
        _o, size = a.get_actor_bounds(False); log("FLOCK %s_%s" % (name, f), "try", S["try"], "middle at", q and [round(v, 2) for v in q], "m to the camera", round(math.dist(m, S["views"][name][1]) / 100), "m over the ground", round((m[2] - sites.level(m[0], m[1])) / 100), "half bounds m", [round(v / 100) for v in (size.x, size.y, size.z)], "hidden", a.get_editor_property("hidden"), "ticks", a.is_actor_tick_enabled()); S["try"] = 0
    if f == "b" or name == "most_smoke": count(w, name, f)
    if f != "nosmoke": birds(w, name, f)
    if BLIND: log("BLIND %s_%s" % (name, f), "off by %.0f cm" % off_by(w, name)); S["shots"].pop(0); S["mark"] = S["t"]; S["still"] = 0; return
    S["asked"] = S["t"]; u.AutomationLibrary.take_high_res_screenshot(*((1920, 1080) if SHORT else (1600, 900)), path, camera=S["camera"])


MODES, ROUNDS = [(True, True), (True, False), (False, False)], 8
def cost(w, wait, delta):
    if BLIND or SHORT: go("fall"); return
    if S["t"] > LIMIT: log("ERROR out of time, cost measured so far", {k: [round(q, 2) for q in r] for k, r in S["cost"].items()}); finish(RESULT); return
    c = S["c"]; v, k = divmod(c["n"], 3 * ROUNDS)
    if wait < 0.5: return
    c["frames"].append(delta)
    if len(c["frames"]) < 50: return
    S["cost"].setdefault("%s %d" % (S["places"][v], k % 3), []).append(sorted(c["frames"])[25] * 1000); c["n"] += 1; c["frames"] = []; S["mark"] = S["t"]; v2, k2 = divmod(c["n"], 3 * ROUNDS)
    if v2 == len(S["places"]):
        med = lambda q: round(sorted(q)[len(q) // 2], 3)      # noqa: E731
        for n in S["places"]: full, no_smoke, none = (S["cost"]["%s %d" % (n, m)] for m in range(3)); S["out"].setdefault("cost_ms", {})[n] = dict(shown=med(full), hidden=med(none), whole_set=med([a - b for a, b in zip(full, none)]), smoke_and_fire=med([a - b for a, b in zip(full, no_smoke)]), pairs=[round(a - b, 2) for a, b in zip(full, none)])
        log("COST", S["out"]["cost_ms"]); json.dump(S["out"], open(OUT + RESULT + ".json", "w"), indent=1, default=str); show(True, True); go("fall"); return
    if v2 != v: pose(w, S["places"][v2])
    show(*MODES[k2 % 3])


ASK = [0.3, 1.9]      # s of the game clock after the death; each request gives two pictures, named by the time of their file
DIE = [("fall", "Fire_Swieto", 3400.0), ("crush", "SoupKitchen", 3400.0)]      # a burning house (its fire stands in the middle of the picture), then a small object of our own: how large and bright is its dust?


def fall(w, wait, _d):
    """Last of all, after the cost.  Does a flame hang in the empty air?  Is the dust of our own objects like that of the houses?"""
    tag, label, arm = DIE[S.setdefault("die", 0)]
    if "fall" not in S:
        o = next(q for q in S["plan"] if (q["label"] == label or q["bp"].endswith(label))); x, y, z = o["at"]; p = math.radians(58); S.update(fall=[], seen={}, died=None); S["views"]["fall"] = (tag, (x, y + arm * math.cos(p), z + arm * math.sin(p)), -58, -90); pose(w, "fall")
        if tag == "fall": S["house"] = next((a for a in u.GameplayStatics.get_all_actors_of_class(w, u.Actor) if any(str(t) == "SpotHost_WARATM_Swieto" for t in a.tags)), None)
        else: S["house"] = next((a for a in S["set"]["WAR_LCT_"] if alive(a) and a.get_actor_label() == "WAR_LCT_" + o["label"]), None)
        log("FALL", tag, S["house"] and S["house"].get_actor_label()); S["mark"] = S["t"]
        if S["house"] is None: log("ERROR nothing to kill", tag); after(w)
        return
    now = u.GameplayStatics.get_time_seconds(w); died = S.get("died")
    for f in ("burning.png", "0.png", "1.png"):
        path = RAW + tag + "_" + f
        if not os.path.exists(path) or os.path.getsize(path) < 1000 or S["seen"].get(f) == os.path.getmtime(path) or time.time() - os.path.getmtime(path) < 0.4: continue      # not while it is being written
        S["seen"][f] = os.path.getmtime(path); k = sum(q.startswith(f) for q in S["seen"]); name = "%s_%s_%.2f_s" % (tag, f[0], now - died) if died else tag + "_before"; shutil.copyfile(path, PICS + name + ".png"); log("FALL FILE", name)
    if wait < 3 or off_by(w, "fall") > 50: return
    if "burning" not in S["fall"]: ask(w, tag, "burning"); return
    if not died:
        if wait > 8: S["died"] = now; u.GameplayStatics.apply_damage(S["house"], 1e7, None, None, u.DamageType)
        return
    for k, at in enumerate(ASK):
        if str(k) not in S["fall"] and now - died >= at: ask(w, tag, str(k)); return
    if now - died > 1.2 and not S.get("told_" + tag): S["told_" + tag] = True; systems(w)
    if now - died > 7: after(w)


def after(w):
    S["die"] += 1; S.pop("fall")
    if S["die"] >= len(DIE): finish(RESULT)


def systems(w):
    """Every effect that runs within 15 m of the middle of the picture, by asset and size."""
    _t, at, pitch, _y = S["views"]["fall"]; arm = 3400.0; p = math.radians(58); mid = (at[0], at[1] - arm * math.cos(p), at[2] - arm * math.sin(p)); rows = []
    for c in u.ObjectIterator(u.NiagaraComponent):
        try:
            if c.get_world() != w or not c.is_active() or c.get_asset() is None: continue
            q = c.get_world_location()
            if math.dist((q.x, q.y, q.z), mid) < 1500: rows.append((c.get_asset().get_name(), round(c.get_world_scale().x, 2)))
        except Exception: continue      # noqa: BLE001
    log("SYSTEMS NEAR", {"%s x%s" % r: rows.count(r) for r in sorted(set(rows))})


def ask(w, tag, name):
    S["fall"].append(name)      # first of all: the request below runs the game a frame further and comes here again
    log("FALL", tag, name, "%.2f s after the death" % (u.GameplayStatics.get_time_seconds(w) - S["died"]) if S.get("died") else "before", "active", [(k[8:], bool(c.is_active())) for k, c in S["fx"] if tag == "fall" and "Swieto" in k and alive(c)])
    if not BLIND: u.AutomationLibrary.take_high_res_screenshot(1920, 1080, RAW + "%s_%s.png" % (tag, name), camera=S["camera"])


drive("result_city", before_play, dict(first=first, grow=grow, shoot=shoot, cost=cost, fall=fall))
