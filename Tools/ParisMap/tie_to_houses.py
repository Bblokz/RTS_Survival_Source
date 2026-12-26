"""One way for all Paris packages to keep things on a house while it falls.
A CITY_ house that dies sinks for some seconds, but URTSHostBoundSpotSubsystem removes the pieces of its spot only 8 s after the death: until then they hang in the air.
tie(keys, labels) attaches every actor whose label starts with one of labels and that carries the tag SpotOf_<key...> to the CITY_ actor with SpotHost_<same key>.
The house is moved as an actor, so an attached piece sinks and tilts with it. World place, turn and size stay as they are; BACK_ walls and landmarks cannot fall and get nothing.
Safe to run again. Roots must be movable. Result: ({piece label: house label}, [faults])."""
import unreal


def tie(keys, labels):
    actors, hosts, done, faults = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors(), {}, {}, []
    keep = unreal.AttachmentRule.KEEP_WORLD
    for a in actors:
        for t in a.get_editor_property("tags"):
            if str(t).startswith("SpotHost_") and str(t)[9:].startswith(tuple(keys)): hosts[str(t)[9:]] = a
    for a in actors:
        n = a.get_actor_label()
        if not n.startswith(tuple(labels)): continue
        for t in a.get_editor_property("tags"):
            if not (str(t).startswith("SpotOf_") and str(t)[7:].startswith(tuple(keys))): continue
            h = hosts.get(str(t)[7:])
            if h is None: faults.append("%s: no house with the tag SpotHost_%s" % (n, str(t)[7:])); continue
            if not h.get_actor_label().startswith("CITY_"): continue
            before = a.get_actor_transform()
            if a.get_attach_parent_actor() != h: a.modify(); a.attach_to_actor(h, "", keep, keep, keep, False)
            if a.get_attach_parent_actor() != h: faults.append("%s: could not be attached to %s" % (n, h.get_actor_label()))
            if (a.get_actor_transform().translation - before.translation).length() > 1.0: faults.append("%s: moved while it was attached" % n)
            done[n] = h.get_actor_label()
    return done, faults
