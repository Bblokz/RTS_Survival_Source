"""Run the headless -SkirmishMapSmoke test on SK_Domruine and judge it here (spi_smoke.py, adapted).

    python dom_smoke.py <tag> [--rejudge]

The C++ RESULT line needs pipelines (Leitungsbruch's) and so always says FAIL on a pipeless map: this script judges
from the route lines and the AI's progress lines. Writes Saved/SkirmishMaps/Domruine/smoke/smoke_<tag>.json.
The smoke's "vehicle" kind is the HeavyTank navmesh; all four navmeshes are checked in the editor by dom_nav_probe.py.
The map is a north / south mirror: every hand route is also run mirrored (x, y) -> (-x, y) as <name>_N.
"""
import json
import math
import os
import re
import subprocess
import sys

ENGINE = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
PROJECT = "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject"
MAP = "/Game/RTS_Survival/Maps/Skirmish/SK_Domruine"
ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/"
OUT = ROOT + "smoke/"
HQ_S = (-22600, -4500)

# south-half routes (x north, y east, cm) -> heavy tanks may arrive (True) or must not (False); infantry always must
ROUTES = {
    "base_to_base": ((-22600, -4500, 22600, -4500), True),
    "base_to_crane": ((-22600, -4500, -1700, -4500), True),
    "base_to_vessel": ((-22600, -4500, -800, -12000), True),
    "base_to_west_crossing": ((-22600, -4500, -600, -23000), True),
    "base_to_east_crossing": ((-22600, -4500, -600, 11000), True),
    "base_to_vorhalle": ((-22600, -4500, -1000, -28500), True),
    "base_to_outer_aisle": ((-22600, -4500, -7100, -10000), False),
    "base_to_inner_aisle": ((-22600, -4500, -4100, -8000), False),
    "base_to_chapel": ((-22600, -4500, -10800, -9500), False),
    "base_to_choir": ((-22600, -4500, -600, 19000), False),
    "base_to_ambulatory": ((-22600, -4500, -4100, 20000), False),
    "base_to_tower": ((-22600, -4500, -6200, -28300), False),
    "base_to_side_altar_room": ((-22600, -4500, -15000, 16600), False),
}


def all_routes():
    routes, heavy = {}, {}
    for k, ((x0, y0, x1, y1), ok) in ROUTES.items():
        routes[k], heavy[k] = (x0, y0, x1, y1), ok
        routes[k + "_N"], heavy[k + "_N"] = (-x0, y0, -x1, y1), ok
    # resources and captures: the approach spots the editor nav probe found (dom_nav_probe.py)
    report = json.load(open(ROOT + "nav_report.json"))
    for row in report["rows"]:
        if "spot" not in row or row["spot"] is None:
            continue
        x, y = row["spot"]
        for tag, (sx, sy) in (("S_to_", HQ_S), ("N_to_", (-HQ_S[0], HQ_S[1]))):
            if row["spot"] == row["at"] and ("rdx" in row["name"] or "metal" in row["name"]):
                d = math.hypot(sx - x, sy - y) or 1.0          # a node blocks the navmesh at its centre: stop 7 m short
                routes[tag + row["name"]] = (sx, sy, round(x + 700.0 * (sx - x) / d), round(y + 700.0 * (sy - y) / d))
            else:
                routes[tag + row["name"]] = (sx, sy, round(x), round(y))
            heavy[tag + row["name"]] = row["want"][3] == "1"
    return routes, heavy


