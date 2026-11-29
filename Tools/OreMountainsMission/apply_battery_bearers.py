"""Place the ORE_Battery shell bearers (BP_EnemyAmmoBearerRoute) from Saved/OreMountains/battery_plan.json ("bearers",
written by MapDesigner/OreMountains/generators/gen_battery.py) and shrink the convoy 3 branch arrival radius so the
ammo trucks stop at the dump instead of at the top of the ramp.

Runs inside the editor (UECP execute_python: read this file and exec it). One undo transaction; re-running moves the
existing route actors instead of adding new ones. Does NOT save.
"""
import json

import unreal

PLAN_PATH = "D:/UE5Projects/RTS_Survival/Saved/OreMountains/battery_plan.json"
ROUTE_CLASS = "/Game/RTS_Survival/Blueprints/Environment/AmmoBearers/BP_EnemyAmmoBearerRoute.BP_EnemyAmmoBearerRoute_C"
FOLDER = "OreMountains/Props/Battery/Bearers"
BATTERY = "ORE_Battery"
CONVOY = "ORE_Convoy3"
BRANCH_ARRIVAL_RADIUS_CM = 500.0   # trucks stop at the head of the lane, by the dump (was 1500: top of the ramp)


def ground_z(world, x, y):
    ignore = []
    for _ in range(10):
        hits = unreal.SystemLibrary.line_trace_multi(world, unreal.Vector(x, y, 5000), unreal.Vector(x, y, -2000),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, ignore,
                                                     unreal.DrawDebugTrace.NONE, True)
        if not hits:
            return None
        for h in hits:
            t = h.to_tuple()
            if t[9] and "Landscape" in t[9].get_class().get_name():
                return t[4].z
        ignore.extend(h.to_tuple()[9] for h in hits if h.to_tuple()[9])
    return None


def run():
    plan = json.loads(open(PLAN_PATH, encoding="utf-8").read())
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    by_label = {a.get_actor_label(): a for a in actors.get_all_level_actors()}
    cls = unreal.load_class(None, ROUTE_CLASS)
    log = []
    with unreal.ScopedEditorTransaction("ORE battery shell bearers"):
        for b in plan["bearers"]:
            pts = b["points"]
            cx = sum(p[0] for p in pts) / len(pts)
            cy = sum(p[1] for p in pts) / len(pts)
            cz = ground_z(world, cx, cy) or 950.0
            loc = unreal.Vector(cx, cy, cz)
            a = by_label.get(b["label"])
            if a is None:
                a = actors.spawn_actor_from_class(cls, loc, unreal.Rotator(0, 0, 0))
                a.set_actor_label(b["label"])
                a.set_folder_path(FOLDER)
            else:
                a.modify()
                a.set_actor_location_and_rotation(loc, unreal.Rotator(0, 0, 0), False, True)
            local = []
            for x, y in pts:
                gz = ground_z(world, x, y) or cz
                local.append(unreal.Vector(x - cx, y - cy, gz - cz))
            a.set_editor_property("route_points", local)
            a.set_editor_property("bearer_count", b["count"])
            a.set_editor_property("battery", by_label.get(BATTERY))
            a.set_editor_property("deliver_to_pit", by_label.get(b["pit"]))
            log.append("%s: %d points, %d bearer(s), pit %s" % (b["label"], len(pts), b["count"],
                                                                "ok" if by_label.get(b["pit"]) else "MISSING"))
        convoy = by_label[CONVOY]
        branch = convoy.get_editor_property("branch")
        old = branch.get_editor_property("arrival_radius")
        branch.set_editor_property("arrival_radius", BRANCH_ARRIVAL_RADIUS_CM)
        convoy.modify()
        convoy.set_editor_property("branch", branch)
        log.append("convoy3 branch arrival radius %.0f -> %.0f" % (old, BRANCH_ARRIVAL_RADIUS_CM))
    print("\n".join(log))


run()
