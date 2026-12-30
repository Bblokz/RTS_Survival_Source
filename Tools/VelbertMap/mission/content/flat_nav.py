"""Builds the navigation of one of our two test maps and saves that map. Runs in the editor of flat_nav.sh."""
import os
import time

import unreal

OURS = ("Ger_Velbert_Flat", "Ger_Velbert_Mission")
NAME = os.environ.get("VELBERT_NAV_MAP", OURS[0])
if NAME not in OURS:
    raise RuntimeError(NAME + " is not ours to save")
FLAT = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert_Test/" + NAME
unreal.EditorLoadingAndSavingUtils.load_map(FLAT)
_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if _world.get_path_name().split(".")[0] != FLAT:
    raise RuntimeError(NAME + " did not open")
_start, _last = time.time(), [0.0]
_nav = unreal.NavigationSystemV1.get_navigation_system(_world)
for _actor in unreal.GameplayStatics.get_all_actors_of_class(_world, unreal.NavMeshBoundsVolume):
    _nav.on_navigation_bounds_updated(_actor)
unreal.SystemLibrary.execute_console_command(_world, "RebuildNavigation")


def _save_when_built():
    # The build starts a moment after the command, so it has to look finished for a while.
    if unreal.NavigationSystemV1.is_navigation_being_built(_world) or not _last[0]:
        _last[0] = time.time()
        return False
    if time.time() - _last[0] < 5.0:
        return False
    point = unreal.NavigationSystemV1.project_point_to_navigation(_world, unreal.Vector(-21000.0, -29600.0, 0.0), None, None, unreal.Vector(500.0, 500.0, 500.0))
    saved = unreal.EditorLoadingAndSavingUtils.save_packages([_world.get_outermost()], False)
    unreal.log_warning("VELBERT_CONTENT navigation %s: built in %.0f s, ground at the headquarters %s" % ("ok" if saved and point else "FAILED", time.time() - _start, point))
    return True


_defer = _save_when_built
