"""2026-12-09: mission starting resources on the intro and Berlin maps (re-runnable).

- Ger_IntroMission: bM_FillHQStorage = True (HQ starts with every storage slot full).
- Ger_Berlin: 600 radixite, 200 metal, 100 vehicle parts (added as storage plus amount, like a resource card).
A mission that sets these skips the profile's resource cards (UPlayerProfileLoader::LoadProfile), so the editor
profile and a packaged build's profile start the same.

Needs an editor build that has FMissionStartingResources::bM_FillHQStorage.
DO NOT run it as a commandlet (-run=pythonscript): saving either map there crashes in
ULandscapeHeightfieldCollisionComponent::PreSave -> FMaterial::FinishCacheShaders (seen 2026-12-09 with -nullrhi and
with -RenderOffscreen; the umaps were left untouched). Applied instead in the full editor on 2026-12-09:
open_level, then set M_MissionStartingResources on the MissionManager to the texts below, then save the level.
Result when run in the editor: Saved/Missions/mission_starting_resources.txt
"""
import os

import unreal

MAPS = {
    "/Game/RTS_Survival/Maps/GerMissions/Ger_IntroMission":
        "(M_Radixite=0,M_Metal=0,M_VehicleParts=0,bM_FillHQStorage=True)",
    "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin":
        "(M_Radixite=600,M_Metal=200,M_VehicleParts=100,bM_FillHQStorage=False)",
}
OUT = unreal.Paths.project_saved_dir() + "Missions/mission_starting_resources.txt"
LINES = []


def log(msg):
    LINES.append(str(msg))
    unreal.log("MISSION_START_RES " + str(msg))


def set_on_map(map_path, struct_text):
    world = unreal.EditorLoadingAndSavingUtils.load_map(map_path)
    if world is None:
        log("FAIL could not load " + map_path)
        return
    managers = [a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.MissionManager)]
    if len(managers) != 1:
        log("FAIL %s has %d mission managers" % (map_path, len(managers)))
        return
    manager = managers[0]
    starting = manager.get_editor_property("M_MissionStartingResources")
    log("%s before: %s" % (map_path, starting.export_text()))
    starting.import_text(struct_text)
    manager.set_editor_property("M_MissionStartingResources", starting)
    readback = manager.get_editor_property("M_MissionStartingResources").export_text()
    log("%s after: %s" % (map_path, readback))
    saved = unreal.EditorLoadingAndSavingUtils.save_map(world, map_path)
    log("%s saved: %s" % (map_path, saved))


for each_map, each_text in MAPS.items():
    set_on_map(each_map, each_text)

os.makedirs(os.path.dirname(OUT), exist_ok=True)
with open(OUT, "w") as handle:
    handle.write("\n".join(LINES) + "\n")
