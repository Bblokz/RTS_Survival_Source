"""Sums up a Long case: course of the match, crowns, raids, nests, heart, losses, sound, and new warnings.

    python long_report.py <folder of the match>
"""
import collections
import os
import re
import sys

folder = sys.argv[1]


def read(side):
    with open(os.path.join(folder, side + ".log"), encoding="utf-8", errors="replace") as log:
        return [re.sub(r"^\[[\d.:-]+\]\[\s*\d+\]", "", line.rstrip()) for line in log]


def fields(line):
    return dict(re.findall(r"(\w+)=(\S+)", line))


host = read("host")
seconds, last, spent = 0.0, {}, collections.defaultdict(float)
hurt = collections.defaultdict(lambda: collections.defaultdict(float))
retreats = False
print("== course (t = seconds of the match)")
for line in host:
    state = re.search(r"RTS_PARIS_LONG t=(\d+) (CHANGE|state|first\S+)(.*)", line)
    if state:
        now = fields(line)
        if state[2].startswith("first"):
            print("t=%s first Soviets within 90 m, bank=%s units=%s" % (state[1], now["bank"], now["units"]))
            continue
        step = float(state[1]) - seconds
        spent["exposed heart" if last.get("exposed") == "1" else "phase %s" % last.get("phase")] += step
        seconds, last = float(state[1]), now
        if state[2] == "CHANGE":
            print("t=%s %s" % (state[1], " ".join("%s=%s" % (k, now[k]) for k in (
                "phase", "hold", "players", "soviets", "swallowed", "nests", "nest_health", "arteries", "heart", "exposed", "metro", "hq", "result", "units"))))
    elif re.search(r"RTS_PARIS (raid|counterattack|crown|retreat|killed|entrance |ended|soviet hq|order)", line):
        retreats |= "RTS_PARIS retreat" in line
        print("    ~%.0f %s" % (seconds, line[line.index("RTS_PARIS"):]))
    hit = re.search(r"WAR_HURT \S+ (\S+) player=(-?\d+) by=(\S+) .*weapon=(\S+) .*damage=([\d.]+)", line)
    if hit:
        hurt[re.sub(r"_C_\d+$", "", hit[1])]["player %s%s %s" % (hit[2], " after the retreat" if retreats else "", hit[4])] += float(hit[5])
print("== seconds per phase:", dict(spent))
print("== damage on the growth")
for part, rows in hurt.items():
    print("%s: %s" % (part, ", ".join("%s %.0f" % row for row in sorted(rows.items(), key=lambda row: -row[1])[:10])))
print("== last totals")
totals = [line[line.index("RTS_PARIS_SUM"):] for line in host if "RTS_PARIS_SUM" in line and " group " not in line]
newest = re.search(r"t=(\d+)", totals[-1])[1] if totals else ""
print("\n".join(line for line in totals if "t=%s " % newest in line))
print("== orders not started: %d" % sum("RTS_PARIS_STUCK" in line for line in host))
print("\n".join([line[line.index("RTS_PARIS_STUCK"):][:230] for line in host if "RTS_PARIS_STUCK" in line][:15]))
for side in ("host", "guest"):
    lines = host if side == "host" else read(side)
    print("==", side, "sound and checks")
    print("\n".join(line[:230] for line in lines if re.search(r"RTS_COOP_SOUND|Dynamic battle music|LogRTSAmbience|Audio Hardware|RTS_PARIS_TEST (RESULT|check .*FAIL)", line)))
    start = next((i for i, line in enumerate(lines) if "RTS_PARIS view" in line), 0)
    kinds = collections.Counter(re.sub(r"\d+", "#", line)[:210] for line in lines[start:] if re.search(r"(Warning|Error|Fatal): |Ensure condition|Fatal error", line))
    print("==", side, "warnings and errors since the map opened: %d kinds, %d lines" % (len(kinds), sum(kinds.values())))
    print("\n".join("%5d  %s" % (count, kind) for kind, count in kinds.most_common(40)))
