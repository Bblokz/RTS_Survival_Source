"""Step of go_live_dusk.sh in the fresh editor after the save: is all of B in the saved map?"""
import sys
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/light3")
import light_apply as LA
LA.read()
_all = [a.get_actor_label() for a in LA.sub.get_all_level_actors()]
print("DUSK CHECK actors", len(_all), "PAR_ATMO_", sum(n.startswith("PAR_ATMO_") for n in _all), "PAR_LIV2_", sum(n.startswith("PAR_LIV2_") for n in _all), "light faults", LA.faults(), "end")
