"""Script of the Nerve Knot on RTS_ToCopySmall: python knot_film.py <out.txt> null|still|film.   null = no pictures, still = a few, film = 30 a second. film.sh plays it."""
import sys
X, Y, YAW, FPS, MODE = -10145, -18490, 285, 30, sys.argv[2]
# The materials of a first run are not ready at once: the picture runs wait longer.
START = 14.0 if MODE == "null" else 20.0
GAME, LOW, HIGH = "%d %d 520 4300 -50 %d 45" % (X, Y, YAW), "%d %d 470 2300 -18 %d 45" % (X, Y, YAW), "%d %d 380 5200 -55 %d 45" % (X, Y, YAW + 40)
SEE = lambda side: (0.3, "PDKnot.Enemy %d" % ((YAW + side) % 360))                       # as seen from the camera: 90 = right, -90 = left, 180 = in front
#        name    seconds  view  commands at (seconds into it)
PARTS = [("listen", 14.0, GAME, []), ("low", 5.0, LOW, []), ("alarm_right", 7.0, GAME, [SEE(90)]), ("alarm_left", 7.0, GAME, [SEE(-90)]), ("alarm_front_low", 6.0, LOW, [SEE(180)]),
         ("research", 10.0, GAME, [(0.0, "PDKnot.Research 1")]), ("sleep", 6.5, GAME, [(0.0, "PDKnot.Research 0"), (0.3, "PDKnot.Sleep 1")]), ("wake", 4.0, GAME, [(0.0, "PDKnot.Sleep 0")]),
         ("far", 6.0, HIGH, [SEE(130)]), ("death", 8.0, GAME, [(0.5, "PDKnot.Damage 1")])]
# For player 2, the enemy: the guns of the enemy on this map shoot at everything of player 1.
lines, frame, t = ["1 start", "3 exec PDKnot.Spawn 2 %d %d 0" % (X, Y), "5 exec py D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathBase/knot/film_sight.py", "4 view " + GAME], 0, START
for name, seconds, view, commands in PARTS:
    lines.append("%.3f view %s" % (t - 0.2, view)); lines += ["%.3f exec %s" % (t + at, c) for at, c in commands]; step = 1 if MODE == "film" else 30; first = frame
    for f in range(0, int(seconds * FPS), step):
        if MODE != "null": lines.append("%.4f shot f%05d" % (t + (f + 0.5) / FPS, frame)); frame += 1
    print("%s frames %d to %d" % (name, first, frame - 1)); t += seconds + 0.3
lines.append("%.2f quit" % (t + 1)); lines.sort(key=lambda s: float(s.split()[0]))
open(sys.argv[1], "w", newline="\n").write("\n".join(lines) + "\n")
