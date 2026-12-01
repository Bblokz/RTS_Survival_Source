# Sent through npoi_cmd.py to the -nullrhi Berlin editor after the save: starts PIE, waits until the PIE navmesh is
# built (DynamicModifiersOnly: the 123 dynamic-obstacle pieces dirty their tiles at BeginPlay), then runs the
# cemetery checks against the PIE world (walls must still block there), stops PIE.
import importlib
import sys
import time

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/cemetery")
import cmt_check as cc  # noqa: E402

importlib.reload(cc)
UES = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
_st = {"t0": time.time(), "ok_since": None, "done": False}


def _pie():
    g = UES.get_game_world()
    now = time.time()
    if g is None:
        if now - _st["t0"] > 300:
            raise RuntimeError("PIE never started")
        return False
    unreal.GameplayStatics.set_game_paused(g, False)
    building = unreal.NavigationSystemV1.get_navigation_system(g).is_navigation_being_built(g)
    if building:
        _st["ok_since"] = None
    elif _st["ok_since"] is None:
        _st["ok_since"] = now
    if _st["ok_since"] is None or now - _st["ok_since"] < 20 or now - _st["t0"] < 45:
        if now - _st["t0"] > 1500:
            raise RuntimeError("PIE nav never settled")
        return False
    cc.P.world = lambda: g
    print("PIE nav settled after %.0f s" % (now - _st["t0"]))
    cc.check(sections=("openings", "interior", "craters", "around"))
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
    return True


_defer = _pie
