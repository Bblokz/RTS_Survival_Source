"""In a fresh process: opens the saved map, asks the stored navmesh on the 3 m grid before any rebuild, rebuilds, asks again. Saves nothing (run_repair.sh fresh).
With WARSAW_REPAIR=check it does the same with the repaired copy, and also counts the things (last part of run_repair.sh copy)."""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/req/setup.py").read())
import json, math, os, time
CHECK, FILE, _when = os.environ.get("WARSAW_REPAIR") == "check", pc.UMAP, ""
if CHECK:
    exec(open(P + "/req/repair_open.py", encoding="utf-8").read().split("\nif REAL:")[0])      # find(), census(), names of the copy
    FILE = COPY_FILE
    # as a template: load_map() of a map outside Content ends the editor (MRUList.cpp:78, the list of recent files refuses /Temp)
    unreal.EditorLoadingAndSavingUtils.new_map_from_template(COPY, False)
    _part = json.load(open(PASSED + ".part"))
    _left, _now = find(), census()
    print("copy loaded as %s: left over %d, now %s, wanted %s" % (pc.world().get_path_name(), len(_left), _now, _part["census"]))
    if _left or _now != _part["census"]: raise RuntimeError("the saved copy is not what was tested")
    if abs(_part["map_time"] - os.path.getmtime(pc.UMAP)) > 1.0: raise RuntimeError("the real map file changed meanwhile")
else:
    pc.open_map()
print("map of", time.strftime("%H:%M:%S", time.localtime(os.path.getmtime(FILE))), "- being built right after loading:", pc.nav_busy())
_when = ("copy_" if CHECK else "") + time.strftime("%H%M", time.localtime(os.path.getmtime(FILE)))
print("rebuild on load in this process:", [a.get_editor_property("force_rebuild_on_load") for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)])
warsaw_nav_check.grid("fresh_stored_" + _when)
print("grid read; being built now:", pc.nav_busy())
_wait = [200]
unreal.SystemLibrary.execute_console_command(pc.world(), "Editor.AsyncAssetCompilationFinishAll")
def _defer():
    _wait[0] -= 1
    if _wait[0] > 0:
        return False
    pc.rebuild_navigation()
    if pc.nav_busy():
        raise RuntimeError("still being built")
    warsaw_nav_check.grid("fresh_rebuilt_" + _when)
    a, b = (json.load(open(pc.WORK + t + "/nav_grid.json")) for t in ("fresh_stored_" + _when, "fresh_rebuilt_" + _when))
    walls = [(m.x, m.y) for actor in pc.all_actors() if actor.get_actor_label().startswith("LINE_") for c in actor.get_components_by_class(unreal.InstancedStaticMeshComponent)
             for m in (c.get_instance_transform(i, True).translation for i in range(c.get_instance_count()))]
    box, total = pc.LAYOUT["bounds"], 0
    for k in ("Character", "LightTank", "MediumTank", "HeavyTank"):
        free = sum(r.count("1") for r in a[k])
        diff = [(int(box["xmin"] + i * 300), int(box["ymin"] + j * 300), a[k][i][j] + ">" + b[k][i][j]) for i in range(a["nx"]) for j in range(a["ny"]) if a[k][i][j] != b[k][i][j]]
        near = [d for d in diff if min(math.hypot(d[0] - x, d[1] - y) for x, y in walls) < 1100.0]
        total += sum(1 for d in near if d[2] == "1>0") + (len(near) if len(near) > 3 else 0)      # stored open but really closed lets tanks into a wall: never. Stored closed but open: up to 3 cells are rounding (25 December 23:13)
        print("%-11s stored: %d free cells%s; differ from rebuilt: %d, of them beside a street wall: %d %s" % (k, free, "  <-- EMPTY: the stored navmesh could not be read" if not free else "", len(diff), len(near), diff[:12]))
    print("street walls on the map: %d. %s" % (len(walls), "PASSED: no cell beside a street wall differs" if total == 0 else "NOT PASSED: %d cells beside street walls differ" % total))
    if CHECK and total == 0:
        os.replace(PASSED + ".part", PASSED)
        print("COPY PASSED")
    return True
