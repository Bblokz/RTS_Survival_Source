"""Builds the navigation of UT_CoopParis and saves it. Runs in the editor of test_map.sh, because a commandlet cannot build it."""
import time

import unreal

COPY = "/Game/RTS_Survival/Maps/UnitTests/UT_CoopParis"

unreal.EditorLoadingAndSavingUtils.load_map(COPY)
_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
_start = time.time()
if _world.get_path_name().split(".")[0] != COPY:
    raise RuntimeError("UT_CoopParis did not open")
unreal.SystemLibrary.execute_console_command(_world, "RebuildNavigation")


def _save_when_built():
    if unreal.NavigationSystemV1.is_navigation_being_built(_world):
        return False
    saved = unreal.EditorLoadingAndSavingUtils.save_packages([_world.get_outermost()], False)
    unreal.log_warning("PARIS_TESTMAP navigation built in %.0f s, saved %s" % (time.time() - _start, saved))
    return True


_defer = _save_when_built
