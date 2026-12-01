"""Checks for the church POI on a loaded Ger_Berlin after church_place.place() and one nav rebuild. Prints PASS / FAIL
lines with the 4 RTS nav filters (Characters, LightTanks, MediumTanks, HeavyTanks). Changes nothing.

    import importlib, sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/church")
    import church_check as cc; importlib.reload(cc)
    cc.check()                      # all sections; returns (pass count, fail count)
    cc.check(("tunnel",))           # one section: clear, own, tunnel, graveyard, nave, streets, garrison

What it promises (concept A):
  tunnel    the Gruftweg: Character navmesh on the trench floor, a path crypt floor -> tower end that stays underground,
            the crypt stair and the tower stair connect it to the surface; Light / Medium / Heavy have no navmesh there
            and no path from the crypt head down to the floor (infantry only);
  graveyard Light enters through each 3.2 m gate; Medium / Heavy do not get in;
  nave      Character reaches the nave and the tower floor from the lane; Light / Medium / Heavy reach neither;
  streets   the south lane and the two side streets stay open to all four classes;
  garrison  every post stands on Character navmesh; the strongpoint has its 4 posts;
  clear     no ruin actor, ISM / HISM instance or decal left in the block (ambient birds exempt); own pieces present.
"""
import importlib
import json
import math
import sys

import unreal

HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/church"
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import church_lib as L  # noqa: E402
import church_land as LD  # noqa: E402
import church_place as P  # noqa: E402

importlib.reload(L)
importlib.reload(LD)
importlib.reload(P)

RES = {"pass": 0, "fail": 0, "lines": []}
TANKS = ("LightTank", "MediumTank", "HeavyTank")


def line(ok, text):
    s = ("PASS " if ok else "FAIL ") + text
    print(s)
    RES["lines"].append(s)
    RES["pass" if ok else "fail"] += 1


def surf(x, y, dz=50.0):
    return (x, y, L.ground0(x, y) + dz)


def floor(x, y, dz=50.0):
    return (x, y, L.ground0(x, y) + LD.FLOOR + dz)


# ------------------------------------------------------------------ points (world cm)
CRYPT_HEAD = (-22380.0, -24350.0)          # graveyard ground just south of the crypt stair head
CRYPT_FLOOR = (-21250.0, -24350.0)         # trench floor past the bottom of the crypt stair
S1_MID = (-20000.0, -24350.0)
JUNCTION = (-18450.0, -24350.0)
S2_MID = (-18450.0, -26500.0)
S2_END = (-18450.0, -28050.0)              # trench floor just before the tower wall
TOWER_IN = (-18150.0, -29000.0)            # tower floor (spotter post)
NAVE_IN = (-17900.0, -25000.0)             # nave floor north of the roof strip
LANE_N = (-15700.0, -25000.0)              # south lane (block's north street)
LANE_A, LANE_B = (-15500.0, -21000.0), (-15600.0, -31500.0)
WEST_ST = (-19500.0, -30900.0)             # west side street
SOUTH_ST = (-23600.0, -26500.0)            # south street
GRAVE_IN = (-21300.0, -26600.0)


def tunnel(nv, fl):
    for name, (x, y) in (("S1 mid", S1_MID), ("junction", JUNCTION), ("S2 mid", S2_MID), ("S2 end", S2_END)):
        want = L.ground0(x, y) + LD.FLOOR
        cut = L.ground(x, y) - L.ground0(x, y)
        for agent, _ in L.AGENTS:
            q = L.project(nv[agent], floor(x, y), (50.0, 50.0, 60.0))
            on_floor = q is not None and abs(q.z - want) < 60.0
            if agent == "Character":
                line(on_floor, "tunnel floor %-8s %-10s navmesh at %s (floor z %.0f, cut %.0f cm)" % (
                    name, agent, None if q is None else round(q.z), want, cut))
            else:
                line(not on_floor, "tunnel floor %-8s %-10s no navmesh on the floor (%s)" % (
                    name, agent, None if q is None else round(q.z)))
    ok, ln, pts = L.path(nv["Character"], fl["Character"], floor(*CRYPT_FLOOR), floor(*S2_END))
    top = max((p.z - L.ground0(p.x, p.y) for p in pts), default=0.0)
    line(ok and top < -120.0, "tunnel crypt floor -> tower end  Character %s %.1f m, highest point %.0f cm below ground" % (
        ok, ln, -top))
    ok, ln, pts = L.path(nv["Character"], fl["Character"], surf(*CRYPT_HEAD), floor(*CRYPT_FLOOR))
    line(ok, "tunnel crypt head -> crypt floor (stair) Character %s %.1f m" % (ok, ln))
    ok, ln, pts = L.path(nv["Character"], fl["Character"], floor(*S2_END), surf(*TOWER_IN))
    line(ok, "tunnel tower end -> tower floor (stair)  Character %s %.1f m" % (ok, ln))
    ok, ln, pts = L.path(nv["Character"], fl["Character"], surf(*CRYPT_HEAD), surf(*TOWER_IN))
    low = min((p.z - L.ground0(p.x, p.y) for p in pts), default=0.0)
    line(ok, "tunnel crypt head -> tower floor (whole)  Character %s %.1f m, %s" % (
        ok, ln, "through the tunnel" if low < -150 else "over the surface (door is shorter)"))
    for agent in TANKS:
        ok, ln, _ = L.path(nv[agent], fl[agent], surf(*CRYPT_HEAD), floor(*CRYPT_FLOOR))
        line(not ok, "tunnel crypt head -> crypt floor %-10s blocked (path %s)" % (agent, ok))


