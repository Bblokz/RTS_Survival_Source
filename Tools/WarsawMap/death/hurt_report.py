"""python hurt_report.py <run>: who took health off each bloom, with which weapon, and what became of the soldiers beside it."""
import collections, re, sys
path = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/runs/%s.log" % sys.argv[1]
hurt, men, places = collections.OrderedDict(), collections.OrderedDict(), {}
for line in open(path, errors="replace"):
    m = re.search(r"WAR_HURT ([\d.]+) (\S+) player=(\S+) by=(\S+) of=(\S+) weapon=(\S+) type=(\S+) damage=([\d.]+) metres=([\d.]+) killed=(\d)", line)
    if m:
        t, victim, player, by, unit, weapon, kind, damage, metres, killed = m.groups()
        bloom = hurt.setdefault(victim, {"rows": collections.OrderedDict(), "first": float(t), "dead": None})
        row = bloom["rows"].setdefault((unit, weapon, kind.split("::")[-1]), [0, 0.0, 1e9, 0.0])
        row[0] += 1; row[1] += float(damage); row[2] = min(row[2], float(metres)); row[3] = max(row[3], float(metres))
        bloom["last"] = float(t)
        if killed == "1": bloom["dead"] = float(t)
    m = re.search(r"WAR_MAN ([\d.]+) (\S+) health (\d+) of (\d+) metres ([\d.]+)", line)
    if m: men.setdefault(m.group(2), []).append((float(m.group(1)), int(m.group(3)), int(m.group(4)), float(m.group(5))))
    m = re.search(r"WAR_FIRE (\S+) ([\d.]+) tank (\S*Flamm\S*) of 1 at V\(X=([-\d.]+), Y=([-\d.]+), Z=[-\d.]+\) aims at (\S+)", line)
    if m: places.setdefault((m.group(1), m.group(3)), []).append((float(m.group(2)), float(m.group(4)), float(m.group(5)), m.group(6)))
for name, bloom in hurt.items():
    print("%s: first hurt %.1f, %s" % (name, bloom["first"], "dead %.1f = %.1f s" % (bloom["dead"], bloom["dead"] - bloom["first"]) if bloom["dead"] else "NOT killed, last hurt %.1f" % bloom["last"]))
    for (unit, weapon, kind), (count, total, near, far) in bloom["rows"].items():
        print("    %-34s %-22s %-8s %3d hits, %6.0f damage, from %.1f to %.1f m" % (unit, weapon, kind, count, total, near, far))
for name, rows in men.items():
    drop = next((r for r in rows if r[1] < rows[0][1]), None)
    print("%s: seen %.0f to %.0f s, health %d of %d -> %d, nearest %.1f m, last at %.1f m%s" % (name, rows[0][0], rows[-1][0], rows[0][1], rows[0][2], rows[-1][1],
          min(r[3] for r in rows), rows[-1][3], ", first loss at %.0f s" % drop[0] if drop else ""))
for (tag, tank), rows in places.items():
    if tag in ("tankfar", "tanknear", "duel"):
        print(tag, tank, " ".join("%.0fs:%.0fm" % (t, ((x - 1500) ** 2 + (y - 21500) ** 2) ** .5 / 100) for t, x, y, _ in rows[::5]))
