"""Join the two independent Berlin logs. Fail closed on missing, stale or incomplete observations."""
import argparse
import math
import re
import sys
from collections import defaultdict
from pathlib import Path

# Same nearest-rank limits as compare_net_smoke_scale and health rounding as compare_coop_load.
LIMIT_CM = {"v": 50, "s": 60, "b": 50}
# Each peer samples on its first frame past the shared time. Host rows carry velocity (vx vy vz), so positions are
# compared at the guest's sample time; the skew limit only keeps that linear correction short.
CLOCK_MS = 300
# The film starts at a shared host time; the host's first frames after loading are slow, so it may show it late.
FILM_MS = 400
# The film poses from the shared clock (CoopFilmPresenter), so a peer that shows its first frame late only skips the
# first moment; a guest's first frames after loading take longest.
FIRST_FRAME_MS = 600
# The guest builds one unseen soldier a frame, so the first seconds lack soldiers. Everything else must already match.
FILLING = set("released opening vote1 vote2 skip arrival orders hq1 hq2".split())
IN_FLIGHT = 2
# Mission changes the host may commit between its own sample and the guest's (two came 15 ms apart in run 78b6bb73).
COMMITS_BETWEEN = 2
# Soldiers off both cameras move in steps on the host (tick= their movement interval); the guest shows the smooth path.
STEPPED_TICK_S = 0.1
UNSEEN_SOLDIER_CM = 1500
RUN_CM_PER_S = 600
# A soldier the guest just spawned shows the default health until the host's value arrives. Allow one
# such observation while the map fills, or of a soldier the host spawned under 2 s ago (fresh=1, such as a crew leaving
# its wreck), then check its next shared sample.
DEFAULT_SOLDIER_HP = 100.0
# Health reaches the guest a moment after the host. A value the host itself showed in a sample this recent may still be
# on its way, but the unit must be right in its next sample.
RECENT_SAMPLE_S = 2.0
BASE = "released opening vote1 vote2 skip arrival orders hq1 hq2 build1 build2 harvest patrol quiet".split()
ALARM = "alarm reichstag war waves".split()
CASES = {"Opening": [], "Alarm": ALARM, "Grants": ["grants"], "Supply": ["supply"],
         "Relay": ["relay"], "Loss": ["loss"], "Return": ["return"], "Win": ALARM + ["win"],
         "Trains": ALARM + ["relay"],
         "Full": ["grants", "supply"] + ALARM + ["relay"]}
# The guest checks a delivery on its own copies of the granted squads, so "delivery" is reported by both.
HOST_ONLY = {"quiet", "harvest", "waves", "handoff", "kills",
             "force1", "force2", "wallet1", "wallet2", "gather1", "gather2"}
SHARED = {"released": ("hash",), "opening": ("start",), "vote2": ("skip",),
          "alarm": ("at",), "reichstag": ("start",), "relay": ("owner", "palette", "material"),
          "grants": ("cellar", "crash"), "delivery": ("burrowers", "jager"), "supply": ("generation",), "cleared": ("waves",),
          "return": ("generation",)}
MARKER = re.compile(r"RTS_NET_SMOKE BERLIN(_STATE|_UNIT)? ")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def parse(lines, side, case, run=None):
    checks, states, units = {}, {}, defaultdict(dict)
    unnumbered = defaultdict(int)
    loopback = False
    in_menu = False
    point = {}
    for line in lines:
        if "LogLoad: LoadMap: " in line:
            in_menu = "/StartGame/StartGame" in line
        if "RTS_NET_SMOKE BERLIN_JOIN " in line:
            require(side == "guest" and re.search(r"route=127\.0\.0\.1:[1-9]\d*\s*$", line), "incorrect join route")
            loopback = True
        require("RTS_NET resume unit refused" not in line, f"{side} could not restore a unit: {line.strip()}")
        require(not re.search(r"Fatal error:|Assertion failed:", line), line.strip())
        # A guest that drops out waits in the main menu; its faults there are not the co-op match's.
        require(in_menu or not re.search(r"Ensure condition failed:|LogUnrealMath: Error:", line), line.strip())
        if "RTS_NET_SMOKE BERLIN_SUPPLY " in line:
            point = dict(re.findall(r"\b(holder|generation)=(\d+)", line))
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
            if name.startswith("truck"):
                row.update({"point_" + field: value for field, value in point.items()})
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


def truck_owners(host):
    """Who each truck is for: the players take turns, and a new capture starts again with the player who captured
    (FCoopSupplyQueue::Capture). The host logs the point's capture generation and holder before each truck."""
    owners = "2"
    for index in range(2, 5):
        last, row = host[f"truck{index-1}"], host[f"truck{index}"]
        recaptured = row.get("point_generation") != last.get("point_generation")
        owners += row["point_holder"] if recaptured else "12"[owners[-1] == "1"]
    return owners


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
        require(abs(int(host[name]["at"]) - int(guest[name]["at"])) <= FILM_MS, f"{name} skew")
    for peer in (host, guest):
        start, first, skip, end = [int(peer[name][field]) for name, field in
                                   (("opening", "at"), ("vote1", "at"), ("vote2", "skip"), ("skip", "at"))]
        require(0 <= start - int(peer["opening"]["start"]) <= FIRST_FRAME_MS and start < first < skip <= end
                and end - skip <= FILM_MS, "invalid film or skip timing")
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
        for index, owner in enumerate(truck_owners(host), 1):
            name = f"truck{index}"
            require(host[name]["owner"] == guest[name]["owner"] == owner
                    and host[name]["trip"] == guest[name]["trip"], f"truck {index}")
            if index > 1:
                require(int(host[name]["trip"]) == int(host[f"truck{index-1}"]["trip"]) + 1, "trip gap")


