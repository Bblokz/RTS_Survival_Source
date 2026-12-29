"""jumps.py <log with RTS_TOW lines> : how often and how far wheels leave the ground, per gun (needs RTS.TowPhysics.Trace 1)."""
import collections, re, sys
guns = collections.defaultdict(list)
for line in open(sys.argv[1], errors="ignore"):
    if "RTS_TOW " in line:
        name, rest = line.split("RTS_TOW ")[1].split(" ", 1)
        guns[name].append((max(float(h) for h in re.findall(r"height ([-\d.]+)", rest)), abs(float(re.search(r"roll=([-\d.]+)", rest)[1]))))
for name, rows in guns.items():
    heights = [h for h, _ in rows]
    print(f"{name:28} n {len(rows):6} over 5 cm {100 * sum(h > 5 for h in heights) / len(rows):5.1f} %  over 20 cm "
          f"{100 * sum(h > 20 for h in heights) / len(rows):5.1f} %  highest {max(heights):5.0f} cm  largest roll {max(r for _, r in rows):3.0f}")
