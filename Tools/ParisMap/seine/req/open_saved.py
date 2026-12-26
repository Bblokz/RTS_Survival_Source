# Opens the saved Coop_Paris as it is, for pictures. Never saves it.
import sys
for p in ("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/seine"):
    if p not in sys.path:
        sys.path.insert(0, p)
import paris_common as pc
pc.open_map(); pc.load_layout()
print("kit actors on the saved map:", sum(a.get_actor_label().startswith("PAR_SEINE") for a in pc.all_actors()))
