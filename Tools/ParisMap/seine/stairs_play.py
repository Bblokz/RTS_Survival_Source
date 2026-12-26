"""Real infantry squads on the river, in play mode without graphics; the map is never saved. In a request: _defer = stairs_play.start()

Every stair: up, down, up again. Both quay tops: along the wall past the broken pieces and back. turns="east" or "west": up a stair
and at once 30 m along the quay, down, and again. Counts each soldier, not the squad's mean.
Uses the spawn and play code of terrain/paris_play.py, unchanged; only its table of trips and its judge are replaced in memory.
"""
import math

import unreal

import paris_play as P
import place_kit
import seine_line as SL

OK = 900.0                  # a soldier has arrived within 9 m of the goal (squads spread out)
LIMIT = 90.0                # seconds for one trip


def _free(side, y):
    try:
        x = SL.face_at_y(side, y)[0]
    except ValueError:
        return False
    return not place_kit._crossing(x, y, 300)                # a bridge or the tower wreck is no goal


def trips(turns):
    """turns: "" the stairs and quays, "east" or "west" the corner at the stair tops, "fallen plus" or "fallen minus"
    the bed beside the stairs (one run each, so the squads do not mix)."""
    out = {}
    for pid, s in SL.stairs().items():
        a = math.radians(s["yaw"])
        (fx, fy), (cx, cy) = s["link"]
        low = (fx + (cx - fx) * .35, fy + (cy - fy) * .35)
        high = (s["top"][0] - 1100 * math.cos(a), s["top"][1] - 1100 * math.sin(a))
        out["squad strip " + pid] = ("squad", 1, low, [("up", high), ("down", low), ("up again", high)])
        for sg, tag in ((1, "plus"), (-1, "minus")):          # already fallen: on the bed beside the stair, must find the way up
            at = (s["top"][0] + 450 * math.cos(a) - sg * 560 * math.sin(a), s["top"][1] + 450 * math.sin(a) + sg * 560 * math.cos(a))
            out["squad strip %s turn fallen %s" % (pid, tag)] = ("squad", 1, at, [("out of the bed and up", high), ("same order again", high)])            # a new squad now and then misses its first order
        for turn in (1, -1):                                 # off the stair and straight along the quay: soldiers cut this corner
            y = s["top"][1] + turn * 3000.0
            if _free(s["side"], y):
                x, _, yaw = SL.face_at_y(s["side"], y)
                b = math.radians(yaw)
                along = (x + s["side"] * 420 * math.cos(b), y + s["side"] * 420 * math.sin(b))
                out["squad strip %s turn %s" % (pid, "east" if turn > 0 else "west")] = ("squad", 1, low, [("up and along", along), ("back down", low), ("up and along again", along), ("down again", low), ("third time", along)])
    for side, tag in ((1, "north"), (-1, "south")):
        for name, y0, y1 in (("east", 21000, 1500), ("west", -10000, -17800)):
            pts, n = [], max(2, round(abs(y1 - y0) / 3200))
            for k in range(n + 1):
                y = y0 + (y1 - y0) * k / n
                x, _, yaw = SL.face_at_y(side, y)
                a = math.radians(yaw)
                pts.append((x + side * 420 * math.cos(a), y + side * 420 * math.sin(a)))
            out["squad strip quay %s %s" % (tag, name)] = ("squad", 1, pts[0], [("Y %d" % p[1], p) for p in pts[1:]] + [("back", pts[0])])
    if turns == "metro":                                         # the rescue: station exit to both banks and back
        st = [a for a in P.pc.all_actors() if a.get_class().get_name().startswith("BP_ParisMetroStation")]
        print("metro stations on this map:", len(st))
        door = st[0].get_rescue_exit_location()
        door = (door.x, door.y)
        print("rescue exit at %.0f, %.0f" % door)
        tops = {p: v[3][0][1] for p, v in out.items() if p in ("squad strip st_metro_n", "squad strip st_metro_s")}
        n, q = tops["squad strip st_metro_n"], tops["squad strip st_metro_s"]
        return {"squad strip metro turn metro": ("squad", 1, door, [("same bank up", q), ("back to the door", door), ("other bank up", n), ("back again", door), ("same bank again", q)]),
                "squad strip north turn metro": ("squad", 1, n, [("to the door", door), ("same bank up", q), ("to the door again", door), ("home", n)])}
    return {k: v for k, v in out.items() if (k.endswith("turn " + turns) if turns else "turn" not in k)}


def _judge(now):
    busy = False
    for label, (_, _, _, legs) in P.DRIVES.items():
        unit = P.S["units"].get(label)
        run = P.S["runs"].setdefault(label, {"i": -1, "t": now, "out": []})
        men = [m for m in P.S["men"].get(unit.get_name(), []) if unreal.SystemLibrary.is_valid(m)] if unit else []
        if not men:
            if not run["out"]:
                run["out"].append("NO SOLDIERS")
            continue
        if run["i"] >= len(legs):
            continue
        busy = True
        at = [m.get_actor_location() for m in men]
        if run["i"] >= 0:
            name, goal = legs[run["i"]]
            late = [p for p in at if math.hypot(p.x - goal[0], p.y - goal[1]) > OK]
            limit = LIMIT * (2 if name == "back" else .4 if "bed" in name else 1)
            if late and now - run["t"] < limit:
                continue
            run["out"].append("%s %s %.0f s" % (name, "ok" if not late else "FAILED %d of %d" % (len(late), len(at)), now - run["t"]))
            for p in late:
                near = unreal.SystemLibrary.sphere_overlap_components(P.S["world"], p, 160.0, [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1, unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY2], None, men) or []
                print("STUCK %s / %s at %.0f, %.0f, %.0f near %s" % (label, name, p.x, p.y, p.z, sorted({c.get_owner().get_actor_label() for c in near})[:6]))
        run["i"] += 1
        if run["i"] < len(legs):
            goal = legs[run["i"]][1]
            unit.move_to_location(unreal.Vector(goal[0], goal[1], P.pc.ground_z(*goal) + 20.0), True, P.pc.rot(), False)
            run["t"] = now
    return not busy


def start(turns=""):
    P.DRIVES = trips(turns)
    P._drive = _judge
    P.pc.clear_prefix("TEST_")                               # the squads of an earlier run in this editor
    print("quay edge nav boxes on this map:", sum(len(a.get_components_by_class(unreal.BoxComponent)) for a in P.pc.all_actors() if a.get_actor_label() == "PNAV_QuayEdge"))
    return P.start("drive", "../seine/play")
