"""Run the headless -SkirmishMapSmoke test on SK_Leitungsbruch and collect its routes.

    python lb_smoke.py <tag>

Writes Saved/SkirmishMaps/Leitungsbruch/smoke/smoke_<tag>.log and smoke_<tag>.json (result, AI buildings, route
corners); lb_asbuilt_render.py draws the routes from the newest json. Needs the DebugGame editor binaries.
"""
import json
import math
import os
import re
import subprocess
import sys

ENGINE = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
PROJECT = "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject"
MAP = "/Game/RTS_Survival/Maps/Skirmish/SK_Leitungsbruch"
OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Leitungsbruch/smoke/"

# extra routes, south half to north half unless named otherwise (x north, y east, cm)
ROUTES = {                                            # rev2 (round 1 rebuild) positions
    "flank_east": (-22000, 12500, 22000, 12500),      # east lane through both flank passages
    "west_lane": (-12000, -21500, 12000, -21500),     # west lane behind the Hufeisen and its west pipes
    "pocket_to_base": (-25000, -14000, -29000, -500),    # Kran pocket (behind the base pipe) back to the base
    "base_to_kran": (-29000, -500, -32300, -20300),      # base -> Kran gate -> ramp -> crane
    "base_to_centre": (-29000, -500, 0, -10600),         # south base to the Hufeisen field (inside the bowl)
    "base_to_mid": (-29000, -500, -9600, 6900),          # south base to its mid field (feeder elbow)
    "base_to_pump": (-29000, -500, 0, 21000),            # south base to the Pumpwerk strip (r6: past the moved ruin)
    "raid_rich_n": (-29000, -500, 23000, 6800),          # south base to the north rich field
    # round 2: line ends must not leak (infantry has to detour through a gap)
    "east_rim_leak": (-8000, 23300, -30000, 21500),   # Pumpwerk edge strip -> Tanklager past the main line's east end
    "west_rim_leak": (-15000, -23300, -21000, -23300),# r3: now uses the Westwerk gap (1.5 m off its line)
    "westwerk_cross": (-24000, -19600, -12000, -19600),
    "ostwerk_cross": (-23500, 18300, -12000, 18300),     # r4: start moved off a claw scree rock; owner pass: off the Destillation compound
    "base_to_bunker": (-29000, -500, -21000, -20000),    # r7: the 37 mm bunker inside its owner's wall
    "base_to_n_flank": (-29000, -500, 18000, 12500),     # raid leg 1: south base -> north flank passage
    "gap_to_rich_n": (18000, 12500, 22000, 7800),     # north flank passage -> north rich field
    # round 3: the Westwerk gap opens the Kran pocket to raids down the west lane
    "west_gap_to_kran": (-12000, -21500, -31000, -19500),
    "pump_rdx": (-29000, -500, 0, 17300),                # south base to the new Pumpwerk radixite
    # r6: the Kran stub walls the ramp corridor off from the west pocket; the pocket joins the base via gap_base
    "pocket_to_ramp": (-25000, -14000, -30600, -13700),   # must detour: gap_base -> base -> Kran gate
    "base_gap": (-24000, -6500, -24000, -12500),          # through the new base-pipe gap
    # r9 (tech): the second node of a field was never routed to; the west-lane barrels are the far one
    "base_to_west_barrels": (-29000, -500, -2400, -22400),
    # owner (2026-12-07): the Westwerk plant must block (the pack meshes carry no simple collision; invisible boxes do):
    # each straight line runs through a plant piece, so a blocking piece forces a detour (path well over the straight)
    "ww_through_boiler": (-14500, -18450, -14500, -16700),
    "ww_through_process": (-16000, -17400, -16000, -15200),
    # owner (2026-12-07): the same proof for the Ostwerk compounds and the Tanklager depot
    "ow_through_unit": (-22250, 17000, -20250, 17000),
    "ow_through_pumphouse": (-16450, 19300, -14450, 19300),
    "tl_through_tanks": (-29900, 12150, -29900, 14950),
    # and one route per new compound from its track through its gate into the yard: every kind must find it (gated
    # tanks prove the 13 m gates are tank-wide without breaching the fence)
    "gate_ow_a": (-20700, 12450, -20700, 15200),
    "gate_ow_b": (-16000, 12750, -16000, 16000),
    "gate_tl_c": (-32600, 14000, -31000, 13000),
}
PLANT_ROUTES = ("ww_", "ow_", "tl_")


