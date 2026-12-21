"""Rebuilds every navmesh of the open map and waits until the build is done (optionally saves: SAVE_AFTER=True)."""
import unreal


class NavWaiter(object):
    def __init__(self, save):
        self.ticks = 0
        self.save = save

    def __call__(self):
        import unreal as ue
        self.ticks += 1
        world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
        building = ue.NavigationSystemV1.is_navigation_being_built(world)
        self.seen_building = getattr(self, "seen_building", False) or building
        # Done once a build was seen to finish, or when none started within 300 ticks.
        if building or self.ticks < 20 or (not self.seen_building and self.ticks < 300):
            return False
        print("nav built after", self.ticks, "ticks")
        if self.save:
            print("saved", ue.EditorLoadingAndSavingUtils.save_map(world, world.get_path_name().split(".")[0]),
                  world.get_path_name())
        return True


_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
unreal.SystemLibrary.execute_console_command(_world, "RebuildNavigation")
_defer = NavWaiter(globals().get("SAVE_AFTER", False))
