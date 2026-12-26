"""Trial for terrain round 7, part 1: a private copy of the saved round 7 map with my OLD places. The check must find what lost its house. Nothing is saved."""
import sys, importlib, shutil
for p in ("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2"):
    if p not in sys.path: sys.path.insert(0, p)
import paris_common as pc, living2_place as L, living2_air as A
R7 = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/r7/"; os.makedirs(R7, exist_ok=True)
if not hasattr(unreal, "_paris_real_subsystem"): unreal._paris_real_subsystem = unreal.get_editor_subsystem
A.check(W2, R7 + "air_old_places.json")
