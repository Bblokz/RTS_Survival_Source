"""Counts the path errors of soldiers per checkpoint and names the places: python path_errors.py <game log> [allowed per checkpoint]"""
import collections
import re
import sys

ERROR = re.compile(r"path finding failed for|squad failed to find path|Cannot Project Start Location")


def main(path, allowed=10):
    name, counts, places, near = "before the start", collections.OrderedDict(), collections.Counter(), 0
    for line in open(path, encoding="utf-8", errors="replace"):
        start = re.search(r"RTS_VELBERT start checkpoint=(\w+)", line)
        if start:
            name = "%d %s" % (len(counts) + 1, start.group(1))
            counts[name] = 0
        elif "Suppress errors" in line and ERROR.search(line):
            counts[name] = counts.get(name, 0) + 1
            near = 25
        elif near:
            near -= 1
            spot = re.search(r"Unit Location: X=(-?\d+)\S* Y=(-?\d+)", line)
            if spot:
                places[(name, int(spot.group(1)) // 100, int(spot.group(2)) // 100)] += 1
                near = 0
    for name, count in counts.items():
        spots = ["(%d, %d) x%d" % (x, y, n) for (where, x, y), n in places.most_common() if where == name][:5]
        print("%-22s %4d %s" % (name, count, "  ".join(spots)))
    worst = max(counts.values(), default=0)
    print("path errors: %d in all, worst checkpoint %d, allowed %d" % (sum(counts.values()), worst, allowed))
    return 1 if worst >= allowed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], *(int(word) for word in sys.argv[2:3])))
