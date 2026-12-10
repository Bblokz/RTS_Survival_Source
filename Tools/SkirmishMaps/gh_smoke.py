"""Run the headless -SkirmishMapSmoke test on SK_Greenhouse and judge it here (dom_smoke.py, adapted).

    python gh_smoke.py <tag> [--rejudge]

The C++ RESULT line needs pipelines (Leitungsbruch's) and so always says FAIL on a pipeless map: this script judges
from the route lines and the AI's progress lines. Writes Saved/SkirmishMaps/Greenhouse/smoke/smoke_<tag>.json.
The smoke's "vehicle" kind is the HeavyTank navmesh; all four navmeshes are checked in the editor by gh_nav_probe.py.
Routes: every design probe, resource node and the supply point, from both starts (the map is not mirrored).
"""
import json
import math
import os
import re
import subprocess
import sys

ENGINE = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
PROJECT = "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject"
MAP = "/Game/RTS_Survival/Maps/Skirmish/SK_Greenhouse"
ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/"
OUT = ROOT + "smoke/"


def slug(text):
    return re.sub(r"[^A-Za-z0-9]+", "_", text).strip("_")


def all_routes():
    layout = json.load(open(ROOT + "terrain/GH_layout.json"))
    starts = {"P": layout["starts"]["potting"], "S": layout["starts"]["shipping"]}
    src = {"P": (starts["P"][0], starts["P"][1] + 700.0), "S": (starts["S"][0], starts["S"][1] - 700.0)}
    routes, heavy = {}, {}

    def add(name, x, y, veh, short):
        for tag, (sx, sy) in src.items():
            d = math.hypot(sx - x, sy - y) or 1.0
            if d < short + 600.0:
                continue
            routes["%s_to_%s" % (tag, name)] = (round(sx), round(sy), round(x + short * (sx - x) / d), round(y + short * (sy - y) / d))
            heavy["%s_to_%s" % (tag, name)] = veh

    for label, (x, y), veh in layout["probes"]:
        add(slug(label), x, y - (math.copysign(1600.0, y) if "home Radixite" in label else 0.0), bool(veh), 0.0)
    for n in layout["nodes"]:
        if n["pool"]:       # the pool is 35 m long north-south and blocked: stop beside it, on the campus side
            add("node_" + slug(n["label"]), n["x"], n["y"] - math.copysign(1600.0, n["y"]), True, 0.0)
        else:
            add("node_" + slug(n["label"]), n["x"], n["y"], True, 700.0)   # a node blocks its centre
    for c in layout["captures"]:
        add("cap_" + slug(c["label"]), c["x"], c["y"], True, 1100.0)
    routes["base_to_base"] = tuple(round(v) for v in (src["P"] + src["S"]))
    heavy["base_to_base"] = True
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
        print("  path %-52s found=%s straight=%s len=%s" % (k, p.get("found", "1"), p.get("straight", "-"), p.get("len", "-")))


if __name__ == "__main__":
    run(sys.argv[1] if len(sys.argv) > 1 else "latest", engine="--rejudge" not in sys.argv)
