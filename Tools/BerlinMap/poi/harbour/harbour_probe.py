# Read-only probe for the harbour build (sent to the npoi editor). Measures nav agents, the landscape grid, the Spree
# water plane, wall / crane / blocker / ruin-kit sizes, and surveys the west strip (X 3500..7500) that the 11:00 dump
# does not cover. Test spawns use spawn_actor_from_object ONLY (spawn_actor_from_class crashes under -nullrhi) and are
# destroyed again.
import sys
import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/harbour")
import importlib
import harbour_place as hp
importlib.reload(hp)

w = hp.world()
for nav in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.RecastNavMesh):
    vals = {}
    for k in ("agent_radius", "agent_height", "agent_max_slope", "agent_max_step_height", "cell_size", "cell_height",
              "runtime_generation", "tile_size_uu"):
        try:
            vals[k] = nav.get_editor_property(k)
        except Exception:
            vals[k] = "?"
    try:
        rp = nav.get_editor_property("nav_mesh_resolution_params")
        vals["res"] = [(r.get_editor_property("cell_size"), r.get_editor_property("cell_height"),
                        r.get_editor_property("agent_max_step_height")) for r in rp]
    except Exception as e:
        vals["res"] = "? %s" % e
    print("NAV", nav.get_name(), vals)
land = hp.landscape()
try:
    print("GRID", unreal.RTSShortsLandscapeLibrary.get_landscape_grid_info(land))
except Exception as e:
    print("GRID ?", e)
print("LANDTF", land.get_actor_transform())
for a in hp.all_actors():
    lab = a.get_actor_label()
    if lab.startswith("BERW_") or lab == hp.WATER_SOURCE_LABEL:
        o, e = a.get_actor_bounds(False)
        print("WATER", lab, a.get_class().get_name(), "centre", o, "ext", e)
    if isinstance(a, unreal.EnemyStrongpoint):
        print("STRONGPOINT", lab, a.get_actor_location())
m = hp.wall_mesh()
b = m.get_bounding_box()
print("WALLMESH", m.get_path_name(), b.min, b.max)


def measure_bp(path, extra=""):
    asset = unreal.load_asset(path)
    a = hp.eas().spawn_actor_from_object(asset, unreal.Vector(0, 0, -20000), unreal.Rotator(0, 0, 0))
    if a is None:
        print("MEASURE FAIL", path)
        return
    o, e = a.get_actor_bounds(False)
    oc, ec = a.get_actor_bounds(True)
    comps = []
    for c in a.get_components_by_class(unreal.PrimitiveComponent):
        try:
            co, ce, _ = unreal.SystemLibrary.get_component_bounds(c)
            comps.append((c.get_name(), c.get_class().get_name(), [round(co.x), round(co.y), round(co.z + 20000)],
                          [round(ce.x), round(ce.y), round(ce.z)], str(c.get_collision_profile_name()),
                          c.get_editor_property("can_ever_affect_navigation")))
        except Exception as ex:
            comps.append((c.get_name(), "?", str(ex)))
    print("BP", path.rsplit("/", 1)[1], extra, "all", [round(v) for v in (o.x, o.y, o.z + 20000)],
          [round(v) for v in (e.x, e.y, e.z)], "coll", [round(v) for v in (oc.x, oc.y, oc.z + 20000)],
          [round(v) for v in (ec.x, ec.y, ec.z)])
    for c in comps[:14]:
        print("   ", c)
    hp.eas().destroy_actor(a)


measure_bp(hp.CRANE_BP)
measure_bp(hp.TANK_BLOCKER)
measure_bp(hp.ROAD_SPLINE)
RK = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_"
for k in ("B1_Facade1St_A", "B1_Facade1St_B", "B2_Facade2St_A", "B4_Firewall", "B5_CornerL", "B6_Stub_A", "B7_WallCore",
          "B8_DebrisBed", "E5_Shell1St_A", "E5_Shell1St_B", "E3_CoreRow", "E2_Courtyard"):
    measure_bp(RK + k)
for path in (hp.SILO, hp.CONTAINER, hp.CONTAINER2, hp.PILAR, hp.WAGON_GOODS, hp.WAGON_FUEL, hp.BOAT % 1, hp.BOAT % 3,
             hp.RAIL_MESH):
    mm = unreal.load_asset(path)
    if mm is None:
        print("MISSING", path)
        continue
    bb = mm.get_bounding_box()
    print("MESH", path.rsplit("/", 1)[1], "min", [round(v) for v in (bb.min.x, bb.min.y, bb.min.z)], "max",
          [round(v) for v in (bb.max.x, bb.max.y, bb.max.z)])
# survey of everything in the wider site (X 3500..14500, Y -50500..-39000) that is not in the dump box
for a in hp.all_actors():
    try:
        p = a.get_actor_location()
    except Exception:
        continue
    cls = a.get_class().get_name()
    lab = a.get_actor_label()
    if 3500 <= p.x <= 7500 and -50500 <= p.y <= -41000:
        print("WEST", lab, cls, round(p.x), round(p.y), round(p.z), str(a.get_folder_path()))
    if ("Volume" in cls or "NavLink" in cls or "Blocker" in cls or "Modifier" in cls or lab.startswith("NAVFIX_")) \
            and 3500 <= p.x <= 15000 and -51000 <= p.y <= -38000:
        o, e = a.get_actor_bounds(False)
        print("VOL", lab, cls, round(p.x), round(p.y), round(p.z), "ext", round(e.x), round(e.y), round(e.z))
    for comp in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
        n = 0
        for i in range(comp.get_instance_count()):
            t = comp.get_instance_transform(i, True).translation
            if 3500 <= t.x <= 7500 and -50500 <= t.y <= -41000:
                n += 1
        if n:
            sm = comp.get_editor_property("static_mesh")
            print("WESTINST", lab, cls, comp.get_name(), sm.get_name() if sm else None, n)
for xy in [(8500, -44750), (9237, -45070), (9300, -45000), (10500, -45000), (12000, -45070), (12100, -45070),
           (12300, -44000), (12600, -45000), (13000, -45000), (13300, -45000), (14300, -45000), (8500, -42900),
           (8500, -47250), (6750, -46000), (5300, -47000), (5800, -43800), (12300, -41250), (8000, -46050)]:
    print("GZ", xy, round(hp.gz(*xy), 1))
print("probe done")
