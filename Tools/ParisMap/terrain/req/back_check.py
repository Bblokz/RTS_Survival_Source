# After load.py or a build: do the house backs (BACK_) answer like the normal ruins of the same model?  All channels, then weapon lines from two sides.  Writes <tag>/back_check.txt
import os, unreal, paris_dress_place as pd
def _kind(n):
    """The trace type of game channel n, by order: sight, camera, then the project's own trace channels (Landscape 2, Enemy 5, Player 7)."""
    return getattr(unreal.TraceTypeQuery, {2: "ECC_LANDSCAPE", 5: "ECC_ENEMY", 7: "ECC_PLAYER"}[n])
def _check(tag):
    lines, S = [], unreal.SystemLibrary
    backs, ruins = {}, {}
    for a in pc.all_actors():
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            if c.static_mesh is None: continue
            if a.get_actor_label().startswith("BACK_"): backs.setdefault(c.static_mesh.get_name(), []).append(c)
            elif not isinstance(c, unreal.InstancedStaticMeshComponent) and "ParisHaus" in c.static_mesh.get_name(): ruins.setdefault(c.static_mesh.get_name(), []).append(c)
    face = lambda c: (str(c.get_collision_enabled()), str(c.get_collision_object_type()), str(c.get_collision_profile_name())) + tuple(str(c.get_collision_response_to_channel(ch)).split(".")[-1].split(":")[0] for ch in pd.CHANNELS)
    lines.append("channels read: %d" % len(pd.CHANNELS))
    made = []
    for mesh, comps in sorted(backs.items()):
        if mesh not in ruins:                                    # no ruin of this model on the map: one from the kit, gone again below
            made.append(pc.spawn(unreal.EditorAssetLibrary.load_blueprint_class(pd.HAUS + "Blueprints/BP_" + mesh.replace("SM_", "", 1)), 0.0, 0.0, 30000.0, 0.0, "TEST_ruin"))
            ruins[mesh] = [made[-1].get_component_by_class(unreal.StaticMeshComponent)]
        want = face(ruins[mesh][0])
        for c in comps:
            have = face(c)
            diff = [(n, w, h) for n, w, h in zip(["enabled", "object type", "profile"] + [str(x) for x in pd.CHANNELS], want, have) if w != h]
            lines.append("%-34s %s: %s" % (c.get_owner().get_actor_label(), mesh, "same as the ruin %s in all %d values" % (ruins[mesh][0].get_owner().get_actor_label(), len(want)) if not diff else "DIFFERENT %s" % diff[:6]))
        lines.append("     answers: %s, %s, blocks %s" % (want[0], want[1], [str(x).split(".")[-1].split(":")[0] for x, w in zip(pd.CHANNELS, want[3:]) if "BLOCK" in w]))
    kinds = (("player's weapons", _kind(5)), ("enemy's weapons", _kind(7)), ("sight", unreal.TraceTypeQuery.TRACE_TYPE_QUERY1))
    def shots(comp, tr, mesh, owner):
        """Same places on the wall for every copy: 2 sides x 3 heights x 5 places, from 1 m before the wall to 1 m behind."""
        b, out = mesh.get_bounding_box(), []
        thin_y = (b.max.y - b.min.y) < (b.max.x - b.min.x)
        for _, kind in kinds:
            row = ""
            for side in (0, 1):
                for h in (0.12, 0.3, 0.5):
                    for k in (0.1, 0.3, 0.5, 0.7, 0.9):
                        z = b.min.z + (b.max.z - b.min.z) * h
                        if thin_y: p, q = (b.min.x + (b.max.x - b.min.x) * k, b.min.y - 100, z), (b.min.x + (b.max.x - b.min.x) * k, b.max.y + 100, z)
                        else: p, q = (b.min.x - 100, b.min.y + (b.max.y - b.min.y) * k, z), (b.max.x + 100, b.min.y + (b.max.y - b.min.y) * k, z)
                        if side: p, q = q, p
                        hit = S.line_trace_single(pc.world(), tr.transform_location(unreal.Vector(*p)), tr.transform_location(unreal.Vector(*q)), kind, False, [], unreal.DrawDebugTrace.NONE, True)
                        who = hit.to_tuple()[9] if hit is not None else None
                        row += "." if who is None else "X" if who == owner else "o"
            out.append(row)
        return out
    done = 0
    for mesh, comps in sorted(backs.items()):
        real = [c for c in ruins[mesh] if c.get_owner() not in made]
        n = 0
        for c in comps:
            for i in range(0, c.get_instance_count(), max(1, c.get_instance_count() // 2)):
                tr = c.get_instance_transform(i, True); tr = tr[1] if isinstance(tr, tuple) else tr
                lines.append("%-30s back  %s" % (c.get_owner().get_actor_label() + "#%d" % i, shots(c, tr, c.static_mesh, c.get_owner()))); n += 1
                if n >= 3: break
            if n >= 3: break
        for c in (real or ruins[mesh])[:3]:
            lines.append("%-30s ruin  %s" % (c.get_owner().get_actor_label(), shots(c, c.get_world_transform(), c.static_mesh, c.get_owner())))
    for a in made: pc.actors_sub().destroy_actor(a)
    lines.insert(0, "X = the wall stops the line, . = goes through, o = another object is hit; order: player's weapons, enemy's weapons, sight")
    text = "\n".join(lines); print(text); open(pc.WORK + tag + "/back_check_" + os.environ.get("PARIS_SCAN", "turn_scan") + ".txt", "w").write(text)
_check(os.environ["PARIS_TAG"])
