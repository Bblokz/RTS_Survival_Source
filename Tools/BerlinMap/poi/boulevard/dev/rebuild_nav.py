import unreal, time
_w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
unreal.SystemLibrary.execute_console_command(_w, "RebuildNavigation")
_st = {"n": 0, "t": time.time()}
def _wait():
    _st["n"] += 1
    if _st["n"] < 20:
        return False
    if unreal.NavigationSystemV1.is_navigation_being_built(_w):
        return False
    print("nav rebuilt in %.0f s" % (time.time() - _st["t"]))
    return True
_defer = _wait
