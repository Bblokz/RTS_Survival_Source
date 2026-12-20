"""Join the two independent Berlin logs. Fail closed on missing, stale or incomplete observations."""
import argparse
import math
import re
import sys
from collections import defaultdict
from pathlib import Path

# Same nearest-rank limits as compare_net_smoke_scale and health rounding as compare_coop_load.
LIMIT_CM = {"v": 50, "s": 60, "b": 50}
CLOCK_MS = 200
# The guest builds one unseen soldier a frame, so the first seconds lack soldiers. Everything else must already match.
FILLING = set("released opening vote1 vote2 skip arrival orders hq1 hq2".split())
IN_FLIGHT = 2
BASE = "released opening vote1 vote2 skip arrival orders hq1 hq2 build1 build2 harvest patrol quiet".split()
ALARM = "alarm reichstag war waves".split()
CASES = {"Opening": [], "Alarm": ALARM, "Grants": ["grants"], "Supply": ["supply"],
         "Relay": ["relay"], "Loss": ["one_hq", "loss"], "Return": ["return"], "Win": ALARM + ["win"],
         "Full": ["grants", "supply"] + ALARM + ["relay"]}
HOST_ONLY = {"quiet", "harvest", "waves", "handoff", "kills", "delivery",
             "force1", "force2", "wallet1", "wallet2", "gather1", "gather2"}
SHARED = {"released": ("hash",), "opening": ("start",), "vote2": ("skip",),
          "alarm": ("at",), "reichstag": ("start",), "relay": ("owner", "palette", "material"),
          "grants": ("cellar", "crash"), "supply": ("generation",), "cleared": ("waves",),
          "return": ("generation",)}
MARKER = re.compile(r"RTS_NET_SMOKE BERLIN(_STATE|_UNIT)? ")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def parse(lines, side, case, run=None):
    checks, states, units = {}, {}, defaultdict(dict)
    unnumbered = defaultdict(int)
    loopback = False
    for line in lines:
        if "RTS_NET_SMOKE BERLIN_JOIN " in line:
            require(side == "guest" and re.search(r"route=127\.0\.0\.1:[1-9]\d*\s*$", line), "incorrect join route")
            loopback = True
        require("RTS_NET resume unit refused" not in line, f"{side} could not restore a unit: {line.strip()}")
        require(not re.search(r"Fatal error:|Assertion failed:|Ensure condition failed:", line), line.strip())
        match = MARKER.search(line)
        if not match:
            continue
        fields = line[match.end():].split()
        row = dict(token.split("=", 1) for token in fields)
        require(len(fields) == len(row), f"{side} duplicate field")
        if match[1] == "_UNIT":
            group = units[row["step"]]
            key = int(row["key"])
            # A unit sampled in the instant it spawned has no number yet. Allowed only while the map fills.
            if key == 0 and row["step"] in FILLING:
                unnumbered[row["step"]] += 1
                continue
            require(key > 0 and key not in group, f"{side} invalid or repeated unit {key}")
            group[key] = row
        elif match[1] == "_STATE":
            step = row["step"]
            require(step not in states, f"{side} duplicate snapshot {step}")
            states[step] = row
        elif "check" in row:
            name = row["check"]
            run = run or row["run"]
            require(row["side"] == side and row["case"] == case and row["run"] == run,
                    f"{side} wrong run, case or role at {name}")
            require(row["result"] == "PASS" and name not in checks, f"{side} {name} failed or repeated {row}")
            checks[name] = row
    require(checks and list(checks)[-1] == "complete", f"{side} incomplete run, observed {list(checks)}")
    require(side == "host" or loopback, "missing loopback LAN join")
    steps = BASE + CASES[case]
    require(list(states) == steps and set(units) <= set(steps), f"{side} expected {steps}, got {list(states)}")
    for step, count in unnumbered.items():
        states[step]["units"] = str(int(states[step]["units"]) - count)
    for seat in "12":
        step = "build" + seat
        actor = int(checks.get(step, {}).get("actor", "0"))
        row = units[step].get(actor)
        require(row and row["kind"] == "b" and row["owner"] == seat, f"{side} missing platform {seat}")
    return checks, states, units


