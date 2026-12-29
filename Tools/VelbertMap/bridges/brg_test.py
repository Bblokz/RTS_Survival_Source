"""Proof of the crossings on Ger_Velbert in play mode, without graphics. The map is changed in memory only and never saved.

    sh V:/RR_Velbert/bridges/test.sh          boot request of a throwaway DebugGame editor

ways    all four agents over every crossing, stair and ramp, there and back; the bank between is never open for anybody else
states  BP_VEL_BrokenBridge: 0 -> 1 with its building time, then 1 -> 0 -> 1 -> 0 at once; the ways are asked again after each
drive   a Tiger, a Panzer IV, a Panzer I and squads cross for real
Result: V:/RR_Velbert/bridges/test/result.txt. Play code: ParisMap/terrain/paris_play.py, unchanged, with the Velbert helpers put in.
"""
import json
import math
import os
import sys
import types

import unreal

R = "D:/UE5Projects/RTS_Survival/Source/Tools/"
for p in ("ParisMap/terrain", "VelbertMap/terrain", "VelbertMap/bridges"):
    if R + p not in sys.path:
        sys.path.insert(0, R + p)
sys.dont_write_bytecode = True
os.environ["PARIS_LEG"], os.environ["PARIS_TOTAL"], os.environ["VELBERT_NOSAVE"] = "90", "560", "1"
import vel_common as pc  # noqa: E402
import brg_plan as plan  # noqa: E402
import make_placement  # noqa: E402
import paris_play as P  # noqa: E402

OUT = "V:/RR_Velbert/bridges/"
AGENTS = (("Character", "Characters"), ("LightTank", "LightTanks"), ("MediumTank", "MediumTanks"), ("HeavyTank", "HeavyTanks"))
FILTERS = "/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_"
P.BP.update(light=P.VEH + "Ger_Light/Panzer1/Ger_Harvester_Panzer1", pz4=P.VEH + "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_F1", tiger=P.VEH + "Ger_Heavy/Tiger/Ger_Vehicle_TigerH1")
P.pc = types.SimpleNamespace(**{k: getattr(pc, k) for k in ("world", "rot", "ground_z", "clear_prefix", "all_actors", "actors_sub")}, WORK=OUT, GEN=pc.GEN)
LINES, BAD = [], []
ST = dict(step="drive", mark=0.0, k=0, t=0.0)
T_MEND = 80.0                                           # seconds of play before the bridge is mended


def say(text, ok=True):
    LINES.append(("" if ok else "BAD  ") + text)
    if not ok:
        BAD.append(text)
    pc.log(LINES[-1])
    os.makedirs(OUT + "test", exist_ok=True)
    with open(OUT + "test/result.txt", "w") as h:
        h.write("\n".join(LINES + ["not as wanted: %d" % len(BAD)]) + "\n")


# ---- ways ----------------------------------------------------------------------------------------------------------------
def surface(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 1500.0), unreal.Vector(x, y, -900.0), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return pc.ground_z(x, y) if hit is None else hit.to_tuple()[4].z


def navs(world):
    got = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.RecastNavMesh)}
    return got, {k: unreal.EditorAssetLibrary.load_blueprint_class(FILTERS + f) for k, f in AGENTS}


def way(world, nav, filt, a, b):
    """Metres from a to b, None without a way."""
    pa, pb = (unreal.Vector(p[0], p[1], surface(world, *p) + 30.0) for p in (a, b))
    r = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, pa, pb, nav, filt)
    if r is None or not r.is_valid() or r.is_partial() or len(r.path_points) < 2:
        return None
    if math.hypot(r.path_points[-1].x - b[0], r.path_points[-1].y - b[1]) > 300 or math.hypot(r.path_points[0].x - a[0], r.path_points[0].y - a[1]) > 300:
        return None
    return r.get_path_length() / 100.0


def lane(world, nav, filt, i, s):
    """The strip of a deck an agent's middle may use at station s, metres from the axis."""
    on = []
    for k in range(-32, 33):
        x, y = plan.at(i, s, k * 0.25)
        q = unreal.NavigationSystemV1.project_point_to_navigation(world, unreal.Vector(x, y, surface(world, *plan.at(i, s, -3.0)) + 20.0), nav, filt, unreal.Vector(12.0, 12.0, 60.0))
        if q is not None and (q.x, q.y, q.z) != (0.0, 0.0, 0.0) and math.hypot(q.x - x, q.y - y) < 15:
            on.append(k * 0.25)
    return "%.2f..%.2f" % (min(on), max(on)) if on else "-"


def wanted(i, agent, state):
    if i[0] in "fs":
        return agent == "Character"
    if i == "hb2" and state == 0:
        return agent in ("Character", "LightTank")
    return True


def ends(i, more=7.0):
    half = plan.frame(i)[2] / 2
    if i in ("f1", "f2"):                               # the stairs begin where the footbridge ends: stand on the landings
        a, b = (-25.0, 23.6) if i == "f1" else (-17.5, 27.0)
        return plan.at(i, a + 1.0), plan.at(i, b - 1.0)
    return plan.at(i, -half - more), plan.at(i, half + more)


