"""Writes the script that films the walking units of the Purple Death on the flat test map: near and low, then as the player sees them.

    python walk_film.py <out.txt>        play it with ../../PurpleDeathGrowth/spines/play.sh <out.txt> <name> gpu
Per unit: walks across the picture near the camera, turns back, then once more from the players' camera.
"""
import sys
BASE = "/Game/RTS_Survival/Units/PurpleDeath/"
PLACE = (-11950, 31500)                                       # the sunny open place of Coop_Paris that the glass pictures used
UNITS = [                                                    # name, class, near camera distance, far, where the far one looks: the vehicles turn in an arc
    ("crawler", BASE + "Crawler/Squad_PD_Crawlers.Squad_PD_Crawlers_C", 1100, 3200, (0, 0)),
    ("ram", BASE + "Ram/BP_PD_Ram.BP_PD_Ram_C", 1500, 4200, (1450, -900)),
    ("quill", BASE + "QuillWalker/BP_PD_QuillWalker.BP_PD_QuillWalker_C", 1900, 4000, (750, -700))]
TANK = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"
FPS, NEAR, FAR = 30, 7.0, 6.0
X, Y = PLACE
DRY = len(sys.argv) > 2                                      # any second word: no pictures, a report of the places every second instead
lines, frame, t = ["1 start", "3 unit scale 1 %d %d 0 %s" % (X + 300, Y + 1000, TANK)], 0, 6.0
for name, cls, near, far, arc in UNITS:
    lines.append("%.2f unit %s 1 %d %d 0 %s" % (t - 2.5, name, X - 1100, Y, cls))
    for seconds, distance, pitch, yaw, goal, look in ((NEAR, near, -14, 70, (X + 900, Y), (0, 0)), (FAR, far, -56, 45, (X - 900, Y - 400), arc)):
        lines.append("%.2f view %d %d %d %d %d %d 60" % (t, X + look[0], Y + look[1], 130, distance, pitch, yaw))
        lines.append("%.2f move %s %d %d" % (t + .3, name, *goal))
        for f in range(int(seconds * FPS)):
            when = t + .5 + (f + .5) / FPS
            if not DRY:
                lines.append("%.4f shot f%05d" % (when, frame))
            elif f % FPS == 0:
                lines.append("%.4f report %s" % (when, name))
            frame += 1
        t += seconds + 1.0
    lines.append("%.2f move %s %d %d" % (t - .4, name, X - 3500, Y - 400))      # out of the picture for the next one
    t += 4.0
lines.append("%.2f quit" % (t + 1))
lines.sort(key=lambda l: float(l.split()[0]))
open(sys.argv[1], "w", newline="\n").write("\n".join(lines) + "\n")
print(frame, "frames,", t, "s")