def events(host, guest, steps):
    expected = set(steps) - {"orders"} | {"submitted", "own", "foreign", "complete"}
    expected.update("wallet1 wallet2 force1 force2 gather1 gather2".split())
    if "alarm" in steps:
        expected.update(("siren", "handoff"))
    if "win" in steps:
        expected.update(("cleared", "kills"))
    if "grants" in steps:
        expected.add("delivery")
    if "supply" in steps:
        expected.update(f"truck{i}" for i in range(1, 5))
    require(expected <= host.keys(), f"missing host {sorted(expected - host.keys())}")
    require(expected - HOST_ONLY <= guest.keys(), f"missing guest {sorted(expected - HOST_ONLY - guest.keys())}")
    require(not HOST_ONLY.intersection(guest), "guest produced host-only evidence")
    require(host["released"]["run"] == guest["released"]["run"], "run mismatch")
    require(re.fullmatch(r"[a-fA-F0-9]{64}", host["released"]["hash"]), "invalid frozen setup")
    for name in expected - HOST_ONLY:
        for field in SHARED.get(name, ()):
            require(host[name][field] == guest[name][field], f"{name} {field} mismatch")
    for name in ("opening", "skip"):
        require(abs(int(host[name]["at"]) - int(guest[name]["at"])) <= CLOCK_MS, f"{name} skew")
    for peer in (host, guest):
        start, first, skip, end = [int(peer[name][field]) for name, field in
                                   (("opening", "at"), ("vote1", "at"), ("vote2", "skip"), ("skip", "at"))]
        require(0 <= start - int(peer["opening"]["start"]) <= CLOCK_MS and start < first < skip <= end
                and end - skip <= CLOCK_MS, "invalid film or skip timing")
        require(peer["own"]["accepted"] == "1" and peer["foreign"]["accepted"] == "0"
                and peer["own"]["reason"] == "0" and peer["foreign"]["reason"] == "3"
                and peer["own"]["id"] != peer["foreign"]["id"], "order acceptance")
        require(int(peer["patrol"]["count"]) > 0, "no patrols")
    for seat in "12":
        require(host["build" + seat]["actor"] == guest["build" + seat]["actor"], f"platform identity {seat}")
        for peer, local in ((host, seat == "1"), (guest, seat == "2")):
            hq = peer["hq" + seat]
            build = peer["build" + seat]
            require(hq.get("owner") == seat and hq.get("local") == str(int(local)), f"HQ {seat}")
            require(build.get("owner") == build.get("parent") == seat and build.get("built") == "1"
                    and build.get("slot") == "0", f"platform {seat}")
            request = build.get("request", "")
            require(request.isdecimal() and (int(request) > 0) == local
                    and request not in (peer["own"]["id"], peer["foreign"]["id"]), f"issuer {seat}")
        require(host["wallet" + seat]["resources"] == "600,200,100"
                and int(host["force" + seat]["units"]) in (8, 9)
                and host["gather" + seat]["loaded"] == "2", f"arrival {seat}")
    require(min(int(host["quiet"][field]) for field in ("built", "trained")) > 0, "quiet production")
    if "alarm" in steps:
        require(int(host["handoff"]["adopted"]) == int(host["handoff"]["survivors"]) > 0
                and int(host["waves"]["ground"]) > 0, "incomplete handoff or waves")
    if "relay" in steps:
        require(host["relay"]["owner"] == "2" and host["relay"]["palette"] == "2"
                and host["relay"]["material"], "wrong flag")
    if "win" in steps:
        require(int(host["kills"]["count"]) > 0 and int(host["kills"]["defeated"]) > 0
                and int(host["cleared"]["waves"]) > 0, "no waves cleared")
    if "grants" in steps:
        require(host["delivery"]["burrowers"] == host["delivery"]["jager"] == "1", "reward multiplicity")
    if "supply" in steps:
        for index, owner in enumerate("2121", 1):
            name = f"truck{index}"
            require(host[name]["owner"] == guest[name]["owner"] == owner
                    and host[name]["trip"] == guest[name]["trip"], f"truck {index}")
            if index > 1:
                require(int(host[name]["trip"]) == int(host[f"truck{index-1}"]["trip"]) + 1, "trip gap")


