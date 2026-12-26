import importlib, os, sys, time
for p in ("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2"):
    if p not in sys.path: sys.path.insert(0, p)
import living2_place as L; importlib.reload(L)
_t = time.time()
L.run(W2, lambda cls, loc, rot: unreal.MissionMapTestLibrary.map_test_spawn_actor(W2, cls, loc, rot))
print("seconds", round(time.time() - _t, 1))
_name = W2.get_path_name().split(".")[0]
if "/TMP_Paris_" in _name:                      # the real map is saved by req_save_real.py only
    print("save copy", unreal.EditorLoadingAndSavingUtils.save_map(W2, _name))
