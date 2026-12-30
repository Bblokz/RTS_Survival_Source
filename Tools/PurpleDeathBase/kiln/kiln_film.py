"""Script of the Glass Kiln on RTS_ToCopySmall: python kiln_film.py <out.txt> null|still|film.   null = no pictures, still = a few, film = 30 a second. film.sh plays it."""
import math, sys
X, Y, YAW, FPS, MODE = -10145, -18490, 285, 30, sys.argv[2]
# The materials of a first run are not ready at once: the picture runs wait longer.
START = 14.0 if MODE == "null" else 40.0
at = lambda way, far: (X + far * math.cos(math.radians(way)), Y + far * math.sin(math.radians(way)))
GAME, LOW, HIGH = "%d %d 300 3300 -54 %d 45" % (X, Y, YAW), "%d %d 380 2300 -18 %d 45" % (X, Y, YAW + 25), "%d %d 180 5200 -56 %d 45" % (X, Y, YAW + 40)
TANK, SIDE = at(YAW - 100, 2300), at(YAW + 60, 2200)
FIGHT = "%d %d 250 4200 -48 %d 45" % (*at(YAW - 100, 1000), YAW)
#        name    seconds  view  commands at (seconds into it)
PARTS = [("rest", 6.0, GAME, []), ("low", 4.0, LOW, []), ("fight", 18.0, FIGHT, [(0.2, "PDKiln.Target 2 %d %d %d" % (*TANK, YAW - 100))]), ("regrow", 5.0, LOW, []), ("other", 15.0, HIGH, [(0.2, "PDKiln.Target 2 %d %d %d" % (*SIDE, YAW))]),
         ("sleep", 5.0, GAME, [(0.3, "PDKiln.Sleep 1")]), ("wake", 4.0, GAME, [(0.0, "PDKiln.Sleep 0")]), ("death", 7.0, GAME, [(0.5, "PDKiln.Damage 1")])]
lines, frame, t = ["0.5 exec Log LogTemp Verbose", "1 start", "3 exec PDKiln.Spawn 1 %d %d 0" % (X, Y), "4 view " + GAME], 0, START
for name, seconds, view, commands in PARTS:
    lines.append("%.3f view %s" % (t - 0.2, view)); lines += ["%.3f exec %s" % (t + a, c) for a, c in commands]; step = 1 if MODE == "film" else 22; first = frame
    for f in range(0, int(seconds * FPS), step):
        if MODE != "null": lines.append("%.4f shot f%05d" % (t + (f + 0.5) / FPS, frame)); frame += 1
    print("%s frames %d to %d" % (name, first, frame - 1)); t += seconds + 0.3
lines.append("%.2f quit" % (t + 1)); lines.sort(key=lambda s: float(s.split()[0]))
open(sys.argv[1], "w", newline="\n").write("\n".join(lines) + "\n")
