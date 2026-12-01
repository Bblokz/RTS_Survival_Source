import importlib, sys, time
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/boulevard")
import boulevard_place as bp; importlib.reload(bp)
t = time.time()
bp.survey()
print("survey s", round(time.time() - t, 1))
