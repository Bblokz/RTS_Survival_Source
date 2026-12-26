import os, sys, importlib
P = "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain"
if P not in sys.path: sys.path.insert(0, P)
import warsaw_common, warsaw_placement_import, warsaw_map_build, warsaw_nav_check, warsaw_shots
for m in (warsaw_common, warsaw_placement_import, warsaw_map_build, warsaw_nav_check, warsaw_shots): importlib.reload(m)
pc, imp, pm = warsaw_common, warsaw_placement_import, warsaw_map_build
if os.environ.get('WARSAW_NULL'): pc.without_graphics()
pc.load_layout()
