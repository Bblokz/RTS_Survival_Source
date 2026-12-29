"""Inside a running game (also Play In Editor), right before a picture: puts the trial Tests/LookVeins on the ground cover, the small pieces, the organisms and the rubble that wears the coat now.
Only the running game changes; nothing is saved. From another script: runpy.run_path(<this file>); from the console: py <this file>   (trial_on.py live = the files the game uses again)"""
import runpy, sys
R = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/wet/"
old, live = sys.argv, "live" in sys.argv[1:]
for name, args in (("swap.py", ["live" if live else "veins"]), ("coat.py", ["heaplive" if live else "veinsheaptrial"])):
    sys.argv = [name] + args
    runpy.run_path(R + name, run_name="__main__")
sys.argv = old
