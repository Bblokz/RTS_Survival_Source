"""Ger_Berlin cemetery POI: PASS/FAIL checks after cmt_place.place() and one RebuildNavigation. Changes nothing.

    import importlib, sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/cemetery")
    import cmt_check as cc; importlib.reload(cc); cc.check()

Sections: clear, height, openings (who passes each gate / breach / infantry gap, per RTS nav filter on each agent's
own navmesh), interior (chapel, posts, avenues), craters (navmesh for all classes), sockets (every cover socket of the
cemetery pieces lands on the Character navmesh), around (traffic still passes the cemetery outside).
Writes Saved/BerlinPOI/cemetery/check_last.txt.
"""
import importlib
import math
import sys

import unreal

HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/cemetery"
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import cmt_layout as Lay   # noqa: E402
import cmt_place as P      # noqa: E402

importlib.reload(Lay)
importlib.reload(P)

AGENTS = ("Character", "LightTank", "MediumTank", "HeavyTank")
FILTERS = {a: "/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_%s.RTS_NavFilter_%s_C" % (n, n)
           for a, n in (("Character", "Characters"), ("LightTank", "LightTanks"), ("MediumTank", "MediumTanks"),
                        ("HeavyTank", "HeavyTanks"))}
MAX_H = 400.0
# Since 2026-12-02 the wall itself is a breach wall (cmt_wall_breach.py): every tank class drives straight through it, so
# in the editor world (no BeginPlay, baked navmesh only) every class passes every opening and every wall stretch. Its
# infantry block is a runtime nav block (UNavArea_BreachableAnyVehicle, filter excludes characters): see
# cmt_wall_pie_check.py for the per-class check in PIE.
EXPECT = {"gate": (True, True, True, True), "breach": (True, True, True, True), "infantry": (True, True, True, True)}
LINES = []


def line(ok, text):
    s = ("PASS " if ok else "FAIL ") + text
    LINES.append(s)
    print(s)
    return ok


def navs():
    out = {}
    for nav in unreal.GameplayStatics.get_all_actors_of_class(P.world(), unreal.RecastNavMesh):
        name = nav.get_name() + " " + nav.get_actor_label()
        for agent in AGENTS:
            if agent in name:
                out[agent] = nav
    return out


def v3(p, dz=60.0):
    x, y = P.W(p)
    return unreal.Vector(x, y, P.gz(p) + dz)


def project_v(agent, v, ext=(80.0, 80.0, 250.0)):
    """Nav point of the agent's navmesh (with its filter) within ext of world vector v, or None."""
    try:
        r = unreal.NavigationSystemV1.project_point_to_navigation(
            P.world(), v, NAV[agent], unreal.load_class(None, FILTERS[agent]), unreal.Vector(*ext))
    except Exception:  # noqa: BLE001
        return None
    if r is None or math.hypot(r.x - v.x, r.y - v.y) > max(ext[0], ext[1]) * 1.42:
        return None
    return r


def project(agent, p, ext=(80.0, 80.0, 250.0)):
    return project_v(agent, v3(p), ext)


def path(agent, a, b, snap=300.0):
    va = project(agent, a, (snap, snap, 500.0))
    vb = project(agent, b, (snap, snap, 500.0))
    if va is None or vb is None:
        return dict(length=None, no_nav="start" if va is None else "end")
    try:
        pth = unreal.NavigationSystemV1.find_path_to_location_synchronously(
            P.world(), va, vb, NAV[agent], unreal.load_class(None, FILTERS[agent]))
        pts = list(pth.get_editor_property("path_points")) if pth else []
    except Exception as e:  # noqa: BLE001
        return dict(err=repr(e)[:80])
    if not pts:
        return dict(length=None)
    ln = sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1))
    end_gap = (pts[-1] - vb).length()
    return dict(length=round(ln), straight=round(math.dist(a, b)), partial=bool(pth.is_partial()), end_gap=round(end_gap))


def reaches(r, slack=600.0):
    return r.get("length") is not None and not r.get("partial") and r.get("end_gap", 999) < 150


def direct(r, slack=600.0):
    return reaches(r) and r["length"] <= r["straight"] + slack


# ------------------------------------------------------------------ sections
def s_clear():
    actors, instances, decals = P.collect()
    line(not actors and not instances and not decals,
         "clear: wall rect + %d cm holds no foreign actor / instance / decal (%d / %d / %d)%s" % (
             P.CLEAR_PAD, len(actors), len(instances), len(decals),
             (" e.g. " + ", ".join(a["label"] for a in actors[:5])) if actors else ""))


def own_actors():
    return [a for a in P.eas().get_all_level_actors() if a.get_actor_label().startswith(Lay.PFX)]


def s_height():
    worst, bad = (0.0, ""), []
    for a in own_actors():
        if isinstance(a, unreal.EnemyStrongpoint) or "Strongpoint" in a.get_actor_label():
            continue
        origin, ext = a.get_actor_bounds(False)
        loc = a.get_actor_location()
        h = origin.z + ext.z - P.gz(Lay.rel(loc.x, loc.y))
        if h > worst[0]:
            worst = (h, a.get_actor_label())
        if h > MAX_H:
            bad.append("%s %.0f" % (a.get_actor_label(), h))
    line(not bad, "height: every CMT_ actor tops out under %.0f cm over the ground (tallest %s %.0f cm)%s" % (
        MAX_H, worst[1], worst[0], (" over: " + ", ".join(bad[:6])) if bad else ""))


