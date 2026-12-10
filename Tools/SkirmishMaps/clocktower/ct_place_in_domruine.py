"""Place BP_DOM_ClockTower in SK_Domruine (throwaway editor, dom_editor_server.py / dom_cmd.py). Does not save.

    python dom_cmd.py clocktower/ct_place_in_domruine.py

Same result as the dress file (dom_terrain_gen.Gen.clocktower): the instances inside the tower's walls leave their
instanced components, the tower goes in as DOM_Dress_ClockTower. Additive: nothing else in the map is touched, so hand
edits stay. Run again: it finds the tower and the instances already gone and changes nothing.
Then save with `_defer = W.rebuild_nav_and_save()` from wismut_map_build.
"""
import sys

import unreal as u

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
import dom_map_build as D  # noqa: E402

LABEL = "DOM_Dress_ClockTower"
FOLDER = "Domruine/Church/ClockTower"
X0, X1, Y0, Y1 = (-480.0, 480.0, 29500.0, 30470.0)      # dom_terrain_gen.CLOCKTOWER_KEEP_OUT (numpy: not importable here)
KEEP = ("FloorSlab", "Dom_Bank_")


def level_actors():
    return u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors()


def remove_instances():
    removed = []
    for actor in level_actors():
        if not actor.get_actor_label().startswith("DOM_Inst_"):
            continue
        for comp in actor.get_components_by_class(u.InstancedStaticMeshComponent):
            mesh = comp.get_editor_property("static_mesh")
            if mesh is None or any(k in mesh.get_name() for k in KEEP):
                continue
            hits = []
            for index in range(comp.get_instance_count()):
                loc = comp.get_instance_transform(index, True).translation
                if X0 <= loc.x <= X1 and Y0 <= loc.y <= Y1:
                    hits.append((index, loc))
            for index, loc in sorted(hits, key=lambda h: -h[0]):      # back to front: indices stay valid
                comp.remove_instance(index)
                removed.append("%s (%.0f, %.0f)" % (mesh.get_name(), loc.x, loc.y))
            if hits:
                actor.modify()
    return removed


def place_tower():
    for actor in level_actors():
        if actor.get_actor_label() == LABEL:
            return actor, False
    entry = [e for e in D.dress()["actors"] if e["label"] == "ClockTower"][0]
    actor = D.spawn_asset(entry["bp"], u.Vector(entry["x"], entry["y"], entry["z"]), u.Rotator(0.0, 0.0, entry["yaw"]))
    actor.set_actor_label(LABEL)
    actor.set_folder_path(FOLDER)
    return actor, True


def landscape_z(x, y):
    """Landscape height by a downward multi-trace (mist sheets and walls in between are skipped)."""
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    hits = u.SystemLibrary.line_trace_multi(world, u.Vector(x, y, 6000.0), u.Vector(x, y, -3000.0),
                                            u.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], u.DrawDebugTrace.NONE, True)
    for hit in hits or []:
        t = hit.to_tuple()
        if isinstance(t[9], (u.Landscape, u.LandscapeStreamingProxy)):
            return t[4].z
    return None


def ground_under(actor):
    loc = actor.get_actor_location()
    return [None if z is None else round(z) for z in
            (landscape_z(loc.x + dx, loc.y + dy) for dx in (-450.0, 0.0, 450.0) for dy in (-450.0, 0.0, 450.0))]


def count_kit_near():
    """Instances left inside the keep-out (should be floor slabs and the bank only)."""
    left = []
    for actor in level_actors():
        if not actor.get_actor_label().startswith("DOM_Inst_"):
            continue
        for comp in actor.get_components_by_class(u.InstancedStaticMeshComponent):
            mesh = comp.get_editor_property("static_mesh")
            for index in range(comp.get_instance_count()):
                loc = comp.get_instance_transform(index, True).translation
                if X0 <= loc.x <= X1 and Y0 <= loc.y <= Y1:
                    left.append(mesh.get_name() if mesh else "?")
    return left


def overlapping_actors(tower):
    """Actors (not instanced kits, nav, volumes or the landscape) whose bounds reach into the tower's walls."""
    found = []
    for actor in level_actors():
        label = actor.get_actor_label()
        if actor == tower or label.startswith(("DOM_Inst_", "DOM_NavBlock_", "DOM_Backdrop")):
            continue
        if isinstance(actor, (u.Landscape, u.LandscapeStreamingProxy, u.Volume, u.WorldSettings)):
            continue
        origin, extent = actor.get_actor_bounds(True)
        if extent.x > 20000.0 or extent.y > 20000.0:
            continue
        if origin.x + extent.x < -500.0 or origin.x - extent.x > 500.0:
            continue
        if origin.y + extent.y < 29500.0 or origin.y - extent.y > 30500.0:
            continue
        found.append("%s (%.0f, %.0f) ext (%.0f, %.0f)" % (label, origin.x, origin.y, extent.x, extent.y))
    return found


removed = remove_instances()
tower, spawned = place_tower()
print("removed %d instances:" % len(removed), removed)
print("tower", tower.get_actor_label(), "spawned" if spawned else "already there", tower.get_actor_location())
print("instances left in the keep-out:", count_kit_near())
print("ground under the tower (3x3, cm):", ground_under(tower))
print("other actors reaching into the walls:", overlapping_actors(tower))
