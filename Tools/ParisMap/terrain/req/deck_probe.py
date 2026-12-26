# measures the three crossings: surface height, steps, navmesh per class. Saves nothing.
import math
_navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
for a in pc.all_actors():
    if a.get_actor_label() in ("PAR_SEINE_BirHakeim", "PAR_SEINE_Concorde", "PAR_TOWER_Wreck"):
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            m = c.static_mesh
            if m:
                b = m.get_bounds()
                g = m.get_editor_property("body_setup").get_editor_property("agg_geom")
                print(a.get_actor_label(), m.get_name(), c.get_collision_profile_name(), "nav", c.get_editor_property("can_ever_affect_navigation"), "convex", len(g.get_editor_property("convex_elems")),
                      "z", round(b.origin.z - b.box_extent.z), round(b.origin.z + b.box_extent.z))
def _probe():
    for label, at, yaw in (("BirHakeim", (-3850, -20000), 7), ("Concorde", (-140, 25000), 5), ("Wreck", (600, -4400), 7)):
        r = math.radians(yaw)
        for d in (-6000, -5000, -4600, -4200, -3800, -3400, -2000, 0, 2000, 3400, 3800, 4200, 4600, 5000, 6000):
            x, y = at[0] + d * math.cos(r), at[1] + d * math.sin(r)
            h = unreal.SystemLibrary.line_trace_single(pc.world(), unreal.Vector(x, y, 350), unreal.Vector(x, y, -900), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
            t = h.to_tuple() if h else None
            z = t[4].z if t else 0.0
            who = [o.get_actor_label() for o in t if isinstance(o, unreal.Actor)][:1] if t else "-"
            row = []
            for n, nav in sorted(_navs.items()):
                q = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(x, y, z), nav, None, unreal.Vector(60, 60, 120))
                row.append("%s:%s" % (n[:2], "-" if q is None else round(q.z)))
            print("  %-9s %6d top %5d %-28s %s" % (label, d, z, who, " ".join(row)))
