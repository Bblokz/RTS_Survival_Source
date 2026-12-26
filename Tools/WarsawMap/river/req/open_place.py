# Opens Ger_Warschau in the throwaway editor and puts the River package in, as terrain's importer will. The map is never saved here.
import os, sys
sys.dont_write_bytecode = True
for p in ("terrain", "river"):
    p = "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/" + p
    if p not in sys.path:
        sys.path.insert(0, p)
import warsaw_common as pc
import warsaw_placement_import as wpi
if os.environ.get("RIVER_NULL"):
    pc.without_graphics()
pc.open_map(); pc.load_layout()
print("placed without problems:", wpi.run("river"))
mine = [a for a in pc.all_actors() if a.get_actor_label().startswith("WAR_RIV_")]
print("river actors", len(mine), "left stand-ins", [a.get_actor_label() for a in pc.all_actors() if a.get_actor_label().startswith("STAND_river")], "all", len(pc.all_actors()))
