"""nav checks for round 15: across each level crossing (10 m either side along the lane), town side -> the yard over
the new switches, and over the freight line beside the throat. Run after RebuildNavigation."""
import json, math
import unreal
import bku_map_build as bb
import bku_nav_check as nc
import bku_rail_yard as ry


def run():
    navs = nc._nav_datas()
    cx = json.load(open(ry.CROSS_FILE))["crossings"]
    tests = []
    for c in cx:
        h = math.radians(c["lane_yaw"])
        a = (c["x"] - 1200 * math.cos(h), c["y"] - 1200 * math.sin(h))
        b = (c["x"] + 1200 * math.cos(h), c["y"] + 1200 * math.sin(h))
        tests.append(("cross " + c["lane"], a, b, 24.0))
    tests += [("town -> yard s1", (11500, -25500), (25500, -26100), 140.0),
              ("town -> yard s2", (11500, -25500), (29500, -26000), 180.0),
              ("south -> north over throat", (16000, -29400), (16500, -26300), 31.0),
              ("south -> north at T2", (20000, -29800), (19000, -26600), 34.0),
              ("yard -> wedge", (24000, -26200), (17000, -27700), 72.0)]
    out = []
    for name, a, b, direct in tests:
        row = []
        for agent in ("Character", "LightTank", "MediumTank", "HeavyTank"):
            nav = navs.get(agent)
            if nav is None:
                continue
            L, ok, st = nc._path(nav, nc._v(a), nc._v(b))
            row.append("%s %s m%s" % (agent, "-" if L is None else "%.0f" % L, "" if ok else " PARTIAL"))
        out.append("%-28s (direct %3.0f m) %s" % (name, direct, " | ".join(row)))
    for l in out:
        print("NAV " + l)
    return out
