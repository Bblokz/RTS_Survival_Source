# Navmesh of the infantry along each stair: height found every 60 cm from 7 m behind the wall to the strip, '-' = none.
import math
import seine_line as SL
nav = next(a for a in pc.all_actors() if a.get_actor_label() == "RecastNavMesh-Character")
f = unreal.EditorAssetLibrary.load_blueprint_class("/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_Characters")
for pid, s in SL.stairs().items():
    a = math.radians(s["yaw"]); row = []
    (fx, fy), (cx, cy) = s["link"]
    for k in range(-12, 55, 1):
        d = k * 60
        x, y = s["top"][0] + d * math.cos(a), s["top"][1] + d * math.sin(a)
        z = 0 if d < 80 else max(-470, -480 * (d - 80) / 840.0)
        r = unreal.NavigationSystemV1.project_point_to_navigation(pc.world(), unreal.Vector(x, y, z), nav, f, unreal.Vector(25, 25, 90))
        ok = r is not None and (r.length() > 1)
        h = unreal.SystemLibrary.line_trace_single(pc.world(), unreal.Vector(x, y, 300), unreal.Vector(x, y, -900), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
        t = h.to_tuple() if h else None
        row.append("%d:%s/%s" % (d, round(r.z) if ok else "-", ("%d %s" % (t[4].z, (t[9].get_actor_label() if t[9] else "?")[:22])) if t and k % 6 == 0 else ""))
    print(pid, " ".join(row))
hits = [a for a in pc.all_actors() if a.get_actor_label().startswith("PNAV_")]
for pid, s in SL.stairs().items():
    a = math.radians(s["yaw"])
    for d in (-100, 100, 400, 800, 1100):
        x, y = s["top"][0] + d * math.cos(a), s["top"][1] + d * math.sin(a)
        z = 0 if d < 80 else max(-470, -480 * (d - 80) / 840.0)
        inside = []
        for h in hits:
            for c in h.get_components_by_class(unreal.BoxComponent):
                l = c.get_world_transform().inverse_transform_location(unreal.Vector(x, y, z)); e = c.get_unscaled_box_extent()
                if abs(l.x) <= e.x and abs(l.y) <= e.y and abs(l.z) <= e.z:
                    inside.append(h.get_actor_label())
        print(pid, d, inside)
