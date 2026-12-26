exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/req/setup.py").read())
import warsaw_dress_place as dp; importlib.reload(dp)
pc.open_map()
# in the moment of loading, before the editor grows its own navmesh: this is what the game gets from the file
_navs, _f = warsaw_nav_check.navs_and_filters()
print("navmesh stored in the file:", {k: warsaw_nav_check._find(n, _f[k], pc.feature("hq")["points"][0], pc.feature("ford_e")["points"][0]) for k, n in _navs.items()}, "building", pc.nav_busy())
pm.step_strip(); pm.step_materials(); pm.step_landscape(); pm.step_fit_level_actors()
pm.step_skirt(); pm.step_sky(); pm.step_markers(); pm.step_stand_ins()
dp.run_all()
print("packages:", imp.run_all())
pm.step_nav_areas(); pm.step_light()
# ground nobody has seen yet is dim, not black (as on Ger_Berlin). Set in every build, so it survives a rebuild
_mm = [_a for _a in pc.all_actors() if isinstance(_a, unreal.MissionManager)]
for _a in _mm:
    _a.set_editor_property("reveal_unexplored_fog", True)
print("mission manager: %d, reveal_unexplored_fog %s at %s" % (len(_mm), [_a.get_editor_property("reveal_unexplored_fog") for _a in _mm], [round(_a.get_editor_property("unexplored_fog_reveal"), 3) for _a in _mm]))
# what the packages say they place, against what stands on the map
import os, re
_ready = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/terrain/ready_livingcity.txt"
_lct = open(_ready).read() if os.path.exists(_ready) else ""
print("livingcity READY.txt:", _lct[:400] or "not there")
_numbers = [int(v) for v in re.findall(r"\b(\d{2,4})\b(?= actors)", _lct)] or [int(v) for v in re.findall(r"actors\D{0,12}(\d{2,4})", _lct)]
import json
_river = json.load(open("D:/UE5Projects/RTS_Survival/Saved/Warsaw/living_river/placed.json"))["total"]       # its script fills the views without movement, so the number follows what stands; it writes it when it has placed
for _p, _prefix, _want in (("livingcity", ("WAR_LCT_", "WAR_ATM_"), _numbers[0] if _numbers else 0), ("living_river", "WAR_LRV_", _river), ("vault", "WAR_VLT_", len(json.load(open("D:/UE5Projects/RTS_Survival/Saved/Warsaw/vault/placement.json"))["actors"])), ("death", "WAR_DEA_", 14)):
    _n = sum(1 for _a in pc.all_actors() if _a.get_actor_label().startswith(_prefix))
    print("COUNT %s: %d on the map, %d wanted%s" % (_p, _n, _want, "" if _n == _want else "   <-- CHECK"))
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/req/zero_scale.py").read())
