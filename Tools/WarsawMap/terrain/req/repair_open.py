"""First part of run_repair.sh: opens the map, or (WARSAW_REPAIR=copy, the default) a copy of it in Saved/, outside Content. settle.py must run between this and repair_r6.py:
in the tick of loading many meshes have no collision yet, and a navmesh built then is wrong all over the map (25 December 08:41)."""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/req/setup.py").read())
import json, math, os, shutil, time
REAL = os.environ.get("WARSAW_REPAIR") == "real"
COPY, COPY_FILE = "/Temp/Warsaw/Ger_Warschau_RepairTest", pc.ROOT + "Saved/Warsaw/Ger_Warschau_RepairTest.umap"
SOURCE, SOURCE_FILE = COPY + "_Source", COPY_FILE.replace(".umap", "_Source.umap")      # a copy of the file, so that the editor never opens the map itself
PASSED = pc.WORK + "repair_copy_passed.json"
with open("D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain/repairs_r6.json") as _h:
    TODO = json.load(_h)
HISM = unreal.InstancedStaticMeshComponent

def instances(prefix):
    for actor in pc.all_actors():
        if actor.get_actor_label().startswith(prefix):
            for comp in actor.get_components_by_class(HISM):
                for i in range(comp.get_instance_count()):
                    yield actor, comp, i, comp.get_instance_transform(i, True)

def find():
    """[(kind, text, actor, component or None, index)]"""
    out = []
    for actor, comp, i, t in instances("VEG_"):
        p = t.translation
        if min(math.hypot(p.x - x, p.y - y) for x, y in TODO["pits"]) < TODO["pit_radius"] and abs(p.z - 1200.0) < 200.0:
            out.append(("plant", "%s at (%.0f, %.0f)" % (comp.static_mesh.get_name(), p.x, p.y), actor, comp, i))
    for actor, comp, i, t in instances("LINE_"):
        box = comp.static_mesh.get_bounding_box()
        m = unreal.MathLibrary.transform_location(t, unreal.Vector((box.min.x + box.max.x) / 2, (box.min.y + box.max.y) / 2, 0.0))
        if any(comp.static_mesh.get_name() == n and math.hypot(m.x - x, m.y - y) < 100.0 for n, x, y in TODO["fronts"]):
            out.append(("front", "%s, middle (%.0f, %.0f)" % (comp.static_mesh.get_name(), m.x, m.y), actor, comp, i))
    for actor in pc.all_actors():
        p, c = actor.get_actor_location(), actor.get_class().get_name()
        if any(c == n + "_C" and math.hypot(p.x - x, p.y - y) < 50.0 for n, x, y in TODO["cover"]):
            out.append(("cover", "%s %s at (%.0f, %.0f)" % (actor.get_actor_label(), c, p.x, p.y), actor, None, -1))
    return out

def census():
    actors = pc.all_actors()
    return {"actors": len(actors), "instances": sum(c.get_instance_count() for a in actors for c in a.get_components_by_class(HISM))}

def cover_near():
    rows = {}
    for name, x, y, r in TODO["cover_check"]:
        rows[name] = sorted("%s (%d m)" % (a.get_class().get_name()[3:-2], math.hypot(a.get_actor_location().x - x, a.get_actor_location().y - y) / 100)
                            for a in pc.all_actors() if a.get_class().get_name().startswith(("BP_Cover_", "BP_BerlinCover")) and math.hypot(a.get_actor_location().x - x, a.get_actor_location().y - y) < r)
    return rows

if REAL:
    _ok = json.load(open(PASSED))                  # only the very file that the copy was made from
    if abs(_ok["map_time"] - os.path.getmtime(pc.UMAP)) > 1.0:
        raise RuntimeError("the map changed after the test on the copy: nothing done, test again")
    if _ok["want"] != TODO["want"]:
        raise RuntimeError("the list changed after the test on the copy: nothing done, test again")
_stamp = os.path.getmtime(pc.UMAP)
_points = json.load(open(pc.WORK + "wall_points.json"))
def heavy_on_walls():
    """At how many of these points beside the low street walls the navmesh lets a heavy tank stand (0 is right)."""
    nav, n = warsaw_nav_check.navs_and_filters()[0]["HeavyTank"], 0
    for x, y in _points:
        p = unreal.Vector(x, y, pc.ground_z(x, y))
        q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), p, nav, None, unreal.Vector(80.0, 80.0, 250.0))
        n += q is not None and abs(q.x - x) < 100.0 and abs(q.y - y) < 100.0 and (q.x, q.y, q.z) != (0.0, 0.0, 0.0)
    return n
def nav_values():
    for a in pc.all_actors():
        if isinstance(a, unreal.RecastNavMesh):
            print("  navmesh %-28s force_rebuild_on_load %s, runtime_generation %s" % (a.get_actor_label(), a.get_editor_property("force_rebuild_on_load"), a.get_editor_property("runtime_generation")))
if REAL:
    pc.open_map()
else:
    shutil.copy2(pc.UMAP, SOURCE_FILE)
    unreal.EditorLoadingAndSavingUtils.new_map_from_template(SOURCE, False)      # load_map() of a map outside Content ends the editor (MRUList.cpp:78)
def lane():
    """Behind the second way: length from just inside the wall to the vault, and the free width at the piece, per class."""
    q, (navs, filters), out = TODO["lane"], warsaw_nav_check.navs_and_filters(), {}
    for k, nav in navs.items():
        ways = [warsaw_nav_check._find(nav, filters[k], a, q["to"]) for a in q["from"]]
        free = 0
        for i in range(-30, 31):                    # 15 m to both sides, every 50 cm, across the lane
            x, y = q["across"][0] - q["along"][1] * i * 50.0, q["across"][1] + q["along"][0] * i * 50.0
            p = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(x, y, pc.ground_z(x, y)), nav, None, unreal.Vector(25.0, 25.0, 250.0))
            free += p is not None and abs(p.x - x) < 30.0 and abs(p.y - y) < 30.0 and (p.x, p.y, p.z) != (0.0, 0.0, 0.0)
        out[k] = (ways, free * 0.5)
    return out
print("right after loading, before any rebuild (being built: %s): heavy tank can stand at %d of %d points beside street walls" % (pc.nav_busy(), heavy_on_walls(), len(_points)))
try:
    nav_values()
except Exception as _e:
    print("  values of the navmesh actors not readable:", _e)
if not REAL:
    if not unreal.EditorLoadingAndSavingUtils.save_map(pc.world(), COPY) or not os.path.exists(COPY_FILE):
        raise RuntimeError("the copy was not saved")
    if pc.world().get_path_name().split(".")[0] != COPY:
        raise RuntimeError("open level is %s, not the copy" % pc.world().get_path_name())
    pc.MAP_PATH = COPY
print("works on", pc.world().get_path_name().split(".")[0])
