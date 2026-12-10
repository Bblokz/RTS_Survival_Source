"""Run the headless -SkirmishMapSmoke test on SK_Spreeinsel and judge it here (lb_smoke.py, trimmed).

    python spi_smoke.py <tag>

The C++ RESULT line needs pipelines (Leitungsbruch's) and so always says FAIL on a pipeless map: this script judges
from the route lines and the AI's progress lines instead. Writes Saved/SkirmishMaps/Spreeinsel/smoke/smoke_<tag>.json.
Every hand route is also run turned round (x, y) -> (-x, -y) as <name>_N: the map is a 180 degree rotation.
"""
import json
import math
import os
import re
import subprocess
import sys

ENGINE = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
PROJECT = "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject"
MAP = "/Game/RTS_Survival/Maps/Skirmish/SK_Spreeinsel"
ROOT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Spreeinsel/"
OUT = ROOT + "smoke/"
HQ_S = (-21000, -9000)

# south-half routes (x north, y east, cm); "foot" routes cross a footbridge: infantry direct, vehicles must detour
ROUTES = {
    "base_to_island": (-21000, -9000, -1500, -4200),
    "base_to_quay": (-21000, -9000, -8500, 20500),
    "base_to_mine_floor": (-21000, -9000, -20000, 20500),
    "base_to_graves": (-21000, -9000, -13300, -14800),
    "base_to_tram_depot": (-21000, -9000, -15500, -21500),
    "base_to_crater": (-21000, -9000, -17000, 11500),
    "rail_flank": (-14000, -24000, 9000, -24000),           # over the own rail bridge onto the enemy bank
    "foot_cross": (-8000, 3700, -2000, 3400),               # over the footbridge: tanks must go round
    "island_to_enemy_bank": (0, 3000, 9000, 5000),          # island over the enemy road bridge
    "base_to_base": (-21000, -9000, 21000, 9000),
    "base_to_terraces": (-21000, -9000, -26125, 11900),     # r7: into the SE town's back streets
    "terrace_backstreet": (-29000, 5900, -15500, 5900),     # r7: along bs_q1 past the fenced gardens
    "depot_ladder": (-6000, -23400, -20000, -26900),        # r7: from the S-Bahn crossing down the depot sidings
    "flank_road": (-17500, -16500, -3000, -23300),          # r7: along the flank road beside the rail to the bridge
    "ramp_rail_n": (4100, 29000, 925, 28000),               # r8: canal-road ramps beside the rail crossing (top centre)
    "ramp_rail_s": (-7900, 29000, -5350, 28000),
    "ramp_fork_n": (3013, 17031, 1200, 16462),              # r8: small ramps at the fork
    "ramp_fork_s_long": (-5544, 16059, -3736, 15672),
    "ramp_fork_s_small": (-6130, 13512, -4245, 13011),
}


def all_routes():
    routes = dict(ROUTES)
    for k, (x0, y0, x1, y1) in ROUTES.items():
        routes[k + "_N"] = (-x0, -y0, -x1, -y1)
    lay = json.load(open(ROOT + "terrain/SPI_layout.json"))
    for f in lay["features"]:
        if f["kind"] in ("resource", "capture") and f["points"] and f["id"] != "hq":
            x, y = f["points"][0]
            for tag, (sx, sy) in (("S_to_", HQ_S), ("N_to_", (-HQ_S[0], -HQ_S[1]))):
                d = math.hypot(sx - x, sy - y) or 1.0
                short = 1000.0 if f["kind"] == "capture" else 700.0     # a node / capture blocks the nav at its centre
                routes[tag + f["id"]] = (sx, sy, round(x + short * (sx - x) / d), round(y + short * (sy - y) / d))
    return routes


