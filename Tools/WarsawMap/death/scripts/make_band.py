"""python make_band.py: writes band_still.txt and band_moving.txt. One flame squad after the other against a fresh bloom, factor 1, heat limit 50.
still = as in a game that nobody draws; moving = WAR.Death.MoveBones, the soldiers' bones move although nobody draws them."""
import sys
SQ = "/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/FlameSquad/Squad_Ger_FlameTroopers.Squad_Ger_FlameTroopers_C"
# metres from the centre (the hit box ends 3.3 m from it) and the way the squad looks when it arrives: 180 = at the bloom
CASES = [(5, 180), (7, 180), (9, 180), (7, 90), (30, 180)]
STEP, OPENS, ORDER = 66, 13.5, 19
if __name__ == "__main__":
    for name, bones in (("still", 0), ("moving", 1)):
        out = ["# Written by make_band.py.", "0.5 exec set WarsawDeathTuning FlameDamageFactor 1", "0.5 exec WAR.Death.Hurt", "0.5 exec WAR.Death.FlameRays"]
        t = 1
        for n, (metres, yaw) in enumerate(CASES):
            x = 1500 + metres * 100
            if n: out.append("%s move band%d 12000 %d" % (t, n, 15000 + n * 500))
            out += ["%s exec WAR.Death.End" % t, "%s exec set WarsawDeathTuning FlameDamageFactor 1" % t, "%s exec WAR.Death.Spill 1 1500 21500 0" % (t + 1),
                    "%s unit band%d 1 %d 21500 %d %s" % (t + 11, n + 1, x, yaw, SQ), "%s exec WAR.Death.Order %d 21500 1200" % (t + ORDER, x)]
            if bones: out += ["%s exec WAR.Death.MoveBones" % (t + k) for k in (13, 16, 18.5, 25)]
            out += ["%s exec WAR.Death.Soldiers 1500 21500 4500" % (t + k) for k in range(14, STEP, 2)]
            t += STEP
        out += ["%s exec WAR.Death.End" % t, "%s quit" % (t + 1)]
        open(sys.path[0] + "/band_%s.txt" % name, "w", newline="\n").write("\n".join(out) + "\n")
    print("game seconds", t)
