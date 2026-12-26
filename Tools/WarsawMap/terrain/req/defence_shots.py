"""Pictures of the new Soviet positions at player height; WARSAW_SHOT_MAP = copy (default), real or berlin (only looked at, never saved)."""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/req/setup.py").read())
import json, math, os
_m = os.environ.get("WARSAW_SHOT_MAP", "copy"); _what = json.load(open(pc.ROOT + "Saved/Warsaw/defences/shots_%s.json" % ("berlin" if _m == "berlin" else os.environ.get("WARSAW_SHOT_LIST", "warsaw"))))
if _m == "real": pc.open_map()
elif _m == "berlin":
    unreal.EditorLoadingAndSavingUtils.new_map_from_template("/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin", False)      # a nameless copy: Ger_Berlin itself is never open
else: unreal.EditorLoadingAndSavingUtils.new_map_from_template("/Temp/Warsaw/Ger_Warschau_RepairTest", False)
_out = pc.ROOT + "Saved/Warsaw/defences/pics_%s/" % ("berlin" if _m == "berlin" else "warsaw"); os.makedirs(_out, exist_ok=True)
print("open:", pc.world().get_path_name())
_ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
for _c in ("ShowFlag.Selection 0", "r.ScreenPercentage 100"): unreal.SystemLibrary.execute_console_command(pc.world(), _c)
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_set_game_view(True)
_s = {"i": 0, "n": -500}
def _defer():
    if _s["i"] >= len(_what):
        print("pictures", len(_what), _out); return True
    name, x, y, z, pitch, yaw, arm = _what[_s["i"]]; p, w = math.radians(pitch), math.radians(yaw)
    if _s["n"] in (-500, 0):
        _ues.set_level_viewport_camera_info(unreal.Vector(x - arm * math.cos(p) * math.cos(w), y - arm * math.cos(p) * math.sin(w), z + arm * math.sin(p)), pc.rot(yaw, -pitch))
    if _s["n"] == 90:
        unreal.AutomationLibrary.take_high_res_screenshot(1600, 900, _out + name + ".png")
    _s["n"] += 1
    if _s["n"] > 130: _s["n"] = 0; _s["i"] += 1
    return False
