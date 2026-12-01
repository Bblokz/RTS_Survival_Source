# Dry-run helper (sent through npoi_cmd.py): rebuild the navmesh once, then wait until it is built and stays so for
# 20 s of ticks (fc_wait_nav pattern). Not part of place(): the main thread does its own single rebuild.
import time
import unreal

_w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
unreal.SystemLibrary.execute_console_command(_w, "RebuildNavigation")
_st = {"t0": time.time(), "ok_since": None, "seen_building": False}


def _nav_ready():
    NS = unreal.NavigationSystemV1
    building = NS.is_navigation_being_built(_w)
    if building:
        _st["seen_building"] = True
    now = time.time()
    if building:
        _st["ok_since"] = None
    elif _st["ok_since"] is None:
        _st["ok_since"] = now
    if _st["ok_since"] is not None and now - _st["ok_since"] > 20 and now - _st["t0"] > 30:
        print("nav ready after %.0f s (saw building: %s)" % (now - _st["t0"], _st["seen_building"]))
        return True
    if now - _st["t0"] > 2400:
        raise RuntimeError("nav never finished")
    return False


_defer = _nav_ready
