"""Saves the open Berlin map (Ger_Berlin or Coop_Berlin, nothing else) from the throwaway editor. Run through sc_cmd.py;
uses the loop's _defer to wait on ticks.
Saving during the navigation build that follows loading writes an empty navmesh, so this waits for it, builds once more in
one go (RebuildNavigation blocks) and refuses to save when navigation is not there or a host link is missing."""
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/soundscape")
import sc_links

_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
_package = _world.get_path_name().split(".")[0]
_state = {"ticks": 0, "rebuilt": 0}
_MAX_TICKS = 20000


def _nav_ready():
    if unreal.NavigationSystemV1.is_navigation_being_built(_world):
        return False
    navs = unreal.GameplayStatics.get_all_actors_of_class(_world, unreal.RecastNavMesh)
    return len(navs) > 0 and all(nav.get_actor_bounds(False)[1].x > 0.0 for nav in navs)


def _refusal():
    if _package not in sc_links.MAPS:
        return "the open map is " + _package
    if _state["ticks"] >= _MAX_TICKS:
        return "navigation is not ready after %d ticks" % _MAX_TICKS
    wrong = sc_links.problems(unreal.GameplayStatics.get_all_actors_of_class(_world, unreal.Actor))
    return "; ".join(wrong)


def _save_when_ready():
    _state["ticks"] += 1
    if _package in sc_links.MAPS and _state["ticks"] < _MAX_TICKS:
        if _state["ticks"] < 30 or not _nav_ready():
            return False
        if not _state["rebuilt"]:
            unreal.SystemLibrary.execute_console_command(_world, "RebuildNavigation")
            _state["rebuilt"] = _state["ticks"]
            return False
        if _state["ticks"] < _state["rebuilt"] + 30:
            return False
    refusal = _refusal()
    if refusal:
        print("REFUSED, not saved:", refusal)
        return True
    saved = unreal.EditorLoadingAndSavingUtils.save_map(_world, _package)
    print("navigation ready after %d ticks; saved %s: %s" % (_state["ticks"], _package, saved))
    print("still unsaved in this editor:", [p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()],
          [p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()][:20])
    return True


_defer = _save_when_ready
