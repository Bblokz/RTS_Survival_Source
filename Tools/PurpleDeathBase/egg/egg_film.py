"""Script of the egg on RTS_ToCopySmall: python egg_film.py <out.txt> [dry]     dry = no pictures. film.sh plays it."""
import sys
X, Y, YAW, FPS, DRY = -10145, -18490, 285, 30, "dry" in sys.argv[2:]
GAME, NEAR = "%d %d 130 1750 -52 %d 45" % (X, Y, YAW), "%d %d 140 1000 -28 %d 45" % (X, Y, YAW)
lines, frame = ["1 start"] + ["3 exec PDEgg.Spawn %d %d" % (X + a, Y + b) for a, b in ((0, 0), (380, 120), (-380, -90))] + ["4 view " + NEAR], 0
#        name    seconds  view   commands at (seconds into it)
PARTS = [("idle", 4.0, NEAR, []), ("hatch", 4.0, NEAR, [(0.7, "PDEgg.Hatch")]), ("grow", 8.0, NEAR, [(0.0, "PDEgg.Grow 5"), (2.0, "PDEgg.Pause"), (3.0, "PDEgg.Resume")]),
         ("kill", 2.5, NEAR, [(0.9, "PDEgg.Kill")]), ("grow_game", 5.0, GAME, [(0.0, "PDEgg.Grow 4")]), ("hatch_game", 3.6, GAME, [(0.3, "PDEgg.Hatch")])]
t = 10.0
for name, seconds, view, commands in PARTS:
    print("%s frames %d to %d" % (name, frame, frame + int(seconds * FPS) - 1)); lines.append("%.3f view %s" % (t - 0.2, view))
    lines += ["%.3f exec %s" % (t + at, c) for at, c in commands]
    for f in range(int(seconds * FPS)):
        if not DRY: lines.append("%.4f shot f%05d" % (t + (f + 0.5) / FPS, frame))
        frame += 1
    t += seconds + 0.3
lines.append("%.2f quit" % (t + 1)); lines.sort(key=lambda s: float(s.split()[0]))
open(sys.argv[1], "w", newline="\n").write("\n".join(lines) + "\n")
