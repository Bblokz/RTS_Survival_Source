"""Jumps to every checkpoint in one headless game and compares what stands there with content/checkpoints.json.

    python check_checkpoints.py script [names...]     prints the script for game.sh
    python check_checkpoints.py read <game log> [names...]   prints one line per checkpoint, exit code 1 when something differs
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)) + "/content")
import plan  # noqa: E402

SETTLE = 14
# The script waits up to 20 s until the navmesh is ready while the mission clock already runs; loading a level takes a few more.
LATEST = SETTLE + 28

def rows(names):
    return [row for row in plan.checkpoints() if not names or row["name"] in names]


def script(names):
    return ";".join("Go %s;Cut;Wait %d;State;Force 90;State;Units" % (row["name"], SETTLE) for row in rows(names)) + ";Quit"


def blocks(path):
    """{checkpoint: the lines between its start and the next}"""
    found, name = {}, None
    for line in open(path, encoding="utf-8", errors="replace"):
        start = re.search(r"RTS_VELBERT start checkpoint=(\w+)", line)
        if start:
            name = start.group(1)
            found[name] = []
        if name and "RTS_VELBERT" in line:
            found[name].append(line.split("RTS_VELBERT", 1)[1].strip())
    return found


DUMMY = {"EmptyPlot": 0, "Standing": 1, "Burnt": 3}


def world_wanted(row):
    """What the actors with our tags must show right after the start."""
    fallen, broken = row["lies_fallen"], row["stage"] == "HoldWorkshop"
    want = {"VEL_ControlBunker": int("ControlBunker" in row["sites"]), "VEL_ObservationPost": int("ObservationPost" in row["sites"]),
            "VEL_BrokenBridge": int(row["bridge"]), "VEL_OpeningLamp": 2}    # the film is over or was cut
    want.update({"VEL_Mill_%d" % n: 2 if n in row["lost_mills"] else int(row["dark"] and not broken) for n in (1, 2, 3)})
    for lie in range(3):
        # After the break the lie it was about still stands.
        active = row["stage"] == "Lie%d" % (lie + 1) or (broken and lie == fallen)
        want["VEL_Demeter_%d" % (lie + 1)] = 3 if lie < fallen or broken else 0
        want["VEL_Lie_%d" % (lie + 1)] = 2 if lie < fallen else int(active and row["lit"])
        if active:
            states = [DUMMY[name] + int(name == "Standing" and row["lit"]) for name in row["dummies"]]
            want.update({"VEL_Dummy_%d_%d" % (lie + 1, n): state for n, state in enumerate(states, 1)})
    return want


def problems(row, lines, n):
    state = next((line for line in lines if line.startswith("script [State]")), None)
    if state is None:
        return ["no state read back"]
    out = []

    def same(what, found, wanted):
        if found != wanted:
            out.append("%s is %s, wanted %s" % (what, found, wanted))

    value = dict(re.findall(r"(\w+)=(\S*)", state))
    same("stage", value["stage"], row["stage"])
    late = float(value["clock"]) - row["clock"]
    if not 0 <= late <= LATEST:
        out.append("clock is %.0f s after the checkpoint" % late)
    if row["name"] != "Start":
        same("hq", value["hq"], str(int(row["hq"])))
    same("mills", value["mills"], str(3 - len(row["lost_mills"])))
    same("broken", value["broken"], str(int(row["stage"] == "HoldWorkshop")))
    same("sites", sorted(filter(None, value["sites"].split(","))), sorted(row["sites"]))
    same("fallen lies", sum("fallen" in value["lie%d" % n] for n in (1, 2, 3)), row["lies_fallen"])
    if row["stage"] == "HoldWorkshop" and abs(row["hold_left"] - late - float(value["hold"])) > 3:
        out.append("%s s to hold, wanted %.0f" % (value["hold"], row["hold_left"] - late))
    if row["clues"] and int(value["clues"]) < row["clues"]:
        out.append("%s clues, wanted %d" % (value["clues"], row["clues"]))
    world = dict(entry.split(":") for entry in value.get("world", "").split(",") if ":" in entry)
    for tag, wanted in world_wanted(row).items():
        if tag in world:
            same(tag, int(world[tag]), wanted)
        else:
            out.append(tag + " is not on the map")
    units = next((line for line in lines if line.startswith("script [Units]")), "player1=0")
    mine = int(re.search(r"player1=(\d+)", units).group(1))
    # The second state comes when everybody is loaded.
    last = [line for line in lines if line.startswith("script [State]")][-1]
    guns = re.search(r"howitzers=(\d+)", last)
    howitzers = 0 if row["guns_destroyed"] else HOWITZERS
    if not guns or int(guns.group(1)) != howitzers:
        out.append("%s howitzers, wanted %d" % (guns.group(1) if guns else "no", howitzers))
    out += [line for line in lines if "could not be made" in line or "post_off_nav" in line or "post_missing" in line]
    if mine < len(row["force"]):
        out.append("%d own units, wanted %d" % (mine, len(row["force"])))
    return out


HOWITZERS = 3


def main():
    mode, rest = sys.argv[1], sys.argv[2:]
    if mode == "script":
        print(script(rest))
        return 0
    found, n, bad = blocks(rest[0]), plan.numbers(), 0
    for row in rows(rest[1:]):
        what = problems(row, found[row["name"]], n) if row["name"] in found else ["never started"]
        bad += bool(what)
        print("%-16s %s" % (row["name"], "OK" if not what else "; ".join(what)))
    print("%d of %d checkpoints differ" % (bad, len(rows(rest[1:]))))
    return int(bad > 0)


if __name__ == "__main__":
    sys.exit(main())
