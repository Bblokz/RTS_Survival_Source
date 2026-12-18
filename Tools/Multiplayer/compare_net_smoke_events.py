"""Check the ev_core drive against the host's emitted IDs and the client's keyframe clock."""
import argparse
import math
import re
from collections import defaultdict
from pathlib import Path

ASSURED, UNRELIABLE, TIMED, LOOK = 14, 15, 16, 19
SECONDS = 20


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def parse(lines):
    rows = defaultdict(list)
    for line in lines:
        match = re.search(r"RTS_NET_SMOKE (EVT_\w+) (.*)", line)
        if match:
            name, fields = match.groups()
            rows[name].append(dict(pair.split("=", 1) for pair in fields.split() if "=" in pair))
    return rows


def compare(rows, rate=20, loss=False):
    require(len(rows["EVT_HOST"]) == 1 and rows["EVT_CLIENT"], "missing or repeated summary")
    host = rows["EVT_HOST"][0]
    client = rows["EVT_CLIENT"][-1]
    expected = rate * SECONDS
    emitted = rows["EVT_H"]
    require(len(emitted) == expected == int(host["count"]), "incomplete source")
    require(all(int(r["id"]) == i and int(r["ok"]) == 1 and int(r["unit"]) > 1
                for i, r in enumerate(emitted, 1)), "bad source")
    require(all(abs(int(r["stamp"]) - int(emitted[0]["stamp"]) - i * 1000 / rate) < 1000
                for i, r in enumerate(emitted)), "source cadence")
    require(int(host["waiting"]) == int(host["resets"]) == 0, "sender backlog or reset")
    require(int(host["expired"]) == expected, "expired U probes")
    require(int(client["pending"]) == int(client["unresolved"]) == 0, "client backlog or unresolved")
    require(float(client["render"]) > int(emitted[-1]["stamp"]) / 1000 + 1, "client did not drain")
    require(not rows["EVT_OWN_FIRE"] and all(int(r["own_fire_calls"]) == 0
                                           for r in rows["EVT_CLIENT"]), "own_fire_calls")
    copies = int(host["copies"])
    require(1 <= copies <= 3, "copy setting")
    require(all(int(host[key]) >= expected * copies * 9 for key in ("assured", "timed")),
            "missing eager copies")
    if copies > 1:
        require(int(client["duplicates"]) > 0, "no eager duplicates observed")
    total = int(host["bytes"])
    # Per sample at most four RPCs plus eager A copies, before LW and loss retries.
    estimate = min(7700 * SECONDS, expected * (4 * 26 + 2 * copies * 12 + 16) * 1.5)
    payload = sum(int(host[key]) for key in ("assured", "timed", "u", "lw"))
    require(0 < payload < total <= estimate and int(host["u"]) > 0 and int(host["lw"]) > 0,
            f"bytes={total} estimate={estimate}")

    seen = defaultdict(set)
    late = defaultdict(list)
    newest = {}
    state_stamps = {}
    wanted = {int(r["unit"]): int(r["id"]) for r in emitted}
    for record in rows["EVT_C"]:
        number, kind, unit = (int(record[key]) for key in ("id", "type", "unit"))
        require(kind in (ASSURED, UNRELIABLE, TIMED, LOOK) and 1 <= number <= expected,
                "unexpected type or expired U played")
        require(kind == LOOK or number not in seen[kind], f"duplicate {kind}/{number}")
        seen[kind].add(number)
        source = emitted[number - 1]
        stamp, render = int(record["stamp"]), float(record["render"])
        delay = render * 1000 - stamp
        require(int(source["unit"]) == unit and int(record["drawn"]) == 1, "keyframe order or address")
        require(delay >= -0.001 and abs(delay - float(record["late"]) * 1000) <= 0.002, "playout clock")
        age = stamp - int(source["stamp"])
        if kind == LOOK:
            # A lost ack may repeat the current value in a later state batch.
            require(age >= 0 and number >= newest.get(unit, 0) and stamp > state_stamps.get(unit, -1),
                    "LW regressed or duplicate batch")
            state_stamps[unit] = stamp
            newest[unit] = number
        else:
            require(0 <= age <= 1, "wrong host time")
        if kind == UNRELIABLE:
            require(delay <= 250.001, "stale U")
        late[kind].append(delay)
    require(newest == wanted, "LW final values")
    for kind in (ASSURED, TIMED):
        require(len(seen[kind]) == expected, f"class A missing type={kind}")
    share = len(seen[UNRELIABLE]) / expected
    require(share >= (0.85 if loss else 0.98), f"U share={share:.3f}")
    p95 = {kind: sorted(values)[math.ceil(len(values) * .95) - 1] for kind, values in late.items()}
    require(max(p95.values()) <= (150 if loss else 20), f"late p95 ms={p95}")
    return (f"A={expected * 2} U={share:.3f} LW={len(seen[LOOK])} "
            f"p95_ms={max(p95.values()):.2f} bytes_s={total / SECONDS:.1f} own_fire_calls=0")


def self_test():
    lines = ["RTS_NET_SMOKE EVT_HOST count=20 waiting=0 resets=0 expired=20 bytes=3300 copies=2 "
             "assured=400 timed=400 u=160 lw=100",
             "RTS_NET_SMOKE EVT_CLIENT pending=0 unresolved=0 duplicates=40 own_fire_calls=0 render=25"]
    for number in range(1, 21):
        lines.append(f"RTS_NET_SMOKE EVT_H id={number} unit=42 stamp={number*1000} ok=1")
        for kind in (ASSURED, TIMED, UNRELIABLE, LOOK):
            lines.append(f"RTS_NET_SMOKE EVT_C id={number} unit=42 stamp={number*1000} "
                         f"render={number}.01 late=0.01 type={kind} drawn=1")
    compare(parse(lines), 1)
    lossy = [line for line in lines if "type=15" not in line or "id=1 " not in line]
    compare(parse(lossy), 1, True)
    retry = lines[-1].replace("stamp=20000 render=20.01", "stamp=20100 render=20.11")
    compare(parse(lines + [retry]), 1, True)
    bad = [lines + [retry.replace("id=20", "id=19")], lossy, lines[:-1], lines + lines[-1:], [], lines[:3] + lines[4:]]
    for before, after in (("drawn=1", "drawn=0"), ("late=0.01", "late=0.1"), ("render=1.01", "render=0.9"),
                          ("expired=20", "expired=0"), ("own_fire_calls=0", "own_fire_calls=1"),
                          ("bytes=3300", "bytes=90000"), ("waiting=0", "waiting=1"),
                          ("render=1.01", "render=1.21"), ("type=15", "type=99")):
        bad.append([line.replace(before, after) for line in lines])
    for case in bad:
        try:
            compare(parse(case), 1)
        except ValueError:
            continue
        raise AssertionError("accepted a bad run")
    print("ev_core comparator self-test passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", nargs="?", type=Path)
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--loss", action="store_true")
    parser.add_argument("--rate", type=int, default=20)
    args = parser.parse_args()
    if args.self_test:
        self_test()
    elif args.directory:
        try:
            with (args.directory / "results.txt").open(encoding="utf-8-sig") as results:
                summary = compare(parse(results), args.rate, args.loss)
        except (ValueError, KeyError, OSError, OverflowError) as error:
            print("RTS_NET_SMOKE STATE_CHECK FAIL ev_core", error)
            raise SystemExit(1)
        print("RTS_NET_SMOKE STATE_CHECK PASS ev_core", summary)
    else:
        parser.error("provide a smoke directory or --self-test")
