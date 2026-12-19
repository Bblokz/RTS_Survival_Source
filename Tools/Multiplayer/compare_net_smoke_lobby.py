"""Check S2 independently of the S1 barrier rows."""
import math
import re


def require(condition, reason):
    if not condition:
        raise ValueError("Lobby " + reason)


def fields(line):
    return dict(re.findall(r"(\w+)=([^\s]+)", line))


def collect(lines, case, run, side):
    rows = {}
    summaries = []
    release = []
    listening = []
    for line in lines:
        if line.startswith("RESULT "):
            require(line.startswith("RESULT PASS "), "summary")
            summaries.append(fields(line))
        if line.startswith("LOBBY_READY "):
            listening.append(fields(line)["run"])
        if not line.startswith("M3 "):
            continue
        row = fields(line)
        if row.get("stage") != "Lobby":
            if row["check"] == "Release":
                require("DestinationHash" in rows, "early release")
                release.append(row["side"])
            require(case != "LobbyBadHash", "match after rejection")
            continue
        require((row["case"], row["run"], row["side"]) == (case, run, side), "identity")
        require(row["generation"] == row["round"] == "1" and row["tick"] == "0", "generation")
        require(math.isfinite(float(row["host_ms"])) and int(row["sequence"]) == len(rows) + 1, "sequence")
        check = row["check"]
        require(check not in rows, "duplicate " + check)
        require(not release and not summaries, "late lobby sample")
        rows[check] = row["expected"], row["observed"]
    require(len(summaries) == 1, "summary count")
    result = summaries[0]
    require(result["side"] == side and result["run"] == run and result["ensures"] == result["checks_failed"] == "0",
            "result")
    require(listening == ([run] if side == "host" else []), "ready signal")
    require(release == ([] if case == "LobbyBadHash" else [side]), "release")
    return rows


def validate(rows, side, bad):
    remaining = rows.copy()
    order = {key: i for i, key in enumerate(rows)}

    def check(key, target):
        require(remaining.pop(key) == target, key)

    if side == "client":
        check("Search1", ("1", "1"))
        check("Search2", ("1", "1"))
        require(order["Search1"] < order["Search2"] < order["View0"], "search order")
        refusals = ["HostOnly", "HostOnly", "Colour", "Colour", "Stale"]
    else:
        refusals = ["NotReady"]
        denied = [remaining.pop(f"Reject{i}") for i in range(1, 7)]
        reasons = refusals + ["HostOnly", "HostOnly", "Colour", "Colour", "Stale"]
        require(sorted(denied) == sorted(("unchanged", reason) for reason in reasons), "mutation")
    for number, reason in enumerate(refusals, 1):
        check(f"Refusal{number}", ("2", reason))

    previous = None
    for step in range(9):
        key = f"View{step}"
        expected, view = remaining.pop(key)
        values = list(map(int, view.split("-")))
        require(expected == "0" and len(values) == 11, key)
        require(values[:9] == [2 + step, 0, 3, 1 + int(step >= 1), int(step >= 2), 3 if step == 3 else 0,
                               1 + int(step >= 5), 4 if step >= 6 else 2, 1 + int(step >= 7)], key)
        require(values[9] == 19 + int(step == 8), "support card")
        require(values[10] == int(step == 8), "variant")
        if previous:
            require((values[9] != previous[9]) == (step == 8), "cards")
            require(order[f"Both{step-1}"] < order[key], "edit before both ready")
        previous = values
        check(f"Both{step}", ("3", "3"))
        require(order[key] < order[f"Both{step}"], "ready order")
        if step and side == "host":
            check(f"Edit{step}", ("3", "1-1-0" if step <= 4 else "2-0-0"))
            limit, elapsed = remaining.pop(f"Converge{step}")
            require(limit == "2000" and 0 <= float(elapsed) <= 2000, "convergence")
            require(order[f"Edit{step}"] < order[f"Converge{step}"] < order[f"Both{step}"], "ack order")

    check("Channels", ("0", "0"))
    expected, digest = remaining.pop("FrozenHash")
    require(expected == digest and re.fullmatch("[0-9A-F]{64}", digest), "digest")
    require(order["Both8"] < order["FrozenHash"], "freeze order")
    if bad:
        check(f"Refusal{len(refusals)+1}", ("11", "SetupHash"))
        check("Unlocked", ("0", "0"))
        require(order["FrozenHash"] < order[f"Refusal{len(refusals)+1}"] < order["Unlocked"], "unlock order")
    else:
        seat = "1" if side == "host" else "2"
        check("Grant", (seat, seat))
        check("DestinationHash", (digest, digest))
        require(order["FrozenHash"] < order["Grant"] < order["DestinationHash"], "grant order")
        if side == "host":
            check("Travel", ("1", "1"))
            require(order["Grant"] < order["Travel"] < order["DestinationHash"], "travel order")
    require(not remaining, "extra " + str(list(remaining)))
    return digest


def compare_lobby(host, client, case, run):
    require(case in ("Lobby", "LobbyBadHash"), "case")
    left = collect(host, case, run, "host")
    right = collect(client, case, run, "client")
    bad = case == "LobbyBadHash"
    require(validate(left, "host", bad) == validate(right, "client", bad), "different hashes")
    for step in range(9):
        require(left[f"View{step}"] == right[f"View{step}"], "different views")
    return "lobby verified"
