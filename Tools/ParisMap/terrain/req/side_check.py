# Counts the map file that waits in Saved (Unreal mounts Saved as /Temp) without opening it as a level.
# Not through load_map: that reads the whole map and then stops the editor, because its list of recent maps refuses names under /Temp.
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/req/setup.py").read())
import collections
unreal.load_asset("/Temp/Paris/terrain/side/Coop_Paris.Coop_Paris")
_a = [a for a in unreal.ObjectIterator(unreal.Actor) if a.get_path_name().startswith("/Temp/Paris/terrain/side/")]
print("waiting file:", len(_a), "actors", sorted(collections.Counter(a.get_actor_label().split("_")[0] for a in _a).items()))
