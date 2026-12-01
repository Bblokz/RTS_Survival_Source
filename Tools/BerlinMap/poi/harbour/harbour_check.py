"""Nav check of the Ger_Berlin harbour basin (pick B) with the 4 RTS nav filters, editor world (nav built).

    import sys, importlib; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/harbour")
    import harbour_check as hc; importlib.reload(hc); hc.check()

Prints PASS/FAIL lines; returns (n_pass, n_fail). What the concept promises:
  infantry: quay and mole (the mole only over the fallen-crane walkway)
  light / medium / heavy: the quay only (the mole is an island: blown root + open mouth)
Positive controls first (nav not building, nav on the mole and on the quay for every class), so "blocked" never passes
because nav is simply missing. Tank blockers are modifiers (PIE only on this map): the check does not rely on them.
"""
import math

import unreal

import harbour_place as hp

AGENTS = [("Character", "Characters"), ("LightTank", "LightTanks"), ("MediumTank", "MediumTanks"),
          ("HeavyTank", "HeavyTanks")]
FILTER = "/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_%s.RTS_NavFilter_%s_C"
NS = unreal.NavigationSystemV1

QUAY_WALK = (8650.0, -44750.0 + hp.WALK_OFFSET_Y)     # quay just behind the walkway foot
QUAY_OPEN = (8000.0, -46050.0)                        # open quay between the fallen and the west crane
QUAY_HEAD = (12300.0, -41250.0)                       # head quay north of the blown root
MOLE = [(12300.0, -43400.0), (12350.0, -45800.0)]
LANE = [(11800.0, -33000.0), (11000.0, -40500.0), (2000.0, -46000.0)]
PATROL_FLANK = [(13000.0, -12500.0), (12800.0, -26000.0), (11800.0, -33000.0)]
CREW = next((x, y) for pid, x, y, *_ in hp.POSTS if pid == "SalvageSquad")      # the squad post (moved 12:20)
TRUCK = next((x, y) for pid, x, y, *_ in hp.POSTS if pid == "SalvageTruck")


class Ctx:
    def __init__(self):
        self.w = hp.world()
        self.navs = {}
        for nav in unreal.GameplayStatics.get_all_actors_of_class(self.w, unreal.RecastNavMesh):
            key = next((a for a, _ in AGENTS[1:] if a in nav.get_name()), "Character")
            self.navs.setdefault(key, nav)
        self.filters = {a: unreal.load_class(None, FILTER % (f, f)) for a, f in AGENTS}
        self.npass = self.nfail = 0

    def out(self, ok, text):
        print("%s %s" % ("PASS" if ok else "FAIL", text))
        if ok:
            self.npass += 1
        else:
            self.nfail += 1
        return ok

    def pt(self, xy, up=60.0):
        return unreal.Vector(xy[0], xy[1], hp.gz(xy[0], xy[1]) + up)

    def project(self, agent, xy, ext=150.0, z=None):
        p = self.pt(xy) if z is None else unreal.Vector(xy[0], xy[1], z)
        q = NS.project_point_to_navigation(self.w, p, self.navs[agent], self.filters[agent],
                                           unreal.Vector(ext, ext, 300.0))
        if q is None or (q.x == 0 and q.y == 0 and q.z == 0):
            return None
        return q

    def path(self, agent, a, b, a_z=None, b_z=None):
        """(reached, length m, points). reached = full path that ends within 2 m of the goal."""
        pa = self.project(agent, a, z=a_z) or self.pt(a)
        pb = self.project(agent, b, z=b_z) or self.pt(b)
        p = NS.find_path_to_location_synchronously(self.w, pa, pb, self.navs[agent], self.filters[agent])
        pts = list(p.path_points) if p else []
        if len(pts) < 2:
            return False, 0.0, pts
        end = pts[-1]
        ok = (not p.is_partial()) and math.hypot(end.x - b[0], end.y - b[1]) < 200.0 and \
            self.project(agent, b, z=b_z) is not None
        ln = sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1)) / 100.0
        return ok, ln, pts


def _on_walk(pts):
    """Does the path cross the basin on the walkway corridor (not over the bed)?"""
    fx, fy = hp.fallen_origin()
    y = fy + hp.WALK_OFFSET_Y
    over = [p for p in pts if hp.X_QUAY + 50.0 < p.x < hp.X_MOLE_S - 50.0]
    if not over:
        # straight segments: sample them
        for a, b in zip(pts, pts[1:]):
            for k in range(1, 20):
                t = k / 20.0
                x = a.x + (b.x - a.x) * t
                if hp.X_QUAY + 50.0 < x < hp.X_MOLE_S - 50.0:
                    over.append(unreal.Vector(x, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t))
    return bool(over) and all(abs(p.y - y) < 150.0 and p.z > -100.0 for p in over)