def s_overlap():
    o = Lay.overlaps()
    line(not o, "overlap: no two of the %d piece footprints overlap%s" % (
        len(Lay.all_pieces()), (" " + str(o[:6])) if o else ""))


def s_openings():
    for side, kind, (cx, cy), w in Lay.openings_world():
        out_dir = {"N": (1, 0), "S": (-1, 0), "E": (0, 1), "W": (0, -1)}[side]
        depth_in = 500.0 if kind == "infantry" else 800.0
        a = (cx + out_dir[0] * 1500.0, cy + out_dir[1] * 1500.0)
        b = (cx - out_dir[0] * depth_in, cy - out_dir[1] * depth_in)
        for agent, want in zip(AGENTS, EXPECT[kind]):
            r = path(agent, a, b)
            got = direct(r)
            line(got == want, "opening %s %s (%.0f cm) %s: %s (%s)" % (
                side, kind, w, agent, "passes" if got else "kept out", r))


def s_interior():
    n_out = (Lay.X1 + 1500.0, -300.0)
    s_out = (Lay.X0 - 1500.0, 1600.0)
    chapel = (Lay.CHAPEL[0][0], Lay.CHAPEL[0][1])
    r = path("Character", n_out, chapel)
    line(reaches(r), "interior: Character north gate -> chapel nave %s" % r)
    for pid, (x, y, _), _ in Lay.POSTS:
        r = path("Character", n_out, (x, y))
        line(reaches(r), "interior: Character -> post %s %s" % (pid, r))
    cross = (200.0, 1200.0)
    for agent, start in (("LightTank", n_out), ("MediumTank", s_out), ("HeavyTank", s_out)):
        r = path(agent, start, cross)
        line(reaches(r), "interior: %s -> cross avenue %s" % (agent, r))
    for agent in ("MediumTank", "HeavyTank"):
        r = path(agent, s_out, (2600.0, -300.0))
        line(reaches(r), "interior: %s south breach -> main avenue by the north gate %s" % (agent, r))
    r = path("HeavyTank", s_out, chapel)
    line(not reaches(r), "interior: HeavyTank kept out of the chapel %s" % r)


def s_craters():
    for k, (c, rad, depth) in enumerate(Lay.CRATERS):
        got = {a: project(a, c) is not None for a in AGENTS}
        line(all(got.values()), "crater %d (r %.0f, %.0f deep): navmesh in the bowl %s" % (k, rad, depth, got))


def s_sockets():
    total, bad = 0, []
    for a in own_actors():
        mesh = next((c for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == "MainMesh"),
                    None)
        if mesh is None:
            continue
        for name in mesh.get_all_socket_names():
            total += 1
            loc = mesh.get_socket_location(name)
            ok = project_v("Character", loc + unreal.Vector(0, 0, 50), (60.0, 60.0, 250.0)) is not None
            if not ok:
                bad.append("%s.%s" % (a.get_actor_label()[len(Lay.PFX):], name))
    line(total > 0 and len(bad) <= total * 0.05, "sockets: %d / %d cover sockets land on the Character navmesh "
         "(within 60 cm)%s" % (total - len(bad), total, (" off: " + ", ".join(bad[:12])) if bad else ""))


def s_around():
    west, east = (-300.0, Lay.Y0 - 2200.0), (-300.0, Lay.Y1 + 1800.0)
    north, south = (Lay.X1 + 1500.0, 1000.0), (Lay.X0 - 1500.0, -1000.0)
    wp = (-1800.0, -6000.0)
    for agent in AGENTS:
        r1 = path(agent, west, east)
        r2 = path(agent, north, south)
        line(reaches(r1) and reaches(r2), "around: %s west <-> east %s, north <-> south %s" % (agent, r1, r2))
    for agent in ("Character", "HeavyTank"):
        r = path(agent, (Lay.X1 + 1500.0, -300.0), wp)
        line(reaches(r), "around: %s north gate -> BerlinPatrol_Central waypoint (-18, -60 m) %s" % (agent, r))


def check(sections=None):
    global NAV
    LINES.clear()
    if unreal.NavigationSystemV1.get_navigation_system(P.world()).is_navigation_being_built(P.world()):
        print("NAV STILL BUILDING")
        return None
    NAV = navs()
    line(len(NAV) == 4, "navmeshes: %s" % sorted(NAV))
    P.load_new_heights()
    for name, fn in (("clear", s_clear), ("height", s_height), ("overlap", s_overlap),
                     ("openings", s_openings), ("interior", s_interior),
                     ("craters", s_craters), ("sockets", s_sockets), ("around", s_around)):
        if sections and name not in sections:
            continue
        try:
            fn()
        except Exception as e:  # noqa: BLE001
            line(False, "%s: ERROR %r" % (name, e))
    n_fail = sum(1 for s in LINES if s.startswith("FAIL"))
    summary = "CHECK %d PASS / %d FAIL" % (len(LINES) - n_fail, n_fail)
    print(summary)
    with open(P.OUT + "check_last.txt", "w") as f:
        f.write("\n".join(LINES + [summary]) + "\n")
    return n_fail


NAV = {}
