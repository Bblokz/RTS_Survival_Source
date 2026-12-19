"""Check the S4 two-process log pair. Run --self-test for synthetic pass and fault fixtures."""
from pathlib import Path
import math
import re
import sys
import unittest

TABLE = 105
EXTRAS = TABLE + 2*(22+46)
END = EXTRAS + 10


def rows(text, label):
    for line in text.splitlines():
        if "RTS_ORDER "+label+" " in line:
            yield {k: float(v) if "." in v else int(v)
                   for k, v in re.findall(r"(\w+)=(-?\d+(?:\.\d+)?)", line)}


def check(condition, reason):
    if not condition:
        raise ValueError(reason)


def index(text, label):
    result = {}
    for row in rows(text, label):
        key = (row["id"], row["after"]) if label == "sample" else row["id"]
        check(key not in result, "duplicate "+label)
        result[key] = row
    return result


def compare(host, client):
    check("RTS_PLAYER_COMMAND " not in client and "RTS_ORDER effect " not in client, "guest gameplay")
    drive = index(client, "drive")
    requests = index(client, "request")
    receipts = index(client, "receipt")
    effects = index(host, "effect")
    samples = index(host, "sample")
    immediate = list(rows(host, "immediate"))
    burst = list(rows(host, "burst"))
    check(len(burst) == 1 and burst[0]["limited"] >= 20, "fixed-time limiter")
    ids = set(range(1, END+1))
    forged = EXTRAS+3
    check(set(drive) == set(requests) == set(receipts) == ids, "missing or extra submission")
    check(set(effects) == ids-{forged}, "missing execution or executed forgery")
    check(len(samples) == 2*len(effects), "missing observations")
    check(sum(r["id"] == 51 and not r["reason"] for r in immediate) == 10, "duplicate replay count")
    check(any(r["id"] == forged and r["reason"] == 2 for r in immediate), "price not rejected")
    check(list(effects) == sorted(effects), "execution order")
    check(sum(receipts[i]["accepted"] for i in (END-1, END)) == 1, "socket race")
    check(effects[END-1]["tick"] == effects[END]["tick"], "socket contenders not simultaneous")
    for request in sorted(ids):
        step = request - 1
        row = drive[request]
        result = receipts[request]
        check(row["step"] == step and row["frames"] <= 1, "feedback latency")
        if step < 100:
            check(requests[request]["type"] == 4, "ordinary order type")
            if step:
                check(.19 <= row["time"] - drive[request-1]["time"] < .25, "input cadence")
        if TABLE <= step < EXTRAS:
            key = (step - TABLE)//2
            command = key if key < 22 else 2
            kind = key-21 if key >= 22 else int(key == 2)
            check((requests[request]["type"], requests[request]["kind"]) == (command, kind), "table coverage")
        reject = (TABLE <= step < EXTRAS and (step-TABLE) % 2 == 0) or step-EXTRAS in (0, 1, 2, 7)
        if step < END-2:
            check(bool(result["accepted"]) != reject, "unexpected disposition "+str(step))
        check(bool(result["reason"]) != bool(result["accepted"]), "partial or invalid result")
        if request == forged:
            continue
        effect = effects[request]
        check(effect["seat"] == 2 and all(effect[k] == result[k] for k in ("accepted", "reason", "tick")),
              "receipt mismatch")
        before, after = samples[request, 0], samples[request, 1]
        check(all(before[k] == after[k] for k in ("flags", "sources", "target")), "intent mutated")
        if not result["accepted"]:
            check(all(after[k] == before[k] for k in ("radix", "metal", "parts", "actors", "queue", "pieces")),
                  "refused mutation")
        if 100 <= step < TABLE:
            check(after["sources"] == result["accepted"] == 64, "selection lost")
            check(after["flags"] == int(step >= 103), "replacement flags")
            check(after["queue"] == (64, 128, 192, 64, 0)[step-100], "queue history")
        if step-EXTRAS in (3, 4, 5):
            check(after["pieces"]-before["pieces"] == (1, 38, 39)[step-EXTRAS-3], "line clipped")
        if step == EXTRAS+6:
            check(after["actors"] > before["actors"], "no modification")
    p95 = sorted(receipts[i]["ms"] for i in range(1, 101))[math.ceil(.95*100)-1]
    check(p95 < 250, "LAN receipt latency")
    return p95


