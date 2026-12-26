"""python fire_report.py <run>: the changes in a WAR.Death.Fire log: life of every growth, and what each tank aims at and where it is."""
import collections, re, sys
path = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/runs/%s.log" % sys.argv[1]
aims, health, alone, last, shots = {}, {}, {}, 0, collections.OrderedDict()
for line in open(path, errors="replace"):
    m = re.search(r"WARSAW DEATH: (.*)", line)
    if m: print("       ", m.group(1).strip())
    m = re.search(r"WAR_SHOT ([\d.]+) (\S+) calibre (\S+) at (\S+)", line)
    if m:
        row = shots.setdefault(m.groups()[1:], [0, float(m.group(1)), 0]); row[0] += 1; row[2] = float(m.group(1))
    m = re.search(r"PD_REPORT squad unit (.*)", line)
    if m: print("       ", m.group(1).strip())
    m = re.search(r"WAR_FIRE \S+ ([\d.]+) growth PurpleDeath(\S+) health=([\d.]+) leftalone=(\d)", line)
    if m:
        t, name, share, a = float(m.group(1)), m.group(2), float(m.group(3)), m.group(4)
        first = name not in health
        if first or alone[name] != a: print("%6.1f  %s left alone: %s (health %.2f)" % (t, name, a, share))
        if first: health[name] = [t, None, t, share]
        if share < 1 and health[name][1] is None: health[name][1] = t
        health[name][2], health[name][3], alone[name] = t, share, a
        last = max(last, t)
    m = re.search(r"WAR_FIRE \S+ ([\d.]+) tank (\S+) of (\d) at V\(X=([-\d.]+), Y=([-\d.]+), Z=([-\d.]+)\) aims at (\S+)", line)
    if m:
        t, name, aim = float(m.group(1)), m.group(2), m.group(7)
        if re.search("HQ_Truck|Kettenkrad|38T", name): continue
        at = (round(float(m.group(4)) / 100), round(float(m.group(5)) / 100), round(float(m.group(6)) / 100))
        old = aims.get(name)
        if old is None or old[0] != aim or abs(old[1][0] - at[0]) + abs(old[1][1] - at[1]) > 25:
            print("%6.1f  %s of %s at %s m aims at %s" % (t, name, m.group(3), at, aim)); aims[name] = (aim, at)
for name, (seen, hit, gone, share) in health.items():
    print("%s: seen %.1f, first hurt %s, last seen %.1f with %.2f%s" % (name, seen, hit, gone, share, "" if gone >= last else "  -> dead before %.1f" % (gone + 1)))
for (tank, calibre, target), (count, first, final) in shots.items():
    print("shots: %s, %s mm at %s: %d (%.1f to %.1f)" % (tank, calibre, target, count, first, final))
