"""kneel_report.py <run>: per fight the height of the target over the ground at each man, how he stood, and his rays that met anything but the target."""
import collections
import re
import sys

fight, rows, total = 0, collections.OrderedDict(), collections.Counter()
for line in open("D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/runs/%s.log" % sys.argv[1], errors="replace"):
    fight += "exec WAR.Death.Spill 1 1500" in line
    if "street level" in line or "number of an old funnel" in line:
        print(fight, line[line.index("WARSAW DEATH"):].strip())
    m = re.search(r"WAR_FLAME .*centre=(\S+) edge=(\S+) muzzle=(\S+) box=(-?\d+)\.\.\S+ .*target=(\S+) body=\S+_(\d+) .*rays:(.*)", line)
    if not m or float(m[1]) > 12 or m[5] == "None":
        continue
    row = rows.setdefault((fight, m[6]), collections.Counter())
    muzzle = int(m[3])
    row["kneels" if muzzle < 90 else "stands"] += 1
    row["box from %d cm" % (muzzle + int(m[4]))] += 1
    row["centre %s m" % m[1]] += 1
    for ray in m[7].split():
        row["rays on it" if ray.endswith("*") else "RAY ON " + ray.split("=")[1].split("@")[0]] += 1
        total["hit" if ray.endswith("*") else "missed"] += 1
for key, row in rows.items():
    print(*key, dict(row))
both = [f for f in range(1, fight + 1) if sum(k[0] == f and r["kneels"] > 5 for k, r in rows.items()) == 2]
print("rays", dict(total), "| fights in which both men knelt:", both)
