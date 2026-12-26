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
POCKETS = {"Brewery": "WAR_Pocket_Brewery", "Power": "WAR_Pocket_Power", "OldTown": "WAR_Pocket_OldTown"}


def rows(names):
    return [row for row in plan.checkpoints() if not names or row["name"] in names]


def script(names):
    return ";".join("Go %s;Cut;Wait %d;State;Units" % (row["name"], SETTLE) for row in rows(names)) + ";Quit"


def blocks(path):
    """{checkpoint: the lines between its start and the next}"""
    found, name = {}, None
    for line in open(path, encoding="utf-8", errors="replace"):
        start = re.search(r"RTS_WARSAW start checkpoint=(\w+)", line)
        if start:
            name = start.group(1)
            found[name] = []
        if name and "RTS_WARSAW" in line:
            found[name].append(line.split("RTS_WARSAW", 1)[1].strip())
    return found


def world_wanted(row, n):
    want = {"WAR_SecondWay": int(row["dug"] >= n["DigSeconds"] and row["clock"] >= n["SecondWayEarliestSeconds"]),
            "WAR_Dump": int("AmmoDump" in row["sites"]), "WAR_Junction": int("RailJunction" in row["sites"]),
            "WAR_MainGate": int("g_gate" in row["dead"] or (row["breached"] and not row["second_way"]))}
    for pocket, tag in POCKETS.items():
        want[tag] = {"Hungry": 0, "Joined": 1, "Fallen": 2}[row["pockets"][pocket]["Life"]]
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
        same("grain truck", value["truck"], str(int(row["grain_truck"])))
    for pocket, wanted in row["pockets"].items():
        food, trucks, life = value[pocket].split("/")[:3]
        same(pocket, life, wanted["Life"])
        if int(trucks) < wanted["Trucks"]:
            out.append("%s has %s trucks, wanted %d" % (pocket, trucks, wanted["Trucks"]))
        fall = wanted["Food"] - float(food)
        if not -0.02 <= fall <= max(late, 0) / n["FullFoodSeconds"] + 0.02 and int(trucks) == wanted["Trucks"]:
            out.append("%s food is %s, wanted about %.2f" % (pocket, food, wanted["Food"]))
        same(pocket + " road blocked", "/blocked" in value[pocket], wanted["bIsBlocked"])
    same("sites", sorted(filter(None, value["sites"].split(","))), sorted(row["sites"]))
    same("breached", value["breached"], str(int(row["breached"])))
    if row["breached"]:
        left = row["vault"] - row["burned"] - late
        if abs(float(value["vault"].split("/")[0]) - left) > 3:
            out.append("vault has %s left, wanted %.0f" % (value["vault"], left))
    world = dict(entry.split(":") for entry in value.get("world", "").split(",") if ":" in entry)
    for tag, wanted in world_wanted(row, n).items():
        if tag in world:
            same(tag, int(world[tag]), wanted)
        else:
            out.append(tag + " is not on the map")
    units = next((line for line in lines if line.startswith("script [Units]")), "player1=0")
    mine = int(re.search(r"player1=(\d+)", units).group(1))
    if mine < len(row["force"]):
        out.append("%d own units, wanted %d" % (mine, len(row["force"])))
    return out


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