def history(lines):
    """Every mission revision the host committed: revision -> (digest, rows)."""
    found = {}
    for line in lines:
        index = line.find("RTS_NET_SMOKE BERLIN_REVISION ")
        if index >= 0:
            row = dict(token.split("=", 1) for token in line[index:].split()[2:])
            found[int(row["revision"])] = (int(row["digest"]), int(row["rows"]))
    return found


def later_health(lines):
    """Health the host logged shortly after its sample, for units hit or healed in between: (step, key) -> hp."""
    found = {}
    for line in lines:
        index = line.find("RTS_NET_SMOKE BERLIN_HEALTH ")
        if index >= 0:
            row = dict(token.split("=", 1) for token in line[index:].split()[2:])
            found[row["step"], row["key"]] = float(row["hp"])
    return found


def recent_health(states, units, previous, step):
    """The host's own health values from its previous sample, if that was taken just before this one."""
    if previous is None or not 0 <= float(states[step]["t"]) - float(states[previous]["t"]) <= RECENT_SAMPLE_S:
        return {}
    return {key: float(unit["hp"]) for key, unit in units[previous].items()}


def mission(left, right, committed, strict):
    """Mission rows and poses travel separately, so a sample can use a nearby host commit.
    A strict sample has no later one to catch a guest that stays behind, so there the guest may only be ahead: the host
    commits about four times a second, also between its own sample and the guest's."""
    host_revision, guest_revision = int(left["revision"]), int(right["revision"])
    if host_revision != guest_revision and (not strict or guest_revision > host_revision):
        require(abs(host_revision - guest_revision) <= COMMITS_BETWEEN
                and committed.get(guest_revision) == (int(right["digest"]), int(right["rows"])),
                f"revision {host_revision}/{guest_revision} not committed by the host")
        if strict:
            for field in ("objectives", "plates", "patrol"):
                require(int(left[field]) == int(right[field]), f"{field} {left[field]}/{right[field]}")
        return
    for field in ("revision", "digest", "rows", "objectives", "plates", "patrol"):
        require(int(left[field]) == int(right[field]), f"{field} {left[field]}/{right[field]}")


class Convergence:
    """Track deferred checks across ordered snapshots of one run."""

    def __init__(self, last_step):
        self.last_step = last_step
        self.pending_fresh = set()
        self.pending_hp = set()
        self.previous_guest = set()
        self.pending_extra = set()
        self.later = {}
        self.recent_hp = {}
        self.behind = set()

    def missing_units(self, step, host, guest):
        # A crew still inside its wreck is hidden; the guest builds a soldier when it is first shown.
        missing = {key for key in host.keys() - guest.keys() if host[key].get("hidden") != "1"}
        # While the opening streams units in, late ones are expected; from the first play step they must be there.
        overdue = self.pending_fresh & missing
        require(step in FILLING or not overdue, f"fresh units still missing {sorted(overdue)}")
        self.pending_fresh = {key for key in missing if host[key].get("fresh") == "1"}
        require(step != self.last_step or not self.pending_fresh,
                f"fresh units missing at final sample {sorted(self.pending_fresh)}")
        return missing - self.pending_fresh

    def guest_only(self, step, host, guest):
        """Units the guest shows before the host numbers them (the host leaves unnumbered fresh units out).
        In play a few may appear between the two samples, which are up to CLOCK_MS apart: the next step must have them."""
        extra = guest.keys() - host.keys()
        overdue = self.pending_extra & extra
        require(not overdue, f"guest-only units never seen on the host {sorted(overdue)}")
        in_flight = step in FILLING or (step != self.last_step and len(extra) <= IN_FLIGHT)
        self.pending_extra = set(extra) if in_flight else set()
        return set() if in_flight else extra

    def check_health(self, step, key, kind, hp, copy, fresh=False):
        if min(hp, copy) >= 0 and abs(hp-copy) <= 1:
            self.pending_hp.discard(key)
            self.behind.discard(key)
            return
        # The guest samples a moment later: it may already show a hit that landed after the host's sample.
        later = self.later.get((step, key))
        if copy >= 0 and later is not None and min(hp, later) - 1 <= copy <= max(hp, later) + 1:
            self.behind.discard(key)
            return
        # Or it still shows what the host had just before its own sample: once, never twice in a row.
        earlier = self.recent_hp.get(key)
        if (copy >= 0 and earlier is not None and step != self.last_step and key not in self.behind
                and min(hp, earlier) - 1 <= copy <= max(hp, earlier) + 1):
            self.behind.add(key)
            return
        arriving = ((step in FILLING or fresh) and step != self.last_step and kind == "s" and copy == DEFAULT_SOLDIER_HP
                    and key not in self.previous_guest and key not in self.pending_hp)
        require(hp >= 0 and arriving, f"HP {key} {hp}/{copy}")
        self.pending_hp.add(key)


