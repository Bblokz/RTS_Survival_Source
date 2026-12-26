"""Textures, landscape master, haze and sky materials in one commandlet (run_cmdlet.sh <this> materials render; never with a map loaded)."""
import runpy
T = "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/"
for name in ("warsaw_ground_material.py", "warsaw_haze_material.py"):
    try:
        runpy.run_path(T + name, run_name="__main__")
    except SystemExit:
        pass
