# Game-camera pictures of the Seine package on the opened map -> Saved/Paris/seine/game/<name>.png
import math, os
import seine_line as SL
_out = "D:/UE5Projects/RTS_Survival/Saved/Paris/seine/game/"
os.makedirs(_out, exist_ok=True)
_V = [  # name, x, y, distance, pitch, view yaw
    ("bh_1", -3850, -20000, 6200, 52, -65), ("bh_2", -2400, -19800, 3600, 55, 60), ("cc_1", -140, 25000, 6200, 52, -65), ("cc_patch", 1300, 25250, 2900, 52, -110),
    ("cc_end", 3900, 25350, 2600, 50, 185), ("cc_sag", -1500, 24900, 3000, 50, 240), ("river_barge", 1500, 7400, 4600, 52, -90), ("stairs_w", -3900, -12800, 3200, 52, 200),
    ("strip", 600, 10500, 3000, 55, -90), ("boat", -1000, 18300, 3600, 52, 200), ("metro_car", -3300, -18600, 3400, 52, 200), ("quay_n", 3600, 9000, 4000, 48, 0),
    ("stairs_e", 1500, 22600, 4200, 52, 0), ("sov_end", -4800, -27000, 3800, 52, 20)]
_only = os.environ.get('PS_SHOTS', '')
_V = [v for v in _V if not _only or v[0] in _only.split(',')]
_ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
pc.actors_sub().clear_actor_selection_set()
for _c in ("ShowFlag.Selection 0", "r.ScreenPercentage 100", "ShowFlag.Navigation 0"):
    unreal.SystemLibrary.execute_console_command(pc.world(), _c)
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)
_s = {"i": 0, "n": -300}
def _tick():
    if _s["i"] >= len(_V):
        print("pictures", len(_V))
        return True
    name, x, y, d, p, yaw = _V[_s["i"]]
    z = -200
    c = (x - d * math.cos(math.radians(p)) * math.cos(math.radians(yaw)), y - d * math.cos(math.radians(p)) * math.sin(math.radians(yaw)), z + d * math.sin(math.radians(p)))
    if _s["n"] in (-300, 0):
        _ues.set_level_viewport_camera_info(unreal.Vector(*c), unreal.Rotator(pitch=-p, yaw=yaw, roll=0))
    if _s["n"] in (-10, 60):
        unreal.AutomationLibrary.finish_loading_before_screenshot()
    if _s["n"] == 90:
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, _out + name + ".png")
    _s["n"] += 1
    if _s["n"] > 115:
        _s["n"], _s["i"] = 0, _s["i"] + 1
    return False
_defer = _tick
