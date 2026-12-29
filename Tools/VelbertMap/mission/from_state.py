"""from_state.py <log of a complete run> <held|broken> : a script that begins at the start of lie 3 with what that run really had there.

Army, places and repaired tanks come from the log. Squads that lost men are gathered into full squads with the same number of men, because no order makes a
squad of one man. While the clock of the mission nearly stands still, the headquarters trains the barracks for its price and the harvesters bring the stock up
to what the run had: nothing is given."""
import re
import sys

import check_play as play

KINDS = {"Squad_Ger_JagerTrupp": ("Squad_Ger_JagerTruppKar98k", 4), "Squad_Ger_Faust": ("Squad_Ger_SteelFistAssaultSquad", 2)}
HARVESTERS = 3
FRONT, HOME, BARRACKS_PLACE = "98,120", "-215,-225", "-230,-215"


def read_state(log):
    with open(log, encoding="utf-8", errors="replace") as text:
        lines = text.read().splitlines()
    start = next(at for at, line in enumerate(lines) if "script [Until stage=Lie3] reached=1" in line)
    army = next(line for line in lines[start:] if "script [Army]" in line)
    stock = int(re.search(r"radixite=(\d+)", next(line for line in lines[start:] if "script [Save" in line)).group(1))
    done, points = re.search(r"repaired=(\d+)/(\d+)", lines[start]).groups()
    men, others = {}, []
    for kind, north, count in re.findall(r"(\w+?)_C_\d+ at V\(X=(-?[\d.]+),[^)]*\) men=(\d+)", army):
        if kind in KINDS:
            place = FRONT if float(north) > 0 else HOME
            men[kind, place] = men.get((kind, place), 0) + int(count)
        else:
            others.append(kind)
    return men, others, stock, int(done), int(points)


def write_script(log, fate):
    men, others, stock, done, points = read_state(log)
    squads = {FRONT: [], HOME: []}
    for (kind, place), count in sorted(men.items()):
        name, size = KINDS[kind]
        squads[place].append("%s*%d" % (name, max(1, round(count / size))))
    script = "Go Lie2Falls;Cut;Speed 0.01;Force 90;Reveal;Disband;Bank;" + "Spawn %s Tank_PzI_Harvester*%d;Wait 5;" % (HOME, HARVESTERS)
    script += "Trainers Menu;Train Nomadic_GerBarracks;Harvest Radixite;Wait 60;" + "Unfold Nomadic_GerBarracks %s;Harvest Radixite;Wait 15;" % BARRACKS_PLACE * 6
    script += "Save %d 600;" % stock + "Repair 900;Wait 8;" * done
    script += "Spawn %s %s;" % (FRONT, " ".join(squads[FRONT] + (["Tank_Stug"] if "Ger_Vehicle_StugIII" in others else [])))
    script += "Spawn %s %s;" % (HOME, " ".join(squads[HOME]))
    script += "Wait 3;Force 90;Repair %d;Trainers;Bank;Army;Lamp 15;" % points
    script += "Speed 1;Conviction 100;Until stage=Lie3 60;Cut;Army;" + play.earned(3) + play.STAY_DARK
    if fate == "held":
        return script + play.STEP_ASIDE + "Until stage=Ended 900;Wait 12;State;Army;Repair;Quit"
    return script + ("March workshop;Until column=1/6 180;Wait 10;Column Order;Until stage=HoldWorkshop 90;March workshop;" + play.earn("workshop", 6)
                     + "Until stage=Ended 900;Wait 12;Groups;State;Army;Repair;Quit")


if __name__ == "__main__":
    print(write_script(sys.argv[1], sys.argv[2]))
