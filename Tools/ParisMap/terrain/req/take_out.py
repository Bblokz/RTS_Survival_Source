# Takes the pieces of left_out.json out of the map as it is, without a rebuild.  The generator marks the same pieces "out" (leave_out), so a later build leaves them out too.
# _near(tag) lists what stands by them or hangs on them; _take_out() removes them, a ruin with its rubble skirt; a piece that is already gone is skipped.
# _move() moves the pieces that have a new place in the list, with everything attached to them; a piece that already stands there is skipped.
import json, math, os
import others_keep
OUT = json.load(open("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/left_out.json"))


def _pieces():
    by, found = pc.by_label(), []
    for label, x, y, _why, *new in OUT:
        if new: continue
        a = by.get(label)
        if a is None: continue
        q = a.get_actor_location()
        assert math.hypot(q.x - x, q.y - y) < 5.0, (label, "stands elsewhere", q)
        found.append(a)
    return found


def _near(tag):
    gone, out = _pieces(), []
    spots = [(g.get_actor_location(), g.get_actor_label(), 1500.0 if g.get_actor_label().startswith("CITY_H_") else 700.0) for g in gone]
    for a in pc.all_actors():
        n, up = a.get_actor_label(), a.get_attach_parent_actor()
        if a in gone or isinstance(a, (unreal.LandscapeProxy, unreal.RecastNavMesh)): continue
        p = a.get_actor_location(); d, w, reach = min((math.hypot(p.x - q.x, p.y - q.y), m, r) for q, m, r in spots)
        if up in gone or d < reach:
            out.append(dict(name=n, cls=a.get_class().get_name(), at=[round(p.x), round(p.y), round(p.z)], m=round(d / 100.0, 1), to=w, attached=up.get_actor_label() if up else "", mine=n.startswith(others_keep.MINE)))
    tags = {g.get_actor_label(): [str(t) for t in g.get_editor_property("tags")] for g in gone if len(g.get_editor_property("tags"))}
    hang = {g.get_actor_label(): [c.get_actor_label() for c in g.get_attached_actors()] for g in gone if g.get_attached_actors()}
    for r in sorted(out, key=lambda r: (r["mine"], r["m"])): print("NEAR", r)
    print("tags on the pieces:", tags, "| attached to them:", hang)
    json.dump(dict(near=out, tags=tags, hang=hang), open(pc.WORK + tag + "/near.json", "w"), indent=1)
    return tags, hang


def _take_out():
    gone, feet, was = _pieces(), 0, len(pc.all_actors())
    assert not any(g.get_attached_actors() or any(str(t).startswith("SpotHost") for t in g.get_editor_property("tags")) for g in gone), "something of another team hangs on a piece"
    names = [g.get_actor_label() for g in gone]
    for g in [g for g in gone if g.get_actor_label().startswith("CITY_H_")]:
        at, n = g.get_actor_location(), 0
        for a in pc.all_actors():
            if not a.get_actor_label().startswith("FOOT_"): continue
            for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
                for i in reversed(range(c.get_instance_count())):
                    t = c.get_instance_transform(i, True); t = t[1] if isinstance(t, tuple) else t
                    if math.hypot(t.translation.x - at.x, t.translation.y - at.y) < 50.0: assert c.remove_instance(i); n += 1
        assert n == 1, (g.get_actor_label(), "rubble skirts", n); feet += n
    done = sum(bool(unreal.get_editor_subsystem(unreal.EditorActorSubsystem).destroy_actor(g)) for g in gone)
    now = len(pc.all_actors())
    assert done == len(names) and now == was - done, (done, len(names), was, now)
    print("taken out: %d of %d on the list, %d rubble skirts, actors %d -> %d" % (done, sum(len(e) == 4 for e in OUT), feet, was, now))
    return names


def _move():
    by, done = pc.by_label(), []
    for label, x, y, _why, *new in OUT:
        if not new: continue
        a = by[label]; q, r = a.get_actor_location(), a.get_actor_rotation()
        if math.hypot(q.x - new[0], q.y - new[1]) < 5.0: continue
        assert math.hypot(q.x - x, q.y - y) < 5.0, (label, "stands elsewhere", q)
        rise = pc.ground_z(new[0], new[1]) - pc.ground_z(q.x, q.y)
        a.set_actor_location_and_rotation(unreal.Vector(new[0], new[1], q.z + rise), unreal.Rotator(roll=r.roll, pitch=r.pitch, yaw=r.yaw + new[2]), False, True)
        p = a.get_actor_location(); assert math.hypot(p.x - new[0], p.y - new[1]) < 1.0, (label, "did not move", p)
        done.append(label)
    print("moved: %d of %d on the list" % (len(done), sum(len(e) > 4 for e in OUT)), done)
    return done
