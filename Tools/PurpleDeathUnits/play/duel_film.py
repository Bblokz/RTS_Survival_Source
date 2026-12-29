"""Writes the script of a film in which each creature fights a German squad and then a Panzer IV, at the place of the walking film.

    python duel_film.py <out.txt> [dry] [names]     dry = no pictures, a report every second; names = only these, such as ram_tank,quill
Play it with -PDUnitsDuels, which gives the attack orders; film_duels.sh does both.
"""
import sys

X, Y = -11950, 31500
PD = "/Game/RTS_Survival/Units/PurpleDeath/"
BP = "/Game/RTS_Survival/Blueprints/"
SQUAD = BP + "Squads/Ger/Barracks_Infantry/JagerTrupp/Squad_Ger_JagerTrupp.Squad_Ger_JagerTrupp_C"
TANK = BP + "GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"
# name, class, gap to the enemy, seconds, camera distance: the drill has to drive up, the quill needs its brace and one reload
CREATURES = [("crawler", PD + "Crawler/Squad_PD_Crawlers.Squad_PD_Crawlers_C", 1800, 14, 2300),
             ("ram", PD + "Ram/BP_PD_Ram.BP_PD_Ram_C", 2200, 24, 2700),
             ("quill", PD + "QuillWalker/BP_PD_QuillWalker.BP_PD_QuillWalker_C", 4200, 24, 4400)]
FPS, BEFORE = 30, 2.0
DRY = "dry" in sys.argv[2:]
ONLY = [name for word in sys.argv[2:] if word != "dry" for name in word.split(",")]
lines, frame, t = ["1 start"], 0, 6.0
for name, creature, gap, seconds, distance in CREATURES:
    for enemy, unit in (("squad", SQUAD), ("tank", TANK)):
        tag = "%s_%s" % (name, enemy)
        if ONLY and not any(tag.startswith(only) for only in ONLY):
            continue
        lines.append("%.2f unit %s 2 %d %d 0 %s" % (t - BEFORE, tag, X - gap / 2, Y, creature))
        lines.append("%.2f unit %s_enemy 1 %d %d 180 %s" % (t - BEFORE, tag, X + gap / 2, Y, unit))
        lines.append("%.2f view %d %d 130 %d -24 62 60" % (t - .3, X, Y, distance))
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
