"""Saves Ger_IntroMission from the throwaway editor (exec after rear_lib): refuses if the umap changed on disk since it
was loaded (another session saved) or PIE runs, rebuilds the navmesh, saves when it is built. Update LOADED_MTIME.
"""
import time, os
LOADED_MTIME = '2026-11-27 17:29:27'   # mtime of the umap when the throwaway editor loaded it
UMAP = 'D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_IntroMission.umap'
SAVE_STATE = {'t0': time.time()}
assert time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(os.path.getmtime(UMAP))) == LOADED_MTIME, 'umap changed on disk since load'
assert not unreal.EditorLevelLibrary.get_pie_worlds(False), 'PIE running'
unreal.SystemLibrary.execute_console_command(world(), 'RebuildNavigation')


def _save():
    if time.time() - SAVE_STATE['t0'] < 8 or not nav_ready():
        return False
    print('saving, world', world().get_name())
    save_level()
    print('umap size', os.path.getsize(UMAP), 'mtime', time.ctime(os.path.getmtime(UMAP)))
    return True


_defer = _save
