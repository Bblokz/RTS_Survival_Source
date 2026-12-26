"""poles_count.py <game log>   Men of every post over time, from the script word Poles. Says per pocket whether anybody died while it rested."""
import re, sys
rows, errors = [], 0
for line in open(sys.argv[1], encoding="utf-8", errors="ignore"):
    if "script [Poles" in line:
        time = re.match(r"\[[\d.]+-([\d.]+):", line)
        found = re.findall(r"(\w+) awake=(\d) men=([\d+]*)", line)
        rows.append((time.group(1) if time else "?", {p: (a == "1", [int(n) for n in m.split("+") if n]) for p, a, m in found}))
    errors += "RemoveUnitMasterForPlayer" in line or "AddUnitMasterForPlayer" in line
bad = 0
for time, pockets in rows:
    print(time, " | ".join("%s %s %s" % (p, "fights" if a else "rests", m) for p, (a, m) in pockets.items()))
for pocket in (rows[0][1] if rows else {}):
    rest = [r[pocket][1] for _, r in rows if pocket in r and not r[pocket][0]]
    if len(rest) > 1:
        lost = sum(max(r) for r in zip(*rest)) - sum(rest[-1])
        bad += lost > 0
        print("%s: %d men lost at rest, %s" % (pocket, lost, "FAIL" if lost else "ok"))
print("unit list errors %d; %s" % (errors, "FAIL" if bad or errors or not rows else "ok"))
