import os, sys, importlib
P = "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain"
if P not in sys.path: sys.path.insert(0, P)
import paris_common, paris_placement_import, paris_map_build, paris_nav_check, paris_shots
for m in (paris_common, paris_placement_import, paris_map_build, paris_nav_check, paris_shots): importlib.reload(m)
pc, imp, pm = paris_common, paris_placement_import, paris_map_build
if os.environ.get('PARIS_NULL'): pc.without_graphics()
pc.load_layout()
