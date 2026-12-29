"""Step of go_live_dusk.sh in the save editor, after living2's survey and before its placement and save: puts B on the open map.  Nothing is saved here."""
import os, sys
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/light3")
import light_apply as LA
_n, _want = len(LA.sub.get_all_level_actors()), int(os.environ["DUSK_ACTORS"])
if _n != _want: raise RuntimeError("STOP: %d actors on the map instead of %d (a class may be missing in this editor, or somebody changed the map): nothing changed" % (_n, _want))
LA.apply(); LA.read(); _bad = LA.faults()
print("DUSK on the open map: actors", _n, "->", len(LA.sub.get_all_level_actors()), "| faults", _bad)
if _bad: raise RuntimeError("STOP: the light is not complete, nothing saved")
