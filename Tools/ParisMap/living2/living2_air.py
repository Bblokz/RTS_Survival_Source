"""Does anything of the two living sets hang in the air, stick in the ground or belong to a house that is gone? Measured on the open map with rays and
triangles, from the actors themselves and not from any list. check(world) -> list of faults (empty = good). Used before each save and after the fresh load."""
import json, math
import unreal, living2_place as L
P = L.P

# Seen in the pictures of round 6b (Saved/Paris/living2/shots/two_doubts.jpg) and found good, round 7 changed nothing there (same measured values). Only at these places and only up to these values
EXCEPTIONS = {"PAR_LIV2_WallBanner_03": dict(at=(-16200, 18850, 1792), hits=3, why="the beam crosses the stepped top edge of the party wall: wall behind 3 of 5 points, the cloth lies on the wall"),
              "PAR_LIV2_BigTarp_03": dict(at=(-5300, -19640, 124), gap=120, why="it hangs over the railing of the bridge, the deck is 113 cm lower")}
FREE = ("Flock", "Doves", "TowerIron", "NaveWind", "BridgeWind", "MetroEmpty")          # birds and pure sounds
TOWER = ("TowerGirder", "TowerCables", "LiftCage")


def tower_points():
    out = []
    for _a, tris in P.world_triangles("ParisTower_"):
        for t in tris:
            for u, v in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
                if max(u[2], v[2]) < 700.0: continue
                n = max(1, int(math.dist(u, v) / 60.0)); out += [tuple(u[k] + (v[k] - u[k]) * i / n for k in range(3)) for i in range(n)]
    return out


def under(x, y, z):
    h = P.ray((x, y, z + 120.0), (x, y, z - 1500.0)); return (z - h[0].z, h[2]) if h else (1500.0, None)


def check(world, save_to=None):
    P.W, P.PLACED[:] = world, []
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors(); hosts, faults, rows, allowed, iron, sludge = {}, [], [], [], None, None
    for a in actors:
        for t in a.get_editor_property("tags"):
            if str(t).startswith("SpotHost_PARLIV"): hosts[str(t)[9:]] = a
    for a in actors:
        n = a.get_actor_label()
        if not n.startswith(("PAR_LIVING_", "PAR_LIV2_")): continue
        kind = n[11 if n.startswith("PAR_LIVING_") else 9:].rsplit("_", 1)[0]
        if kind.startswith(FREE): continue
        p, q, size = a.get_actor_location(), math.radians(a.get_actor_rotation().yaw), a.get_actor_scale3d().x; nx, ny = math.cos(q), math.sin(q); why, gap = [], None
        special = EXCEPTIONS.get(n); special = special if special and math.dist(special["at"], (p.x, p.y, p.z)) < 10.0 else None
        keys = [str(t)[7:] for t in a.get_editor_property("tags") if str(t).startswith("SpotOf_PARLIV")]; host = hosts.get(keys[0]) if keys else None
        if keys and host is None: why.append("its house is gone")
        if keys and host is not None and not P.can_fall(host): why.append("tied to %s, which cannot fall" % host.get_actor_label())
        if not keys and kind in L.WALL:                                     # no tags: what is it fixed to?
            found = [h[1] for h in L.behind(kind, p.x, p.y, p.z, a.get_actor_rotation().yaw, size)[0]]; host = max(set(found), key=found.count) if found else None
            if host is None:
                iron = iron or tower_points(); near = min([math.dist(t, (p.x, p.y, p.z)) for t in iron] or [9999.0])
                if near <= 130.0: host = next(x for x in actors if x.get_actor_label().startswith("PAR_TOWER_Stump"))
            if host is not None and P.can_fall(host): why.append("%s can fall, but the piece is not tied to it" % host.get_actor_label())
        on_tower = kind in TOWER or (host is not None and host.get_actor_label().startswith("PAR_TOWER_Stump"))
        if on_tower:
            iron = iron or tower_points(); gap = min([math.dist(t, (p.x, p.y, p.z)) for t in iron] or [9999.0])
            if gap > 130.0: why.append("no iron within %d cm" % gap)
        elif kind in L.WALL:
            across, _dz, need = L.WALL[kind]; hits, miss = L.behind(kind, p.x, p.y, p.z, a.get_actor_rotation().yaw, size)
            gap = [h[0] for h in hits]
            if special and len(hits) >= special.get("hits", 99): need = len(hits); allowed.append((n, special["why"]))
            if len(hits) < need: why.append("wall behind %d of %d points, the others (side, [cm from the piece, what]): %s" % (len(hits), len(across), miss))
            if hits and host is not None and not any(h[1] == host for h in hits): why.append("the wall behind it is %s, not %s" % (hits[0][1].get_actor_label(), host.get_actor_label()))
            if host is None and not keys: why.append("is fixed to nothing")
            if host is not None and not host.get_actor_label().startswith(L.HOUSE): why.append("hangs on %s, not on a house" % host.get_actor_label())
        elif kind == "SludgeBubbles":                                       # the sludge has no collision: its own triangles
            sludge = P.world_triangles("_Sludge_") if sludge is None else sludge; tops = [z for _a, tris in sludge for z in P.heights_at(tris, p.x, p.y)]
            gap = min([p.z - z for z in tops] or [999.0], key=abs)
            if abs(gap) > 15.0: why.append("%d cm from the sludge" % gap)
        else:
            gap, thing = min((under(p.x - nx * back, p.y - ny * back, p.z) for back in ((60.0, 100.0, 150.0) if kind == "BigTarp" else (0.0,))), key=lambda g: abs(g[0]))      # a broken edge has notches
            most = 40.0 if kind == "BigTarp" else 15.0
            if special and most < gap <= special.get("gap", 0): most = gap; allowed.append((n, special["why"]))
            if gap > most: why.append("%d cm over what is under it" % gap)
            if gap < -115.0: why.append("deep in the ground or under something")
            if host is not None and kind == "StorkNest" and thing != host: why.append("does not stand on its house")
        if host is not None and host.get_actor_label().startswith("CITY_") and a.get_attach_parent_actor() != host: why.append("not tied to its house")
        rows.append(dict(label=n, at=[round(p.x), round(p.y), round(p.z)], yaw=round(a.get_actor_rotation().yaw, 1), host=host.get_actor_label() if host else None, gap=gap if isinstance(gap, list) or gap is None else round(gap), faults=why))
        if why: faults.append((n, why))
    if save_to: json.dump(rows, open(save_to, "w"), indent=0)
    print("AIR checked", len(rows), "pieces, faults", len(faults))
    for e in allowed: print("  AIR ALLOWED", e[0], e[1])
    for f in faults: print("  AIR FAULT", f[0], "; ".join(f[1]))
    return faults
