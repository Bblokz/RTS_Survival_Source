"""Writes the script of a film in which each creature fights a German squad and then a Panzer IV. PLACE="x y" in the
environment moves it; the default is open flat ground on RTS_ToCopySmall.

    python duel_film.py <out.txt> [dry] [names]     dry = no pictures, a report every second; names = only these, such as ram_tank,quill
Play it with -PDUnitsDuels, which gives the attack orders; film_duels.sh does both.
"""
import math
import os
import sys

# In Paris: the open square west of the start, where a camera that looks along yaw 45 has the sun behind it. YAW is that camera; they fight from its left to its right.
X, Y = map(int, os.environ.get("PLACE", "-10145 -18490").split())
YAW = float(os.environ.get("YAW", "-90"))
BEGIN = float(os.environ.get("BEGIN", "6"))
# FAR="x y": the place of those that shoot or die easily. There the creature stands on the right, away from the headquarters of Paris, whose guns are not cleared.
FAR = os.environ.get("FAR")
PD = "/Game/RTS_Survival/Units/PurpleDeath/"
BP = "/Game/RTS_Survival/Blueprints/"
SQUAD = BP + "Squads/Ger/Barracks_Infantry/JagerTrupp/Squad_Ger_JagerTrupp.Squad_Ger_JagerTrupp_C"
TANK = BP + "GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"
# name, class, gap to the enemy, seconds, camera distance: the drill has to drive up, the quill needs its brace and one reload.
# The film: these come to their enemy, so the camera waits there; the others and their targets are shown in turn.
# A tank further off than its gun reaches drives on, across the line of the first quill.
TANK_GAP = {"quill": 3300}
# A Panzer IV shoots the Latcher out of its leap, and the Burster dies on the way, so the film gives them one without a gun.
HARVESTER = BP + "GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Harvester/Ger_Harvester_PanzerIV.Ger_Harvester_PanzerIV_C"
VICTIM = {"latcher": HARVESTER, "burster": HARVESTER}
CREATURES = [("crawler", PD + "Crawler/Squad_PD_Crawlers.Squad_PD_Crawlers_C", 1800, 14, 2300),
             ("ram", PD + "Ram/BP_PD_Ram.BP_PD_Ram_C", 2200, 24, 2700),
             ("quill", PD + "QuillWalker/BP_PD_QuillWalker.BP_PD_QuillWalker_C", 4200, 24, 4400),
             ("latcher", PD + "Latcher/BP_PD_Latcher.BP_PD_Latcher_C", 2000, 20, 2300),
             ("burster", PD + "Burster/BP_PD_Burster.BP_PD_Burster_C", 2000, 12, 2300),
             ("bloom", PD + "MortarBloom/BP_PD_MortarBloom.BP_PD_MortarBloom_C", 5200, 24, 5200),
             ("husk", PD + "HuskTank/BP_PD_HuskTank.BP_PD_HuskTank_C", 3300, 24, 3400)]
CONTACT = ("crawler", "ram", "latcher", "burster")
FPS, BEFORE = 30, 1.0
DRY = "dry" in sys.argv[2:]
ONLY = [name for word in sys.argv[2:] if word != "dry" for name in word.split(",")]
lines, frame, t = ["1 start"], 0, BEGIN


def at(right):
    """A place on the line of the fight, seen by the camera; the creature is on the minus side."""
    right *= SIDE
    return MIDDLE[0] - right * math.sin(math.radians(YAW)), MIDDLE[1] + right * math.cos(math.radians(YAW))


def view(when, right, distance, up=130):
    lines.append("%.2f view %d %d %d %d -22 %d 60" % ((when,) + at(right) + (up, distance, YAW)))


def cameras(name, apart, seconds):
    if name in CONTACT:
        view(t - .3, 0, apart * 1.05)                                          # both of them, while it comes
        view(t + min(3.5, seconds * .3), apart / 2 - 150, 1150)                # the touch
        view(t + seconds * .65, apart / 2 - 100, 1700)
        return
    view(t - .3, -apart / 2 + 250, 1500, 220)
    for part, right, distance, up in ((.3, apart / 2 - 250, 1500, 130), (.5, -apart / 2 + 250, 1500, 220), (.68, apart / 2 - 250, 1500, 130)):
        view(t + seconds * part, right, distance, up)



for name, creature, gap, seconds, _ in CREATURES:
    MIDDLE, SIDE = (X, Y), 1
    if FAR and name not in ("crawler", "ram"):
        MIDDLE, SIDE = tuple(map(int, FAR.split())), -1
    for enemy, unit in (("squad", SQUAD), ("tank", VICTIM.get(name, TANK))):
        tag = "%s_%s" % (name, enemy)
        if ONLY and not any(tag.startswith(only) for only in ONLY):
            continue
        apart = TANK_GAP.get(name, gap) if enemy == "tank" else gap
        lines.append("%.2f unit %s 2 %d %d %d %s" % ((t - BEFORE, tag) + at(-apart / 2) + (YAW + 90 * SIDE, creature)))
        lines.append("%.2f unit %s_enemy 1 %d %d %d %s" % ((t - BEFORE, tag) + at(apart / 2) + (YAW - 90 * SIDE, unit)))
        cameras(name, apart, seconds)
        for f in range(int(seconds * FPS)):
            when = t + (f + .5) / FPS
            if not DRY:
                lines.append("%.4f shot f%05d" % (when, frame))
            elif f % FPS == 0:
                lines.append("%.4f report %s" % (when, tag))
            frame += 1
        lines.append("%.2f exec PDUnits.ClearDuel" % (t + seconds + .1))
        t += seconds + BEFORE + .6
lines.append("%.2f quit" % (t + 1))
lines.sort(key=lambda line: float(line.split()[0]))
with open(sys.argv[1], "w", newline="\n") as out:
    out.write("\n".join(lines) + "\n")
print(frame, "frames,", t, "s")
