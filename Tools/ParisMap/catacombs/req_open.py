"""Request: opens Coop_Paris in this throwaway editor and places the package. Nothing is saved."""
import importlib
import sys

for folder in ("terrain", "catacombs"):
    folder = "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/" + folder
    if folder not in sys.path:
        sys.path.insert(0, folder)
import paris_common as pc
import paris_placement_import as importer

pc.open_map()
pc.load_layout()
print("placed without problems:", importer.run("catacombs"))
mine = [a for a in pc.all_actors() if a.get_actor_label().startswith("PAR_CATACOMBS_")]
print(len(mine), "actors")
for a in mine:
    if "Entrance" in a.get_actor_label() or "Station_" in a.get_actor_label():
        at = a.get_actor_location()
        print(a.get_actor_label(), round(at.x), round(at.y), round(at.z), "ground under pivot", round(pc.ground_z(at.x, at.y)))
