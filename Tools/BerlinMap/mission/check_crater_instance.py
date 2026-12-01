"""Read-only: Ger_Berlin's Mission_Berlin_Arrival instance values (CraterLineSeconds / CraterLine) vs the class default."""
import json
import unreal
MAP = "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin"
OUT = unreal.Paths.project_saved_dir() + "BerlinCraterLine/instance.json"
rep = {}
world = unreal.EditorLoadingAndSavingUtils.load_map(MAP)
rep["world"] = str(world.get_path_name()) if world else None
actors = []
if world:
    actors = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
              if a.get_class().get_name() == "BP_MissionManager_C"]
rep["managers"] = len(actors)
for m in (actors[0].get_editor_property("missions") if actors else []):
    if m and m.get_class().get_name() == "Mission_Berlin_Arrival_C":
        rep["instance_crater_secs"] = m.get_editor_property("CraterLineSeconds")
        rep["instance_crater_line"] = str(m.get_editor_property("CraterLine").get_path_name())
        rep["instance_outer"] = str(m.get_outer().get_path_name())
import os
os.makedirs(os.path.dirname(OUT), exist_ok=True)
open(OUT, "w").write(json.dumps(rep, indent=1))
unreal.log("CRATER_INSTANCE " + json.dumps(rep))
