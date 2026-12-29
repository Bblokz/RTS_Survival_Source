"""battle_time.py <tag>...   After the breach: what the test player did with the time, what it lost, who killed, and how both armies stood in the court."""
import collections
import os
import re
import sys
LOGS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../../Saved/Warsaw/mission/logs/")


def lines(tag):
    for line in open(LOGS + "game_%s.txt" % tag, encoding="utf-8", errors="ignore"):
        m = re.match(r"\[[\d.]+-(\d+)\.(\d+)\.(\d+)", line)
        if m and "RTS_WARSAW " in line: yield int(m[1]) * 3600 + int(m[2]) * 60 + int(m[3]), line.split("RTS_WARSAW ")[-1].strip()


for tag in sys.argv[1:]:
    breach = end = None; did, last = collections.Counter(), None; lost, killers, court, notes = [], collections.Counter(), [], []
    for t, x in lines(tag):
        if x.startswith("event EWarsawEventType::Breached"): breach = t; last = last and (t, last[1])
        m = re.match(r"fight (shoots|shells|advances|gathers|waits|drops_back) at", x)
        if m:
            if breach and last: did[last[1]] += t - last[0]
            last = (t, m[1])
        if breach is None: continue
        if re.match(r"event EWarsawEventType::(Won|Lost)", x):
            end = t; did[last[1]] += t - last[0]; break
        if x.startswith("battle lost="): lost.append("%d %s" % (t - breach, re.sub(r"_C_\d+$", "", x.split()[1][5:])))
        m = re.match(r"battle killed=(\S+) of=1 by=(\S+)", x)
        if m: killers[m[2]] += 1
        m = re.search(r"battle units=(\d+:\d+).*dz_breach=(\S+) dz_breach_2=(\S+) vault=(\S+)", x)
        if m: court.append("%d: all %s first %s second %s vault %s" % (t - breach, *m.groups()))
        if re.search(r"GateGarrisonToCourt|gate_garrison_to_court|RaidDeparts|raid target|fight hurt|fight joined|gives up", x): notes.append("%d %s" % (t - breach, x[:110]))
    print("== %s: %s s from the breach to the end; %s" % (tag, end and breach and end - breach, dict(did)))
    print("lost after the breach:", "; ".join(lost)); print("killed by:", dict(killers.most_common(12))); print("\n".join(notes)); print("\n".join(court[::3]))
