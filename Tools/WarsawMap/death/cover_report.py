"""cover_report.py <run>: per bloom of a flame-fight game, what the soldiers did about cover and which object gave the points they held."""
import collections
import re
import sys

log = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/runs/%s.log" % sys.argv[1]
fight, ordered, plates, found = 0, False, "1", collections.defaultdict(collections.Counter)
for line in open(log, encoding="utf-8", errors="ignore"):
    match = re.search(r"exec WAR.Death.LayPlates (\d)", line)
    if match:
        plates = match[1]
    if "WARSAW DEATH: bloom" in line:
        fight, ordered = fight + 1, False
        found[fight]["plates " + plates] = 1
    ordered = ordered or "exec WAR.Death.Order" in line
    if not ordered:
        continue
    row = found[fight]
    match = re.search(r"source=(\S+), reserved=yes", line)
    if match:
        row["held a point of " + re.sub(r"_\d+$", "", match[1])] += 1
    row["points at the hit box"] += "source=PurpleDeathNestTarget" in line
    row["walks to cover"] += "Cover movement started for Ger_Inf_Flame" in line
    match = re.search(r"body=\S+ bodyoff=(\S+)", line)
    if match:
        row["bursts off" if abs(float(match[1])) > 15 else "bursts facing"] += 1
for number, row in found.items():
    print(number, dict(row))
