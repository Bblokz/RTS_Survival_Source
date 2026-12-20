"""Step 1: save a copy of Ger_Berlin as Maps/COOP/Coop_Berlin. Runs in the editor server (BerlinMap/berlin_cmd.py).
The single-player map is only read; nothing of it is ever saved."""
import unreal

SOURCE = "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin"
COPY = "/Game/RTS_Survival/Maps/COOP/Coop_Berlin"


class Waiter(object):
    def __init__(self):
        self.ticks = 0

    def __call__(self):
        import unreal as ue
        self.ticks += 1
        world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
        if self.ticks < 30 or ue.NavigationSystemV1.is_navigation_being_built(world):
            return False
        ue.SystemLibrary.execute_console_command(world, "RebuildNavigation")
        saved = ue.EditorLoadingAndSavingUtils.save_map(world, COPY_PATH[0])
        now = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
        print("saved", saved, "open map is", now.get_path_name())
        dirty = [p.get_name() for p in ue.EditorLoadingAndSavingUtils.get_dirty_map_packages()]
        print("dirty maps", dirty)
        return True


if unreal.EditorAssetLibrary.does_asset_exist(COPY):
    print("copy exists already")
else:
    COPY_PATH = [COPY]
    unreal.EditorLoadingAndSavingUtils.load_map(SOURCE)
    _defer = Waiter()
