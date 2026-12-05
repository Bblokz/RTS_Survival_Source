"""Saves Ger_Berlin from the throwaway editor once the navmesh is built (saving during the load-time rebuild saves an
empty navmesh). Run through sc_cmd.py; uses the loop's _defer to wait on ticks."""
import unreal

_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
_state = {"ticks": 0}


def _nav_ready():
    if unreal.NavigationSystemV1.is_navigation_being_built(_world):
        return False
    navs = unreal.GameplayStatics.get_all_actors_of_class(_world, unreal.RecastNavMesh)
    for nav in navs:
        _origin, extent = nav.get_actor_bounds(False)
        if extent.x <= 0.0:
            return False
    return True


def _save_when_ready():
    _state["ticks"] += 1
    if not _nav_ready() and _state["ticks"] < 20000:
        return False
    saved = unreal.EditorLoadingAndSavingUtils.save_map(_world, _world.get_path_name().split(".")[0])
    print("nav ready after %d ticks; saved Ger_Berlin: %s" % (_state["ticks"], saved))
    return True


_defer = _save_when_ready
