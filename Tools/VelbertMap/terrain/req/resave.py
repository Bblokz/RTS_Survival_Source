"""After run_build.sh, in a new process: opens the map, waits until the meshes are ready, rebuilds the navmesh and saves (run_build.sh resave).
Without it the navmesh in the file does not know the things that were placed in the build's own session."""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
import os, vel_save_guard
pc.open_map()
print("track marks removed:", pc.clear_prefix("DECAL_"))                  # borrowed track decals mirrored the moon; the ground paint carries the ruts
_stamp, _wait = os.path.getmtime(pc.UMAP), [200]
unreal.SystemLibrary.execute_console_command(pc.world(), "Editor.AsyncAssetCompilationFinishAll")
def _defer():
    _wait[0] -= 1
    if _wait[0] > 0:
        return False
    pc.rebuild_navigation()
    _bad = vel_nav_check.run(os.environ.get("VELBERT_TAG", "r1"))
    vel_nav_check.grid(os.environ.get("VELBERT_TAG", "r1"))
    print("not as wanted:", _bad)
    go, why = vel_save_guard.allowed(own_handle=True)
    print("before the save:", "GO" if go else "NO", why)
    if not go or os.path.getmtime(pc.UMAP) != _stamp:
        raise RuntimeError("not allowed to save now, or the file changed meanwhile: nothing saved")
    pc.save_map()
    # after the save: boxes for a moment, never in the file
    _hill = vel_nav_check.hill_one()
    with open(pc.WORK + os.environ.get("VELBERT_TAG", "r1") + "/nav.txt", "a") as _h: _h.write("\n" + "\n".join(_hill) + "\n")
    return True
