"""In a fresh process: opens the saved map, asks the stored navmesh on the 3 m grid before any rebuild, rebuilds, asks again. Saves nothing (run_repair.sh fresh).
With VELBERT_REPAIR=check it does the same with the repaired copy, and also counts the things (last part of run_repair.sh copy)."""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
import json, math, os, time
_when = ""
pc.open_map()
print("map of", time.strftime("%H:%M:%S", time.localtime(os.path.getmtime(pc.UMAP))), "- being built right after loading:", pc.nav_busy())
_when = time.strftime("%H%M", time.localtime(os.path.getmtime(pc.UMAP)))
print("rebuild on load in this process:", [a.get_editor_property("force_rebuild_on_load") for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)])
vel_nav_check.grid("fresh_stored_" + _when)
print("grid read; being built now:", pc.nav_busy())
import vel_places_check
try: vel_places_check.run(os.environ.get("VELBERT_TAG") or "fresh")            # asked before any rebuild: the stored navmesh
except Exception as _e: import traceback; print("PROBLEM places check:", traceback.format_exc())
pc.without_graphics()                                # the ordinary spawner asks the viewport and dies in an editor without one
for _p, _x in imp.prefixes().items():
    if imp.delivered(_p):
        for _line in imp._spot_check(_p, _x): print("PROBLEM", _p, _line)
_wait = [200]
unreal.SystemLibrary.execute_console_command(pc.world(), "Editor.AsyncAssetCompilationFinishAll")
def _defer():
    _wait[0] -= 1
    if _wait[0] > 0:
        return False
    pc.rebuild_navigation()
    if pc.nav_busy():
        raise RuntimeError("still being built")
    vel_nav_check.grid("fresh_rebuilt_" + _when)
    a, b = (json.load(open(pc.WORK + t + "/nav_grid.json")) for t in ("fresh_stored_" + _when, "fresh_rebuilt_" + _when))
    bad = 0
    for k in ("Character", "LightTank", "MediumTank", "HeavyTank"):
        free = sum(r.count("1") for r in a[k])
        diff = [(int(pc.LAYOUT["bounds"]["xmin"] + i * 300), int(pc.LAYOUT["bounds"]["ymin"] + j * 300), a[k][i][j] + ">" + b[k][i][j]) for i in range(a["nx"]) for j in range(a["ny"]) if a[k][i][j] != b[k][i][j]]
        opened = sum(1 for d in diff if d[2] == "1>0")                     # stored open but really closed lets tanks into a wall
        bad += free == 0 or len(diff) > 0.004 * free or opened > 0.002 * free
        print("%-11s stored: %d free cells%s; differ from rebuilt: %d, of them stored open but closed: %d %s" % (k, free, "  <-- EMPTY" if not free else "", len(diff), opened, diff[:12]))
    if bad: raise RuntimeError("NOT PASSED: stored and rebuilt navmesh differ")
    print("NOT PASSED" if bad else "PASSED: the navmesh in the file is the one a rebuild gives")
    return True