def snapshot(step, left, right, host, guest, committed, convergence):
    mission(left, right, committed, strict=step in ("return", convergence.last_step))
    require(int(left["revision"]) > 0 and int(left["rows"]) > int(left["plates"]) >= 16, "incomplete mission")
    require(abs(float(left["t"]) - float(right["t"])) <= CLOCK_MS / 1000, "sample clock skew")
    require(len(host) == int(left["units"]) and len(guest) == int(right["units"]), "unit count mismatch")
    # A unit the host spawned under 2 s before the sample (fresh=1) may not have reached the guest yet.
    missing = convergence.missing_units(step, host, guest)
    extra = convergence.guest_only(step, host, guest)
    if step in FILLING:
        kinds = sum(host[key]["kind"] != "s" for key in missing)
        require(kinds <= IN_FLIGHT, f"late vehicles or buildings {kinds}")
    else:
        require(not missing and not extra, f"unit set mismatch, missing {len(missing)}, guest only {len(extra)}")
    if step == "patrol":
        require(int(left["patrol"]) > 0, "no live patrols")
    counts, totals, copies, errors, seen = [0]*3, [0.0]*3, [0.0]*3, defaultdict(list), set()
    skew = float(right["t"]) - float(left["t"])
    for key in host.keys() & guest.keys():
        unit, remote = host[key], guest[key]
        owner, kind = int(unit["owner"]), unit["kind"]
        # A unit spawned moments ago during the opening may still show its spawn owner; the next step checks it.
        settling = step in FILLING and unit.get("fresh") == "1"
        require(owner in (1, 2, 3) and kind in LIMIT_CM and (remote["owner"] == unit["owner"] or settling)
                and remote["kind"] == kind, f"owner or kind for {key}")
        hp, copy = float(unit["hp"]), float(remote["hp"])
        convergence.check_health(step, key, kind, hp, copy, unit.get("fresh") == "1")
        counts[owner-1] += 1
        totals[owner-1] += hp
        copies[owner-1] += copy
        velocity = [float(unit.get("v" + a, 0)) for a in "xyz"]
        at_guest = [float(unit[a]) + v * skew for a, v in zip("xyz", velocity)]
        distance = math.dist(at_guest, [float(remote[a]) for a in "xyz"])
        require(math.isfinite(distance), f"nonfinite position {key}")
        seen.add(kind)
        tick = float(unit.get("tick", 0))
        # Only where neither camera looks (remote=0): nobody sees these, so only a gross error (a lost or
        # teleported soldier) fails; one the guest sees must match closely.
        if kind == "s" and tick > STEPPED_TICK_S and unit.get("remote") == "0":
            require(distance <= UNSEEN_SOLDIER_CM, f"unseen soldier {key} {distance:.0f}/{UNSEEN_SOLDIER_CM} cm")
            continue
        errors[kind].append(distance)
    if step in ("arrival", "orders", "hq1", "hq2", "build1", "build2", "harvest", "patrol", "quiet"):
        require(all(counts) and {"s", "v"} <= seen, "empty owner or unit kind")
    p95 = {kind: sorted(values)[math.ceil(.95*len(values))-1] for kind, values in errors.items() if values}
    require(all(value <= LIMIT_CM[kind] for kind, value in p95.items()), f"p95 cm {p95}")
    return (" ".join(f"{n}/{hp:.0f}/{copy:.0f}" for n, hp, copy in zip(counts, totals, copies))
            + "   " + " ".join(f"{kind}={value:.1f}" for kind, value in sorted(p95.items()))
            + (f"   soldiers on the way {len(missing)}" if missing else ""))


def compare(host_lines, guest_lines, case, run=None):
    host, left, units = parse(host_lines, "host", case, run)
    guest, right, replicas = parse(guest_lines, "guest", case, run)
    events(host, guest, left)
    committed = history(host_lines)
    print("step         result  units/hostHP/guestHP by owner 1 2 3     p95 cm")
    convergence = Convergence(next(reversed(left)))
    convergence.later = later_health(host_lines)
    failures = []
    previous = None
    for step in left:
        convergence.recent_hp = recent_health(left, units, previous, step)
        previous = step
        try:
            detail = snapshot(step, left[step], right[step], units[step], replicas[step], committed, convergence)
            print(f"{step:12} PASS    {detail}")
        except ValueError as error:
            print(f"{step:12} FAIL    {error}")
            failures.append(step)
        convergence.previous_guest = replicas[step].keys()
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
            compare(host.read().splitlines(), guest.read().splitlines(), args.case, args.run)
    except (ValueError, KeyError, OSError, OverflowError) as error:
        print(f"Berlin {args.case} FAIL {error}", file=sys.stderr)
        return 1
    print(f"Berlin {args.case} PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
