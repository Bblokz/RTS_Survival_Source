"""Step 1: save a copy of Ger_Berlin under the menu's working name. Runs in the editor server (menu_cmd.py).
Ger_Berlin itself is only read; nothing of it is ever saved."""
import unreal

SOURCE = "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin"
COPY = globals().get("MENU_COPY", "/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame_Berlin")


class Waiter(object):
    def __init__(self):
        self.ticks = 0

    def __call__(self):
        import unreal as ue
        self.ticks += 1
        world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
        if self.ticks < 30 or ue.NavigationSystemV1.is_navigation_being_built(world):
            return False
        saved = ue.EditorLoadingAndSavingUtils.save_map(world, COPY)
        now = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
        print("saved", saved, "open map is", now.get_path_name())
        print("dirty maps", [p.get_name() for p in ue.EditorLoadingAndSavingUtils.get_dirty_map_packages()])
        return True


if unreal.EditorAssetLibrary.does_asset_exist(COPY):
    print("copy exists already; delete it first")
else:
    unreal.EditorLoadingAndSavingUtils.load_map(SOURCE)
    _defer = Waiter()
