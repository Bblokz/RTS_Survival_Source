"""Drives a Tiger, a King Tiger, a T-34 and an ISU-152 up and down all six ramps and says who turned on the spot or did not arrive.

    python check_ramps.py script             prints the script for job.sh play:ramps:1500:<script>
    python check_ramps.py read <game log>    one line per ramp and direction, exit code 1 when something is wrong

They start and stop beside the axis of the ramp, so that both ends of it are corners. Places are metres: north,east.
"""
import math
import re
import sys

LAYOUT = "V:/RR_Velbert/terrain/gen/Ger_Velbert_layout.json"
TANKS = ("Tank_Tiger", "Tank_KingTiger", "Tank_T34_85", "Tank_ISU_152")
PAST, ASIDE, SECONDS = 16.0, 14.0, 80
NEAR = 30.0          # they are sent to one place and stop beside each other


def ramps():
    """{name: (foot, top)} with the start and the goal beside the ends of the ramp."""
    import json
    out = {}
    for row in json.load(open(LAYOUT))["features"]:
        raw = row.get("raw", {})
        if raw.get("look") != "track":
            continue
        (ax, ay), (bx, by) = [[v / 100.0 for v in end] for end in raw["ends"]]
        length = math.hypot(bx - ax, by - ay)
        ux, uy = (bx - ax) / length, (by - ay) / length
        out[raw["id"]] = ((ax - ux * PAST - uy * ASIDE, ay - uy * PAST + ux * ASIDE), (bx + ux * PAST - uy * ASIDE, by + uy * PAST + ux * ASIDE))
    return out


def word(place):
    return "%.0f,%.0f" % place


def script():
    out = "Go Lie3Falls;Cut;Speed 0.01;Force 90;Wait 3;"
    for foot, top in ramps().values():
        out += "Disband;Wait 2;Way %s %s;Spawn %s %s;Wait 3;Force 60;Turns;" % (word(foot), word(top), word(foot), " ".join(TANKS))
        for goal in (top, foot):
            out += "Cut;March %s;Wait %d;Army;Turns;" % (word(goal), SECONDS)
    return out + "Quit"


def read(path):
    goals = [(name, way, goal) for name, (foot, top) in ramps().items() for way, goal in (("up", top), ("down", foot))]
    drive, faults, turned, begun = -1, 0, [], False
    for line in open(path, encoding="utf-8", errors="replace"):
        # Other parts may come first in the same game.
        begun = begun or "RTS_VELBERT script [Go Lie3Falls]" in line
        if not begun:
            continue
        if "RTS_VELBERT script [Way" in line:
            print("   " + line.split("script ", 1)[1].strip()[:150])
        if "RTS_VELBERT script [March" in line:
            drive, turned = drive + 1, []
        if drive < 0 or drive >= len(goals):
            continue
        name, way, goal = goals[drive]
        if "RTS_VELBERT script [Army]" in line:
            units = re.findall(r"(\w+) at V\(X=(-?[\d.]+), Y=(-?[\d.]+)", line)
            late = ["%s %.0f m short at (%.0f, %.0f)" % (unit, math.hypot(float(x) / 100 - goal[0], float(y) / 100 - goal[1]), float(x), float(y))
                    for unit, x, y in units if math.hypot(float(x) / 100 - goal[0], float(y) / 100 - goal[1]) > NEAR]
            faults += len(late) + (len(units) != len(TANKS))
            print("%s %-4s %d of %d arrived  %s" % (name, way, len(units) - len(late), len(TANKS), "; ".join(late)))
        spin = re.search(r"turns unit=(\w+) driven_m=(\d+) turning_s=([\d.]+) worst_s=([\d.]+) worst_deg=(\d+) at=(\(.*\))", line)
        if spin and spin.group(1) not in turned and float(spin.group(4)) >= 4.0:
            turned.append(spin.group(1))
            bad = int(spin.group(5)) >= 360
            faults += bad
            print("     %s%s turned %s s on the spot, %s degrees, at %s" % ("SPUN " if bad else "", spin.group(1), spin.group(4), spin.group(5), spin.group(6)))
    print("%d of %d drives read, %d faults" % (drive + 1, len(goals), faults))
    return 1 if faults or drive + 1 != len(goals) else 0


if __name__ == "__main__":
    if sys.argv[1] == "script":
        print(script())
    else:
        sys.exit(read(sys.argv[2]))
