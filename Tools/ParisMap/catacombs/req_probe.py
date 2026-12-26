"""Request after req_open.py: what covers the entrances, and why station meshes do not show."""
import unreal

import paris_common as pc

for a in pc.all_actors():
    label = a.get_actor_label()
    if label.startswith("PAR_CATACOMBS_Station_Arc") or label.startswith("PAR_CATACOMBS_Entrance_Arc") or label == "PAR_CATACOMBS_Arc_Sandbags_01":
        print("##", label, a.get_actor_location(), a.get_actor_rotation().yaw, a.get_actor_scale3d())
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            o, e, _ = unreal.SystemLibrary.get_component_bounds(c)
            print("  ", c.get_name(), c.static_mesh and c.static_mesh.get_name(), "vis", c.is_visible(), "hid", c.get_editor_property("hidden_in_game"),
                  "at", [round(v) for v in (o.x, o.y, o.z)], "ext", [round(v) for v in (e.x, e.y, e.z)],
                  "maxdraw", c.get_editor_property("ld_max_draw_distance"), [m and m.get_name() for m in c.get_materials()])
for name, x, y in (("Tower", -9000, -10300), ("Arc", 16200, -2700), ("Inv", -16200, 1600)):
    print("== over", name)
    for a in pc.all_actors():
        for c in a.get_components_by_class(unreal.PrimitiveComponent):
            o, e, r = unreal.SystemLibrary.get_component_bounds(c)
            if abs(o.x - x) <= e.x + 50 and abs(o.y - y) <= e.y + 50 and e.x < 60000 and c.is_visible() and not isinstance(c, unreal.ShapeComponent):
                print("  ", a.get_actor_label(), type(c).__name__, c.get_name(), "z %.0f..%.0f" % (o.z - e.z, o.z + e.z), "ext %.0f %.0f" % (e.x, e.y))
    for r in (0, 200, 420, 600, 750, 900):
        hit = unreal.SystemLibrary.line_trace_single(pc.world(), unreal.Vector(x + r, y, 5000), unreal.Vector(x + r, y, -3000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
        t = hit.to_tuple() if hit else None
        print("   trace r", r, "file height", round(pc.ground_z(x + r, y)), "hit", t and (round(t[4].z), t[9] and t[9].get_actor_label()))
