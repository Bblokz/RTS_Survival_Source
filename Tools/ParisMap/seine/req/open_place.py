# Opens Coop_Paris in the throwaway editor and puts the Seine package in (bridges + kit). The map is never saved here.
import importlib, json, sys
for p in ("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/seine"):
    if p not in sys.path:
        sys.path.insert(0, p)
sys.dont_write_bytecode = True
import paris_common as pc
import seine_line, place_kit
pc.open_map(); pc.load_layout()
print("removed", pc.clear_prefix("GREY_seine_"), "grey,", pc.clear_prefix("PAR_SEINE"), "old")
for e in json.load(open("D:/UE5Projects/RTS_Survival/Saved/Paris/seine/placement_bridges.json"))["actors"]:
    pc.spawn(unreal.EditorAssetLibrary.load_blueprint_class(e["class"].split(".")[0]), *e["at"], e["yaw"], "PAR_SEINE_" + e["label"])
print("kit:", place_kit.run(pc.world()))
print("actors on the map:", len(pc.all_actors()))