def graveyard(nv, fl):
    gates = {}
    for key, (p0, p1, share) in P.SIDES.items():
        if share is None:
            continue
        ln, (a, b) = P.gate_cut(p0, p1, share)
        gx, gy = P._along(p0, p1, (a + b) / 2.0)
        out = {"W": (gx, gy - 500.0), "S": (gx - 500.0, gy), "E": (gx, gy + 500.0)}[key]
        inn = {"W": (gx, gy + 500.0), "S": (gx + 500.0, gy), "E": (gx, gy - 500.0)}[key]
        gates[key] = (out, inn)
        for agent, _ in L.AGENTS:
            ok, ln, pts = L.path(nv[agent], fl[agent], surf(*out), surf(*inn))
            direct = ok and ln < 16.0
            if agent in ("Character", "LightTank"):
                line(direct, "graveyard gate %s %-10s through (%s %.1f m)" % (key, agent, ok, ln))
            else:
                line(not direct, "graveyard gate %s %-10s blocked (%s %.1f m)" % (key, agent, ok, ln))
    for agent, _ in L.AGENTS:
        ok, ln, _ = L.path(nv[agent], fl[agent], surf(*SOUTH_ST), surf(*GRAVE_IN))
        want = agent in ("Character", "LightTank")
        line(ok == want, "graveyard south street -> inside %-10s %s (%s %.1f m)" % (
            agent, "reaches" if want else "kept out", ok, ln))


def nave(nv, fl):
    for agent, _ in L.AGENTS:
        for name, target in (("nave floor", NAVE_IN), ("tower floor", TOWER_IN)):
            ok, ln, _ = L.path(nv[agent], fl[agent], surf(*LANE_N), surf(*target))
            want = agent == "Character"
            line(ok == want, "nave lane -> %-11s %-10s %s (%s %.1f m)" % (
                name, agent, "reaches" if want else "kept out", ok, ln))


def streets(nv, fl):
    for agent, _ in L.AGENTS:
        for name, a, b in (("south lane past the tower", LANE_A, LANE_B), ("lane -> west street", LANE_B, WEST_ST),
                           ("west street -> south street", WEST_ST, SOUTH_ST),
                           ("south street -> lane (east)", SOUTH_ST, LANE_A)):
            ok, ln, _ = L.path(nv[agent], fl[agent], surf(*a), surf(*b))
            line(ok, "streets %-28s %-10s %s %.1f m (straight %.1f)" % (name, agent, ok, ln, math.dist(a, b) / 100))


def garrison(nv, fl):
    sp = L.by_label().get(L.PFX + "Strongpoint")
    posts = list(sp.get_editor_property("posts")) if sp else []
    line(sp is not None and len(posts) == len(P.POSTS), "garrison strongpoint %s with %d posts, id %s" % (
        sp is not None, len(posts), sp.get_editor_property("strongpoint_id") if sp else None))
    for post_id, (x, y, _yaw), sub in P.POSTS:
        q = L.project(nv["Character"], surf(x, y, 30.0), (80.0, 80.0, 150.0))
        d = None if q is None else math.hypot(q.x - x, q.y - y)
        line(d is not None and d < 80.0, "garrison post %-16s %s on infantry nav (%s cm)" % (
            post_id, sub, None if d is None else round(d)))
        ok, ln, _ = L.path(nv["Character"], fl["Character"], surf(*LANE_N), surf(x, y))
        line(ok, "garrison post %-16s reachable from the lane by infantry (%.1f m)" % (post_id, ln))


def clear():
    actors, instances, decals, exempt = P.collect()
    line(not actors, "clear no ruin / prop actor left in the block (%d: %s)" % (len(actors), [a["label"] for a in actors][:8]))
    line(not instances, "clear no ISM / HISM instance left in the block (%d: %s)" % (
        len(instances), sorted({i["owner"] for i in instances})[:8]))
    line(not decals, "clear no decal centred in the block (%d)" % len(decals))
    print("INFO ambient bird instances over the block kept: %d (%s)" % (len(exempt), sorted({e["owner"] for e in exempt})))
    own = [a.get_actor_label() for a in L.all_actors() if a.get_actor_label().startswith(L.PFX)]
    need = {"Nave": 1, "Tower": 1, "SpotterPost": 1, "Roof_S": 19, "Crypt_Frame": 1, "Crypt_Stair": 1, "Tower_Stair": 1,
            "GY_Wall_": 20, "GY_GatePost_": 6, "GY_Stone_": 60, "Pier_": 14, "Strongpoint": 1, "PortalMG_Nest": 1}
    for key, n in need.items():
        got = sum(1 for o in own if o[len(L.PFX):].startswith(key))
        line(got >= n, "own %-14s %d (need >= %d)" % (key, got, n))
    for a in L.all_actors():
        lab = a.get_actor_label()
        if "exit_south" in lab.lower():
            loc = a.get_actor_location()
            print("INFO exit_south trigger untouched: %s at (%.0f, %.0f)" % (lab, loc.x, loc.y))


SECTIONS = {"clear": None, "tunnel": tunnel, "graveyard": graveyard, "nave": nave, "streets": streets,
            "garrison": garrison}


def check(sections=None):
    RES["pass"] = RES["fail"] = 0
    RES["lines"] = []
    nv, fl = L.navs(), L.filters()
    print("navs:", {k: v.get_name() for k, v in nv.items()}, "filters:", {k: bool(v) for k, v in fl.items()})
    for name in (sections or SECTIONS.keys()):
        if name == "clear":
            clear()
        else:
            SECTIONS[name](nv, fl)
    summary = "CHU CHECK: %d PASS, %d FAIL" % (RES["pass"], RES["fail"])
    print(summary)
    with open(L.OUT + "check_last.txt", "w") as f:
        f.write("\n".join(RES["lines"] + [summary]) + "\n")
    return RES["pass"], RES["fail"]