ASBUILT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Leitungsbruch/asbuilt.json"


def spline_crossings(path, pipes):
    """Points where a route's segments cross an as-built pipe spline (2D)."""
    hits = []
    for (x1, y1), (x2, y2) in zip(path, path[1:]):
        for pts in pipes:
            for (x3, y3), (x4, y4) in zip(pts, pts[1:]):
                den = (x2 - x1) * (y4 - y3) - (y2 - y1) * (x4 - x3)
                if abs(den) < 1e-9:
                    continue
                t = ((x3 - x1) * (y4 - y3) - (y3 - y1) * (x4 - x3)) / den
                u = ((x3 - x1) * (y2 - y1) - (y3 - y1) * (x2 - x1)) / den
                if 0.0 <= t <= 1.0 and 0.0 <= u <= 1.0:
                    hits.append((round(x1 + t * (x2 - x1)), round(y1 + t * (y2 - y1))))
    return hits


def all_routes():
    """r4 (tech): every hand route also from the north (mirror x -> -x; the halves are rotations, not reflections,
    of asymmetric props), plus a route from each start to every resource node and capture."""
    routes = dict(ROUTES)
    for k, (x0, y0, x1, y1) in ROUTES.items():
        routes[k + "_N"] = (-x0, y0, -x1, y1)
    lay = json.load(open("D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Leitungsbruch/terrain/LB_layout.json"))
    for f in lay["features"]:
        if f["kind"] in ("resource", "capture") and f["points"]:
            x, y = f["points"][0]
            for tag, (sx, sy) in (("S_to_", (-29000, -500)), ("N_to_", (29000, -500))):   # r6 (tech): both from the layout starts
                tx, ty = x, y
                if f["kind"] == "capture" and not f["id"].startswith("kran"):
                    # r5: a capture's own actor blocks the navmesh at its centre (the 88 pit): aim 10 m short of it
                    d = math.hypot(sx - x, sy - y) or 1.0
                    tx, ty = x + 1000.0 * (sx - x) / d, y + 1000.0 * (sy - y) / d
                routes[tag + f["id"]] = (sx, sy, round(tx), round(ty))
    return routes