def check_build(c):
    """Placement lines: the footprint is clear, the real assets are in use, the garrison stands off the lane."""
    acts, decals, insts, bp_inst = hp.footprint_leftovers()
    c.out(not acts, "footprint: no dress / ruin actor left inside (except HBR_) %s" % [e["label"] for e in acts][:8])
    c.out(not decals, "footprint: no decal left inside %s" % [e["label"] for e in decals][:8])
    c.out(not insts, "footprint: no ISM/HISM instance left inside (%d: %s)" % (
        len(insts), sorted({e["owner"] for e in insts})[:8]))
    c.out(not bp_inst, "footprint: no Blueprint-component instance left inside %s" % [o[0] for o in bp_inst][:6])
    by = {a.get_actor_label(): a for a in hp.all_actors() if a.get_actor_label().startswith(hp.PFX)}

    def mesh_of(label):
        a = by.get(label)
        if a is None:
            return None
        m = a.static_mesh_component.static_mesh if isinstance(a, unreal.StaticMeshActor) else None
        return m.get_path_name().split(".")[0] if m else None
    c.out(mesh_of(hp.PFX + "Crane_Fallen") == hp.CRANE_FALLEN, "asset: fallen crane is %s" % hp.CRANE_FALLEN)
    c.out(mesh_of(hp.PFX + "CraneBridge_Walk") == hp.WALK_MESH, "asset: crane-bridge walkway is %s" % hp.WALK_MESH)
    c.out(not any(k.startswith(hp.PFX + "Test_") for k in by), "asset: no placeholder walkway cubes")
    for label, *_ in hp.BARGES:
        a = by.get(label)
        cls = a.get_class().get_name() if a else None
        meshes = [x.static_mesh.get_name() for x in a.get_components_by_class(unreal.StaticMeshComponent)
                  if x.static_mesh] if a else []
        c.out(cls == "BP_Berlin_BargeSalvage_C" and "SM_Berlin_Barge" in meshes,
              "asset: %s is BP_Berlin_BargeSalvage with SM_Berlin_Barge (%s, %s)" % (label, cls, meshes))
    n_wh = sum(1 for k in by if k.startswith(hp.PFX + "Warehouse_"))
    c.out(n_wh == len(hp.WAREHOUSE_PARTS) and n_wh > 0, "asset: warehouse shell parts %d/%d" % (n_wh,
                                                                                            len(hp.WAREHOUSE_PARTS)))
    for prefix, want in (("Crane_", 3), ("Silo_", 4), ("Quay_", 1), ("Barge_", 3), ("Wagon_", 2), ("TankBlock_", 2),
                         ("Basin_Water", 1), ("Rail", 1)):
        n = sum(1 for k in by if k.startswith(hp.PFX + prefix))
        c.out(n >= want, "placed: %s%s* x %d (want >= %d)" % (hp.PFX, prefix, n, want))
    sp = by.get(hp.PFX + "Strongpoint")
    ok = sp is not None and isinstance(sp, unreal.EnemyStrongpoint) and         sp.get_editor_property("strongpoint_id") == "Harbour" and sp.get_editor_property("enemy_player") == hp.SOVIET         and len(sp.get_editor_property("posts")) == len(hp.POSTS)
    c.out(ok, "garrison: HBR_Strongpoint 'Harbour', player %d, %d posts" % (hp.SOVIET, len(hp.POSTS)))
    if sp is not None:
        rel = str(sp.get_editor_property("release").get_editor_property("release"))
        spawners = sp.get_editor_property("reinforcements").get_editor_property("spawners")
        c.out("NEVER" in rel.upper() and not spawners and not sp.tags,
              "garrison: release %s, no reinforcement spawners, no tags (nothing rail-yard carried over)" % rel)
    for post_id, x, y, *_ in hp.POSTS:
        d = hp.lane_side(x, y)
        c.out(d >= hp.POST_LANE_CLEAR, "garrison: post %s %.1f m off the flank-lane centre line (>= %.0f m)" % (
            post_id, d / 100.0, hp.POST_LANE_CLEAR / 100.0))


