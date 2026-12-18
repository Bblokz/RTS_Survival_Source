"""Compare simultaneous pool snapshots in estimated host seconds."""
import argparse
import math
import re
from pathlib import Path


def parse(lines):
    samples = {}
    for line in lines:
        match = re.search(r"RTS_NET_SMOKE (POOLS?) (.*)", line)
        if not match:
            continue
        row = dict(re.findall(r"(\w+)=(\S+)", match[2]))
        moment = float(row["t"])
        if not math.isfinite(moment):
            raise ValueError("invalid time")
        sample = samples.setdefault(moment, {})
        if match[1] == "POOLS":
            sample[None] = int(row["count"]), int(row["slots"])
            continue
        key = row["key"], int(row["slot"])
        if key in sample:
            raise ValueError(f"duplicate {key}")
        position = tuple(float(row[k]) for k in "xyz")
        sample[key] = position, float(row["scale"]), int(row["amount"]), int(row["gen"]), row["look"]
    if not samples:
        raise ValueError("no pool census")
    for moment, sample in samples.items():
        pools, slots = sample.pop(None)
        if slots != len(sample) or pools != len({key for key, index in sample}):
            raise ValueError(f"incomplete pool lines at {moment}")
    return samples


def compare(host, client, drive=False):
    pairs = 0
    history = []
    start = max(min(host), min(client))
    end = min(max(host), max(client))
    for moment in sorted(set(host) | set(client)):
        if moment < start + 0.5 or moment > end + 0.5:
            continue
        left = min(host, key=lambda stamp: abs(stamp - moment))
        right = min(client, key=lambda stamp: abs(stamp - moment))
        if abs(left - right) > 0.5:
            raise ValueError(f"missing peer sample at {moment}")
        if moment != left and left >= start + 0.5:
            continue
        pairs += 1
        if host[left].keys() != client[right].keys():
            raise ValueError(f"slot set differs at {moment}")
        for key, expected in host[left].items():
            actual = client[right][key]
            if (not math.dist(expected[0], actual[0]) <= 1.0 or
                    not abs(expected[1] - actual[1]) <= 0.02 * expected[1] + 1e-9 or expected[2:] != actual[2:]):
                raise ValueError(f"{key} at {left}/{right} host={expected} client={actual}")
            if key == (":NetSmokeRadixitePool", 0):
                history.append(expected)
    if not pairs:
        raise ValueError("no overlapping snapshots")
    if drive:
        amounts = {row[2] for row in history if row[3] == 0}
        if -1 not in amounts or len(amounts) < 3 or not any(row[3] > 0 and row[2] > 0 for row in history):
            raise ValueError("missing driven cut, destruction or regrowth")
    return f"snapshots={pairs} max_slots={max(map(len, host.values()))}"


def self_test():
    def logs(offset=0.0, x=0, scale=1, amount=40, missing=False):
        for tick in (0, 2, 4):
            moment = tick + offset
            yield f"RTS_NET_SMOKE POOLS t={moment} count=1 slots=1"
            if not missing:
                yield (f"RTS_NET_SMOKE POOL t={moment} key=:P slot=0 gen=0 x={x} y=0 z=0 "
                       f"scale={scale} amount={amount} look=Crystal")
    host = parse(logs())
    compare(host, parse(logs(0.4, x=1, scale=1.02)))
    for bad in ([], logs(x=1.01), logs(scale=1.021), logs(amount=39), logs(missing=True), logs(offset=0.6)):
        try:
            compare(host, parse(bad))
        except ValueError:
            continue
        raise AssertionError("bad sample passed")
    empty = parse(["RTS_NET_SMOKE POOLS t=%d count=0 slots=0" % tick for tick in (0, 2)])
    compare(empty, empty)
    driven = {tick: {(":NetSmokeRadixitePool", 0): ((0, 0, 0), scale, amount, generation, "look")}
              for tick, scale, amount, generation in [(0, 1, 80, 0), (2, 1, 80, 0), (4, 1, 40, 0),
                                                      (6, 0, -1, 0), (8, 0.4, 80, 1)]}
    compare(driven, driven, True)
    print("pool comparator self-test passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", nargs="?", type=Path)
    parser.add_argument("--drive", action="store_true")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
    else:
        try:
            sides = []
            for side in ("host", "client"):
                with (args.directory / (side + ".log")).open(encoding="utf-8", errors="replace") as log:
                    sides.append(parse(log))
            result = compare(*sides, drive=args.drive)
        except (ValueError, KeyError, OSError) as exc:
            print("RTS_NET_SMOKE STATE_CHECK FAIL state_pool_crystals", exc)
            raise SystemExit(1)
        print("RTS_NET_SMOKE STATE_CHECK PASS state_pool_crystals", result)