def snapshot(step, left, right, host, guest):
    for field in ("revision", "digest", "rows", "objectives", "plates", "patrol"):
        require(int(left[field]) == int(right[field]), f"{field} {left[field]}/{right[field]}")
    require(int(left["revision"]) > 0 and int(left["rows"]) > int(left["plates"]) >= 16, "incomplete mission")
    require(abs(float(left["t"]) - float(right["t"])) <= CLOCK_MS / 1000, "sample clock skew")
    require(len(host) == int(left["units"]) and len(guest) == int(right["units"]), "unit count mismatch")
    missing, extra = host.keys() - guest.keys(), guest.keys() - host.keys()
    if step in FILLING:
        kinds = sum(host[key]["kind"] != "s" for key in missing)
        require(kinds <= IN_FLIGHT and len(extra) <= IN_FLIGHT, f"late vehicles or buildings {kinds}, guest only {len(extra)}")
    else:
        require(not missing and not extra, f"unit set mismatch, missing {len(missing)}, guest only {len(extra)}")
    if step == "patrol":
        require(int(left["patrol"]) > 0, "no live patrols")
    counts, totals, copies, errors = [0]*3, [0.0]*3, [0.0]*3, defaultdict(list)
    for key in host.keys() & guest.keys():
        unit, remote = host[key], guest[key]
        owner, kind = int(unit["owner"]), unit["kind"]
        require(owner in (1, 2, 3) and kind in LIMIT_CM and remote["owner"] == unit["owner"]
                and remote["kind"] == kind, f"owner or kind for {key}")
        hp, copy = float(unit["hp"]), float(remote["hp"])
        require(min(hp, copy) >= 0 and abs(hp-copy) <= 1, f"HP {key} {hp}/{copy}")
        counts[owner-1] += 1
        totals[owner-1] += hp
        copies[owner-1] += copy
        distance = math.dist([float(unit[a]) for a in "xyz"], [float(remote[a]) for a in "xyz"])
        require(math.isfinite(distance), f"nonfinite position {key}")
        errors[kind].append(distance)
    if step in ("arrival", "orders", "hq1", "hq2", "build1", "build2", "harvest", "patrol", "quiet"):
        require(all(counts) and errors["s"] and errors["v"], "empty owner or unit kind")
    p95 = {kind: sorted(values)[math.ceil(.95*len(values))-1] for kind, values in errors.items() if values}
    require(all(value <= LIMIT_CM[kind] for kind, value in p95.items()), f"p95 cm {p95}")
    return (" ".join(f"{n}/{hp:.0f}/{copy:.0f}" for n, hp, copy in zip(counts, totals, copies))
            + "   " + " ".join(f"{kind}={value:.1f}" for kind, value in sorted(p95.items()))
            + (f"   soldiers on the way {len(missing)}" if missing else ""))


def compare(host_lines, guest_lines, case, run=None):
    host, left, units = parse(host_lines, "host", case, run)
    guest, right, replicas = parse(guest_lines, "guest", case, run)
    events(host, guest, left)
    print("step         result  units/hostHP/guestHP by owner 1 2 3     p95 cm")
    failures = []
    for step in left:
        try:
            detail = snapshot(step, left[step], right[step], units[step], replicas[step])
            print(f"{step:12} PASS    {detail}")
        except ValueError as error:
            print(f"{step:12} FAIL    {error}")
            failures.append(step)
    require(not failures, f"diverged at {failures}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path)
    parser.add_argument("guest", type=Path)
    parser.add_argument("--case", choices=CASES, default="Full")
    parser.add_argument("--run")
    args = parser.parse_args()
    try:
        with args.host.open(encoding="utf-8-sig", errors="replace") as host, \
                args.guest.open(encoding="utf-8-sig", errors="replace") as guest:
            compare(host, guest, args.case, args.run)
    except (ValueError, KeyError, OSError, OverflowError) as error:
        print(f"Berlin {args.case} FAIL {error}", file=sys.stderr)
        return 1
    print(f"Berlin {args.case} PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
