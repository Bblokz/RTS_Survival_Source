"""Survey part 2 (2026-11-27): heights east of the town band (to the depot ridge) and every component whose bounds
reach into the town footprint (instanced foliage, HISMs and decals are rooted elsewhere, so actor locations miss them).
"""
import json

exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/IntroMission/rear/rear_lib.py", encoding="utf-8").read())
TERRAIN = "D:/UE5Projects/RTS_Survival/Saved/IntroTown/terrain/"
EAST_RECT = (546, 75, 640, 240)   # x 3000..12400
export_region("town_east", EAST_RECT)
load_heights("town_east", EAST_RECT)
rows = []
for y in range(-25000, -13999, 500):
    rows.append([round(ground_z(x, y)) for x in range(3000, 12401, 500)])
print("east heights x 3000..12400 step 500, y -25000.. step 500")
for k, row in enumerate(rows):
    print(-25000 + k * 500, row)

FOOT = (-26500.0, 7000.0, -25300.0, -18000.0)
hits = {}
for actor in all_actors():
    for comp in actor.get_components_by_class(unreal.PrimitiveComponent):
        origin, extent, _ = unreal.SystemLibrary.get_component_bounds(comp)
        if extent.x > 40000 or extent.y > 40000:
            continue
        if origin.x + extent.x < FOOT[0] or origin.x - extent.x > FOOT[1]:
            continue
        if origin.y + extent.y < FOOT[2] or origin.y - extent.y > FOOT[3]:
            continue
        key = "%s | %s | %s" % (actor.get_actor_label(), actor.get_class().get_name(), comp.get_class().get_name())
        count = comp.get_instance_count() if isinstance(comp, unreal.InstancedStaticMeshComponent) else 1
        hits[key] = hits.get(key, 0) + count
for key in sorted(hits):
    print(hits[key], key)
