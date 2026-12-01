import importlib, sys
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/boulevard")
import boulevard_check as bc; importlib.reload(bc)
bc.check(baseline=True)
