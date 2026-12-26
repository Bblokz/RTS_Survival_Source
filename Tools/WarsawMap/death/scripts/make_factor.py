"""python make_factor.py <factors> <squads per factor>: writes factor.txt. Fresh squad from 30 m against a fresh, full bloom, not drawn."""
import sys
SQ = "/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/FlameSquad/Squad_Ger_FlameTroopers.Squad_Ger_FlameTroopers_C"
factors, squads, STEP = [float(f) for f in sys.argv[1].split(",")], int(sys.argv[2]), 70
out, t = ["# Written by make_factor.py.", "0.5 exec WAR.Death.Hurt", "0.5 exec WAR.Death.FlameRays"], 1
for n, factor in enumerate(f for _ in range(squads) for f in factors):       # factors take turns, so that a drift over the match hits all alike
    if n: out.append("%d move squad%d 12000 %d" % (t, n, 15000 + (n % 8) * 500))
    out += ["%d exec WAR.Death.End" % t, "%d exec set WarsawDeathTuning FlameDamageFactor %g" % (t, factor), "%d exec WAR.Death.Spill 1 1500 21500 0" % (t + 1),
            "%d unit squad%d 1 4500 21500 180 %s" % (t + 14, n + 1, SQ), "%d exec WAR.Death.Order 4500 21500 1200" % (t + 22)]
    out += ["%d exec WAR.Death.Soldiers 1500 21500 3300" % (t + k) for k in range(20, STEP)]
    t += STEP
out += ["%d exec WAR.Death.End" % t, "%d quit" % (t + 1)]
open(sys.path[0] + "/factor.txt", "w", newline="\n").write("\n".join(out) + "\n")
print("game seconds", t)
