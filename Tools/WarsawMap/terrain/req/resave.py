"""After run_build.sh, in a new process: opens the map, waits until the meshes are ready, rebuilds the navmesh and saves (run_repair.sh resave).
Without it the navmesh in the file does not know the street walls that were placed in the build's own session."""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/req/setup.py").read())
import os, warsaw_save_guard
pc.open_map()
_stamp, _wait = os.path.getmtime(pc.UMAP), [200]
unreal.SystemLibrary.execute_console_command(pc.world(), "Editor.AsyncAssetCompilationFinishAll")
def _defer():
    _wait[0] -= 1
    if _wait[0] > 0:
        return False
    pc.rebuild_navigation()
    print("not as wanted:", warsaw_nav_check.run("resaved"))
    go, why = warsaw_save_guard.allowed(own_handle=True)
    print("before the save:", "GO" if go else "NO", why)
    if not go or os.path.getmtime(pc.UMAP) != _stamp:
        raise RuntimeError("not allowed to save now, or the file changed meanwhile: nothing saved")
    pc.save_map()
    return True