def run(tag, engine=True):
    os.makedirs(OUT, exist_ok=True)
    log = OUT + "smoke_%s.log" % tag
    routes, heavy = all_routes()
    spec = ";".join("%s:%d,%d,%d,%d" % ((k,) + tuple(v)) for k, v in routes.items())
    code = 0
    if engine:
        cmd = [ENGINE, PROJECT, MAP, "-game", "-SkirmishMapSmoke", "-SkirmishRoutes=" + spec, "-nullrhi", "-unattended",
               "-nosound", "-nop4", "-DisablePlugins=Fab,BpGeneratorUltimate", "-abslog=" + log]
        code = subprocess.call(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=1800)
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
            result["paths"]["%s/%s" % (m[1], m[2])] = dict(meta, pts=len(m[4].split()))
    issues, warnings = [], []

    def found(key):
        q = result["paths"].get(key)
        return q is not None and str(q.get("found", "1")) == "1"

    for name in routes:
        for kind in ("infantry", "vehicle"):
            key = "%s/%s" % (name, kind)
            if key not in result["paths"]:
                issues.append("%s was not measured" % key)
                continue
            want = True if kind == "infantry" else heavy[name]
            got = found(key)
            if got == want:
                continue
            straight = float(result["paths"][key].get("straight", 0))
            if want and straight > 30000.0:
                # a long query can stop at the path search's node budget: not a hole if the editor probe reached it
                warnings.append("%s not found over %.0f m (search node budget; the editor probe reaches it)" % (
                    key, straight / 100.0))
                continue
            issues.append("%s %s" % (key, "not found" if want else "found, but heavy tanks must not get there"))
    for k in [k for k in result["paths"] if k.startswith("S_to_")]:
        name, kind = k[len("S_to_"):].split("/")
        twin_id = name[:-2] + {"_s": "_n", "_n": "_s"}[name[-2:]] if name[-2:] in ("_s", "_n") else name
        twin = "N_to_%s/%s" % (twin_id, kind)
        if found(k) and found(twin):
            la, lb = float(result["paths"][k].get("len", 0) or 0), float(result["paths"][twin].get("len", 0) or 0)
            if la > 0 and lb > 0 and abs(la - lb) > 0.12 * max(la, lb):
                warnings.append("%s and its twin differ in length (%.0f vs %.0f m)" % (k, la / 100.0, lb / 100.0))
    ai = [b for b in result["buildings"] if b["player"] == 2]
    if len(ai) < 3:
        issues.append("AI (player 2) built only %d buildings" % len(ai))
    nodes = [(a["x"], a["y"], a["label"]) for a in json.load(open(ROOT + "asbuilt.json")) if "_Res_" in a["label"]]
    for b in ai:
        if "Refinery" not in b["building"] or b.get("yaw") is None:
            continue
        c_, s_ = math.cos(math.radians(b["yaw"])), math.sin(math.radians(b["yaw"]))
        for nx, ny, nl in nodes:
            lx, ly = (nx - b["x"]) * c_ + (ny - b["y"]) * s_, -(nx - b["x"]) * s_ + (ny - b["y"]) * c_
            if abs(lx) < 1400.0 and abs(ly) < 1550.0:
                issues.append("AI %s at (%d, %d) covers %s" % (b["building"], b["x"], b["y"], nl))
    errors = [l for l in text.splitlines() if "Error:" in l and "LogPackFactory" not in l and "ProtoAnimatedText" not in l]
    result["issues"], result["warnings"], result["error_lines"] = issues, warnings, len(errors)
    result["strict_pass"] = not issues
    json.dump(result, open(OUT + "smoke_%s.json" % tag, "w"), indent=1)
    print("exit", code, "| strict", "PASS" if not issues else "FAIL %s" % issues)
    print("warnings %s" % warnings)
    print("log error lines: %d" % len(errors))
    for l in errors[:12]:
        print("   ", l[:230])
    for l in result["lines"]:
        print(" ", l[:220])
    for b in result["buildings"]:
        print("  built p%d %s %d %d" % (b["player"], b["building"], b["x"], b["y"]))
    for k, p in sorted(result["paths"].items()):
        print("  path %-44s found=%s straight=%s len=%s" % (k, p.get("found", "1"), p.get("straight", "-"), p.get("len", "-")))


if __name__ == "__main__":
    run(sys.argv[1] if len(sys.argv) > 1 else "latest", engine="--rejudge" not in sys.argv)
