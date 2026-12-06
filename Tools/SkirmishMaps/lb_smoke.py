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
    "ostwerk_cross": (-22500, 18300, -12000, 18300),     # r4: start moved off a claw scree rock
    "base_to_bunker": (-29000, -500, -21000, -20000),    # r7: the 37 mm bunker inside its owner's wall
    "base_to_n_flank": (-29000, -500, 18000, 12500),     # raid leg 1: south base -> north flank passage
    "gap_to_rich_n": (18000, 12500, 22000, 7800),     # north flank passage -> north rich field
    # round 3: the Westwerk gap opens the Kran pocket to raids down the west lane
    "west_gap_to_kran": (-12000, -21500, -31000, -19500),
    "pump_rdx": (-29000, -500, 0, 17300),                # south base to the new Pumpwerk radixite
    # r6: the Kran stub walls the ramp corridor off from the west pocket; the pocket joins the base via gap_base
    "pocket_to_ramp": (-25000, -14000, -30600, -13700),   # must detour: gap_base -> base -> Kran gate
    "base_gap": (-24000, -6500, -24000, -12500),          # through the new base-pipe gap
}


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
            result["buildings"].append(dict(player=int(m[1]), building=m[2], x=float(m[3]), y=float(m[4])))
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
            if float(p.get("straight", 0)) > (50000.0 if crosses else 1e9):
                warnings.append("%s not found (%.0f m: node cap)" % (k, float(p.get("straight", 0)) / 100.0))
            else:
                issues.append("%s not found" % k)
        elif kind == "infantry":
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
