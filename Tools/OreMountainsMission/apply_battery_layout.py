"""Apply the ORE_Battery site plan (Saved/OreMountains/battery_plan.json, written by
MapDesigner/OreMountains/generators/gen_battery.py) to the open Ger_2ndOreMountains level.

Runs inside the editor (UECP execute_python: read this file and exec it). One undo transaction. Moves the existing
battery actors (labels, instance settings and attached pit turrets kept), carries each actor's ground-seat decal
along, spawns the new props, deletes what the plan drops, re-points the guard's strongpoint posts and the convoy 3
branch end. Does NOT save: look at it first, then save the level package.
"""
import json
import math

import unreal

PLAN_PATH = "D:/UE5Projects/RTS_Survival/Saved/OreMountains/battery_plan.json"
PROP_FOLDER = "OreMountains/Props/Battery"
SEAT_PREFIX = "ORE_Life_SiteSeat_"
# Ground-seat decal of each battery actor (ore life pass), matched by hand from the pre-redesign layout.
SEATS = {"ORE_Site_Battery_Pit_B4_A": "063", "ORE_Site_Battery_Pit_B4_B": "064",
         "ORE_Site_Battery_Pit_Mortar_A": "047", "ORE_Site_Battery_Pit_Mortar_B": "048",
         "ORE_Site_Battery_Pit_DShK_A": "049", "ORE_Site_Battery_Pit_DShK_B": "050",
         "ORE_Site_Battery_Pit_Ampulomet": "051", "ORE_Prop_Battery_Supply": "007", "ORE_Prop_Battery_CamoNet": "008"}
GUARD = "ORE_Site_Battery_Guard"
CONVOY = "ORE_Convoy3"


def ground_z(world, x, y):
    """Landscape height; actors in the way (blocking hits end a multi trace) are skipped one by one."""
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


def run(dry_run=False):
    plan = json.loads(open(PLAN_PATH, encoding="utf-8").read())
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    by_label = {a.get_actor_label(): a for a in actors.get_all_level_actors()}
    log = []

    def seat_of(actor):
        key = SEATS.get(actor.get_actor_label())
        return by_label.get(SEAT_PREFIX + key) if key else None

    with unreal.ScopedEditorTransaction("ORE battery redesign"):
        # deletes first, so a moved actor's seat decal is never taken for the deleted one's
        for label in plan["delete"]:
            a = by_label.get(label)
            if a is None:
                continue
            seat = seat_of(a)
            seat_label = seat.get_actor_label() if seat else ""
            if not dry_run:
                if seat is not None:
                    seat.destroy_actor()
                a.destroy_actor()
            log.append("delete %s%s" % (label, " + seat " + seat_label if seat else ""))

        for item in plan["items"]:
            gz = ground_z(world, item["x"], item["y"])
            if gz is None:
                log.append("NO GROUND under " + item["label"])
                continue
            loc = unreal.Vector(item["x"], item["y"], gz + item["z_lift"])
            rot = unreal.Rotator(0.0, 0.0, item["yaw"])   # (roll, pitch, yaw)
            if item["source"] != "new":
                a = by_label.get(item["source"])
                if a is None:
                    log.append("MISSING " + item["source"])
                    continue
                old = a.get_actor_location()
                old_yaw = a.get_actor_rotation().yaw
                old_gz = ground_z(world, old.x, old.y) or old.z
                seat = seat_of(a)
                if not dry_run:
                    a.modify()
                    a.set_actor_location_and_rotation(loc, rot, False, True)
                    if item["label"] != item["source"]:
                        a.set_actor_label(item["label"])
                log.append("move %s -> %s (%.0f, %.0f, %.0f) yaw %.1f" % (item["source"], item["label"], loc.x,
                                                                           loc.y, loc.z, item["yaw"]))
                if seat is not None:
                    sp = seat.get_actor_location()
                    dyaw = item["yaw"] - old_yaw
                    t = math.radians(dyaw)
                    ox, oy = sp.x - old.x, sp.y - old.y
                    nx = loc.x + ox * math.cos(t) - oy * math.sin(t)
                    ny = loc.y + ox * math.sin(t) + oy * math.cos(t)
                    sgz = ground_z(world, nx, ny) or gz
                    sr = seat.get_actor_rotation()
                    if not dry_run:
                        seat.modify()
                        seat.set_actor_location_and_rotation(
                            unreal.Vector(nx, ny, sgz + (sp.z - old_gz)),
                            unreal.Rotator(sr.roll, sr.pitch, sr.yaw + dyaw), False, True)
                    log.append("   seat %s follows" % seat.get_actor_label())
            else:
                if item["label"] in by_label:
                    a = by_label[item["label"]]
                    if not dry_run:
                        a.modify()
                        a.set_actor_location_and_rotation(loc, rot, False, True)
                    log.append("re-place %s" % item["label"])
                    continue
                cls = unreal.load_class(None, item["class"])
                if cls is None:
                    log.append("NO CLASS " + item["class"])
                    continue
                if not dry_run:
                    a = actors.spawn_actor_from_class(cls, loc, rot)
                    a.set_actor_label(item["label"])
                    a.set_folder_path(PROP_FOLDER)
                log.append("spawn %s (%.0f, %.0f)" % (item["label"], loc.x, loc.y))
        guard = by_label[GUARD]
        g = guard.get_actor_location()
        posts = list(guard.get_editor_property("posts"))
        wanted = {p["id"]: p for p in plan["posts"]}
        for post in posts:
            pid = str(post.get_editor_property("post_id"))
            if pid not in wanted:
                log.append("post %s not in plan, left alone" % pid)
                continue
            w = wanted[pid]
            tr = post.get_editor_property("post")
            pgz = ground_z(world, w["x"], w["y"]) or g.z
            tr = unreal.Transform(unreal.Vector(w["x"] - g.x, w["y"] - g.y, pgz - g.z),
                                  unreal.Rotator(0.0, 0.0, w["yaw"]), tr.scale3d)
            post.set_editor_property("post", tr)
            log.append("post %s -> (%.0f, %.0f)" % (pid, w["x"], w["y"]))
        if not dry_run:
            guard.modify()
            guard.set_editor_property("posts", posts)

        convoy = by_label[CONVOY]
        c = convoy.get_actor_location()
        pts = list(convoy.get_editor_property("branch_points"))
        bx, by = plan["branch_end"]
        old_end = pts[-1]
        pts[-1] = unreal.Vector(bx - c.x, by - c.y, old_end.z)
        if not dry_run:
            convoy.modify()
            convoy.set_editor_property("branch_points", pts)
        log.append("convoy3 branch end (%.0f, %.0f) -> (%.0f, %.0f)" % (old_end.x + c.x, old_end.y + c.y, bx, by))
    print("\n".join(log))


run(dry_run=globals().get("DRY_RUN", False))
