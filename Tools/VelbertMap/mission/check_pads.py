"""An ISU-152 of the player drives through the 4 m wide lane onto each of the nine pads and out again.

    python check_pads.py script          prints the script for job.sh play:<tag>:<seconds>:<script>
    python check_pads.py read <log>      one line per pad and direction, exit code 1 when something is wrong

Places 2 and 3 are driven while the howitzers stand at place 1, place 1 after they left it and it was shelled (rubble in the lanes).
"""
import json
import math
import re
import sys

PADS = "V:/RR_Velbert/guns/pads.json"
# A vehicle ends an order up to 2.7 m before its goal, on open ground too; what counts is that it stays in the middle of the lane.
LANE, SECONDS, NEAR, ASIDE = 18.0, 14, 3.0, 0.5


def pads():
    """[(start checkpoint, name, pad, mouth)], places in metres: north, east."""
    out = []
    places = json.load(open(PADS))["places"]
    for number, start in ((2, "Lie1"), (3, "Lie1"), (1, "Lie3Falls")):
        for pad in places["VEL_GunPlace_%d" % number]["pads"]:
            north, east = pad["at"][0] / 100.0, pad["at"][1] / 100.0
            out.append((start, "%d%s" % (number, pad["pad"]), (north, east), (north + LANE, east)))
    return out


def script():
    out, now = "", None
    for start, _, pad, mouth in pads():
        if start != now:
            out += "Go %s;Cut;Speed 0.01;Force 90;Wait 3;" % start
            now = start
        a, b = "%.1f,%.1f" % mouth, "%.1f,%.1f" % pad
        out += "Disband;Wait 1;Spawn %s Tank_ISU_152;Wait 2;Force 60;Turns;Cut;March %s;Wait %d;Army;March %s;Wait %d;Army;Turns;" % (a, b, SECONDS, a, SECONDS)
    return out + "Quit"


def read(path):
    goals = [(name, way, goal) for _, name, pad, mouth in pads() for way, goal in (("in", pad), ("out", mouth))]
    drive, faults, begun = -1, 0, False
    for line in open(path, encoding="utf-8", errors="replace"):
        # Other parts may come first in the same game: the first pad's own order begins it.
        if "RTS_VELBERT script [March %.1f,%.1f]" % goals[0][2] in line:
            begun = True
        if not begun:
            continue
        drive += "RTS_VELBERT script [March" in line
        if drive >= len(goals):
            break
        if "RTS_VELBERT script [Army]" in line:
            name, way, goal = goals[drive]
            unit = re.search(r"ISU152\w* at V\(X=(-?[\d.]+), Y=(-?[\d.]+)", line)
            off = math.hypot(float(unit.group(1)) / 100 - goal[0], float(unit.group(2)) / 100 - goal[1]) if unit else 999
            aside = abs(float(unit.group(2)) / 100 - goal[1]) if unit else 999
            is_fault = off > NEAR or aside > ASIDE
            faults += is_fault
            print("pad %s %-3s %.1f m from its goal, %.2f m aside%s" % (name, way, off, aside, "  <-- FAULT" if is_fault else ""))
        if "turns_all" in line and re.search(r"spun=[1-9]", line):
            faults += 1
            print("   SPUN " + line.split("RTS_VELBERT ", 1)[1].strip())
    drives = min(drive + 1, len(goals))
    print("%d of %d drives read, %d faults" % (drives, len(goals), faults))
    return 1 if faults or drives != len(goals) else 0


if __name__ == "__main__":
    if sys.argv[1] == "script":
        print(script())
    else:
        sys.exit(read(sys.argv[2]))
