"""Check matched P4 observations. The third column is case-specific, never a pass flag."""
import argparse
import re
from pathlib import Path

CASES = {
    "CoopPlayers": "Release GuestBase OpeningSkip HostBase Roster Wallet Harvest Redeploy Summary".split(),
    "CoopSupply": "Release GuestCapture AlliedJoin AlliedReplace Stall Capture Load2 Load1 Again2 Again1 Credits Death Recapture Missing OneShot Summary".split(),
    "CoopFilms": "Release Start1 Short1 First1 Duplicate1 Both1 End1 Start2 Short2 First2 Duplicate2 Both2 End2 Start3 Short3 First3 Duplicate3 Both3 End3 Summary".split(),
    "CoopFilmResume": "Release OneVote FreezeVote RestoreVote BayLoad FreezeBay RestoreBay Committed FreezeSkip RestoreSkip Continuation Summary".split(),
    "CoopFilmEnd": "Release OneVote FreezeVote EndWait Natural Handback Summary".split(),
    "CoopFilmTimeout": "Release OneVote FreezeVote Timeout Natural Handback Summary".split(),
}
FACTS = {
    # Release error, pre-release commands, early actors
    "Release": (0, 0, 0),
    # Deployed mask, grant count, setup failures
    "GuestBase": (2, 1, 0), "HostBase": (3, 2, 0),
    # HQs, harvesters, wrong classes or owners
    "Roster": (2, 4, 0), "Wallet": (600, 200, 100),
    "Harvest": (2, 2, 0), "OpeningSkip": (3, 1, 0), "Redeploy": (2, 0, 0),
    # Representative, allied stalls, progress in basis points
    "GuestCapture": (2, 0, None), "AlliedJoin": (2, 0, None), "AlliedReplace": (2, 0, None),
    "Stall": (8, 0, 0), "Capture": (2, 1, 0),
    # Owner, maximum leases, cargo mismatches
    "Load2": (2, 1, 0), "Load1": (1, 1, 0), "Again2": (2, 1, 0), "Again1": (1, 1, 0),
    "Credits": (2, 2, 0), "Death": (1, 0, 0), "Recapture": (1, 1, 0),
    "Missing": (1, 2, 0), "OneShot": (1, 1, 0),
    "OneVote": (1, 0, 0), "BayLoad": (1, 1, 0), "Committed": (3, 1, 0),
    "Continuation": (1, 1, 0), "Natural": (1, 0, 0), "Handback": (1, 0, 0),
    "Summary": (0, 0, 0),  # duplicate effects, missing effects, invariant violations
}
for cue in range(1, 4):
    # Cue, mask (or end count), skip commits (or end skew)
    for check, mask, skips in (("Start", 0, 0), ("Short", 0, 0), ("First", 1, 0),
                               ("Duplicate", 1, 0), ("Both", 3, 1), ("End", 1, None)):
        FACTS[f"{check}{cue}"] = cue, mask, skips
for suffix, mask in (("Vote", 1), ("Bay", 1), ("Skip", 3)):
    FACTS["Freeze" + suffix] = None, 0, mask
    FACTS["Restore" + suffix] = None, mask, 0
for name in ("EndWait", "Timeout"):
    FACTS[name] = None, 3, 0

BAD = re.compile(r"fatal error|ensure condition failed|unhandled exception|assertion failed|"
                 r"\bError:|RTS_NET_SMOKE .*?(?:TIMEOUT|RESULT FAIL)", re.I)
FIELDS = "run case side round gen tick ms seq check a b c errors early guest".split()


def require(value, message):
    if not value:
        raise ValueError(message)


def parse(log, side, case, run):
    require(not BAD.search(log), side + " engine or runner failure")
    samples = {}
    last = dict.fromkeys(("round", "gen", "tick", "ms"), 0)
    names = CASES[case]
    for line in log.splitlines():
        if "COOP_P4 " not in line:
            continue
        tokens = [part.split("=", 1) for part in line.split("COOP_P4 ", 1)[1].split()]
        require([t[0] for t in tokens] == FIELDS, "schema")
        row = dict(tokens)
        key = row["check"]
        require([row[k] for k in FIELDS[:3]] == [run, case, side], "stale or foreign")
        for field in FIELDS[3:]:
            if field != "check":
                row[field] = int(row[field])
        require(len(samples) < len(names) and key == names[len(samples)] and
                row["seq"] == len(samples) + 1, "order " + key)
        require(not any(row[k] for k in ("errors", "early", "guest")), "authority " + key)
        require(row["round"] > 0 and row["gen"] > 0 and
                all(row[k] >= last[k] for k in last), "clock " + key)
        last = {k: row[k] for k in last}
        facts = tuple(row[k] for k in "abc")
        require(all(want is None or got == want for got, want in zip(facts, FACTS[key])), "facts " + key)
        if key.startswith("Freeze"):
            require(row["a"] >= 10000, "short freeze")
        if key.startswith("Restore"):
            before = samples["Freeze" + key[7:]]
            require(row["gen"] > before["gen"] and row["ms"] == before["ms"] and
                    row["tick"] == before["tick"] and abs(row["a"]) <= 100, "restore " + key)
        if key == "Timeout":
            require(180000 <= row["a"] <= 181000, "timeout")
        if key == "EndWait":
            require(10000 <= row["a"] < 180000, "end wait")
        samples[key] = row
    require(list(samples) == names and last["ms"] > samples["Release"]["ms"], "missing or static")
    if case == "CoopSupply":
        progress = [samples[k]["c"] for k in ("GuestCapture", "AlliedJoin", "AlliedReplace")]
        require(0 < progress[0] < progress[1] < progress[2] < 10000, "allied progress")
    if case == "CoopFilms":
        for cue in "123":
            require(samples["End" + cue]["ms"] > samples["Both" + cue]["ms"] >
                    samples["Start" + cue]["ms"] + 2000, "film clock")
    return samples


def compare(host, guest, case, run, loss=False):
    tolerance = 100 if loss else 50
    left = parse(host, "host", case, run)
    right = parse(guest, "guest", case, run)
    for key in left:
        first, second = left[key], right[key]
        require(all(first[k] == second[k] for k in ("gen", "round")), "epoch " + key)
        edge = key == "Release" or re.fullmatch(r"(Start|End)[123]", key)
        if edge:
            require(abs(first["ms"] - second["ms"]) <= tolerance, "skew " + key)
        else:
            require(first["tick"] == second["tick"] and first["ms"] == second["ms"], "cut " + key)
        if key.startswith("End") and key != "EndWait":
            require(max(abs(first["c"]), abs(second["c"])) <= tolerance, "late end")
        elif key.startswith("Restore"):
            require(abs(first["a"] - second["a"]) <= 100, "seek")
        elif not key.startswith("Freeze"):
            require(first["c"] == second["c"], "observations " + key)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("host", type=Path)
    parser.add_argument("guest", type=Path)
    parser.add_argument("--case", choices=CASES, required=True)
    parser.add_argument("--run", required=True)
    parser.add_argument("--loss", action="store_true")
    args = parser.parse_args()
    try:
        compare(args.host.read_text(errors="replace", encoding="utf-8-sig"),
                args.guest.read_text(errors="replace", encoding="utf-8-sig"), args.case, args.run, args.loss)
    except (OSError, ValueError) as error:
        print("RTS_NET_SMOKE STATE_CHECK FAIL coop_players", error)
        return 1
    print("RTS_NET_SMOKE STATE_CHECK PASS coop_players", args.case)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
