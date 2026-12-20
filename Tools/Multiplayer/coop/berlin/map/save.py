"""Rebuilds navigation of the open Coop_Berlin and saves it; refuses any other map. Prints the gate's first problem."""
import unreal

LEVEL = "/Game/RTS_Survival/Maps/COOP/Coop_Berlin"
TICKS = [0]


def _defer():
    import unreal as ue
    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    TICKS[0] += 1
    if world.get_path_name().split(".")[0] != LEVEL:
        print("REFUSED: open map is", world.get_path_name())
        return True
    if TICKS[0] < 30 or ue.NavigationSystemV1.is_navigation_being_built(world):
        return False
    ue.SystemLibrary.execute_console_command(world, "RebuildNavigation")
    print("saved", ue.EditorLoadingAndSavingUtils.save_map(world, LEVEL))
    print("dirty", [p.get_name() for p in ue.EditorLoadingAndSavingUtils.get_dirty_map_packages()],
          [p.get_name() for p in ue.EditorLoadingAndSavingUtils.get_dirty_content_packages()])
    print("gate", ue.CoopBerlinAuthoring.gate_problem(world))
    return True
