# Pictures from the game camera at "scalability 3" -> Saved/Warsaw/river/game/<name>.png    RIVER_SHOTS=name,name: only these
import math, os
_out = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/river/game/"
os.makedirs(_out, exist_ok=True)
_fbx, _ua = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawRiver/FBX/", "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Warsaw/River/Meshes/"
_old = [f[:-4] for f in os.listdir(_fbx) if f.endswith(".fbx") and (not os.path.exists(_ua + f[:-4] + ".uasset") or os.path.getmtime(_ua + f[:-4] + ".uasset") < os.path.getmtime(_fbx + f))]
if _old:                                                                     # a picture of the old state proves nothing
    raise RuntimeError("not imported yet: %s" % _old)
_V = [  # name, x, y, arm, pitch, yaw (-90 looks west like the mission's opening)
    ("praga_ford", -3500, 12635, 4600, 55, -90), ("raft_chain", -14000, 14300, 3200, 54, -90), ("barge_bridge", 8500, 1900, 4600, 54, -90), ("barge_bridge_near", 8300, 2300, 2400, 52, -40),
    ("pontoon_wreck", -5500, 4400, 3400, 54, -90), ("czerniakow_ford", -16500, 6800, 4400, 55, -90), ("slipway_s", -16500, 3900, 4200, 52, -90), ("steamer", -9000, 9433, 5000, 52, -90), ("steamer_near", -9000, 9433, 2600, 50, -30),
    ("quay_breach", 1800, -300, 3000, 52, -90), ("quay_run", 13000, -2300, 4200, 50, -120), ("tug", 12500, 4492, 2600, 52, -90), ("bridge_north", 14300, 9500, 5000, 50, -60), ("bridge_south", -23700, 15000, 5000, 50, -60),
    ("boats", -27500, 3300, 2000, 52, -90), ("boats_near", -27500, 3300, 1200, 48, -60), ("bed_wide", 3500, 6500, 5200, 52, -90), ("sludge_near", 4000, 2900, 1800, 52, -90),
    ("junction_north", 24000, -2700, 4600, 52, -90), ("junction_north_wide", 23000, -2000, 7000, 48, 60), ("junction_south", -31500, 8000, 4600, 52, -90), ("sun_side", 4000, 2900, 4000, 45, 90)]
_only = os.environ.get("RIVER_SHOTS", "")
_V = [v for v in _V if not _only or v[0] in _only.split(",")]
_ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
pc.actors_sub().clear_actor_selection_set()
for _c in ("scalability 3", "ShowFlag.Selection 0", "r.ScreenPercentage 100", "ShowFlag.Navigation 0"):
    unreal.SystemLibrary.execute_console_command(pc.world(), _c)
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)
_s = {"i": 0, "n": -300}
def _tick():
    if _s["i"] >= len(_V):
        print("pictures", len(_V))
        return True
    name, x, y, d, p, yaw = _V[_s["i"]]
    c, w = math.radians(p), math.radians(yaw)
    if _s["n"] in (-300, 0):
        _ues.set_level_viewport_camera_info(unreal.Vector(x - d * math.cos(c) * math.cos(w), y - d * math.cos(c) * math.sin(w), pc.ground_z(x, y) + d * math.sin(c)), unreal.Rotator(pitch=-p, yaw=yaw, roll=0))
    if _s["n"] in (-10, 60):
        unreal.AutomationLibrary.finish_loading_before_screenshot()
    if _s["n"] == 90:
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, _out + name + ".png")
    _s["n"] += 1
    if _s["n"] > 115:
        _s["n"], _s["i"] = 0, _s["i"] + 1
    return False
_defer = _tick
