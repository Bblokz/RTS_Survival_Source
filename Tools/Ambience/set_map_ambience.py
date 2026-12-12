"""Sets the Ambience Type of a map's mission manager and saves only that map package.

Headless (full editor, quits when done):
  UnrealEditor.exe RTS_Survival.uproject -ExecutePythonScript="D:/UE5Projects/RTS_Survival/Source/Tools/Ambience/set_map_ambience.py"
      -unattended -nullrhi -nosplash -NoSound -DisablePlugins=Fab,BpGeneratorUltimate
Edit MAP and AMBIENCE below, or set env RTS_AMB_MAP / RTS_AMB_TYPE. The editor DLL must know the ERTSAmbienceType
value (SK_Greenhouse = GREENHOUSE needs the 2026-12-12 build).
"""
import os

import unreal

MAP = os.environ.get("RTS_AMB_MAP", "/Game/RTS_Survival/Maps/Skirmish/SK_Domruine")
AMBIENCE = os.environ.get("RTS_AMB_TYPE", "HORROR")


def log(message):
    unreal.log("RTS_SET_MAP_AMBIENCE " + message)


def run():
    if not hasattr(unreal.RTSAmbienceType, AMBIENCE):
        log("FAIL enum value %s missing in this DLL" % AMBIENCE)
        return
    value = getattr(unreal.RTSAmbienceType, AMBIENCE)
    if not unreal.EditorLoadingAndSavingUtils.load_map(MAP):
        log("FAIL could not load " + MAP)
        return
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    managers = [a for a in actors if isinstance(a, unreal.MissionManager)]
    log("mission managers: %d" % len(managers))
    if len(managers) != 1:
        log("FAIL expected one mission manager")
        return
    manager = managers[0]
    log("before %s = %s" % (manager.get_actor_label(), manager.get_editor_property("m_ambience_type")))
    manager.modify()
    manager.set_editor_property("m_ambience_type", value)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    # Loading the map starts an async navmesh build; saving mid-build drops the tiles (the umap shrinks ~40%).
    # RebuildNavigation is the blocking build, so the tiles are complete before the save.
    unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")
    if not unreal.EditorLoadingAndSavingUtils.save_packages([world.get_outermost()], True):
        log("FAIL save")
        return
    log("after %s = %s, saved" % (manager.get_actor_label(), manager.get_editor_property("m_ambience_type")))
    log("OK")


run()
