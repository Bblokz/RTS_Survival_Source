"""Script of the Living Heart on RTS_ToCopySmall: python heart_film.py <out.txt> <1|2> [dry]     dry = no pictures. film.sh plays it.
Two short films: about 25 s after the start something of the map shells the heart, and its smoke hides everything."""
import sys
X, Y, YAW, FPS, DRY = -10145, -18490, 285, 30, "dry" in sys.argv[3:]
# hold: no enemy tank or squad shoots. The tank keeps the place in sight once the heart is dead.
TANK = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"
lines, frame = ["1 start", "1.5 hold *", "2 unit eyes 1 %d %d 0 %s" % (X + 2330, Y + 630, TANK), "3 exec PDHeart.Spawn 1 %d %d 0" % (X, Y)], 0
GAME, LOW = "%d %d 300 4300 -52 %d 45" % (X, Y, YAW), "%d %d 420 3900 -22 %d 45" % (X, Y, YAW)
#        name    seconds  view   commands at (seconds into it)
PARTS = {"1": [("rest", 4.0, GAME, []), ("low", 1.4, LOW, []), ("eggs", 2.0, GAME, [(0.5, "PDHeart.Eggs 2"), (1.0, "PDHeart.Eggs 1"), (1.5, "PDHeart.Eggs 0")]),
               ("hard", 2.6, GAME, [(0.0, "PDHeart.Eggs 3"), (0.4, "PDHeart.HardBeat")])],
         "2": [("attacked", 2.7, GAME, [(0.0, "PDHeart.Damage 0.1")]), ("weak", 3.2, GAME, [(0.0, "PDHeart.Damage 0.65")]), ("death", 5.0, GAME, [(0.4, "PDHeart.Damage 1")])]}
t = 13.0
lines.append("4 view " + GAME)
for name, seconds, view, commands in PARTS[sys.argv[2]]:
    print("%s frames %d to %d" % (name, frame, frame + round(seconds * FPS) - 1)); lines.append("%.3f view %s" % (t - 0.2, view))
    lines += ["%.3f exec %s" % (t + at, c) for at, c in commands]
    for f in range(round(seconds * FPS)):
        if not DRY: lines.append("%.4f shot f%05d" % (t + (f + 0.5) / FPS, frame))
        frame += 1
    t += seconds + 0.3
lines.append("%.2f quit" % (t + 0.5)); lines.sort(key=lambda s: float(s.split()[0]))
open(sys.argv[1], "w", newline="\n").write("\n".join(lines) + "\n")