def ask(world, state, only=None):
    got, filt = navs(world)
    if len(got) != 4:
        say("navigation meshes %s" % sorted(got), False)
    for i in only or plan.CROSSINGS + tuple(plan.STAIRS) + plan.RAMPS:
        a, b = ends(i)
        plain = math.hypot(b[0] - a[0], b[1] - a[1]) / 100
        for agent, _ in AGENTS:
            if agent not in got:
                continue
            there, back = way(world, got[agent], filt[agent], a, b), way(world, got[agent], filt[agent], b, a)
            straight = [m is not None and m < plain * 1.12 + 6 for m in (there, back)]
            want = wanted(i, agent, state)
            text = "state %d  %-4s%-11s %s / %s (straight %.0f m)" % (state, i, agent, *("no way" if m is None else "%.0f m" % m for m in (there, back)), plain)
            if i[0] in "hnf":
                text += "  strip %s" % lane(world, got[agent], filt[agent], i, -3.0)
            say(text + ("  open" if all(straight) else "  shut"), all(straight) if want else not any(straight))


# ---- play ----------------------------------------------------------------------------------------------------------------
def trips():
    out, delay = {}, {}

    def add(label, kind, i, wait, more=9.0):
        a, b = ends(i, more)
        out[label] = (kind, 1, a, [("over", b), ("back", a)])
        delay[label] = wait
    for i in ("hb1", "nb1", "nb2"):
        add("tiger " + i, "tiger", i, 10.0)
    add("light hb2 broken", "light", "hb2", 10.0)
    add("tiger hb2 mended", "tiger", "hb2", T_MEND + 25.0, 24.0)
    add("pz4 hb2 mended", "pz4", "hb2", T_MEND + 95.0, 38.0)
    for k, i in enumerate(plan.RAMPS):
        add("tiger " + i, "tiger", i, 12.0 + 3 * k)
    for f, (i, j) in {"f1": ("s1", "s2"), "f2": ("s3", "s4")}.items():      # from hill to hill: down one stair, over the footbridge, up the other
        a, b = ends(i, 6.0)[1], ends(j, 6.0)[1]
        out["squad " + f], delay["squad " + f] = ("squad", 1, a, [("over", b), ("back", a)]), 10.0
    return out, delay


def bridge(world):
    found = unreal.GameplayStatics.get_all_actors_with_tag(world, "VEL_BrokenBridge")
    assert len(found) == 1, "actors with the tag: %d" % len(found)
    return found[0]


def to_state(world, value, instant):
    b = bridge(world)
    b.call_method("SetVelbertState", (value, instant))
    return b


def built(world):
    return not unreal.NavigationSystemV1.is_navigation_being_built(world)


def drive(now, real=P._drive):
    world, el = P.S["world"], now - P.S["mark"]
    step = ST["step"]
    if step == "drive" and el > 3.0:
        ask(world, 0)
        ST["step"] = "broken"
    elif step == "broken" and el > T_MEND:
        to_state(world, 1, False)
        ST.update(step="building", t=now)
        ask(world, 0, ("hb2",))                          # just ordered: the way must still be shut
    elif step == "building" and bridge(world).call_method("GetIsAtRest") and built(world) and now - ST["t"] > 1.0:
        say("mended after %.1f s, state now %s" % (now - ST["t"], bridge(world).call_method("GetVelbertState")), now - ST["t"] < 10)
        ask(world, 1, ("hb2",))
        ST["step"] = "mended"
    done = real(now)
    if not (done or el > float(os.environ["PARIS_TOTAL"]) - 30):
        return False
    if step == "mended":                                 # every state after every other, at once
        ST.update(step="flip", k=0)
        to_state(world, 0, True)
        ST["t"] = now
    elif step == "flip" and now - ST["t"] > 3.0 and built(world):
        value = ST["k"] % 2
        say("at once to state %d, rest %s" % (value, bridge(world).call_method("GetIsAtRest")))
        ask(world, value, ("hb2",))
        ST["k"] += 1
        if ST["k"] > 2:
            for label, r in P.S["runs"].items():
                text = "; ".join(r["out"])
                say("drive %-18s %s" % (label, text or "NOTHING"), text.count(" ok ") == 2)
            say("units that stood 10 s or longer: %d" % P.S.get("stood", 0), not P.S.get("stood", 0))
            return True
        to_state(world, ST["k"] % 2, True)
        ST["t"] = now
    return False


def begin():
    rep = json.load(open(OUT + 'build_report.json'))['meshes']
    assert len(rep) == 37 and all(m['ok'] for m in rep.values()), 'the meshes of the last import are not all right: import first'
    pc.without_graphics()
    pc.load_layout()
    pc.open_map()
    gone = [a.get_actor_label() for a in pc.all_actors() if a.get_actor_label().startswith("VEL_MISSION_")]
    pc.clear_prefix("VEL_MISSION_")
    pc.clear_prefix("VEL_BRG_")
    say("stand-ins taken out: %d" % pc.clear_prefix("STAND_bridges_"), True)
    say("in memory only, taken out: %s" % gone)
    rows = make_placement.rows()
    for r in rows:
        cls = unreal.load_class(None, r["class"])
        assert cls, r["class"]
        a = pc.spawn(cls, *r["at"], yaw=r["yaw"], label=r["label"])
        a.set_editor_property("tags", r["tags"])
    say("placed %d pieces" % len(rows))
    P.DRIVES, delay = trips()
    P.DELAY.clear()
    P.DELAY.update(delay)
    P._drive = drive
    ST["play"] = P.start("drive", "test")


begin()
_defer = lambda: ST["play"]()