def fixture():
    host, client = ["RTS_ORDER burst limited=20"], []
    for step in range(END):
        request = step+1
        key = (step-TABLE)//2
        command, kind = (4, 0) if step < TABLE else (key, 0)
        if key == 2 or key >= 22:
            command, kind = 2, max(1, key-21)
        refused = TABLE <= step < EXTRAS and (step-TABLE) % 2 == 0
        accepted = int(not refused and step-EXTRAS not in (0, 1, 2, 7, 9))
        size = 64 if 100 <= step < TABLE else 1
        reason = 0 if accepted else 2
        prefix = f"id={request} tick={min(request, END-1)} accepted={accepted*size} reason={reason}"
        client.extend([f"RTS_ORDER request id={request} type={command} kind={kind}",
                       f"RTS_ORDER drive step={step} id={request} frames=0 time={step*.2:.3f}",
                       f"RTS_ORDER receipt {prefix} ms=25.00"])
        if step == EXTRAS+2:
            host.append(f"RTS_ORDER immediate id={request} reason=2")
            continue
        host.append(f"RTS_ORDER effect seat=2 {prefix}")
        for after in (0, 1):
            pieces = {3: 1, 4: 38, 5: 39}.get(step-EXTRAS, 0)*after
            queue = {100: 64, 101: 128, 102: 192, 103: 64}.get(step, 0)*after
            actors = int(step == EXTRAS+6)*after
            host.append(f"RTS_ORDER sample id={request} after={after} actors={actors} pieces={pieces} queue={queue} "
                        f"radix=1 metal=1 parts=1 flags={int(step>=103)} sources={size} target=0")
    host.extend(["RTS_ORDER immediate id=51 reason=0"]*10)
    return "\n".join(host), "\n".join(client)


class Comparator(unittest.TestCase):
    def test_pass(self):
        self.assertEqual(compare(*fixture()), 25)

    def test_failures(self):
        host, client = fixture()
        for old, new in [("limited=20", "limited=19"), ("seat=2", "seat=1"), ("pieces=39", "pieces=38"), ("queue=192", "queue=128"),
                         ("sources=64", "sources=63"), ("flags=1", "flags=0"), ("reason=2", "reason=0"),
                         ("immediate id=51", "missing"), ("actors=1", "actors=0"), ("sample id=1 ", "missing "),
                         ("effect seat=2 id=1 ", "effect seat=2 id=2 "), ("tick=250", "tick=249")]:
            with self.subTest(old=old):
                self.assertIn(old, host)
                self.assertRaises((ValueError, KeyError), compare, host.replace(old, new, 1), client)
        for old, new in [("frames=0", "frames=2"), ("ms=25", "ms=250"), ("kind=46", "kind=0"),
                         ("request id=1 ", "absent "), ("time=0.200", "time=0.300"), ("accepted=0", "accepted=1")]:
            with self.subTest(old=old):
                self.assertRaises((ValueError, KeyError), compare, host, client.replace(old, new))
        self.assertRaises(ValueError, compare, host, client+"\nRTS_PLAYER_COMMAND ")
        self.assertRaises(ValueError, compare, host.replace("after=1 actors=0 pieces=0 queue=0 radix=1",
                                                         "after=1 actors=0 pieces=0 queue=0 radix=0"), client)


if __name__ == "__main__":
    if "--self-test" in sys.argv:
        unittest.main(argv=[sys.argv[0]])
    else:
        directory = Path(sys.argv[1])
        try:
            print("Orders PASS p95 ms", compare(*[(directory/name).read_text(encoding="utf-8-sig", errors="replace")
                                                  for name in ("host.log", "client.log")]))
        except (OSError, KeyError, ValueError) as error:
            sys.exit("Orders FAIL "+str(error))