def run(tag):
    os.makedirs(OUT, exist_ok=True)
    log = OUT + "smoke_%s.log" % tag
    spec = ";".join("%s:%d,%d,%d,%d" % ((k,) + tuple(v)) for k, v in all_routes().items())
    cmd = [ENGINE, PROJECT, MAP, "-game", "-SkirmishMapSmoke", "-SkirmishRoutes=" + spec, "-nullrhi", "-unattended",
           "-nosound", "-nop4", "-DisablePlugins=Fab,BpGeneratorUltimate", "-abslog=" + log]
    code = subprocess.call(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=1500)
    text = open(log, encoding="utf-8", errors="replace").read()
    result = dict(tag=tag, exit=code, lines=[], buildings=[], paths={})
    for line in text.splitlines():
        if "RTS_SKIRMISH_MAP" in line and " path " not in line:
            result["lines"].append(line.split("RTS_SKIRMISH_MAP", 1)[1].strip())
        m = re.search(r"SKIRMISH_CONSTRUCTION_COMPLETE player=(\d+) building=(\S+) location=V\(X=([-\d.]+), Y=([-\d.]+)", line)
        if m:
            ym = re.search(r"yaw=([-\d.]+)", line)
            result["buildings"].append(dict(player=int(m[1]), building=m[2], x=float(m[3]), y=float(m[4]),
                                            yaw=float(ym[1]) if ym else None))
        m = re.search(r"RTS_SKIRMISH_MAP path name=(\S+) kind=(\S+)(.*?)pts=(.*)$", line)
        if m:
            meta = dict(re.findall(r"(\w+)=([-\d.]+)", m[3]))
            pts = [[float(v) for v in p.split(",")] for p in m[4].split()]
            result["paths"]["%s/%s" % (m[1], m[2])] = dict(meta, pts=pts)
    result["passed"] = any(l.startswith("RESULT PASS") for l in result["lines"])
    # r4 (tech): the C++ gate passes on the base-to-base route only; here every infantry route must be found and
    # cross no pipe, and every vehicle route must be found
    # r5: the C++ count flattens every pipe nav box to an axis-aligned line through its AABB, so a diagonal elbow piece
    # is "crossed" by paths passing 4 m outside it. Strict crossings are counted here against the as-built pipe
    # splines (asbuilt.json: one spline per gap-free run). Cross-map routes over ~550 m that are not found hit the
    # project's 2048-node A* cap (DefaultEngine.ini, not per map): listed as warnings, the same-half legs must pass.
    pipes = [a["pts"] for a in json.load(open(ASBUILT)) if "pts" in a and "_Pipe_" in a["label"]]
    issues, warnings = [], []
    for k, p in result["paths"].items():
        name, kind = k.split("/")
        if str(p.get("found", "1")) == "0":
            # r7: the cap bites from ~520 m on routes that cross the centre line (the denser r7 dressing moved it down
            # from ~630 m); a same-half route must always be found
            ends = all_routes().get(name)
            crosses = ends is not None and ends[0] * ends[2] < 0
            if name.startswith(PLANT_ROUTES) and kind == "vehicle_gated":
                pass     # the plant-block routes end beside the wire fence, whose breachable area the gated filter drops
            elif float(p.get("straight", 0)) > (50000.0 if crosses else 1e9):
                warnings.append("%s not found (%.0f m: node cap)" % (k, float(p.get("straight", 0)) / 100.0))
            else:
                issues.append("%s not found" % k)
        elif name.startswith(PLANT_ROUTES) and float(p.get("len", 0)) < 1.2 * float(p.get("straight", 1)):
            issues.append("%s runs through a compound's plant (%.0f of %.0f cm)" % (k, float(p.get("len", 0)), float(p.get("straight", 0))))
        elif kind in ("infantry", "vehicle_gated"):     # r9 (tech): gated tanks prove every gate is wide enough
            hits = spline_crossings(p["pts"], pipes)
            p["spline_crossings"] = len(hits)
            if hits:
                issues.append("%s crosses a pipe at %s" % (k, hits))
    # r8 (tech): the crane must not be raided from the west pocket by crushing the Kran stub itself (crushing into the
    # owner's base first is allowed: that is the base); and a route whose mirror twin disagrees is flagged
    stub = [a["pts"] for a in json.load(open(ASBUILT)) if "pts" in a and "_Pipe_pipe_kran_" in a["label"]]
    for k in ("pocket_to_ramp/vehicle", "pocket_to_ramp_N/vehicle"):
        p = result["paths"].get(k)
        if p and str(p.get("found", "1")) != "0" and spline_crossings(p["pts"], stub):
            issues.append("%s crushes the Kran stub at %s" % (k, spline_crossings(p["pts"], stub)))
    for k, p in result["paths"].items():
        if not k.startswith("S_to_"):
            continue
        name, kind = k[len("S_to_"):].split("/")
        twin_id = name[:-2] + {"_s": "_n", "_n": "_s"}[name[-2:]] if name[-2:] in ("_s", "_n") else name
        twin = result["paths"].get("N_to_%s/%s" % (twin_id, kind))
        if twin is not None and str(p.get("found", "1")) != str(twin.get("found", "1")):
            warnings.append("%s and its mirror twin disagree (found %s vs %s)" % (k, p.get("found", "1"),
                                                                                  twin.get("found", "1")))
        elif twin is not None and str(p.get("found", "1")) == "1" and kind != "vehicle":
            la, lb_ = float(p.get("len", 0) or 0), float(twin.get("len", 0) or 0)
            if la > 0 and lb_ > 0 and abs(la - lb_) > 0.12 * max(la, lb_):     # r9 (tech): twins must be alike
                warnings.append("%s and its mirror twin differ in length (%.0f vs %.0f m)" % (k, la / 100.0, lb_ / 100.0))
    # r9 (tech): the AI's refinery must not stand on a resource node (its site check ignores resources: C++, owner)
    nodes = [(a["x"], a["y"], a["label"]) for a in json.load(open(ASBUILT)) if "_Res_" in a.get("label", "")]
    # r10 (tech): a centre distance of 13 m passed a crystal 0.5 m outside the refinery's rear wall (half-diagonal
    # 16.7 m): the node is now tested against the building's rotated box (1100 x 1250 half) plus 3 m of node radius
    for b in result["buildings"]:
        if "Refinery" not in b["building"]:
            continue
        if b.get("yaw") is None:
            issues.append("AI %s logged no yaw: rebuild the editor with the yaw log" % b["building"])
            continue
        c_, s_ = math.cos(math.radians(b["yaw"])), math.sin(math.radians(b["yaw"]))
        for nx, ny, nl in nodes:
            lx, ly = (nx - b["x"]) * c_ + (ny - b["y"]) * s_, -(nx - b["x"]) * s_ + (ny - b["y"]) * c_
            if abs(lx) < 1100.0 + 300.0 and abs(ly) < 1250.0 + 300.0:
                issues.append("AI %s at (%d, %d) yaw %.0f covers %s (local %.1f, %.1f m)" % (
                    b["building"], b["x"], b["y"], b["yaw"], nl, lx / 100.0, ly / 100.0))
        # r10 (tech): the site's overlap query ignores destructible props (C++ gap, owner's call): a home refinery stood
        # against the road-gap steel tower. Props count with half their smaller bounds extent as radius, +2.6 m spacing
        for a_ in json.load(open(ASBUILT)):
            if not a_.get("label", "").startswith("LB_Dress_") or "ex" not in a_:
                continue
            if math.hypot(a_["bx"] - a_["x"], a_["by"] - a_["y"]) > 1500.0:
                continue       # bounds reaching back to the world origin (a component left at 0,0): no footprint to test
            r_ = min(0.5 * min(a_["ex"], a_["ey"]), 600.0)
            lx, ly = (a_["x"] - b["x"]) * c_ + (a_["y"] - b["y"]) * s_, -(a_["x"] - b["x"]) * s_ + (a_["y"] - b["y"]) * c_
            if abs(lx) < 1100.0 + 260.0 + r_ and abs(ly) < 1250.0 + 260.0 + r_:
                issues.append("AI %s at (%d, %d) yaw %.0f stands against %s (local %.1f, %.1f m)" % (
                    b["building"], b["x"], b["y"], b["yaw"], a_["label"], lx / 100.0, ly / 100.0))
    # r10 (tech): a tank barred from the pipes needing far more than infantry means a gap only infantry fit through
    for k, p in result["paths"].items():
        name, kind = k.split("/")
        inf = result["paths"].get(name + "/infantry")
        if kind != "vehicle_gated" or inf is None or str(p.get("found", "1")) != "1" or str(inf.get("found", "1")) != "1":
            continue
        lg, li = float(p.get("len", 0) or 0), float(inf.get("len", 0) or 0)
        if li > 0 and lg > 1.2 * li:
            warnings.append("%s needs %.2fx the infantry route (%.0f vs %.0f m): an infantry-only slit?" % (
                k, lg / li, lg / 100.0, li / 100.0))
    result["issues"] = issues
    result["warnings"] = warnings
    result["strict_pass"] = result["passed"] and not issues
    json.dump(result, open(OUT + "smoke_%s.json" % tag, "w"), indent=1)
    json.dump(result, open(OUT + "smoke_latest.json", "w"), indent=1)
    print("exit", code, "PASS" if result["passed"] else "FAIL", "| strict", "PASS" if result["strict_pass"] else
          "FAIL %s" % result["issues"], "| warnings %s" % result["warnings"])
    for l in result["lines"]:
        if not l.startswith("P2 buildings=0"):
            print(" ", l)
    for b in result["buildings"]:
        print("  built", b["building"], int(b["x"]), int(b["y"]))
    for k, p in result["paths"].items():
        print("  path %-26s found=%s straight=%s len=%s crossings=%s" % (
            k, p.get("found", "1"), p.get("straight", "-"), p.get("len", "-"), p.get("pipe_crossings", "-")))


if __name__ == "__main__":
    run(sys.argv[1] if len(sys.argv) > 1 else "latest")
