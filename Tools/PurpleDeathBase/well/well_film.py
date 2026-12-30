"""Script of the Worm Well on RTS_ToCopySmall: python well_film.py <out.txt> null|still|film.   null = no pictures, still = a few, film = 30 a second. film.sh plays it."""
import sys
X, Y, YAW, FPS, MODE = -10145, -18490, 285, 30, sys.argv[2]
# The materials of a first run are not ready at once: the picture runs wait longer.
START = 14.0 if MODE == "null" else 40.0
GAME, LOW, HIGH = "%d %d 180 2700 -54 %d 45" % (X, Y, YAW), "%d %d 220 2000 -22 %d 45" % (X, Y, YAW), "%d %d 180 4600 -56 %d 45" % (X, Y, YAW + 40)
#        name    seconds  view  commands at (seconds into it)
PARTS = [("swallow", 16.0, GAME, []), ("low", 10.0, LOW, []), ("sleep", 5.5, GAME, [(0.3, "PDWell.Sleep 1")]), ("wake", 4.0, GAME, [(0.0, "PDWell.Sleep 0")]), ("far", 5.0, HIGH, []), ("death", 7.0, GAME, [(0.5, "PDWell.Damage 1")])]
lines, frame, t = ["1 start", "3 exec PDWell.Spawn 1 %d %d 0" % (X, Y), "4 view " + GAME], 0, START
for name, seconds, view, commands in PARTS:
    lines.append("%.3f view %s" % (t - 0.2, view)); lines += ["%.3f exec %s" % (t + at, c) for at, c in commands]; step = 1 if MODE == "film" else 22; first = frame
    for f in range(0, int(seconds * FPS), step):
        if MODE != "null": lines.append("%.4f shot f%05d" % (t + (f + 0.5) / FPS, frame)); frame += 1
    print("%s frames %d to %d" % (name, first, frame - 1)); t += seconds + 0.3
lines.append("%.2f quit" % (t + 1)); lines.sort(key=lambda s: float(s.split()[0]))
open(sys.argv[1], "w", newline="\n").write("\n".join(lines) + "\n")
