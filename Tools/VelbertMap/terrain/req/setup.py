import os, sys, importlib
P = "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain"
if P not in sys.path: sys.path.insert(0, P)
import vel_common, vel_placement_import, vel_map_build, vel_nav_check, vel_shots
for m in (vel_common, vel_placement_import, vel_map_build, vel_nav_check, vel_shots): importlib.reload(m)
pc, imp, pm = vel_common, vel_placement_import, vel_map_build
if os.environ.get('VELBERT_NULL'): pc.without_graphics()
pc.load_layout()