def check(lanes=True, build=True):
    c = Ctx()
    if build:
        check_build(c)
    building = NS.get_navigation_system(c.w).is_navigation_being_built(c.w)
    c.out(not building, "navigation is not building")
    c.out(len(c.navs) == 4, "4 nav meshes (%s)" % sorted(c.navs))
    # ---- positive controls
    for agent, _ in AGENTS:
        c.out(c.project(agent, QUAY_OPEN, 80.0) is not None, "control: %s nav on the open quay %s" % (agent, QUAY_OPEN))
    for m in MOLE:
        c.out(c.project("Character", m, 80.0) is not None, "control: Character nav on the mole %s" % (m,))
    for agent in ("LightTank", "MediumTank", "HeavyTank"):
        c.out(any(c.project(agent, m, 200.0) is not None for m in MOLE),
              "control: %s nav exists on the mole top (so 'no path' below means cut off, not missing nav)" % agent)
    # ---- infantry: quay <-> mole over the walkway
    for a, b, name in ((QUAY_WALK, MOLE[0], "quay -> mole"), (MOLE[1], QUAY_OPEN, "mole -> quay"),
                       (CREW, MOLE[1], "salvage crew yard -> mole")):
        ok, ln, pts = c.path("Character", a, b)
        straight = math.hypot(a[0] - b[0], a[1] - b[1]) / 100.0
        c.out(ok and ln < straight * 1.6 + 25.0, "infantry %s: reached %s, %.0f m (straight %.0f m)" % (
            name, ok, ln, straight))
        c.out(ok and _on_walk(pts), "infantry %s crosses on the walkway (not the bed)" % name)
    # ---- vehicles: quay yes, mole no
    c.out(c.project("Character", CREW, 80.0) is not None, "garrison: Character nav at the squad post %s" % (CREW,))
    c.out(c.project("LightTank", TRUCK, 80.0) is not None, "garrison: LightTank nav at the truck post %s" % (TRUCK,))
    ok, ln, _ = c.path("LightTank", TRUCK, QUAY_OPEN)
    c.out(ok, "garrison: truck post -> open quay for LightTank (%.0f m)" % ln)
    for agent in ("LightTank", "MediumTank", "HeavyTank"):
        for a, b, name in ((QUAY_OPEN, QUAY_HEAD, "south quay -> head quay"), (CREW, QUAY_OPEN, "yard -> quay")):
            ok, ln, _ = c.path(agent, a, b)
            c.out(ok, "%s %s: reached %s (%.0f m)" % (agent, name, ok, ln))
        for m in MOLE:
            for a in (QUAY_WALK, QUAY_OPEN, QUAY_HEAD):
                ok, ln, pts = c.path(agent, a, m)
                c.out(not ok, "%s blocked %s -> mole %s (reached %s, partial end %s)" % (
                    agent, a, m, ok, ("(%.0f, %.0f, %.0f)" % (pts[-1].x, pts[-1].y, pts[-1].z)) if pts else "-"))
    # ---- nobody walks the basin bed into the mole
    for agent, _ in AGENTS:
        ok, ln, pts = c.path(agent, QUAY_OPEN, MOLE[0])
        low = [p for p in pts if p.z < -150.0]
        c.out(not low, "%s path quay -> mole never goes below -1.5 m (bed)" % agent)
    # ---- the walkway is too narrow for every tank class
    fx, fy = hp.fallen_origin()
    for agent in ("LightTank", "MediumTank", "HeavyTank"):
        hits = []
        for d in range(400, 2500, 200):
            x, y = fx + d, fy + hp.WALK_OFFSET_Y
            q = c.project(agent, (x, y), 120.0, z=hp.gz(fx, fy) + 120.0)
            if q is not None and q.z > -100.0:
                hits.append(d)
        c.out(not hits, "%s: no nav on the walkway over the basin (hits at d %s)" % (agent, hits))
    # ---- salvage spots (barge scav sockets) on infantry nav, the moored barge's also on vehicle-reachable quay
    for label, sockets in barge_sockets().items():
        on = [s for s in sockets if c.project("Character", (s.x, s.y), 100.0, z=s.z + 50.0) is not None]
        c.out(len(on) >= 2, "%s: %d/%d scav sockets on infantry nav" % (label, len(on), len(sockets)))
        if on:
            s = on[0]
            ok, ln, _ = c.path("Character", QUAY_OPEN, (s.x, s.y), b_z=s.z + 50.0)
            c.out(ok, "%s: infantry reach a scav socket from the quay (%.0f m)" % (label, ln))
    # ---- lanes still route
    if lanes:
        for name, pts in (("flank_lane", LANE), ("patrol_flank", PATROL_FLANK)):
            for a, b in zip(pts, pts[1:]):
                straight = math.hypot(a[0] - b[0], a[1] - b[1]) / 100.0
                for agent, _ in AGENTS:
                    if name == "patrol_flank" and agent != "Character":
                        continue
                    ok, ln, _ = c.path(agent, a, b)
                    c.out(ok and ln < straight * 1.5 + 15.0, "%s %s->%s %s: reached %s %.0f m (straight %.0f)" % (
                        name, a, b, agent, ok, ln, straight))
    print("HARBOUR CHECK: %d PASS, %d FAIL" % (c.npass, c.nfail))
    return c.npass, c.nfail


def barge_sockets():
    out = {}
    for a in hp.all_actors():
        label = a.get_actor_label()
        if not label.startswith(hp.PFX + "Barge_"):
            continue
        socks = []
        for comp in a.get_components_by_class(unreal.StaticMeshComponent):
            for name in comp.get_all_socket_names():
                if "scav" in str(name).lower():
                    socks.append(comp.get_socket_location(name))
        out[label] = socks
    return out
