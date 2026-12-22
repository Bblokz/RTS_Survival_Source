"""Saves Ger_IntroMission from the throwaway editor (exec after rear_lib). LOADED = (mtime, size) of the umap at load.
Paint strokes leave the landscape's Nanite mesh on deleted tile materials (black or stray tiles). Its content id covers
only heights, so neither RebuildNavigation nor the save refreshes it: switching enable_nanite off drops the mesh and the
save builds a new one. A material recompile is not needed.
Refuses if the file changed on disk, PIE runs or a temporary TMP_ actor is left; rebuilds the navmesh first."""
import os
import time
_U = 'D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_IntroMission.umap'
require_map()
assert (int(os.path.getmtime(_U)), os.path.getsize(_U)) == LOADED, 'umap changed on disk since load'
assert not unreal.EditorLevelLibrary.get_pie_worlds(False), 'PIE running'
assert not [a for a in all_actors() if a.get_actor_label().startswith('TMP_')], 'temporary actors left'
landscape().set_editor_property('enable_nanite', False)
_T = time.time()
_S = {'on': False}


def _save():
    if not _S['on']:
        if time.time() - _T > 2:
            landscape().set_editor_property('enable_nanite', True)
            unreal.SystemLibrary.execute_console_command(world(), 'RebuildNavigation')
            _S['on'] = True
        return False
    if time.time() - _T < 12 or not nav_ready():
        return False
    print('saved', unreal.EditorLoadingAndSavingUtils.save_map(world(), MAP), 'size', LOADED[1], '->', os.path.getsize(_U))
    return True


_defer = _save
