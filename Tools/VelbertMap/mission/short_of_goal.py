"""short_of_goal.py <game log>...: every unit of an attack, of the division or of the column that made no way for longer than 60 s before its goal, and what became of it.

The game writes "stuck" after that time without progress outside a fight, gives the order again and removes the unit after some more tries. "column_lifted" is the same help
for the column. Exit 1 when a unit was still standing, was taken off the map or got its order more than once: that is a fault of ground, way or order."""
import collections
import re
import sys

STUCK = re.compile(r"-(\d\d\.\d\d\.\d\d):.*RTS_VELBERT stuck group=(\S+) unit=(\S+) action=(\w+) left_m=(\S+) at=V\(X=(-?[\d.]+)(?:, Y=(-?[\d.]+))?")
LIFTED = re.compile(r"-(\d\d\.\d\d\.\d\d):.*RTS_VELBERT column_(lifted|stuck\w*) unit=(\S+)")


def report(path):
    units = collections.OrderedDict()
    with open(path, encoding="utf-8", errors="replace") as log:
        for line in log:
            match = STUCK.search(line)
            if match:
                clock, group, unit, action, left, north, east = match.groups()
                units.setdefault((group, unit), []).append((clock, action, float(left), float(north) / 100, float(east or 0) / 100))
            match = LIFTED.search(line)
            if match:
                units.setdefault(("column", match.group(3)), []).append((match.group(1), match.group(2), 0.0, 0.0, 0.0))
    faults = 0
    for (group, unit), times in units.items():
        # The same place again: the new order did not help.
        is_fault = len(times) > 1 or times[-1][1] in ("removed", "lifted")
        faults += is_fault
        print("%s %-11s %-28s %s" % ("STANDS" if is_fault else "slow  ", group, unit, " | ".join("%s %s, %.0f m left, at (%.0f, %.0f)" % row for row in times)))
    print("short of goal: %d units, %d of them for good or more than once, %s" % (len(units), faults, path.replace("\\", "/").rsplit("/", 1)[1]))
    return faults


if __name__ == "__main__":
    sys.exit(1 if sum([report(path) for path in sys.argv[1:]]) else 0)
