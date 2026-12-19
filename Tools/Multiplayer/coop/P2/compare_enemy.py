"""P2 evidence after compare_net_smoke_m3 has applied S1 and process error gates."""
import re

CUTS = {"CoopQuiet": (470000, 500000), "CoopTransfer": (9000, 30000),
        "CoopPressure": (135000, 165000, 265000), "CoopAlarm": (9000, 165000)}
CASES = tuple(CUTS)
AIR = tuple(f"{name}{seat}" for name in ("Recon", "Strafe", "Bomb", "Fire") for seat in (1, 2))
VARIANTS = AIR + ("Arrival", "Death", "Survivor", "Boundary", "Outside", "Denied", "Contact", "Preview")
COMMON = "phase cause alarm transitions roster".split()


def require(ok, label):
    if not ok:
        raise ValueError(f"P2 {label}")


def parse(line):
    tokens = re.findall(r"(\w+)=([^\s]+)", line)
    require(len(dict(tokens)) == len(tokens), "duplicate field")
    return dict(tokens)


def rows(lines, side, case, run):
    samples = []
    released = finished = False
    results = 0
    for line in lines:
        require(not re.search(r"Fatal error:|Unhandled Exception|Assertion failed:|Ensure condition failed|TIMEOUT", line),
                "process failure")
        if line.startswith("M3 ") and parse(line).get("check") == "Release":
            released = True
        if line.startswith("RESULT "):
            result = parse(line)
            results += 1
            require(line.startswith("RESULT PASS ") and result["run"] == run and result["side"] == side
                    and result["ensures"] == result["checks_failed"] == "0", "summary")
            finished = True
        if not line.startswith("P2 "):
            continue
        require(released and not finished, "outside simulation")
        row = parse(line)
        require((row["case"], row["run"], row["side"], row["check"]) == (case, run, side, "Enemy"), "identity")
        require(row["round"] == row["generation"] == "1", "generation")
        require(int(row["sequence"]) == len(samples) + 1 and int(row["tick"]) > 0, "sequence")
        require(row["early"] == row["errors"] == "0", "early or errors")
        require(int(row["controllers"]) == int(side == "host"), "controller")
        require(int(row["gameplay"]) > 0 if side == "host" else row["gameplay"] == "0", "authority")
        require(int(row["roster"]) > 0, "empty roster")
        if samples:
            require(int(row["tick"]) > int(samples[-1]["tick"]), "tick")
        samples.append(row)
    require(results == 1, "summary count")
    require(tuple(int(row["ms"]) for row in samples) == CUTS[case], "cuts")
    return samples


def expect(row, **values):
    for key, value in values.items():
        require(int(row[key]) == value, f"{key} observed={row[key]} expected={value}")


def compare_enemy(host, client, case, run, loss=False):
    require(case in CASES, "case")
    left = rows(host, "host", case, run)
    right = rows(client, "client", case, run)
    variant = left[0]["variant"]
    require(variant in (VARIANTS if case == "CoopAlarm" else ("Default",)), "variant")
    for authority, replica in zip(left, right):
        require(authority["variant"] == replica["variant"] == variant, "variant mismatch")
        require(all(authority[key] == replica[key] for key in COMMON), "replica")
        expect(authority, duplicate=0, late=0, attacks=0, overflow=0, after=0, freeze=0)
    first, last = left[0], left[-1]
    if case != "CoopPressure":
        expect(first, phase=0, alarm=0, cause=0, transitions=0)
    if case == "CoopQuiet":
        expect(first, outbound=0, check1=0, check2=0)
        expect(last, phase=0, cause=0, alarm=0, transitions=0, outbound=0, check1=1, check2=1)
        require(480000 <= int(last["check_ms"]) <= 480017, "check timing")
        require(min(int(last["trained"]), int(last["built"])) > 0, "economy")
    elif case == "CoopPressure":
        for row in left:
            expect(row, phase=2, transitions=1, cause=3)
            require(10000 <= int(row["alarm"]) <= 10017, "attack origin")
        expect(first, planes=60, wave=132, first=88, second=104, pending=16, followups=0)
        expect(left[1], pending=0, followups=1, wave=148)
        expect(last, pending=0, followups=1, leaks=0, first=0, second=0)
    elif case == "CoopTransfer":
        expect(last, phase=2, cause=3, transitions=1)
        require(int(last["survivors"]) >= 6 and last["survivors"] == last["adopted"], "survivors")
        require(10000 <= int(last["alarm"]) <= 10017, "freeze origin")
    elif variant in ("Death", "Outside", "Denied", "Contact", "Preview"):
        expect(last, phase=0, cause=0, alarm=0, transitions=0)
    else:
        cause, earliest, latest = {"Arrival": (1, 15000, 15017),
                                   "Survivor": (2, 160000, 161017)}.get(variant, (3, 10000, 10017))
        expect(last, phase=2, cause=cause, transitions=1)
        require(earliest <= int(last["alarm"]) <= latest, "discovery time")
    return f"P2 case={case} variant={variant} matched={len(left)}"
