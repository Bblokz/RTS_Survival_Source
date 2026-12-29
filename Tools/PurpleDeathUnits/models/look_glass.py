"""The real shader code of the black plates and of the glass lines on the processor (scripts of ../../PurpleDeathGrowth/glass, only read), with values to try. No Unreal, no graphics card.
python look_glass.py plate|vein <name> [Parameter=value ...]      -> Saved/PurpleFaction/units/models/Work/look_<name>.png"""
import os
import runpy
import sys

sys.dont_write_bytecode = True
GLASS = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/glass/"
WORK = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/models/Work/look_"
what, name, rest = sys.argv[1], sys.argv[2], sys.argv[3:]
sys.path[:0] = [GLASS, GLASS + "vein"]
if what == "plate":
    import glass_common
    glass_common.OUT = WORK
    made, script, args = "preview_plate.png", GLASS + "preview_glass.py", ["plate"]
else:
    import vein_common
    vein_common.OUT = WORK
    made, script, args = "vein.png", GLASS + "vein/preview_vein.py", []
sys.argv = [script] + args + rest
runpy.run_path(script, run_name="__main__")
os.replace(WORK + made, WORK + name + ".png")
