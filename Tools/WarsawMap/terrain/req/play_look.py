# Pictures from the RUNNING map (play mode, effects active) -> <tag>/play/. In 02, 05, 09, 11 and 12 a Panther, a T-34 and a squad of each side stand in view.
# Uses ParisMap/terrain/paris_play.py unchanged with the Warsaw helpers (the way Escarpment does). Units stand in memory only; the map is never saved.
import importlib, math, os, sys, types
for _p in ("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain", "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain"):
    if _p not in sys.path: sys.path.insert(0, _p)
import warsaw_common as pc
import warsaw_shots; importlib.reload(warsaw_shots)
import paris_play as P
_tag = open(pc.WORK + "tag.txt").read().strip() if os.path.exists(pc.WORK + "tag.txt") else "r4"
P.pc = types.SimpleNamespace(**{k: getattr(pc, k) for k in ("world", "rot", "ground_z", "clear_prefix", "all_actors", "actors_sub")}, WORK=pc.WORK, GEN=pc.GEN)
P._over = pc.ground_z
P.S.clear()
P.S.update(mode="look", tag=_tag, t=0.0, phase="place", mark=0.0, made={}, runs={}, z=pc.ground_z, out=pc.WORK + _tag + "/play/", scenes={})
os.makedirs(P.S["out"], exist_ok=True)
for _n, _x, _y, _p, _w in [("00_warm_up",) + tuple(warsaw_shots.VIEWS[1][1:])] + list(warsaw_shots.VIEWS):       # the first picture is taken before the camera has moved
    if _n[:2] not in ("00", "01", "02", "05", "08", "09", "10", "11", "12"): continue
    P.S["scenes"][_n] = (_x, _y, 5200.0 * math.sin(math.radians(_p)), _p, _w, pc.ground_z(_x, _y))
    if _n[:2] in ("02", "05", "09", "11", "12"):
        for _k, _dx, _dy, _yaw in (("panther", -450, -500, 200), ("t34", 500, -900, 100), ("squad", -300, 600, -90), ("squad_rus", 700, 300, -90)):
            P._put(P.BP[_k], _x + _dx, _y + _dy, _yaw, "TEST_%s %s" % (_k, _n), 1)                  # one owner, so nobody shoots
for _n, _x, _y, _z, _p, _w in warsaw_shots.SPECIAL:
    if _n[:2] == "21":
        _b = _z / math.tan(math.radians(-_p))
        P.S["scenes"][_n] = (_x + _b * math.cos(math.radians(_w)), _y + _b * math.sin(math.radians(_w)), _z, -_p, _w, 0.0)
_cam = unreal.MissionMapTestLibrary.map_test_spawn_actor(pc.world(), unreal.CameraActor, unreal.Vector(0, 0, 4000), pc.rot())
_cam.set_actor_label("TEST_camera")
unreal.SystemLibrary.execute_console_command(pc.world(), "ShowFlag.PostProcessMaterial 0")           # no fog of war
unreal.SystemLibrary.execute_console_command(pc.world(), "RebuildNavigation")
P.S["phase"], P.S["wall"] = "nav", 0

# After the pictures, in the same game: two views at the edge of unexplored ground with the fog of war on, then the frame time with and without the living things.
import time as _time
_look = {"step": "pictures", "i": -1, "n": 0, "sum": 0.0, "rows": {}, "groups": None, "seen": 0.0}
_FOG = [("50_fog_praga", 1500, 18600, 58, -90), ("51_fog_island", -2500, 11400, 55, 90)]
_COST = [v for v in warsaw_shots.VIEWS if v[0][:2] in ("01", "05", "10", "11", "14")]
_SETS = ("all", "without living city", "without living city and river")
_PLAN = [(v, k, r) for v in _COST for r in range(3) for k in range(3)]
def _camera(world, x, y, pitch, yaw):
    h = 5200.0 * math.sin(math.radians(pitch)); back = 5200.0 * math.cos(math.radians(pitch))
    cam = P.S["units"]["camera"]
    cam.set_actor_location(unreal.Vector(x - back * math.cos(math.radians(yaw)), y - back * math.sin(math.radians(yaw)), pc.ground_z(x, y) + h), False, True)
    cam.set_actor_rotation(pc.rot(yaw, -pitch), True)
    unreal.GameplayStatics.get_player_controller(world, 0).set_view_target_with_blend(cam, 0.0)
def _living(world, city, river):
    if _look["groups"] is None:
        every = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
        _look["groups"] = [[a for a in every if a.get_actor_label().startswith(p)] for p in (("WAR_LCT_", "WAR_ATM_"), ("WAR_LRV_",))]
        print("living actors in the game: city %d, river %d" % tuple(len(g) for g in _look["groups"]))
    for group, on in zip(_look["groups"], (city, river)):
        for a in group:
            if unreal.SystemLibrary.is_valid(a):
                a.set_actor_hidden_in_game(not on); a.set_actor_tick_enabled(on)
                for c in a.get_components_by_class(unreal.NiagaraComponent): c.set_paused(not on)
def _defer():
    if _look["step"] == "pictures":
        if P.S["phase"] == "look" and not P.S["jobs"] and P.S["wait"] == 0:
            _look["step"] = "fog"
            unreal.SystemLibrary.execute_console_command(P.S["world"], "ShowFlag.PostProcessMaterial 1")
            return False
        return P._tick()
    world = P.S["world"]
    try:
        if _look["step"] == "fog":
            k, n = divmod(_look["n"], 200); _look["n"] += 1
            if k >= len(_FOG):
                _look["step"], _look["n"] = "cost", 0
                for c in ("ShowFlag.PostProcessMaterial 0", "t.MaxFPS 0", "r.VSync 0"): unreal.SystemLibrary.execute_console_command(world, c)
                return False
            if n == 0: _camera(world, *_FOG[k][1:])
            if n == 90: unreal.AutomationLibrary.finish_loading_before_screenshot()
            if n == 150: unreal.AutomationLibrary.take_high_res_screenshot(1280, 720, P.S["out"] + _FOG[k][0] + ".png", camera=P.S["units"]["camera"])
            return False
        if _look["step"] == "cost":
            i, n = divmod(_look["n"], 150); _look["n"] += 1
            if i >= len(_PLAN):
                import statistics as _st
                with open(pc.WORK + _tag + "/living_cost.txt", "w") as f:
                    f.write("Frame time (ms, middle of 3 runs of 90 frames) in play mode in the editor, 20 units on the map, clouds on. Not a packaged game: read the differences, not the height.\n")
                    for v in _COST:
                        m = [_st.median(_look["rows"][(v[0], k)]) for k in range(3)]
                        f.write("%-18s all %.2f, without living city %.2f (city costs %.2f), without city and river %.2f (both cost %.2f), runs %s\n" % (v[0], m[0], m[1], m[0] - m[1], m[2], m[0] - m[2], [[round(q, 2) for q in _look["rows"][(v[0], k)]] for k in range(3)]))
                print(open(pc.WORK + _tag + "/living_cost.txt").read())
                _living(world, True, True)
                _look["step"] = "end"
                P._end()
                return False
            v, k, r = _PLAN[i]
            if n == 0:
                _camera(world, *v[1:]); _living(world, k == 0, k < 2)
            if n == 60: _look["seen"] = _time.perf_counter()
            if n == 149: _look["rows"].setdefault((v[0], k), []).append((_time.perf_counter() - _look["seen"]) * 1000.0 / 89.0)
            return False
    except Exception:
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
        raise
    return P._tick()