def run(tag):
    os.makedirs(OUT, exist_ok=True)
    log = OUT + "smoke_%s.log" % tag
    routes = all_routes()
    spec = ";".join("%s:%d,%d,%d,%d" % ((k,) + tuple(v)) for k, v in routes.items())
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
            pts = [[float(v) for v in p.split(",")] for p in m[4].split()]
            result["paths"]["%s/%s" % (m[1], m[2])] = dict(meta, pts=pts)
    issues, warnings = [], []
    def found(key):
        q = result["paths"].get(key)
        return q is not None and str(q.get("found", "1")) == "1"

    for k, p in result["paths"].items():
        name, kind = k.split("/")
        if str(p.get("found", "1")) == "0":
            ends = routes.get(name)
            if ends and ends[0] * ends[2] < 0 and float(p.get("straight", 0)) > 50000.0:
                warnings.append("%s not found (%.0f m: node cap)" % (k, float(p.get("straight", 0)) / 100.0))
                continue
            # r2: a long cross-half query to a far-corner target returns a partial path once it passes
            # DefaultMaxSearchNodes (2048). It is only a node cap if the target is proven reachable in two legs:
            # base to base (same kind) and the target's own HQ to it.
            if name[:5] in ("N_to_", "S_to_") and name[-2:] in ("_s", "_n"):
                own = ("S_to_" if name.endswith("_s") else "N_to_") + name[5:]
                b2b = "base_to_base" if name.startswith("N_to_") else "base_to_base_N"
                if found("%s/%s" % (own, kind)) and found("%s/%s" % (b2b, kind)) and                         float(p.get("straight", 0)) > 30000.0:
                    warnings.append("%s not found (%.0f m: node cap; reachable via %s + %s)" % (
                        k, float(p.get("straight", 0)) / 100.0, b2b, own))
                    continue
            issues.append("%s not found" % k)
    for base in ("foot_cross", "foot_cross_N"):
        inf, veh = result["paths"].get(base + "/infantry"), result["paths"].get(base + "/vehicle")
        if inf and veh and str(veh.get("found", "1")) == "1" and str(inf.get("found", "1")) == "1":
            li, lv = float(inf.get("len", 0) or 0), float(veh.get("len", 0) or 0)
            if lv < 1.5 * li:
                issues.append("%s: vehicles cross the footbridge (%.0f vs %.0f m)" % (base, lv / 100, li / 100))
    for k, p in result["paths"].items():
        if not k.startswith("S_to_"):
            continue
        name, kind = k[len("S_to_"):].split("/")
        twin_id = name[:-2] + {"_s": "_n", "_n": "_s"}[name[-2:]] if name[-2:] in ("_s", "_n") else name
        twin = result["paths"].get("N_to_%s/%s" % (twin_id, kind))
        if twin is not None and str(p.get("found", "1")) == "1" and str(twin.get("found", "1")) == "1":
            la, lb_ = float(p.get("len", 0) or 0), float(twin.get("len", 0) or 0)
            if la > 0 and lb_ > 0 and abs(la - lb_) > 0.12 * max(la, lb_):
                warnings.append("%s and its twin differ in length (%.0f vs %.0f m)" % (k, la / 100.0, lb_ / 100.0))
    # AI progress: buildings by player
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
    result["issues"], result["warnings"] = issues, warnings
    result["strict_pass"] = not issues
    json.dump(result, open(OUT + "smoke_%s.json" % tag, "w"), indent=1)
    print("exit", code, "| strict", "PASS" if not issues else "FAIL %s" % issues, "| warnings %s" % warnings)
    for l in result["lines"]:
        print(" ", l[:220])
    for b in result["buildings"]:
        print("  built p%d %s %d %d" % (b["player"], b["building"], b["x"], b["y"]))
    for k, p in result["paths"].items():
        print("  path %-30s found=%s straight=%s len=%s" % (k, p.get("found", "1"), p.get("straight", "-"),
                                                           p.get("len", "-")))


def rejudge(tag):
    """Re-judge an existing smoke log without running the engine (the parse + checks only)."""
    global subprocess
    class _NoRun:
        DEVNULL = None
        @staticmethod
        def call(*a, **k):
            return 0
    subprocess = _NoRun
    run(tag)


if __name__ == "__main__":
    if len(sys.argv) > 2 and sys.argv[2] == "--rejudge":
        rejudge(sys.argv[1])
        sys.exit(0)
    run(sys.argv[1] if len(sys.argv) > 1 else "latest")
